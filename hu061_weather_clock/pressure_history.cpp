#include "pressure_history.h"

#include <math.h>
#include <string.h>

#include <stdlib.h>

static int num(const char *s, int n) {
  int v = 0;
  for (int i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return -1;
    v = v * 10 + (s[i] - '0');
  }
  return v;
}

uint32_t isoLocalToUnix(const char *s, long utcOffset) {
  if (!s || strlen(s) < 16 || s[4] != '-' || s[7] != '-' || s[10] != 'T' || s[13] != ':') return 0;
  int y = num(s, 4), m = num(s + 5, 2), d = num(s + 8, 2), hh = num(s + 11, 2), mm = num(s + 14, 2);
  if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31 || hh < 0 || hh > 23 || mm < 0 || mm > 59) return 0;
  // Days from civil (H. Hinnant), proleptic Gregorian.
  y -= m <= 2;
  long era = y / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097 + doe - 719468;
  return (uint32_t)(days * 86400L + hh * 3600L + mm * 60L - utcOffset);
}

static uint16_t toTenths(float hPa) {
  if (!(hPa > 100 && hPa < 2000)) return 0;  // also rejects NAN
  return (uint16_t)lroundf(hPa * 10);
}

void PressureHistory::clear() { *this = PressureHistory(); }

void PressureHistory::setModelBit(uint32_t k, bool m) {
  uint8_t i = k % N;
  if (m) model_[i / 8] |= 1 << (i % 8);
  else model_[i / 8] &= ~(1 << (i % 8));
}

void PressureHistory::advance(uint32_t k) {
  if (!head_) { head_ = k; return; }
  if (k <= head_) return;
  for (uint32_t j = head_ + 1, n = 0; j <= k && n < N; j++, n++) {
    val_[j % N] = 0;
    setModelBit(j, false);
  }
  head_ = k;
}

void PressureHistory::put(uint32_t k, uint16_t v, bool model) {
  advance(k);
  if (!inRange(k)) return;  // older than 12 h
  val_[k % N] = v;
  setModelBit(k, model);
}

uint16_t PressureHistory::pendingMedian() const {
  if (!pendN_) return 0;
  uint16_t s[12];
  memcpy(s, pend_, pendN_ * sizeof(uint16_t));
  for (uint8_t i = 1; i < pendN_; i++)  // insertion sort, at most 12 values
    for (uint8_t j = i; j > 0 && s[j - 1] > s[j]; j--) { uint16_t x = s[j]; s[j] = s[j - 1]; s[j - 1] = x; }
  return s[pendN_ / 2];
}

void PressureHistory::flushPending() {
  if (pendN_) put(pendSlot_, pendingMedian(), false);
  pendN_ = 0;
}

void PressureHistory::addSensor(uint32_t t, float hPa) {
  uint16_t v = toTenths(hPa);
  if (!v || !t) return;
  uint32_t k = t / SLOT;
  if (pendN_ && k != pendSlot_) flushPending();
  if (!pendN_) pendSlot_ = k;
  if (pendN_ < 12) pend_[pendN_++] = v;
  // Store the running median right away, so the chart and trend include this slot.
  put(k, pendingMedian(), false);
}

void PressureHistory::setModel(const uint32_t *t, const float *hPa, uint8_t n, float offset) {
  for (uint8_t i = 0; i + 1 < n; i++) {
    if (t[i + 1] <= t[i]) continue;
    float a = hPa[i] + offset, b = hPa[i + 1] + offset;
    if (!toTenths(a) || !toTenths(b)) continue;
    for (uint32_t k = (t[i] + SLOT - 1) / SLOT; k * SLOT <= t[i + 1]; k++) {
      float f = (float)(k * SLOT - t[i]) / (float)(t[i + 1] - t[i]);
      uint16_t v = toTenths(a + (b - a) * f);
      advance(k);
      if (!inRange(k)) continue;
      if (val_[k % N] && !isModel(k)) continue;  // never overwrite sensor data
      if (pendN_ && k == pendSlot_) continue;
      val_[k % N] = v;
      setModelBit(k, true);
    }
  }
}

uint16_t PressureHistory::get(uint32_t k) const {
  if (!inRange(k)) return 0;
  return val_[k % N];
}

bool PressureHistory::latest(float &hPa, uint32_t *t, bool *fromSensor) const {
  for (uint32_t k = head_, n = 0; head_ && n < N; k--, n++) {
    uint16_t v = get(k);
    if (v) {
      hPa = v / 10.0f;
      if (t) *t = k * SLOT;
      if (fromSensor) *fromSensor = !isModel(k);
      return true;
    }
  }
  return false;
}

bool PressureHistory::change(uint16_t minutes, float &dhPa) const {
  float now;
  uint32_t tNow;
  if (!latest(now, &tNow)) return false;
  uint32_t back = minutes * 60 / SLOT;
  uint32_t k = tNow / SLOT;
  if (k < back) return false;
  // The slot `minutes` earlier, or a neighbour up to 2 slots away (12 min) if that one is empty.
  for (uint32_t d = 0; d <= 2; d++) {
    uint16_t v = get(k - back - d);
    if (!v && k - back + d < k) v = get(k - back + d);
    if (v) {
      dhPa = now - v / 10.0f;
      return true;
    }
  }
  return false;
}

uint8_t PressureHistory::series(uint32_t now, float out[N]) const {
  uint32_t last = now / SLOT;
  uint8_t filled = 0;
  for (uint8_t i = 0; i < N; i++) {
    uint32_t k = last + 1 - N + i;
    uint16_t v = (last + 1 >= N) ? get(k) : 0;
    out[i] = v / 10.0f;
    if (v) filled++;
  }
  return filled;
}

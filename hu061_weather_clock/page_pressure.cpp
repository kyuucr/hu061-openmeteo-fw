// Page: station pressure, chart of the last 12 h and the 3-hour change (SPEC §2.4).
//
//   1010.4 hPa          v -1.8/3h
//                          sensor
//   ......chart, 120 x 28 px, 1 px = 6 min, right edge = now......
#include "pages.h"
#if WITH_PAGE_PRESSURE
#include <time.h>

#include "app.h"
#include "config.h"
#include "pressure.h"
#include "sensors.h"

static const int16_t CX = 4, CY = 22, CW = PressureHistory::N, CH = 28;  // chart box

static float toUnit(float hPa) { return cfg.fahrenheit ? hPa * 0.0295300f : hPa; }

// Small arrow before the trend text: up, down, or flat (within ±0.5 hPa). Drawn with
// lines: fillTriangle would add 0.6 KB of flash.
static void drawArrow(OLEDDisplay *d, int16_t x, int16_t y, float dhPa) {
  if (dhPa > 0.5f || dhPa < -0.5f) {
    int16_t tip = dhPa > 0 ? y + 3 : y + 10, tail = dhPa > 0 ? y + 10 : y + 3, s = dhPa > 0 ? 1 : -1;
    d->drawLine(x + 3, tip, x + 3, tail);
    d->drawLine(x + 3, tip, x, tip + 3 * s);
    d->drawLine(x + 3, tip, x + 6, tip + 3 * s);
  } else {
    d->drawLine(x, y + 7, x + 6, y + 7);
    d->drawLine(x + 6, y + 7, x + 3, y + 4);
    d->drawLine(x + 6, y + 7, x + 3, y + 10);
  }
}

static void drawChart(OLEDDisplay *d, int16_t x, int16_t y) {
  static float s[PressureHistory::N];  // static: 480 B off the stack
  if (!timeSynced || pressureHistory.series(time(nullptr), s) < 2) return;
  float lo = 1e9, hi = -1e9;
  for (float v : s)
    if (v) { lo = v < lo ? v : lo; hi = v > hi ? v : hi; }
  if (hi - lo < 4) {  // at least 4 hPa tall, so sensor noise looks flat
    float mid = (hi + lo) / 2;
    lo = mid - 2;
    hi = mid + 2;
  }
  // Dotted lines every 3 hours (30 px), counted back from now.
  for (int16_t gx = CX + CW - 1 - 30; gx > CX; gx -= 30)
    for (int16_t gy = CY; gy < CY + CH; gy += 3) d->setPixel(gx + x, gy + y);
  int16_t px = -1, py = 0;
  for (int16_t i = 0; i < CW; i++) {
    if (!s[i]) { px = -1; continue; }  // gap: break the line
    int16_t yy = CY + CH - 1 - (int16_t)lroundf((s[i] - lo) / (hi - lo) * (CH - 1));
    int16_t xx = CX + i;
    if (px >= 0) d->drawLine(px + x, py + y, xx + x, yy + y);
    else d->setPixel(xx + x, yy + y);
    px = xx;
    py = yy;
  }
}

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  float hPa = 0;
  bool fromSensor = false;
  if (!pressureHistory.latest(hPa, nullptr, &fromSensor)) {
#if WITH_SENSORS
    if (!indoor.hasP) return;
    hPa = indoor.hPa;  // no time yet: value only
    fromSensor = true;
#else
    return;
#endif
  }
  String val = cfg.fahrenheit ? String(toUnit(hPa), 2) : String(hPa, 1);
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->setFont(FONT_16);
  d->drawString(x, y, val);
  int16_t w = d->getStringWidth(val);
  d->setFont(FONT_10);
  d->drawString(x + w + 3, y + 5, cfg.fahrenheit ? "inHg" : "hPa");

  d->setTextAlignment(TEXT_ALIGN_RIGHT);
  float dh;
  const char *word = fromSensor ? "sensor" : "model";
  if (pressureHistory.change(180, dh)) {
    float du = toUnit(dh);
    String t = (du >= 0 ? "+" : "") + String(du, cfg.fahrenheit ? 2 : 1) + "/3h";
    // Not at y - 1: the library shifts text that starts above the screen by most of a
    // character row, so only a sliver of it showed. The glyphs use rows 3-9 anyway.
    d->drawString(127 + x, y, t);
    drawArrow(d, 127 - d->getStringWidth(t) - 9 + x, y, dh);
    if (dh <= -6) word = "falling fast";  // rule of thumb: 6 hPa in 3 h
    else if (dh >= 6) word = "rising fast";
  }
  d->drawString(127 + x, y + 9, word);
  drawChart(d, x, y);
}

static bool available() {
  float p;
  if (pressureHistory.latest(p)) return true;
#if WITH_SENSORS
  return indoor.hasP;
#else
  return false;
#endif
}

extern const Page PAGE_PRESSURE = {"pressure", "Pressure, last 12 h", draw, available, true};
#endif

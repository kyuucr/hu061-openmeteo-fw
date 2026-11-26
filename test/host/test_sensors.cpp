// Host test for sensor_math and pressure_history (no hardware needed).
// Build and run from the repository root:
//   g++ -std=c++17 -Wall -Ihu061_weather_clock -o test/host/test_sensors test/host/test_sensors.cpp
//       hu061_weather_clock/sensor_math.cpp hu061_weather_clock/pressure_history.cpp
//   test/host/test_sensors
#include <math.h>
#include <stdio.h>

#include "pressure_history.h"
#include "sensor_math.h"

static int fails = 0;
static void check(bool ok, const char *what, double got, double want) {
  printf("%s %-52s got %.3f want %.3f\n", ok ? "ok  " : "FAIL", what, got, want);
  if (!ok) fails++;
}
static void near(const char *what, double got, double want, double tol) {
  check(fabs(got - want) <= tol, what, got, want);
}

// Bosch's floating-point humidity formula (BME280 datasheet 8.1), to cross-check the
// integer one used in the firmware.
static double bmeHumDouble(const Bmx280Calib &c, int32_t adcH, int32_t tFine) {
  double v = tFine - 76800.0;
  v = (adcH - (c.H4 * 64.0 + c.H5 / 16384.0 * v)) *
      (c.H2 / 65536.0 * (1.0 + c.H6 / 67108864.0 * v * (1.0 + c.H3 / 67108864.0 * v)));
  v = v * (1.0 - c.H1 * v / 524288.0);
  return v < 0 ? 0 : (v > 100 ? 100 : v);
}

static void testBmx() {
  // BMP280 datasheet 3.12, worked example.
  const uint8_t raw[24] = {
      0x70, 0x6B,  // T1 27504
      0x43, 0x67,  // T2 26435
      0x18, 0xFC,  // T3 -1000
      0x7D, 0x8E,  // P1 36477
      0x43, 0xD6,  // P2 -10685
      0xD0, 0x0B,  // P3 3024
      0x27, 0x0B,  // P4 2855
      0x8C, 0x00,  // P5 140
      0xF9, 0xFF,  // P6 -7
      0x8C, 0x3C,  // P7 15500
      0xF8, 0xC6,  // P8 -14600
      0x70, 0x17,  // P9 6000
  };
  Bmx280Calib c{};
  bmxParseCalibTP(raw, c);
  check(c.T1 == 27504 && c.T3 == -1000 && c.P6 == -7 && c.P9 == 6000, "calibration parsed", c.T2, 26435);
  int32_t tf = bmxTFine(c, 519888);
  near("BMP280 example: temperature 25.08 C", bmxTempC(tf), 25.08, 0.005);
  // The 32-bit formula is good to a few Pa (0.0x hPa); the screen shows 0.1 hPa.
  near("BMP280 example: pressure 100653 Pa (32-bit, +-5 Pa)", bmxPressurePa(c, 415148, tf), 100653.27, 5.0);

  // BME280 humidity calibration bytes as on a real chip (0xA1, 0xE1..0xE7).
  const uint8_t e[7] = {0x6A, 0x01, 0x00, 0x13, 0x2A, 0x03, 0x1E};  // H2 362, H3 0, H4 314, H5 50, H6 30
  bmxParseCalibH(75, e, c);
  check(c.H2 == 362 && c.H4 == 314 && c.H5 == 50 && c.H6 == 30, "humidity calibration parsed (H4 314)", c.H4, 314);
  const int32_t adcs[] = {20000, 28000, 34000};
  for (int32_t adcH : adcs) {
    double want = bmeHumDouble(c, adcH, tf);
    char what[64];
    snprintf(what, sizeof what, "BME280 humidity int vs float, adc %d", (int)adcH);
    near(what, bmxHumidity(c, adcH, tf), want, 0.1);
  }
}

static void testAht20() {
  const uint8_t v[2] = {0xBE, 0xEF};
  check(aht20Crc(v, 2) == 0x92, "CRC-8 0x31 test vector BEEF -> 92", aht20Crc(v, 2), 0x92);
  // 50 %RH (0x80000) and 25 C (0x60000)
  uint8_t d[6] = {0x1C, 0x80, 0x00, 0x06, 0x00, 0x00};
  float t, rh;
  bool ok = aht20Convert(d, t, rh);
  near("AHT20 raw -> 25.0 C", ok ? t : -99, 25.0, 0.01);
  near("AHT20 raw -> 50.0 %RH", ok ? rh : -99, 50.0, 0.01);
  d[0] = 0x9C;
  check(!aht20Convert(d, t, rh), "AHT20 busy bit -> no value", 0, 0);
}

static void testApprox() {
  double worst = 0;
  for (double x = 0.01; x < 3; x += 0.0037) worst = fmax(worst, fabs(lnApprox(x) - log(x)));
  near("lnApprox vs log, worst error 0.01..3", worst, 0, 2e-6);
  worst = 0;
  for (double x = -3; x < 3; x += 0.0037) worst = fmax(worst, fabs(expApprox(x) / exp(x) - 1));
  near("expApprox vs exp, worst relative error -3..3", worst, 0, 2e-6);
}

static void testComfort() {
  near("dew point 25 C 50 % = 13.9 C", dewPointC(25, 50), 13.86, 0.05);
  near("dew point 30 C 80 % = 26.2 C", dewPointC(30, 80), 26.17, 0.05);
  near("RH unchanged at same temperature", rhAtTemp(50, 25, 25), 50, 0.001);
  near("RH 50 % at 27 C -> 56.3 % at 25 C", rhAtTemp(50, 27, 25), 56.3, 0.2);
}

static void testIso() {
  // 2026-11-26 19:00 in Jakarta (UTC+7) = 12:00 UTC = 1795694400
  check(isoLocalToUnix("2026-11-26T19:00", 25200) == 1795694400u, "ISO local -> Unix (UTC+7)",
        isoLocalToUnix("2026-11-26T19:00", 25200), 1795694400.0);
  check(isoLocalToUnix("2024-02-29T00:00", 0) == 1709164800u, "ISO leap day", isoLocalToUnix("2024-02-29T00:00", 0),
        1709164800.0);
  check(isoLocalToUnix("garbage", 0) == 0, "bad text -> 0", 0, 0);
}

static const uint32_t T0 = 1795694400;  // a slot boundary (divisible by 360)
static float wave(uint32_t t) { return 1010 + 1.5f * sinf((t - T0) / 43200.0f * 2 * (float)M_PI); }

static void testHistory() {
  static PressureHistory h;
  float s[PressureHistory::N];

  // 13 h of sensor readings every 30 s: the oldest hour falls out.
  h.clear();
  for (uint32_t t = T0; t < T0 + 13 * 3600; t += 30) h.addSensor(t, wave(t));
  uint32_t now = T0 + 13 * 3600 - 30;
  check(h.series(now, s) == 120, "13 h of sensor data -> 120 slots filled", h.series(now, s), 120);
  float latest = 0, d = 0;
  bool fromSensor = false;
  h.latest(latest, nullptr, &fromSensor);
  near("latest = newest reading", latest, wave(now), 0.11);
  check(fromSensor, "latest is from the sensor", fromSensor, 1);
  h.change(180, d);
  near("3 h change", d, wave(now) - wave(now - 3 * 3600), 0.25);

  // Median removes a single spike inside a slot.
  h.clear();
  uint32_t t1 = T0 + 360 * 10;
  const float rd[] = {1010.0f, 1010.2f, 1030.0f, 1010.1f, 1010.1f};
  for (int i = 0; i < 5; i++) h.addSensor(t1 + i * 30, rd[i]);
  h.latest(latest);
  near("median ignores a 1030 hPa spike", latest, 1010.1, 0.001);

  // Model backfill: 12 h of hourly model data, then 30 min of sensor data.
  h.clear();
  uint32_t mt[13];
  float mv[13];
  uint32_t end = T0 + 12 * 3600;
  for (int i = 0; i < 13; i++) { mt[i] = end - (12 - i) * 3600; mv[i] = wave(mt[i]); }
  h.setModel(mt, mv, 13, 0.0f);
  check(h.series(end, s) == 120, "model alone fills the 12 h chart", h.series(end, s), 120);
  h.latest(latest, nullptr, &fromSensor);
  check(!fromSensor, "model-only latest is marked as model", fromSensor, 0);
  for (uint32_t t = end; t < end + 1800; t += 30) h.addSensor(t, wave(t) + 0.8f);  // sensor reads 0.8 high
  h.latest(latest, nullptr, &fromSensor);
  check(fromSensor, "sensor takes over", fromSensor, 1);
  // Next weather update with the learned offset: earlier model slots move, sensor slots stay.
  h.setModel(mt, mv, 13, 0.8f);
  h.series(end + 1800, s);
  near("backfill shifted by the offset (oldest slot)", s[5], wave(end + 1800 - 114 * 360) + 0.8, 0.15);
  // s[119] is the slot of `now` (no reading yet); s[118] holds readings end+1440..end+1770.
  near("sensor slot not overwritten by the model", s[118], wave(end + 1605) + 0.8, 0.15);

  // A gap (clock was off): slots in between are empty, older data stays.
  h.clear();
  for (uint32_t t = T0; t < T0 + 3600; t += 30) h.addSensor(t, 1010);
  for (uint32_t t = T0 + 4 * 3600; t < T0 + 5 * 3600; t += 30) h.addSensor(t, 1012);
  int filled = h.series(T0 + 5 * 3600 - 30, s);
  check(filled == 20, "1 h + 3 h gap + 1 h -> 20 slots filled", filled, 20);
  check(!h.change(180, d), "no 3 h change across the gap", 0, 0);
}

int main() {
  testBmx();
  testAht20();
  testApprox();
  testComfort();
  testIso();
  testHistory();
  printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
  return fails != 0;
}

#include "sensor_math.h"

#include <math.h>
#include <string.h>

// Small ln/exp (about 1e-6 relative error in the ranges used here). The libm versions
// cost ~1.4 KB of flash, which the OTA budget can't spare.
float lnApprox(float x) {
  if (!(x > 0)) return NAN;
  uint32_t b;
  memcpy(&b, &x, 4);
  int e = (int)((b >> 23) & 0xFF) - 127;
  b = (b & 0x007FFFFF) | 0x3F800000;  // mantissa as a float in [1, 2)
  float m;
  memcpy(&m, &b, 4);
  float t = (m - 1) / (m + 1), t2 = t * t;  // ln m = 2 atanh t, |t| <= 1/3
  return e * 0.69314718f + 2 * t * (1 + t2 * (1.0f / 3 + t2 * (1.0f / 5 + t2 * (1.0f / 7 + t2 / 9))));
}

float expApprox(float x) {
  if (x > 80) return INFINITY;
  if (x < -80) return 0;
  int k = (int)floorf(x * 1.44269504f + 0.5f);  // x = k ln2 + r, |r| <= ln2 / 2
  float r = x - k * 0.69314718f;
  float er = 1 + r * (1 + r * (0.5f + r * (1.0f / 6 + r * (1.0f / 24 + r * (1.0f / 120 + r / 720)))));
  uint32_t b = (uint32_t)(k + 127) << 23;  // 2^k
  float p;
  memcpy(&p, &b, 4);
  return er * p;
}

static uint16_t u16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static int16_t s16(const uint8_t *p) { return (int16_t)u16(p); }

void bmxParseCalibTP(const uint8_t r[24], Bmx280Calib &c) {
  c.T1 = u16(r + 0); c.T2 = s16(r + 2); c.T3 = s16(r + 4);
  c.P1 = u16(r + 6); c.P2 = s16(r + 8); c.P3 = s16(r + 10); c.P4 = s16(r + 12);
  c.P5 = s16(r + 14); c.P6 = s16(r + 16); c.P7 = s16(r + 18); c.P8 = s16(r + 20);
  c.P9 = s16(r + 22);
}

void bmxParseCalibH(uint8_t a1, const uint8_t e[7], Bmx280Calib &c) {
  c.H1 = a1;
  c.H2 = s16(e + 0);
  c.H3 = e[2];
  c.H4 = (int16_t)((int8_t)e[3] * 16 | (e[4] & 0x0F));  // 0xE4[11:4] 0xE5[3:0]
  c.H5 = (int16_t)((int8_t)e[5] * 16 | (e[4] >> 4));    // 0xE6[11:4] 0xE5[7:4]
  c.H6 = (int8_t)e[6];
}

// BMP280 datasheet 3.11.3 / BME280 datasheet 4.2.3
int32_t bmxTFine(const Bmx280Calib &c, int32_t adcT) {
  int32_t v1 = ((((adcT >> 3) - ((int32_t)c.T1 << 1))) * ((int32_t)c.T2)) >> 11;
  int32_t v2 = (((((adcT >> 4) - ((int32_t)c.T1)) * ((adcT >> 4) - ((int32_t)c.T1))) >> 12) *
                ((int32_t)c.T3)) >> 14;
  return v1 + v2;
}

float bmxTempC(int32_t tFine) { return ((tFine * 5 + 128) >> 8) / 100.0f; }

// 32-bit version (BMP280 datasheet 8.2), 1 Pa resolution: avoids 64-bit division code.
float bmxPressurePa(const Bmx280Calib &c, int32_t adcP, int32_t tFine) {
  int32_t v1 = (tFine >> 1) - 64000;
  int32_t v2 = (((v1 >> 2) * (v1 >> 2)) >> 11) * (int32_t)c.P6;
  v2 = v2 + ((v1 * (int32_t)c.P5) << 1);
  v2 = (v2 >> 2) + ((int32_t)c.P4 << 16);
  v1 = ((((int32_t)c.P3 * (((v1 >> 2) * (v1 >> 2)) >> 13)) >> 3) + (((int32_t)c.P2 * v1) >> 1)) >> 18;
  v1 = ((32768 + v1) * (int32_t)c.P1) >> 15;
  if (v1 == 0) return NAN;  // avoid division by zero
  uint32_t p = ((uint32_t)(1048576 - adcP) - (v2 >> 12)) * 3125;
  if (p < 0x80000000) p = (p << 1) / (uint32_t)v1;
  else p = (p / (uint32_t)v1) * 2;
  v1 = ((int32_t)c.P9 * (int32_t)(((p >> 3) * (p >> 3)) >> 13)) >> 12;
  v2 = ((int32_t)(p >> 2) * (int32_t)c.P8) >> 13;
  return (float)(uint32_t)((int32_t)p + ((v1 + v2 + c.P7) >> 4));
}

float bmxHumidity(const Bmx280Calib &c, int32_t adcH, int32_t tFine) {
  int32_t v = tFine - 76800;
  v = (((((adcH << 14) - (((int32_t)c.H4) << 20) - (((int32_t)c.H5) * v)) + 16384) >> 15) *
       (((((((v * ((int32_t)c.H6)) >> 10) * (((v * ((int32_t)c.H3)) >> 11) + 32768)) >> 10) +
          2097152) * ((int32_t)c.H2) + 8192) >> 14));
  v = v - (((((v >> 15) * (v >> 15)) >> 7) * ((int32_t)c.H1)) >> 4);
  v = v < 0 ? 0 : v;
  v = v > 419430400 ? 419430400 : v;
  return (uint32_t)(v >> 12) / 1024.0f;
}

uint8_t aht20Crc(const uint8_t *data, uint8_t len) {
  uint8_t crc = 0xFF;
  for (uint8_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t b = 0; b < 8; b++) crc = crc & 0x80 ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}

bool aht20Convert(const uint8_t d[6], float &tempC, float &rh) {
  if (d[0] & 0x80) return false;  // still measuring
  uint32_t h = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
  uint32_t t = (((uint32_t)d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
  rh = h * 100.0f / 1048576.0f;
  tempC = t * 200.0f / 1048576.0f - 50.0f;
  return true;
}

static float magnusGamma(float t, float rh) {
  return lnApprox(rh / 100.0f) + 17.62f * t / (243.12f + t);
}

float dewPointC(float t, float rh) {
  if (rh <= 0) return NAN;
  float g = magnusGamma(t, rh);
  return 243.12f * g / (17.62f - g);
}

float rhAtTemp(float rh, float tMeas, float tTrue) {
  // Saturation vapour pressure ratio (Magnus); the water content stays the same.
  float r = rh * expApprox(17.62f * tMeas / (243.12f + tMeas) - 17.62f * tTrue / (243.12f + tTrue));
  return r < 0 ? 0 : (r > 100 ? 100 : r);
}

// Sensor formulas with no hardware access, so they can be tested on the PC
// (test/host/test_sensors.cpp). Formulas from the Bosch BMP280 / BME280 and
// Aosong AHT20 datasheets.
#pragma once
#include <stdint.h>

// ---- BMP280 / BME280 (same temperature and pressure part)
struct Bmx280Calib {
  uint16_t T1; int16_t T2, T3;
  uint16_t P1; int16_t P2, P3, P4, P5, P6, P7, P8, P9;
  // BME280 only
  uint8_t H1; int16_t H2; uint8_t H3; int16_t H4, H5; int8_t H6;
};
// Calibration registers 0x88..0x9F (24 bytes, little endian) -> T1..P9.
void bmxParseCalibTP(const uint8_t r[24], Bmx280Calib &c);
// BME280 humidity calibration: 0xA1 (1 byte) and 0xE1..0xE7 (7 bytes).
void bmxParseCalibH(uint8_t a1, const uint8_t e1[7], Bmx280Calib &c);
// Datasheet integer compensation. tFine links the three.
int32_t bmxTFine(const Bmx280Calib &c, int32_t adcT);
float bmxTempC(int32_t tFine);
float bmxPressurePa(const Bmx280Calib &c, int32_t adcP, int32_t tFine);  // NAN if invalid
float bmxHumidity(const Bmx280Calib &c, int32_t adcH, int32_t tFine);    // %RH

// ---- AHT20
uint8_t aht20Crc(const uint8_t *data, uint8_t len);  // CRC-8, poly 0x31, init 0xFF
// 6 bytes after the status byte layout: status, 5 data bytes. Returns false if busy.
bool aht20Convert(const uint8_t d[6], float &tempC, float &rh);

// ---- general
float lnApprox(float x);   // replaces logf / expf (saves ~1.4 KB flash)
float expApprox(float x);
float dewPointC(float tempC, float rh);                    // Magnus formula
// RH measured at tMeas, expressed at tTrue (same water content): used with the
// temperature offset setting.
float rhAtTemp(float rh, float tMeas, float tTrue);

// Provider: indoor sensors on the I2C bus shared with the OLED.
//  - AHT20 (0x38): temperature + humidity
//  - BMP280 / BME280 (0x76 or 0x77): pressure (+ humidity on a BME280), temperature as a last resort
// Each value comes from the best chip found (SPEC §4.2). Measures every 30 s in two
// steps (start, then read ~100 ms later), so the display never waits for a conversion.
#include "pages_config.h"
#if WITH_SENSORS
#include <Wire.h>

#include "app.h"
#include "config.h"
#include "pages.h"
#include "pressure.h"
#include "sensor_math.h"
#include "sensors.h"

Indoor indoor;

static const uint32_t READ_EVERY_MS = 30000;
static const uint32_t CONVERT_MS = 100;      // AHT20 needs 80 ms, BMP280 at x16 about 45 ms
static const uint32_t STALE_MS = 150000;     // values older than this are not shown
static const uint32_t REPROBE_MS = 300000;   // look again for missing chips every 5 min
static const uint32_t BUS_SENSOR_HZ = 400000;  // sensors are specified up to 400 kHz
static const uint32_t BUS_DISPLAY_HZ = 700000; // SSD1306Wire's default, restored afterwards
static const uint8_t MAX_FAILS = 5;          // consecutive failed reads before a chip counts as gone

// ---------------------------------------------------------------- bus helpers
static bool writeBytes(uint8_t addr, const uint8_t *b, uint8_t n) {
  Wire.beginTransmission(addr);
  Wire.write(b, n);
  return Wire.endTransmission() == 0;
}

static bool readBytes(uint8_t addr, uint8_t *b, uint8_t n) {
  if (Wire.requestFrom(addr, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) b[i] = Wire.read();
  return true;
}

static bool readRegs(uint8_t addr, uint8_t reg, uint8_t *b, uint8_t n) {
  return writeBytes(addr, &reg, 1) && readBytes(addr, b, n);
}

static bool writeReg(uint8_t addr, uint8_t reg, uint8_t v) {
  uint8_t b[2] = {reg, v};
  return writeBytes(addr, b, 2);
}

// ---------------------------------------------------------------- AHT20
#if WITH_SENSOR_AHT20
static const uint8_t AHT_ADDR = 0x38;
static bool ahtFound = false;
static uint8_t ahtFails = 0;
static float ahtT, ahtRH;  // last raw reading

static bool ahtProbe() {
  uint8_t st;
  if (!readBytes(AHT_ADDR, &st, 1)) return false;
  if (!(st & 0x08)) {  // not calibrated yet: send the init command
    const uint8_t init[3] = {0xBE, 0x08, 0x00};
    if (!writeBytes(AHT_ADDR, init, 3)) return false;
    delay(10);
  }
  return true;
}

static void ahtStart() {
  const uint8_t trig[3] = {0xAC, 0x33, 0x00};
  if (!writeBytes(AHT_ADDR, trig, 3)) ahtFails++;
}

static bool ahtRead() {
  uint8_t d[7];
  float t, rh;
  if (readBytes(AHT_ADDR, d, 7) && aht20Crc(d, 6) == d[6] && aht20Convert(d, t, rh)) {
    ahtT = t;
    ahtRH = rh;
    ahtFails = 0;
    return true;
  }
  ahtFails++;
  return false;
}
#endif

// ---------------------------------------------------------------- BMP280 / BME280
#if WITH_SENSOR_BMX280
static uint8_t bmxAddr = 0;    // 0 = not found
static bool bmxIsBme = false;
static uint8_t bmxFails = 0;
static Bmx280Calib bmxCal;
static float bmxT, bmxPa, bmxRH;

static bool bmxProbe() {
  const uint8_t addrs[2] = {0x76, 0x77};
  for (uint8_t a : addrs) {
    uint8_t id;
    if (!readRegs(a, 0xD0, &id, 1)) continue;
    bool bme = id == 0x60;
    if (!bme && id != 0x58 && id != 0x57 && id != 0x56) continue;  // 0x56/0x57: BMP280 samples
    uint8_t tp[24];
    if (!readRegs(a, 0x88, tp, 24)) continue;
    bmxParseCalibTP(tp, bmxCal);
    if (bme) {
      uint8_t a1, e[7];
      if (!readRegs(a, 0xA1, &a1, 1) || !readRegs(a, 0xE1, e, 7)) continue;
      bmxParseCalibH(a1, e, bmxCal);
    }
    writeReg(a, 0xF5, 0x00);  // no IIR filter (the history takes medians), no standby
    bmxAddr = a;
    bmxIsBme = bme;
    return true;
  }
  return false;
}

static void bmxStart() {
  bool ok = true;
  if (bmxIsBme) ok = writeReg(bmxAddr, 0xF2, 0x01);  // humidity x1 (applies on the next 0xF4 write)
  // temperature x2, pressure x16, forced mode (one measurement, then sleep)
  ok = ok && writeReg(bmxAddr, 0xF4, (0b010 << 5) | (0b101 << 2) | 0b01);
  if (!ok) bmxFails++;
}

// Returns 1 = read, 0 = still measuring, -1 = failed.
static int bmxRead() {
  uint8_t st;
  if (!readRegs(bmxAddr, 0xF3, &st, 1)) { bmxFails++; return -1; }
  if (st & 0x08) return 0;
  uint8_t d[8];
  if (!readRegs(bmxAddr, 0xF7, d, bmxIsBme ? 8 : 6)) { bmxFails++; return -1; }
  int32_t adcP = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
  int32_t adcT = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
  if (adcT == 0x80000 || adcP == 0x80000) { bmxFails++; return -1; }  // measurement skipped
  int32_t tf = bmxTFine(bmxCal, adcT);
  bmxT = bmxTempC(tf);
  bmxPa = bmxPressurePa(bmxCal, adcP, tf);
  if (bmxIsBme) bmxRH = bmxHumidity(bmxCal, ((int32_t)d[6] << 8) | d[7], tf);
  if (isnan(bmxPa)) { bmxFails++; return -1; }
  bmxFails = 0;
  return 1;
}
#endif

// ---------------------------------------------------------------- provider
static uint8_t phase = 0;            // 0 = start next measurement, 1 = read it
static unsigned long nextAt = 0;
static unsigned long startedAt = 0;  // millis() when the current measurement was started
static unsigned long lastProbe = 0;
static unsigned long tRead = 0, rhRead = 0, pRead = 0;  // millis() of the last value of each kind

static bool allFound() {
  bool ok = true;
#if WITH_SENSOR_AHT20
  ok = ok && ahtFound;
#endif
#if WITH_SENSOR_BMX280
  ok = ok && bmxAddr;
#endif
  return ok;
}

static bool anyFound() {
  bool any = false;
#if WITH_SENSOR_AHT20
  any = any || ahtFound;
#endif
#if WITH_SENSOR_BMX280
  any = any || bmxAddr;
#endif
  return any;
}

String sensorsFound() {
  String s;
#if WITH_SENSOR_AHT20
  if (ahtFound) s = "AHT20";
#endif
#if WITH_SENSOR_BMX280
  if (bmxAddr) {
    if (s.length()) s += ", ";
    s += String(bmxIsBme ? "BME280" : "BMP280") + " @0x" + String(bmxAddr, HEX);
  }
#endif
  return s.length() ? s : String("none");
}

static void probe() {
  lastProbe = millis();
#if WITH_SENSOR_AHT20
  if (!ahtFound) ahtFound = ahtProbe();
#endif
#if WITH_SENSOR_BMX280
  if (!bmxAddr) bmxProbe();
#endif
}

// Picks the best chip for each value, applies the temperature offset.
static void combine() {
  unsigned long now = millis();
  float off = cfg.tempOffset / 10.0f;
  bool t = false, rh = false;
  float rawT = 0, rawRH = 0, rhChipT = 0;
#if WITH_SENSOR_AHT20
  if (ahtFound && tRead && now - tRead < STALE_MS) {
    rawT = ahtT; t = true;
    rawRH = ahtRH; rhChipT = ahtT; rh = true;
  }
#endif
#if WITH_SENSOR_BMX280
  if (bmxAddr && pRead && now - pRead < STALE_MS) {
    if (!t) { rawT = bmxT; t = true; }  // last resort: often next to the board's regulator
    if (!rh && bmxIsBme) { rawRH = bmxRH; rhChipT = bmxT; rh = true; }
    indoor.hPa = bmxPa / 100.0f;
  }
#endif
  indoor.hasT = t;
  indoor.hasRH = rh;
  indoor.hasP = now - pRead < STALE_MS && pRead;
  if (t) indoor.tempC = rawT + off;
  if (rh) indoor.rh = off == 0 ? rawRH : rhAtTemp(rawRH, rhChipT, rhChipT + off);
}

static void begin() {
  Wire.setClock(BUS_SENSOR_HZ);
  probe();
  Wire.setClock(BUS_DISPLAY_HZ);
  Serial.printf("sensors: %s\n", sensorsFound().c_str());
}

static bool due() { return (long)(millis() - nextAt) >= 0; }

static void run(bool) {
  Wire.setClock(BUS_SENSOR_HZ);
  if (phase == 0) {
    if (!allFound() && millis() - lastProbe > REPROBE_MS) probe();
#if WITH_SENSOR_AHT20
    if (ahtFound) ahtStart();
#endif
#if WITH_SENSOR_BMX280
    if (bmxAddr) bmxStart();
#endif
    phase = anyFound() ? 1 : 0;
    startedAt = millis();
    nextAt = startedAt + (phase ? CONVERT_MS : READ_EVERY_MS);
  } else {
    bool retry = false, newP = false;
#if WITH_SENSOR_AHT20
    if (ahtFound && ahtRead()) tRead = rhRead = millis();
    if (ahtFound && ahtFails >= MAX_FAILS) { ahtFound = false; ahtFails = 0; }
#endif
#if WITH_SENSOR_BMX280
    if (bmxAddr) {
      int r = bmxRead();
      if (r == 1) {
        pRead = millis();
        newP = true;
#if !WITH_SENSOR_AHT20
        tRead = pRead;
#endif
      } else if (r == 0 && millis() - startedAt < 300) {
        retry = true;  // still converting: look again shortly (gives up after 300 ms)
      }
      if (bmxFails >= MAX_FAILS) { bmxAddr = 0; bmxFails = 0; }
    }
#endif
    if (retry) {
      nextAt = millis() + 20;
    } else {
      phase = 0;
      nextAt = millis() + READ_EVERY_MS - CONVERT_MS;
      combine();
      if (indoor.hasT || indoor.hasP) indoor.readAt = millis();
      if (newP && indoor.hasP) pressureAddSensor(indoor.hPa);
    }
  }
  Wire.setClock(BUS_DISPLAY_HZ);
}

extern const Provider PROVIDER_SENSORS = {"sensors", begin, due, run};
#endif

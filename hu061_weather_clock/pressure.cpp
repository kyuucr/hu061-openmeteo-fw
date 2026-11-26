#include "pressure.h"
#if WITH_PAGE_PRESSURE
#include <time.h>

#include "app.h"
#include "sensors.h"

PressureHistory pressureHistory;

// Sensor minus model, averaged over the weather updates (the sensor's absolute error is
// about ±1 hPa; the model's grid cell is not the exact spot either). Used to shift the
// model backfill so it joins the sensor data without a step.
static float offset = 0;
static bool offsetKnown = false;

bool pressureOffset(float &hPa) {
  hPa = offset;
  return offsetKnown;
}

void pressureAddSensor(float hPa) {
  if (timeSynced) pressureHistory.addSensor(time(nullptr), hPa);
}

void pressureOnWeather() {
  if (!weather.valid || !weather.hourlyCount) return;
#if WITH_SENSORS
  if (indoor.hasP && weather.pressure > 0) {
    float d = indoor.hPa - weather.pressure;
    offset = offsetKnown ? offset + 0.25f * (d - offset) : d;  // slow average
    offsetKnown = true;
  }
#endif
  // The 13 hourly values, plus "now" (15-minute model step) when it is newer.
  uint32_t t[14];
  float p[14];
  uint8_t n = weather.hourlyCount;
  memcpy(t, weather.hourlyAt, n * sizeof(uint32_t));
  memcpy(p, weather.hourlyPressure, n * sizeof(float));
  if (weather.pressure > 0 && weather.pressureAt > t[n - 1]) {
    t[n] = weather.pressureAt;
    p[n++] = weather.pressure;
  }
  pressureHistory.setModel(t, p, n, offsetKnown ? offset : 0);
}
#endif

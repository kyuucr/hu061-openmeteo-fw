// Indoor sensors on the I2C bus shared with the OLED (provider_sensors.cpp).
// Every value comes from the best chip found for it (AHT20 for temperature and
// humidity, BMP280/BME280 for pressure); see SPEC §4.2.
#pragma once
#include <Arduino.h>

#include "pages_config.h"

struct Indoor {
  bool hasT = false, hasRH = false, hasP = false;  // a recent reading exists
  float tempC = 0;      // with the temperature offset applied
  float rh = 0;         // recalculated for the corrected temperature
  float hPa = 0;        // station pressure
  unsigned long readAt = 0;  // millis() of the last good reading
};

#if WITH_SENSORS
extern Indoor indoor;
String sensorsFound();  // e.g. "AHT20, BMP280 @0x76" or "none"
#endif

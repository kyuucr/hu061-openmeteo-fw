// Build options. Which pages are built into the firmware. Set a page to 0 to leave it out completely
// (it then uses no flash). Pages that are built in can still be switched on/off and
// reordered on the settings web page.
//
// PlatformIO users can also override these with build flags, e.g. -DWITH_PAGE_FORECAST=0.
#pragma once

#ifndef WITH_PAGE_CLOCK
#define WITH_PAGE_CLOCK 1     // date + time
#endif

#ifndef WITH_PAGE_WEATHER_COMPACT
#define WITH_PAGE_WEATHER_COMPACT 1  // current weather (big) + tomorrow (Open-Meteo)
#endif

#ifndef WITH_PAGE_WEATHER
#define WITH_PAGE_WEATHER 1   // current weather, v1.0.0 layout (Open-Meteo), off by default
#endif

#ifndef WITH_PAGE_FORECAST
#define WITH_PAGE_FORECAST 1  // 3-day forecast (Open-Meteo), off by default
#endif

#ifndef WITH_PAGE_PRESSURE
#define WITH_PAGE_PRESSURE 1  // 12 h pressure chart: sensor if fitted, else Open-Meteo
#endif

// ---- Indoor sensors (I2C, on the OLED's SDA/SCL). Each driver costs flash only if built.
#ifndef WITH_SENSOR_AHT20
#define WITH_SENSOR_AHT20 1   // AHT20 (0x38): temperature + humidity
#endif

#ifndef WITH_SENSOR_BMX280
#define WITH_SENSOR_BMX280 1  // BMP280 / BME280 (0x76 / 0x77): pressure (+ humidity on a BME280)
#endif

#define WITH_SENSORS (WITH_SENSOR_AHT20 || WITH_SENSOR_BMX280)

#ifndef WITH_PAGE_INDOOR
#define WITH_PAGE_INDOOR WITH_SENSORS  // indoor temperature + humidity; needs a sensor driver
#endif

#ifndef WITH_PAGE_PUSH
#define WITH_PAGE_PUSH 1      // /api/push + the `claude` page + 2 pages for other pushed data
#endif

// ---- Network
#ifndef WITH_HTTPS
#define WITH_HTTPS 1          // 0 = plain HTTP to Open-Meteo: ~70 KB less flash, ~20 KB more free heap
#endif

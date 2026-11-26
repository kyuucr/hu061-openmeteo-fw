// Pressure history for the `pressure` page: sensor if one is fitted, else Open-Meteo
// (SPEC §4.4). The history itself is pressure_history.h.
#pragma once
#include "pages_config.h"

#if WITH_PAGE_PRESSURE
#include "pressure_history.h"

extern PressureHistory pressureHistory;
void pressureAddSensor(float hPa);  // a sensor reading (station pressure, hPa)
void pressureOnWeather();           // after each successful weather update
bool pressureOffset(float &hPa);    // learned (sensor - model), if known
#else
inline void pressureAddSensor(float) {}
inline void pressureOnWeather() {}
#endif

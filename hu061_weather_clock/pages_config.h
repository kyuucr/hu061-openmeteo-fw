// Which pages are built into the firmware. Set a page to 0 to leave it out completely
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

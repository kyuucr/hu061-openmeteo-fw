// Shared state between the display, the pages, the web settings page and the main loop.
#pragma once
#include <Arduino.h>
#include <OLEDDisplayUi.h>
#include <SSD1306Wire.h>

#include "version.h"
#include "weather.h"

extern SSD1306Wire display;
extern OLEDDisplayUi ui;

// Fonts: use these instead of ArialMT_Plain_* / Meteocons_*. The font arrays are `const`
// in headers, so every .cpp file that names one directly gets its own copy in flash
// (up to ~9 KB each). These pointers are defined once, in display.cpp.
extern const uint8_t *const FONT_10;   // ArialMT_Plain_10
extern const uint8_t *const FONT_16;   // ArialMT_Plain_16
extern const uint8_t *const FONT_24;   // ArialMT_Plain_24
extern const uint8_t *const ICONS_21;  // Meteocons_Plain_21
extern const uint8_t *const ICONS_36;  // Meteocons_Plain_36

// provider_openmeteo.cpp
extern Weather weather;
extern String lastError;         // "" when the last weather update worked

// main (.ino)
extern bool timeSynced;
void applyLocationTimezone();     // re-apply tz after settings/weather change

// display.cpp
void setupUi();
String unitSuffix();             // "°C" / "°F"
void drawMessage(const String &l1, const String &l2 = "", const String &l3 = "", const String &l4 = "");
void drawProgress(int percent, const String &label);
void drawWeatherMissing(OLEDDisplay *d, int16_t x, int16_t y);  // "Waiting for weather" / "No location"
void showInfoScreen(unsigned long ms);  // IP / URL screen (long button press)
bool infoScreenActive();
void drawInfoScreen();

// web.cpp
void setupWeb();
void handleWeb();

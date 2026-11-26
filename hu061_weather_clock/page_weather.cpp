// Page: current weather (Open-Meteo provider).
#include "pages.h"
#if WITH_PAGE_WEATHER
#include "app.h"
#include "config.h"

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  if (!weather.valid) {
    d->setFont(FONT_10);
    d->setTextAlignment(TEXT_ALIGN_CENTER);
    d->drawString(64 + x, 10 + y, cfg.hasLocation ? "Waiting for weather..." : "No location set.");
    d->drawString(64 + x, 24 + y, cfg.hasLocation ? "" : "Long-press the button");
    d->drawString(64 + x, 36 + y, cfg.hasLocation ? "" : "for the settings page");
    return;
  }
  d->setFont(ICONS_36);
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  d->drawString(32 + x, y, wmoIcon(weather.code, weather.isDay));

  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->setFont(FONT_24);
  d->drawString(60 + x, 3 + y, String(weather.temp) + unitSuffix());
  d->setFont(FONT_10);
  d->drawString(62 + x, 26 + y, String(weather.feels) + unitSuffix() + " | " + String(weather.humidity) + "%");

  d->setTextAlignment(TEXT_ALIGN_CENTER);
  String wind = String(weather.wind) + (cfg.fahrenheit ? "mph" : "km/h");
  d->drawString(64 + x, 38 + y, String(wmoText(weather.code)) + " | " + wind);
}

// Always available: without data it tells the user what's missing.
extern const Page PAGE_WEATHER = {"weather", "Current weather", draw, nullptr, true};
#endif

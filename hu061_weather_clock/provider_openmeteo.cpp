// Provider: current weather + 3-day forecast from Open-Meteo (see weather.cpp).
// Feeds the weather and forecast pages, the bottom bar, and the "auto" time zone.
#include "app.h"
#include "config.h"
#include "pages.h"
#include "pressure.h"

Weather weather;
String lastError;
static unsigned long lastAttempt = 0;

static void updateWeather(bool showProgress) {
  lastAttempt = millis();
  if (!cfg.hasLocation) {
    lastError = "";  // not an error: the screens ask the user to set a location
    return;
  }
  if (showProgress) drawProgress(50, "Updating weather...");
  String err;
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok; attempt++) {
    ok = fetchWeather(cfg.lat, cfg.lon, cfg.fahrenheit, weather, err);
    if (!ok) {
      Serial.printf("weather update failed (%s), try %d\n", err.c_str(), attempt + 1);
      delay(500);
    }
  }
  lastError = ok ? "" : err;
  if (ok) {
    Serial.printf("weather: %d, code %d, %s (offset %ld)\n", weather.temp, weather.code,
                  weather.timezone.c_str(), weather.utcOffset);
    applyLocationTimezone();
    pressureOnWeather();
  }
  if (showProgress) drawProgress(100, ok ? "Done" : "Update failed");
}

// Normal interval, but retry after 5 min if the last update failed.
static bool due() {
  unsigned long interval = lastError.length() ? 5 * 60000UL : cfg.refreshMin * 60000UL;
  return millis() - lastAttempt > interval;
}

extern const Provider PROVIDER_OPENMETEO = {
    "openmeteo",
    [] { updateWeather(true); },  // first update at startup, with a progress bar
    due,
    [](bool) { updateWeather(false); },
};

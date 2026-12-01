// Provider: current weather + 3-day forecast from Open-Meteo (see weather.cpp).
// Feeds the weather and forecast pages, the bottom bar, and the "auto" time zone.
#include "app.h"
#include "config.h"
#include "pages.h"
#include "pressure.h"

Weather weather;
String lastError;
static unsigned long lastAttempt = 0;
static unsigned long retryMs = 0;  // wait before the next try while failures > 0
static uint8_t failures = 0;       // failed tries in a row

// Waits after the 1st, 2nd, 3rd failure, then every RETRY_S[3]. Open-Meteo answers
// "503 overloaded" in bursts, so quick tries in a row tend to fail together; spaced
// tries get through. Each wait is varied by +-25 % (hardware random numbers) so clocks
// and other clients that failed together don't all come back at the same moment.
static const uint16_t RETRY_S[] = {10, 30, 120, 300};

static unsigned long retryWait(uint8_t n) {
  uint32_t base = RETRY_S[n < 4 ? n - 1 : 3] * 1000UL;
  return base - base / 4 + ESP.random() % (base / 2 + 1);
}

static void updateWeather(bool showProgress) {
  lastAttempt = millis();
  if (!cfg.hasLocation) {
    lastError = "";  // not an error: the screens ask the user to set a location
    failures = 0;
    return;
  }
  if (showProgress) drawProgress(50, "Updating weather...");
  String err;
  bool ok = fetchWeather(cfg.lat, cfg.lon, cfg.fahrenheit, weather, err);
  if (ok) {
    failures = 0;
    lastError = "";
    Serial.printf("weather: %d, code %d, %s (offset %ld)\n", weather.temp, weather.code,
                  weather.timezone.c_str(), weather.utcOffset);
    applyLocationTimezone();
    pressureOnWeather();
  } else {
    if (failures < 255) failures++;
    retryMs = retryWait(failures);
    // One failed try is usually fixed by the next one 10 s later: warn ("!" in the
    // bottom bar, "Last error" on the settings page) from the second one in a row.
    if (failures >= 2) lastError = err;
    Serial.printf("weather update failed (%s), %u in a row, next try in %lu s\n", err.c_str(),
                  failures, retryMs / 1000);
  }
  if (showProgress) drawProgress(100, ok ? "Done" : "Update failed, will retry");
}

// The update interval from the settings, or the retry wait after a failure.
static bool due() {
  unsigned long wait = failures ? retryMs : cfg.refreshMin * 60000UL;
  return millis() - lastAttempt > wait;
}

extern const Provider PROVIDER_OPENMETEO = {
    "openmeteo",
    [] { updateWeather(true); },  // first update at startup, with a progress bar
    due,
    [](bool) { updateWeather(false); },
};

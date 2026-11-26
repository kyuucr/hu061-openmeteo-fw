// Page: current weather (big, left) + tomorrow (small, right). Open-Meteo provider.
//
//   [icon36] 27°C      | Fri
//            30° | 78% | [icon21]
//   Partly cloudy | 12km/h  24|31
#include "pages.h"
#if WITH_PAGE_WEATHER_COMPACT
#include <time.h>

#include "app.h"
#include "config.h"

static const int16_t SPLIT = 93;  // left part 0..91, divider at 93, tomorrow 94..127 (fits "88|106")

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  if (!weather.valid) {
    drawWeatherMissing(d, x, y);
    return;
  }
  // ---- now
  d->setFont(ICONS_36);
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  d->drawString(18 + x, y, wmoIcon(weather.code, weather.isDay));

  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->setFont(FONT_24);
  String t = String(weather.temp) + unitSuffix();
  if (38 + d->getStringWidth(t) > SPLIT - 2) t = String(weather.temp) + "°";  // e.g. "-12°C"
  d->drawString(38 + x, y, t);

  d->setFont(FONT_10);
  String fh = String(weather.feels) + "° | " + String(weather.humidity) + "%";
  if (38 + d->getStringWidth(fh) > SPLIT - 2) fh.replace(" ", "");  // "-18°|100%"
  d->drawString(38 + x, 26 + y, fh);

  // Condition, plus the wind if it still fits.
  String cond = wmoText(weather.code);
  String wind = String(weather.wind) + (cfg.fahrenheit ? "mph" : "km/h");
  String line = cond + " | " + wind;
  if (d->getStringWidth(line) > SPLIT - 2) line = cond;
  while (line.length() > 3 && d->getStringWidth(line) > SPLIT - 2) line.remove(line.length() - 1);
  d->drawString(x, 38 + y, line);

  // ---- tomorrow
  d->drawVerticalLine(SPLIT + x, y + 2, 46);
  const int16_t cx = SPLIT + 18 + x;  // centre of 94..127
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  char wd[8] = "Tmrw";
  if (timeSynced) {
    time_t tomorrow = time(nullptr) + 86400;
    strftime(wd, sizeof(wd), "%a", localtime(&tomorrow));
  }
  d->drawString(cx, y, wd);
  const DayForecast &tm = weather.days[1];
  d->setFont(ICONS_21);
  d->drawString(cx, 12 + y, wmoIcon(tm.code, true));
  d->setFont(FONT_10);
  d->drawString(cx, 36 + y, String(tm.tMin) + "|" + String(tm.tMax));
}

// Always available: without data it tells the user what's missing.
extern const Page PAGE_WEATHER_COMPACT = {"weather_compact", "Weather: now + tomorrow", draw, nullptr, true};
#endif

// Page: 3-day forecast (Open-Meteo provider).
#include "pages.h"
#if WITH_PAGE_FORECAST
#include "app.h"

// One column
static void drawDay(OLEDDisplay *d, int x, int y, const DayForecast &day) {
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  d->setFont(FONT_10);
  d->drawString(x + 20, y, day.date);
  d->setFont(ICONS_21);
  d->drawString(x + 20, y + 12, wmoIcon(day.code, true));
  d->setFont(FONT_10);
  d->drawString(x + 20, y + 34, String(day.tMin) + "|" + String(day.tMax));
}

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  for (int i = 0; i < 3; i++) drawDay(d, x + 44 * i, y, weather.days[i]);
}

static bool available() { return weather.valid; }

extern const Page PAGE_FORECAST = {"forecast", "3-day forecast", draw, available, false};
#endif

// Page: date + time.
#include "pages.h"
#if WITH_PAGE_CLOCK
#include <time.h>

#include "app.h"
#include "config.h"

static const char *WDAY[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  time_t now = time(nullptr);
  struct tm *t = localtime(&now);
  char buf[40];
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  d->setFont(FONT_16);
  if (!timeSynced) {
    d->drawString(64 + x, 5 + y, "Syncing time...");
    return;
  }
  snprintf(buf, sizeof(buf), "%04d-%02d-%02d  %s", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, WDAY[t->tm_wday]);
  d->drawString(64 + x, 5 + y, buf);
  d->setFont(FONT_24);
  if (cfg.clock12h) {
    int h = t->tm_hour % 12;
    snprintf(buf, sizeof(buf), "%d:%02d %s", h ? h : 12, t->tm_min, t->tm_hour < 12 ? "AM" : "PM");
  } else {
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t->tm_hour, t->tm_min, t->tm_sec);
  }
  d->drawString(64 + x, 22 + y, buf);
}

extern const Page PAGE_CLOCK = {"clock", "Date and time", draw, nullptr, true};
#endif

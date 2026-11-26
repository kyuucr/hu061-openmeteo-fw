// Display setup, full-screen messages and the bottom bar shared by all pages.
// The pages themselves are in page_*.cpp; see pages.h.
#include <ESP8266WiFi.h>
#include <time.h>

#include "app.h"
#include "config.h"
#include "fonts.h"
#include "pages.h"

SSD1306Wire display(0x3c, 0 /*SDA=GPIO0*/, 2 /*SCL=GPIO2*/);
OLEDDisplayUi ui(&display);

// OLEDDisplay's constructor sets the library's own copy of ArialMT_Plain_10 as the
// default font. Reuse that copy instead of linking a third one (saves 2.7 KB of flash).
// Taking the member pointer through a derived class is the legal way to read a
// protected member of an existing object.
struct DefaultFont : SSD1306Wire {
  static const uint8_t *of(OLEDDisplay &d) { return d.*(&DefaultFont::fontData); }
};
const uint8_t *const FONT_10 = DefaultFont::of(display);  // ArialMT_Plain_10
const uint8_t *const FONT_16 = ArialMT_Plain_16;
const uint8_t *const FONT_24 = ArialMT_Plain_24;
const uint8_t *const ICONS_21 = Meteocons_Plain_21;
const uint8_t *const ICONS_36 = Meteocons_Plain_36;

static unsigned long infoUntil = 0;

String unitSuffix() { return cfg.fahrenheit ? "°F" : "°C"; }

void drawMessage(const String &l1, const String &l2, const String &l3, const String &l4) {
  display.clear();
  display.setFont(FONT_10);
  display.setTextAlignment(TEXT_ALIGN_LEFT);
  display.drawString(0, 0, l1);
  display.drawString(0, 13, l2);
  display.drawString(0, 32, l3);
  display.drawString(0, 45, l4);
  display.display();
}

void drawProgress(int percent, const String &label) {
  display.clear();
  display.setTextAlignment(TEXT_ALIGN_CENTER);
  display.setFont(FONT_10);
  display.drawString(64, 10, label);
  display.drawProgressBar(2, 28, 124, 10, percent);
  display.display();
}

// Shared by the weather pages while there is no data yet.
void drawWeatherMissing(OLEDDisplay *d, int16_t x, int16_t y) {
  d->setFont(FONT_10);
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  if (cfg.hasLocation) {
    d->drawString(64 + x, 10 + y, "Waiting for weather...");
  } else {
    d->drawString(64 + x, 10 + y, "No location set.");
    d->drawString(64 + x, 24 + y, "Long-press the button");
    d->drawString(64 + x, 36 + y, "for the settings page");
  }
}

void showInfoScreen(unsigned long ms) { infoUntil = millis() + ms; }
bool infoScreenActive() { return infoUntil && (long)(millis() - infoUntil) < 0; }

void drawInfoScreen() {
  String status = lastError.length() ? "Last update failed" : (weather.valid ? "Weather OK" : "No data yet");
  drawMessage("Settings page:", "http://" + WiFi.localIP().toString(), "weatherclock.local",
              status + "  v" FW_VERSION);
}

// Bottom bar on every page: outdoor temperature on the clock page, the time elsewhere;
// the place name on the right ("!" in front when the last weather update failed).
static void drawOverlay(OLEDDisplay *d, OLEDDisplayUiState *) {
  d->setColor(WHITE);
  d->setFont(FONT_10);
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  if (strcmp(currentPageId(), "clock") == 0) {
    if (weather.valid) d->drawString(6, 54, String(weather.temp) + unitSuffix());
  } else if (timeSynced) {
    time_t now = time(nullptr);
    struct tm *t = localtime(&now);
    char buf[12];
    if (cfg.clock12h) {
      int h = t->tm_hour % 12;
      snprintf(buf, sizeof(buf), "%d:%02d%s", h ? h : 12, t->tm_min, t->tm_hour < 12 ? "a" : "p");
    } else {
      snprintf(buf, sizeof(buf), "%02d:%02d", t->tm_hour, t->tm_min);
    }
    d->drawString(6, 54, buf);
  }

  // Page dots (filled = current page), drawn here and not by OLEDDisplayUi, whose dots are
  // 12 px apart and centred: with 5+ pages they ran into the time and the place name.
  // Layout: time | dots | place, at least GAP px apart. The place (or the user's own name
  // for it) is cut to the room left with the dots at their leftmost spot. Then the dots
  // are centred on the screen if that fits, else centred between the time and the place.
  // LEFT_END is the widest time ("12:34p"), so the dots don't move from page to page.
  const int16_t LEFT_END = 39, GAP = 4, DOT_STEP = 5;
  uint8_t n = pagesShown(), cur = ui.getUiState()->currentFrame;
  int16_t dotsW = n > 1 ? DOT_STEP * (n - 1) + 3 : 0;
  int16_t lo = LEFT_END + GAP;  // leftmost x of the dots

  d->setTextAlignment(TEXT_ALIGN_RIGHT);
  String place = cfg.label[0] ? String(cfg.label) : cfg.hasLocation ? String(cfg.place) : String("no location");
  if (lastError.length()) place = "! " + place;  // last update failed
  while (place.length() && d->getStringWidth(place) > 128 - lo - dotsW - GAP) {
    int16_t i = place.length() - 1;  // drop one character, all of its UTF-8 bytes
    while (i > 0 && (place[i] & 0xC0) == 0x80) i--;
    place.remove(i);
  }

  if (dotsW) {
    int16_t hi = 128 - d->getStringWidth(place) - GAP - dotsW;  // rightmost x of the dots
    int16_t x0 = (128 - dotsW) / 2;
    if (x0 < lo || x0 > hi) x0 = (lo + hi) / 2;
    for (uint8_t i = 0; i < n; i++) {
      int16_t x = x0 + DOT_STEP * i;
      if (i == cur) d->fillRect(x, 59, 3, 3);
      else d->setPixel(x + 1, 60);
    }
  }
  d->drawString(128, 54, place);
  d->drawHorizontalLine(0, 52, 128);
}

static OverlayCallback overlays[] = {drawOverlay};

// The frame list itself is built by pagesBegin() / pagesRebuild() (registry.cpp).
void setupUi() {
  ui.setTargetFPS(30);
  ui.disableAllIndicators();  // the overlay draws its own, smaller page dots
  ui.setFrameAnimation(SLIDE_LEFT);
  ui.setTimePerFrame(5000);
  ui.setOverlays(overlays, 1);
  ui.init();
}

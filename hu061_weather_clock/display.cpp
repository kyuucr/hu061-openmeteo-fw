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

const uint8_t *const FONT_10 = ArialMT_Plain_10;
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
  d->setTextAlignment(TEXT_ALIGN_RIGHT);
  String place = cfg.hasLocation ? String(cfg.place) : String("no location");
  if (lastError.length()) place = "! " + place;  // last update failed
  while (place.length() > 3 && d->getStringWidth(place) > 66) place.remove(place.length() - 1);
  d->drawString(128, 54, place);
  d->drawHorizontalLine(0, 52, 128);
}

static OverlayCallback overlays[] = {drawOverlay};

// The frame list itself is built by pagesBegin() / pagesRebuild() (registry.cpp).
void setupUi() {
  ui.setTargetFPS(30);
  ui.setActiveSymbol(activeSymbol);
  ui.setInactiveSymbol(inactiveSymbol);
  ui.setIndicatorPosition(BOTTOM);
  ui.setIndicatorDirection(LEFT_RIGHT);
  ui.setFrameAnimation(SLIDE_LEFT);
  ui.setTimePerFrame(5000);
  ui.setOverlays(overlays, 1);
  ui.init();
}

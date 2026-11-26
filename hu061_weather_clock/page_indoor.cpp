// Page: indoor temperature + humidity from the sensors (provider_sensors.cpp).
//
//   24.6°C          58%
//   Indoor                 comfy
//   dew point 15.9°
#include "pages.h"
#if WITH_PAGE_INDOOR
#include "app.h"
#include "config.h"
#include "sensor_math.h"
#include "sensors.h"

static float toUnit(float c) { return cfg.fahrenheit ? c * 1.8f + 32 : c; }

// From the dew point, which says more about how air feels than humidity alone.
static const char *comfort(float dewC, float rh) {
  if (rh < 30 || dewC < 10) return "dry";
  if (dewC < 16) return "comfy";
  if (dewC < 21) return "humid";
  return "muggy";
}

static void draw(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  d->setFont(FONT_24);
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  String t = String(toUnit(indoor.tempC), 1) + unitSuffix();
  String h = String((int)lroundf(indoor.rh)) + "%";
  // "100.0°F 100%" doesn't fit: drop the unit letter then.
  if (indoor.hasRH && d->getStringWidth(t) + d->getStringWidth(h) + 6 > 128) t = String(toUnit(indoor.tempC), 1) + "°";
  d->drawString(x, y, t);
  d->setFont(FONT_10);
  d->drawString(x, 28 + y, "Indoor");
  if (!indoor.hasRH) {
    d->drawString(x, 40 + y, "no humidity sensor");
    return;
  }
  d->setFont(FONT_24);
  d->setTextAlignment(TEXT_ALIGN_RIGHT);
  d->drawString(127 + x, y, h);
  float dew = dewPointC(indoor.tempC, indoor.rh);
  d->setFont(FONT_10);
  d->drawString(127 + x, 28 + y, comfort(dew, indoor.rh));
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->drawString(x, 40 + y, "dew point " + String(toUnit(dew), 1) + "°");
}

static bool available() { return indoor.hasT; }

extern const Page PAGE_INDOOR = {"indoor", "Indoor temperature + humidity", draw, available, true};
#endif

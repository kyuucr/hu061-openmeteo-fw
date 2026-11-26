// Persistent settings, stored in the EEPROM-emulation flash sector.
#pragma once
#include <Arduino.h>

static const int MAX_PAGE_SLOTS = 12;

struct Settings {
  char city[48];        // what the user typed, e.g. "Jakarta" or "Paris, FR"
  char place[40];       // resolved display name, e.g. "Jakarta"
  float lat;
  float lon;
  bool hasLocation;
  char tz[48];          // "auto", "+7", "-5:30", or a POSIX TZ string
  char activeTz[48];    // TZ string currently applied (survives reboots)
  bool fahrenheit;
  bool clock12h;
  uint16_t refreshMin;  // 10..180
  char password[24];    // optional HTTP password for the settings page ("" = none)

  // ---- added in settings version 2 ----
  // Page on/off + order, by page id hash (see pages.h). id 0 = end of the list.
  struct PageSlot {
    uint16_t id;
    uint8_t on;
    uint8_t seconds;     // time on screen; 0 = use pageSeconds
  } pages[MAX_PAGE_SLOTS];
  uint8_t pageSeconds;   // time on screen for every page, 0 = default (5 s)
  int8_t tempOffset;     // indoor sensor correction in 0.1 °C (-100..100), added to readings
  // Spare bytes, all 0 in a new or migrated block. New settings take their space from
  // the start of it (keep sizeof(Settings) the same and make 0 mean "default"), so adding
  // a setting doesn't need another version bump and migration.
  uint8_t reserved[46];
  // Taken from the end of the spare bytes, so the settings above keep their offsets.
  char label[16];        // name on the bottom bar instead of the place ("" = the place)
};

extern Settings cfg;

void loadSettings();   // loads or initialises defaults
void saveSettings();

// "+7" / "-5:30" / "UTC+2" -> POSIX TZ for a fixed offset; returns "" if not an offset.
String offsetToPosix(const String &s);
// Seconds east of UTC -> POSIX TZ ("<+0700>-7:00").
String secondsToPosix(long offsetSeconds);
// Applies a TZ string to the C library (localtime etc.).
void applyTimezone(const char *posixTz);

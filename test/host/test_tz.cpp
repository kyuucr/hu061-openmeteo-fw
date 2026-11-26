#include <cassert>
#include <ctime>
#include "../../hu061_weather_clock/config.h"
#include <EEPROM.h>
static int fails = 0;
static void expectOffset(const char *in, long secondsEast) {
  String p = offsetToPosix(in);
  if (secondsEast == LONG_MIN) {  // expect rejection
    if (p.length()) { printf("FAIL %-8s -> '%s' (expected reject)\n", in, p.c_str()); fails++; }
    else printf("ok   %-8s rejected\n", in);
    return;
  }
  applyTimezone(p.c_str());
  time_t t = 1763200000;  // fixed UTC instant
  struct tm lt = *localtime(&t), ut = *gmtime(&t);
  long diff = (lt.tm_hour - ut.tm_hour) * 3600L + (lt.tm_min - ut.tm_min) * 60L +
              (lt.tm_mday - ut.tm_mday) * 86400L;
  if (diff > 50400) diff -= 86400 * 30;  // month wrap not expected for this instant
  bool ok = diff == secondsEast;
  printf("%s %-8s -> %-16s local-UTC = %+ld s\n", ok ? "ok  " : "FAIL", in, p.c_str(), diff);
  if (!ok) fails++;
}
// Settings migration: a block written by firmware v1.0.0 (settings version 1) must load
// with every field kept and the new page list empty.
struct V1 {  // frozen copy of the v1.0.0 layout
  char city[48]; char place[40]; float lat; float lon; bool hasLocation;
  char tz[48]; char activeTz[48]; bool fahrenheit; bool clock12h; uint16_t refreshMin;
  char password[24];
};
static uint32_t fnv(const void *p, size_t n) {
  const uint8_t *b = (const uint8_t *)p; uint32_t h = 2166136261u;
  while (n--) h = (h ^ *b++) * 16777619u;
  return h;
}
static void testMigration() {
  V1 v{};
  strcpy(v.city, "Paris, FR"); strcpy(v.place, "Paris"); v.lat = 48.85f; v.lon = 2.35f;
  v.hasLocation = true; strcpy(v.tz, "auto"); strcpy(v.activeTz, "<+0100>-1:00");
  v.fahrenheit = true; v.clock12h = true; v.refreshMin = 45; strcpy(v.password, "pw");
  memset(EEPROM.m, 0xAB, sizeof(EEPROM.m));  // old flash contents after the block
  uint32_t magic = 0x48553631; uint16_t ver = 1; uint32_t sum = fnv(&v, sizeof v);
  EEPROM.put(0, magic); EEPROM.put(4, ver); EEPROM.put(6, v); EEPROM.put(6 + sizeof v, sum);

  loadSettings();
  bool ok = !strcmp(cfg.city, "Paris, FR") && !strcmp(cfg.place, "Paris") && cfg.lat == 48.85f &&
            cfg.lon == 2.35f && cfg.hasLocation && !strcmp(cfg.tz, "auto") &&
            !strcmp(cfg.activeTz, "<+0100>-1:00") && cfg.fahrenheit && cfg.clock12h &&
            cfg.refreshMin == 45 && !strcmp(cfg.password, "pw") && cfg.pages[0].id == 0 &&
            !cfg.label[0];
  uint8_t zero[sizeof cfg.reserved] = {};
  ok = ok && !memcmp(cfg.reserved, zero, sizeof zero);
  uint16_t stored; EEPROM.get(4, stored);
  ok = ok && stored == 2;  // migrated block written back as version 2
  printf("%s settings v1 -> v2 migration\n", ok ? "ok  " : "FAIL");
  if (!ok) fails++;

  // A v2 block saved with page settings reads back unchanged.
  cfg.pages[0] = {0x1234, 1, 0}; saveSettings();
  memset(&cfg, 0, sizeof cfg); loadSettings();
  ok = cfg.pages[0].id == 0x1234 && cfg.pages[0].on == 1 && !strcmp(cfg.city, "Paris, FR");
  printf("%s settings v2 round trip\n", ok ? "ok  " : "FAIL");
  if (!ok) fails++;

  // Unknown data (e.g. the stock firmware's) -> defaults.
  memset(EEPROM.m, 0xFF, sizeof(EEPROM.m)); loadSettings();
  ok = !cfg.hasLocation && !strcmp(cfg.tz, "auto") && cfg.refreshMin == 30;
  printf("%s unknown EEPROM -> defaults\n", ok ? "ok  " : "FAIL");
  if (!ok) fails++;
}

int main() {
  testMigration();
  expectOffset("+7", 7 * 3600);
  expectOffset("7", 7 * 3600);
  expectOffset("-5", -5 * 3600);
  expectOffset("+5:30", 5 * 3600 + 1800);
  expectOffset("-3:30", -(3 * 3600 + 1800));
  expectOffset("UTC+2", 2 * 3600);
  expectOffset("GMT-8", -8 * 3600);
  expectOffset("+14", 14 * 3600);
  expectOffset("0", 0);
  expectOffset("+15", LONG_MIN);
  expectOffset("abc", LONG_MIN);
  expectOffset("+5:3", LONG_MIN);
  expectOffset("CET-1CEST,M3.5.0,M10.5.0/3", LONG_MIN);  // not an offset -> used as POSIX rule
  // secondsToPosix round trip incl. Open-Meteo style values
  for (long off : {25200L, -18000L, 19800L, 20700L, 0L, -34200L}) {
    String p = secondsToPosix(off);
    applyTimezone(p.c_str());
    time_t t = 1763200000; struct tm lt = *localtime(&t), ut = *gmtime(&t);
    long diff = (lt.tm_hour - ut.tm_hour) * 3600L + (lt.tm_min - ut.tm_min) * 60L + (lt.tm_mday - ut.tm_mday) * 86400L;
    printf("%s secondsToPosix(%ld) = %s\n", diff == off ? "ok  " : "FAIL", off, p.c_str());
    if (diff != off) fails++;
  }
  // a real DST rule passed through unchanged
  applyTimezone("CET-1CEST,M3.5.0,M10.5.0/3");
  time_t summer = 1751371200; struct tm s = *localtime(&summer);  // 2025-07-01 12:00 UTC
  printf("%s CET rule in July -> %02d:00 local (expect 14)\n", s.tm_hour == 14 ? "ok  " : "FAIL", s.tm_hour);
  if (s.tm_hour != 14) fails++;
  printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
  return fails != 0;
}

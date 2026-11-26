// Page / provider framework.
//
// A Provider gets data (from the internet, a sensor, ...) on its own schedule.
// A Page draws one screen from data that providers keep; it never blocks.
//
// Adding a page:
//   1. Write page_<name>.cpp that defines   const Page PAGE_<NAME> = {...};
//   2. Add a WITH_PAGE_<NAME> switch to pages_config.h.
//   3. Add one entry to ALL_PAGES in registry.cpp (and its extern line there).
// Adding a provider works the same way with ALL_PROVIDERS.
#pragma once
#include <Arduino.h>
#include <OLEDDisplayUi.h>

#include "pages_config.h"

struct Page {
  const char *id;        // stable name, used to remember on/off + order in the settings
  const char *title;     // shown on the settings page
  FrameCallback draw;    // draws the frame at (x, y); see OLEDDisplayUi
  bool (*available)();   // nullptr = always; false = skip the page for now (no data, no sensor)
  bool defaultOn;        // state the first time this page appears in a firmware
};

struct Provider {
  const char *id;
  void (*begin)();             // nullptr ok; called once at startup, after the display is set up
  bool (*due)();               // true when the provider wants to run now
  void (*run)(bool forced);    // forced = the user asked (button / web page)
};

static const uint8_t MAX_PAGES = 12;  // must match MAX_PAGE_SLOTS in config.h

// registry.cpp
void pagesBegin();             // build the frame list, start the providers
void pagesLoop();              // run due providers, update the frame list when pages come and go
void pagesRebuild();           // rebuild the frame list now (e.g. after the settings changed)
void requestRefresh();         // run every provider at the next chance (button / web page)
const char *currentPageId();   // id of the page on screen ("" if none)
uint8_t pagesShown();          // pages in the cycle now (for the page dots)

// Built-in pages in their effective order (saved order first, then new pages), with
// their on/off state and time on screen (seconds, 0 = global). Used by the settings page.
struct PageEntry {
  const Page *page;
  bool on;
  uint8_t seconds;
};
uint8_t pageOrder(PageEntry out[]);
uint16_t pageIdHash(const char *id);
uint8_t pageSecondsGlobal();          // cfg.pageSeconds, or the default (5)

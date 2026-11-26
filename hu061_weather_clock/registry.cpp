// The lists of built-in pages and providers, and the code that turns them into the
// OLEDDisplayUi frame list.
#include "app.h"
#include "config.h"
#include "pages.h"

// ---------------------------------------------------------------- the lists
#if WITH_PAGE_CLOCK
extern const Page PAGE_CLOCK;
#endif
#if WITH_PAGE_WEATHER
extern const Page PAGE_WEATHER;
#endif
#if WITH_PAGE_FORECAST
extern const Page PAGE_FORECAST;
#endif

// Default order of the pages on screen.
static const Page *const ALL_PAGES[] = {
#if WITH_PAGE_CLOCK
    &PAGE_CLOCK,
#endif
#if WITH_PAGE_WEATHER
    &PAGE_WEATHER,
#endif
#if WITH_PAGE_FORECAST
    &PAGE_FORECAST,
#endif
};

extern const Provider PROVIDER_OPENMETEO;  // always built: it also sets the time zone

static const Provider *const ALL_PROVIDERS[] = {
    &PROVIDER_OPENMETEO,
};

static const uint8_t NUM_PAGES = sizeof(ALL_PAGES) / sizeof(ALL_PAGES[0]);
static const uint8_t NUM_PROVIDERS = sizeof(ALL_PROVIDERS) / sizeof(ALL_PROVIDERS[0]);
static_assert(NUM_PAGES > 0, "pages_config.h: enable at least one page");
static_assert(NUM_PAGES <= MAX_PAGES, "too many pages; raise MAX_PAGES and MAX_PAGE_SLOTS");
static_assert(MAX_PAGES == MAX_PAGE_SLOTS, "MAX_PAGES must match MAX_PAGE_SLOTS");

// ---------------------------------------------------------------- page order
uint16_t pageIdHash(const char *id) {
  uint32_t h = 2166136261u;  // FNV-1a, folded to 16 bits; 0 means "empty slot"
  while (*id) h = (h ^ (uint8_t)*id++) * 16777619u;
  uint16_t r = (h >> 16) ^ (h & 0xFFFF);
  return r ? r : 1;
}

uint8_t pageOrder(const Page *out[], bool on[]) {
  bool used[NUM_PAGES] = {};
  uint8_t n = 0;
  // Saved order first. Slots for pages that aren't in this firmware are skipped.
  for (uint8_t s = 0; s < MAX_PAGE_SLOTS && cfg.pages[s].id; s++) {
    for (uint8_t i = 0; i < NUM_PAGES; i++) {
      if (!used[i] && pageIdHash(ALL_PAGES[i]->id) == cfg.pages[s].id) {
        used[i] = true;
        out[n] = ALL_PAGES[i];
        on[n++] = cfg.pages[s].on;
        break;
      }
    }
  }
  // Then pages the settings don't know yet (new firmware, or first start), in list order.
  for (uint8_t i = 0; i < NUM_PAGES; i++) {
    if (!used[i]) {
      out[n] = ALL_PAGES[i];
      on[n++] = ALL_PAGES[i]->defaultOn;
    }
  }
  return n;
}

// ---------------------------------------------------------------- frame list
static FrameCallback frames[MAX_PAGES];
static const Page *framePage[MAX_PAGES];
static uint8_t frameCount = 0;
static uint32_t visibleKey = 0xFFFFFFFF;  // which pages are on screen, to notice changes

static bool isAvailable(const Page *p) { return !p->available || p->available(); }

// Bitmask over the effective order: page shown or not.
static uint32_t computeVisible(const Page *order[], uint8_t n, const bool on[]) {
  uint32_t key = 0;
  for (uint8_t i = 0; i < n; i++)
    if (on[i] && isAvailable(order[i])) key |= 1UL << i;
  return key;
}

const char *currentPageId() {
  if (!frameCount) return "";
  uint8_t f = ui.getUiState()->currentFrame;
  return f < frameCount ? framePage[f]->id : "";
}

void pagesRebuild() {
  const Page *order[MAX_PAGES];
  bool on[MAX_PAGES];
  uint8_t n = pageOrder(order, on);
  uint32_t key = computeVisible(order, n, on);

  String current = currentPageId();
  frameCount = 0;
  for (uint8_t i = 0; i < n; i++) {
    if (key & (1UL << i)) {
      framePage[frameCount] = order[i];
      frames[frameCount++] = order[i]->draw;
    }
  }
  if (!frameCount) {
    // Nothing to show (all off, or all waiting for data): fall back to the first page
    // in the order, even if it's switched off, so the screen isn't empty.
    framePage[0] = order[0];
    frames[0] = order[0]->draw;
    frameCount = 1;
  }
  visibleKey = key;

  ui.setFrames(frames, frameCount);  // this jumps to the first frame...
  if (frameCount > 1) ui.enableAutoTransition();
  else ui.disableAutoTransition();   // don't slide a single page into itself
  for (uint8_t f = 0; f < frameCount; f++) {
    if (current == framePage[f]->id) {
      ui.switchToFrame(f);  // ...so go back to the page that was on screen
      break;
    }
  }
}

// ---------------------------------------------------------------- loop
static uint32_t forcedPending = 0;  // providers still to run after requestRefresh()
static_assert(sizeof(ALL_PROVIDERS) / sizeof(ALL_PROVIDERS[0]) <= 32, "forcedPending is 32 bits");

void requestRefresh() { forcedPending = (1UL << NUM_PROVIDERS) - 1; }

void pagesBegin() {
  pagesRebuild();
  for (uint8_t i = 0; i < NUM_PROVIDERS; i++)
    if (ALL_PROVIDERS[i]->begin) ALL_PROVIDERS[i]->begin();
}

void pagesLoop() {
  // Only fetch or redraw the list while a frame stands still, so the slide animation
  // doesn't stutter or jump.
  if (ui.getUiState()->frameState != FIXED) return;

  // At most one provider per pass, so the web page and the button stay responsive.
  // Forced runs (button / web page) first, then whoever is due, taking turns.
  static uint8_t next = 0;
  bool ran = false;
  for (uint8_t i = 0; i < NUM_PROVIDERS && !ran; i++) {
    if (forcedPending & (1UL << i)) {
      forcedPending &= ~(1UL << i);
      ALL_PROVIDERS[i]->run(true);
      ran = true;
    }
  }
  for (uint8_t k = 0; k < NUM_PROVIDERS && !ran; k++) {
    uint8_t i = (next + k) % NUM_PROVIDERS;
    if (ALL_PROVIDERS[i]->due()) {
      ALL_PROVIDERS[i]->run(false);
      next = (i + 1) % NUM_PROVIDERS;
      ran = true;
    }
  }
  if (ran) return;  // a fetch can take seconds; let the UI catch up first

  // Pages that come and go (data arrived, sensor missing, push expired): check once a second.
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck < 1000) return;
  lastCheck = millis();
  const Page *order[MAX_PAGES];
  bool on[MAX_PAGES];
  uint8_t n = pageOrder(order, on);
  if (computeVisible(order, n, on) != visibleKey) pagesRebuild();
}

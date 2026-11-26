// Pages for pushed data (push.h): `claude` (always in the cycle, NO DATA until the first
// push) and two generic pages for any other slots (hidden until data arrives / after ttl).
//
//   Claude                resets 4d 6h        title, reset countdown (if all bars agree)
//   All    [####.......]  10%                 up to 3 bars ...
//   Fable  [######.....]  16%
//   updated 4 min ago                         ... or up to 3 lines of text
#include "pages.h"
#if WITH_PAGE_PUSH
#include <time.h>

#include "app.h"
#include "push.h"

static uint32_t nowUnix() { return timeSynced ? (uint32_t)time(nullptr) : 0; }

// "4d 6h", "5h 12m", "12m"
static String span(uint32_t s) {
  if (s >= 86400) return String(s / 86400) + "d " + String(s % 86400 / 3600) + "h";
  if (s >= 3600) return String(s / 3600) + "h " + String(s % 3600 / 60) + "m";
  return String(s / 60 + 1) + "m";
}

static void drawSlot(OLEDDisplay *d, int16_t x, int16_t y, const PushSlot &s, const char *fallbackTitle) {
  uint32_t now = nowUnix();
  bool old = pushExpired(s);
  d->setFont(FONT_10);
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->drawString(x, y, s.title[0] ? s.title : fallbackTitle);

  // One countdown in the header if every bar resets at the same time (within a minute).
  bool sameReset = s.nBars > 0;
  for (uint8_t i = 1; i < s.nBars; i++) {
    uint32_t a = s.bars[i].resetsAt, b = s.bars[0].resetsAt;
    sameReset = sameReset && (a > b ? a - b : b - a) <= 60;
  }
  if (sameReset && s.bars[0].resetsAt && now) {
    d->setTextAlignment(TEXT_ALIGN_RIGHT);
    d->drawString(127 + x, y, now < s.bars[0].resetsAt ? "resets " + span(s.bars[0].resetsAt - now) : String("reset"));
  }

  int16_t row = y + 13;
  for (uint8_t i = 0; i < s.nBars; i++, row += 12) {
    const auto &b = s.bars[i];
    // Once the window has reset, its old percentage is meaningless: show 0.
    bool reset = b.resetsAt && now && now >= b.resetsAt;
    uint8_t pct = reset ? 0 : b.pct;
    bool perBarCountdown = !sameReset && b.resetsAt && now && !reset;
    int16_t barW = perBarCountdown ? 30 : 60;  // per-bar: "100%" ends at 90, "23h 59m" at 127
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->drawString(x, row, b.label);
    d->drawProgressBar(x + 34, row + 2, barW, 8, pct);
    d->setTextAlignment(TEXT_ALIGN_RIGHT);
    String p = String(pct) + "%";
    if (perBarCountdown) {
      d->drawString(127 + x, row, span(b.resetsAt - now));
      d->drawString(x + 90, row, p);
    } else {
      d->drawString(127 + x, row, p);
    }
  }
  for (uint8_t i = 0; i < s.nLines; i++, row += 12) {
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    d->drawString(x, row, s.lines[i]);
  }
  if (row <= y + 38 && now && s.at) {
    d->setTextAlignment(TEXT_ALIGN_LEFT);
    String age = now > s.at ? span(now - s.at) + " ago" : String("just now");
    d->drawString(x, y + 38, (old ? "stale, updated " : "updated ") + age);
  }
}

// ---- claude
static void drawClaude(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  const PushSlot *s = pushSlot("claude");
  if (s) return drawSlot(d, x, y, *s, "Claude");
  d->setFont(FONT_10);
  d->setTextAlignment(TEXT_ALIGN_LEFT);
  d->drawString(x, y, "Claude");
  d->setFont(FONT_16);
  d->setTextAlignment(TEXT_ALIGN_CENTER);
  d->drawString(64 + x, 16 + y, "NO DATA");
}

extern const Page PAGE_CLAUDE = {"claude", "Claude usage (push)", drawClaude, nullptr, true};

// ---- other slots
template <uint8_t N>
static void drawOther(OLEDDisplay *d, OLEDDisplayUiState *, int16_t x, int16_t y) {
  const PushSlot *s = pushOther(N);
  if (s) drawSlot(d, x, y, *s, s->name);
}

template <uint8_t N>
static bool otherAvailable() {
  const PushSlot *s = pushOther(N);
  return s && !pushExpired(*s);
}

extern const Page PAGE_PUSH1 = {"push1", "Pushed page 1", drawOther<0>, otherAvailable<0>, true};
extern const Page PAGE_PUSH2 = {"push2", "Pushed page 2", drawOther<1>, otherAvailable<1>, true};
static_assert(PUSH_SLOTS == 3, "one page per non-claude slot");
#endif

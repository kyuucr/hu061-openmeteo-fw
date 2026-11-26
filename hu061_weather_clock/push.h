// Push API: computers on the network send small status pages to the clock (SPEC §5).
// The clock only stores and shows them; senders keep all logic and credentials.
//
//   POST   /api/push            form fields, see below; 204 or 400 + reason
//   GET    /api/push?slot=x     {"boot":"<id>","at":<unix or 0>}  (sender heartbeat)
//   DELETE /api/push?slot=x     clears the slot
//
//   slot=claude              1-12 of a-z 0-9 _ -   (one page per slot)
//   title=Claude             up to 16 characters (default: the slot name)
//   ttl=21600                seconds until the data counts as old (60 s .. 7 days, default 1 h)
//   at=1764000000            Unix time the values were captured (default: now)
//   bar1=All|10|1764547199   label (8) | percent | reset time (Unix, optional); bar1..bar3
//   line1=some text          or up to 3 text lines of 24 characters, line1..line3
//
//   Example: curl -u admin:PASSWORD --data-urlencode slot=claude
//            --data-urlencode 'bar1=All|10|1764547199' http://weatherclock.local/api/push
//
// Slots live in RAM and in RTC memory, so they survive resets and OTA reboots (not power loss).
#pragma once
#include <Arduino.h>

#include "pages_config.h"

#if WITH_PAGE_PUSH
#include <ESP8266WebServer.h>

static const uint8_t PUSH_SLOTS = 3;  // "claude" + 2 others: fits the free RTC memory

struct PushSlot {
  char name[13];      // [a-z0-9_-]{1,12}, "" = free
  char title[17];
  uint8_t nBars, nLines;
  union {
    struct {
      char label[9];
      uint8_t pct;
      uint32_t resetsAt;  // Unix time, 0 = unknown
    } bars[3];
    char lines[3][25];
  };
  uint32_t at;   // when the sender captured the data (Unix time)
  uint32_t ttl;  // seconds after `at` until the data counts as old
};

const PushSlot *pushSlot(const char *name);  // nullptr if empty
const PushSlot *pushOther(uint8_t n);        // n-th slot that isn't "claude", in arrival order
bool pushExpired(const PushSlot &s);         // older than its ttl
void pushBegin();                            // restore from RTC memory
void pushSetupWeb(ESP8266WebServer &server, bool (*authorised)());
#endif

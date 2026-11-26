#include "push.h"
#if WITH_PAGE_PUSH
#include <time.h>

#include "app.h"

static PushSlot slots[PUSH_SLOTS];
static char bootId[9];  // random per start: tells senders the clock restarted

// RTC user memory: the first 128 B (blocks 0..31) hold the OTA bootloader's command,
// so the slots go after it. 384 B are left.
static const uint32_t RTC_BLOCK = 32;
static const uint32_t RTC_MAGIC = 0x50555348;  // "PUSH"
struct RtcImage {
  uint32_t magic;
  uint32_t sum;
  PushSlot slots[PUSH_SLOTS];
};
static_assert(sizeof(RtcImage) <= 512 - RTC_BLOCK * 4, "push slots don't fit in RTC memory");
static_assert(sizeof(RtcImage) % 4 == 0, "RTC memory is written in 4-byte blocks");
static RtcImage img;  // static: 376 B off the stack, shared by save and restore

static uint32_t checksum(const PushSlot *s) {
  uint32_t h = 2166136261u;  // FNV-1a
  const uint8_t *p = (const uint8_t *)s;
  for (size_t i = 0; i < sizeof(PushSlot) * PUSH_SLOTS; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

static void saveRtc() {
  img.magic = RTC_MAGIC;
  memcpy(img.slots, slots, sizeof(slots));
  img.sum = checksum(img.slots);
  ESP.rtcUserMemoryWrite(RTC_BLOCK, (uint32_t *)&img, sizeof(img));
}

void pushBegin() {
  snprintf(bootId, sizeof(bootId), "%08x", (unsigned)RANDOM_REG32);
  if (ESP.rtcUserMemoryRead(RTC_BLOCK, (uint32_t *)&img, sizeof(img)) && img.magic == RTC_MAGIC &&
      img.sum == checksum(img.slots)) {
    memcpy(slots, img.slots, sizeof(slots));
    for (auto &s : slots) {  // never trust strings without their terminator
      s.name[sizeof(s.name) - 1] = s.title[sizeof(s.title) - 1] = 0;
      if (s.nBars > 3 || s.nLines > 3 || (s.nBars && s.nLines)) {
        s = PushSlot();
        continue;
      }
      // bars and lines share memory (union): only touch the kind in use
      for (uint8_t i = 0; i < s.nBars; i++) s.bars[i].label[sizeof(s.bars[i].label) - 1] = 0;
      for (uint8_t i = 0; i < s.nLines; i++) s.lines[i][sizeof(s.lines[i]) - 1] = 0;
    }
    Serial.println("push: slots restored from RTC memory");
  }
}

static uint32_t nowUnix() { return timeSynced ? (uint32_t)time(nullptr) : 0; }

const PushSlot *pushSlot(const char *name) {
  for (auto &s : slots)
    if (s.name[0] && strcmp(s.name, name) == 0) return &s;
  return nullptr;
}

const PushSlot *pushOther(uint8_t n) {
  for (auto &s : slots)
    if (s.name[0] && strcmp(s.name, "claude") != 0 && n-- == 0) return &s;
  return nullptr;
}

bool pushExpired(const PushSlot &s) {
  uint32_t now = nowUnix();
  return now && s.at && now > s.at + s.ttl;
}

static bool validName(const String &n) {
  if (n.length() < 1 || n.length() > 12) return false;
  for (char c : n)
    if (!(isdigit(c) || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return false;
  return true;
}

static void copyStr(char *dst, size_t size, const String &src) { strlcpy(dst, src.c_str(), size); }

// Form fields (application/x-www-form-urlencoded), parsed by the web server itself: a
// JSON body would link a second copy of the JSON parser (~2.4 KB of flash).
static void handlePost(ESP8266WebServer &server) {
  String name = server.arg("slot");
  if (!validName(name)) return server.send(400, "text/plain", "slot: 1-12 of a-z 0-9 _ -");

  PushSlot n{};
  copyStr(n.name, sizeof(n.name), name);
  copyStr(n.title, sizeof(n.title), server.hasArg("title") ? server.arg("title") : name);
  long ttl = server.hasArg("ttl") ? server.arg("ttl").toInt() : 3600;
  n.ttl = ttl < 60 ? 60 : (ttl > 7 * 86400L ? 7 * 86400L : ttl);
  n.at = (uint32_t)server.arg("at").toInt();
  if (!n.at) n.at = nowUnix();
  for (uint8_t i = 1; i <= 3; i++) {
    String v = server.arg("bar" + String(i));  // "label|pct|resets_at"
    if (!v.length()) continue;
    int p1 = v.indexOf('|'), p2 = p1 < 0 ? -1 : v.indexOf('|', p1 + 1);
    if (p1 < 0) return server.send(400, "text/plain", "bar: label|pct[|resets_at]");
    auto &d = n.bars[n.nBars++];
    copyStr(d.label, sizeof(d.label), v.substring(0, p1));
    long pct = (p2 < 0 ? v.substring(p1 + 1) : v.substring(p1 + 1, p2)).toInt();
    d.pct = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    d.resetsAt = p2 < 0 ? 0 : (uint32_t)v.substring(p2 + 1).toInt();
  }
  for (uint8_t i = 1; i <= 3 && !n.nBars; i++) {
    String v = server.arg("line" + String(i));
    if (v.length()) copyStr(n.lines[n.nLines++], sizeof(n.lines[0]), v);
  }

  // Same slot: keep only newer data (several senders: newest capture wins).
  // New slot: a free one, else one whose data has expired.
  PushSlot *dst = (PushSlot *)pushSlot(n.name);
  if (dst && n.at && dst->at && n.at < dst->at) return server.send(204);
  for (auto &s : slots)
    if (!dst && !s.name[0]) dst = &s;
  for (auto &s : slots)
    if (!dst && pushExpired(s)) dst = &s;
  if (!dst) return server.send(400, "text/plain", "all slots in use");
  *dst = n;
  saveRtc();
  server.send(204);
}

void pushSetupWeb(ESP8266WebServer &server, bool (*authorised)()) {
  server.on("/api/push", HTTP_POST, [&server, authorised] {
    if (authorised()) handlePost(server);
  });
  server.on("/api/push", HTTP_GET, [&server, authorised] {
    if (!authorised()) return;
    const PushSlot *s = pushSlot(server.arg("slot").c_str());
    server.send(200, "application/json",
                String("{\"boot\":\"") + bootId + "\",\"at\":" + String(s ? s->at : 0) + "}");
  });
  server.on("/api/push", HTTP_DELETE, [&server, authorised] {
    if (!authorised()) return;
    PushSlot *s = (PushSlot *)pushSlot(server.arg("slot").c_str());
    if (s) {
      *s = PushSlot();
      saveRtc();
    }
    server.send(204);
  });
}
#endif

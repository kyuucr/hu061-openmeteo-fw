// Settings page, served on the home network at http://<clock-ip>/ and http://weatherclock.local/
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <WiFiManager.h>

#include "app.h"
#include "config.h"
#include "gz_peek.h"
#include "pages.h"
#include "pressure.h"
#include "push.h"
#include "sensors.h"

static ESP8266WebServer server(80);
static String flashMsg;  // one-shot message shown at the top of the page
static bool flashIsError = false;

static String esc(const String &s) {
  String o;
  o.reserve(s.length() + 8);
  for (char c : s) {
    switch (c) {
      case '&': o += F("&amp;"); break;
      case '<': o += F("&lt;"); break;
      case '>': o += F("&gt;"); break;
      case '"': o += F("&quot;"); break;
      case '\'': o += F("&#39;"); break;
      default: o += c;
    }
  }
  return o;
}

static bool authorised() {
  if (!cfg.password[0]) return true;
  if (server.authenticate("admin", cfg.password)) return true;
  server.requestAuthentication(BASIC_AUTH, "Weather clock", "Wrong password");
  return false;
}

static void redirectHome(const String &msg, bool isError = false) {
  flashMsg = msg;
  flashIsError = isError;
  server.sendHeader("Location", "/");
  server.send(303);
}

static const char PAGE_HEAD[] PROGMEM = R"(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Weather clock</title><style>
body{font-family:system-ui,sans-serif;max-width:30em;margin:auto;padding:1em;background:#fafafa;color:#222}
@media(prefers-color-scheme:dark){body{background:#151515;color:#ddd}input,select{background:#222;color:#ddd}}
h1{font-size:1.3em}fieldset{border:1px solid #8884;border-radius:8px;margin:0 0 1em}
label{display:block;margin:.6em 0 .2em;font-weight:600}input,select{width:100%;padding:.5em;box-sizing:border-box;
border:1px solid #8886;border-radius:6px;font-size:1em}small{color:#888}.row{display:flex;gap:.5em}
.row>*{flex:1}button{padding:.7em 1em;border:0;border-radius:6px;background:#1f6feb;color:#fff;font-size:1em;
margin:.3em 0}button.s{background:#666}.msg{padding:.7em;border-radius:6px;background:#2a7a2a33}
.err{background:#c0303033}table{width:100%;border-collapse:collapse}td{padding:.2em 0}td:last-child{text-align:right}
.pg td{vertical-align:middle}.pg input[type=checkbox]{width:auto}.pg input[type=number]{width:4em;padding:.3em}
.pg button{padding:.2em .6em;margin:0 0 0 .2em;background:#666}
</style></head><body><h1>Weather clock</h1>)";

// ---------------------------------------------------------------- firmware update
// Our own /update page instead of ESP8266HTTPUpdateServer, to explain failures (sizes in
// particular) and to check the file size in the browser before uploading.
//
// The update is written into the free flash after the running firmware; the boot loader
// unpacks it on restart. The upload size isn't known in advance, so the whole free space
// minus one 4 KB sector is reserved, as ESP8266HTTPUpdateServer does. A failed update
// never touches the running firmware.
static uint32_t updateLimit() { return (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000; }

static String kb(uint32_t b) { return String(b) + " B (" + String(b / 1024.0f, 1) + " KB)"; }

static String otaError;     // "" = no error so far
static bool otaAuth = false;
static uint32_t otaBytes = 0;
static bool otaGz = false;   // the upload is gzip: the core doesn't check those, we do
static uint8_t otaTail[4];   // last 4 bytes received: the gzip trailer once the upload ends

static bool passwordOk() { return !cfg.password[0] || server.authenticate("admin", cfg.password); }

static String updateError(uint32_t received) {
  uint32_t limit = updateLimit();
  switch (Update.getError()) {
    case UPDATE_ERROR_SPACE: {
      // Estimate the file size from the request (multipart adds a few hundred bytes).
      uint32_t len = server.header("Content-Length").toInt();
      String size = len > received ? "about " + kb(len > 300 ? len - 300 : len) : "over " + kb(received);
      return "Not enough space: the file is " + size + ", this clock accepts up to " + kb(limit) +
             " while a " + kb(ESP.getSketchSize()) + " firmware is installed. Upload the .bin.gz, "
             "or build with fewer features (pages_config.h, e.g. WITH_HTTPS=0).";
    }
    case UPDATE_ERROR_MAGIC_BYTE:
      return "Not a firmware image: upload the .bin or .bin.gz from the build.";
    case UPDATE_ERROR_NEW_FLASH_CONFIG:
      return "The firmware was built for a different flash size (this clock has 1 MB).";
    default:
      return "Update failed: " + Update.getErrorString();
  }
}

static void handleUpdatePage() {
  if (!authorised()) return;
  uint32_t limit = updateLimit();
  String h;
  h.reserve(2000);
  h += FPSTR(PAGE_HEAD);
  h += F("<fieldset><legend>Firmware update</legend><p>Installed: v" FW_VERSION ", ");
  h += kb(ESP.getSketchSize());
  h += F(".<br>Upload the <b>.bin.gz</b> (or .bin) from the build. This clock accepts files up to <b>");
  h += kb(limit);
  h += F("</b>.</p><form method=post enctype=multipart/form-data onsubmit='return chk(this)'>"
         "<input type=file name=firmware accept='.bin,.gz'><button>Update</button></form>"
         "<p id=m class='msg err' hidden></p></fieldset><p><a href=/>Back</a></p><script>var L=");
  h += String(limit);
  h += F(";function k(b){return b+' B ('+(b/1024).toFixed(1)+' KB)'}"
         "function chk(f){var s=f.firmware.files[0],m=document.getElementById('m');if(!s)return false;"
         "if(s.size>L){m.hidden=false;m.textContent='Too big: the file is '+k(s.size)+', this clock accepts up to '"
         "+k(L)+'. Nothing was uploaded.';return false}"
         "f.querySelector('button').textContent='Uploading, please wait...';return true}</script></body></html>");
  server.send(200, "text/html; charset=utf-8", h);
}

// Ends the update without installing it. Update.end() would install a file that happens to
// fill the space exactly, so first force an error with a write that doesn't fit.
static void otaRefuse(const String &why) {
  otaError = why;
  if (!Update.remaining()) {
    uint8_t z = 0;
    Update.write(&z, 1);
  }
  Update.end();
}

// The first chunk of a .gz upload: does it unpack to an ESP8266 image for this flash?
// Without this, a .gz of anything else is written over the boot loader at the next start.
static String gzProblem(const uint8_t *buf, size_t len) {
  uint8_t h[4];
  if (!gzPeek(buf, len, h, sizeof h)) return "This .gz file is damaged or isn't a gzip file.";
  if (h[0] != 0xE9) return "This .gz file doesn't contain a firmware image: upload the .bin.gz from the build.";
  if (ESP.magicFlashChipSize(h[3] >> 4) > ESP.getFlashChipRealSize())
    return "The firmware was built for a different flash size (this clock has 1 MB).";
  return "";
}

// The end of a .gz upload: the gzip trailer gives the unpacked size. A cut-off or damaged
// file almost never ends in a plausible one.
static String gzTailProblem() {
  uint32_t raw = otaTail[0] | otaTail[1] << 8 | otaTail[2] << 16 | (uint32_t)otaTail[3] << 24;
  if (raw < otaBytes || raw > ESP.getFreeSketchSpace() + ESP.getSketchSize())
    return "This .gz file is incomplete or damaged (it claims to unpack to " + String(raw) +
           " B). Download or build it again.";
  return "";
}

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    otaError = "";
    otaBytes = 0;
    otaGz = false;
    otaAuth = passwordOk();  // the response (401) is sent by handleUpdateDone
    if (!otaAuth) return;
    Serial.printf("update: %s, room for %u B\n", up.filename.c_str(), updateLimit());
    if (!Update.begin(updateLimit(), U_FLASH)) {
      otaError = updateError(0);
      Update.end();  // frees the updater's 4 KB buffer right away
    }
  } else if (!otaAuth || otaError.length()) {
    // ignore the rest of a refused upload
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!otaBytes) {
      otaGz = up.currentSize >= 2 && up.buf[0] == 0x1f && up.buf[1] == 0x8b;
      String why = otaGz ? gzProblem(up.buf, up.currentSize) : String();
      if (why.length()) return otaRefuse(why);
    }
    otaBytes += up.currentSize;
    for (size_t i = up.currentSize > 4 ? up.currentSize - 4 : 0; i < up.currentSize; i++) {
      memmove(otaTail, otaTail + 1, 3);
      otaTail[3] = up.buf[i];
    }
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      otaError = updateError(otaBytes);
      Update.end();  // the rest of the upload is ignored; free the 4 KB buffer now
    }
  } else if (up.status == UPLOAD_FILE_END) {
    String why = otaGz ? gzTailProblem() : String();
    if (why.length()) otaRefuse(why);
    else if (!Update.end(true)) otaError = updateError(otaBytes);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.end();
    otaError = "The upload was interrupted. Nothing was changed.";
  }
  esp_yield();
}

static void handleUpdateDone() {
  if (!otaAuth) return server.requestAuthentication(BASIC_AUTH, "Weather clock", "Wrong password");
  if (otaError.length()) {
    Serial.println("update: " + otaError);
    String h = FPSTR(PAGE_HEAD);
    h += "<p class='msg err'>" + esc(otaError) + " The running firmware was not changed.</p>"
         "<p><a href=/update>Try again</a> &middot; <a href=/>Back</a></p></body></html>";
    server.send(400, "text/html; charset=utf-8", h);
    return;
  }
  Serial.printf("update: OK, %u B, restarting\n", otaBytes);
  server.client().setNoDelay(true);
  server.send(200, "text/html", "<meta http-equiv=refresh content='15;url=/'>Update OK, restarting...");
  delay(200);
  server.client().stop();
  ESP.restart();
}

static void handleRoot() {
  if (!authorised()) return;
  String h;
  h.reserve(5600);  // ~4.2 KB + the Pages table
  h += FPSTR(PAGE_HEAD);
  if (flashMsg.length()) {
    h += "<p class='msg";
    h += flashIsError ? " err'>" : "'>";
    h += esc(flashMsg) + "</p>";
    flashMsg = "";
  }

  // Status
  h += F("<fieldset><legend>Status</legend><table>");
  auto row = [&](const String &k, const String &v) { h += "<tr><td>" + k + "</td><td>" + esc(v) + "</td></tr>"; };
  row("Location", cfg.hasLocation ? String(cfg.place) + " (" + String(cfg.lat, 3) + ", " + String(cfg.lon, 3) + ")" +
                      (cfg.label[0] ? ", shown as " + String(cfg.label) : String()) : "not set");
  if (weather.valid) {
    row("Now", String(weather.temp) + (cfg.fahrenheit ? " °F, " : " °C, ") + wmoText(weather.code));
    row("Updated", String((millis() - weather.fetchedAt) / 60000) + " min ago");
    row("Time zone", weather.timezone + " (UTC" + (weather.utcOffset >= 0 ? "+" : "-") +
                         String(labs(weather.utcOffset) / 3600) +
                         (labs(weather.utcOffset) % 3600 ? ":" + String(labs(weather.utcOffset) % 3600 / 60) : "") + ")");
  }
  if (lastError.length()) row("Last error", lastError);
#if WITH_SENSORS
  row("Indoor sensors", sensorsFound());
  if (indoor.hasT) {
    String v = String(cfg.fahrenheit ? indoor.tempC * 1.8f + 32 : indoor.tempC, 1) + (cfg.fahrenheit ? " °F" : " °C");
    if (indoor.hasRH) v += ", " + String(indoor.rh, 0) + " %";
    row("Indoor", v);
  }
  if (indoor.hasP) row("Sensor pressure", String(indoor.hPa, 1) + " hPa (station)");
#endif
#if WITH_PAGE_PRESSURE
  {
    float p, off;
    bool fromSensor = false;
    if (pressureHistory.latest(p, nullptr, &fromSensor))
      row("Pressure chart", String(fromSensor ? "sensor" : "Open-Meteo") + ", now " + String(p, 1) + " hPa");
    if (pressureOffset(off)) row("Sensor - model", String(off, 1) + " hPa");
  }
#endif
  time_t now = time(nullptr);
  char tbuf[32];
  strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M", localtime(&now));
  row("Clock", timeSynced ? String(tbuf) : String("not synced yet"));
  row("Wi-Fi", WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm)");
  row("Firmware", "v" FW_VERSION ", free RAM " + String(ESP.getFreeHeap()) + " B");
  row("Update space", "up to " + kb(updateLimit()) + " (.bin.gz)");
  h += F("</table><form method=post action=/refresh><button>Update weather now</button></form></fieldset>");

  // Settings form
  h += F("<form method=post action=/save><fieldset><legend>Location</legend>"
         "<label>City</label><input name=city maxlength=47 placeholder='e.g. Jakarta or Paris, FR' value='");
  h += esc(cfg.city);
  h += F("'><small>Add a country or region after a comma if the wrong place is found.</small>"
         "<label>or coordinates</label><div class=row><input name=lat placeholder='latitude'"
         " inputmode=decimal><input name=lon placeholder='longitude' inputmode=decimal></div>"
         "<small>Leave empty to use the city name.</small>"
         "<label>Name on the clock</label><input name=label maxlength=15 placeholder='e.g. Home' value='");
  h += esc(cfg.label);
  h += F("'><small>Optional: shown at the bottom right instead of the place name.</small></fieldset>");

  h += F("<fieldset><legend>Time</legend><label>Time zone</label><input name=tz maxlength=47 value='");
  h += esc(cfg.tz);
  h += F("'><small><b>auto</b> = from the location, incl. daylight saving (recommended). Or a fixed "
         "offset like <b>+7</b> / <b>-5:30</b>, or a POSIX rule like <b>CET-1CEST,M3.5.0,M10.5.0/3</b>.</small>"
         "<label>Clock</label><select name=clock><option value=24");
  h += cfg.clock12h ? "" : " selected";
  h += F(">24-hour</option><option value=12");
  h += cfg.clock12h ? " selected" : "";
  h += F(">12-hour (AM/PM)</option></select></fieldset>");

  h += F("<fieldset><legend>Weather</legend><label>Units</label><select name=units><option value=c");
  h += cfg.fahrenheit ? "" : " selected";
  h += F(">°C, km/h</option><option value=f");
  h += cfg.fahrenheit ? " selected" : "";
  h += F(">°F, mph</option></select><label>Update every (minutes)</label>"
         "<input name=refresh type=number min=10 max=180 value=");
  h += String(cfg.refreshMin);
#if WITH_SENSORS
  h += F("></fieldset><fieldset><legend>Indoor sensor</legend><label>Temperature correction (°C)</label>"
         "<input name=toff type=number step=0.1 min=-10 max=10 value=");
  h += String(cfg.tempOffset / 10.0f, 1);
  h += F("><small>Added to the sensor's reading, e.g. <b>-1.5</b> if it reads warm from the clock's own "
         "heat. Humidity is corrected to match.</small>");
#endif
  h += F("></fieldset><fieldset><legend>Security</legend><label>Settings password</label>"
         "<input name=pw type=password maxlength=23 placeholder='");
  h += cfg.password[0] ? F("(unchanged)") : F("(none)");
  h += F("'><small>Protects this page and firmware updates (user name: admin). "
         "Type a single <b>-</b> to remove it.</small></fieldset><button>Save</button></form>");

  // Pages: on/off, order (up/down buttons submit the form), time on screen.
  // The first submit button is what Enter in a text box presses: make it a plain save,
  // not the first row's "move down".
  h += F("<form method=post action=/pages><button style='position:absolute;left:-9999px' tabindex=-1 "
         "aria-hidden=true>Save</button><fieldset class=pg><legend>Pages</legend><table>");
  PageEntry pe[MAX_PAGES];
  uint8_t np = pageOrder(pe);
  for (uint8_t i = 0; i < np; i++) {
    String n = String(i);
    h += "<tr><td><input type=hidden name=p" + n + " value=" + pe[i].page->id + "><label style='display:inline;"
         "font-weight:normal'><input type=checkbox name=on" + n + (pe[i].on ? " checked" : "") + "> " +
         esc(pe[i].page->title) + "</label>";
    if (pe[i].page->available && !pe[i].page->available()) h += F(" <small>(no data yet)</small>");
    h += "</td><td><input type=number name=s" + n + " min=0 max=60 placeholder=auto value='" +
         (pe[i].seconds ? String(pe[i].seconds) : String("")) + "'>";
    h += i ? "<button name=mv value=u" + n + " title='Move up'>&#9650;</button>" : String("");
    h += i + 1 < np ? "<button name=mv value=d" + n + " title='Move down'>&#9660;</button>" : String("");
    h += F("</td></tr>");
  }
  h += F("</table><label>Seconds per page</label><input name=secs type=number min=2 max=60 value=");
  h += String(pageSecondsGlobal());
  h += F("><small>The number box next to a page overrides this for that page (empty = use this value).</small>"
         "<button>Save pages</button></fieldset></form>");

  h += F("<fieldset><legend>Device</legend>"
         "<form method=get action=/update><button class=s>Firmware update</button></form>"
         "<form method=post action=/restart><button class=s>Restart</button></form>"
         "<form method=post action=/wifi-reset onsubmit=\"return confirm('Forget Wi-Fi and start the "
         "setup hotspot?')\"><button class=s>Change Wi-Fi network</button></form></fieldset></body></html>");
  server.send(200, "text/html; charset=utf-8", h);
}

static void handleSave() {
  if (!authorised()) return;
  String msg;
  bool err = false;

  // Location: explicit coordinates win, otherwise geocode the city if it changed
  String city = server.arg("city"), lat = server.arg("lat"), lon = server.arg("lon");
  city.trim(); lat.trim(); lon.trim();
  if (server.hasArg("label")) {
    String label = server.arg("label");
    label.trim();
    if (label.length() >= sizeof(cfg.label)) {  // cut at a character boundary (UTF-8)
      int i = sizeof(cfg.label) - 1;
      while (i > 0 && (label[i] & 0xC0) == 0x80) i--;
      label.remove(i);
    }
    strlcpy(cfg.label, label.c_str(), sizeof(cfg.label));
  }
  if (lat.length() && lon.length()) {
    float la = lat.toFloat(), lo = lon.toFloat();
    if (la < -90 || la > 90 || lo < -180 || lo > 180 || (la == 0 && lat[0] != '0') ) {
      msg = "Coordinates out of range. "; err = true;
    } else {
      cfg.lat = la; cfg.lon = lo; cfg.hasLocation = true;
      strlcpy(cfg.place, (String(la, 2) + "," + String(lo, 2)).c_str(), sizeof(cfg.place));
      strlcpy(cfg.city, "", sizeof(cfg.city));
      msg = "Location set to coordinates. ";
    }
  } else if (city.length() && (city != cfg.city || !cfg.hasLocation)) {
    GeoResult g = geocode(city);
    if (!g.ok) {
      msg = g.error + ". Location unchanged. "; err = true;
    } else {
      cfg.lat = g.lat; cfg.lon = g.lon; cfg.hasLocation = true;
      strlcpy(cfg.city, city.c_str(), sizeof(cfg.city));
      strlcpy(cfg.place, g.name.c_str(), sizeof(cfg.place));
      msg = "Found " + g.name + ", " + g.country + " (" + g.timezone + "). ";
    }
  }

  // Time zone
  String tz = server.arg("tz");
  tz.trim();
  if (tz.length() == 0) tz = "auto";
  if (tz.indexOf('/') >= 0) {
    // newlib only understands POSIX rules; "Asia/Jakarta" would silently become UTC
    msg += "Names like \"" + tz + "\" aren't supported; use auto (it follows the location). "; err = true;
  } else if (!tz.equalsIgnoreCase("auto") && offsetToPosix(tz).length() == 0 &&
             !(isalpha(tz[0]) || tz[0] == '<')) {
    msg += "Time zone \"" + tz + "\" not understood, kept \"" + String(cfg.tz) + "\". "; err = true;
  } else {
    strlcpy(cfg.tz, tz.equalsIgnoreCase("auto") ? "auto" : tz.c_str(), sizeof(cfg.tz));
  }

  cfg.clock12h = server.arg("clock") == "12";
  cfg.fahrenheit = server.arg("units") == "f";
  int r = server.arg("refresh").toInt();
  cfg.refreshMin = constrain(r ? r : 30, 10, 180);
#if WITH_SENSORS
  if (server.hasArg("toff")) cfg.tempOffset = (int8_t)constrain(lroundf(server.arg("toff").toFloat() * 10), -100, 100);
#endif
  String pw = server.arg("pw");
  if (pw == "-") cfg.password[0] = 0;
  else if (pw.length()) strlcpy(cfg.password, pw.c_str(), sizeof(cfg.password));

  saveSettings();
  applyLocationTimezone();
  requestRefresh();  // fetch with the new location / units right away
  redirectHome(msg + "Saved.", err);
}

// Saves the Pages form: the posted order (with one move applied), on/off and seconds.
static void handlePages() {
  if (!authorised()) return;
  PageEntry pe[MAX_PAGES];
  uint8_t np = pageOrder(pe);  // only to know which pages exist
  uint16_t ids[MAX_PAGES];
  uint8_t on[MAX_PAGES], secs[MAX_PAGES], n = 0;
  for (uint8_t i = 0; i < MAX_PAGES && n < np; i++) {
    String id = server.arg("p" + String(i));
    if (!id.length()) break;
    bool known = false;
    for (uint8_t k = 0; k < np && !known; k++) known = id == pe[k].page->id;
    if (!known) continue;
    ids[n] = pageIdHash(id.c_str());
    on[n] = server.hasArg("on" + String(i));
    int sec = server.arg("s" + String(i)).toInt();  // empty or 0 = use the global value
    secs[n] = sec > 0 ? constrain(sec, 2, 60) : 0;
    n++;
  }
  String mv = server.arg("mv");  // "u3" = move row 3 up, "d3" = down
  if (mv.length() >= 2) {
    int i = mv.substring(1).toInt(), j = mv[0] == 'u' ? i - 1 : i + 1;
    if (i >= 0 && j >= 0 && i < n && j < n) {
      std::swap(ids[i], ids[j]); std::swap(on[i], on[j]); std::swap(secs[i], secs[j]);
    }
  }
  // Keep slots of pages that aren't in this firmware (built without them) after the
  // known ones, so their settings come back if they are built in again.
  Settings::PageSlot old[MAX_PAGE_SLOTS];
  memcpy(old, cfg.pages, sizeof(old));
  memset(cfg.pages, 0, sizeof(cfg.pages));
  uint8_t s = 0;
  for (; s < n; s++) cfg.pages[s] = {ids[s], on[s], secs[s]};
  for (uint8_t k = 0; k < MAX_PAGE_SLOTS && old[k].id && s < MAX_PAGE_SLOTS; k++) {
    bool posted = false;
    for (uint8_t m = 0; m < n && !posted; m++) posted = ids[m] == old[k].id;
    if (!posted) cfg.pages[s++] = old[k];
  }
  int g = server.arg("secs").toInt();
  cfg.pageSeconds = g ? constrain(g, 2, 60) : 0;
  saveSettings();
  pagesRebuild();
  redirectHome(mv.length() ? "Page moved." : "Pages saved.");
}

void setupWeb() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/pages", HTTP_POST, handlePages);
  server.on("/refresh", HTTP_POST, [] {
    if (!authorised()) return;
    requestRefresh();
    redirectHome("Updating the weather...");
  });
  server.on("/restart", HTTP_POST, [] {
    if (!authorised()) return;
    server.send(200, "text/html", "<meta http-equiv=refresh content='8;url=/'>Restarting...");
    delay(500);
    ESP.restart();
  });
  server.on("/wifi-reset", HTTP_POST, [] {
    if (!authorised()) return;
    server.send(200, "text/plain",
                "Wi-Fi forgotten. Connect your phone to the 'HU061-Setup' hotspot to choose a network.");
    delay(500);
    WiFiManager().resetSettings();
    ESP.restart();
  });
  server.onNotFound([] { server.send(404, "text/plain", "Not found"); });
#if WITH_PAGE_PUSH
  pushBegin();
  pushSetupWeb(server, authorised);
#endif
  server.on("/update", HTTP_GET, handleUpdatePage);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.collectHeaders("Content-Length");  // to estimate the size of a rejected upload
  server.begin();
}

void handleWeb() { server.handleClient(); }

# HU-061 weather clock: Open-Meteo firmware

Replacement firmware for the HU-061 clock kit (ESP-01S + 0.96" OLED), often sold as
a kit on AliExpress. It gets the weather from [Open-Meteo](https://open-meteo.com/),
which needs **no account, API key or phone number** and free for non-commercial use.
The clock makes about 48 requests a day.

![HU-061 weather clock with Open-Meteo firmware](hu061.jpeg)

## What it does

* **Pages** that cycle on the screen, chosen and ordered on the settings page:
  * **Clock**: date and time, outdoor temperature in the bottom bar.
  * **Weather**: now (big) and tomorrow.
  * **Indoor**: temperature, humidity and dew point, if you add a sensor (see
    [Indoor sensor](#indoor-sensor-optional)).
  * **Pressure**: the last 12 hours as a chart, and the change over 3 hours. Works without a
    sensor (from Open-Meteo); a sensor makes it local and more detailed.
  * **Claude usage**: your Claude plan's weekly limits, sent by a computer on your network
    (see [Claude usage page](#claude-usage-page-optional)). Any other small status can be
    pushed the same way.
  * The original **current weather** and **3-day forecast** screens, switched off by default.
* A bottom bar on every page: the time (the outdoor temperature on the clock page), one dot
  per page with the current one filled, and the place name.
* Press the button to update the weather.

New compared with the stock firmware:

* **Settings page on your home network** (`http://weatherclock.local/`), instead of a setup
  hotspot at power-on. It can have an optional password.
* **City by name** (`Paris, FR`) or coordinates, instead of a QWeather location ID.
* **Time zone with daylight saving**, set automatically from the location, instead of a
  whole-hour UTC offset.
* **°F/mph, 12-hour clock and the update interval** can be changed (stock: °C, 24-hour, 30 min).
* **Firmware updates over Wi-Fi**, with a size check before uploading.
* **Night icons**, and wind speed instead of the wind force number.
* **Correct time at power-on**: no "1970-01-01" while it waits for internet time.

## Flashing (first time)

Takes about 15 minutes. You don't need to compile anything: the ready-made firmware is
`release/hu061-openmeteo-v1.1.0.bin`.

### What you need

* **A USB-to-serial adapter.** Either:
  * an **"ESP-01 USB programmer" adapter with a PROG/UART switch** (about $2). Easiest: the
    module plugs straight in, no wires; or
  * a **CH341A programmer** (the black one sold for flash chips), set to serial mode. It needs
    six jumper wires and two resistors, because it sends 5 V signals and the ESP-01S is a
    3.3 V chip.
* **esptool**, the official Espressif flashing program. It needs Python 3:

  ```bash
  pip install esptool          # or: pipx install esptool
  ```

  Windows: `py -m pip install esptool`. If the `esptool` command isn't found afterwards,
  use `python -m esptool` in its place in the commands below.

### 1. Take the ESP-01S out of the clock

Unplug the clock. **Take a photo first** so you can put the module back the same way round,
then pull the small blue/black ESP-01S board off its 8-pin socket. Its pins are labelled on
the back.

### 2. Connect it to the adapter

**ESP-01 USB adapter:** set the switch to **PROG** and plug the module in, the way round shown
on the adapter's printing or the seller's photo. Go to step 3.

**CH341A:**

1. Move the mode jumper to **pins 2-3** (marked TTL刷机 / serial). In the default position
   (1-2) it is a flash-chip programmer and the computer won't see a serial port.
2. Wire it like this, with short jumper wires:

   | CH341A pin | ESP-01S pin | |
   |---|---|---|
   | TXD | RX | **through the voltage divider below** |
   | RXD | TX | direct |
   | GND | GND | |
   | 3.3V (on the other header) | 3V3 (VCC) **and** EN (CH_PD) | |
   | GND | IO0 (GPIO0) | puts the chip in flashing mode |
   | 5V | nothing | **don't connect** |

   The voltage divider turns the CH341A's 5 V into about 3.3 V:

   ```
   CH341A TXD ──[ 1 kΩ ]──┬──────► ESP-01S RX
                          │
                       [ 2 kΩ ]
                          │
   CH341A GND ────────────┴──────► ESP-01S GND
   ```

   Any pair with a 1:2 ratio works (1 k + 2.2 k, 10 k + 20 k). To check it, plug the CH341A in
   *without* the ESP-01S and measure between the junction and GND: you should see about
   3.1–3.3 V.

Some people skip the divider and get away with it, but it can damage the ESP8266 over time.

### 3. Plug in and find the port

Plug the adapter into the computer **with GPIO0 already connected to GND** (or the switch on
PROG). The chip only enters flashing mode at the moment it gets power.

| System | Port name | |
|---|---|---|
| Linux | `/dev/ttyUSB0` | if you get "permission denied": `sudo usermod -aG dialout $USER`, then log out and in |
| Windows | `COM3`, `COM4`, … | see Device Manager → Ports. No port? Install the CH340/CH341 driver ("CH341SER") |
| macOS | `/dev/cu.usbserial-…` or `/dev/cu.wchusbserial…` | `ls /dev/cu.*` |

### 4. Back up the original firmware (recommended)

This is the **only** way to get the original firmware back later; nobody publishes it.
Replace `/dev/ttyUSB0` with your port:

```bash
esptool --port /dev/ttyUSB0 read-flash 0 0x100000 hu061-stock.bin
```

It takes about 2 minutes and should end with a 1,048,576-byte file. Keep it somewhere safe.

### 5. Flash the new firmware

**Unplug the adapter and plug it back in** (GPIO0 still on GND), then:

```bash
esptool --port /dev/ttyUSB0 write-flash 0x0 release/hu061-openmeteo-v1.1.0.bin
```

It takes about a minute. It worked if the output ends with **`Hash of data verified.`**
(Older esptool versions use `esptool.py` and `write_flash` / `read_flash` with underscores.)

### 6. Put it back

Unplug the adapter, **remove the GPIO0–GND wire** (or set the switch back to UART), and put
the ESP-01S back into the clock the same way round as in your photo. Then go on to
[Setting up](#setting-up).

### If something goes wrong

| Message or symptom | Fix |
|---|---|
| `No serial data received` / `Failed to connect` | The chip isn't in flashing mode. Check the GPIO0–GND wire, then unplug and replug the adapter. Check that TX and RX aren't swapped. |
| `Invalid head of packet` or garbled data | Usually the RX line or power. Check the divider, use shorter wires, make sure both GND wires are firm. Replug and try again; the first try after a failure often fails. |
| The port doesn't appear | CH341A: jumper on 2-3? Windows: install the CH341SER driver. Try another USB cable or port. |
| Flashing worked, but the screen stays dark | GPIO0 is still connected to GND, or the module is in the wrong way round. |

Nothing you do here can permanently break the module: if a write fails, just flash again.

### Going back to the original firmware

Same steps 1–3 and 5–6, but flash your backup:

```bash
esptool --port /dev/ttyUSB0 write-flash 0x0 hu061-stock.bin
```

### Why esptool and not the Arduino IDE or PlatformIO?

They all end up running esptool. The Arduino IDE's **Upload** button and PlatformIO's
`pio run -t upload` compile the source first, then call esptool to write the result. Using
esptool directly skips the compiling, so you only need it plus the ready-made `.bin`. You only
need the other tools if you want to change the code (see [Building from source](#building-from-source)).

## Setting up

1. Plug the clock into USB. If it remembers a Wi-Fi network from the original firmware, it
   connects to it. Otherwise it opens a hotspot called **HU061-Setup**: join it from your
   phone. The setup page usually opens by itself (if not, go to `192.168.4.1`). Pick your
   **2.4 GHz** network and enter the password.

   **Use a phone if you can.** Some laptops and tablets join the hotspot and get an address,
   but the setup page never loads. If that happens, try another device; a phone has worked in
   every test so far. (See *Known limits*.)
2. The clock shows its address, e.g. `http://192.168.1.50`. Open it in a browser on the same
   network (or try `http://weatherclock.local/`), type your city and press **Save**.
   Optional: **Name on the clock** (up to 15 characters, e.g. `Home`) replaces the city name
   or coordinates at the bottom right. Long names are cut to the room next to the page dots.

Forgot the address? Hold the button for 2 seconds.

## Button

| Action | Result |
|---|---|
| Short press | Update the weather now |
| Hold 2 s | Show the settings page address (press again to close) |
| Hold while plugging in | Wi-Fi setup hotspot **HU061-Setup** → open `192.168.4.1` |

## Pages

Settings page → **Pages**: tick the pages to show, move them with ▲/▼, and set how many
seconds each one stays on screen (one value for all, or a number next to a page to override
it). A page without data yet (indoor without a sensor, pushed pages before the first push)
is skipped automatically.

## Indoor sensor (optional)

The clock has no free pins, but the sensor shares the display's two I2C wires, so it is
simply connected in parallel with the display. Recommended: an **AHT20 + BMP280 combo board**
(temperature, humidity and pressure, about $2). Also supported: BME280, or a BMP280 alone
(no humidity). The clock finds whatever is connected at power-on (and looks again every
5 minutes).

| Sensor board | Clock (display header) |
|---|---|
| VIN / VCC | **3.3 V** (not 5 V: some boards would then put 5 V on the ESP's pins) |
| GND | GND |
| SDA | SDA (GPIO0) |
| SCL | SCL (GPIO2) |

* **Mount it outside the case** on a short cable: the ESP and its regulator warm the inside
  by a few degrees. If it still reads warm, set **Temperature correction** on the settings
  page (e.g. `-1.5`); humidity is corrected to match.
* Many "BME280" boards are really BMP280s (no humidity). The status table on the settings
  page shows which chips were found.

## Pressure page

Shows **station pressure** (what a barometer at your height reads, not the sea-level value
in weather reports): the trend is what matters. "falling fast" / "rising fast" appears at a
change of 6 hPa in 3 hours. Without a sensor the chart uses Open-Meteo's hourly values (marked
"model"); with a sensor it samples every 6 minutes ("sensor") and joins the two without a step.
Near the equator a twice-daily rise and fall of 2–3 hPa is normal.

## Claude usage page (optional)

Shows your Claude account's weekly limits (all models, plus per-model limits such as Fable)
with the time until they reset. The clock never holds your Claude login: one always-on
computer on your network (a home server, Raspberry Pi or container) reads the limits and
sends them to the clock. Setup: [`tools/push/README.md`](tools/push/README.md). Until the
first data arrives the page says **NO DATA**; it keeps the last numbers through restarts and
firmware updates (not through power loss).

### Push API

Anything else can be shown the same way: up to two more pushed pages, each with a title and
up to 3 bars or 3 lines of text.

```bash
curl -u admin:PASSWORD --data-urlencode slot=nas --data-urlencode title=NAS \
     --data-urlencode 'bar1=Disk|71' --data-urlencode 'line1=backup ok 03:10' \
     http://weatherclock.local/api/push
```

| Field | Meaning |
|---|---|
| `slot` | page name, 1–12 of `a-z 0-9 _ -` (`claude` uses the Claude layout) |
| `title` | up to 16 characters (default: the slot name) |
| `bar1`..`bar3` | `label\|percent\|reset time`: label up to 8 characters, reset time as Unix time (optional) |
| `line1`..`line3` | text lines of up to 24 characters (used if there are no bars) |
| `ttl` | seconds until the data counts as old (default 3600): the page then hides (`claude`: shows "stale") |
| `at` | Unix time the values were measured; older data never replaces newer |

`GET /api/push?slot=x` returns `{"boot":"…","at":…}` (the boot id changes when the clock
restarts, so a sender knows to send again); `DELETE /api/push?slot=x` removes a page. The
password (user `admin`) is the settings page password, if one is set. The full reference is
at the top of `hu061_weather_clock/push.h`.

## Later updates over Wi-Fi

Settings page → **Firmware update** → choose `release/hu061-openmeteo-vX.Y.Z.bin.gz` (the
gzip file). **v1.0.0 can update straight to v1.1.0**; settings are kept.

The update is stored in the free flash after the firmware that is running, so the room for an
update depends on the installed version. The update page shows the largest file the clock
accepts and refuses a bigger one before uploading; the settings page shows it too
("Update space"). If an update fails, the clock keeps running the old version and says why;
the cable method always works.

The clock also looks inside a `.gz` before installing it. It unpacks the first bytes and
refuses the file unless it holds firmware for this clock. At the end, it checks the size
stored in the gzip trailer, which catches most incomplete downloads. Without that check
(v1.0.0 and the ESP8266 core's own update page), a `.gz` that isn't firmware would be
unpacked over the start of the flash and the clock would only come back with the cable. Every release from 1.1.0 on leaves room for a same-size
successor. If you build your own firmware, see [Build options](#build-options).

## Building from source

Most people don't need this: the ready-made image is in `release/`. The source folder
`hu061_weather_clock/` is a normal Arduino sketch, so it builds in either tool below. Both
produce the same firmware (within a few hundred bytes).

### Arduino IDE (1.8 or 2.x)

1. **File → Preferences → Additional boards manager URLs:**
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`
2. **Boards Manager:** install **esp8266** by ESP8266 Community, version **3.1.2**.
3. **Library Manager:** install these exact versions (newer ones may work, but aren't tested):

   | Library | Author | Version |
   |---|---|---|
   | WiFiManager | tzapu | 2.0.17 |
   | ArduinoJson | Benoit Blanchon | 7.4.1 |
   | ESP8266 and ESP32 OLED driver for SSD1306 displays | ThingPulse | 4.6.1 |

4. Open `hu061_weather_clock/hu061_weather_clock.ino`. The other files open as tabs.
5. **Tools** menu:

   | Setting | Value |
   |---|---|
   | Board | Generic ESP8266 Module |
   | Flash Size | **1MB (FS:none OTA:~502KB)**: anything else and Wi-Fi updates won't fit |
   | Flash Mode | QIO (fast) |
   | Flash Frequency | 40MHz |
   | Reset Method | no dtr (aka ck): the CH341A can't reset the chip, you ground GPIO0 by hand |
   | Upload Speed | 115200 |
   | everything else | default |

6. **Recommended: two size settings** (see [Build options](#build-options)). The IDE has no
   per-sketch setting for them, but the board package reads an extra file: create
   `platform.local.txt` next to the esp8266 package's `platform.txt` with these lines:

   ```
   compiler.cpp.extra_flags=-DWM_NODEBUG
   build.float=
   ```

   The folder is `~/.arduino15/packages/esp8266/hardware/esp8266/3.1.2/` (Linux),
   `~/Library/Arduino15/packages/esp8266/hardware/esp8266/3.1.2/` (macOS) or
   `%LOCALAPPDATA%\Arduino15\packages\esp8266\hardware\esp8266\3.1.2\` (Windows). It applies
   to every sketch built with that package: the first line removes WiFiManager's serial debug
   text, the second removes float support from `printf`/`scanf` (a sketch that prints floats
   with `printf("%f")` would print nothing; `Serial.print(x)` and `String(x)` still work).
   Restart the IDE afterwards.
7. **Upload** (with GPIO0 grounded and the module power-cycled, as above), or
   **Sketch → Export Compiled Binary** to get a `.bin` for esptool, then check it and make the
   Wi-Fi update file with `python3 tools/ota_check.py <the .bin>` (see below).

### arduino-cli

The board settings and library versions are pinned in `hu061_weather_clock/sketch.yaml`:

```bash
arduino-cli compile --profile hu061 --build-property "build.extra_flags=-DWM_NODEBUG" \
    --build-property "build.float=" --output-dir build hu061_weather_clock
python3 tools/ota_check.py build/hu061_weather_clock.ino.bin     # -> .bin.gz + OTA check
arduino-cli upload  --profile hu061 -p /dev/ttyUSB0 --input-dir build hu061_weather_clock
```

### PlatformIO

Everything is pinned in `platformio.ini`:

```bash
pio run                      # -> .pio/build/hu061/firmware.bin and firmware.bin.gz, + OTA check
pio run -t upload            # flash over /dev/ttyUSB0
```

Both size settings are already in `platformio.ini` (`-DWM_NODEBUG`, and
`tools/no_float_printf_pio.py` for the float one), and the OTA check runs after every build.

### Build options

**Pages and sensor drivers** are chosen in `hu061_weather_clock/pages_config.h`: set one to
`0` to leave it out of the firmware completely. Pages that are built in can still be switched
off on the settings page, so leave them in unless you need the flash. PlatformIO can also set
them without editing the file, e.g. `build_flags = -DWM_NODEBUG -DWITH_PAGE_PUSH=0`.

| Switch | Default | What it is | Saves when 0 (gzipped) |
|---|---|---|---|
| `WITH_PAGE_CLOCK` | 1 | date + time | 0.3 KB |
| `WITH_PAGE_WEATHER_COMPACT` | 1 | weather now + tomorrow | 0.8 KB |
| `WITH_PAGE_WEATHER` | 1 | v1.0.0 current weather screen (off at run time) | 0.4 KB |
| `WITH_PAGE_FORECAST` | 1 | v1.0.0 3-day forecast screen (off at run time) | 0.3 KB |
| `WITH_PAGE_INDOOR` | 1 | indoor temperature + humidity | 0.8 KB |
| `WITH_PAGE_PRESSURE` | 1 | 12 h pressure chart | 3.1 KB |
| `WITH_PAGE_PUSH` | 1 | push API, Claude page, 2 pushed pages | 3.3 KB |
| `WITH_SENSOR_AHT20` | 1 | AHT20 driver | 0.5 KB |
| `WITH_SENSOR_BMX280` | 1 | BMP280 / BME280 driver | 1.7 KB |
| both sensor drivers 0 | | also leaves out the indoor page | 4.7 KB |
| `WITH_HTTPS` | 1 | HTTPS to Open-Meteo; 0 = plain HTTP (no certificate check either way; HTTP also lets others on the path see your location) | **75 KB**, and ~20 KB more free RAM |

**Size settings** (both set in `platformio.ini`; for arduino-cli and the Arduino IDE see above):

| Setting | What it removes | Saves (gzipped) |
|---|---|---|
| `-DWM_NODEBUG` | WiFiManager's serial debug text | 6 KB |
| `build.float=` (PlatformIO: `tools/no_float_printf_pio.py`) | float support in `printf`/`scanf`, which the ESP8266 core links into every build; this firmware doesn't use it | 5 KB |

Without them the firmware works, but can't be replaced over Wi-Fi by a build of the same size.

### Will it fit an update over Wi-Fi?

`tools/ota_check.py` writes the `.bin.gz` and says whether it fits (PlatformIO runs it after
every build):

```
OTA check: firmware.bin
  size               596032 B raw,  413724 B gzipped (written to .bin.gz)
  replace itself    yes (margin +12260 B): a later build of the same size can be uploaded over this one
  install over      any build up to 606208 B raw (needs <= 413724 B gz free)
```

* **replace itself**: once this build is installed, can a build of the same size be uploaded
  over it? If not, later updates need a smaller build or the cable.
* **install over**: the largest installed firmware (raw size, shown on the update page) this
  file can be uploaded over. `--running 591648` checks against a specific one (591,648 B is v1.0.0).

The rule: the largest upload is 1,028,096 B minus the installed firmware's size (rounded up to
4 KB) minus 4 KB. Compressed sizes differ by about 1 KB between gzip tools; upload the
`.bin.gz` the check wrote.

### Adding a page

1. Write `hu061_weather_clock/page_<name>.cpp` that draws one screen and defines
   `const Page PAGE_<NAME> = {"<name>", "Title on the settings page", draw, available, true};`
   (see `pages.h`; `page_forecast.cpp` is a short example). Use the fonts `FONT_10/16/24`
   and `ICONS_21/36` from `app.h`, not the font arrays directly (each direct use would add a
   copy of the font to the firmware).
2. Add a `WITH_PAGE_<NAME>` switch to `pages_config.h`.
3. Add it to `ALL_PAGES` in `registry.cpp`. Its position there is the default order.

Data that has to be fetched or measured goes into a *provider* (`provider_*.cpp`, listed in
`ALL_PROVIDERS`): it runs on its own schedule while the screen stands still, and pages only
read what it stored.

### Host unit tests

Time-zone parsing and settings migration, the sensor formulas and pressure history, and the
`.gz` check of the update page (needs zlib; optional arguments: `.bin` files to test as well):

```bash
g++ -std=c++17 -Itest/host -Ihu061_weather_clock -include climits -o test/host/test_tz \
    test/host/test_tz.cpp hu061_weather_clock/config.cpp && test/host/test_tz
g++ -std=c++17 -Ihu061_weather_clock -o test/host/test_sensors test/host/test_sensors.cpp \
    hu061_weather_clock/sensor_math.cpp hu061_weather_clock/pressure_history.cpp && test/host/test_sensors
g++ -std=c++17 -Ihu061_weather_clock -o test/host/test_gz_peek test/host/test_gz_peek.cpp \
    hu061_weather_clock/gz_peek.cpp -lz && test/host/test_gz_peek .pio/build/hu061/firmware.bin
```

### Making a release

1. Bump `FW_VERSION` in `hu061_weather_clock/version.h`.
2. Build with PlatformIO (default options: all pages, both sensor drivers, HTTPS,
   `WM_NODEBUG`, no float `printf`). Never release a plain Arduino IDE build.
3. The OTA check must say **replace itself: yes**, and
   `python3 tools/ota_check.py .pio/build/hu061/firmware.bin --running 591648` must say
   **fits** (straight update from v1.0.0). If not, make room first; don't release.
4. Copy `firmware.bin` and `firmware.bin.gz` to `release/hu061-openmeteo-vX.Y.Z.bin` / `.bin.gz`.

## Files

| File | Purpose |
|---|---|
| `hu061_weather_clock/hu061_weather_clock.ino` | setup/loop, Wi-Fi, button, time zone |
| `hu061_weather_clock/pages_config.h` | build options: which pages, sensor drivers, HTTPS |
| `hu061_weather_clock/pages.h`, `registry.cpp` | page/provider framework, the lists of pages and providers |
| `hu061_weather_clock/page_*.cpp` | one file per page |
| `hu061_weather_clock/provider_openmeteo.cpp` | weather updates (schedule, retries) |
| `hu061_weather_clock/weather.cpp` | Open-Meteo geocoding + forecast + pressure, WMO code → icon/text |
| `hu061_weather_clock/provider_sensors.cpp`, `sensor_math.*` | indoor sensors (AHT20, BMP280/BME280) |
| `hu061_weather_clock/pressure*.{h,cpp}` | 12 h pressure history (sensor and Open-Meteo) |
| `hu061_weather_clock/push.*` | push API and its storage |
| `hu061_weather_clock/display.cpp` | display setup, messages, bottom bar with page dots (layout from the stock firmware / ThingPulse demo) |
| `hu061_weather_clock/web.cpp` | settings page, firmware update page |
| `hu061_weather_clock/gz_peek.*` | unpacks the first bytes of an uploaded `.gz` to check it is firmware |
| `hu061_weather_clock/config.cpp` | settings in flash (with checksum), time-zone strings |
| `hu061_weather_clock/fonts.h` | Meteocons fonts (same bytes as the stock firmware) |
| `hu061_weather_clock/version.h` | firmware version |
| `hu061_weather_clock/sketch.yaml` | pinned board/library setup for arduino-cli |
| `platformio.ini` | the same for PlatformIO (`src_dir` points at the sketch folder) |
| `tools/ota_check.py` | OTA size check, writes the `.bin.gz` (`ota_check_pio.py` runs it in PlatformIO) |
| `tools/no_float_printf_pio.py` | PlatformIO: leaves float `printf`/`scanf` support out (saves 5 KB) |
| `tools/push/` | Claude usage sender for an always-on computer |
| `test/host/` | unit tests that run on the PC |
| `release/` | ready-to-flash images |

## Known limits

* Open-Meteo sometimes answers **503 "overloaded"**, in bursts. The clock keeps showing the
  last weather and tries again after about 10 s, 30 s and 2 minutes, then every 5 minutes
  (each wait varied a little at random). A "!" before the place name means two or more tries
  in a row failed; the settings page shows the error.
* HTTPS certificates aren't checked (as in the stock firmware); the weather isn't secret.
  `WITH_HTTPS=0` drops HTTPS altogether to save flash.
* With time zone **auto**, a daylight-saving change shows up at the next weather update
  (≤ the update interval). Use a POSIX rule if you need it on the exact minute.
* An indoor sensor inside the case reads a few degrees warm; mount it outside.
* The update page checks the start and the end of a `.gz`, not every byte in between. A file
  damaged in the middle can still leave the clock unbootable until a cable reflash. Upload
  the `.bin.gz` straight from the build or the release.
* Some laptops and tablets can't use the **HU061-Setup** hotspot. They join it and get an
  address, but nothing loads, and they can't even ping `192.168.4.1`. A phone has always
  worked. The cause seems to lie between those devices and the ESP8266's built-in hotspot.
  The firmware's code is the same as v1.0.0's, and switching the hotspot to 802.11g didn't help.
* Pushed pages are kept through restarts and updates, but not through power loss: the sender
  sends them again.
* The Claude usage page relies on the endpoint behind Claude Code's `/usage` screen, which
  isn't a documented API and may change.

## License

MIT, see [LICENSE.md](LICENSE.md). Parts by others:

* **Meteocons fonts** in `fonts.h`: MIT, © 2015 Daniel Eichhorn (ThingPulse); the notice is in
  the file. The screen layout follows ThingPulse's WeatherStationDemo (also MIT).
* **Libraries** (downloaded at build time, not included here): WiFiManager, ArduinoJson and
  the ThingPulse SSD1306 driver (all MIT), and the ESP8266 Arduino core (LGPL 2.1). The
  ready-made `.bin` files contain all of these. Their full source is public, and this
  project's source is here, so anyone can rebuild or modify the firmware.
* **Weather data** by [Open-Meteo](https://open-meteo.com/) (CC BY 4.0).

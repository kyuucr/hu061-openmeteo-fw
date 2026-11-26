#!/usr/bin/env python3
"""Will this firmware fit an over-the-air update? Also writes the .bin.gz to upload.

  python3 tools/ota_check.py firmware.bin                      # can it replace itself / older builds?
  python3 tools/ota_check.py firmware.bin --running 591648     # installed over a build of that raw size
  python3 tools/ota_check.py firmware.bin --running old.bin    # ... or over that .bin file

PlatformIO runs it after every build (extra_scripts in platformio.ini). For Arduino IDE /
arduino-cli builds, run it on the exported .bin.

The rule (ESP8266 Arduino core 3.1.2, 1 MB flash with the eagle.flash.1m.ld layout):
the update is written into the free space after the running firmware, then the boot loader
unpacks it. The /update page doesn't know the file size beforehand, so it reserves the
free space minus one 4 KB sector:

    max upload = 1,028,096 - running raw size rounded up to 4 KB - 4,096

A file that is too big fails during the upload with "Not Enough Space"; the running
firmware is not touched. The clock's settings page shows its own limit ("Update space").
"""
import argparse
import gzip
import os
import sys

UPDATE_END = 0xFB000          # FS_start - 0x40200000 in eagle.flash.1m.ld
SECTOR = 4096
MAX_SKETCH = 1023984          # largest image for serial flashing (PlatformIO "maximum program size")


def round_up(n):
    return (n + SECTOR - 1) // SECTOR * SECTOR


def upload_limit(running_raw):
    """Largest .bin.gz the /update page accepts while a firmware of this raw size runs."""
    return UPDATE_END - round_up(running_raw) - SECTOR


def max_running_for(gz):
    """Largest raw size of an installed firmware this .bin.gz can still be uploaded over."""
    return (UPDATE_END - SECTOR - gz) // SECTOR * SECTOR


def check(path, running=None, write_gz=True, out=sys.stdout):
    data = open(path, "rb").read()
    raw = len(data)
    gz_data = gzip.compress(data, compresslevel=9, mtime=0)
    gz = len(gz_data)
    if write_gz:
        with open(path + ".gz", "wb") as f:
            f.write(gz_data)

    ok = True
    p = lambda *a: print(*a, file=out)
    p("OTA check: %s" % os.path.basename(path))
    p("  size              %7d B raw, %7d B gzipped (%s)" % (raw, gz, "written to .bin.gz" if write_gz else "not written"))
    if raw > MAX_SKETCH:
        p("  serial flashing   TOO BIG: over %d B" % MAX_SKETCH)
        ok = False
    self_margin = upload_limit(raw) - gz
    p("  replace itself    %s (margin %+d B): a later build of the same size can be uploaded over this one"
      % ("yes" if self_margin >= 0 else "NO ", self_margin) if self_margin >= 0 else
      "  replace itself    NO (%+d B): once installed, a same-size build can't be uploaded over it" % self_margin)
    ok = ok and self_margin >= 0
    p("  install over      any build up to %d B raw (needs <= %d B gz free)" % (max_running_for(gz), gz))
    if running is not None:
        m = upload_limit(running) - gz
        p("  over %7d B     %s (margin %+d B)" % (running, "fits" if m >= 0 else "DOES NOT FIT", m))
        ok = ok and m >= 0
    return ok


def main():
    ap = argparse.ArgumentParser(description="Check whether a firmware .bin fits an OTA update.")
    ap.add_argument("bin")
    ap.add_argument("--running", help="raw size in bytes, or a .bin file, of the firmware installed now")
    ap.add_argument("--no-gz", action="store_true", help="don't write the .bin.gz")
    args = ap.parse_args()
    running = None
    if args.running:
        running = os.path.getsize(args.running) if os.path.exists(args.running) else int(args.running)
    return 0 if check(args.bin, running, not args.no_gz) else 1


if __name__ == "__main__":
    sys.exit(main())

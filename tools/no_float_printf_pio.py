# PlatformIO hook: drop "-u _printf_float -u _scanf_float", which the ESP8266 core adds to every
# link. They force printf/scanf float support (about 6 KB) into the firmware, which nothing
# here uses (String(x, digits) formats numbers without it). Arduino IDE / arduino-cli: set
# build.float to nothing instead (see README, "Building from source").
Import("env")  # noqa: F821  (provided by PlatformIO)

flags = list(env["LINKFLAGS"])  # noqa: F821
for sym in ("_printf_float", "_scanf_float"):
    for i in range(len(flags) - 1):
        if flags[i] == "-u" and flags[i + 1] == sym:
            del flags[i:i + 2]
            break
env.Replace(LINKFLAGS=flags)  # noqa: F821

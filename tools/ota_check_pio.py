# PlatformIO hook: after each build, write firmware.bin.gz and print whether it fits an
# over-the-air update (see tools/ota_check.py). It only warns; the build still succeeds.
import os
import sys

Import("env")  # noqa: F821  (provided by PlatformIO)

sys.path.insert(0, os.path.join(env.subst("$PROJECT_DIR"), "tools"))  # noqa: F821
import ota_check  # noqa: E402


def after_bin(source, target, env):
    path = target[0].get_abspath()
    if not ota_check.check(path):
        print("WARNING: this firmware does not leave room for over-the-air updates (see above)")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", after_bin)  # noqa: F821

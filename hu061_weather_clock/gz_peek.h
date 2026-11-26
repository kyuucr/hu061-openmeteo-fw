// Looks inside the start of a gzip file without unpacking all of it.
//
// The ESP8266 core accepts any .gz upload unchecked, and the boot loader then unpacks it over
// the start of flash. So the /update page unpacks the first bytes itself and refuses a .gz
// that doesn't hold a firmware image.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Unpacks the first `n` bytes of the gzip data in `in` (the first `len` bytes of the file)
// into `out`. Returns true if it got all `n` bytes. False: not gzip, damaged, or `len` too
// short to reach them. Uses about 1.2 KB of heap while it runs.
bool gzPeek(const uint8_t *in, size_t len, uint8_t *out, size_t n);

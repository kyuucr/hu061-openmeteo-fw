// gzPeek against zlib: every deflate block type and strategy, gzip header options,
// damaged and truncated input. Optional arguments: real .bin files to check as well.
// Build: g++ -std=c++17 -Ihu061_weather_clock -o test/host/test_gz_peek test/host/test_gz_peek.cpp
//        hu061_weather_clock/gz_peek.cpp -lz
// Run:   test/host/test_gz_peek [firmware.bin ...]
#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "gz_peek.h"

static int fails = 0, checks = 0;
typedef std::vector<uint8_t> Bytes;

static void expect(bool ok, const std::string &what) {
  checks++;
  if (!ok) { printf("FAIL %s\n", what.c_str()); fails++; }
}

// gzip with zlib, optionally with a file name / extra field / comment in the header.
static Bytes gzip(const Bytes &data, int level, int strategy, bool header = false) {
  z_stream z{};
  deflateInit2(&z, level, Z_DEFLATED, 15 + 16, 9, strategy);
  gz_header h{};
  static char name[] = "firmware.bin", comment[] = "hello";
  static unsigned char extra[] = {1, 2, 3, 4, 5};
  if (header) {
    h.name = (Bytef *)name;
    h.comment = (Bytef *)comment;
    h.extra = extra;
    h.extra_len = sizeof extra;
    h.hcrc = 1;
    deflateSetHeader(&z, &h);
  }
  Bytes out(deflateBound(&z, data.size()) + 64);
  z.next_in = (Bytef *)data.data();
  z.avail_in = data.size();
  z.next_out = out.data();
  z.avail_out = out.size();
  deflate(&z, Z_FINISH);
  out.resize(z.total_out);
  deflateEnd(&z);
  return out;
}

// Like the first chunk of an upload: at most 2048 bytes.
static bool peek(const Bytes &gz, uint8_t *out, size_t n, size_t chunk = 2048) {
  return gzPeek(gz.data(), gz.size() < chunk ? gz.size() : chunk, out, n);
}

static void roundTrip(const Bytes &data, const std::string &name) {
  const int strategies[] = {Z_DEFAULT_STRATEGY, Z_FIXED, Z_HUFFMAN_ONLY, Z_RLE, Z_FILTERED};
  for (int level : {0, 1, 6, 9})
    for (int st : strategies)
      for (bool header : {false, true})
        for (size_t n : {4, 64, 600}) {
          if (n > data.size()) continue;
          Bytes gz = gzip(data, level, st, header);
          std::vector<uint8_t> out(n);
          bool ok = peek(gz, out.data(), n) && !memcmp(out.data(), data.data(), n);
          char what[160];
          snprintf(what, sizeof what, "%s level %d strategy %d header %d first %zu", name.c_str(), level, st,
                   header, n);
          expect(ok, what);
        }
}

static Bytes readFile(const char *path) {
  Bytes b;
  FILE *f = fopen(path, "rb");
  if (!f) return b;
  uint8_t buf[4096];
  size_t r;
  while ((r = fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + r);
  fclose(f);
  return b;
}

int main(int argc, char **argv) {
  std::mt19937 rng(1);

  // A fake firmware: ESP8266 image header, then code-like data.
  Bytes fw = {0xE9, 0x01, 0x02, 0x20};
  for (int i = 0; i < 200000; i++) fw.push_back(i % 7 == 0 ? rng() & 0xFF : (i * 13) & 0x3F);
  roundTrip(fw, "fake firmware");

  // Early back references: the first bytes repeat (distance 1, then longer).
  Bytes rep(5000, 0xE9);
  roundTrip(rep, "all 0xE9");
  Bytes pat;
  for (int i = 0; i < 5000; i++) pat.push_back("\xE9\x01\x02\x20" "abc"[i % 7]);
  roundTrip(pat, "repeating pattern");

  // Incompressible data (stored blocks / long literal runs).
  Bytes rnd;
  for (int i = 0; i < 100000; i++) rnd.push_back(rng());
  rnd[0] = 0xE9;
  roundTrip(rnd, "random");

  // Text, i.e. a .gz that isn't firmware: unpacks fine, just doesn't start with 0xE9.
  std::string text;
  for (int i = 0; i < 300; i++) text += "This is not a firmware image. ";
  Bytes txt(text.begin(), text.end());
  uint8_t h[4];
  expect(peek(gzip(txt, 9, Z_DEFAULT_STRATEGY), h, 4) && h[0] == 'T', "text .gz unpacks to 'T'");

  // Real firmware files given on the command line.
  for (int i = 1; i < argc; i++) {
    Bytes f = readFile(argv[i]);
    expect(f.size() > 1000 && f[0] == 0xE9, std::string("read ") + argv[i]);
    if (f.size() > 1000) roundTrip(f, argv[i]);
  }

  // Must be refused.
  Bytes good = gzip(fw, 9, Z_DEFAULT_STRATEGY);
  expect(!peek(Bytes(good.begin(), good.begin() + 12), h, 4), "header only");
  expect(!peek(Bytes(good.begin(), good.begin() + 30), h, 4), "cut inside the Huffman tables");
  expect(!gzPeek(fw.data(), 2048, h, 4), "not gzip (raw .bin)");
  Bytes bad = good;
  bad[2] = 7;
  expect(!peek(bad, h, 4), "compression method not deflate");
  bad = good;
  bad[10] ^= 0x06;  // block type 3 (reserved) or a broken table
  expect(!peek(bad, h, 4) || memcmp(h, fw.data(), 4), "damaged first block");
  int refused = 0;
  for (int t = 0; t < 2000; t++) {  // random data behind a valid gzip header
    Bytes junk = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 3};
    for (int i = 0; i < 2048; i++) junk.push_back(rng());
    if (!peek(junk, h, 4) || h[0] != 0xE9) refused++;
  }
  expect(refused >= 1990, "random junk after a gzip header is refused (" + std::to_string(refused) + "/2000)");

  printf("%d checks, %d failed\n", checks, fails);
  return fails != 0;
}

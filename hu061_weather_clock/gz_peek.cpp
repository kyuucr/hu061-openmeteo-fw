// A minimal inflate (RFC 1951, after Mark Adler's puff.c) that stops after a few bytes of
// output. Back references can only point into those bytes, so no 32 KB window is needed.
#include "gz_peek.h"

#include <stdlib.h>
#include <string.h>

namespace {

struct Huffman {
  uint16_t count[16];  // codes of each length
  uint16_t *symbol;    // symbols in canonical order
};

struct State {
  const uint8_t *in, *end;
  uint32_t buf;
  uint8_t cnt;
  bool err;
  uint8_t *out;
  size_t have, want;
  uint16_t litSym[288], distSym[30];
  uint8_t lengths[288 + 32];
  Huffman lit, dist;

  uint32_t bits(uint8_t need) {
    uint32_t v = buf;
    while (cnt < need) {
      if (in == end) { err = true; return 0; }
      v |= (uint32_t)*in++ << cnt;
      cnt += 8;
    }
    buf = v >> need;
    cnt -= need;
    return v & ((1UL << need) - 1);
  }

  int decode(const Huffman &h) {
    int code = 0, first = 0, index = 0;
    for (uint8_t len = 1; len < 16; len++) {
      code |= bits(1);
      int c = h.count[len];
      if (code - c < first) return h.symbol[index + (code - first)];
      index += c;
      first = (first + c) << 1;
      code <<= 1;
      if (err) return -1;
    }
    return -1;
  }

  // Codes from code lengths. False if over-subscribed (incomplete codes are fine here).
  static bool build(Huffman &h, const uint8_t *len, int n) {
    memset(h.count, 0, sizeof(h.count));
    for (int s = 0; s < n; s++) h.count[len[s]]++;
    int left = 1;
    for (int l = 1; l < 16; l++) {
      left = (left << 1) - h.count[l];
      if (left < 0) return false;
    }
    uint16_t offs[16];
    offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h.count[l];
    for (int s = 0; s < n; s++)
      if (len[s]) h.symbol[offs[len[s]]++] = s;
    return true;
  }

  bool stored() {
    buf = cnt = 0;  // skip to a byte boundary
    if (end - in < 4) return false;
    unsigned n = in[0] | in[1] << 8;
    if ((unsigned)(in[2] | in[3] << 8) != (~n & 0xFFFF)) return false;
    in += 4;
    while (n-- && have < want) {
      if (in == end) return false;
      out[have++] = *in++;
    }
    return true;
  }

  bool fixed() {
    int s = 0;
    for (; s < 144; s++) lengths[s] = 8;
    for (; s < 256; s++) lengths[s] = 9;
    for (; s < 280; s++) lengths[s] = 7;
    for (; s < 288; s++) lengths[s] = 8;
    build(lit, lengths, 288);
    memset(lengths, 5, 30);
    build(dist, lengths, 30);
    return codes();
  }

  bool dynamic() {
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
    if (err || nlen > 286 || ndist > 30) return false;
    memset(lengths, 0, 19);
    for (int i = 0; i < ncode; i++) lengths[order[i]] = bits(3);
    if (err || !build(lit, lengths, 19)) return false;  // the code-length code, in lit
    int i = 0;
    while (i < nlen + ndist) {
      int sym = decode(lit);
      if (sym < 0) return false;
      if (sym < 16) { lengths[i++] = sym; continue; }
      uint8_t v = 0;
      int rep;
      if (sym == 16) {
        if (i == 0) return false;
        v = lengths[i - 1];
        rep = 3 + bits(2);
      } else {
        rep = sym == 17 ? 3 + bits(3) : 11 + bits(7);
      }
      if (err || i + rep > nlen + ndist) return false;
      while (rep--) lengths[i++] = v;
    }
    if (!lengths[256]) return false;  // no end-of-block code
    if (!build(lit, lengths, nlen) || !build(dist, lengths + nlen, ndist)) return false;
    return codes();
  }

  bool codes() {
    while (have < want) {
      int sym = decode(lit);
      if (sym < 0) return false;
      if (sym < 256) { out[have++] = sym; continue; }
      if (sym == 256) return true;
      sym -= 257;  // length: 3..258
      if (sym > 28) return false;
      unsigned len;
      if (sym < 8) len = sym + 3;
      else if (sym == 28) len = 258;
      else { uint8_t e = (sym >> 2) - 1; len = ((4u + (sym & 3)) << e) + 3 + bits(e); }
      int d = decode(dist);
      if (d < 0 || d > 29) return false;
      unsigned back;
      if (d < 4) back = d + 1;
      else { uint8_t e = (d >> 1) - 1; back = ((2u + (d & 1)) << e) + 1 + bits(e); }
      if (err || back > have) return false;  // points before the start
      while (len-- && have < want) { out[have] = out[have - back]; have++; }
    }
    return true;
  }
};

}  // namespace

bool gzPeek(const uint8_t *in, size_t len, uint8_t *out, size_t n) {
  // gzip header (RFC 1952): magic, deflate, flags, mtime, xfl, os, then optional fields
  if (len < 18 || in[0] != 0x1f || in[1] != 0x8b || in[2] != 8 || (in[3] & 0xE0)) return false;
  const uint8_t flags = in[3];
  size_t p = 10;
  if (flags & 4) {  // FEXTRA
    if (p + 2 > len) return false;
    p += 2 + (in[p] | in[p + 1] << 8);
  }
  for (uint8_t f = 8; f <= 16; f <<= 1)  // FNAME, FCOMMENT: zero-terminated
    if (flags & f) {
      while (p < len && in[p]) p++;
      p++;
    }
  if (flags & 2) p += 2;  // FHCRC
  if (p >= len) return false;

  State *s = (State *)malloc(sizeof(State));
  if (!s) return false;
  memset(s, 0, sizeof(State));
  s->in = in + p;
  s->end = in + len;
  s->out = out;
  s->want = n;
  s->lit.symbol = s->litSym;
  s->dist.symbol = s->distSym;
  bool ok = true, last = false;
  while (ok && !last && s->have < n) {
    last = s->bits(1);
    switch (s->bits(2)) {
      case 0: ok = s->stored(); break;
      case 1: ok = s->fixed(); break;
      case 2: ok = s->dynamic(); break;
      default: ok = false;
    }
    ok = ok && !s->err;
  }
  ok = ok && s->have == n;
  free(s);
  return ok;
}

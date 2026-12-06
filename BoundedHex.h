#ifndef P1P2_BOUNDED_HEX_H
#define P1P2_BOUNDED_HEX_H
#include <stdint.h>
#include <stddef.h>

static inline int p1p2HexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
static inline bool p1p2HexSpace(char c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
// Never returns a truncated frame as valid; count is zero on any failure.
static inline bool p1p2ParseHex(const char* src, uint8_t* dst, size_t capacity, uint16_t& count) {
  count = 0;
  if (!src || !dst) return false;
  while (*src) {
    while (p1p2HexSpace(*src)) ++src;
    if (!*src) break;
    const int hi = p1p2HexNibble(*src++);
    if (hi < 0 || !*src) { count = 0; return false; }
    const int lo = p1p2HexNibble(*src++);
    if (lo < 0 || count >= capacity || count == UINT16_MAX) { count = 0; return false; }
    dst[count++] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return true;
}

// Pseudo packets use Daikin-style type headers even in H_SERIES; validate
// their XOR without interpreting byte 2 as an H-NET length.
static inline bool p1p2ValidHFrame(const uint8_t* data, uint16_t length, bool pseudo) {
  if (!data || length < 2 || length > 144) return false;
  if (!pseudo && length == 2 && data[1] == 0x06) return true;
  if (!pseudo && (length < 9 || length > 143 || data[2] != length)) return false;
  uint8_t sum = 0;
  for (uint16_t i = 1; i < length - 1; ++i) sum ^= data[i];
  return sum == data[length - 1];
}
#endif

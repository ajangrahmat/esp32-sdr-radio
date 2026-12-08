// Perhitungan register Si5351 (C++ murni, bisa dites di komputer)
#pragma once
#include <stdint.h>

struct SiPlan {
  uint32_t divider;     // pembagi output (genap)
  uint32_t a, b, c;     // pengali PLL = a + b/c
};

static inline SiPlan siPlan(uint32_t outHz, uint32_t xtalHz, bool quadrature) {
  SiPlan p;
  uint32_t d = (750000000UL / outHz) & ~1UL;
  if (quadrature && d > 126) d = 126;   // register fase hanya 7 bit
  if (d > 2048) d = 2048;
  if (d < 6) d = 6;
  p.divider = d;
  uint64_t vco = (uint64_t)outHz * d;
  p.c = 1048575UL;
  p.a = (uint32_t)(vco / xtalHz);
  p.b = (uint32_t)(((vco % xtalHz) * p.c + xtalHz / 2) / xtalHz);
  if (p.b >= p.c) { p.a++; p.b = 0; }
  return p;
}

// 8 byte register multisynth / PLL untuk nilai a + b/c
static inline void siPack(uint32_t a, uint32_t b, uint32_t c, uint8_t r[8]) {
  uint32_t f = (uint32_t)((128ULL * b) / c);
  uint32_t p1 = 128 * a + f - 512;
  uint32_t p2 = (uint32_t)(128ULL * b - (uint64_t)c * f);
  uint32_t p3 = c;
  r[0] = p3 >> 8;  r[1] = p3;
  r[2] = (p1 >> 16) & 3;  r[3] = p1 >> 8;  r[4] = p1;
  r[5] = ((p3 >> 12) & 0xF0) | ((p2 >> 16) & 0x0F);
  r[6] = p2 >> 8;  r[7] = p2;
}

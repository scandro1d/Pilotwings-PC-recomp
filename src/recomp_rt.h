// Runtime interface used by the recompiled 65816 code (gen/pw_gen_*.c).
// ALU semantics follow LakeSnes' cpu.c (MIT, see src/snes/LICENSE-LakeSnes.txt) exactly,
// so recompiled blocks and the interpreter fallback behave identically.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "snes/cpu.h"

#if defined(__clang__)
#pragma clang diagnostic ignored "-Wunused-function"
#endif

typedef void (*BlockFn)(void);
typedef struct RecompEntry {
  uint32_t key;     // (bank << 18) | (pc << 2) | (m << 1) | x
  uint16_t ninsn;   // instructions in the block (used by the self-test)
  BlockFn fn;
} RecompEntry;

extern const RecompEntry g_recomp_table[];
extern const int g_recomp_count;
extern const char g_recomp_rom_sha1[];

extern int g_vehicleShake;  // Pilotwings: keep the 1-px engine vibration of the player sprite
extern int g_wsObjMargin;  // same, not capped: object / sprite ranges (no tilemap to overlap)
extern int g_wsLevelHits;  // bumped by level-only code (object range checks): tells the PPU a level is on screen
extern int g_wsLevelAge;   // frames since that code last ran (rt_run_frame)
extern int g_wsMargin;  // widescreen extension in px rounded up to 8 (0 = off); used by imm overrides
extern uint8_t* g_wram;  // 128 KB work RAM (also used directly by override hooks)
extern Cpu* g_cpu;
#define C g_cpu
extern int32_t g_cyc;  // CPU cycles not yet given to the hardware
#define CYC(n) (g_cyc += (n))

#ifdef PW_SELFTEST
uint8_t st_read(uint32_t a);
void st_write(uint32_t a, uint8_t v);
static inline uint8_t R8(uint32_t a) { return st_read(a); }
static inline void W8(uint32_t a, uint8_t v) { st_write(a, v); }
#else
extern uint8_t* g_wram;
extern const uint8_t* g_rom;
extern uint32_t g_rom_mask;
uint8_t rt_io_read(uint32_t a);
void rt_io_write(uint32_t a, uint8_t v);

static inline uint8_t R8(uint32_t a) {
  uint32_t bank = a >> 16, off = a & 0xffff;
  if ((bank & 0xfe) == 0x7e) return g_wram[a & 0x1ffff];
  if (!(bank & 0x40)) {
    if (off < 0x2000) return g_wram[off];
    if ((off & 0x8000) && (bank & 0x70) != 0x30) return g_rom[(((bank & 0x3f) << 15) | (off & 0x7fff)) & g_rom_mask];
  }
  return rt_io_read(a);
}
static inline void W8(uint32_t a, uint8_t v) {
  uint32_t bank = a >> 16, off = a & 0xffff;
  if ((bank & 0xfe) == 0x7e) { g_wram[a & 0x1ffff] = v; return; }
  if (!(bank & 0x40) && off < 0x2000) { g_wram[off] = v; return; }
  rt_io_write(a, v);
}
#endif

static inline uint16_t R16(uint32_t lo, uint32_t hi) { uint8_t l = R8(lo); return (uint16_t)(l | (R8(hi) << 8)); }
static inline void W16(uint32_t lo, uint32_t hi, uint16_t v) { W8(lo, (uint8_t)v); W8(hi, (uint8_t)(v >> 8)); }

static inline void ZN8(uint32_t v) { C->z = (v & 0xff) == 0; C->n = (v & 0x80) != 0; }
static inline void ZN16(uint32_t v) { C->z = (v & 0xffff) == 0; C->n = (v & 0x8000) != 0; }

static inline uint8_t GETP(void) {
  return (uint8_t)((C->n << 7) | (C->v << 6) | (C->mf << 5) | (C->xf << 4) | (C->d << 3) | (C->i << 2) | (C->z << 1) | C->c);
}
static inline void SETP(uint8_t v) {
  C->n = v & 0x80; C->v = v & 0x40; C->mf = v & 0x20; C->xf = v & 0x10;
  C->d = v & 8; C->i = v & 4; C->z = v & 2; C->c = v & 1;
  if (C->e) { C->mf = true; C->xf = true; C->sp = (C->sp & 0xff) | 0x100; }
  if (C->xf) { C->x &= 0xff; C->y &= 0xff; }
}

static inline void PUSH8(uint8_t v) { W8(C->sp, v); C->sp--; if (C->e) C->sp = (C->sp & 0xff) | 0x100; }
static inline uint8_t PULL8(void) { C->sp++; if (C->e) C->sp = (C->sp & 0xff) | 0x100; return R8(C->sp); }
static inline void PUSH16(uint16_t v) { PUSH8((uint8_t)(v >> 8)); PUSH8((uint8_t)v); }
static inline uint16_t PULL16(void) { uint8_t l = PULL8(); return (uint16_t)(l | (PULL8() << 8)); }

// ---- loads / logic
static inline void LDA8(uint8_t v) { C->a = (C->a & 0xff00) | v; ZN8(C->a); }
static inline void LDA16(uint16_t v) { C->a = v; ZN16(C->a); }
static inline void ORA8(uint8_t v) { C->a = (C->a & 0xff00) | ((C->a | v) & 0xff); ZN8(C->a); }
static inline void ORA16(uint16_t v) { C->a |= v; ZN16(C->a); }
static inline void AND8(uint8_t v) { C->a = (C->a & 0xff00) | ((C->a & v) & 0xff); ZN8(C->a); }
static inline void AND16(uint16_t v) { C->a &= v; ZN16(C->a); }
static inline void EOR8(uint8_t v) { C->a = (C->a & 0xff00) | ((C->a ^ v) & 0xff); ZN8(C->a); }
static inline void EOR16(uint16_t v) { C->a ^= v; ZN16(C->a); }

static inline void BIT8(uint8_t v) { C->z = ((C->a & 0xff) & v) == 0; C->n = v & 0x80; C->v = v & 0x40; }
static inline void BIT16(uint16_t v) { C->z = (C->a & v) == 0; C->n = v & 0x8000; C->v = v & 0x4000; }
static inline void BITIMM8(uint8_t v) { C->z = ((C->a & 0xff) & v) == 0; }
static inline void BITIMM16(uint16_t v) { C->z = (C->a & v) == 0; }

static inline void CMP8(uint16_t r, uint8_t v) { int res = (r & 0xff) + (v ^ 0xff) + 1; C->c = res > 0xff; ZN8(res); }
static inline void CMP16(uint16_t r, uint16_t v) { int res = r + (v ^ 0xffff) + 1; C->c = res > 0xffff; ZN16(res); }

// ---- arithmetic (binary + decimal)
static inline void ADC8(uint8_t value) {
  int result;
  if (C->d) {
    result = (C->a & 0xf) + (value & 0xf) + C->c;
    if (result > 0x9) result = ((result + 0x6) & 0xf) + 0x10;
    result = (C->a & 0xf0) + (value & 0xf0) + result;
  } else {
    result = (C->a & 0xff) + value + C->c;
  }
  C->v = (C->a & 0x80) == (value & 0x80) && (value & 0x80) != (result & 0x80);
  if (C->d && result > 0x9f) result += 0x60;
  C->c = result > 0xff;
  C->a = (C->a & 0xff00) | (result & 0xff);
  ZN8(C->a);
}
static inline void ADC16(uint16_t value) {
  int result;
  if (C->d) {
    result = (C->a & 0xf) + (value & 0xf) + C->c;
    if (result > 0x9) result = ((result + 0x6) & 0xf) + 0x10;
    result = (C->a & 0xf0) + (value & 0xf0) + result;
    if (result > 0x9f) result = ((result + 0x60) & 0xff) + 0x100;
    result = (C->a & 0xf00) + (value & 0xf00) + result;
    if (result > 0x9ff) result = ((result + 0x600) & 0xfff) + 0x1000;
    result = (C->a & 0xf000) + (value & 0xf000) + result;
  } else {
    result = C->a + value + C->c;
  }
  C->v = (C->a & 0x8000) == (value & 0x8000) && (value & 0x8000) != (result & 0x8000);
  if (C->d && result > 0x9fff) result += 0x6000;
  C->c = result > 0xffff;
  C->a = (uint16_t)result;
  ZN16(C->a);
}
static inline void SBC8(uint8_t v) {
  uint8_t value = v ^ 0xff;
  int result;
  if (C->d) {
    result = (C->a & 0xf) + (value & 0xf) + C->c;
    if (result < 0x10) result = (result - 0x6) & ((result - 0x6 < 0) ? 0xf : 0x1f);
    result = (C->a & 0xf0) + (value & 0xf0) + result;
  } else {
    result = (C->a & 0xff) + value + C->c;
  }
  C->v = (C->a & 0x80) == (value & 0x80) && (value & 0x80) != (result & 0x80);
  if (C->d && result < 0x100) result -= 0x60;
  C->c = result > 0xff;
  C->a = (C->a & 0xff00) | (result & 0xff);
  ZN8(C->a);
}
static inline void SBC16(uint16_t v) {
  uint16_t value = v ^ 0xffff;
  int result;
  if (C->d) {
    result = (C->a & 0xf) + (value & 0xf) + C->c;
    if (result < 0x10) result = (result - 0x6) & ((result - 0x6 < 0) ? 0xf : 0x1f);
    result = (C->a & 0xf0) + (value & 0xf0) + result;
    if (result < 0x100) result = (result - 0x60) & ((result - 0x60 < 0) ? 0xff : 0x1ff);
    result = (C->a & 0xf00) + (value & 0xf00) + result;
    if (result < 0x1000) result = (result - 0x600) & ((result - 0x600 < 0) ? 0xfff : 0x1fff);
    result = (C->a & 0xf000) + (value & 0xf000) + result;
  } else {
    result = C->a + value + C->c;
  }
  C->v = (C->a & 0x8000) == (value & 0x8000) && (value & 0x8000) != (result & 0x8000);
  if (C->d && result < 0x10000) result -= 0x6000;
  C->c = result > 0xffff;
  C->a = (uint16_t)result;
  ZN16(C->a);
}

// ---- shifts / read-modify-write (return the new value)
static inline uint8_t ASL8(uint8_t v) { int r = v << 1; C->c = r & 0x100; ZN8(r); return (uint8_t)r; }
static inline uint16_t ASL16(uint16_t v) { int r = v << 1; C->c = r & 0x10000; ZN16(r); return (uint16_t)r; }
static inline uint8_t LSR8(uint8_t v) { C->c = v & 1; uint8_t r = v >> 1; ZN8(r); return r; }
static inline uint16_t LSR16(uint16_t v) { C->c = v & 1; uint16_t r = v >> 1; ZN16(r); return r; }
static inline uint8_t ROL8(uint8_t v) { int r = (v << 1) | C->c; C->c = r & 0x100; ZN8(r); return (uint8_t)r; }
static inline uint16_t ROL16(uint16_t v) { int r = (v << 1) | C->c; C->c = r & 0x10000; ZN16(r); return (uint16_t)r; }
static inline uint8_t ROR8(uint8_t v) { uint8_t r = (uint8_t)((v >> 1) | (C->c << 7)); C->c = v & 1; ZN8(r); return r; }
static inline uint16_t ROR16(uint16_t v) { uint16_t r = (uint16_t)((v >> 1) | (C->c << 15)); C->c = v & 1; ZN16(r); return r; }
static inline uint8_t INC8(uint8_t v) { uint8_t r = v + 1; ZN8(r); return r; }
static inline uint16_t INC16(uint16_t v) { uint16_t r = v + 1; ZN16(r); return r; }
static inline uint8_t DEC8(uint8_t v) { uint8_t r = v - 1; ZN8(r); return r; }
static inline uint16_t DEC16(uint16_t v) { uint16_t r = v - 1; ZN16(r); return r; }
static inline uint8_t TSB8(uint8_t v) { C->z = ((C->a & 0xff) & v) == 0; return v | (C->a & 0xff); }
static inline uint16_t TSB16(uint16_t v) { C->z = (C->a & v) == 0; return v | C->a; }
static inline uint8_t TRB8(uint8_t v) { C->z = ((C->a & 0xff) & v) == 0; return v & ~(C->a & 0xff); }
static inline uint16_t TRB16(uint16_t v) { C->z = (C->a & v) == 0; return v & ~C->a; }

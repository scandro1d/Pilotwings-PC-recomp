// Runtime core: memory bus for recompiled code, hardware sync, dispatcher with interpreter
// fallback, and logging of code entry points the static recompiler did not find.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "recomp_rt.h"
#include "snes/cpu.h"
#include "snes/dma.h"
#include "snes/ppu.h"
#include "snes/cart.h"

Snes* g_snes;
Cpu* g_cpu;
int32_t g_cyc;
uint8_t* g_wram;
const uint8_t* g_rom;
uint32_t g_rom_mask;
RtStats g_rtStats;
int g_cpuMasterPerCycle = 6;
int g_wsMargin;
int g_wsObjMargin;
int g_vehicleShake = 1;
int g_wsLevelHits;
int g_wsLevelAge = 1000;  // frames since level-only code last ran

// ------------------------------------------------------------------ hardware sync
static void hw_flush(void) {
  int n = g_cyc * g_cpuMasterPerCycle;
  g_cyc = 0;
  while (n > 0) {
    int s = n > 16 ? 16 : n;
    s = (s + 1) & ~1;
    dma_handleDma(g_snes->dma, s);
    snes_runCycles(g_snes, s);
    n -= s;
  }
}

uint8_t rt_io_read(uint32_t a) {
  hw_flush();
  return snes_read(g_snes, a);
}

void rt_io_write(uint32_t a, uint8_t v) {
  hw_flush();
  snes_write(g_snes, a, v);
  if ((a & 0xffff) == 0x420b && !(a & 0x400000) && v) {
    // general-purpose DMA runs right after the write; finish it before the next instruction
    dma_handleDma(g_snes->dma, 8);
    dma_handleDma(g_snes->dma, 8);
  }
}

// ------------------------------------------------------------------ block lookup
static uint32_t* s_keys;
static BlockFn* s_fns;
static uint32_t s_mask;

static void table_build(void) {
  uint32_t size = 1;
  while (size < (uint32_t)g_recomp_count * 2u) size <<= 1;
  s_keys = calloc(size, sizeof(uint32_t));
  s_fns = calloc(size, sizeof(BlockFn));
  s_mask = size - 1;
  for (int i = 0; i < g_recomp_count; i++) {
    uint32_t k = g_recomp_table[i].key, h = (k * 0x9E3779B1u) & s_mask;
    while (s_keys[h]) h = (h + 1) & s_mask;
    s_keys[h] = k + 1;
    s_fns[h] = g_recomp_table[i].fn;
  }
}

static inline BlockFn table_find(uint32_t key) {
  uint32_t h = (key * 0x9E3779B1u) & s_mask;
  for (;;) {
    uint32_t k = s_keys[h];
    if (k == key + 1) return s_fns[h];
    if (!k) return NULL;
    h = (h + 1) & s_mask;
  }
}

// ------------------------------------------------------------------ discovered entries
static uint32_t* s_seen;  // hash set of logged miss keys
static uint32_t s_seenMask = (1u << 16) - 1;
static uint32_t s_pending[4096];
static int s_npending;
static char s_entriesPath[1024];

void rt_set_entries_path(const char* path) { snprintf(s_entriesPath, sizeof(s_entriesPath), "%s", path); }

void rt_flush_entries(void) {
  if (!s_npending || !s_entriesPath[0]) { s_npending = 0; return; }
  FILE* f = fopen(s_entriesPath, "a");
  if (f) {
    for (int i = 0; i < s_npending; i++)
      fprintf(f, "%06X %d\n", s_pending[i] >> 2, s_pending[i] & 3);
    fclose(f);
  }
  s_npending = 0;
}

static bool is_rom_code(uint32_t pc24) {
  uint32_t bank = pc24 >> 16, off = pc24 & 0xffff;
  if ((bank & 0xfe) == 0x7e) return false;
  return off >= 0x8000;
}

static void note_miss(uint32_t key) {
  if (!is_rom_code(key >> 2)) return;
  uint32_t h = (key * 0x85EBCA6Bu) & s_seenMask;
  while (s_seen[h]) {
    if (s_seen[h] == key + 1) return;
    h = (h + 1) & s_seenMask;
  }
  if (g_rtStats.newEntries >= (int)(s_seenMask / 2)) return;
  s_seen[h] = key + 1;
  g_rtStats.newEntries++;
  s_pending[s_npending++] = key;
  if (s_npending == (int)(sizeof(s_pending) / sizeof(s_pending[0]))) rt_flush_entries();
}

// ------------------------------------------------------------------ execution
static bool s_logNext = true;  // log a miss at the next pc (after a block exit / jump / interrupt)
bool g_rtForceInterp;         // debug: run everything on the interpreter
uint32_t g_rtInsnPc;          // debug: address of the instruction being interpreted

static void interp_step(void) {
  Cpu* c = g_cpu;
  uint32_t before = ((uint32_t)c->k << 16) | c->pc;
  g_rtInsnPc = before;
  cpu_runOpcode(c);
  uint32_t after = ((uint32_t)c->k << 16) | c->pc;
  g_rtStats.frameInterp++;
  // a non-sequential pc means a jump, branch, return or interrupt: worth a block entry
  s_logNext = (after >> 16) != (before >> 16) || after < before || after > before + 4;
}

void (*g_rtStepHook)(void);    // debug: called before every block / interpreted instruction

static inline void rt_step(void) {
  Cpu* c = g_cpu;
  if (g_rtStepHook) g_rtStepHook();
  if (c->resetWanted || c->stopped || c->waiting || c->e || c->intWanted) { interp_step(); return; }
  if (c->nmiWanted || (c->irqWanted && !c->i)) {
    c->intWanted = true;  // the interpreter performs the interrupt entry
    interp_step();
    s_logNext = true;
    return;
  }
  uint32_t key = ((((uint32_t)c->k << 16) | c->pc) << 2) | (c->mf << 1) | c->xf;
  BlockFn f = g_rtForceInterp ? NULL : table_find(key);
  if (f) {
    f();
    hw_flush();
    g_rtStats.frameBlocks++;
    s_logNext = true;
    return;
  }
  if (s_logNext && !g_rtForceInterp) note_miss(key);
  interp_step();
}

void rt_run_frame(void) {
  g_rtStats.frameBlocks = g_rtStats.frameInterp = 0;
  Snes* s = g_snes;
  int guard = 0;
  while (s->inVblank && guard++ < 4000000) rt_step();
  uint32_t frame = s->frames;
  guard = 0;
  while (!s->inVblank && frame == s->frames && guard++ < 4000000) rt_step();
  snes_catchupApuNow(s);
  g_rtStats.blocks += g_rtStats.frameBlocks;
  g_rtStats.interp += g_rtStats.frameInterp;
}

bool rt_init(const uint8_t* rom, int size) {
  g_snes = snes_init();
  if (!snes_loadRom(g_snes, rom, size)) return false;
  g_cpu = g_snes->cpu;
  g_wram = g_snes->ram;
  g_rom = g_snes->cart->rom;
  g_rom_mask = g_snes->cart->romSize - 1;
  table_build();
  s_seen = calloc(s_seenMask + 1, sizeof(uint32_t));
  return true;
}

void rt_reset(void) {
  snes_reset(g_snes, true);  // power cycle: clears RAM like switching the console off and on
  g_cyc = 0;
}

int rt_save_state(uint8_t** out) {
  int size = snes_saveState(g_snes, NULL);
  *out = malloc(size);
  snes_saveState(g_snes, *out);
  return size;
}

bool rt_load_state(const uint8_t* data, int size) {
  g_cyc = 0;
  return snes_loadState(g_snes, (uint8_t*)data, size);
}

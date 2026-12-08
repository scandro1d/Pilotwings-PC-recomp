// Self-test: run every recompiled block and the LakeSnes interpreter from identical random
// CPU states on a flat 16 MB memory, and compare registers, flags and memory writes.
// usage: pw_selftest ROM [trials-per-block]
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "recomp_rt.h"

Cpu* g_cpu;
int32_t g_cyc;
int g_wsObjMargin;
int g_vehicleShake = 1;  // original behaviour: the hook is inert
int g_wsLevelHits;
int g_wsLevelAge;
uint8_t* g_wram;  // only referenced by override hooks, which are inactive with margin 0
int g_wsMargin;  // 0: overridden immediates keep their original value, so blocks match the interpreter

static uint8_t* mem;  // 16 MB flat address space
typedef struct { uint32_t adr; uint8_t old; } WLog;
static WLog wlog[1 << 20];
static int wlogn;

uint8_t st_read(uint32_t a) { return mem[a & 0xffffff]; }
void st_write(uint32_t a, uint8_t v) {
  a &= 0xffffff;
  if (wlogn < (int)(sizeof(wlog) / sizeof(wlog[0]))) { wlog[wlogn].adr = a; wlog[wlogn].old = mem[a]; wlogn++; }
  mem[a] = v;
}
static uint8_t cb_read(void* m, uint32_t a) { (void)m; return st_read(a); }
static void cb_write(void* m, uint32_t a, uint8_t v) { (void)m; st_write(a, v); }
static void cb_idle(void* m, bool w) { (void)m; (void)w; }

static uint64_t rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 16); }

typedef struct {
  uint16_t a, x, y, sp, pc, dp; uint8_t k, db;
  bool c, z, v, n, i, d, xf, mf, e, waiting, stopped;
} Regs;
static void get_regs(Cpu* c, Regs* r) {
  r->a = c->a; r->x = c->x; r->y = c->y; r->sp = c->sp; r->pc = c->pc; r->dp = c->dp; r->k = c->k; r->db = c->db;
  r->c = c->c; r->z = c->z; r->v = c->v; r->n = c->n; r->i = c->i; r->d = c->d; r->xf = c->xf; r->mf = c->mf;
  r->e = c->e; r->waiting = c->waiting; r->stopped = c->stopped;
}
static void set_regs(Cpu* c, const Regs* r) {
  c->a = r->a; c->x = r->x; c->y = r->y; c->sp = r->sp; c->pc = r->pc; c->dp = r->dp; c->k = r->k; c->db = r->db;
  c->c = r->c; c->z = r->z; c->v = r->v; c->n = r->n; c->i = r->i; c->d = r->d; c->xf = r->xf; c->mf = r->mf;
  c->e = r->e; c->waiting = r->waiting; c->stopped = r->stopped;
  c->irqWanted = c->nmiWanted = c->intWanted = c->resetWanted = false;
}
static int regs_diff(const Regs* p, const Regs* q, char* buf) {
  int n = 0;
  buf[0] = 0;
#define D(f) if (p->f != q->f) { n++; buf += sprintf(buf, " " #f ":%X/%X", (unsigned)p->f, (unsigned)q->f); }
  D(a) D(x) D(y) D(sp) D(pc) D(dp) D(k) D(db) D(c) D(z) D(v) D(n) D(i) D(d) D(xf) D(mf) D(e) D(waiting) D(stopped)
#undef D
  return n;
}

static uint8_t scratch_vals[1 << 20];

int main(int argc, char** argv) {
  if (argc < 2) { fprintf(stderr, "usage: %s ROM [trials]\n", argv[0]); return 2; }
  int trials = argc > 2 ? atoi(argv[2]) : 16;
  FILE* f = fopen(argv[1], "rb");
  if (!f) { perror(argv[1]); return 2; }
  static uint8_t rom[8 << 20];
  int romsize = (int)fread(rom, 1, sizeof(rom), f);
  fclose(f);
  if (romsize % 0x8000 == 512) { memmove(rom, rom + 512, romsize - 512); romsize -= 512; }

  mem = malloc(1 << 24);
  for (int i = 0; i < (1 << 24); i++) mem[i] = (uint8_t)rnd();
  for (uint32_t bank = 0; bank < 256; bank++) {
    if (bank == 0x7e || bank == 0x7f) continue;
    for (uint32_t off = 0x8000; off < 0x10000; off++)
      mem[(bank << 16) | off] = rom[(((bank & 0x7f) << 15) | (off & 0x7fff)) % romsize];
  }

  Cpu* interp = cpu_init(NULL, cb_read, cb_write, cb_idle);
  static Cpu rcpu;
  g_cpu = &rcpu;

  int failed_blocks = 0, total = 0;
  for (int bi = 0; bi < g_recomp_count; bi++) {
    const RecompEntry* e = &g_recomp_table[bi];
    uint32_t pc24 = e->key >> 2;
    int fails = 0;
    char first[512] = "";
    for (int t = 0; t < trials; t++) {
      Regs r0;
      memset(&r0, 0, sizeof(r0));
      r0.mf = (e->key >> 1) & 1; r0.xf = e->key & 1;
      r0.a = (uint16_t)rnd(); r0.x = (uint16_t)rnd(); r0.y = (uint16_t)rnd();
      if (r0.xf) { r0.x &= 0xff; r0.y &= 0xff; }
      r0.sp = 0x0100 + (rnd() % 0x1e00);
      r0.dp = (rnd() & 3) ? (uint16_t)((rnd() & 0x1f) << 8) : (uint16_t)rnd();
      r0.db = (rnd() & 1) ? 0x7e : (uint8_t)(rnd() & 0x9f);
      r0.k = (uint8_t)(pc24 >> 16); r0.pc = (uint16_t)pc24;
      uint32_t fl = rnd();
      r0.c = fl & 1; r0.z = fl & 2; r0.v = fl & 4; r0.n = fl & 8; r0.i = fl & 16; r0.d = (fl & 0xe0) == 0xe0;

      // recompiled run
      set_regs(&rcpu, &r0);
      wlogn = 0;
      e->fn();
      Regs ra; get_regs(&rcpu, &ra);
      int na = wlogn;
      static WLog alog[1 << 20];
      memcpy(alog, wlog, na * sizeof(WLog));
      for (int i = 0; i < na; i++) scratch_vals[i] = mem[alog[i].adr];
      for (int i = na - 1; i >= 0; i--) mem[alog[i].adr] = alog[i].old;

      // interpreter run
      set_regs(interp, &r0);
      wlogn = 0;
      uint32_t last_pc = 0;
      for (int n = 0; n < e->ninsn; n++) { last_pc = ((uint32_t)interp->k << 16) | interp->pc; cpu_runOpcode(interp); }
      uint8_t lastop = mem[last_pc];
      if (lastop == 0x54 || lastop == 0x44) {
        int guard = 0;
        while ((((uint32_t)interp->k << 16) | interp->pc) == last_pc && guard++ < 0x20000) cpu_runOpcode(interp);
      }
      Regs rb; get_regs(interp, &rb);
      char buf[400];
      int bad = regs_diff(&ra, &rb, buf);
      // memory: every address either run wrote must hold the same final value
      for (int i = 0; i < na && bad < 8; i++) {
        if (mem[alog[i].adr] != scratch_vals[i]) {
          // recompiled value is the last one written to that address
          int last = 1;
          for (int j = i + 1; j < na; j++) if (alog[j].adr == alog[i].adr) { last = 0; break; }
          if (last) { bad++; sprintf(buf + strlen(buf), " mem[%06X]:%02X/%02X", alog[i].adr, scratch_vals[i], mem[alog[i].adr]); }
        }
      }
      for (int i = 0; i < wlogn && bad < 8; i++) {
        int found = 0;
        for (int j = 0; j < na; j++) if (alog[j].adr == wlog[i].adr) { found = 1; break; }
        if (!found) { bad++; sprintf(buf + strlen(buf), " interp-only-write[%06X]", wlog[i].adr); }
      }
      for (int i = wlogn - 1; i >= 0; i--) mem[wlog[i].adr] = wlog[i].old;
      if (bad) {
        if (!fails) snprintf(first, sizeof(first), "%s", buf);
        fails++;
      }
    }
    total++;
    if (fails) {
      failed_blocks++;
      if (failed_blocks <= 60)
        printf("FAIL %06X m%d x%d (%d/%d): %s\n", pc24, (e->key >> 1) & 1, e->key & 1, fails, trials, first);
    }
  }
  printf("selftest: %d/%d blocks passed (%d trials each)\n", total - failed_blocks, total, trials);
  return failed_blocks ? 1 : 0;
}

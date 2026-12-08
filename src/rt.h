// Recompiled-game runtime: owns the emulated SNES hardware and runs recompiled blocks.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "snes/snes.h"

typedef struct RtStats {
  uint64_t blocks;      // recompiled blocks executed (total)
  uint64_t interp;      // instructions run by the interpreter fallback (total)
  uint32_t frameBlocks, frameInterp;  // last frame
  int newEntries;       // entry points discovered this session
} RtStats;

extern Snes* g_snes;
extern RtStats g_rtStats;
extern int g_cpuMasterPerCycle;  // master clocks per CPU cycle charged to recompiled code (6 = real-ish)

extern bool g_rtForceInterp;   // debug: interpreter only
extern uint32_t g_rtInsnPc;     // debug: current interpreted instruction address

bool rt_init(const uint8_t* rom, int size);
void rt_reset(void);
extern void (*g_rtStepHook)(void);
void rt_run_frame(void);
void rt_set_entries_path(const char* path);   // where discovered entry points are appended
void rt_flush_entries(void);
int rt_save_state(uint8_t** out);             // returns size, *out malloc'd
bool rt_load_state(const uint8_t* data, int size);

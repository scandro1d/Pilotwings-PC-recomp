#!/usr/bin/env python3
"""Applies the Pilotwings Recomp enhancements to the vendored LakeSnes copy in src/snes.
Run once on a fresh copy; every replacement must match exactly or the script stops."""
import sys, os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'src', 'snes')


def patch(fn, pairs):
    p = os.path.join(ROOT, fn)
    s = open(p, newline='').read().replace('\r\n', '\n')
    for old, new in pairs:
        if s.count(old) != 1:
            sys.exit('%s: pattern found %d times:\n%s' % (fn, s.count(old), old))
        s = s.replace(old, new)
    open(p, 'w', newline='').write(s)
    print('patched', fn)


patch('ppu.h', [
    ('  uint8_t objPixelBuffer[256]; // line buffers\n  uint8_t objPriorityBuffer[256];',
     '  uint8_t objPixelBuffer[PPU_FB_W]; // line buffers (indexed x + PPU_MAX_EXT)\n  uint8_t objPriorityBuffer[PPU_FB_W];'),
    ('typedef struct Ppu Ppu;\n',
     'typedef struct Ppu Ppu;\n\n'
     '// ---- Pilotwings Recomp enhancements\n'
     '#define PPU_MAX_EXT 128                 // max extra columns rendered on each side\n'
     '#define PPU_FB_W (256 + 2 * PPU_MAX_EXT)\n'
     'typedef struct PpuEnh {\n'
     '  int ext;            // extra columns per side this frame (0 = original 256 wide)\n'
     '  bool extBg[4];      // which BG layers draw into the extra columns\n'
     '  bool extObj;        // sprites draw into the extra columns\n'
     '  bool noSpriteLimit; // lift the 32 sprites / 34 slivers per line limit\n'
     '  int overlay;        // lighting overlay (sub-screen-only layer subtracted from the picture):\n'
     '                      // 0 = stretch over the widened screen, 1 = hide, 2 = repeat like the hardware\n'
     '  bool inLevel;       // a scrolling level is on screen (set by the game layer); otherwise\n'
     '                      // unscrolled maps of any width are treated as static screens\n'
     '  int roomLeft, roomRight; // room bounds in BG1 world px; extra columns outside are black\n'
     '  int roomRef;        // game\'s BG1 camera X, to extend the 10-bit scroll register (0/0 = off)\n'
     '} PpuEnh;\n'
     'enum { OVL_STRETCH, OVL_OFF, OVL_REPEAT };\n'
     'extern PpuEnh g_ppuEnh;\n'
     'extern uint32_t g_ppuFb[240 * PPU_FB_W]; // XRGB8888, row = line-1, column = x + PPU_MAX_EXT\n'),
])

patch('ppu.c', [
    ('static void ppu_handlePixel(Ppu* ppu, int x, int y);\n',
     'PpuEnh g_ppuEnh = {0, {true, true, true, true}, true, false, OVL_STRETCH, true, 0, 0, 0};\n'
     'uint32_t g_ppuFb[240 * PPU_FB_W];\n'
     'static inline int ppu_clampX(int x) { return x < 0 ? 0 : (x > 255 ? 255 : x); }\n'
     '// extra column outside the current room (beyond the camera limits): drawn black\n'
     'static bool ppu_outsideRoom(Ppu* ppu, int x) {\n'
     '  if((x >= 0 && x < 256) || g_ppuEnh.roomRight <= g_ppuEnh.roomLeft) return false;\n'
     '  int ref = g_ppuEnh.roomRef;\n'
     '  int d = (ppu->bgLayer[0].hScroll - ref) & 0x3ff;\n'
     '  if(d >= 0x200) d -= 0x400;\n'
     '  int wx = ref + d + x;\n'
     '  return wx < g_ppuEnh.roomLeft || wx >= g_ppuEnh.roomRight;\n'
     '}\n\n'
     'static void ppu_handlePixel(Ppu* ppu, int x, int y);\n'),
    # line loop over the extended width
    ('  for(int x = 0; x < 256; x++) {\n    ppu_handlePixel(ppu, x, line);\n  }',
     '  int ext = g_ppuEnh.ext;\n'
     '  if(ext < 0) ext = 0;\n  if(ext > PPU_MAX_EXT) ext = PPU_MAX_EXT;\n'
     '  for(int x = -ext; x < 256 + ext; x++) {\n    ppu_handlePixel(ppu, x, line);\n  }'),
    # windows are defined for 0-255; the extra columns use the nearest edge
    ('  if(!ppu->forcedBlank) {\n    int mainLayer = ppu_getPixel(ppu, x, y, false, &r, &g, &b);',
     '  if(!ppu->forcedBlank && !ppu_outsideRoom(ppu, x)) {\n'
     '    int mainLayer = ppu_getPixel(ppu, x, y, false, &r, &g, &b);'),
    ('    bool colorWindowState = ppu_getWindowState(ppu, 5, x);',
     '    bool colorWindowState = ppu_getWindowState(ppu, 5, ppu_clampX(x));'),
    ('    bool layerActive = false;\n    if(!sub) {',
     '    bool layerActive = false;\n'
     '    int sx = x; // screen x this layer is sampled at\n'
     '    if(sub && curLayer < 4 && ppu->subtractColor && ppu->mode < 5 && g_ppuEnh.overlay != OVL_REPEAT &&\n'
     '       ppu->layer[curLayer].subScreenEnabled && !ppu->layer[curLayer].mainScreenEnabled) {\n'
     '      // a layer shown only on the sub screen and subtracted from the picture is a lighting\n'
     '      // overlay (Pilotwings: an edge vignette on BG3). Stretch it over the widened screen so the\n'
     '      // darkening stays at the real screen edges instead of repeating at the old ones.\n'
     '      if(g_ppuEnh.overlay == OVL_OFF) continue;\n'
     '      int e = g_ppuEnh.ext;\n'
     '      if(e > 0) sx = (x + e) * 256 / (256 + 2 * e);\n'
     '    }\n'
     '    if(!sub) {'),
    ('        !ppu->layer[curLayer].mainScreenWindowed || !ppu_getWindowState(ppu, curLayer, x)',
     '        !ppu->layer[curLayer].mainScreenWindowed || !ppu_getWindowState(ppu, curLayer, ppu_clampX(sx))'),
    ('        !ppu->layer[curLayer].subScreenWindowed || !ppu_getWindowState(ppu, curLayer, x)',
     '        !ppu->layer[curLayer].subScreenWindowed || !ppu_getWindowState(ppu, curLayer, ppu_clampX(sx))'),
    ('        int lx = x;\n', '        int lx = sx;\n'),
    ('    if(layerActive) {\n      if(curLayer < 4) {',
     '    if(layerActive && (sx < 0 || sx > 255)) {\n'
     '      layerActive = curLayer < 4 ? g_ppuEnh.extBg[curLayer] : g_ppuEnh.extObj;\n'
     '      // a map that does not scroll sideways is a static screen (logo, text) when it is only\n'
     '      // 32 tiles wide, or when no level is on screen: leave the extra columns empty instead\n'
     '      // of repeating it. Scrolling layers, mode 7 and sub-screen-only overlays keep wrapping.\n'
     '      if(layerActive && curLayer < 4 && ppu->mode != 7 &&\n'
     '         (!ppu->bgLayer[curLayer].tilemapWider || !g_ppuEnh.inLevel) &&\n'
     '         ppu->bgLayer[curLayer].hScroll == 0 && !(sub && !ppu->layer[curLayer].mainScreenEnabled)) {\n'
     '        layerActive = false;\n'
     '      }\n'
     '    }\n'
     '    if(layerActive) {\n      if(curLayer < 4) {'),
    ('          lx -= lx % ppu->mosaicSize;',
     '          lx -= ((lx % ppu->mosaicSize) + ppu->mosaicSize) % ppu->mosaicSize;'),
    ('        if(ppu->objPriorityBuffer[x] == curPriority) pixel = ppu->objPixelBuffer[x];',
     '        if(ppu->objPriorityBuffer[x + PPU_MAX_EXT] == curPriority) pixel = ppu->objPixelBuffer[x + PPU_MAX_EXT];'),
    ('  uint8_t rx = ppu->m7xFlip ? 255 - x : x;',
     '  int rx = ppu->m7xFlip ? 255 - x : x;'),
    # output: one XRGB framebuffer, main/sub averaged for hi-res modes
    ('  int row = (y - 1) + (ppu->evenFrame ? 0 : 239);\n',
     '  {\n'
     '    int br = ppu->brightness;\n'
     '    int rr = (r + r2), gg = (g + g2), bb = (b + b2); // 0..62\n'
     '    uint32_t R = (uint32_t)(rr * 255 * br / (62 * 15));\n'
     '    uint32_t G = (uint32_t)(gg * 255 * br / (62 * 15));\n'
     '    uint32_t B = (uint32_t)(bb * 255 * br / (62 * 15));\n'
     '    if(y >= 1 && y <= 240) g_ppuFb[(y - 1) * PPU_FB_W + x + PPU_MAX_EXT] = 0xff000000u | (R << 16) | (G << 8) | B;\n'
     '  }\n'
     '  if(x < 0 || x > 255) return;\n'
     '  int row = (y - 1) + (ppu->evenFrame ? 0 : 239);\n'),
    # sprites: extended x range and optional limit removal
    ('  uint8_t foundSprites[32] = {};',
     '  uint8_t foundSprites[128] = {0};\n'
     '  int ext = g_ppuEnh.extObj ? g_ppuEnh.ext : 0;\n'
     '  if(ext < 0) ext = 0;\n  if(ext > PPU_MAX_EXT) ext = PPU_MAX_EXT;\n'
     '  int maxSprites = g_ppuEnh.noSpriteLimit ? 128 : 32;\n'
     '  int maxTiles = g_ppuEnh.noSpriteLimit ? 1024 : 34;'),
    ('      x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;\n      if(x > 255) x -= 512;\n      // if in x-range, record\n      if(x > -spriteSize) {\n        // break if we found 32 sprites already\n        spritesFound++;\n        if(spritesFound > 32) {\n          ppu->rangeOver = true;\n          spritesFound = 32;',
     '      x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;\n      if(x > 255 && !(x < 256 + ext)) x -= 512;\n      // if in x-range, record\n      if(x > -spriteSize - ext) {\n        // break if we found 32 sprites already\n        spritesFound++;\n        if(spritesFound > maxSprites) {\n          ppu->rangeOver = true;\n          spritesFound = maxSprites;'),
    ('    x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;\n    if(x > 255) x -= 512;\n    if(x > -spriteSize) {',
     '    x |= ((ppu->highOam[index >> 3] >> (index & 7)) & 1) << 8;\n    if(x > 255 && !(x < 256 + ext)) x -= 512;\n    if(x > -spriteSize - ext) {'),
    ('        if(col + x > -8 && col + x < 256) {\n          // break if we found > 34 8*1 slivers already\n          tilesFound++;\n          if(tilesFound > 34) {',
     '        if(col + x > -8 - ext && col + x < 256 + ext) {\n          // break if we found > 34 8*1 slivers already\n          tilesFound++;\n          if(tilesFound > maxTiles) {'),
    ('            if(pixel > 0 && screenCol >= 0 && screenCol < 256) {\n              ppu->objPixelBuffer[screenCol] = 0x80 + 16 * palette + pixel;\n              ppu->objPriorityBuffer[screenCol] = (ppu->oam[index + 1] & 0x3000) >> 12;',
     '            if(pixel > 0 && screenCol >= -ext && screenCol < 256 + ext) {\n              ppu->objPixelBuffer[screenCol + PPU_MAX_EXT] = 0x80 + 16 * palette + pixel;\n              ppu->objPriorityBuffer[screenCol + PPU_MAX_EXT] = (ppu->oam[index + 1] & 0x3000) >> 12;'),
    ('      if(tilesFound > 34) break; // break out of sprite-loop if max tiles found',
     '      if(tilesFound > maxTiles) break; // break out of sprite-loop if max tiles found'),
])

patch('snes.h', [
    ('void snes_runCpuCycle(Snes* snes);',
     'void snes_runCpuCycle(Snes* snes);\nvoid snes_catchupApuNow(Snes* snes);\n'
     'extern void (*g_snesWriteHook)(uint32_t adr, uint8_t val); // debug: every CPU write to I/O\n'
     '// returns how many times faster the sound CPU should run right now (1 = normal)\n'
     'extern int (*g_snesApuSpeedHook)(Snes* snes);'),
])
patch('snes.c', [
    ('void snes_write(Snes* snes, uint32_t adr, uint8_t val) {\n',
     'void (*g_snesWriteHook)(uint32_t adr, uint8_t val);\n\n'
     'void snes_write(Snes* snes, uint32_t adr, uint8_t val) {\n'
     '  if(g_snesWriteHook) g_snesWriteHook(adr, val);\n'),
    ('  int ranCycles = apu_runCycles(snes->apu, catchupCycles);\n'
     '  snes->apuCatchupCycles -= (double) ranCycles;\n',
     '  int ranCycles = apu_runCycles(snes->apu, catchupCycles);\n'
     '  snes->apuCatchupCycles -= (double) ranCycles;\n'
     '  // optional speed-up (e.g. while the sound CPU is only receiving data): extra cycles that\n'
     '  // are not owed to the timeline\n'
     '  int speed = g_snesApuSpeedHook && ranCycles > 0 ? g_snesApuSpeedHook(snes) : 1;\n'
     '  if(speed > 1) apu_runCycles(snes->apu, ranCycles * (speed - 1));\n'),
    ('static void snes_catchupApu(Snes* snes) {\n',
     'int (*g_snesApuSpeedHook)(Snes* snes);\n\nstatic void snes_catchupApu(Snes* snes) {\n'),
    ('// debugging\n\nvoid snes_runCpuCycle',
     'void snes_catchupApuNow(Snes* snes) {\n  snes_catchupApu(snes);\n}\n\n// debugging\n\nvoid snes_runCpuCycle'),
])
# noEcho / voiceMask: leave the echo unit / some voices out of the mix. Used by the menu-sound
# renderer to play one sound effect without the music around it; neither is part of the state
patch('dsp.h', [
    ('struct Dsp {\n  Apu* apu;\n',
     'struct Dsp {\n  Apu* apu;\n  bool noEcho; // false by default\n'
     '  uint8_t voiceMask; // voices heard, one bit per voice; 0xff by default\n'),
])
patch('dsp.c', [
    ('  dsp->apu = apu;\n  return dsp;\n',
     '  dsp->apu = apu;\n  dsp->noEcho = false;\n  dsp->voiceMask = 0xff;\n  return dsp;\n'),
    ('  dsp->channel[ch].sampleOut = sample;\n  dsp->sampleOutL =',
     '  dsp->channel[ch].sampleOut = sample;\n  if(!(dsp->voiceMask & (1 << ch))) return;\n  dsp->sampleOutL ='),
    ('  dsp->sampleOutL = clamp16(((dsp->sampleOutL * dsp->masterVolumeL) >> 7) + ((sumL * dsp->echoVolumeL) >> 7));\n'
     '  dsp->sampleOutR = clamp16(((dsp->sampleOutR * dsp->masterVolumeR) >> 7) + ((sumR * dsp->echoVolumeR) >> 7));\n',
     '  if(dsp->noEcho) sumL = sumR = 0;\n'
     '  dsp->sampleOutL = clamp16(((dsp->sampleOutL * dsp->masterVolumeL) >> 7) + ((sumL * dsp->echoVolumeL) >> 7));\n'
     '  dsp->sampleOutR = clamp16(((dsp->sampleOutR * dsp->masterVolumeR) >> 7) + ((sumR * dsp->echoVolumeR) >> 7));\n'),
])


#ifndef PPU_H
#define PPU_H

#include <stdint.h>
#include <stdbool.h>

typedef struct Ppu Ppu;

// ---- Pilotwings Recomp enhancements
#define PPU_MAX_EXT 128                 // max extra columns rendered on each side
#define PPU_FB_W (256 + 2 * PPU_MAX_EXT)
typedef struct PpuEnh {
  int ext;            // extra columns per side this frame (0 = original 256 wide)
  bool extBg[4];      // which BG layers draw into the extra columns
  bool extObj;        // sprites draw into the extra columns
  bool noSpriteLimit; // lift the 32 sprites / 34 slivers per line limit
  int overlay;        // lighting overlay (sub-screen-only layer subtracted from the picture):
                      // 0 = stretch over the widened screen, 1 = hide, 2 = repeat like the hardware
  bool inLevel;       // a scrolling level is on screen (set by the game layer); otherwise
                      // unscrolled maps of any width are treated as static screens
  int roomLeft, roomRight; // room bounds in BG1 world px; extra columns outside are black
  bool m7Seen;        // a mode 7 line was drawn earlier in this frame (lines after it are
                      // a horizon strip, not a static screen)
  bool nonM7Seen;     // a visible non-mode-7 line was drawn earlier in this frame
  bool hudFirst;      // this frame drew a non-mode-7 line before its first mode 7 line
                      // (a HUD-on-top, mode-7-below layout)
  bool gamePrev;      // hudFirst of the previous frame
  bool gameLayout;    // current line belongs to a gameplay frame: sprites, mode 7 and 64-tile-wide
                      // maps may use the extra columns. Pilotwings sets it from inFlight; every
                      // other screen stays inside the 4:3 picture
  int roomRef;        // game's BG1 camera X, to extend the 10-bit scroll register (0/0 = off)
  bool hudLine;       // Pilotwings: current line is part of the flight instrument panel
  bool inFlight;      // Pilotwings: a flight (or the attract demo) is on screen (set by main.c from WRAM)
  // Pilotwings: the horizon panorama (BG2, map at $7000) is a 1536-px ring that the game streams
  // into the 512-px map one column at a time, just left of the view, so map columns in the side
  // areas can be stale. panoMap is the game's full panorama map (WRAM 7E:3000, 64 bytes per 8-px
  // column), panoPos the panorama scroll ($1FF0); NULL / -1 when not in flight
  const uint8_t* panoMap;
  int panoPos;
  int m7aa;           // mode 7 ground antialiasing: N x N samples per pixel (1 = off)
  bool smoothWater;   // Pilotwings: draw the sea (mode 7 fill tile 0) as a flat colour that
                      // fades to a lighter haze towards the horizon, instead of the noisy dither
} PpuEnh;
enum { OVL_STRETCH, OVL_OFF, OVL_REPEAT };
extern PpuEnh g_ppuEnh;
extern uint32_t g_ppuFb[240 * PPU_FB_W]; // XRGB8888, row = line-1, column = x + PPU_MAX_EXT

#include "snes.h"
#include "statehandler.h"

typedef struct BgLayer {
  uint16_t hScroll;
  uint16_t vScroll;
  bool tilemapWider;
  bool tilemapHigher;
  uint16_t tilemapAdr;
  uint16_t tileAdr;
  bool bigTiles;
  bool mosaicEnabled;
} BgLayer;

typedef struct Layer {
  bool mainScreenEnabled;
  bool subScreenEnabled;
  bool mainScreenWindowed;
  bool subScreenWindowed;
} Layer;

typedef struct WindowLayer {
  bool window1enabled;
  bool window2enabled;
  bool window1inversed;
  bool window2inversed;
  uint8_t maskLogic;
} WindowLayer;

struct Ppu {
  Snes* snes;
  // vram access
  uint16_t vram[0x8000];
  uint16_t vramPointer;
  bool vramIncrementOnHigh;
  uint16_t vramIncrement;
  uint8_t vramRemapMode;
  uint16_t vramReadBuffer;
  // cgram access
  uint16_t cgram[0x100];
  uint8_t cgramPointer;
  bool cgramSecondWrite;
  uint8_t cgramBuffer;
  // oam access
  uint16_t oam[0x100];
  uint8_t highOam[0x20];
  uint8_t oamAdr;
  uint8_t oamAdrWritten;
  bool oamInHigh;
  bool oamInHighWritten;
  bool oamSecondWrite;
  uint8_t oamBuffer;
  // object/sprites
  bool objPriority;
  uint16_t objTileAdr1;
  uint16_t objTileAdr2;
  uint8_t objSize;
  uint8_t objPixelBuffer[PPU_FB_W]; // line buffers (indexed x + PPU_MAX_EXT)
  uint8_t objPriorityBuffer[PPU_FB_W];
  bool timeOver;
  bool rangeOver;
  bool objInterlace;
  // background layers
  BgLayer bgLayer[4];
  uint8_t scrollPrev;
  uint8_t scrollPrev2;
  uint8_t mosaicSize;
  uint8_t mosaicStartLine;
  // layers
  Layer layer[5];
  // mode 7
  int16_t m7matrix[8]; // a, b, c, d, x, y, h, v
  uint8_t m7prev;
  bool m7largeField;
  bool m7charFill;
  bool m7xFlip;
  bool m7yFlip;
  bool m7extBg;
  // mode 7 internal
  int32_t m7startX;
  int32_t m7startY;
  // windows
  WindowLayer windowLayer[6];
  uint8_t window1left;
  uint8_t window1right;
  uint8_t window2left;
  uint8_t window2right;
  // color math
  uint8_t clipMode;
  uint8_t preventMathMode;
  bool addSubscreen;
  bool subtractColor;
  bool halfColor;
  bool mathEnabled[6];
  uint8_t fixedColorR;
  uint8_t fixedColorG;
  uint8_t fixedColorB;
  // settings
  bool forcedBlank;
  uint8_t brightness;
  uint8_t mode;
  bool bg3priority;
  bool evenFrame;
  bool pseudoHires;
  bool overscan;
  bool frameOverscan; // if we are overscanning this frame (determined at 0,225)
  bool interlace;
  bool frameInterlace; // if we are interlacing this frame (determined at start vblank)
  bool directColor;
  // latching
  uint16_t hCount;
  uint16_t vCount;
  bool hCountSecond;
  bool vCountSecond;
  bool countersLatched;
  uint8_t ppu1openBus;
  uint8_t ppu2openBus;
  // pixel buffer (xbgr)
  // times 2 for even and odd frame
  uint8_t pixelBuffer[512 * 4 * 239 * 2];
  uint8_t pixelOutputFormat;
};

enum { ppu_pixelOutputFormatXBGR = 0, ppu_pixelOutputFormatBGRX = 1 };

Ppu* ppu_init(Snes* snes);
void ppu_free(Ppu* ppu);
void ppu_reset(Ppu* ppu);
void ppu_handleState(Ppu* ppu, StateHandler* sh);
bool ppu_checkOverscan(Ppu* ppu);
void ppu_handleVblank(Ppu* ppu);
void ppu_handleFrameStart(Ppu* ppu);
void ppu_runLine(Ppu* ppu, int line);
uint8_t ppu_read(Ppu* ppu, uint8_t adr);
void ppu_write(Ppu* ppu, uint8_t adr, uint8_t val);
void ppu_putPixels(Ppu* ppu, uint8_t* pixels);
void ppu_setPixelOutputFormat(Ppu* ppu, int pixelOutputFormat);

#endif

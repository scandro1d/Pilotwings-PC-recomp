// In-game settings menu, drawn into an RGBA canvas with the game's own menu font.
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include "menu.h"
#include "config.h"
#include "input_map.h"

#define CW 720  // 4:3: the menu keeps the original picture shape on widescreen windows
#define CH 540
static uint32_t s_canvas[CW * CH];
#define HUD_MAXW 1600   // the viewer's canvas: window-shaped, 540 px high
static uint32_t s_hudCanvas[HUD_MAXW * CH];
static uint32_t* s_cv = s_canvas;   // canvas being drawn: the menu's or the viewer's
static int s_cw = CW;

static inline uint32_t rgba(int r, int g, int b, int a) { return (uint32_t)(r | (g << 8) | (b << 16) | (a << 24)); }

static void fill(int x, int y, int w, int h, uint32_t c) {
  for (int j = y; j < y + h; j++) {
    if (j < 0 || j >= CH) continue;
    for (int i = x; i < x + w; i++) if (i >= 0 && i < s_cw) s_cv[j * s_cw + i] = c;
  }
}

// ------------------------------------------------------------------ the game's menu font
// Pilotwings's title menu ("Start", "Continue") and all its text screens use one 8x16 font: bold
// letters whose colour steps from white to grey over the bottom rows (colours 1-5 of the palette),
// with a dark inner shade (colour 15). It is stored uncompressed in the ROM at file offset $66000
// (bank $0C:E000) as 4bpp tiles in a 16-tile-wide sheet: each glyph's top half is tile n and its
// bottom half tile n+$10. A-P $00-$0F, Q-Z . , ! ? : - $20-$2F, a-p $40-$4F,
// q-z ( ) / ' $60-$6D, digits 0-9 $80-$89. It is read from the ROM at start-up
// (menu_set_rom_font); nothing from the game is stored here. Characters the game has no glyph
// for are built in the same style from a 5x7 pattern.
#define GW 10
#define GH 16
// px: 0 clear, 2 outline, 3 shade, 11..15 letter colour (gradient step 1..5)
typedef struct { uint8_t px[GH][GW]; int x0, w; bool ok; } Glyph;
static Glyph s_glyph[96];  // ASCII ' '..DEL; DEL (0x7F) is the cursor arrow

static int tile_px(const uint8_t* tp, int x, int y) {
  int b = 7 - x;
  return ((tp[y * 2] >> b) & 1) | ((tp[y * 2 + 1] >> b) & 1) << 1 | ((tp[16 + y * 2] >> b) & 1) << 2 |
         ((tp[16 + y * 2 + 1] >> b) & 1) << 3;
}

// copies the 8x16 glyph whose top tile is t into a glyph at x = 1 (rows 0-15)
static void glyph_from_tiles(Glyph* g, const uint8_t* sheet, int t) {
  memset(g, 0, sizeof(*g));
  for (int half = 0; half < 2; half++) {
    const uint8_t* tp = sheet + (t + half * 0x10) * 32;
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) {
        int v = tile_px(tp, x, y);
        g->px[half * 8 + y][x + 1] = v == 0 ? 0 : v >= 6 ? 3 : (uint8_t)(10 + v);
      }
  }
}

// 5x7 patterns for characters the game has no glyph for; bit 4 = leftmost column
static const uint8_t kFont[64][7] = {
  {0,0,0,0,0,0,0},{4,4,4,4,4,0,4},{10,10,0,0,0,0,0},{10,31,10,10,31,10,0},{4,15,20,14,5,30,4},
  {24,25,2,4,8,19,3},{12,18,20,8,21,18,13},{4,4,0,0,0,0,0},{2,4,8,8,8,4,2},{8,4,2,2,2,4,8},
  {0,4,21,14,21,4,0},{0,4,4,31,4,4,0},{0,0,0,0,12,4,8},{0,0,0,31,0,0,0},{0,0,0,0,0,12,12},
  {0,1,2,4,8,16,0},{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},
  {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
  {14,17,17,15,1,2,12},{0,12,12,0,12,12,0},{0,12,12,0,12,4,8},{2,4,8,16,8,4,2},{0,0,31,0,31,0,0},
  {8,4,2,1,2,4,8},{14,17,1,2,4,0,4},{14,17,1,13,21,21,14},{14,17,17,17,31,17,17},{30,17,17,30,17,17,30},
  {14,17,16,16,16,17,14},{28,18,17,17,17,18,28},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
  {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},
  {16,16,16,16,16,16,31},{17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},
  {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},
  {31,4,4,4,4,4,4},{17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},
  {17,17,10,4,10,17,17},{17,17,17,10,4,4,4},{31,1,2,4,8,16,31},{14,8,8,8,8,8,14},{0,16,8,4,2,1,0},
  {14,2,2,2,2,2,14},{4,10,17,0,0,0,0},{0,0,0,0,0,0,31}};

// builds a glyph from a 5x7 pattern in the game's style: 2 px wide strokes, 11 rows tall
// (rows 2-12, like the game's capitals), with the same white-to-grey steps at the bottom
static uint8_t level_for_row(int y) { return y <= 8 ? 11 : y >= 12 ? 15 : (uint8_t)(10 + y - 7); }
static void glyph_from_pattern(Glyph* g, const uint8_t pat[7]) {
  static const int ry[8] = {2, 4, 5, 7, 8, 10, 11, 13};  // first row of each pattern row
  memset(g, 0, sizeof(*g));
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 5; c++)
      if (pat[r] & (16 >> c))
        for (int y = ry[r]; y < ry[r + 1]; y++)
          for (int x = c + 1; x <= c + 2; x++) g->px[y][x] = level_for_row(y);
}

// the cursor: a solid right-pointing triangle like the title's selection arrow
static void glyph_arrow(Glyph* g) {
  memset(g, 0, sizeof(*g));
  for (int y = 3; y <= 11; y++) {
    int len = y <= 7 ? y - 2 : 12 - y;
    for (int x = 0; x < len; x++) g->px[y][x + 1] = level_for_row(y);
  }
}

// outline every glyph with a 1 px dark edge so it reads on any background
static void glyph_finish(Glyph* g) {
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      if (g->px[y][x]) continue;
      for (int dy = -1; dy <= 1 && !g->px[y][x]; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int yy = y + dy, xx = x + dx;
          if (yy >= 0 && yy < GH && xx >= 0 && xx < GW && g->px[yy][xx] != 0 && g->px[yy][xx] != 2) {
            g->px[y][x] = 2;
            break;
          }
        }
    }
  int lo = GW, hi = -1;
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++)
      if (g->px[y][x]) { if (x < lo) lo = x; if (x > hi) hi = x; }
  g->x0 = hi < 0 ? 0 : lo;
  g->w = hi < 0 ? 0 : hi - lo + 1;
  g->ok = hi >= 0;
}

void menu_set_rom_font(const uint8_t* rom, uint32_t size) {
  for (int c = 0; c < 64; c++) glyph_from_pattern(&s_glyph[c], kFont[c]);
  for (int c = 64; c < 96; c++) s_glyph[c] = s_glyph[toupper(c + 32) - 32];
  const uint32_t kFontOfs = 0x66000;
  if (rom && size >= kFontOfs + 0xa0 * 32) {
    const uint8_t* f = rom + kFontOfs;
    for (int i = 0; i < 26; i++) {
      int up = i < 16 ? i : 0x20 + i - 16, lo = 0x40 + up;
      glyph_from_tiles(&s_glyph['A' + i - 32], f, up);
      glyph_from_tiles(&s_glyph['a' + i - 32], f, lo);
    }
    for (int i = 0; i < 10; i++) glyph_from_tiles(&s_glyph['0' + i - 32], f, 0x80 + i);
    static const struct { char c; int t; } kPunct[] = {{'.', 0x2a}, {',', 0x2b}, {'!', 0x2c}, {'?', 0x2d},
      {':', 0x2e}, {'-', 0x2f}, {'(', 0x6a}, {')', 0x6b}, {'/', 0x6c}, {'\'', 0x6d}};
    for (int i = 0; i < (int)(sizeof(kPunct) / sizeof(kPunct[0])); i++)
      glyph_from_tiles(&s_glyph[kPunct[i].c - 32], f, kPunct[i].t);
  }
  glyph_arrow(&s_glyph[0x7f - 32]);
  for (int c = 0; c < 96; c++) glyph_finish(&s_glyph[c]);
  s_glyph[0].ok = false;  // space
}

static const Glyph* glyph_for(int ch) {
  if (ch < 32 || ch > 127) ch = '?';
  return &s_glyph[ch - 32];
}
#define CURSOR_CH "\x7f"

// letters overlap by their 1 px outline, like the game's own text (14 px per letter)
static int glyph_adv(const Glyph* g) { return g->ok ? g->w - 1 : 6; }

// the title menu's colouring: the font's five colour steps are the title palette's white to
// grey (100, 96, 92, 82, 76 %), the inner shade is its darkest slate grey, the outline black
static uint32_t glyph_color(uint32_t c, int v, int row) {
  (void)row;
  static const int kStep[5] = {256, 246, 236, 210, 195};
  if (v == 2) return rgba(0, 0, 0, 255);
  if (v == 3) return rgba(16, 32, 32, 255);
  int k = kStep[(v >= 11 && v <= 15) ? v - 11 : 0];
  return rgba((c & 0xff) * k >> 8, ((c >> 8) & 0xff) * k >> 8, ((c >> 16) & 0xff) * k >> 8, 255);
}

static int text(int x, int y, uint32_t c, const char* s) {
  uint32_t edge = rgba(0, 0, 0, 255);
  for (; *s; s++) {
    const Glyph* g = glyph_for((unsigned char)*s);
    if (g->ok)
      for (int r = 0; r < GH; r++)
        for (int b = 0; b < g->w; b++) {
          int v = g->px[r][g->x0 + b];
          int px = x + b, py = y + r;
          if (px < 0 || px >= s_cw || py < 0 || py >= CH) continue;
          // the outline never covers the letter before (they share a column)
          if (v == 3 || v >= 11) s_cv[py * s_cw + px] = glyph_color(c, v, r);
          else if (v == 2 && (s_cv[py * s_cw + px] >> 24) != 255) s_cv[py * s_cw + px] = edge;
        }
    x += glyph_adv(g);
  }
  return x + 1;
}
static int text_w(const char* s) {
  int w = 0;
  for (; *s; s++) w += glyph_adv(glyph_for((unsigned char)*s));
  return w + 1;
}

// menu sounds: played by main.c with the game's own sound driver
void (*g_menuSound)(int id);
static int s_openCount;
int menu_open_count(void) { return s_openCount; }
static void sound(int id) { if (g_menuSound) g_menuSound(id); }

// ------------------------------------------------------------------ menu model
enum { IT_PAGE, IT_CHOICE, IT_INT, IT_BOOL, IT_ACTION, IT_CONFIRM, IT_BIND, IT_HOTKEY, IT_BACK };
enum { P_MAIN, P_DISPLAY, P_EFFECTS, P_COLOR, P_WIDE, P_AUDIO, P_CONTROLS, P_HOTKEYS, P_EXTRAS, P_CONFIRM, P_COUNT };

typedef struct Item {
  const char* label;
  int type;
  int* val;
  int lo, hi, step;
  const char* const* names;
  int arg;  // page / action / button index
  const char* help;
  int onResume;  // changes how the game runs / is drawn: shows once the menu closes (game is paused)
} Item;

static const char* const kOnOff[] = {"Off", "On"};
static const char* const kWs[] = {"Off (4:3)", "16:10", "16:9"};
static const char* const kFilter[] = {"Nearest", "Sharp bilinear", "Bilinear", "Scale2x smooth"};
static const char* const kShader[] = {"Clean", "CRT aperture grille", "CRT slot mask", "CRT shadow mask",
                                      "Scanlines", "LCD grid", "Composite video"};
static const char* const kAspect[] = {"4:3 (original TV)", "Square pixels", "Stretch"};
static const char* const kSync[] = {"Auto (lock to 60/120/180/240 Hz)", "Timed (any refresh rate)"};
static const char* const kBorder[] = {"Black", "Blurred game image"};
static const char* const kColor[] = {"Raw RGB", "CRT-like"};
static const char* const kScale[] = {"", "1x", "2x", "3x", "4x", "5x", "6x", "7x", "8x"};
static const char* const kWinMode[] = {"Windowed", "Borderless fullscreen", "Exclusive fullscreen"};
static const char* const kAA[] = {"Off", "2x", "4x"};
static const char* const kRender[] = {"Native (window size)", "1280 x 720", "1920 x 1080", "2560 x 1440", "3840 x 2160 (4K)"};

// exclusive fullscreen resolutions offered by the display (filled when the menu opens)
#define MAX_RES 48
static char s_resText[MAX_RES][24];
static const char* s_resNames[MAX_RES];
static int s_resW[MAX_RES], s_resH[MAX_RES], s_resCount = 1, s_resIdx;
static void scan_resolutions(void) {
  s_resCount = 0;
  snprintf(s_resText[0], sizeof(s_resText[0]), "Desktop");
  s_resW[0] = s_resH[0] = 0;
  s_resCount = 1;
  int n = SDL_GetNumDisplayModes(0);
  for (int i = 0; i < n && s_resCount < MAX_RES; i++) {
    SDL_DisplayMode m;
    if (SDL_GetDisplayMode(0, i, &m) || m.w < 640) continue;
    bool dup = false;
    for (int k = 1; k < s_resCount; k++) dup |= s_resW[k] == m.w && s_resH[k] == m.h;
    if (dup) continue;
    s_resW[s_resCount] = m.w;
    s_resH[s_resCount] = m.h;
    snprintf(s_resText[s_resCount], sizeof(s_resText[0]), "%d x %d", m.w, m.h);
    s_resCount++;
  }
  s_resIdx = 0;
  for (int k = 0; k < s_resCount; k++) {
    s_resNames[k] = s_resText[k];
    if (s_resW[k] == g_set.fsWidth && s_resH[k] == g_set.fsHeight) s_resIdx = k;
  }
}
static const char* const kCpu[] = {"Original", "Fast (less slowdown)"};

static const char* const kPageTitle[P_COUNT] = {
  "PILOTWINGS", "DISPLAY", "SCREEN EFFECTS", "COLOUR", "WIDESCREEN & ENHANCEMENTS", "AUDIO",
  "CONTROLS", "HOTKEYS", "EXTRAS", "ARE YOU SURE?"};

// Controls page: what each input does in the game (from the manual's "Controller Operation"
// panels). X and Y do nothing in Pilotwings, so they have no row.
static const struct { int button; const char* name; const char* help; } kActions[] = {
  {SNES_UP, "Nose down / lean forward", "Dive, fly forward. Also: up in the game's menus"},
  {SNES_DOWN, "Nose up / lean back", "Climb, fly backward, slow the parachute. Also: down in the game's menus"},
  {SNES_LEFT, "Turn left", "Also: left in the game's menus"},
  {SNES_RIGHT, "Turn right", "Also: right in the game's menus"},
  {SNES_A, "Throttle up / parachute / flare", "More power. Skydiving: open the parachute. Hang glider: air brake"},
  {SNES_B, "Throttle down / brake", "Less power. Plane on the runway: brake"},
  {SNES_L, "Change view / missile (L)", "Rocket belt: change the view. Helicopter: fire a missile"},
  {SNES_R, "Change view / missile (R)", "Rocket belt: change the view. Helicopter: fire a missile"},
  {SNES_START, "Start / pause", "Confirms in the game's menus and pauses a flight"},
  {SNES_SELECT, "Title screen cursor", "Switches between Start and Continue"},
};
#define NACTIONS ((int)(sizeof(kActions) / sizeof(kActions[0])))

static Item s_items[P_COUNT][24];
static int s_count[P_COUNT];

static void add(int page, Item it) { s_items[page][s_count[page]++] = it; }
static void addr(int page, Item it) { it.onResume = 1; add(page, it); }

static void build(void) {
  if (s_count[P_MAIN]) return;
  Settings* s = &g_set;
  add(P_MAIN, (Item){"Resume", IT_ACTION, 0, 0, 0, 0, 0, MA_CLOSED, NULL});
  add(P_MAIN, (Item){"Display", IT_PAGE, 0, 0, 0, 0, 0, P_DISPLAY, "Window mode, resolution, frame rate, aspect ratio"});
  add(P_MAIN, (Item){"Screen effects", IT_PAGE, 0, 0, 0, 0, 0, P_EFFECTS, "CRT shaders, filters, scanlines"});
  add(P_MAIN, (Item){"Colour", IT_PAGE, 0, 0, 0, 0, 0, P_COLOR, NULL});
  add(P_MAIN, (Item){"Widescreen & enhancements", IT_PAGE, 0, 0, 0, 0, 0, P_WIDE, NULL});
  add(P_MAIN, (Item){"Audio", IT_PAGE, 0, 0, 0, 0, 0, P_AUDIO, NULL});
  add(P_MAIN, (Item){"Controls", IT_PAGE, 0, 0, 0, 0, 0, P_CONTROLS, "Change the controller buttons and keys for each action"});
  add(P_MAIN, (Item){"Hotkeys", IT_PAGE, 0, 0, 0, 0, 0, P_HOTKEYS, "Keys for fullscreen, save states, fast forward, screenshots"});
  add(P_MAIN, (Item){"Extras", IT_PAGE, 0, 0, 0, 0, 0, P_EXTRAS, "The box, the cartridge and the manual in 3D"});
  add(P_MAIN, (Item){"Save state", IT_ACTION, 0, 0, 0, 0, 0, MA_SAVE, NULL});
  add(P_MAIN, (Item){"Load state", IT_ACTION, 0, 0, 0, 0, 0, MA_LOAD, NULL});
  add(P_MAIN, (Item){"Restart game", IT_CONFIRM, 0, 0, 0, 0, 0, MA_RESET, "Power-cycle the console (unsaved progress is lost)"});
  add(P_MAIN, (Item){"Close game", IT_CONFIRM, 0, 0, 0, 0, 0, MA_QUIT, "Save settings and exit to the desktop"});

  // confirmation page; labels are filled in when it opens
  add(P_CONFIRM, (Item){"", IT_ACTION, 0, 0, 0, 0, 0, MA_NONE, NULL});
  add(P_CONFIRM, (Item){"Cancel", IT_BACK, 0, 0, 0, 0, 0, 0, NULL});

  add(P_DISPLAY, (Item){"Window mode", IT_CHOICE, &s->fullscreen, 0, WM_MODES - 1, 1, kWinMode, 0,
                        "F11 / Alt+Enter switch between window and fullscreen"});
  add(P_DISPLAY, (Item){"Fullscreen resolution", IT_CHOICE, &s_resIdx, 0, 0, 1, s_resNames, 0,
                        "Used by exclusive fullscreen"});
  add(P_DISPLAY, (Item){"Window size", IT_CHOICE, &s->windowScale, 1, 8, 1, kScale, 0, "Used in windowed mode"});
  add(P_DISPLAY, (Item){"Render resolution", IT_CHOICE, &s->renderRes, 0, RES_MODES - 1, 1, kRender, 0,
                        "Picture + screen effects are drawn at this size, then fit to the screen"});
  add(P_DISPLAY, (Item){"Antialiasing", IT_CHOICE, &s->antialias, 0, 2, 1, kAA, 0,
                        "Smooths the 3D ground: no jagged edges or shimmer in the distance"});
  add(P_DISPLAY, (Item){"VSync", IT_BOOL, &s->vsync, 0, 1, 1, kOnOff, 0, NULL});
  add(P_DISPLAY, (Item){"Frame pacing", IT_CHOICE, &s->syncMode, 0, SYNC_MODES - 1, 1, kSync, 0,
                        "Auto gives perfectly even frames on 60/120/180/240 Hz displays"});
  add(P_DISPLAY, (Item){"Black frame insertion", IT_BOOL, &s->bfi, 0, 1, 1, kOnOff, 0,
                        "CRT-like motion clarity; needs a 120 Hz+ display"});
  addr(P_DISPLAY, (Item){"Aspect ratio", IT_CHOICE, &s->aspect, 0, ASPECT_MODES - 1, 1, kAspect, 0, NULL});
  add(P_DISPLAY, (Item){"Integer scaling", IT_BOOL, &s->integerScale, 0, 1, 1, kOnOff, 0, NULL});
  add(P_DISPLAY, (Item){"Border", IT_CHOICE, &s->border, 0, 1, 1, kBorder, 0, NULL});
  add(P_DISPLAY, (Item){"Show FPS / stats", IT_BOOL, &s->showFps, 0, 1, 1, kOnOff, 0, NULL});

  add(P_EFFECTS, (Item){"Screen type", IT_CHOICE, &s->shader, 0, SH_MODES - 1, 1, kShader, 0, NULL});
  add(P_EFFECTS, (Item){"Upscaling filter", IT_CHOICE, &s->filter, 0, FILTER_MODES - 1, 1, kFilter, 0, NULL});
  add(P_EFFECTS, (Item){"Scanlines / grid", IT_INT, &s->scanlines, 0, 100, 5, 0, 0, NULL});
  add(P_EFFECTS, (Item){"Phosphor mask", IT_INT, &s->mask, 0, 100, 5, 0, 0, "Best at 1440p / 4K"});
  add(P_EFFECTS, (Item){"Curvature", IT_INT, &s->curvature, 0, 100, 5, 0, 0, NULL});
  add(P_EFFECTS, (Item){"Bloom / glow", IT_INT, &s->bloom, 0, 100, 5, 0, 0, NULL});
  add(P_EFFECTS, (Item){"Vignette", IT_INT, &s->vignette, 0, 100, 5, 0, 0, NULL});
  add(P_EFFECTS, (Item){"Frame blending", IT_INT, &s->frameBlend, 0, 100, 5, 0, 0,
                        "Phosphor persistence; smooths sprite flicker"});

  add(P_COLOR, (Item){"Colour profile", IT_CHOICE, &s->colorCorrect, 0, 1, 1, kColor, 0, NULL});
  add(P_COLOR, (Item){"Brightness", IT_INT, &s->brightness, 50, 150, 5, 0, 0, NULL});
  add(P_COLOR, (Item){"Contrast", IT_INT, &s->contrast, 50, 150, 5, 0, 0, NULL});
  add(P_COLOR, (Item){"Saturation", IT_INT, &s->saturation, 0, 200, 5, 0, 0, NULL});
  add(P_COLOR, (Item){"Gamma", IT_INT, &s->gamma, 50, 150, 5, 0, 0, NULL});

  addr(P_WIDE, (Item){"Widescreen", IT_CHOICE, &s->widescreen, 0, WS_MODES - 1, 1, kWs, 0,
                     "Wider view in flight: ground, sky, instrument panel and objects"});
  addr(P_WIDE, (Item){"  Extend ground", IT_BOOL, &s->wsBg[0], 0, 1, 1, kOnOff, 0, "Mode 7 landscape (BG1)"});
  addr(P_WIDE, (Item){"  Extend sky & instrument panel", IT_BOOL, &s->wsBg[1], 0, 1, 1, kOnOff, 0, "Clouds, horizon and panel (BG2)"});
  addr(P_WIDE, (Item){"  Extend objects", IT_BOOL, &s->wsObj, 0, 1, 1, kOnOff, 0, "Rings, targets, balloons in the side areas"});
  addr(P_WIDE, (Item){"Remove sprite limit", IT_BOOL, &s->noSpriteLimit, 0, 1, 1, kOnOff, 0,
                     "No more sprite flicker / dropout"});
  addr(P_WIDE, (Item){"Invert up/down in flight", IT_BOOL, &s->invertPitch, 0, 1, 1, kOnOff, 0,
                     "On: Up climbs, Down dives (original: Up = nose down)"});
  addr(P_WIDE, (Item){"Smooth water", IT_BOOL, &s->smoothWater, 0, 1, 1, kOnOff, 0,
                     "Flat sea colour fading into haze, instead of the noisy pattern"});
  addr(P_WIDE, (Item){"Vehicle engine shake", IT_BOOL, &s->vehicleShake, 0, 1, 1, kOnOff, 0,
                     "Original: your vehicle shakes 1 pixel every other frame"});
  addr(P_WIDE, (Item){"CPU speed", IT_CHOICE, &s->cpuFast, 0, 1, 1, kCpu, 0, "Fast reduces in-game slowdown"});

  add(P_AUDIO, (Item){"Audio", IT_BOOL, &s->audio, 0, 1, 1, kOnOff, 0, NULL});
  add(P_AUDIO, (Item){"Volume", IT_INT, &s->volume, 0, 100, 5, 0, 0, NULL});

  for (int i = 0; i < NACTIONS; i++)
    add(P_CONTROLS, (Item){kActions[i].name, IT_BIND, 0, 0, 0, 0, 0, kActions[i].button, kActions[i].help});
  add(P_CONTROLS, (Item){"Stick deadzone", IT_INT, &s->stickDeadzone, 0, 100, 5, 0, 0, NULL});
  for (int h = 0; h < HK_COUNT; h++)
    add(P_HOTKEYS, (Item){g_hotkeyNames[h], IT_HOTKEY, &s->hotkey[h], 0, 0, 0, 0, h,
                          "F2 / Esc always open the menu. Gamepad: L3+R3 or Guide"});
  add(P_EXTRAS, (Item){"View box", IT_ACTION, 0, 0, 0, 0, 0, MA_VIEW_BOX, "Turn it around, zoom in on the artwork"});
  add(P_EXTRAS, (Item){"View cartridge", IT_ACTION, 0, 0, 0, 0, 0, MA_VIEW_CART, "The Game Pak, in 3D"});
  add(P_EXTRAS, (Item){"View manual", IT_ACTION, 0, 0, 0, 0, 0, MA_VIEW_MANUAL, "Leaf through the instruction booklet"});
  for (int p = 1; p < P_CONFIRM; p++) add(p, (Item){"Back", IT_BACK, 0, 0, 0, 0, 0, 0, NULL});
}

// ------------------------------------------------------------------ state
static bool s_open;
static int s_page, s_sel[P_COUNT], s_scroll[P_COUNT];
static int s_stack[8], s_depth;
static int s_action;
static int s_capture;        // 0 none, else item type being captured
static Uint32 s_captureUntil; // gives up by itself then
enum { COL_PAD, COL_KEY };
static int s_col;            // Controls page: column the cursor is in
static char s_toast[128];
static uint32_t s_toastUntil;
static char s_status[160];
static bool s_resumeChanged;  // a "*" setting changed while the menu was open

bool menu_is_open(void) { return s_open; }
bool menu_is_menu_key(SDL_Scancode sc) {
  return sc == SDL_SCANCODE_F2 || sc == SDL_SCANCODE_ESCAPE || (g_set.hotkey[HK_MENU] >= 0 && sc == g_set.hotkey[HK_MENU]);
}
void menu_open(void) { build(); scan_resolutions(); s_toast[0] = 0; s_open = true; s_page = P_MAIN; s_depth = 0; s_capture = 0; s_openCount++; }
void menu_open_extras(void) {
  menu_open();
  s_stack[s_depth++] = P_MAIN;
  s_page = P_EXTRAS;
}
void menu_toast(const char* fmt, ...);
void menu_close(void) {
  s_open = false; s_capture = 0; s_action = MA_CLOSED;
  if (s_resumeChanged) { s_resumeChanged = false; menu_toast("Settings applied"); }
}
int menu_take_action(void) { int a = s_action; s_action = MA_NONE; return a; }

void menu_toast(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(s_toast, sizeof(s_toast), fmt, ap);
  va_end(ap);
  s_toastUntil = SDL_GetTicks() + 2000;
}
void menu_notice(Uint32 ms, const char* text) {
  snprintf(s_toast, sizeof(s_toast), "%s", text);
  s_toastUntil = SDL_GetTicks() + ms;
}
void menu_set_status(const char* t) { snprintf(s_status, sizeof(s_status), "%s", t ? t : ""); }

// "Invert up/down in flight" swaps what the two inputs do, so their rows swap names
static const char* item_label(const Item* it) {
  if (it->type == IT_BIND && g_set.invertPitch && (it->arg == SNES_UP || it->arg == SNES_DOWN))
    return kActions[it->arg == SNES_UP ? 1 : 0].name;
  return it->label;
}
static const char* item_help(const Item* it) {
  if (it->type == IT_BIND && g_set.invertPitch && it->arg == SNES_UP) return "Climb, fly backward, slow the parachute. Also: up in the game's menus";
  if (it->type == IT_BIND && g_set.invertPitch && it->arg == SNES_DOWN) return "Dive, fly forward. Also: down in the game's menus";
  return it->help;
}

// a controller input by the name printed on the controller
static const char* pad_label(int v) {
  static const char* const xbox[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "LB", "RB",
                                     "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
  static const char* const ps[] = {"Cross", "Circle", "Square", "Triangle", "Share", "PS", "Options", "L3", "R3", "L1", "R1",
                                   "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
  if (v < 0) return "-";
  SDL_GameController* p = pad_first();
  SDL_GameControllerType t = p ? SDL_GameControllerGetType(p) : SDL_CONTROLLER_TYPE_UNKNOWN;
  bool isPs = t == SDL_CONTROLLER_TYPE_PS3 || t == SDL_CONTROLLER_TYPE_PS4 || t == SDL_CONTROLLER_TYPE_PS5;
  if (v == PAD_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERLEFT) return isPs ? "L2" : "LT";
  if (v == PAD_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return isPs ? "R2" : "RT";
  if (v < (int)(sizeof(xbox) / sizeof(xbox[0]))) return isPs ? ps[v] : xbox[v];
  const char* n = pad_input_name(v);
  return n ? n : "-";
}
static const char* key_label(int sc) {
  if (sc == SDL_SCANCODE_RETURN) return "Enter";
  const char* n = sc >= 0 ? SDL_GetScancodeName(sc) : "-";
  return *n ? n : "?";
}

// binds an input to an action; an action that already used it gets the old one in exchange
static void bind_input(int* binds, int button, int v) {
  for (int i = 0; i < NACTIONS; i++)
    if (kActions[i].button != button && binds[kActions[i].button] == v) {
      binds[kActions[i].button] = binds[button];
      menu_toast("Swapped with: %s", item_label(&s_items[P_CONTROLS][i]));
    }
  binds[button] = v;
  s_capture = 0;
  sound(MENU_SND_SELECT);
}

static void change(Item* it, int dir) {
  if (!it->val) return;
  if (it->val == &s_resIdx) it->hi = s_resCount - 1;
  int step = it->step ? it->step : 1;
  int v = *it->val + dir * step;
  if (it->type == IT_INT) { if (v < it->lo) v = it->lo; if (v > it->hi) v = it->hi; }
  else { if (v < it->lo) v = it->hi; if (v > it->hi) v = it->lo; }
  if (*it->val != v && it->onResume) s_resumeChanged = true;
  *it->val = v;
  if (it->val == &s_resIdx) { g_set.fsWidth = s_resW[v]; g_set.fsHeight = s_resH[v]; }
}

static void activate(Item* it) {
  switch (it->type) {
    case IT_PAGE:
      if (s_depth < 8) s_stack[s_depth++] = s_page;
      s_page = it->arg;
      break;
    case IT_BACK:
      s_page = s_depth ? s_stack[--s_depth] : P_MAIN;
      break;
    case IT_CONFIRM:
      // ask first: "Yes, restart game" / "Cancel", with Cancel selected
      s_items[P_CONFIRM][0].arg = it->arg;
      s_items[P_CONFIRM][0].label = it->arg == MA_QUIT ? "Yes, close the game" : "Yes, restart the game";
      s_items[P_CONFIRM][0].help = s_items[P_CONFIRM][1].help = it->help;
      s_sel[P_CONFIRM] = 1;
      if (s_depth < 8) s_stack[s_depth++] = s_page;
      s_page = P_CONFIRM;
      break;
    case IT_ACTION:
      s_action = it->arg;
      if (it->arg == MA_CLOSED) menu_close();
      else if (it->arg != MA_QUIT) s_open = false;
      break;
    case IT_BOOL: case IT_CHOICE: change(it, +1); break;
    case IT_BIND: case IT_HOTKEY: s_capture = it->type; s_captureUntil = SDL_GetTicks() + 6000; break;
    default: break;
  }
}

static void nav(int dy, int dx, bool ok, bool back, bool del) {
  int n = s_count[s_page];
  int* sel = &s_sel[s_page];
  Item* it = &s_items[s_page][*sel];
  if (dy) { *sel = (*sel + dy + n) % n; sound(MENU_SND_MOVE); }
  if (dx) {
    if (it->type == IT_BIND) {
      int c = dx > 0 ? COL_KEY : COL_PAD;
      if (c != s_col) { s_col = c; sound(MENU_SND_MOVE); }
    }
    else if (it->val) {
      int before = *it->val;
      change(it, dx);
      if (*it->val != before) sound(MENU_SND_MOVE);
    }
  }
  if (del && (it->type == IT_BIND || it->type == IT_HOTKEY)) {
    if (it->type == IT_HOTKEY) *it->val = -1;
    else (s_col == COL_PAD ? g_set.pad : g_set.key)[it->arg] = -1;
    sound(MENU_SND_MOVE);
  }
  if (ok) {
    // closing the menu stays silent: the game's own sound takes over at once
    bool closes = it->type == IT_ACTION && it->arg != MA_QUIT;
    if (!closes) sound(it->type == IT_BOOL || it->type == IT_CHOICE ? MENU_SND_MOVE : MENU_SND_SELECT);
    activate(it);
  }
  if (back) {
    if (s_page == P_MAIN) menu_close();
    else { s_page = s_depth ? s_stack[--s_depth] : P_MAIN; sound(MENU_SND_MOVE); }
  }
}

void menu_handle_event(const SDL_Event* e) {
  if (!s_open) return;
  Item* it = &s_items[s_page][s_sel[s_page]];
  if (s_capture) {
    if (e->type == SDL_KEYDOWN && !e->key.repeat) {
      SDL_Scancode sc = e->key.keysym.scancode;
      if (sc == SDL_SCANCODE_ESCAPE && s_capture != IT_HOTKEY) { s_capture = 0; return; }
      if (s_capture == IT_HOTKEY) {
        *it->val = sc;
        s_capture = 0;
      } else if (s_col == COL_KEY) {
        bool taken = menu_is_menu_key(sc);
        for (int h = 0; h < HK_COUNT; h++) taken |= g_set.hotkey[h] == (int)sc;
        if (taken) menu_toast("%s is a hotkey, pick another key", key_label(sc));
        else bind_input(g_set.key, it->arg, sc);
      }
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
      int b = e->cbutton.button;
      if (s_capture == IT_BIND && s_col == COL_PAD) {
        if (b == SDL_CONTROLLER_BUTTON_GUIDE) menu_toast("%s opens this menu, pick another button", pad_label(b));
        else bind_input(g_set.pad, it->arg, b);
      } else if (b == SDL_CONTROLLER_BUTTON_B) {
        s_capture = 0;  // waiting for a key: B on the controller cancels
      }
    } else if (e->type == SDL_CONTROLLERAXISMOTION && s_capture == IT_BIND && s_col == COL_PAD) {
      int a = e->caxis.axis;
      if ((a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) && e->caxis.value > PAD_TRIGGER_ON)
        bind_input(g_set.pad, it->arg, PAD_TRIGGER + a);
    }
    return;
  }
  if (e->type == SDL_KEYDOWN) {
    SDL_Scancode sc = e->key.keysym.scancode;
    if (sc != SDL_SCANCODE_ESCAPE && menu_is_menu_key(sc)) { if (!e->key.repeat) menu_close(); return; }
    switch (sc) {
      case SDL_SCANCODE_UP: nav(-1, 0, false, false, false); break;
      case SDL_SCANCODE_DOWN: nav(1, 0, false, false, false); break;
      case SDL_SCANCODE_LEFT: nav(0, -1, false, false, false); break;
      case SDL_SCANCODE_RIGHT: nav(0, 1, false, false, false); break;
      case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_SPACE: nav(0, 0, true, false, false); break;
      case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_BACKSPACE: nav(0, 0, false, true, false); break;
      case SDL_SCANCODE_DELETE: nav(0, 0, false, false, true); break;
      default: break;
    }
  } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
    switch (e->cbutton.button) {
      case SDL_CONTROLLER_BUTTON_DPAD_UP: nav(-1, 0, false, false, false); break;
      case SDL_CONTROLLER_BUTTON_DPAD_DOWN: nav(1, 0, false, false, false); break;
      case SDL_CONTROLLER_BUTTON_DPAD_LEFT: nav(0, -1, false, false, false); break;
      case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: nav(0, 1, false, false, false); break;
      case SDL_CONTROLLER_BUTTON_A: nav(0, 0, true, false, false); break;
      case SDL_CONTROLLER_BUTTON_B: nav(0, 0, false, true, false); break;
      case SDL_CONTROLLER_BUTTON_X: nav(0, 0, false, false, true); break;
      case SDL_CONTROLLER_BUTTON_GUIDE: case SDL_CONTROLLER_BUTTON_START: menu_close(); break;
      default: break;
    }
  }
}

static void value_text(Item* it, char* buf, int n) {
  buf[0] = 0;
  switch (it->type) {
    case IT_BOOL: case IT_CHOICE: snprintf(buf, n, "%s", it->names[*it->val]); break;
    case IT_INT: snprintf(buf, n, "%d", *it->val); break;
    case IT_PAGE: case IT_CONFIRM: snprintf(buf, n, "%s", CURSOR_CH); break;
    case IT_HOTKEY: snprintf(buf, n, "%s", *it->val >= 0 ? SDL_GetScancodeName(*it->val) : "-"); break;
    default: break;
  }
}

// Controls page: x positions of the two editable columns inside the panel, and their width
#define BIND_PAD_X 340
#define BIND_KEY_X 508
#define BIND_W 160

// draws text at an integer scale (headings)
static int text_scaled(int x, int y, uint32_t c, const char* str, int sc) {
  uint32_t edge = rgba(0, 0, 0, 255);
  for (; *str; str++) {
    const Glyph* g = glyph_for((unsigned char)*str);
    for (int pass = 0; pass < 2 && g->ok; pass++)  // outline first, then fill
      for (int r = 0; r < GH; r++)
        for (int b = 0; b < g->w; b++) {
          int v = g->px[r][g->x0 + b];
          if (pass ? (v != 3 && v < 11) : v != 2) continue;
          fill(x + b * sc, y + r * sc, sc, sc, pass ? glyph_color(c, v, r) : edge);
        }
    x += glyph_adv(g) * sc;
  }
  return x;
}
static int text_w_scaled(const char* str, int sc) {
  int w = 0;
  for (; *str; str++) w += glyph_adv(glyph_for((unsigned char)*str)) * sc;
  return w;
}

const uint32_t* menu_render(int* w, int* h) {
  bool toast = s_toast[0] && SDL_GetTicks() < s_toastUntil;
  if (!s_open && !toast && !s_status[0]) return NULL;
  memset(s_canvas, 0, sizeof(s_canvas));
  // colours from the game: HUD gold / orange, title-screen white text, deep blue
  const uint32_t gold = rgba(232, 176, 48, 255), orange = rgba(224, 112, 24, 255);
  const uint32_t white = rgba(248, 248, 248, 255), dim = rgba(150, 160, 185, 255);
  if (s_capture && SDL_TICKS_PASSED(SDL_GetTicks(), s_captureUntil)) s_capture = 0;
  if (s_open) {
    const uint32_t panel = rgba(6, 10, 28, 228), hi = rgba(28, 60, 150, 235);
    int px = 14, py = 30, pw = CW - 28, ph = CH - 60;
    fill(px, py, pw, ph, panel);
    fill(px, py, pw, 3, gold);
    fill(px, py + 3, pw, 1, orange);
    fill(px, py + ph - 3, pw, 3, gold);
    fill(px, py + ph - 4, pw, 1, orange);
    fill(px, py, 2, ph, gold);
    fill(px + pw - 2, py, 2, ph, gold);
    // heading: page title at 2x; the main page shows the game name in its menu font
    text_scaled(px + 24, py + 10, gold, kPageTitle[s_page], 2);
    fill(px + 20, py + 44, pw - 40, 1, rgba(232, 176, 48, 120));
    int n = s_count[s_page], sel = s_sel[s_page];
    bool binds = s_page == P_CONTROLS;
    const int rows = binds ? 16 : 19, lh = binds ? 22 : 19, top = py + (binds ? 84 : 54);
    if (binds) {
      text(px + 40, py + 54, gold, "In the game");
      text(px + BIND_PAD_X + 10, py + 54, gold, "Controller");
      text(px + BIND_KEY_X + 10, py + 54, gold, "Keyboard");
      fill(px + 20, py + 75, pw - 40, 1, rgba(232, 176, 48, 120));
    }
    int* scroll = &s_scroll[s_page];
    if (sel < *scroll) *scroll = sel;
    if (sel >= *scroll + rows) *scroll = sel - rows + 1;
    if (*scroll > 0) text(px + pw - 40, top - 12, dim, "^");
    if (*scroll + rows < n) text(px + pw - 40, top + rows * lh - 4, dim, "v");
    for (int r = 0; r < rows && *scroll + r < n; r++) {
      int i = *scroll + r;
      Item* it = &s_items[s_page][i];
      int y = top + r * lh;
      if (it->type == IT_BIND) {
        // a fixed name, then the two cells; only the cells can be selected
        text(px + 40, y, i == sel ? white : dim, item_label(it));
        for (int c = 0; c < 2; c++) {
          int x = px + (c == COL_PAD ? BIND_PAD_X : BIND_KEY_X);
          bool on = i == sel && c == s_col;
          fill(x, y - 2, BIND_W, lh - 2, on ? hi : rgba(24, 30, 56, 235));
          if (on) text(x - 12, y, gold, CURSOR_CH);
          const char* t = c == COL_PAD ? pad_label(g_set.pad[it->arg]) : key_label(g_set.key[it->arg]);
          if (on && s_capture) t = c == COL_PAD ? "Press a button" : "Press a key";
          text(x + 10, y, on && s_capture ? gold : on ? white : dim, t);
        }
        continue;
      }
      if (i == sel) {
        fill(px + 14, y - 2, pw - 28, lh, hi);
        text(px + 18, y, gold, CURSOR_CH);
      }
      int lx = text(px + 40, y, i == sel ? white : dim, it->label);
      if (it->onResume) text(lx + 2, y, gold, "*");
      char v[96];
      value_text(it, v, sizeof(v));
      if (i == sel && s_capture) snprintf(v, sizeof(v), "%s", "press a key...");
      if (it->type == IT_INT) {
        int bw = 110, bx = px + pw - 24 - bw - 56;
        fill(bx, y + 7, bw, 3, rgba(50, 60, 90, 255));
        fill(bx, y + 7, bw * (*it->val - it->lo) / (it->hi - it->lo ? it->hi - it->lo : 1), 3, gold);
      }
      text(px + pw - 24 - text_w(v), y, i == sel ? white : dim, v);
    }
    const char* help = item_help(&s_items[s_page][sel]);
    if (s_items[s_page][sel].type == IT_BIND)
      text(px + 24, py + ph - 64, gold, s_capture ? (s_col == COL_PAD ? "Esc: cancel" : "Esc / B: cancel") : "Enter / A: change    Del / X: clear    Left / Right: column");
    if (help) {
      // the 4:3 panel is narrow: wrap a long help text onto two lines at a space
      int maxw = pw - 48;
      char l1[160];
      snprintf(l1, sizeof(l1), "%s", help);
      const char* rest = NULL;
      if (text_w(l1) > maxw) {
        for (int k = (int)strlen(l1) - 1; k > 0; k--) {
          if (l1[k] != ' ') continue;
          l1[k] = 0;
          if (text_w(l1) <= maxw) { rest = help + k + 1; break; }
        }
      }
      if (rest) {
        text(px + 24, py + ph - 40, dim, l1);
        text(px + 24, py + ph - 22, dim, rest);
      } else {
        text(px + 24, py + ph - 22, dim, help);
      }
    }
    for (int i = 0; i < n; i++)
      if (s_items[s_page][i].onResume) {
        text(px + 24, py + ph - 60, gold, "* Takes effect when the menu is closed (game paused)");
        break;
      }
  }
  if (toast) {
    int tw = text_w(s_toast) + 24, ty = s_open && s_page == P_CONTROLS ? CH - 134 : CH - 48;  // clear of the help text
    fill((CW - tw) / 2, ty, tw, 24, rgba(6, 10, 28, 220));
    fill((CW - tw) / 2, ty, tw, 2, gold);
    text((CW - tw) / 2 + 12, ty + 4, white, s_toast);
  }
  if (s_status[0] && !s_open) text(8, 8, rgba(200, 255, 200, 255), s_status);
  *w = CW;
  *h = CH;
  return s_canvas;
}

// test mode: report items whose label + value, or help line, do not fit the panel
int menu_check_layout(FILE* f) {
  int bad = 0, pw = CW - 28;
  for (int p = 0; p < P_COUNT; p++)
    for (int i = 0; i < s_count[p]; i++) {
      Item* it = &s_items[p][i];
      char v[96];
      value_text(it, v, sizeof(v));
      if (it->type == IT_BIND) {
        int lw = 40 + text_w(it->label) + 14, a = text_w(pad_label(g_set.pad[it->arg])), k = text_w(key_label(g_set.key[it->arg]));
        if (lw > BIND_PAD_X || a > BIND_W - 14 || k > BIND_W - 14) {
          bad++;
          if (f) fprintf(f, "menu layout: control '%s' needs %d > %d (cells %d, %d)\n", it->label, lw, BIND_PAD_X, a, k);
        }
      }
      int need = 40 + text_w(it->label) + 16 + (it->type == IT_INT ? 110 + 56 : 0) + text_w(v) + 24;
      if (need > pw) { bad++; if (f) fprintf(f, "menu layout: page %d '%s' = '%s' needs %d > %d\n", p, it->label, v, need, pw); }
      if (it->help && 24 + text_w(it->help) > 2 * (pw - 48)) {
        bad++;
        if (f) fprintf(f, "menu layout: help of '%s' is %d wide > %d\n", it->label, text_w(it->help), pw - 32);
      }
    }
  return bad;
}

// ------------------------------------------------------------------ 3D viewer text
static void frame_box(int x, int y, int w, int h, uint32_t bg, uint32_t edge) {
  fill(x, y, w, h, bg);
  fill(x, y, w, 2, edge);
  fill(x, y + h - 2, w, 2, edge);
  fill(x, y, 2, h, edge);
  fill(x + w - 2, y, 2, h, edge);
}

const uint32_t* menu_render_viewer_hud(int winW, int winH, const ViewerHud* v, int* w, int* h, int btn[4]) {
  int cw = winH > 0 ? (int)((double)CH * winW / winH + 0.5) : CW;
  if (cw < CW) cw = CW;            // narrower windows: the canvas is fitted with bars
  if (cw > HUD_MAXW) cw = HUD_MAXW;
  s_cv = s_hudCanvas;
  s_cw = cw;
  memset(s_hudCanvas, 0, (size_t)cw * CH * 4);
  const uint32_t gold = rgba(232, 176, 48, 255), orange = rgba(224, 112, 24, 255);
  const uint32_t white = rgba(248, 248, 248, 255), dim = rgba(190, 200, 220, 255);
  const uint32_t panel = rgba(6, 10, 28, 215), hi = rgba(28, 60, 150, 235);
  // title (2x) and the line under it
  int tw = text_w_scaled(v->title, 2);
  text_scaled((cw - tw) / 2, 14, gold, v->title, 2);
  if (v->sub && v->sub[0]) text((cw - text_w(v->sub)) / 2, 52, white, v->sub);
  if (v->loading) {
    const char* l = "Loading...";
    text((cw - text_w(l)) / 2, CH / 2 - 8, white, l);
  }
  // the Controls button at the bottom
  const char* bl = "Controls";
  int bw = text_w(bl) + 28, bh = 24, bx = (cw - bw) / 2, by = CH - 36;
  frame_box(bx, by, bw, bh, v->hover ? hi : panel, gold);
  fill(bx + 2, by + 2, bw - 4, 1, orange);
  text(bx + 14, by + 4, v->hover ? white : dim, bl);
  btn[0] = bx; btn[1] = by; btn[2] = bw; btn[3] = bh;
  if (v->hint && !v->loading) text((cw - text_w(v->hint)) / 2, by - 26, white, v->hint);
  // the table of controls, above the button
  if (v->ctlOpen && v->nrows > 0) {
    int colw[4] = {0}, gap = 22, lh = 19;
    for (int r = 0; r < v->nrows; r++)
      for (int c = 0; c < 4; c++)
        if (v->rows[r][c] && text_w(v->rows[r][c]) > colw[c]) colw[c] = text_w(v->rows[r][c]);
    int tbw = colw[0] + colw[1] + colw[2] + colw[3] + 3 * gap + 32;
    int tbh = v->nrows * lh + 18;
    int tx = (cw - tbw) / 2, ty = by - 12 - tbh;
    frame_box(tx, ty, tbw, tbh, panel, gold);
    fill(tx + 2, ty + 2, tbw - 4, 1, orange);
    for (int r = 0; r < v->nrows; r++) {
      int x = tx + 16, y = ty + 10 + r * lh;
      if (r == 1) fill(tx + 12, y - 3, tbw - 24, 1, rgba(232, 176, 48, 120));
      for (int c = 0; c < 4; c++) {
        const char* t = v->rows[r][c];
        if (t && t[0]) text(x, y, r == 0 || c == 0 ? gold : white, t);
        x += colw[c] + gap;
      }
    }
  }
  s_cv = s_canvas;
  s_cw = CW;
  *w = cw;
  *h = CH;
  return s_hudCanvas;
}

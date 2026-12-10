// User settings (pilotwings.ini next to the executable).
#pragma once
#include <stdbool.h>

enum { SNES_B, SNES_Y, SNES_SELECT, SNES_START, SNES_UP, SNES_DOWN, SNES_LEFT, SNES_RIGHT,
       SNES_A, SNES_X, SNES_L, SNES_R, SNES_BUTTONS };
enum { HK_MENU, HK_FULLSCREEN, HK_SAVE, HK_LOAD, HK_FAST, HK_SCREENSHOT, HK_COUNT };

enum { WS_OFF, WS_16_10, WS_16_9, WS_MODES };
enum { FILTER_NEAREST, FILTER_SHARP, FILTER_BILINEAR, FILTER_SMOOTH, FILTER_MODES };
enum { SH_CLEAN, SH_CRT_APERTURE, SH_CRT_SLOT, SH_CRT_SHADOW, SH_SCANLINES, SH_LCD, SH_COMPOSITE, SH_MODES };
enum { ASPECT_4_3, ASPECT_SQUARE, ASPECT_STRETCH, ASPECT_MODES };
enum { SYNC_AUTO, SYNC_TIMED, SYNC_MODES };
enum { WM_WINDOWED, WM_BORDERLESS, WM_EXCLUSIVE, WM_MODES };
enum { RES_NATIVE, RES_720, RES_1080, RES_1440, RES_2160, RES_MODES };

typedef struct Settings {
  // display
  int fullscreen;        // WM_*: windowed, borderless fullscreen, exclusive fullscreen
  int lastFullscreen;    // fullscreen mode F11 / Alt+Enter switches to (WM_BORDERLESS or WM_EXCLUSIVE)
  int fsWidth, fsHeight; // exclusive fullscreen resolution (0 = desktop)
  int renderRes;         // RES_*: size the picture and screen effects are rendered at
  int windowScale;       // 1..8
  int vsync;
  int syncMode;          // SYNC_*: auto locks the game to 60/120/180/240 Hz displays, timed paces by clock
  int bfi;               // black frame insertion on 120 Hz+ displays
  int aspect;            // ASPECT_*
  int integerScale;
  int widescreen;        // WS_*
  int wsBg[4];           // BG layers drawn into the widescreen area
  int wsObj;             // sprites drawn into the widescreen area
  int border;            // 0 black, 1 blurred game image behind the picture
  int showFps;
  // image
  int filter;            // FILTER_*
  int shader;            // SH_*
  int scanlines;         // 0..100
  int mask;              // 0..100
  int curvature;         // 0..100
  int bloom;             // 0..100
  int vignette;          // 0..100
  int frameBlend;        // 0..100: blends with the previous frame (phosphor persistence / flicker smoothing)
  int brightness;        // 50..150 (%)
  int contrast;          // 50..150
  int saturation;        // 0..200
  int gamma;             // 50..150
  int colorCorrect;      // 0 raw RGB, 1 CRT-like colour
  // game
  int noSpriteLimit;
  int fastMusicLoad;     // run the sound CPU faster while it is only receiving music data
  int lightOverlay;      // 0 stretch to widescreen, 1 off, 2 repeat (hardware behaviour)
  int cpuFast;           // 1: recompiled code runs faster than the original CPU (less slowdown)
  int invertPitch;       // 1: Up / Down swapped during flights (Up = climb)
  int antialias;         // mode 7 ground antialiasing: 0 off, 1 2x2, 2 4x4 samples per pixel
  int smoothWater;       // 1: flat sea colour with a haze gradient instead of the dither
  int vehicleShake;      // 1: the game's 1-px engine vibration of the player's vehicle (original)
  // audio
  int audio;
  int volume;            // 0..100
  // input: SDL scancodes / SDL game controller buttons or PAD_TRIGGER + axis (-1 = unbound)
  int key[SNES_BUTTONS];
  int pad[SNES_BUTTONS];
  int hotkey[HK_COUNT];
  int stickDeadzone;     // 0..100
  // misc
  char romPath[1024];
} Settings;

extern Settings g_set;
extern const char* const g_snesButtonNames[SNES_BUTTONS];
extern const char* const g_hotkeyNames[HK_COUNT];

// controller inputs that can be bound: buttons, and the two triggers (analog axes)
#define PAD_TRIGGER 64
#define PAD_TRIGGER_ON 12000  // axis value (0..32767) that counts as pressed
const char* pad_input_name(int v);      // SDL name ("a", "lefttrigger"...), NULL if unbound
int pad_input_from_name(const char* s); // -1 if unknown

void settings_defaults(Settings* s);
void settings_load(const char* path);
void settings_save(const char* path);

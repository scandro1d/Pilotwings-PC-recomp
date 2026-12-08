#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <SDL.h>
#include "config.h"

Settings g_set;

const char* const g_snesButtonNames[SNES_BUTTONS] = {
  "B", "Y", "Select", "Start", "Up", "Down", "Left", "Right", "A", "X", "L", "R"};
const char* const g_hotkeyNames[HK_COUNT] = {
  "Menu", "Fullscreen", "Save state", "Load state", "Fast forward", "Screenshot"};

void settings_defaults(Settings* s) {
  memset(s, 0, sizeof(*s));
  s->windowScale = 4;
  s->vsync = 1;
  s->syncMode = SYNC_AUTO;
  s->aspect = ASPECT_4_3;
  s->fullscreen = WM_EXCLUSIVE;   // at the desktop resolution until one is picked
  s->lastFullscreen = WM_EXCLUSIVE;
  s->widescreen = WS_16_9;
  s->wsBg[0] = s->wsBg[1] = s->wsBg[2] = s->wsBg[3] = 1;
  s->wsObj = 1;
  s->antialias = 0;
  s->smoothWater = 1;
  s->border = 1;
  s->filter = FILTER_SHARP;
  s->shader = SH_CLEAN;  // no CRT effect by default (the CRT settings below apply once one is picked)
  s->scanlines = 55;
  s->mask = 35;
  s->curvature = 0;
  s->bloom = 25;
  s->vignette = 0;
  s->brightness = 100;
  s->contrast = 100;
  s->saturation = 100;
  s->gamma = 100;
  s->colorCorrect = 1;
  s->audio = 1;
  s->fastMusicLoad = 1;
  s->volume = 80;
  s->stickDeadzone = 35;
  static const int keys[SNES_BUTTONS] = {
    SDL_SCANCODE_Z, SDL_SCANCODE_A, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_RETURN,
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_X, SDL_SCANCODE_S, SDL_SCANCODE_Q, SDL_SCANCODE_W};
  // secondary keys: unbound by default (the primary set already uses Q/W/A/S/Z/X)
  static const int keys2[SNES_BUTTONS] = {-1, -1, -1, SDL_SCANCODE_SPACE, -1, -1, -1, -1, -1, -1, -1, -1};
  // SNES layout: B = south, A = east, Y = west, X = north
  static const int pads[SNES_BUTTONS] = {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER};
  memcpy(s->key, keys, sizeof(keys));
  memcpy(s->key2, keys2, sizeof(keys2));
  memcpy(s->pad, pads, sizeof(pads));
  s->hotkey[HK_MENU] = SDL_SCANCODE_F2;
  s->hotkey[HK_FULLSCREEN] = SDL_SCANCODE_F11;
  s->hotkey[HK_SAVE] = SDL_SCANCODE_F5;
  s->hotkey[HK_LOAD] = SDL_SCANCODE_F7;
  s->hotkey[HK_FAST] = SDL_SCANCODE_TAB;
  s->hotkey[HK_SCREENSHOT] = SDL_SCANCODE_F12;
}

typedef struct { const char* name; int* v; int lo, hi; } IntOpt;

static IntOpt* opts(int* n) {
  static IntOpt o[64];
  static int count;
  if (!count) {
    Settings* s = &g_set;
#define O(nm, f, lo, hi) o[count++] = (IntOpt){nm, &s->f, lo, hi}
    O("window_mode", fullscreen, 0, WM_MODES - 1); O("fullscreen_mode", lastFullscreen, 1, 2);
    O("fullscreen_width", fsWidth, 0, 16384); O("fullscreen_height", fsHeight, 0, 16384); O("render_resolution", renderRes, 0, RES_MODES - 1); O("window_scale", windowScale, 1, 8); O("vsync", vsync, 0, 1);
    O("sync_mode", syncMode, 0, SYNC_MODES - 1); O("black_frame_insertion", bfi, 0, 1);
    O("aspect", aspect, 0, ASPECT_MODES - 1); O("integer_scale", integerScale, 0, 1);
    O("widescreen", widescreen, 0, WS_MODES - 1);
    O("widescreen_bg1", wsBg[0], 0, 1); O("widescreen_bg2", wsBg[1], 0, 1);
    O("widescreen_bg3", wsBg[2], 0, 1); O("widescreen_bg4", wsBg[3], 0, 1);
    O("widescreen_sprites", wsObj, 0, 1); O("border", border, 0, 1); O("show_fps", showFps, 0, 1);
    O("filter", filter, 0, FILTER_MODES - 1); O("shader", shader, 0, SH_MODES - 1);
    O("scanlines", scanlines, 0, 100); O("mask", mask, 0, 100); O("curvature", curvature, 0, 100);
    O("bloom", bloom, 0, 100); O("vignette", vignette, 0, 100); O("frame_blend", frameBlend, 0, 100);
    O("brightness", brightness, 50, 150); O("contrast", contrast, 50, 150);
    O("saturation", saturation, 0, 200); O("gamma", gamma, 50, 150); O("color_correction", colorCorrect, 0, 1);
    O("no_sprite_limit", noSpriteLimit, 0, 1); O("light_overlay", lightOverlay, 0, 2); O("fast_music_loading", fastMusicLoad, 0, 1); O("cpu_fast", cpuFast, 0, 1); O("vehicle_shake", vehicleShake, 0, 1); O("antialiasing", antialias, 0, 2); O("smooth_water", smoothWater, 0, 1); O("invert_pitch", invertPitch, 0, 1);
    O("audio", audio, 0, 1); O("volume", volume, 0, 100); O("stick_deadzone", stickDeadzone, 0, 100);
#undef O
  }
  *n = count;
  return o;
}

static char* trim(char* p) {
  while (isspace((unsigned char)*p)) p++;
  char* e = p + strlen(p);
  while (e > p && isspace((unsigned char)e[-1])) *--e = 0;
  return p;
}

void settings_load(const char* path) {
  settings_defaults(&g_set);
  FILE* f = fopen(path, "r");
  if (!f) return;
  char line[1400];
  int n;
  IntOpt* o = opts(&n);
  while (fgets(line, sizeof(line), f)) {
    char* p = trim(line);
    if (!*p || *p == '#' || *p == ';' || *p == '[') continue;
    char* eq = strchr(p, '=');
    if (!eq) continue;
    *eq = 0;
    char* k = trim(p);
    char* v = trim(eq + 1);
    if (!strcmp(k, "rom")) { snprintf(g_set.romPath, sizeof(g_set.romPath), "%s", v); continue; }
    bool done = false;
    for (int i = 0; i < n && !done; i++) {
      if (!strcmp(k, o[i].name)) {
        int x = atoi(v);
        *o[i].v = x < o[i].lo ? o[i].lo : (x > o[i].hi ? o[i].hi : x);
        done = true;
      }
    }
    for (int b = 0; b < SNES_BUTTONS && !done; b++) {
      char nm[64];
      snprintf(nm, sizeof(nm), "key_%s", g_snesButtonNames[b]);
      if (!SDL_strcasecmp(k, nm)) { g_set.key[b] = *v ? (int)SDL_GetScancodeFromName(v) : -1; done = true; break; }
      snprintf(nm, sizeof(nm), "key2_%s", g_snesButtonNames[b]);
      if (!SDL_strcasecmp(k, nm)) { g_set.key2[b] = *v ? (int)SDL_GetScancodeFromName(v) : -1; done = true; break; }
      snprintf(nm, sizeof(nm), "pad_%s", g_snesButtonNames[b]);
      if (!SDL_strcasecmp(k, nm)) { g_set.pad[b] = *v ? (int)SDL_GameControllerGetButtonFromString(v) : -1; done = true; break; }
    }
    for (int h = 0; h < HK_COUNT && !done; h++) {
      char nm[64];
      snprintf(nm, sizeof(nm), "hotkey_%s", g_hotkeyNames[h]);
      for (char* q = nm; *q; q++) if (*q == ' ') *q = '_';
      if (!SDL_strcasecmp(k, nm)) { g_set.hotkey[h] = *v ? (int)SDL_GetScancodeFromName(v) : -1; done = true; }
    }
  }
  fclose(f);
}

void settings_save(const char* path) {
  FILE* f = fopen(path, "w");
  if (!f) return;
  int n;
  IntOpt* o = opts(&n);
  fprintf(f, "# Pilotwings Recomp settings. All options are also in the in-game menu (F2 / Esc, or L3+R3 on a gamepad).\n");
  fprintf(f, "[game]\nrom = %s\n", g_set.romPath);
  fprintf(f, "\n[options]\n");
  for (int i = 0; i < n; i++) fprintf(f, "%s = %d\n", o[i].name, *o[i].v);
  fprintf(f, "\n[input]\n# keyboard: SDL key names, gamepad: SDL controller button names (a, b, x, y, back, start,\n"
             "# leftshoulder, rightshoulder, dpup, ...). Leave empty to unbind.\n");
  for (int b = 0; b < SNES_BUTTONS; b++) {
    fprintf(f, "key_%s = %s\n", g_snesButtonNames[b], g_set.key[b] >= 0 ? SDL_GetScancodeName(g_set.key[b]) : "");
    fprintf(f, "key2_%s = %s\n", g_snesButtonNames[b], g_set.key2[b] >= 0 ? SDL_GetScancodeName(g_set.key2[b]) : "");
    const char* pn = g_set.pad[b] >= 0 ? SDL_GameControllerGetStringForButton(g_set.pad[b]) : NULL;
    fprintf(f, "pad_%s = %s\n", g_snesButtonNames[b], pn ? pn : "");
  }
  for (int h = 0; h < HK_COUNT; h++) {
    char nm[64];
    snprintf(nm, sizeof(nm), "hotkey_%s", g_hotkeyNames[h]);
    for (char* q = nm; *q; q++) if (*q == ' ') *q = '_';
    fprintf(f, "%s = %s\n", nm, g_set.hotkey[h] >= 0 ? SDL_GetScancodeName(g_set.hotkey[h]) : "");
  }
  fclose(f);
}

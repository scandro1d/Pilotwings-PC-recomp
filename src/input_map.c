#include "input_map.h"
#include "config.h"

#define MAX_PADS 4
static SDL_GameController* s_pads[MAX_PADS];

static void open_pad(int index) {
  if (!SDL_IsGameController(index)) return;
  for (int i = 0; i < MAX_PADS; i++) {
    if (!s_pads[i]) {
      s_pads[i] = SDL_GameControllerOpen(index);
      if (s_pads[i]) SDL_Log("controller connected: %s", SDL_GameControllerName(s_pads[i]));
      return;
    }
  }
}

void pad_init(void) {
  for (int i = 0; i < SDL_NumJoysticks(); i++) open_pad(i);
}

void pad_handle_event(const SDL_Event* e) {
  if (e->type == SDL_CONTROLLERDEVICEADDED) {
    open_pad(e->cdevice.which);
  } else if (e->type == SDL_CONTROLLERDEVICEREMOVED) {
    for (int i = 0; i < MAX_PADS; i++) {
      if (s_pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pads[i])) == e->cdevice.which) {
        SDL_GameControllerClose(s_pads[i]);
        s_pads[i] = NULL;
      }
    }
  }
}

uint16_t pad_snes_buttons(void) {
  uint16_t st = 0;
  const Uint8* ks = SDL_GetKeyboardState(NULL);
  for (int b = 0; b < SNES_BUTTONS; b++) {
    if (g_set.key[b] >= 0 && ks[g_set.key[b]]) st |= 1 << b;
  }
  int dz = g_set.stickDeadzone * 32767 / 100;
  for (int i = 0; i < MAX_PADS; i++) {
    SDL_GameController* p = s_pads[i];
    if (!p) continue;
    for (int b = 0; b < SNES_BUTTONS; b++) {
      int v = g_set.pad[b];
      if (v < 0) continue;
      if (v >= PAD_TRIGGER ? SDL_GameControllerGetAxis(p, (SDL_GameControllerAxis)(v - PAD_TRIGGER)) > PAD_TRIGGER_ON
                           : SDL_GameControllerGetButton(p, (SDL_GameControllerButton)v)) st |= 1 << b;
    }
    int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
    int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
    if (ax < -dz) st |= 1 << SNES_LEFT;
    if (ax > dz) st |= 1 << SNES_RIGHT;
    if (ay < -dz) st |= 1 << SNES_UP;
    if (ay > dz) st |= 1 << SNES_DOWN;
  }
  // a real pad can't press opposite directions; some games misbehave if it happens
  if ((st & (1 << SNES_LEFT)) && (st & (1 << SNES_RIGHT))) st &= ~((1 << SNES_LEFT) | (1 << SNES_RIGHT));
  if ((st & (1 << SNES_UP)) && (st & (1 << SNES_DOWN))) st &= ~((1 << SNES_UP) | (1 << SNES_DOWN));
  return st;
}

bool pad_menu_combo(void) {
  for (int i = 0; i < MAX_PADS; i++) {
    SDL_GameController* p = s_pads[i];
    if (!p) continue;
    if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_LEFTSTICK) &&
        SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) return true;
  }
  return false;
}

SDL_GameController* pad_first(void) {
  for (int i = 0; i < MAX_PADS; i++)
    if (s_pads[i]) return s_pads[i];
  return NULL;
}

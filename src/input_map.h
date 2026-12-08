#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <SDL.h>

void pad_init(void);
void pad_handle_event(const SDL_Event* e);
uint16_t pad_snes_buttons(void);     // bit n = SNES button n (config.h order)
bool pad_menu_combo(void);       // Guide, or L3 + R3 held
SDL_GameController* pad_first(void);   // the first connected controller, or NULL

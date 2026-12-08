#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <SDL.h>

enum { MA_NONE, MA_SAVE, MA_LOAD, MA_RESET, MA_QUIT, MA_CLOSED, MA_VIEW_BOX, MA_VIEW_CART, MA_VIEW_MANUAL };

bool menu_is_open(void);
void menu_open(void);
void menu_close(void);
void menu_handle_event(const SDL_Event* e);
int menu_take_action(void);
#include <stdio.h>
int menu_check_layout(FILE* f);  // test mode: count / log items that overflow the panel
void menu_toast(const char* fmt, ...);
void menu_notice(Uint32 ms, const char* text);   // a toast shown for ms milliseconds
void menu_set_status(const char* text);   // small status line (fps / coverage), NULL to hide
// returns the RGBA overlay canvas, or NULL when there is nothing to draw
const uint32_t* menu_render(int* w, int* h);
// true for the keys that open / close the menu: F2, Esc, and the rebindable Menu hotkey
bool menu_is_menu_key(SDL_Scancode sc);
// the game's menu font (title-screen letters + in-game digits), decoded from the loaded ROM
void menu_set_rom_font(const uint8_t* rom, uint32_t size);
// menu sounds: the title / course menus' own sound effects, played by the game's sound driver:
// $80 when the cursor moves, $60 when a choice is confirmed
enum { MENU_SND_MOVE = 0x80, MENU_SND_SELECT = 0x60 };
extern void (*g_menuSound)(int id);   // set by main.c; called on cursor moves / selections
int menu_open_count(void);            // bumped each time the menu opens
void menu_open_extras(void);           // reopens the menu on its Extras page (back from a viewer)

// the 3D viewer's text: title, a hint, the Controls button and its table, in the game's font.
// The canvas has the window's shape (540 px high); btn receives the button's canvas rect x, y, w, h.
typedef struct ViewerHud {
  const char* title;
  const char* sub;
  const char* hint;
  const char* rows[12][4];
  int nrows;
  bool loading, ctlOpen, hover;
} ViewerHud;
const uint32_t* menu_render_viewer_hud(int winW, int winH, const ViewerHud* v, int* w, int* h, int btn[4]);

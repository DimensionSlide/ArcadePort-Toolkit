/* Shared Controls binding model + Win32 Controls dialog (Phase 7d).
   Used by the Leland runtime (arcadeport.c) and the CPS-2 runtime
   (cps2_run.c). Bindings are per player (up to 4) and per action, with one
   keyboard scancode and one gamepad code each. Persisted in the portable
   .ini beside the exe as bind_key_p<player>_<action>=<scancode> and
   bind_pad_p<player>_<action>=<padcode>. */
#ifndef ARCADEPORT_CONTROLS_UI_H
#define ARCADEPORT_CONTROLS_UI_H

#include <stdio.h>
#include <SDL.h>

#define AP_MAX_PLAYERS 4
#define AP_MAX_ACTIONS 16

enum { AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT, AP_B1, AP_B2, AP_B3, AP_B4, AP_COIN, AP_START, AP_START2, AP_B5, AP_B6, AP_B7, AP_B8, AP_B9 };

/* Gamepad codes: 0 none; 1..n button+1; 100+2a axis negative; 101+2a axis positive. */
#define AP_PAD_BTN(b) (1 + (b))
#define AP_PAD_AXIS(a, pos) (100 + 2 * (a) + ((pos) ? 1 : 0))

typedef struct ap_controls {
    int num_players;
    int used[AP_MAX_ACTIONS];                 /* 1 = action exists in this game */
    const char *label[AP_MAX_ACTIONS];
    const char *key_name[AP_MAX_ACTIONS];     /* ini suffix, e.g. "up" */
    int key[AP_MAX_PLAYERS][AP_MAX_ACTIONS];  /* SDL scancode, 0 = unbound */
    int pad[AP_MAX_PLAYERS][AP_MAX_ACTIONS];  /* pad code, 0 = unbound */
    int def_key[AP_MAX_PLAYERS][AP_MAX_ACTIONS];
    int def_pad[AP_MAX_PLAYERS][AP_MAX_ACTIONS];
    int loaded;                               /* ini had bind_* lines */
} ap_controls;

void ap_controls_init(ap_controls *c, int num_players);
void ap_controls_action(ap_controls *c, int act, const char *label, const char *ini_name);
/* Reads bind_* lines; sets c->loaded if any were found. */
void ap_controls_load(ap_controls *c, const char *ini_path);
void ap_controls_write(FILE *f, const ap_controls *c);
void ap_controls_reset(ap_controls *c, int player); /* player < 0 = all */

int ap_key_down(const ap_controls *c, const Uint8 *keys, int player, int act);
int ap_pad_down(const ap_controls *c, SDL_GameController *pad, int player, int act);
void ap_key_label(int scancode, char *out, size_t n);
void ap_pad_label(int code, char *out, size_t n);

/* Modal native Controls dialog. Returns 1 if bindings changed. On
   non-Windows builds returns 0 (the old Bind keys flow stays there). */
int ap_controls_dialog(SDL_Window *owner, ap_controls *c);

/* First-launch window: client width = half the usable screen width, game
   area 4:3, height clamped to 75% of the usable height. menu_h is the
   drawn menu bar height added on top. */
void ap_default_window_size(int menu_h, int *w, int *h);

#ifdef _WIN32
/* Native menu bar helpers (Windows only). */
#include <windows.h>
#define AP_CMD_CONTROLS   41001
#define AP_CMD_FULLSCREEN 41002
HWND ap_native_hwnd(SDL_Window *win);
/* Adds Game/Controls/Video/Audio/Options is not needed: this only appends a
   "Controls..." entry menu and "View" menu with Fullscreen (Alt+Enter). */
HMENU ap_native_menu_install(SDL_Window *win);
void ap_native_fullscreen(SDL_Window *win, HMENU menu, int on);
/* Pops queued native-menu commands for this window; returns AP_CMD_* or 0. */
int ap_native_take_command(void);
#endif

#endif

/* Phase 8b: modal Version Selector. labels[n] are UTF-8 lines, preselect is
   highlighted. Returns the chosen index, -1 on Cancel, or -2 when no GUI is
   available (non-Windows build) so the caller keeps its automatic choice. */
int ap_version_dialog(const char *zip_name, const char *const *labels, int n, int preselect);

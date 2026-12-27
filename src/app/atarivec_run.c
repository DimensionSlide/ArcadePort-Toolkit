/* Atari vector board path of the ArcadePort runtime (Phase 13): Asteroids,
   Tempest and Star Wars. Called from arcadeport.c when the embedded game
   image, --machine name or dropped zip is an Atari vector set. Anti-aliased
   vector picture (1024x768, Tempest portrait 768x1024), drawn menu bar
   (Game / Video / Input / Audio), integer or aspect scaling, Alt+Enter
   fullscreen, mono 44.1 kHz audio, battery-backed EAROM / NOVRAM in a .nv
   file and .ini settings beside the exe. Keyboard, gamepad and mouse (click
   the picture to capture it, Esc releases) drive Tempest's spinner and the
   Star Wars flight yoke. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/atarivec.h"
#include "controls_ui.h"
#include "slider_ui.h"
static ap_slider_drag g_slider;
int ap_runtime_open_dropped(const char *zip);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#include <SDL_syswm.h>
#else
#include <sys/stat.h>
#endif

int atarivec_app_is_set(const char *name);
int atarivec_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base);

int atarivec_app_is_set(const char *name) {
    if (!name || !name[0]) return 0;
    return atarivec_machine_by_set(name);
}

/* ------------------------------------------------------------ loading */

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    long sz;
    *n = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    rewind(f);
    if (sz < 22 || sz > 256L * 1024 * 1024) { fclose(f); return NULL; }
    b = (uint8_t *)malloc((size_t)sz);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}

/* Without --machine: the set named like the zip (joust.zip -> joust); otherwise the parent set of the game, then the first
   complete set. */
static atarivec_t *load_zip_any(const char *zip, int prefer, char *err, size_t errlen) {
    size_t zn = 0;
    uint8_t *data = slurp(zip, &zn);
    int ids[32], nv, i, order[40], no = 0, k;
    char stem[64] = "";
    const char *b1, *b2, *bn;
    atarivec_t *b = NULL;
    if (!data) { snprintf(err, errlen, "could not read %s", zip); return NULL; }
    nv = atarivec_zip_variants(data, zn, ids, 32);
    if (prefer) {
        b = atarivec_create((atarivec_machine)prefer);
        if (b && atarivec_load_zip_mem(b, data, zn, err, errlen) != 0) { atarivec_destroy(b); b = NULL; }
        free(data);
        return b;
    }
    b1 = strrchr(zip, '/'); b2 = strrchr(zip, '\\'); bn = zip;
    if (b1 && b1 + 1 > bn) bn = b1 + 1;
    if (b2 && b2 + 1 > bn) bn = b2 + 1;
    for (k = 0; bn[k] && bn[k] != '.' && k + 1 < (int)sizeof stem; k++) {
        char ch = bn[k];
        stem[k] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
    }
    stem[k] = 0;
    for (i = 0; i < nv; i++) if (strcmp(stem, atarivec_set_name(ids[i])) == 0) order[no++] = ids[i];
    {
        static const char *const pref[3] = {"asteroid", "tempest", "starwars"};
        int pk;
        for (pk = 0; pk < 3; pk++)
            for (i = 0; i < nv; i++) if (strcmp(atarivec_set_name(ids[i]), pref[pk]) == 0) order[no++] = ids[i];
    }
    for (i = 0; i < nv; i++) order[no++] = ids[i];
    for (i = 0; i < no; i++) {
        b = atarivec_create((atarivec_machine)order[i]);
        if (!b) continue;
        if (atarivec_load_zip_mem(b, data, zn, err, errlen) == 0 && !strstr(atarivec_load_log(b), "MISMATCH")) { free(data); return b; }
        atarivec_destroy(b);
    }
    free(data);
    if (!err[0]) snprintf(err, errlen, "no supported Atari vector (Asteroids / Tempest / Star Wars) set in this zip");
    return NULL;
}

static int write_ppm(const char *path, const uint32_t *px, int w, int h) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        fputc((int)(px[i] >> 16) & 255, f); fputc((int)(px[i] >> 8) & 255, f); fputc((int)px[i] & 255, f);
    }
    fclose(f);
    return 0;
}

/* Headless script: "from-to:name,..." with the names coin start start2 fire thrust
   (second button) hyper (third button) left right up down; Tempest: spinl spinr
   (one count per frame), zap; Star Wars: stickl stickr stickup stickdown move the
   yoke, fire pulls all four triggers. */
static void script_controls(const char *script, int frame, atarivec_controls *c) {
    const char *p = script;
    memset(c, 0, sizeof *c);
    c->stick_x = c->stick_y = 128;
    if (!script) return;
    while (*p) {
        int from = atoi(p), to;
        const char *nm;
        while (*p && *p != '-' && *p != ':') p++;
        to = from;
        if (*p == '-') { p++; to = (*p >= '0' && *p <= '9') ? atoi(p) : 0x7fffffff; while (*p >= '0' && *p <= '9') p++; }
        if (*p != ':') break;
        nm = ++p;
        while (*p && *p != ',') p++;
        if (frame >= from && frame <= to) {
            if (!strncmp(nm, "coin", 4)) c->coin[0] = 1;
            else if (!strncmp(nm, "start2", 6)) c->start[1] = 1;
            else if (!strncmp(nm, "start", 5)) c->start[0] = 1;
            else if (!strncmp(nm, "advance", 7)) c->advance = 1;
            else if (!strncmp(nm, "spinl", 5)) c->spin = -1;
            else if (!strncmp(nm, "spinr", 5)) c->spin = 1;
            else if (!strncmp(nm, "stickl", 6)) c->stick_x = 40;
            else if (!strncmp(nm, "stickr", 6)) c->stick_x = 220;
            else if (!strncmp(nm, "stickup", 7)) c->stick_y = 40;
            else if (!strncmp(nm, "stickdown", 9)) c->stick_y = 220;
            else if (!strncmp(nm, "fire", 4)) { c->btn[0] = 1; c->btn[1] = c->btn[2] = c->btn[3] = 0; c->btn[3] = 0; }
            else if (!strncmp(nm, "thrust", 6) || !strncmp(nm, "zap", 3)) c->btn[1] = 1;
            else if (!strncmp(nm, "hyper", 5)) c->btn[2] = 1;
            else if (!strncmp(nm, "left", 4)) c->left = 1;
            else if (!strncmp(nm, "right", 5)) c->right = 1;
        }
        if (*p == ',') p++;
    }
}

static void put32(FILE *f, unsigned long v) {
    unsigned char b[4];
    b[0] = (unsigned char)v; b[1] = (unsigned char)(v >> 8); b[2] = (unsigned char)(v >> 16); b[3] = (unsigned char)(v >> 24);
    fwrite(b, 1, 4, f);
}
static void put16(FILE *f, unsigned v) {
    unsigned char b[2];
    b[0] = (unsigned char)v; b[1] = (unsigned char)(v >> 8);
    fwrite(b, 1, 2, f);
}
static void wav_header(FILE *f, unsigned long samples) {
    unsigned long data = samples * 2;
    fwrite("RIFF", 1, 4, f); put32(f, 36 + data);
    fwrite("WAVEfmt ", 1, 8, f); put32(f, 16);
    put16(f, 1); put16(f, 1); put32(f, 44100); put32(f, 88200); put16(f, 2); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, data);
}

/* Battery-backed CMOS (high scores, coin and game settings) in <name>.nv beside
   the exe (Tempest EAROM, Star Wars NOVRAM). A missing file starts blank and the
   game sets up its own defaults. */
static uint8_t g_nv_saved[0x400];
static size_t g_nv_n;

static void nv_sync(const atarivec_t *b, const char *path);

static void nv_load(atarivec_t *b, const char *path) {
    FILE *f = fopen(path, "rb");
    uint8_t d[0x400];
    size_t n = atarivec_nvram_size(b), got = 0;
    g_nv_n = n;
    if (!n) { atarivec_reset(b); return; }
    if (f) { got = n <= sizeof d ? fread(d, 1, sizeof d, f) : 0; fclose(f); }
    if (got == n) atarivec_set_nvram(b, d, n);
    atarivec_reset(b);
    memset(g_nv_saved, 0x55, n);
    if (got == n) memcpy(g_nv_saved, atarivec_nvram(b), n);
}

static void nv_sync(const atarivec_t *b, const char *path) {
    FILE *f;
    if (!g_nv_n || memcmp(g_nv_saved, atarivec_nvram(b), g_nv_n) == 0) return;
    f = fopen(path, "wb");
    if (!f) return;
    fwrite(atarivec_nvram(b), 1, g_nv_n, f);
    fclose(f);
    memcpy(g_nv_saved, atarivec_nvram(b), g_nv_n);
}

static void logline(const char *path, const char *s) {
    FILE *f = fopen(path, "a");
    if (!f) return;
    fputs(s, f); fputc('\n', f);
    fclose(f);
}

/* ------------------------------------------------------------ settings */

typedef struct ui_s {
    int volume, mute, show_fps, crt, integer, fullscreen, vsync, win_w, win_h;
} ui_s;

static ui_s g_ui;
static ap_controls g_ctl;
static atarivec_t *g_board;
static int g_kind;
static int g_paused, g_menu, g_fs_hide;
static char g_status[120];
static char g_fps_text[40];

#define MENU_H 22
#define MENU_SLOT 64
#define MENU_BOX_W 176
static int g_nat_w = ATARIVEC_W, g_nat_h = ATARIVEC_H;
#define NAT_W g_nat_w
#define NAT_H g_nat_h
#define TOP (g_fs_hide ? 0 : MENU_H)

static void ui_defaults(ui_s *u) {
    u->volume = 80; u->mute = 0; u->show_fps = 0; u->crt = 0; u->integer = 1;
    u->fullscreen = 0; u->vsync = 1; u->win_w = 0; u->win_h = 0;
}

static void ini_read(const char *path, ui_s *u) {
    FILE *f = fopen(path, "r");
    char line[200];
    ui_defaults(u);
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int v;
        if (sscanf(line, "volume=%d", &v) == 1) u->volume = v < 0 ? 0 : v > 100 ? 100 : v;
        else if (sscanf(line, "mute=%d", &v) == 1) u->mute = v != 0;
        else if (sscanf(line, "show_fps=%d", &v) == 1) u->show_fps = v != 0;
        else if (sscanf(line, "crt=%d", &v) == 1) u->crt = v < 0 ? 0 : v > 100 ? 100 : v;
        else if (sscanf(line, "integer_scale=%d", &v) == 1) u->integer = v != 0;
        else if (sscanf(line, "fullscreen=%d", &v) == 1) u->fullscreen = v != 0;
        else if (sscanf(line, "vsync=%d", &v) == 1) u->vsync = v != 0;
        else if (sscanf(line, "win_w=%d", &v) == 1) u->win_w = v;
        else if (sscanf(line, "win_h=%d", &v) == 1) u->win_h = v;
    }
    fclose(f);
}

static void ini_write(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "volume=%d\nmute=%d\nshow_fps=%d\ncrt=%d\ninteger_scale=%d\nfullscreen=%d\nvsync=%d\n",
            g_ui.volume, g_ui.mute, g_ui.show_fps, g_ui.crt, g_ui.integer, g_ui.fullscreen, g_ui.vsync);
    fprintf(f, "win_w=%d\nwin_h=%d\n", g_ui.win_w, g_ui.win_h);
    ap_controls_write(f, &g_ctl);
    fclose(f);
}

/* Asteroids: Rotate Left / Right, Thrust, Fire, Hyperspace, Coin, 1P / 2P Start.
   Tempest: Spinner Left / Right (smoothly accelerating, also the mouse and the left
   stick), Fire, Superzapper, Coin, 1P / 2P Start. Star Wars: flight yoke
   Up / Down / Left / Right (arrows or WASD, the left stick or the mouse), Fire, Coin. */
typedef struct bind_s { int act; const char *label, *ini; int key[2], pad[2]; } bind_s;
#define PB(b) AP_PAD_BTN(SDL_CONTROLLER_BUTTON_##b)
static const bind_s k_asteroids[] = {
    {AP_LEFT, "Rotate Left", "left", {SDL_SCANCODE_LEFT, 0}, {PB(DPAD_LEFT), 0}},
    {AP_RIGHT, "Rotate Right", "right", {SDL_SCANCODE_RIGHT, 0}, {PB(DPAD_RIGHT), 0}},
    {AP_B1, "Fire", "fire", {SDL_SCANCODE_LCTRL, 0}, {PB(A), 0}},
    {AP_B2, "Thrust", "thrust", {SDL_SCANCODE_UP, 0}, {PB(B), 0}},
    {AP_B3, "Hyperspace", "hyperspace", {SDL_SCANCODE_SPACE, 0}, {PB(Y), 0}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, 0}, {PB(BACK), 0}},
    {AP_START, "1P Start", "start", {SDL_SCANCODE_1, 0}, {PB(START), 0}},
    {AP_START2, "2P Start", "start2", {SDL_SCANCODE_2, 0}, {PB(RIGHTSHOULDER), 0}}};
static const bind_s k_tempest[] = {
    {AP_LEFT, "Spinner Left", "left", {SDL_SCANCODE_LEFT, 0}, {PB(DPAD_LEFT), 0}},
    {AP_RIGHT, "Spinner Right", "right", {SDL_SCANCODE_RIGHT, 0}, {PB(DPAD_RIGHT), 0}},
    {AP_B1, "Fire", "fire", {SDL_SCANCODE_LCTRL, 0}, {PB(A), 0}},
    {AP_B2, "Superzapper", "superzapper", {SDL_SCANCODE_SPACE, 0}, {PB(B), 0}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, 0}, {PB(BACK), 0}},
    {AP_START, "1P Start", "start", {SDL_SCANCODE_1, 0}, {PB(START), 0}},
    {AP_START2, "2P Start", "start2", {SDL_SCANCODE_2, 0}, {PB(RIGHTSHOULDER), 0}}};
static const bind_s k_starwars[] = {
    {AP_UP, "Yoke Up", "up", {SDL_SCANCODE_UP, 0}, {PB(DPAD_UP), 0}},
    {AP_DOWN, "Yoke Down", "down", {SDL_SCANCODE_DOWN, 0}, {PB(DPAD_DOWN), 0}},
    {AP_LEFT, "Yoke Left", "left", {SDL_SCANCODE_LEFT, 0}, {PB(DPAD_LEFT), 0}},
    {AP_RIGHT, "Yoke Right", "right", {SDL_SCANCODE_RIGHT, 0}, {PB(DPAD_RIGHT), 0}},
    {AP_B1, "Fire", "fire", {SDL_SCANCODE_LCTRL, 0}, {PB(A), 0}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, 0}, {PB(BACK), 0}}};

static void setup_controls(int kind) {
    const bind_s *t = kind == ATARIVEC_ASTEROIDS ? k_asteroids : kind == ATARIVEC_TEMPEST ? k_tempest : k_starwars;
    int n = kind == ATARIVEC_ASTEROIDS ? (int)(sizeof k_asteroids / sizeof *k_asteroids)
          : kind == ATARIVEC_TEMPEST ? (int)(sizeof k_tempest / sizeof *k_tempest) : (int)(sizeof k_starwars / sizeof *k_starwars);
    int i;
    ap_controls_init(&g_ctl, 1);
    for (i = 0; i < n; i++) {
        ap_controls_action(&g_ctl, t[i].act, t[i].label, t[i].ini);
        g_ctl.def_key[0][t[i].act] = t[i].key[0]; g_ctl.def_pad[0][t[i].act] = t[i].pad[0];
    }
    ap_controls_reset(&g_ctl, -1);
}

static int kdown(const Uint8 *keys, int sc) { return keys[sc] != 0; }

/* Smooth analog state for the spinner and the yoke. */
static double g_spin_vel, g_spin_frac, g_yx = 128, g_yy = 128, g_mouse_dx, g_mouse_dy;
static int g_mouse_idle, g_mouse_grab;

static double approach(double v, double target, double step) {
    if (v < target) { v += step; if (v > target) v = target; }
    else if (v > target) { v -= step; if (v < target) v = target; }
    return v;
}

/* Called once per emulated frame so key-driven motion has the same speed at any display rate. */
static void step_analog(atarivec_controls *c, int left, int right, int up, int down, double ax, double ay) {
    if (g_kind == ATARIVEC_ASTEROIDS) {
        /* Phase 20: the Rotate Left / Right keys, pad buttons and left stick were read
           but never copied into the board inputs, so the ship could not turn. */
        c->left = left != 0;
        c->right = right != 0;
    } else if (g_kind == ATARIVEC_TEMPEST) {
        double target = (right ? 1 : 0) - (left ? 1 : 0), counts;
        if (target != 0) g_spin_vel = approach(g_spin_vel, target * 3.0, 0.2);   /* accelerates from 1 to 3 counts per frame */
        else g_spin_vel = approach(g_spin_vel, 0, 0.6);
        if (target != 0 && g_spin_vel * target < 1.0 && g_spin_vel * target >= 0) g_spin_vel = target * 1.0;
        counts = g_spin_vel + ax * 4.0 + g_mouse_dx * 0.25;
        g_spin_frac += counts;
        c->spin = (int)g_spin_frac;
        g_spin_frac -= (double)c->spin;
        if (c->spin > 7) c->spin = 7;
        if (c->spin < -7) c->spin = -7;
    } else if (g_kind == ATARIVEC_STARWARS) {
        double tx = 128 + (right ? 100 : 0) - (left ? 100 : 0) + ax * 100.0;
        double ty = 128 + (down ? 100 : 0) - (up ? 100 : 0) + ay * 100.0;
        if (g_mouse_dx != 0 || g_mouse_dy != 0) {
            g_yx += g_mouse_dx * 0.7; g_yy += g_mouse_dy * 0.7;
            g_mouse_idle = 0;
        } else if (!left && !right && !up && !down && ax == 0 && ay == 0) {
            if (++g_mouse_idle > 20) { g_yx = approach(g_yx, 128, 2.0); g_yy = approach(g_yy, 128, 2.0); }
        }
        if (left || right || ax != 0) g_yx = approach(g_yx, tx, 12.0);
        if (up || down || ay != 0) g_yy = approach(g_yy, ty, 12.0);
        if (!(left || right || ax != 0) && g_mouse_dx == 0 && g_mouse_idle <= 20 && !g_mouse_grab) g_yx = approach(g_yx, 128, 6.0);
        if (!(up || down || ay != 0) && g_mouse_dy == 0 && g_mouse_idle <= 20 && !g_mouse_grab) g_yy = approach(g_yy, 128, 6.0);
        if (g_yx < 0) g_yx = 0;
        if (g_yx > 255) g_yx = 255;
        if (g_yy < 0) g_yy = 0;
        if (g_yy > 255) g_yy = 255;
        c->stick_x = (int)(g_yx + 0.5); c->stick_y = (int)(g_yy + 0.5);
    }
    g_mouse_dx = g_mouse_dy = 0;
}

static void read_controls(const Uint8 *keys, SDL_GameController **pads, int npad, atarivec_controls *c, int *left, int *right, int *up, int *down, double *ax, double *ay) {
    SDL_GameController *p = npad > 0 ? pads[0] : NULL;
    memset(c, 0, sizeof *c);
    c->stick_x = c->stick_y = 128;
    *left = ap_key_down(&g_ctl, keys, 0, AP_LEFT) || ap_pad_down(&g_ctl, p, 0, AP_LEFT);
    *right = ap_key_down(&g_ctl, keys, 0, AP_RIGHT) || ap_pad_down(&g_ctl, p, 0, AP_RIGHT);
    *up = ap_key_down(&g_ctl, keys, 0, AP_UP) || ap_pad_down(&g_ctl, p, 0, AP_UP);
    *down = ap_key_down(&g_ctl, keys, 0, AP_DOWN) || ap_pad_down(&g_ctl, p, 0, AP_DOWN);
    *ax = *ay = 0;
    if (g_kind == ATARIVEC_STARWARS) {
        *left |= kdown(keys, SDL_SCANCODE_A); *right |= kdown(keys, SDL_SCANCODE_D);
        *up |= kdown(keys, SDL_SCANCODE_W); *down |= kdown(keys, SDL_SCANCODE_S);
    }
    if (p) {
        int sx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX), sy = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
        if (sx > -6000 && sx < 6000) sx = 0;
        if (sy > -6000 && sy < 6000) sy = 0;
        *ax = sx / 32768.0; *ay = sy / 32768.0;
        if (g_kind == ATARIVEC_ASTEROIDS) { *left |= sx < -12000; *right |= sx > 12000; }
    }
    c->coin[0] = ap_key_down(&g_ctl, keys, 0, AP_COIN) || ap_pad_down(&g_ctl, p, 0, AP_COIN);
    c->start[0] = ap_key_down(&g_ctl, keys, 0, AP_START) || ap_pad_down(&g_ctl, p, 0, AP_START);
    c->start[1] = ap_key_down(&g_ctl, keys, 0, AP_START2) || ap_pad_down(&g_ctl, p, 0, AP_START2);
    c->btn[0] = ap_key_down(&g_ctl, keys, 0, AP_B1) || ap_pad_down(&g_ctl, p, 0, AP_B1);
    c->btn[1] = ap_key_down(&g_ctl, keys, 0, AP_B2) || ap_pad_down(&g_ctl, p, 0, AP_B2);
    c->btn[2] = ap_key_down(&g_ctl, keys, 0, AP_B3) || ap_pad_down(&g_ctl, p, 0, AP_B3);
    if (g_kind == ATARIVEC_TEMPEST) {
        c->btn[0] |= (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0 && g_mouse_grab;
        c->btn[1] |= (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_RIGHT)) != 0 && g_mouse_grab;
    } else if (g_kind == ATARIVEC_STARWARS) {
        int fire = c->btn[0] || ((SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0 && g_mouse_grab);
        c->btn[0] = c->btn[1] = c->btn[2] = c->btn[3] = fire;   /* any of the four triggers fires */
    }
}

/* ------------------------------------------------------------ audio */

static volatile int g_under;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 2, i, got;
    (void)ud;
    if (!g_board || g_ui.mute || g_paused) { memset(stream, 0, (size_t)len); return; }
    if (atarivec_audio_avail(g_board) < n) g_under++;
    got = atarivec_audio_take(g_board, dst, n);
    for (i = 0; i < got; i++) dst[i] = (int16_t)((int)dst[i] * g_ui.volume / 100);
    if (got < n) memset(dst + got, 0, (size_t)(n - got) * 2);
}

/* ------------------------------------------------------------ drawing */

static const uint8_t *menu_glyph(char c) {
    static const uint8_t sp[7] = {0};
    static const uint8_t unk[7] = {0x1f, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1f};
    static const uint8_t g[][7] = {
        {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}, /* A */
        {0x1e, 0x11, 0x1e, 0x11, 0x11, 0x11, 0x1e},
        {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e},
        {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e},
        {0x1f, 0x10, 0x1e, 0x10, 0x10, 0x10, 0x1f},
        {0x1f, 0x10, 0x1e, 0x10, 0x10, 0x10, 0x10},
        {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0f},
        {0x11, 0x11, 0x1f, 0x11, 0x11, 0x11, 0x11},
        {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1f},
        {0x01, 0x01, 0x01, 0x01, 0x11, 0x11, 0x0e},
        {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11},
        {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f},
        {0x11, 0x1b, 0x15, 0x11, 0x11, 0x11, 0x11},
        {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11},
        {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e},
        {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10},
        {0x0e, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0d},
        {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11},
        {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e},
        {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04},
        {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e},
        {0x11, 0x11, 0x11, 0x11, 0x11, 0x0a, 0x04},
        {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a},
        {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11},
        {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04},
        {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f}
    };
    static const uint8_t d[10][7] = {
        {0x0e, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0e},
        {0x04, 0x0c, 0x04, 0x04, 0x04, 0x04, 0x0e},
        {0x0e, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1f},
        {0x1f, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0e},
        {0x02, 0x06, 0x0a, 0x12, 0x1f, 0x02, 0x02},
        {0x1f, 0x10, 0x1e, 0x01, 0x01, 0x11, 0x0e},
        {0x06, 0x08, 0x10, 0x1e, 0x11, 0x11, 0x0e},
        {0x1f, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
        {0x0e, 0x11, 0x11, 0x0e, 0x11, 0x11, 0x0e},
        {0x0e, 0x11, 0x11, 0x0f, 0x01, 0x02, 0x0c}
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return g[c - 'A'];
    if (c >= '0' && c <= '9') return d[c - '0'];
    if (c == ' ' ) return sp;
    if (c == '-') {
        static const uint8_t dash[7] = {0, 0, 0, 0x1f, 0, 0, 0};
        return dash;
    }
    if (c == '%') {
        static const uint8_t pct[7] = {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13};
        return pct;
    }
    if (c == '.') {
        static const uint8_t dot[7] = {0, 0, 0, 0, 0, 0x0c, 0x0c};
        return dot;
    }
    if (c == ':') { static const uint8_t colon[7] = {0, 0x0c, 0x0c, 0, 0x0c, 0x0c, 0}; return colon; }
    if (c == '+') { static const uint8_t plus[7]  = {0, 0x04, 0x04, 0x1f, 0x04, 0x04, 0}; return plus; }
    if (c == '(') { static const uint8_t lpar[7]  = {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}; return lpar; }
    if (c == ')') { static const uint8_t rpar[7]  = {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}; return rpar; }
    if (c == '/') { static const uint8_t slash[7] = {0x01, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10}; return slash; }
    if (c == ',') { static const uint8_t comma[7] = {0, 0, 0, 0, 0x0c, 0x04, 0x08}; return comma; }
    if (c == '\'') { static const uint8_t apos[7] = {0x0c, 0x0c, 0x04, 0x08, 0, 0, 0}; return apos; }
    if (c == '&') { static const uint8_t amp[7]   = {0x0c, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0d}; return amp; }
    return unk;
}



static void menu_text(SDL_Renderer *r, int x, int y, const char *s, SDL_Color col) {
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, 255);
    for (; *s; s++, x += 6) {
        const uint8_t *rows = menu_glyph(*s);
        int row, colb;
        for (row = 0; row < 7; row++)
            for (colb = 0; colb < 5; colb++)
                if (rows[row] & (0x10 >> colb)) { SDL_Rect px = {x + colb, y + row, 1, 1}; SDL_RenderFillRect(r, &px); }
    }
}

static const char *g_menu_names[4] = {"Game", "Video", "Input", "Audio"};

/* Items of drop-down menu m (1..4) for the current settings. */
static int menu_items(int m, char items[][40]) {
    int n = 0;
    switch (m) {
    case 1:
        snprintf(items[n++], 40, "Reset");
        snprintf(items[n++], 40, g_paused ? "Resume" : "Pause");
        snprintf(items[n++], 40, "Exit");
        break;
    case 2:
        snprintf(items[n++], 40, g_ui.integer ? "Integer scale: on" : "Integer scale: off");
        snprintf(items[n++], 40, "CRT %d%%", g_ui.crt);
        snprintf(items[n++], 40, "Fullscreen (Alt+Enter)");
        snprintf(items[n++], 40, g_ui.show_fps ? "FPS display: on" : "FPS display: off");
        break;
    case 3:
        snprintf(items[n++], 40, "Controls...");
        snprintf(items[n++], 40, "Default controls");
        break;
    default:
        snprintf(items[n++], 40, "Vol %d%%", g_ui.volume);
        snprintf(items[n++], 40, g_ui.mute ? "Unmute" : "Mute");
        break;
    }
    return n;
}

static int box_x(int m, int win_w) {
    int x = 8 + (m - 1) * MENU_SLOT;
    if (x + MENU_BOX_W > win_w) x = win_w - MENU_BOX_W;
    return x < 0 ? 0 : x;
}

/* Where the picture goes: whole multiples when "Integer scale" is on and the
   area fits at least one, otherwise the largest 292:240 rectangle. */
static void layout(int win_w, int win_h, int integer, SDL_Rect *dst) {
    int aw = win_w, ah = win_h - TOP;
    if (aw < 1) aw = 1;
    if (ah < 1) ah = 1;
    if (integer && aw >= NAT_W && ah >= NAT_H) {
        int s = aw / NAT_W < ah / NAT_H ? aw / NAT_W : ah / NAT_H;
        dst->w = NAT_W * s; dst->h = NAT_H * s;
    } else if ((long)aw * NAT_H > (long)ah * NAT_W) {
        dst->h = ah; dst->w = (int)((long)ah * NAT_W / NAT_H);
    } else {
        dst->w = aw; dst->h = (int)((long)aw * NAT_H / NAT_W);
    }
    dst->x = (win_w - dst->w) / 2;
    dst->y = TOP + (ah - dst->h) / 2;
}

/* Horizontal raster lines: the CRT effect darkens the gap between scanlines. */
static void draw_crt(SDL_Renderer *r, const SDL_Rect *dst) {
    int y, lines = NAT_H > 240 ? 240 : NAT_H;
    int lh = dst->h / (lines * 3);
    SDL_Rect rects[240];
    if (lh < 1) lh = 1;
    if (lines > 240) lines = 240;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(g_ui.crt * 160 / 100));
    for (y = 0; y < lines; y++) {
        rects[y].x = dst->x; rects[y].w = dst->w;
        rects[y].y = dst->y + (int)((long)(y + 1) * dst->h / lines) - lh;
        rects[y].h = lh;
    }
    SDL_RenderFillRects(r, rects, lines);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
}

static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;

static void draw_scene(int w, int h) {
    SDL_Rect dst, bar;
    layout(w, h, g_ui.integer, &dst);
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_RenderClear(g_ren);
    if (g_tex) SDL_RenderCopy(g_ren, g_tex, NULL, &dst);
    if (g_ui.crt) draw_crt(g_ren, &dst);
    if (g_ui.show_fps && g_fps_text[0]) menu_text(g_ren, 6, TOP + 6, g_fps_text, (SDL_Color){255, 255, 0, 255});
    if (!g_fs_hide) {
        int i;
        bar.x = 0; bar.y = 0; bar.w = w; bar.h = MENU_H;
        SDL_SetRenderDrawColor(g_ren, 28, 32, 40, 255);
        SDL_RenderFillRect(g_ren, &bar);
        for (i = 0; i < 4; i++) {
            SDL_Rect hl = {4 + i * MENU_SLOT, 2, MENU_SLOT - 4, MENU_H - 4};
            if (g_menu == i + 1) { SDL_SetRenderDrawColor(g_ren, 60, 70, 90, 255); SDL_RenderFillRect(g_ren, &hl); }
            menu_text(g_ren, 8 + i * MENU_SLOT, 7, g_menu_names[i], (SDL_Color){220, 224, 230, 255});
        }
        if (g_status[0]) menu_text(g_ren, 8 + 4 * MENU_SLOT + 12, 7, g_status, (SDL_Color){255, 210, 90, 255});
        if (g_menu) {
            char items[6][40];
            int n = menu_items(g_menu, items), k;
            SDL_Rect box;
            box.x = box_x(g_menu, w); box.y = MENU_H; box.w = MENU_BOX_W; box.h = 8 + 16 * n;
            SDL_SetRenderDrawColor(g_ren, 36, 42, 54, 255);
            SDL_RenderFillRect(g_ren, &box);
            for (k = 0; k < n; k++) { menu_text(g_ren, box.x + 6, box.y + 6 + k * 16, items[k], (SDL_Color){240, 240, 240, 255}); if (g_menu == 2 && k == 1) ap_slider_draw(g_ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.crt, 0, 100); else if (g_menu == 4 && k == 0) ap_slider_draw(g_ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.volume, 0, 100); }
        }
    }
}

/* Live repaint while Windows runs its modal resize loop. */
static int SDLCALL live_resize(void *ud, SDL_Event *ev) {
    (void)ud;
    if (ev->type == SDL_WINDOWEVENT && g_ren &&
        (ev->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev->window.event == SDL_WINDOWEVENT_EXPOSED)) {
        int w, h;
        SDL_GetRendererOutputSize(g_ren, &w, &h);
        draw_scene(w, h);
        SDL_RenderPresent(g_ren);
    }
    return 1;
}

#ifdef _WIN32
/* Pixel-perfect resize lock: the client area under the menu bar keeps the
   292:240 shape of the picture, and with Integer scale on it snaps to whole
   multiples (1x, 2x, 3x ...) while dragging. */
static WNDPROC g_prev_proc;
static void snap_size(int by_width, int *w, int *h) {
    int gw = *w, gh = *h - TOP;
    if (by_width) gh = (int)((long)gw * NAT_H / NAT_W);
    else gw = (int)((long)gh * NAT_W / NAT_H);
    if (g_ui.integer) {
        int s = (gw + NAT_W / 2) / NAT_W;
        if (s < 1) s = 1;
        gw = NAT_W * s; gh = NAT_H * s;
    }
    if (gw < NAT_W || gh < NAT_H) { gw = NAT_W; gh = NAT_H; }
    *w = gw;
    *h = gh + TOP;
}

static LRESULT CALLBACK sizing_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SIZING && lp) {
        RECT *r = (RECT *)lp;
        RECT frame = {0, 0, 0, 0};
        int fw, fh, cw, ch, by_width;
        AdjustWindowRectEx(&frame, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE, (DWORD)GetWindowLongW(h, GWL_EXSTYLE));
        fw = frame.right - frame.left;
        fh = frame.bottom - frame.top;
        cw = (r->right - r->left) - fw;
        ch = (r->bottom - r->top) - fh;
        if (wp == WMSZ_LEFT || wp == WMSZ_RIGHT) by_width = 1;
        else if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) by_width = 0;
        else by_width = (long)(ch - TOP) * NAT_W <= (long)cw * NAT_H;
        snap_size(by_width, &cw, &ch);
        if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - (cw + fw);
        else r->right = r->left + cw + fw;
        if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - (ch + fh);
        else r->bottom = r->top + ch + fh;
        return TRUE;
    }
    return CallWindowProcW(g_prev_proc, h, msg, wp, lp);
}

static void hook_sizing(SDL_Window *win) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(win, &info) && info.subsystem == SDL_SYSWM_WINDOWS && info.info.win.window)
        g_prev_proc = (WNDPROC)SetWindowLongPtrW(info.info.win.window, GWLP_WNDPROC, (LONG_PTR)sizing_proc);
}
#endif

/* First launch: about half the usable screen height, whole multiples of the picture, at least 2x. */
static void default_window(int *w, int *h) {
    SDL_Rect u;
    int s = 2;
    if (SDL_GetDisplayUsableBounds(0, &u) == 0 && u.h > 0) {
        s = (u.h / 2) / NAT_H;
        if (s < 2) s = 2;
        while (s > 1 && NAT_H * s + MENU_H + 40 > u.h) s--;
    }
    *w = NAT_W * s;
    *h = NAT_H * s + MENU_H;
}

static void apply_fullscreen(SDL_Window *win, int on) {
    g_ui.fullscreen = on;
    g_fs_hide = on;
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

static void set_scale_mode(void) {
    if (g_tex) SDL_SetTextureScaleMode(g_tex, g_ui.integer ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
}

/* ------------------------------------------------------------ main entry */

/* AP_DUMP_RANGES="a-b,c-d": headless runs also dump every frame in these ranges. */
static int in_ranges(const char *r, int f) {
    int a, b, n;
    if (!r) return 0;
    while (sscanf(r, "%d-%d%n", &a, &b, &n) == 2) {
        if (f >= a && f <= b) return 1;
        r += n;
        if (*r == ',') r++; else break;
    }
    return 0;
}

int atarivec_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base) {
    atarivec_t *b = NULL;
    char err[200] = "", logp[1200], inipath[1200], nvpath[1200], line[400];
    int prefer = atarivec_app_is_set(machine_arg);
    int f;
    (void)argc; (void)argv;
    snprintf(logp, sizeof logp, "%s%s.log", exe_dir, ini_base);
    snprintf(inipath, sizeof inipath, "%s%s.ini", exe_dir, ini_base);
    snprintf(nvpath, sizeof nvpath, "%s%s.nv", exe_dir, ini_base);
    if (overlay && overlay_id) {
        /* Windows tmpfile() writes to the drive root, which is often not
           writable, so use a temporary file in the exe's folder. */
        char tp[1300];
        FILE *tmp;
        snprintf(tp, sizeof tp, "%s%s.gamebin.tmp", exe_dir, ini_base);
        tmp = fopen(tp, "w+b");
        b = atarivec_create((atarivec_machine)overlay_id);
        if (!b || !tmp) { if (tmp) fclose(tmp); if (b) atarivec_destroy(b); return 1; }
        fwrite(overlay, 1, overlay_size, tmp);
        rewind(tmp);
        if (atarivec_read_gamebin(b, tmp) != 0) { fclose(tmp); remove(tp); atarivec_destroy(b); return 1; }
        fclose(tmp);
        remove(tp);
    } else if (zip) {
        b = load_zip_any(zip, prefer, err, sizeof err);
        if (!b) { fprintf(stderr, "Atari vector board load failed: %s\n", err); return 1; }
    }
    if (!b) return 1;
    fputs(atarivec_load_log(b), stderr);
    g_kind = atarivec_kind(atarivec_machine_id(b));
    g_nat_w = atarivec_width(b); g_nat_h = atarivec_height(b);

    if (nframes > 0) {
        FILE *wav = NULL;
        unsigned long total = 0;
        static int16_t buf[8192];
        if (framedir) {
#ifdef _WIN32
            _mkdir(framedir);
#else
            mkdir(framedir, 0755);
#endif
        }
        nv_load(b, nvpath);
        if (wavpath) { wav = fopen(wavpath, "wb"); if (wav) wav_header(wav, 0); }
        for (f = 0; f < nframes; f++) {
            atarivec_controls c;
            int n;
            script_controls(script, f, &c);
            if (g_kind == ATARIVEC_STARWARS && c.btn[0]) c.btn[1] = c.btn[2] = c.btn[3] = 1;
            atarivec_set_controls(b, &c);
            atarivec_frame(b);
            n = atarivec_audio_avail(b);
            if (n > 8192) n = 8192;
            n = atarivec_audio_take(b, buf, n);
            total += (unsigned long)n;
            if (wav) fwrite(buf, 2, (size_t)n, wav);
            if (framedir) { const uint32_t *px = atarivec_render(b); (void)px; }
            if (framedir && (f % 60 == 0 || f == nframes - 1 || in_ranges(getenv("AP_DUMP_RANGES"), f))) {
                char p[600];
                snprintf(p, sizeof p, "%s/frame_%04d.ppm", framedir, f);
                write_ppm(p, atarivec_render(b), g_nat_w, g_nat_h);
            }
        }
        if (wav) { rewind(wav); wav_header(wav, total); fclose(wav); }
        printf("atarivec %s frames %d audio %lu\n", atarivec_set_name(atarivec_machine_id(b)), nframes, total);
        atarivec_destroy(b);
        return 0;
    }

    {
        SDL_Window *win;
        SDL_Renderer *ren;
        SDL_Texture *tex;
        SDL_AudioSpec want, have;
        SDL_AudioDeviceID audio;
        SDL_GameController *pads[2] = {0, 0};
        uint32_t *fb = NULL;
        int quit = 0, npad = 0, i, ww0, wh0;
        double acc = 0;
        Uint64 last = 0, stat_t;
        int stat_frames = 0;
        Uint32 wflags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
        char title[200];
        (void)fb;
        g_board = b;
        ini_read(inipath, &g_ui);
        setup_controls(g_kind);
        ap_controls_load(&g_ctl, inipath);
        nv_load(b, nvpath);
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
            fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            atarivec_destroy(b);
            return 1;
        }
        snprintf(title, sizeof title, "%s - ArcadePort", atarivec_title(atarivec_machine_id(b)));
        ww0 = g_ui.win_w; wh0 = g_ui.win_h;
        if (g_ui.fullscreen) { wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP; g_fs_hide = 1; }
        if (ww0 < NAT_W || wh0 < NAT_H + MENU_H || ww0 > 16384 || wh0 > 16384 ||
            labs((long)ww0 * NAT_H - (long)(wh0 - MENU_H) * NAT_W) > 2L * NAT_H)
            default_window(&ww0, &wh0);
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww0, wh0, wflags);
        if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); atarivec_destroy(b); SDL_Quit(); return 1; }
        SDL_SetWindowMinimumSize(win, NAT_W, NAT_H + MENU_H);
#ifdef _WIN32
        hook_sizing(win);
#endif
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (g_ui.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); SDL_DestroyWindow(win); atarivec_destroy(b); SDL_Quit(); return 1; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, g_nat_w, g_nat_h);
        g_ren = ren; g_tex = tex;
        set_scale_mode();
        SDL_AddEventWatch(live_resize, NULL);
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
        memset(&want, 0, sizeof want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024; want.callback = audio_cb;
        audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio) SDL_PauseAudioDevice(audio, 0);
        for (i = 0; i < SDL_NumJoysticks() && npad < 2; i++)
            if (SDL_IsGameController(i)) pads[npad++] = SDL_GameControllerOpen(i);
        snprintf(line, sizeof line, "Atari vector board %s started: %d Hz mono audio, %s", atarivec_set_name(atarivec_machine_id(b)),
                 audio ? have.freq : 0, SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no audio");
        logline(logp, line);
        stat_t = SDL_GetPerformanceCounter();
        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            atarivec_controls c;
            int ww, wh, cl, cr, cu, cd, new_frame = 0;
            double cax, cay;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) quit = 1;
                if (ev.type == SDL_CONTROLLERDEVICEADDED && npad < 2 && SDL_IsGameController(ev.cdevice.which)) {
                    SDL_GameController *gc = SDL_GameControllerOpen(ev.cdevice.which);
                    if (gc) pads[npad++] = gc;
                }
                if (ev.type == SDL_DROPFILE && ev.drop.file) {
#ifdef _WIN32
                    if (!overlay && ap_runtime_open_dropped(ev.drop.file)) quit = 1;
                    else snprintf(g_status, sizeof g_status, "This zip has no supported game");
#else
                    snprintf(g_status, sizeof g_status, "Drop zips on arcadeport.exe or use the Builder");
#endif
                    SDL_free(ev.drop.file);
                }
                if (ev.type == SDL_MOUSEBUTTONDOWN && g_kind != ATARIVEC_ASTEROIDS && !g_mouse_grab && !g_menu && (g_fs_hide || ev.button.y >= MENU_H)) {
                    SDL_SetRelativeMouseMode(SDL_TRUE); g_mouse_grab = 1;
                    snprintf(g_status, sizeof g_status, "Mouse captured - Esc releases it");
                }
                if (ev.type == SDL_MOUSEMOTION && g_mouse_grab) { g_mouse_dx += ev.motion.xrel; g_mouse_dy += ev.motion.yrel; }
                if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && g_mouse_grab) { SDL_SetRelativeMouseMode(SDL_FALSE); g_mouse_grab = 0; }
                if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT && !g_fs_hide && !g_mouse_grab) {
                    int x = ev.button.x, y = ev.button.y, cur_w, cur_h, bx;
                    char items[6][40];
                    SDL_GetWindowSize(win, &cur_w, &cur_h);
                    if (y < MENU_H) {
                        int slot = x >= 8 ? (x - 8) / MENU_SLOT : -1;
                        g_menu = (slot >= 0 && slot < 4) ? slot + 1 : 0;
                        g_status[0] = 0;
                    } else if (g_menu) {
                        int n = menu_items(g_menu, items), keep_menu = 0;
                        bx = box_x(g_menu, cur_w);
                        if (x >= bx && x < bx + MENU_BOX_W && y < MENU_H + 8 + 16 * n) {
                            int item = (y - MENU_H - 4) / 16;
                            if (item < 0) item = 0;
                            if (g_menu == 1) {
                                if (item == 0) { atarivec_reset(b); g_paused = 0; nv_sync(b, nvpath); }
                                else if (item == 1) g_paused = !g_paused;
                                else if (item == 2) quit = 1;
                            } else if (g_menu == 2) {
                                if (item == 0) {
                                    g_ui.integer = !g_ui.integer;
                                    set_scale_mode();
                                } else if (item == 1) { ap_slider_begin(&g_slider, &g_ui.crt, 0, 100, 5, bx, MENU_BOX_W, x); keep_menu = 1; }
                                else if (item == 2) apply_fullscreen(win, !g_ui.fullscreen);
                                else if (item == 3) g_ui.show_fps = !g_ui.show_fps;
                            } else if (g_menu == 3) {
                                if (item == 0) {
#ifdef _WIN32
                                    if (ap_controls_dialog(win, &g_ctl)) snprintf(g_status, sizeof g_status, "Controls saved");
#else
                                    snprintf(g_status, sizeof g_status, "Controls dialog is Windows only");
#endif
                                } else if (item == 1) {
                                    ap_controls_reset(&g_ctl, -1);
                                    snprintf(g_status, sizeof g_status, "Default controls restored");
                                }
                            } else if (g_menu == 4) {
                                if (item == 0) { ap_slider_begin(&g_slider, &g_ui.volume, 0, 100, 5, bx, MENU_BOX_W, x); keep_menu = 1; }
                                else if (item == 1) g_ui.mute = !g_ui.mute;
                            }
                            ini_write(inipath);
                        }
                        if (!keep_menu) g_menu = 0;
                    }
                }
                if (ev.type == SDL_MOUSEMOTION && g_slider.active) ap_slider_motion(&g_slider, ev.motion.x);
                if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && ap_slider_end(&g_slider)) { ini_write(inipath); }
                if (ev.type == SDL_KEYDOWN && g_menu) {
                    SDL_Scancode ssc = ev.key.keysym.scancode;
                    if (g_menu == 2 && ap_slider_key(ssc, &g_ui.crt, 0, 100, 5)) { ini_write(inipath); }
                    else if (g_menu == 4 && ap_slider_key(ssc, &g_ui.volume, 0, 100, 5)) { ini_write(inipath); }
                }
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    SDL_Scancode sc = ev.key.keysym.scancode;
                    if (sc == SDL_SCANCODE_ESCAPE) { if (g_mouse_grab) { SDL_SetRelativeMouseMode(SDL_FALSE); g_mouse_grab = 0; } else if (g_menu) g_menu = 0; else if (g_ui.fullscreen) { apply_fullscreen(win, 0); ini_write(inipath); } else quit = 1; }
                    if (sc == SDL_SCANCODE_F11) g_ui.show_fps = !g_ui.show_fps;
                    if (sc == SDL_SCANCODE_P) g_paused = !g_paused;
                    if (sc == SDL_SCANCODE_F5) atarivec_reset(b);
                    if (sc == SDL_SCANCODE_F6) g_ui.crt = (g_ui.crt + 25) % 125;
                    if (sc == SDL_SCANCODE_M) g_ui.mute = !g_ui.mute;
                    if (sc == SDL_SCANCODE_RETURN && (SDL_GetModState() & KMOD_ALT)) {
                        apply_fullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP));
                        ini_write(inipath);
                    }
                }
            }
            keys = SDL_GetKeyboardState(NULL);
            read_controls(keys, pads, npad, &c, &cl, &cr, &cu, &cd, &cax, &cay);
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double freq = (double)SDL_GetPerformanceFrequency();
                int ran = 0;
                if (!last) last = now;
                acc += (double)(now - last) / freq * atarivec_fps(b);
                last = now;
                if (acc > 4.0) acc = 4.0;
                if (!g_paused) {
                    while (acc >= 1.0 && ran < 3) { atarivec_controls cc = c; step_analog(&cc, cl, cr, cu, cd, cax, cay); atarivec_set_controls(b, &cc); atarivec_frame(b); acc -= 1.0; ran++; }
                } else acc = 0;
                stat_frames += ran;
                new_frame = ran;
            }
            if (audio && atarivec_audio_avail(b) > 44100 / 5) {
                SDL_LockAudioDevice(audio);
                atarivec_audio_drop(b, 44100 / 10);
                SDL_UnlockAudioDevice(audio);
            }
            if (new_frame || atarivec_frames_run(b) < 2) {
                void *pix; int pitch;
                if (SDL_LockTexture(tex, NULL, &pix, &pitch) == 0) {
                    const uint32_t *src = atarivec_render(b);
                    int y;
                    for (y = 0; y < g_nat_h; y++) memcpy((uint8_t *)pix + (size_t)y * (size_t)pitch, src + y * g_nat_w, (size_t)g_nat_w * 4);
                    SDL_UnlockTexture(tex);
                }
            }
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double secs = (double)(now - stat_t) / (double)SDL_GetPerformanceFrequency();
                if (secs >= 1.0) {
                    snprintf(g_fps_text, sizeof g_fps_text, "FPS %.1f", stat_frames / secs);
                    if (g_under) { snprintf(line, sizeof line, "audio underruns in the last second: %d", g_under); logline(logp, line); g_under = 0; }
                    stat_frames = 0;
                    stat_t = now;
                    nv_sync(b, nvpath);
                }
            }
            SDL_GetRendererOutputSize(ren, &ww, &wh);
            draw_scene(ww, wh);
            SDL_RenderPresent(ren);
            if (!g_ui.vsync) SDL_Delay(1);
        }
        SDL_DelEventWatch(live_resize, NULL);
        if (audio) SDL_CloseAudioDevice(audio);
        nv_sync(b, nvpath);
        {
            Uint32 fl = SDL_GetWindowFlags(win);
            if (!(fl & (SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
                SDL_GetWindowSize(win, &g_ui.win_w, &g_ui.win_h);
            ini_write(inipath);
        }
        for (i = 0; i < npad; i++) if (pads[i]) SDL_GameControllerClose(pads[i]);
        g_board = NULL; g_ren = NULL; g_tex = NULL;
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
    }
    atarivec_destroy(b);
    SDL_Quit();
    return 0;
}

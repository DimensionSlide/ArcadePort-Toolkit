/* Williams Gen-1 board path of the ArcadePort runtime (Phase 12): Defender,
   Joust and Robotron: 2084 (MC6809E + MC6808 sound CPU, PIAs, blitter, DAC).
   Called from arcadeport.c when the embedded game image, --machine name or
   dropped zip is a Williams set. Landscape 292x240 picture, drawn menu bar
   (Game / Video / Input / Audio), integer or aspect scaling, optional CRT
   scanlines, Alt+Enter fullscreen, mono 44.1 kHz audio from the sound
   board's DAC, battery-backed CMOS in a .nv file and .ini settings beside
   the exe. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/williams.h"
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

int williams_app_is_set(const char *name);
int williams_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base);

int williams_app_is_set(const char *name) {
    if (!name || !name[0]) return 0;
    return williams_machine_by_set(name);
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
static williams_t *load_zip_any(const char *zip, int prefer, char *err, size_t errlen) {
    size_t zn = 0;
    uint8_t *data = slurp(zip, &zn);
    int ids[32], nv, i, order[40], no = 0, k;
    char stem[64] = "";
    const char *b1, *b2, *bn;
    williams_t *b = NULL;
    if (!data) { snprintf(err, errlen, "could not read %s", zip); return NULL; }
    nv = williams_zip_variants(data, zn, ids, 32);
    if (prefer) {
        b = williams_create((williams_machine)prefer);
        if (b && williams_load_zip_mem(b, data, zn, err, errlen) != 0) { williams_destroy(b); b = NULL; }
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
    for (i = 0; i < nv; i++) if (strcmp(stem, williams_set_name(ids[i])) == 0) order[no++] = ids[i];
    {
        static const char *const pref[3] = {"robotron", "joust", "defender"};
        int pk;
        for (pk = 0; pk < 3; pk++)
            for (i = 0; i < nv; i++) if (strcmp(williams_set_name(ids[i]), pref[pk]) == 0) order[no++] = ids[i];
    }
    for (i = 0; i < nv; i++) order[no++] = ids[i];
    for (i = 0; i < no; i++) {
        b = williams_create((williams_machine)order[i]);
        if (!b) continue;
        if (williams_load_zip_mem(b, data, zn, err, errlen) == 0 && !strstr(williams_load_log(b), "MISMATCH")) { free(data); return b; }
        williams_destroy(b);
    }
    free(data);
    if (!err[0]) snprintf(err, errlen, "no supported Williams (Defender / Joust / Robotron) set in this zip");
    return NULL;
}

static int write_ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", WILLIAMS_W, WILLIAMS_H);
    for (i = 0; i < WILLIAMS_W * WILLIAMS_H; i++) {
        fputc((int)(px[i] >> 16) & 255, f); fputc((int)(px[i] >> 8) & 255, f); fputc((int)px[i] & 255, f);
    }
    fclose(f);
    return 0;
}

/* Headless script: "from-to:name,..." with names coin1 coin2 start1 start2
   up1 down1 left1 right1 fire1 and the same with 2; Defender: reverse1 (=left1)
   thrust1 (=right1) fire1 bomb1 hyper1; Joust: left/right and flap1/flap2;
   Robotron: up/down/left/right1 move, fireup1 firedown1 fireleft1 fireright1.
   The last character of the name is the player number. */
static void script_controls(const char *script, int frame, williams_controls *c) {
    const char *p = script;
    memset(c, 0, sizeof *c);
    if (!script) return;
    while (*p) {
        int from = atoi(p), to, k;
        const char *nm;
        while (*p && *p != '-' && *p != ':') p++;
        to = from;
        if (*p == '-') { p++; to = (*p >= '0' && *p <= '9') ? atoi(p) : 0x7fffffff; while (*p >= '0' && *p <= '9') p++; }
        if (*p != ':') break;
        nm = ++p;
        while (*p && *p != ',') p++;
        k = p[-1] - '1';
        if (k >= 0 && k < 2 && frame >= from && frame <= to) {
            if (!strncmp(nm, "coin", 4)) c->coin[k] = 1;
            else if (!strncmp(nm, "start", 5)) c->start[k] = 1;
            else if (!strncmp(nm, "advance", 7)) c->advance = 1;
            else if (!strncmp(nm, "fireup", 6)) c->btn[k][0] = 1;
            else if (!strncmp(nm, "firedown", 8)) c->btn[k][1] = 1;
            else if (!strncmp(nm, "fireleft", 8)) c->btn[k][2] = 1;
            else if (!strncmp(nm, "fireright", 9)) c->btn[k][3] = 1;
            else if (!strncmp(nm, "up", 2)) c->up[k] = 1;
            else if (!strncmp(nm, "down", 4)) c->down[k] = 1;
            else if (!strncmp(nm, "left", 4) || !strncmp(nm, "reverse", 7)) c->left[k] = 1;
            else if (!strncmp(nm, "right", 5) || !strncmp(nm, "thrust", 6)) c->right[k] = 1;
            else if (!strncmp(nm, "fire", 4) || !strncmp(nm, "flap", 4)) c->btn[k][0] = 1;
            else if (!strncmp(nm, "bomb", 4)) c->btn[k][1] = 1;
            else if (!strncmp(nm, "hyper", 5)) c->btn[k][2] = 1;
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
   the exe. A missing or wrong-sized file is replaced by the game's own factory
   settings (williams_prime_cmos). */
static uint8_t g_nv_saved[0x400];
static size_t g_nv_n;

static void nv_sync(const williams_t *b, const char *path);

static void nv_load(williams_t *b, const char *path) {
    FILE *f = fopen(path, "rb");
    uint8_t d[0x400];
    size_t n = williams_nvram_size(b), got = 0;
    if (f) { got = n <= sizeof d ? fread(d, 1, sizeof d, f) : 0; fclose(f); }
    if (got != n || williams_set_nvram(b, d, n) != 0) {
        williams_prime_cmos(b);
    } else {
        williams_reset(b);
    }
    g_nv_n = n;
    if (got != n) {
        /* first launch (or a damaged file): store the fresh factory CMOS right away */
        memset(g_nv_saved, 0x55, n);
        nv_sync(b, path);
    } else memcpy(g_nv_saved, williams_nvram(b), n);
}

static void nv_sync(const williams_t *b, const char *path) {
    FILE *f;
    if (!g_nv_n || memcmp(g_nv_saved, williams_nvram(b), g_nv_n) == 0) return;
    f = fopen(path, "wb");
    if (!f) return;
    fwrite(williams_nvram(b), 1, g_nv_n, f);
    fclose(f);
    memcpy(g_nv_saved, williams_nvram(b), g_nv_n);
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
static williams_t *g_board;
/* Phase 20: skip the Williams boot RAM test (colour noise) and "INITIAL TESTS
   INDICATE" screens. Interactive mode only. The noise fills most of the screen;
   once it has been seen and has gone, the text checks run for a bounded time and
   then the attract mode begins. Frames run silently at full speed. */
static void williams_skip_boot_post(williams_t *b) {
    int f, seen_noise = 0, after = 0;
    for (f = 0; f < 1500; f++) {
        const uint32_t *px;
        int i, lit = 0, n = 0;
        williams_frame(b);
        williams_audio_drop(b, williams_audio_avail(b));
        px = williams_pixels(b);
        for (i = 0; i < WILLIAMS_W * WILLIAMS_H; i += 2) {
            uint32_t p = px[i];
            n++;
            if ((((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255)) >= 48) lit++;
        }
        if (lit * 2 >= n) seen_noise = 1;
        else if (seen_noise) {
            after++;
            if (after >= 420) break;
        }
        if (!seen_noise && f > 240) break;
    }
}

static int g_kind;
static int g_paused, g_menu, g_fs_hide;
static char g_status[120];
static char g_fps_text[40];

#define MENU_H 22
#define MENU_SLOT 64
#define MENU_BOX_W 176
#define NAT_W WILLIAMS_W
#define NAT_H WILLIAMS_H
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

/* Defender: Up Down Reverse Thrust Fire Smart Bomb Hyperspace Coin 1P/2P Start
   (one player's controls, the 2-player game alternates turns). Joust: Left
   Right Flap Coin Start for each of the two players. Robotron: twin stick,
   Move Up/Down/Left/Right and Fire Up/Down/Left/Right, Coin, 1P/2P Start. */
typedef struct bind_s { int act; const char *label, *ini; int key[2], pad[2]; } bind_s;
#define PB(b) AP_PAD_BTN(SDL_CONTROLLER_BUTTON_##b)
static const bind_s k_defender[] = {
    {AP_UP, "Up", "up", {SDL_SCANCODE_UP, 0}, {PB(DPAD_UP), 0}},
    {AP_DOWN, "Down", "down", {SDL_SCANCODE_DOWN, 0}, {PB(DPAD_DOWN), 0}},
    {AP_LEFT, "Reverse", "reverse", {SDL_SCANCODE_LEFT, 0}, {PB(X), 0}},
    {AP_RIGHT, "Thrust", "thrust", {SDL_SCANCODE_RIGHT, 0}, {PB(B), 0}},
    {AP_B1, "Fire", "fire", {SDL_SCANCODE_LCTRL, 0}, {PB(A), 0}},
    {AP_B2, "Smart Bomb", "smartbomb", {SDL_SCANCODE_SPACE, 0}, {PB(Y), 0}},
    {AP_B3, "Hyperspace", "hyperspace", {SDL_SCANCODE_Z, 0}, {PB(LEFTSHOULDER), 0}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, 0}, {PB(BACK), 0}},
    {AP_START, "1P Start", "start", {SDL_SCANCODE_1, 0}, {PB(START), 0}},
    {AP_START2, "2P Start", "start2", {SDL_SCANCODE_2, 0}, {PB(RIGHTSHOULDER), 0}}};
static const bind_s k_joust[] = {
    {AP_LEFT, "Left", "left", {SDL_SCANCODE_LEFT, SDL_SCANCODE_A}, {PB(DPAD_LEFT), PB(DPAD_LEFT)}},
    {AP_RIGHT, "Right", "right", {SDL_SCANCODE_RIGHT, SDL_SCANCODE_D}, {PB(DPAD_RIGHT), PB(DPAD_RIGHT)}},
    {AP_B1, "Flap", "flap", {SDL_SCANCODE_LCTRL, SDL_SCANCODE_W}, {PB(A), PB(A)}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, SDL_SCANCODE_6}, {PB(BACK), PB(BACK)}},
    {AP_START, "Start", "start", {SDL_SCANCODE_1, SDL_SCANCODE_2}, {PB(START), PB(START)}}};
static const bind_s k_robotron[] = {
    {AP_UP, "Move Up", "up", {SDL_SCANCODE_W, 0}, {PB(DPAD_UP), 0}},
    {AP_DOWN, "Move Down", "down", {SDL_SCANCODE_S, 0}, {PB(DPAD_DOWN), 0}},
    {AP_LEFT, "Move Left", "left", {SDL_SCANCODE_A, 0}, {PB(DPAD_LEFT), 0}},
    {AP_RIGHT, "Move Right", "right", {SDL_SCANCODE_D, 0}, {PB(DPAD_RIGHT), 0}},
    {AP_B1, "Fire Up", "fireup", {SDL_SCANCODE_I, 0}, {PB(Y), 0}},
    {AP_B2, "Fire Down", "firedown", {SDL_SCANCODE_K, 0}, {PB(A), 0}},
    {AP_B3, "Fire Left", "fireleft", {SDL_SCANCODE_J, 0}, {PB(X), 0}},
    {AP_B4, "Fire Right", "fireright", {SDL_SCANCODE_L, 0}, {PB(B), 0}},
    {AP_COIN, "Coin", "coin", {SDL_SCANCODE_5, 0}, {PB(BACK), 0}},
    {AP_START, "1P Start", "start", {SDL_SCANCODE_1, 0}, {PB(START), 0}},
    {AP_START2, "2P Start", "start2", {SDL_SCANCODE_2, 0}, {PB(RIGHTSHOULDER), 0}}};

static void setup_controls(int kind) {
    const bind_s *t = kind == WILLIAMS_DEFENDER ? k_defender : kind == WILLIAMS_JOUST ? k_joust : k_robotron;
    int n = kind == WILLIAMS_DEFENDER ? (int)(sizeof k_defender / sizeof *k_defender)
          : kind == WILLIAMS_JOUST ? (int)(sizeof k_joust / sizeof *k_joust) : (int)(sizeof k_robotron / sizeof *k_robotron);
    int np = kind == WILLIAMS_JOUST ? 2 : 1, i, p;
    ap_controls_init(&g_ctl, np);
    for (i = 0; i < n; i++) {
        ap_controls_action(&g_ctl, t[i].act, t[i].label, t[i].ini);
        for (p = 0; p < np; p++) { g_ctl.def_key[p][t[i].act] = t[i].key[p]; g_ctl.def_pad[p][t[i].act] = t[i].pad[p]; }
    }
    ap_controls_reset(&g_ctl, -1);
}

static int kdown(const Uint8 *keys, int sc) { return keys[sc] != 0; }

static void read_controls(const Uint8 *keys, SDL_GameController **pads, int npad, williams_controls *c) {
    int i;
    memset(c, 0, sizeof *c);
    if (g_kind == WILLIAMS_JOUST) {
        for (i = 0; i < 2; i++) {
            SDL_GameController *p = i < npad ? pads[i] : NULL;
            c->left[i] = ap_key_down(&g_ctl, keys, i, AP_LEFT) || ap_pad_down(&g_ctl, p, i, AP_LEFT);
            c->right[i] = ap_key_down(&g_ctl, keys, i, AP_RIGHT) || ap_pad_down(&g_ctl, p, i, AP_RIGHT);
            c->btn[i][0] = ap_key_down(&g_ctl, keys, i, AP_B1) || ap_pad_down(&g_ctl, p, i, AP_B1);
            c->coin[i] = ap_key_down(&g_ctl, keys, i, AP_COIN) || ap_pad_down(&g_ctl, p, i, AP_COIN);
            c->start[i] = ap_key_down(&g_ctl, keys, i, AP_START) || ap_pad_down(&g_ctl, p, i, AP_START);
            if (p) {
                int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
                c->left[i] |= ax < -12000; c->right[i] |= ax > 12000;
            }
        }
        return;
    }
    {
        SDL_GameController *p = npad > 0 ? pads[0] : NULL;
        c->up[0] = ap_key_down(&g_ctl, keys, 0, AP_UP) || ap_pad_down(&g_ctl, p, 0, AP_UP);
        c->down[0] = ap_key_down(&g_ctl, keys, 0, AP_DOWN) || ap_pad_down(&g_ctl, p, 0, AP_DOWN);
        c->left[0] = ap_key_down(&g_ctl, keys, 0, AP_LEFT) || ap_pad_down(&g_ctl, p, 0, AP_LEFT);
        c->right[0] = ap_key_down(&g_ctl, keys, 0, AP_RIGHT) || ap_pad_down(&g_ctl, p, 0, AP_RIGHT);
        for (i = 0; i < 4; i++) c->btn[0][i] = ap_key_down(&g_ctl, keys, 0, AP_B1 + i) || ap_pad_down(&g_ctl, p, 0, AP_B1 + i);
        c->coin[0] = ap_key_down(&g_ctl, keys, 0, AP_COIN) || ap_pad_down(&g_ctl, p, 0, AP_COIN);
        c->start[0] = ap_key_down(&g_ctl, keys, 0, AP_START) || ap_pad_down(&g_ctl, p, 0, AP_START);
        c->start[1] = ap_key_down(&g_ctl, keys, 0, AP_START2) || ap_pad_down(&g_ctl, p, 0, AP_START2);
        if (g_kind == WILLIAMS_ROBOTRON) {
            /* twin stick extras: arrows also move, numpad / Z X also fire, right stick fires */
            c->up[0] |= kdown(keys, SDL_SCANCODE_UP);
            c->down[0] |= kdown(keys, SDL_SCANCODE_DOWN);
            c->left[0] |= kdown(keys, SDL_SCANCODE_LEFT);
            c->right[0] |= kdown(keys, SDL_SCANCODE_RIGHT);
            c->btn[0][0] |= kdown(keys, SDL_SCANCODE_KP_8);
            c->btn[0][1] |= kdown(keys, SDL_SCANCODE_KP_2) || kdown(keys, SDL_SCANCODE_KP_5);
            c->btn[0][2] |= kdown(keys, SDL_SCANCODE_KP_4) || kdown(keys, SDL_SCANCODE_Z);
            c->btn[0][3] |= kdown(keys, SDL_SCANCODE_KP_6) || kdown(keys, SDL_SCANCODE_X);
            if (p) {
                int rx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTX);
                int ry = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_RIGHTY);
                c->btn[0][0] |= ry < -12000; c->btn[0][1] |= ry > 12000;
                c->btn[0][2] |= rx < -12000; c->btn[0][3] |= rx > 12000;
            }
        }
        if (p && g_kind != WILLIAMS_DEFENDER) {
            int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
            int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
            c->left[0] |= ax < -12000; c->right[0] |= ax > 12000;
            c->up[0] |= ay < -12000; c->down[0] |= ay > 12000;
        } else if (p) {
            int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
            c->up[0] |= ay < -12000; c->down[0] |= ay > 12000;
        }
    }
}

/* ------------------------------------------------------------ audio */

static volatile int g_under;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 2, i, got;
    (void)ud;
    if (!g_board || g_ui.mute || g_paused) { memset(stream, 0, (size_t)len); return; }
    if (williams_audio_avail(g_board) < n) g_under++;
    got = williams_audio_take(g_board, dst, n);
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
    int y, lh = dst->h / (NAT_H * 3);
    if (lh < 1) lh = 1;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(g_ui.crt * 160 / 100));
    for (y = 0; y < NAT_H; y++) {
        SDL_Rect l;
        l.x = dst->x; l.w = dst->w;
        l.y = dst->y + (int)((long)(y + 1) * dst->h / NAT_H) - lh; l.h = lh;
        SDL_RenderFillRect(r, &l);
    }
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

int williams_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base) {
    williams_t *b = NULL;
    char err[200] = "", logp[1200], inipath[1200], nvpath[1200], line[400];
    int prefer = williams_app_is_set(machine_arg);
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
        b = williams_create((williams_machine)overlay_id);
        if (!b || !tmp) { if (tmp) fclose(tmp); if (b) williams_destroy(b); return 1; }
        fwrite(overlay, 1, overlay_size, tmp);
        rewind(tmp);
        if (williams_read_gamebin(b, tmp) != 0) { fclose(tmp); remove(tp); williams_destroy(b); return 1; }
        fclose(tmp);
        remove(tp);
    } else if (zip) {
        b = load_zip_any(zip, prefer, err, sizeof err);
        if (!b) { fprintf(stderr, "Williams board load failed: %s\n", err); return 1; }
    }
    if (!b) return 1;
    fputs(williams_load_log(b), stderr);
    g_kind = williams_kind(williams_machine_id(b));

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
        williams_prime_cmos(b);
        if (wavpath) { wav = fopen(wavpath, "wb"); if (wav) wav_header(wav, 0); }
        for (f = 0; f < nframes; f++) {
            williams_controls c;
            int n;
            script_controls(script, f, &c);
            williams_set_controls(b, &c);
            williams_frame(b);
            n = williams_audio_avail(b);
            if (n > 8192) n = 8192;
            n = williams_audio_take(b, buf, n);
            total += (unsigned long)n;
            if (wav) fwrite(buf, 2, (size_t)n, wav);
            if (framedir && (f % 60 == 0 || f == nframes - 1)) {
                char p[600];
                snprintf(p, sizeof p, "%s/frame_%04d.ppm", framedir, f);
                write_ppm(p, williams_pixels(b));
            }
        }
        if (wav) { rewind(wav); wav_header(wav, total); fclose(wav); }
        printf("williams %s frames %d audio %lu\n", williams_set_name(williams_machine_id(b)), nframes, total);
        williams_destroy(b);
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
        williams_skip_boot_post(b);
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
            fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            williams_destroy(b);
            return 1;
        }
        snprintf(title, sizeof title, "%s - ArcadePort", williams_title(williams_machine_id(b)));
        ww0 = g_ui.win_w; wh0 = g_ui.win_h;
        if (g_ui.fullscreen) { wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP; g_fs_hide = 1; }
        if (ww0 < NAT_W || wh0 < NAT_H + MENU_H || ww0 > 16384 || wh0 > 16384 ||
            labs((long)ww0 * NAT_H - (long)(wh0 - MENU_H) * NAT_W) > 2L * NAT_H)
            default_window(&ww0, &wh0);
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww0, wh0, wflags);
        if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); williams_destroy(b); SDL_Quit(); return 1; }
        SDL_SetWindowMinimumSize(win, NAT_W, NAT_H + MENU_H);
#ifdef _WIN32
        hook_sizing(win);
#endif
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (g_ui.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); SDL_DestroyWindow(win); williams_destroy(b); SDL_Quit(); return 1; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WILLIAMS_W, WILLIAMS_H);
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
        snprintf(line, sizeof line, "Williams board %s started: %d Hz mono audio, %s", williams_set_name(williams_machine_id(b)),
                 audio ? have.freq : 0, SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no audio");
        logline(logp, line);
        stat_t = SDL_GetPerformanceCounter();
        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            williams_controls c;
            int ww, wh;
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
                if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT && !g_fs_hide) {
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
                                if (item == 0) { williams_reset(b); g_paused = 0; nv_sync(b, nvpath); }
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
                    if (sc == SDL_SCANCODE_ESCAPE) { if (g_menu) g_menu = 0; else if (g_ui.fullscreen) { apply_fullscreen(win, 0); ini_write(inipath); } else quit = 1; }
                    if (sc == SDL_SCANCODE_F11) g_ui.show_fps = !g_ui.show_fps;
                    if (sc == SDL_SCANCODE_P) g_paused = !g_paused;
                    if (sc == SDL_SCANCODE_F5) williams_reset(b);
                    if (sc == SDL_SCANCODE_F6) g_ui.crt = (g_ui.crt + 25) % 125;
                    if (sc == SDL_SCANCODE_M) g_ui.mute = !g_ui.mute;
                    if (sc == SDL_SCANCODE_RETURN && (SDL_GetModState() & KMOD_ALT)) {
                        apply_fullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP));
                        ini_write(inipath);
                    }
                }
            }
            keys = SDL_GetKeyboardState(NULL);
            read_controls(keys, pads, npad, &c);
            williams_set_controls(b, &c);
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double freq = (double)SDL_GetPerformanceFrequency();
                int ran = 0;
                if (!last) last = now;
                acc += (double)(now - last) / freq * WILLIAMS_FPS;
                last = now;
                if (acc > 4.0) acc = 4.0;
                if (!g_paused) {
                    while (acc >= 1.0 && ran < 3) { williams_frame(b); acc -= 1.0; ran++; }
                } else acc = 0;
                stat_frames += ran;
            }
            if (audio && williams_audio_avail(b) > 44100 / 5) {
                SDL_LockAudioDevice(audio);
                williams_audio_drop(b, 44100 / 10);
                SDL_UnlockAudioDevice(audio);
            }
            if (!g_paused || williams_frames_run(b) < 2) {
                void *pix; int pitch;
                if (SDL_LockTexture(tex, NULL, &pix, &pitch) == 0) {
                    const uint32_t *src = williams_pixels(b);
                    int y;
                    for (y = 0; y < WILLIAMS_H; y++) memcpy((uint8_t *)pix + (size_t)y * (size_t)pitch, src + y * WILLIAMS_W, WILLIAMS_W * 4);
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
    williams_destroy(b);
    SDL_Quit();
    return 0;
}

/* Midway T-Unit board path of the ArcadePort runtime (Phase 16): Mortal Kombat
   (revisions 1.0 to 5.0, including Y-Unit rev 1.0/2.0/3.0 and T-Unit rev 4.0/5.0).
   Called from arcadeport.c when the embedded game image, --machine name or dropped
   zip is a Midway T-Unit set. Landscape 400x254 picture shown at 4:3 (400x300),
   drawn menu bar (Game / Video / Input / Audio), integer or aspect scaling, optional
   CRT scanlines, Alt+Enter fullscreen, mono 44.1 kHz audio (YM2151 + OKI6295 + DAC),
   6-button P1/P2 controls with gamepad support, and .nv CMOS + .ini settings beside
   the exe. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/midtunit.h"
#include "controls_ui.h"
#include "slider_ui.h"
static ap_slider_drag g_slider;
#include "midtunit_run.h"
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

int midtunit_app_is_set(const char *name) {
    if (!name || !name[0]) return 0;
    return midtunit_machine_by_set(name);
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

/* Without --machine: the set named like the zip (mkr4.zip -> mkr4), otherwise mk,
   then the first complete set. */
static midtunit_t *load_zip_any(const char *zip, int prefer, char *err, size_t errlen) {
    size_t zn = 0;
    uint8_t *data = slurp(zip, &zn);
    int ids[32], nv, i, order[40], no = 0, k;
    char stem[64] = "";
    const char *b1, *b2, *bn;
    midtunit_t *b = NULL;
    if (!data) { snprintf(err, errlen, "could not read %s", zip); return NULL; }
    nv = midtunit_zip_variants(data, zn, ids, 32);
    if (prefer) {
        b = midtunit_create((midtunit_machine)prefer);
        if (b && midtunit_load_zip_mem(b, data, zn, err, errlen) != 0) { midtunit_destroy(b); b = NULL; }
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
    for (i = 0; i < nv; i++)
        if (strcmp(stem, midtunit_set_name(ids[i])) == 0) order[no++] = ids[i];
    for (i = 0; i < nv; i++)
        if (strcmp(midtunit_set_name(ids[i]), "mk") == 0 || strcmp(midtunit_set_name(ids[i]), "nbajam") == 0 || strcmp(midtunit_set_name(ids[i]), "mk2") == 0) order[no++] = ids[i];
    for (i = 0; i < nv; i++) order[no++] = ids[i];
    for (i = 0; i < no; i++) {
        b = midtunit_create((midtunit_machine)order[i]);
        if (!b) continue;
        if (midtunit_load_zip_mem(b, data, zn, err, errlen) == 0 && !strstr(midtunit_load_log(b), "MISMATCH")) {
            free(data);
            return b;
        }
        midtunit_destroy(b);
    }
    free(data);
    if (!err[0]) snprintf(err, errlen, "no supported Midway T-Unit set in this zip");
    return NULL;
}

static int write_ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", MIDTUNIT_W, MIDTUNIT_H);
    for (i = 0; i < MIDTUNIT_W * MIDTUNIT_H; i++) {
        fputc((int)(px[i] >> 16) & 255, f);
        fputc((int)(px[i] >> 8) & 255, f);
        fputc((int)px[i] & 255, f);
    }
    fclose(f);
    return 0;
}

/* Headless script: "from-to:name,..." with names coin1 coin2 start1 start2
   up1 down1 left1 right1 hp1 bl1 hk1 lp1 lk1 b61 (or b11..b61) and the same with 2. */
static void script_controls(const char *script, int frame, midtunit_controls *c) {
    const char *p = script;
    memset(c, 0, sizeof *c);
    if (!script) return;
    while (*p) {
        int from = atoi(p), to, k;
        const char *nm;
        while (*p && *p != '-' && *p != ':') p++;
        to = from;
        if (*p == '-') {
            p++;
            to = (*p >= '0' && *p <= '9') ? atoi(p) : 0x7fffffff;
            while (*p >= '0' && *p <= '9') p++;
        }
        if (*p != ':') break;
        nm = ++p;
        while (*p && *p != ',') p++;
        k = p[-1] - '1';
        if (k >= 0 && k < 4 && frame >= from && frame <= to) {
            if (!strncmp(nm, "coin", 4)) c->coin[k] = 1;
            else if (!strncmp(nm, "start", 5)) c->start[k] = 1;
            else if (!strncmp(nm, "up", 2)) c->up[k] = 1;
            else if (!strncmp(nm, "down", 4)) c->down[k] = 1;
            else if (!strncmp(nm, "left", 4)) c->left[k] = 1;
            else if (!strncmp(nm, "right", 5)) c->right[k] = 1;
            else if (!strncmp(nm, "hp", 2) || !strncmp(nm, "sh", 2) || !strncmp(nm, "b1", 2)) c->btn[k][0] = 1;
            else if (!strncmp(nm, "bl", 2) || !strncmp(nm, "pa", 2) || !strncmp(nm, "b2", 2)) c->btn[k][1] = 1;
            else if (!strncmp(nm, "hk", 2) || !strncmp(nm, "tu", 2) || !strncmp(nm, "b3", 2)) c->btn[k][2] = 1;
            else if (!strncmp(nm, "lp", 2) || !strncmp(nm, "b4", 2)) c->btn[k][3] = 1;
            else if (!strncmp(nm, "lk", 2) || !strncmp(nm, "b5", 2)) c->btn[k][4] = 1;
            else if (!strncmp(nm, "b6", 2)) c->btn[k][5] = 1;
        }
        if (*p == ',') p++;
    }
}

static void put32(FILE *f, unsigned long v) {
    unsigned char b[4];
    b[0] = (unsigned char)v; b[1] = (unsigned char)(v >> 8);
    b[2] = (unsigned char)(v >> 16); b[3] = (unsigned char)(v >> 24);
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

static void logline(const char *path, const char *s) {
    FILE *f = fopen(path, "a");
    if (!f) return;
    fputs(s, f); fputc('\n', f);
    fclose(f);
}

/* Battery-backed CMOS RAM (16 KB) in <name>.nv beside the exe, saved when it changes.
   On a fresh first launch with no .nv file, Mortal Kombat shows a one-time
   "FACTORY SETTINGS RESTORED" notice waiting for a button press (identical to a real
   cabinet after a battery swap). We silently run the ~1.9 s ROM POST + one button
   dismissal so the ROM writes its valid factory CMOS, then save <name>.nv so every
   launch goes straight to attract mode. */
static char g_nvpath[1300];
static uint8_t g_nv_saved[MIDTUNIT_NV_SIZE];

static void nv_save(const midtunit_t *b) {
    FILE *f;
    if (memcmp(g_nv_saved, midtunit_nvram(b), sizeof g_nv_saved) == 0) return;
    f = fopen(g_nvpath, "wb");
    if (!f) return;
    fwrite(midtunit_nvram(b), 1, MIDTUNIT_NV_SIZE, f);
    fclose(f);
    memcpy(g_nv_saved, midtunit_nvram(b), sizeof g_nv_saved);
}

/* Phase 20: red text pixels on the boot screen ("CMOS INVALID", "ERRORS DETECTED"). */
static int boot_red_pixels(const midtunit_t *b) {
    const uint32_t *px = midtunit_pixels(b);
    int i, n = 0;
    for (i = 0; i < 400 * 254; i++) {
        uint32_t p = px[i];
        int r = (int)((p >> 16) & 255), g = (int)((p >> 8) & 255), bl = (int)(p & 255);
        if (r > 150 && g < 60 && bl < 60) n++;
    }
    return n;
}

static int boot_lit_pixels(const midtunit_t *b) {
    const uint32_t *px = midtunit_pixels(b);
    int i, n = 0;
    for (i = 0; i < 400 * 254; i++)
        if (px[i] & 0xffffffu) n++;
    return n;
}

/* Phase 20: run the boot POST silently at full speed before the window opens.
   Whenever the board stops at a red "CMOS INVALID" / "ERRORS DETECTED -- ANY BUTTON"
   screen, tap a button (and Start) to continue, as a player would. Stops once the
   POST text is gone and a picture (logo / attract) has been shown for a while. */
static void boot_skip_post(midtunit_t *b) {
    int i, clean = 0, pressed_until = -1, taps = 0;
    midtunit_controls c;
    for (i = 0; i < 2400; i++) {
        int red, lit;
        memset(&c, 0, sizeof c);
        if (i <= pressed_until) { c.start[0] = 1; c.btn[0][0] = 1; }
        midtunit_set_controls(b, &c);
        midtunit_frame(b);
        midtunit_audio_drop(b, midtunit_audio_avail(b));
        red = boot_red_pixels(b);
        lit = boot_lit_pixels(b);
        if (red > 800 && i > pressed_until + 30) {
            pressed_until = i + 8;
            taps++;
            clean = 0;
            continue;
        }
        if (red <= 800 && lit > 12000 && i > pressed_until + 20) clean++;
        else if (red > 800) clean = 0;
        if (clean >= 90 && i >= 60) break;
    }
    memset(&c, 0, sizeof c);
    midtunit_set_controls(b, &c);
    nv_save(b);
    (void)taps;
}

static void nv_load_or_init(midtunit_t *b) {
    FILE *f = fopen(g_nvpath, "rb");
    uint8_t d[MIDTUNIT_NV_SIZE];
    size_t got = 0;
    memcpy(g_nv_saved, midtunit_nvram(b), sizeof g_nv_saved);
    if (f) {
        got = fread(d, 1, sizeof d, f);
        fclose(f);
        if (got == sizeof d) {
            midtunit_set_nvram(b, d, sizeof d);
            memcpy(g_nv_saved, d, sizeof d);
        }
    }
    /* Phase 20: a saved .nv that is blank or from another game makes the ROM show
       "CMOS INVALID -- FACTORY SETTINGS RESTORED" and wait. The boot skip below
       lets the ROM restore its factory CMOS and taps through that notice, and it
       also skips the RAM/ROM check screens on every launch. */
    boot_skip_post(b);
}

/* ------------------------------------------------------------ settings */

typedef struct ui_s {
    int volume, mute, show_fps, crt, integer, fullscreen, vsync, win_w, win_h;
} ui_s;

static ui_s g_ui;
static ap_controls g_ctl;
static midtunit_t *g_board;
static int g_paused, g_menu, g_fs_hide;
static char g_status[120];
static char g_fps_text[40];

#define MENU_H 22
#define MENU_SLOT 64
#define MENU_BOX_W 176
/* 400x254 displayed on a standard 4:3 horizontal arcade CRT -> 400x300 */
#define NAT_W 400
#define NAT_H 300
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

/* Mortal Kombat: 8-way stick + 6 buttons (High Punch, Block, High Kick, Low Punch,
   Low Kick, Block 2) + Coin + Start, two players.
   P1: Arrows move, A=High Punch, S=Block, D=High Kick, Z=Low Punch, X=Low Kick, C=Block 2, 5=Coin, 1=Start.
   P2: I/K/J/L move, U=High Punch, O=Block, P=High Kick, N=Low Punch, M=Low Kick, ,=Block 2, 6=Coin, 2=Start.
   Pads: D-pad or left stick, X=High Punch, Y=Block, LB=High Kick, A=Low Punch, B=Low Kick, RB=Block 2, Back=Coin, Start=Start. */
static int g_is_nbajam;

static void setup_controls(int is_nbajam) {
    int p, a;
    g_is_nbajam = is_nbajam;
    if (is_nbajam) {
        static const int acts[9] = {
            AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT,
            AP_B1, AP_B2, AP_B3, AP_COIN, AP_START
        };
        /* Non-clashing 4-player keyboard defaults (zero overlap with hotkeys):
           P1: Arrows, Z=Shoot/Block, X=Pass/Steal, C=Turbo, 5=Coin, 1=Start
           P2: W/S/A/D, F=Shoot/Block, G=Pass/Steal, H=Turbo, 6=Coin, 2=Start
           P3: I/K/J/L, U=Shoot/Block, O=Pass/Steal, P=Turbo, 7=Coin, 3=Start
           P4: KP 8/5/4/6, KP 1=Shoot/Block, KP 2=Pass/Steal, KP 3=Turbo, 8=Coin, 4=Start */
        static const int dk[4][9] = {
            {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
             SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_5, SDL_SCANCODE_1},
            {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
             SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_6, SDL_SCANCODE_2},
            {SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L,
             SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_7, SDL_SCANCODE_3},
            {SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_6,
             SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_8, SDL_SCANCODE_4}
        };
        static const int dp[9] = {
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_B),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_X),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START)
        };
        ap_controls_init(&g_ctl, 4);
        ap_controls_action(&g_ctl, AP_UP,    "Up",            "up");
        ap_controls_action(&g_ctl, AP_DOWN,  "Down",          "down");
        ap_controls_action(&g_ctl, AP_LEFT,  "Left",          "left");
        ap_controls_action(&g_ctl, AP_RIGHT, "Right",         "right");
        ap_controls_action(&g_ctl, AP_B1,    "Shoot / Block", "shoot");
        ap_controls_action(&g_ctl, AP_B2,    "Pass / Steal",  "pass");
        ap_controls_action(&g_ctl, AP_B3,    "Turbo",         "turbo");
        ap_controls_action(&g_ctl, AP_COIN,  "Coin",          "coin");
        ap_controls_action(&g_ctl, AP_START, "Start",         "start");
        for (p = 0; p < 4; p++) {
            for (a = 0; a < 9; a++) {
                g_ctl.def_key[p][acts[a]] = dk[p][a];
                g_ctl.def_pad[p][acts[a]] = dp[a];
            }
        }
    } else {
        static const int acts[12] = {
            AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT,
            AP_B1, AP_B2, AP_B3, AP_B4, AP_B5, AP_B6,
            AP_COIN, AP_START
        };
        static const int dk[2][12] = {
            {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
             SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C,
             SDL_SCANCODE_5, SDL_SCANCODE_1},
            {SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L,
             SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_N, SDL_SCANCODE_M, SDL_SCANCODE_COMMA,
             SDL_SCANCODE_6, SDL_SCANCODE_2}
        };
        static const int dp[12] = {
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_X), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_Y),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_LEFTSHOULDER), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_B), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START)
        };
        ap_controls_init(&g_ctl, 2);
        ap_controls_action(&g_ctl, AP_UP,    "Up",         "up");
        ap_controls_action(&g_ctl, AP_DOWN,  "Down",       "down");
        ap_controls_action(&g_ctl, AP_LEFT,  "Left",       "left");
        ap_controls_action(&g_ctl, AP_RIGHT, "Right",      "right");
        ap_controls_action(&g_ctl, AP_B1,    "High Punch", "hp");
        ap_controls_action(&g_ctl, AP_B2,    "Block",      "block");
        ap_controls_action(&g_ctl, AP_B3,    "High Kick",  "hk");
        ap_controls_action(&g_ctl, AP_B4,    "Low Punch",  "lp");
        ap_controls_action(&g_ctl, AP_B5,    "Low Kick",   "lk");
        ap_controls_action(&g_ctl, AP_B6,    "Block 2",    "block2");
        ap_controls_action(&g_ctl, AP_COIN,  "Coin",       "coin");
        ap_controls_action(&g_ctl, AP_START, "Start",      "start");
        for (p = 0; p < 2; p++) {
            for (a = 0; a < 12; a++) {
                g_ctl.def_key[p][acts[a]] = dk[p][a];
                g_ctl.def_pad[p][acts[a]] = dp[a];
            }
        }
    }
    ap_controls_reset(&g_ctl, -1);
}

static void read_controls(const Uint8 *keys, SDL_GameController **pads, int npad, midtunit_controls *c) {
    int i, np = g_is_nbajam ? 4 : 2;
    memset(c, 0, sizeof *c);
    for (i = 0; i < np; i++) {
        SDL_GameController *p = i < npad ? pads[i] : NULL;
        c->up[i]     = ap_key_down(&g_ctl, keys, i, AP_UP)    || ap_pad_down(&g_ctl, p, i, AP_UP);
        c->down[i]   = ap_key_down(&g_ctl, keys, i, AP_DOWN)  || ap_pad_down(&g_ctl, p, i, AP_DOWN);
        c->left[i]   = ap_key_down(&g_ctl, keys, i, AP_LEFT)  || ap_pad_down(&g_ctl, p, i, AP_LEFT);
        c->right[i]  = ap_key_down(&g_ctl, keys, i, AP_RIGHT) || ap_pad_down(&g_ctl, p, i, AP_RIGHT);
        c->btn[i][0] = ap_key_down(&g_ctl, keys, i, AP_B1)    || ap_pad_down(&g_ctl, p, i, AP_B1);
        c->btn[i][1] = ap_key_down(&g_ctl, keys, i, AP_B2)    || ap_pad_down(&g_ctl, p, i, AP_B2);
        c->btn[i][2] = ap_key_down(&g_ctl, keys, i, AP_B3)    || ap_pad_down(&g_ctl, p, i, AP_B3);
        c->btn[i][3] = ap_key_down(&g_ctl, keys, i, AP_B4)    || ap_pad_down(&g_ctl, p, i, AP_B4);
        c->btn[i][4] = ap_key_down(&g_ctl, keys, i, AP_B5)    || ap_pad_down(&g_ctl, p, i, AP_B5);
        c->btn[i][5] = ap_key_down(&g_ctl, keys, i, AP_B6)    || ap_pad_down(&g_ctl, p, i, AP_B6);
        c->coin[i]   = ap_key_down(&g_ctl, keys, i, AP_COIN)  || ap_pad_down(&g_ctl, p, i, AP_COIN);
        c->start[i]  = ap_key_down(&g_ctl, keys, i, AP_START) || ap_pad_down(&g_ctl, p, i, AP_START);
        if (p) {
            int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
            int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
            c->left[i]  |= ax < -12000;
            c->right[i] |= ax > 12000;
            c->up[i]    |= ay < -12000;
            c->down[i]  |= ay > 12000;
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
    if (midtunit_audio_avail(g_board) < n) g_under++;
    got = midtunit_audio_take(g_board, dst, n);
    for (i = 0; i < got; i++) dst[i] = (int16_t)((int)dst[i] * g_ui.volume / 100);
    if (got < n) memset(dst + got, 0, (size_t)(n - got) * 2);
}

/* ------------------------------------------------------------ drawing */

static const uint8_t *menu_glyph(char c) {
    static const uint8_t sp[7] = {0};
    static const uint8_t unk[7] = {0x1f, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1f};
    static const uint8_t g[][7] = {
        {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11},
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
    if (c == ' ') return sp;
    if (c == '-') { static const uint8_t dash[7] = {0, 0, 0, 0x1f, 0, 0, 0}; return dash; }
    if (c == '%') { static const uint8_t pct[7]  = {0x19, 0x19, 0x02, 0x04, 0x08, 0x13, 0x13}; return pct; }
    if (c == '.') { static const uint8_t dot[7]  = {0, 0, 0, 0, 0, 0x0c, 0x0c}; return dot; }
    if (c == ':') { static const uint8_t col[7]  = {0, 0x0c, 0x0c, 0, 0x0c, 0x0c, 0}; return col; }
    if (c == '+') { static const uint8_t pls[7]  = {0, 0x04, 0x04, 0x1f, 0x04, 0x04, 0}; return pls; }
    if (c == '(') { static const uint8_t lp[7]   = {0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02}; return lp; }
    if (c == ')') { static const uint8_t rp[7]   = {0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08}; return rp; }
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
                if (rows[row] & (0x10 >> colb)) {
                    SDL_Rect px = {x + colb, y + row, 1, 1};
                    SDL_RenderFillRect(r, &px);
                }
    }
}

static const char *g_menu_names[4] = {"Game", "Video", "Input", "Audio"};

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

/* Horizontal arcade CRT scanlines. */
static void draw_crt(SDL_Renderer *r, const SDL_Rect *dst) {
    int y, lh = dst->h / (MIDTUNIT_H * 3);
    if (lh < 1) lh = 1;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, (Uint8)(g_ui.crt * 160 / 100));
    for (y = 0; y < MIDTUNIT_H; y++) {
        SDL_Rect l;
        l.x = dst->x;
        l.y = dst->y + (int)((long)(y + 1) * dst->h / MIDTUNIT_H) - lh;
        l.w = dst->w; l.h = lh;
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
    if (g_ui.show_fps && g_fps_text[0])
        menu_text(g_ren, 6, TOP + 6, g_fps_text, (SDL_Color){255, 255, 0, 255});
    if (!g_fs_hide) {
        int i;
        bar.x = 0; bar.y = 0; bar.w = w; bar.h = MENU_H;
        SDL_SetRenderDrawColor(g_ren, 28, 32, 40, 255);
        SDL_RenderFillRect(g_ren, &bar);
        for (i = 0; i < 4; i++) {
            SDL_Rect hl = {4 + i * MENU_SLOT, 2, MENU_SLOT - 4, MENU_H - 4};
            if (g_menu == i + 1) {
                SDL_SetRenderDrawColor(g_ren, 60, 70, 90, 255);
                SDL_RenderFillRect(g_ren, &hl);
            }
            menu_text(g_ren, 8 + i * MENU_SLOT, 7, g_menu_names[i], (SDL_Color){220, 224, 230, 255});
        }
        if (g_status[0])
            menu_text(g_ren, 8 + 4 * MENU_SLOT + 12, 7, g_status, (SDL_Color){255, 210, 90, 255});
        if (g_menu) {
            char items[6][40];
            int n = menu_items(g_menu, items), k;
            SDL_Rect box;
            box.x = box_x(g_menu, w); box.y = MENU_H; box.w = MENU_BOX_W; box.h = 8 + 16 * n;
            SDL_SetRenderDrawColor(g_ren, 36, 42, 54, 255);
            SDL_RenderFillRect(g_ren, &box);
            for (k = 0; k < n; k++)
                { menu_text(g_ren, box.x + 6, box.y + 6 + k * 16, items[k], (SDL_Color){240, 240, 240, 255}); if (g_menu == 2 && k == 1) ap_slider_draw(g_ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.crt, 0, 100); else if (g_menu == 4 && k == 0) ap_slider_draw(g_ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.volume, 0, 100); }
        }
    }
}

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

static void default_window(int *w, int *h) {
    SDL_Rect u;
    int s = 2;
    if (SDL_GetDisplayUsableBounds(0, &u) == 0 && u.h > 0) {
        s = (u.h * 2 / 3) / NAT_H;
        if (s < 2) s = 2;
        while (s > 1 && (NAT_H * s + MENU_H + 40 > u.h || NAT_W * s + 40 > u.w)) s--;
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

int midtunit_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                     int overlay_id, const char *zip, const char *machine_arg,
                     int nframes, const char *framedir, const char *script, const char *wavpath,
                     const char *exe_dir, const char *ini_base) {
    midtunit_t *b = NULL;
    char err[200] = "", logp[1200], inipath[1200], line[400];
    int prefer = midtunit_app_is_set(machine_arg);
    int f;
    (void)argc; (void)argv;
    snprintf(logp, sizeof logp, "%s%s.log", exe_dir, ini_base);
    snprintf(inipath, sizeof inipath, "%s%s.ini", exe_dir, ini_base);
    if (overlay && overlay_id) {
        char tp[1300];
        FILE *tmp;
        snprintf(tp, sizeof tp, "%s%s.gamebin.tmp", exe_dir, ini_base);
        tmp = fopen(tp, "w+b");
        b = midtunit_create((midtunit_machine)overlay_id);
        if (!b || !tmp) { if (tmp) fclose(tmp); if (b) midtunit_destroy(b); return 1; }
        fwrite(overlay, 1, overlay_size, tmp);
        rewind(tmp);
        if (midtunit_read_gamebin(b, tmp) != 0) {
            fclose(tmp); remove(tp); midtunit_destroy(b); return 1;
        }
        fclose(tmp);
        remove(tp);
    } else if (zip) {
        b = load_zip_any(zip, prefer, err, sizeof err);
        if (!b) { fprintf(stderr, "Midway T-Unit load failed: %s\n", err); return 1; }
    }
    if (!b) return 1;
    fputs(midtunit_load_log(b), stderr);

    if (nframes > 0) {
        FILE *wav = NULL;
        unsigned long total = 0;
        static int16_t buf[8192];
        int dump_step = getenv("AP_DUMP_STEP") ? atoi(getenv("AP_DUMP_STEP")) : 60;
        if (framedir) {
#ifdef _WIN32
            _mkdir(framedir);
#else
            mkdir(framedir, 0755);
#endif
        }
        if (wavpath) { wav = fopen(wavpath, "wb"); if (wav) wav_header(wav, 0); }
        for (f = 0; f < nframes; f++) {
            midtunit_controls c;
            int n;
            script_controls(script, f, &c);
            midtunit_set_controls(b, &c);
            midtunit_frame(b);
            n = midtunit_audio_avail(b);
            if (n > 8192) n = 8192;
            n = midtunit_audio_take(b, buf, n);
            total += (unsigned long)n;
            if (wav) fwrite(buf, 2, (size_t)n, wav);
            if (framedir && (f % dump_step == 0 || f == nframes - 1)) {
                char p[600];
                snprintf(p, sizeof p, "%s/frame_%04d.ppm", framedir, f);
                write_ppm(p, midtunit_pixels(b));
            }
        }
        if (wav) { rewind(wav); wav_header(wav, total); fclose(wav); }
        printf("midtunit %s frames %d audio %lu\n", midtunit_set_name(midtunit_machine_id(b)), nframes, total);
        midtunit_destroy(b);
        return 0;
    }

    {
        SDL_Window *win;
        SDL_Renderer *ren;
        SDL_Texture *tex;
        SDL_AudioSpec want, have;
        SDL_AudioDeviceID audio;
        SDL_GameController *pads[4] = {0, 0, 0, 0};
        int quit = 0, npad = 0, i, ww0, wh0;
        double acc = 0;
        Uint64 last = 0, stat_t;
        int stat_frames = 0;
        Uint32 wflags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
        char title[200];

        g_board = b;
        snprintf(g_nvpath, sizeof g_nvpath, "%s%s.nv", exe_dir, ini_base);
        nv_load_or_init(b);
        ini_read(inipath, &g_ui);
        setup_controls(midtunit_is_nbajam(midtunit_machine_id(b)));
        ap_controls_load(&g_ctl, inipath);

        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
            fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
            midtunit_destroy(b);
            return 1;
        }
        snprintf(title, sizeof title, "%s - ArcadePort", midtunit_title(midtunit_machine_id(b)));
        ww0 = g_ui.win_w; wh0 = g_ui.win_h;
        if (g_ui.fullscreen) { wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP; g_fs_hide = 1; }
        if (ww0 < NAT_W || wh0 < NAT_H + MENU_H || ww0 > 16384 || wh0 > 16384 ||
            labs((long)ww0 * NAT_H - (long)(wh0 - MENU_H) * NAT_W) > 2L * NAT_H)
            default_window(&ww0, &wh0);
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww0, wh0, wflags);
        if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); midtunit_destroy(b); SDL_Quit(); return 1; }
        SDL_SetWindowMinimumSize(win, NAT_W, NAT_H + MENU_H);
#ifdef _WIN32
        hook_sizing(win);
#endif
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (g_ui.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        if (!ren) { fprintf(stderr, "renderer: %s\n", SDL_GetError()); SDL_DestroyWindow(win); midtunit_destroy(b); SDL_Quit(); return 1; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MIDTUNIT_W, MIDTUNIT_H);
        g_ren = ren; g_tex = tex;
        set_scale_mode();
        SDL_AddEventWatch(live_resize, NULL);
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

        memset(&want, 0, sizeof want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024; want.callback = audio_cb;
        audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio) SDL_PauseAudioDevice(audio, 0);
        for (i = 0; i < SDL_NumJoysticks() && npad < 4; i++)
            if (SDL_IsGameController(i)) pads[npad++] = SDL_GameControllerOpen(i);

        snprintf(line, sizeof line, "Midway T-Unit %s started: %d Hz mono audio, %s",
                 midtunit_set_name(midtunit_machine_id(b)), audio ? have.freq : 0,
                 SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no audio");
        logline(logp, line);
        stat_t = SDL_GetPerformanceCounter();

        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            midtunit_controls c;
            int ww, wh;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) quit = 1;
                if (ev.type == SDL_CONTROLLERDEVICEADDED && npad < 4 && SDL_IsGameController(ev.cdevice.which)) {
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
                                if (item == 0) { midtunit_reset(b); g_paused = 0; }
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
                    SDL_Keymod mod = SDL_GetModState();
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        if (g_menu) g_menu = 0;
                        else if (g_ui.fullscreen) { apply_fullscreen(win, 0); ini_write(inipath); }
                        else quit = 1;
                    }
                    if (sc == SDL_SCANCODE_F11) g_ui.show_fps = !g_ui.show_fps;
                    if (sc == SDL_SCANCODE_PAUSE || (sc == SDL_SCANCODE_P && (mod & KMOD_CTRL))) g_paused = !g_paused;
                    if (sc == SDL_SCANCODE_F5) midtunit_reset(b);
                    if (sc == SDL_SCANCODE_F6) g_ui.crt = (g_ui.crt + 25) % 125;
                    if (sc == SDL_SCANCODE_M && (mod & KMOD_CTRL)) g_ui.mute = !g_ui.mute;
                    if (sc == SDL_SCANCODE_RETURN && (mod & KMOD_ALT)) {
                        apply_fullscreen(win, !(SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP));
                        ini_write(inipath);
                    }
                }
            }

            keys = SDL_GetKeyboardState(NULL);
            read_controls(keys, pads, npad, &c);
            midtunit_set_controls(b, &c);

            {
                Uint64 now = SDL_GetPerformanceCounter();
                double freq = (double)SDL_GetPerformanceFrequency();
                int ran = 0;
                if (!last) last = now;
                acc += (double)(now - last) / freq * MIDTUNIT_FPS;
                last = now;
                if (acc > 4.0) acc = 4.0;
                if (!g_paused) {
                    while (acc >= 1.0 && ran < 3) { midtunit_frame(b); acc -= 1.0; ran++; }
                } else acc = 0;
                stat_frames += ran;
            }
            if (audio && midtunit_audio_avail(b) > 44100 / 5) {
                SDL_LockAudioDevice(audio);
                midtunit_audio_drop(b, 44100 / 10);
                SDL_UnlockAudioDevice(audio);
            }
            if (!g_paused || midtunit_frames_run(b) < 2) {
                void *pix; int pitch;
                if (SDL_LockTexture(tex, NULL, &pix, &pitch) == 0) {
                    const uint32_t *src = midtunit_pixels(b);
                    int y;
                    for (y = 0; y < MIDTUNIT_H; y++)
                        memcpy((uint8_t *)pix + (size_t)y * (size_t)pitch, src + y * MIDTUNIT_W, MIDTUNIT_W * 4);
                    SDL_UnlockTexture(tex);
                }
            }
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double secs = (double)(now - stat_t) / (double)SDL_GetPerformanceFrequency();
                if (secs >= 1.0) {
                    snprintf(g_fps_text, sizeof g_fps_text, "FPS %.1f", stat_frames / secs);
                    nv_save(b);
                    if (g_under) {
                        snprintf(line, sizeof line, "audio underruns in the last second: %d", g_under);
                        logline(logp, line);
                        g_under = 0;
                    }
                    stat_frames = 0;
                    stat_t = now;
                }
            }
            SDL_GetRendererOutputSize(ren, &ww, &wh);
            draw_scene(ww, wh);
            SDL_RenderPresent(ren);
            if (!g_ui.vsync) SDL_Delay(1);
        }

        if (!g_ui.fullscreen) {
            int sw, sh;
            SDL_GetWindowSize(win, &sw, &sh);
            g_ui.win_w = sw; g_ui.win_h = sh;
        }
        nv_save(b);
        ini_write(inipath);
        if (audio) SDL_CloseAudioDevice(audio);
        for (i = 0; i < npad; i++) SDL_GameControllerClose(pads[i]);
        SDL_DelEventWatch(live_resize, NULL);
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
        midtunit_destroy(b);
        return 0;
    }
}

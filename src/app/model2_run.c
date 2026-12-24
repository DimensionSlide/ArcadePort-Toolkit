/* Sega Model 2 Original (Daytona USA) path of the ArcadePort runtime (Phase 18, updated Phase 19).
   496x384 @ 57.524 Hz landscape 4:3, stereo 44.1 kHz Sega Model 1 sound board
   (M68000 + 2x MultiPCM), analog wheel/gas/brake + keyboard + gamepad + VR1-VR4 +
   4-speed shifter, optional CRT scanlines, Alt+Enter fullscreen, per-set .nv backup SRAM,
   portable .ini + Controls dialog. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/model2.h"
#include "model2_run.h"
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
#else
#include <sys/stat.h>
#endif

int model2_app_is_set(const char *name) {
    if (!name || !name[0]) return 0;
    return model2_machine_by_set(name);
}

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

static model2_t *load_zip_any(const char *zip, int prefer, char *err, size_t errlen) {
    size_t zn = 0;
    uint8_t *data = slurp(zip, &zn);
    int ids[16], nv, i, order[24], no = 0, k;
    char stem[64] = "";
    const char *b1, *b2, *bn;
    model2_t *b = NULL;
    if (!data) { snprintf(err, errlen, "could not read %s", zip); return NULL; }
    nv = model2_zip_variants(data, zn, ids, 16);
    if (prefer) {
        b = model2_create((model2_machine)prefer);
        if (b && model2_load_zip_mem(b, data, zn, err, errlen) != 0) { model2_destroy(b); b = NULL; }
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
        if (strcmp(stem, model2_set_name(ids[i])) == 0) order[no++] = ids[i];
    for (i = 0; i < nv; i++)
        if (strcmp(model2_set_name(ids[i]), "daytona") == 0) order[no++] = ids[i];
    for (i = 0; i < nv; i++) order[no++] = ids[i];
    for (i = 0; i < no; i++) {
        b = model2_create((model2_machine)order[i]);
        if (!b) continue;
        if (model2_load_zip_mem(b, data, zn, err, errlen) == 0) { free(data); return b; }
        model2_destroy(b);
    }
    free(data);
    if (!err[0]) snprintf(err, errlen, "no supported Sega Model 2 set in this zip");
    return NULL;
}

static int write_ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", MODEL2_W, MODEL2_H);
    for (i = 0; i < MODEL2_W * MODEL2_H; i++) {
        fputc((int)(px[i] >> 16) & 255, f);
        fputc((int)(px[i] >> 8) & 255, f);
        fputc((int)px[i] & 255, f);
    }
    fclose(f);
    return 0;
}

static void script_controls(const char *script, int frame, model2_controls *c) {
    const char *p = script;
    memset(c, 0, sizeof *c);
    c->steer = 0x80;
    if (!p || !*p) return;
    while (*p) {
        int a = 0, b = 0;
        char name[32];
        int ni = 0;
        while (*p == ',' || *p == ' ') p++;
        if (!*p) break;
        a = (int)strtol(p, (char **)&p, 10);
        if (*p == '-') { p++; b = (int)strtol(p, (char **)&p, 10); } else b = a;
        if (*p == ':') p++;
        while (*p && *p != ',' && ni + 1 < (int)sizeof name) name[ni++] = *p++;
        name[ni] = 0;
        if (frame < a || frame > b) continue;
        if (strcmp(name, "coin") == 0 || strcmp(name, "coin1") == 0) c->coin = 1;
        else if (strcmp(name, "start") == 0 || strcmp(name, "start1") == 0) c->start = 1;
        else if (strcmp(name, "gas") == 0 || strcmp(name, "accel") == 0) c->accel = 0xff;
        else if (strcmp(name, "brake") == 0) c->brake = 0xff;
        else if (strcmp(name, "left") == 0) c->steer = 0x30;
        else if (strcmp(name, "right") == 0) c->steer = 0xd0;
        else if (strcmp(name, "vr1") == 0) c->vr[0] = 1;
        else if (strcmp(name, "vr2") == 0) c->vr[1] = 1;
        else if (strcmp(name, "vr3") == 0) c->vr[2] = 1;
        else if (strcmp(name, "vr4") == 0) c->vr[3] = 1;
        else if (strcmp(name, "test") == 0) c->test = 1;
        else if (strcmp(name, "service") == 0) c->service = 1;
    }
}

/* ---------------- NVRAM ---------------- */
static char g_nv_path[1024];
static uint8_t g_nv_saved[MODEL2_NV_SIZE];

static void nv_save(const model2_t *b) {
    FILE *f;
    if (!g_nv_path[0]) return;
    if (memcmp(g_nv_saved, model2_nvram(b), sizeof g_nv_saved) == 0) return;
    f = fopen(g_nv_path, "wb");
    if (!f) return;
    fwrite(model2_nvram(b), 1, MODEL2_NV_SIZE, f);
    fclose(f);
    memcpy(g_nv_saved, model2_nvram(b), sizeof g_nv_saved);
}

static void nv_load(model2_t *b) {
    FILE *f;
    uint8_t d[MODEL2_NV_SIZE];
    if (!g_nv_path[0]) return;
    f = fopen(g_nv_path, "rb");
    if (f) {
        if (fread(d, 1, sizeof d, f) == sizeof d) model2_set_nvram(b, d, sizeof d);
        fclose(f);
    }
    memcpy(g_nv_saved, model2_nvram(b), sizeof g_nv_saved);
}

/* ---------------- Settings & Controls ---------------- */
enum { MENU_H = 22, MENU_SLOT = 76, MENU_BOX_W = 196 };

typedef struct {
    int fullscreen, vsync, integer, crt, volume, mute, show_fps;
    int win_w, win_h;
} m2_ui;

static m2_ui g_ui = {0, 1, 0, 0, 100, 0, 0, 0, 0};
static ap_controls g_ctl;
static int g_menu = 0;
static int g_fs_hide = 0;
static char g_status[160] = "";
static char g_fps_text[32] = "";

/* Action slot mapping in ap_controls (16 actions):
   AP_LEFT=Steer Left, AP_RIGHT=Steer Right, AP_UP=Gas, AP_DOWN=Brake,
   AP_B1..AP_B4=View 1..4 (VR1..VR4), AP_B5..AP_B8=Gear 1..4,
   AP_COIN=Coin, AP_START=Start, AP_START2=Test, AP_B9=Service. */
static void init_controls(void) {
    ap_controls_init(&g_ctl, 1);
    ap_controls_action(&g_ctl, AP_LEFT,   "Steer Left",  "steer_left");
    ap_controls_action(&g_ctl, AP_RIGHT,  "Steer Right", "steer_right");
    ap_controls_action(&g_ctl, AP_UP,     "Gas / Accel", "gas");
    ap_controls_action(&g_ctl, AP_DOWN,   "Brake",       "brake");
    ap_controls_action(&g_ctl, AP_B1,     "View 1 (VR1)","vr1");
    ap_controls_action(&g_ctl, AP_B2,     "View 2 (VR2)","vr2");
    ap_controls_action(&g_ctl, AP_B3,     "View 3 (VR3)","vr3");
    ap_controls_action(&g_ctl, AP_B4,     "View 4 (VR4)","vr4");
    ap_controls_action(&g_ctl, AP_B5,     "Gear 1",      "gear1");
    ap_controls_action(&g_ctl, AP_B6,     "Gear 2",      "gear2");
    ap_controls_action(&g_ctl, AP_B7,     "Gear 3",      "gear3");
    ap_controls_action(&g_ctl, AP_B8,     "Gear 4",      "gear4");
    ap_controls_action(&g_ctl, AP_COIN,   "Coin",        "coin");
    ap_controls_action(&g_ctl, AP_START,  "Start",       "start");
    ap_controls_action(&g_ctl, AP_START2, "Test",        "test");
    ap_controls_action(&g_ctl, AP_B9,     "Service",     "service");

    g_ctl.def_key[0][AP_LEFT]   = SDL_SCANCODE_LEFT;
    g_ctl.def_key[0][AP_RIGHT]  = SDL_SCANCODE_RIGHT;
    g_ctl.def_key[0][AP_UP]     = SDL_SCANCODE_UP;
    g_ctl.def_key[0][AP_DOWN]   = SDL_SCANCODE_DOWN;
    g_ctl.def_key[0][AP_B1]     = SDL_SCANCODE_Q;
    g_ctl.def_key[0][AP_B2]     = SDL_SCANCODE_E;
    g_ctl.def_key[0][AP_B3]     = SDL_SCANCODE_R;
    g_ctl.def_key[0][AP_B4]     = SDL_SCANCODE_T;
    g_ctl.def_key[0][AP_B5]     = SDL_SCANCODE_U;
    g_ctl.def_key[0][AP_B6]     = SDL_SCANCODE_I;
    g_ctl.def_key[0][AP_B7]     = SDL_SCANCODE_O;
    g_ctl.def_key[0][AP_B8]     = SDL_SCANCODE_P;
    g_ctl.def_key[0][AP_COIN]   = SDL_SCANCODE_5;
    g_ctl.def_key[0][AP_START]  = SDL_SCANCODE_1;
    g_ctl.def_key[0][AP_START2] = SDL_SCANCODE_F2;
    g_ctl.def_key[0][AP_B9]     = SDL_SCANCODE_9;

    g_ctl.def_pad[0][AP_LEFT]   = AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 0);
    g_ctl.def_pad[0][AP_RIGHT]  = AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 1);
    g_ctl.def_pad[0][AP_UP]     = AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1);
    g_ctl.def_pad[0][AP_DOWN]   = AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1);
    g_ctl.def_pad[0][AP_B1]     = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP);
    g_ctl.def_pad[0][AP_B2]     = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    g_ctl.def_pad[0][AP_B3]     = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    g_ctl.def_pad[0][AP_B4]     = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    g_ctl.def_pad[0][AP_B5]     = 0;
    g_ctl.def_pad[0][AP_B6]     = 0;
    g_ctl.def_pad[0][AP_B7]     = 0;
    g_ctl.def_pad[0][AP_B8]     = 0;
    g_ctl.def_pad[0][AP_COIN]   = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK);
    g_ctl.def_pad[0][AP_START]  = AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START);
    g_ctl.def_pad[0][AP_START2] = 0;
    g_ctl.def_pad[0][AP_B9]     = 0;
    ap_controls_reset(&g_ctl, -1);
}

static void ini_read(const char *path) {
    FILE *f = fopen(path, "r");
    char line[200];
    int v;
    if (f) {
        while (fgets(line, sizeof line, f)) {
            if (sscanf(line, "fullscreen=%d", &v) == 1) g_ui.fullscreen = v != 0;
            else if (sscanf(line, "vsync=%d", &v) == 1) g_ui.vsync = v != 0;
            else if (sscanf(line, "integer_scale=%d", &v) == 1) g_ui.integer = v != 0;
            else if (sscanf(line, "crt=%d", &v) == 1) g_ui.crt = v < 0 ? 0 : v > 100 ? 100 : v;
            else if (sscanf(line, "volume=%d", &v) == 1) g_ui.volume = v < 0 ? 0 : v > 100 ? 100 : v;
            else if (sscanf(line, "mute=%d", &v) == 1) g_ui.mute = v != 0;
            else if (sscanf(line, "show_fps=%d", &v) == 1) g_ui.show_fps = v != 0;
            else if (sscanf(line, "win_w=%d", &v) == 1) g_ui.win_w = v;
            else if (sscanf(line, "win_h=%d", &v) == 1) g_ui.win_h = v;
        }
        fclose(f);
    }
    ap_controls_load(&g_ctl, path);
}

static void ini_write(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "fullscreen=%d\nvsync=%d\ninteger_scale=%d\ncrt=%d\nvolume=%d\nmute=%d\nshow_fps=%d\nwin_w=%d\nwin_h=%d\n",
            g_ui.fullscreen, g_ui.vsync, g_ui.integer, g_ui.crt, g_ui.volume, g_ui.mute, g_ui.show_fps, g_ui.win_w, g_ui.win_h);
    ap_controls_write(f, &g_ctl);
    fclose(f);
}

/* ---------------- Audio ---------------- */
static model2_t *g_m2_board;
static int g_m2_paused = 0;
static int g_m2_gear = 0; /* 0=neutral, 1..4 */

static void SDLCALL m2_audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 4; /* stereo 16-bit: 4 bytes per frame */
    int got, i;
    (void)ud;
    if (!g_m2_board || g_m2_paused || g_ui.mute || g_ui.volume <= 0) {
        memset(stream, 0, (size_t)len);
        return;
    }
    got = model2_audio_take(g_m2_board, dst, n);
    if (g_ui.volume < 100) {
        for (i = 0; i < got * 2; i++) dst[i] = (int16_t)((int)dst[i] * g_ui.volume / 100);
    }
    if (got < n) memset(dst + got * 2, 0, (size_t)(n - got) * 4u);
}

static void read_controls(const Uint8 *keys, SDL_GameController **pads, int npad, model2_controls *c) {
    int steer = 0x80, accel = 0, brake = 0;
    SDL_GameController *p = npad > 0 ? pads[0] : NULL;
    memset(c, 0, sizeof *c);

    if (ap_key_down(&g_ctl, keys, 0, AP_LEFT)  || ap_pad_down(&g_ctl, p, 0, AP_LEFT)  || keys[SDL_SCANCODE_A]) steer = 0x18;
    if (ap_key_down(&g_ctl, keys, 0, AP_RIGHT) || ap_pad_down(&g_ctl, p, 0, AP_RIGHT) || keys[SDL_SCANCODE_D]) steer = 0xe8;
    if (ap_key_down(&g_ctl, keys, 0, AP_UP)    || ap_pad_down(&g_ctl, p, 0, AP_UP)    || keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_Z]) accel = 0xff;
    if (ap_key_down(&g_ctl, keys, 0, AP_DOWN)  || ap_pad_down(&g_ctl, p, 0, AP_DOWN)  || keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_X]) brake = 0xff;

    if (ap_key_down(&g_ctl, keys, 0, AP_COIN)   || ap_pad_down(&g_ctl, p, 0, AP_COIN))   c->coin = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_START)  || ap_pad_down(&g_ctl, p, 0, AP_START) || keys[SDL_SCANCODE_RETURN]) c->start = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_START2) || ap_pad_down(&g_ctl, p, 0, AP_START2)) c->test = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_B9)     || ap_pad_down(&g_ctl, p, 0, AP_B9))     c->service = 1;

    if (ap_key_down(&g_ctl, keys, 0, AP_B1) || ap_pad_down(&g_ctl, p, 0, AP_B1) || keys[SDL_SCANCODE_V]) c->vr[0] = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_B2) || ap_pad_down(&g_ctl, p, 0, AP_B2) || keys[SDL_SCANCODE_B]) c->vr[1] = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_B3) || ap_pad_down(&g_ctl, p, 0, AP_B3) || keys[SDL_SCANCODE_N]) c->vr[2] = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_B4) || ap_pad_down(&g_ctl, p, 0, AP_B4) || keys[SDL_SCANCODE_M]) c->vr[3] = 1;

    if (ap_key_down(&g_ctl, keys, 0, AP_B5) || ap_pad_down(&g_ctl, p, 0, AP_B5)) g_m2_gear = 1;
    if (ap_key_down(&g_ctl, keys, 0, AP_B6) || ap_pad_down(&g_ctl, p, 0, AP_B6)) g_m2_gear = 2;
    if (ap_key_down(&g_ctl, keys, 0, AP_B7) || ap_pad_down(&g_ctl, p, 0, AP_B7)) g_m2_gear = 3;
    if (ap_key_down(&g_ctl, keys, 0, AP_B8) || ap_pad_down(&g_ctl, p, 0, AP_B8)) g_m2_gear = 4;

    /* Preserve smooth analog wheel & triggers on gamepad when using default analog axes */
    if (p) {
        int lx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
        int rt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        int lt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        if (abs(lx) > 3200 && g_ctl.pad[0][AP_LEFT] == AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 0)) {
            int s = 128 + (lx * 127) / 32768;
            if (s < 0) s = 0; else if (s > 255) s = 255;
            steer = s;
        }
        if (rt > 1000 && g_ctl.pad[0][AP_UP] == AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1)) {
            int v = (rt * 255) / 32767; if (v > accel) accel = v;
        }
        if (lt > 1000 && g_ctl.pad[0][AP_DOWN] == AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 1)) {
            int v = (lt * 255) / 32767; if (v > brake) brake = v;
        }
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_A)) accel = 0xff;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_B) ||
            SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_X)) brake = 0xff;
    }

    c->steer = (uint8_t)steer;
    c->accel = (uint8_t)accel;
    c->brake = (uint8_t)brake;
    c->gear  = g_m2_gear;
}

/* ---------------- Menu & Drawing ---------------- */
static const uint8_t *menu_glyph(char c) {
    static const uint8_t sp[7] = {0};
    static const uint8_t unk[7] = {0x1f, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1f};
    static const uint8_t g[][7] = {
        {0x0e,0x11,0x11,0x1f,0x11,0x11,0x11},{0x1e,0x11,0x1e,0x11,0x11,0x11,0x1e},
        {0x0e,0x11,0x10,0x10,0x10,0x11,0x0e},{0x1e,0x11,0x11,0x11,0x11,0x11,0x1e},
        {0x1f,0x10,0x1e,0x10,0x10,0x10,0x1f},{0x1f,0x10,0x1e,0x10,0x10,0x10,0x10},
        {0x0e,0x11,0x10,0x17,0x11,0x11,0x0f},{0x11,0x11,0x1f,0x11,0x11,0x11,0x11},
        {0x1f,0x04,0x04,0x04,0x04,0x04,0x1f},{0x01,0x01,0x01,0x01,0x11,0x11,0x0e},
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1f},
        {0x11,0x1b,0x15,0x11,0x11,0x11,0x11},{0x11,0x19,0x15,0x13,0x11,0x11,0x11},
        {0x0e,0x11,0x11,0x11,0x11,0x11,0x0e},{0x1e,0x11,0x11,0x1e,0x10,0x10,0x10},
        {0x0e,0x11,0x11,0x11,0x15,0x12,0x0d},{0x1e,0x11,0x11,0x1e,0x14,0x12,0x11},
        {0x0f,0x10,0x10,0x0e,0x01,0x01,0x1e},{0x1f,0x04,0x04,0x04,0x04,0x04,0x04},
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0e},{0x11,0x11,0x11,0x11,0x11,0x0a,0x04},
        {0x11,0x11,0x11,0x15,0x15,0x15,0x0a},{0x11,0x11,0x0a,0x04,0x0a,0x11,0x11},
        {0x11,0x11,0x0a,0x04,0x04,0x04,0x04},{0x1f,0x01,0x02,0x04,0x08,0x10,0x1f}
    };
    static const uint8_t d[10][7] = {
        {0x0e,0x11,0x13,0x15,0x19,0x11,0x0e},{0x04,0x0c,0x04,0x04,0x04,0x04,0x0e},
        {0x0e,0x11,0x01,0x06,0x08,0x10,0x1f},{0x1f,0x02,0x04,0x02,0x01,0x11,0x0e},
        {0x02,0x06,0x0a,0x12,0x1f,0x02,0x02},{0x1f,0x10,0x1e,0x01,0x01,0x11,0x0e},
        {0x06,0x08,0x10,0x1e,0x11,0x11,0x0e},{0x1f,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0e,0x11,0x11,0x0e,0x11,0x11,0x0e},{0x0e,0x11,0x11,0x0f,0x01,0x02,0x0c}
    };
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= 'A' && c <= 'Z') return g[c - 'A'];
    if (c >= '0' && c <= '9') return d[c - '0'];
    if (c == ' ') return sp;
    if (c == '-') { static const uint8_t x[7]={0,0,0,0x1f,0,0,0}; return x; }
    if (c == '%') { static const uint8_t x[7]={0x19,0x19,0x02,0x04,0x08,0x13,0x13}; return x; }
    if (c == '.') { static const uint8_t x[7]={0,0,0,0,0,0x0c,0x0c}; return x; }
    if (c == ':') { static const uint8_t x[7]={0,0x0c,0x0c,0,0x0c,0x0c,0}; return x; }
    if (c == '+') { static const uint8_t x[7]={0,0x04,0x04,0x1f,0x04,0x04,0}; return x; }
    if (c == '(') { static const uint8_t x[7]={0x02,0x04,0x08,0x08,0x08,0x04,0x02}; return x; }
    if (c == ')') { static const uint8_t x[7]={0x08,0x04,0x02,0x02,0x02,0x04,0x08}; return x; }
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

static int menu_items(int m, char items[][40]) {
    int n = 0;
    switch (m) {
    case 1:
        snprintf(items[n++], 40, "Reset");
        snprintf(items[n++], 40, g_m2_paused ? "Resume" : "Pause");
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

static void draw_scanlines(SDL_Renderer *ren, const SDL_Rect *dst, int strength) {
    SDL_Rect rects[192];
    int n = 0, y, lh = dst->h / (MODEL2_H * 2);
    if (strength <= 0) return;
    if (lh < 1) lh = 1;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(strength * 160 / 100));
    for (y = 0; y < MODEL2_H && n < 192; y += 2) {
        rects[n].x = dst->x;
        rects[n].y = dst->y + (int)((long)y * dst->h / MODEL2_H);
        rects[n].w = dst->w;
        rects[n].h = lh;
        n++;
    }
    SDL_RenderFillRects(ren, rects, n);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

static void apply_fullscreen(SDL_Window *win, int on) {
    g_ui.fullscreen = on != 0;
    g_fs_hide = g_ui.fullscreen;
    SDL_SetWindowFullscreen(win, g_ui.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

int model2_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base) {
    model2_t *b = NULL;
    char err[256] = "";
    char inipath[1024] = "";
    int prefer = model2_app_is_set(machine_arg);
    (void)argc; (void)argv; (void)wavpath;

    if (overlay && overlay_size > 0 && model2_is_machine(overlay_id)) {
        char tp[1024];
        FILE *tmp;
        snprintf(tp, sizeof tp, "%s/.ap_m2_tmp.bin", exe_dir && exe_dir[0] ? exe_dir : ".");
        tmp = fopen(tp, "wb+");
        b = model2_create((model2_machine)overlay_id);
        if (!b || !tmp) { if (tmp) fclose(tmp); if (b) model2_destroy(b); return 1; }
        fwrite(overlay, 1, overlay_size, tmp);
        rewind(tmp);
        if (model2_read_gamebin(b, tmp) != 0) {
            fclose(tmp); remove(tp); model2_destroy(b); return 1;
        }
        fclose(tmp); remove(tp);
    } else if (zip && zip[0]) {
        b = load_zip_any(zip, prefer, err, sizeof err);
        if (!b) { fprintf(stderr, "model2: %s\n", err); return 1; }
    } else {
        fprintf(stderr, "model2: no ROM zip or embedded game image\n");
        return 1;
    }

    /* Use per-set .nv when running via arcadeport.exe so sets never overwrite each other's NVRAM. */
    if (exe_dir && exe_dir[0]) {
        const char *nv_base = (overlay && ini_base && ini_base[0]) ? ini_base : model2_set_name(model2_machine_id(b));
        const char *ib = (ini_base && ini_base[0]) ? ini_base : nv_base;
        snprintf(g_nv_path, sizeof g_nv_path, "%s/%s.nv", exe_dir, nv_base);
        snprintf(inipath, sizeof inipath, "%s/%s.ini", exe_dir, ib);
    }
    nv_load(b);
    model2_reset(b);

    /* Headless mode */
    if (nframes > 0) {
        int f;
        unsigned long total = 0;
        int16_t buf[2048 * 2];
        for (f = 1; f <= nframes; f++) {
            model2_controls c;
            script_controls(script, f, &c);
            model2_set_controls(b, &c);
            model2_frame(b);
            while (model2_audio_avail(b) > 0) {
                int got = model2_audio_take(b, buf, 2048);
                total += (unsigned long)got;
            }
            if (framedir && framedir[0]) {
                char p[1024];
                snprintf(p, sizeof p, "%s/frame_%04d.ppm", framedir, f);
                write_ppm(p, model2_pixels(b));
            }
        }
        printf("model2 %s frames %d audio %lu\n", model2_set_name(model2_machine_id(b)), nframes, total);
        nv_save(b);
        model2_destroy(b);
        return 0;
    }

    init_controls();
    if (inipath[0]) ini_read(inipath);

    /* Interactive SDL2 mode */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        model2_destroy(b);
        return 1;
    }
    {
        char title[256];
        SDL_Window *win;
        SDL_Renderer *ren;
        SDL_Texture *tex;
        SDL_AudioSpec want, have;
        SDL_AudioDeviceID audio;
        SDL_GameController *pads[4] = {0};
        int npad = 0, i, quit = 0, stat_frames = 0;
        Uint64 last = 0, stat_t = SDL_GetPerformanceCounter();
        double acc = 0.0;
        int ww0 = g_ui.win_w >= MODEL2_W ? g_ui.win_w : MODEL2_W * 2;
        int wh0 = g_ui.win_h >= MODEL2_H + MENU_H ? g_ui.win_h : MODEL2_H * 2 + MENU_H;
        Uint32 wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
        if (g_ui.fullscreen) { wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP; g_fs_hide = 1; }

        for (i = 0; i < SDL_NumJoysticks() && npad < 4; i++)
            if (SDL_IsGameController(i)) {
                SDL_GameController *gc = SDL_GameControllerOpen(i);
                if (gc) pads[npad++] = gc;
            }

        snprintf(title, sizeof title, "%s - ArcadePort", model2_title(model2_machine_id(b)));
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww0, wh0, wflags);
        if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); model2_destroy(b); SDL_Quit(); return 1; }
        SDL_SetWindowMinimumSize(win, MODEL2_W, MODEL2_H + MENU_H);
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (g_ui.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) { SDL_DestroyWindow(win); model2_destroy(b); SDL_Quit(); return 1; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MODEL2_W, MODEL2_H);

        g_m2_board = b;
        memset(&want, 0, sizeof want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = m2_audio_cb;
        audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio) {
            model2_set_audio_rate(b, have.freq);
            SDL_PauseAudioDevice(audio, 0);
        }

        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            model2_controls c;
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
                                if (item == 0) { model2_reset(b); g_m2_paused = 0; nv_save(b); }
                                else if (item == 1) g_m2_paused = !g_m2_paused;
                                else if (item == 2) quit = 1;
                            } else if (g_menu == 2) {
                                if (item == 0) g_ui.integer = !g_ui.integer;
                                else if (item == 1) { ap_slider_begin(&g_slider, &g_ui.crt, 0, 100, 5, bx, MENU_BOX_W, x); keep_menu = 1; }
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
                            if (inipath[0]) ini_write(inipath);
                        }
                        if (!keep_menu) g_menu = 0;
                    }
                }
                if (ev.type == SDL_MOUSEMOTION && g_slider.active) ap_slider_motion(&g_slider, ev.motion.x);
                if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && ap_slider_end(&g_slider)) { if (inipath[0]) ini_write(inipath); }
                if (ev.type == SDL_KEYDOWN && g_menu) {
                    SDL_Scancode ssc = ev.key.keysym.scancode;
                    if (g_menu == 2 && ap_slider_key(ssc, &g_ui.crt, 0, 100, 5)) { if (inipath[0]) ini_write(inipath); }
                    else if (g_menu == 4 && ap_slider_key(ssc, &g_ui.volume, 0, 100, 5)) { if (inipath[0]) ini_write(inipath); }
                }
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    SDL_Scancode sc = ev.key.keysym.scancode;
                    SDL_Keymod mod = SDL_GetModState();
                    if (sc == SDL_SCANCODE_ESCAPE) {
                        if (g_menu) g_menu = 0;
                        else if (g_ui.fullscreen) { apply_fullscreen(win, 0); if (inipath[0]) ini_write(inipath); }
                        else quit = 1;
                    }
                    if (sc == SDL_SCANCODE_F5) model2_reset(b);
                    if (sc == SDL_SCANCODE_F6) { g_ui.crt = (g_ui.crt + 25) % 125; if (inipath[0]) ini_write(inipath); }
                    if (sc == SDL_SCANCODE_F11) g_ui.show_fps = !g_ui.show_fps;
                    if (sc == SDL_SCANCODE_PAUSE || (sc == SDL_SCANCODE_P && (mod & KMOD_CTRL))) g_m2_paused = !g_m2_paused;
                    if (sc == SDL_SCANCODE_M && (mod & KMOD_CTRL)) g_ui.mute = !g_ui.mute;
                    if (sc == SDL_SCANCODE_RETURN && (mod & KMOD_ALT)) {
                        apply_fullscreen(win, !g_ui.fullscreen);
                        if (inipath[0]) ini_write(inipath);
                    }
                }
            }
            keys = SDL_GetKeyboardState(NULL);
            read_controls(keys, pads, npad, &c);
            model2_set_controls(b, &c);

            {
                Uint64 now = SDL_GetPerformanceCounter();
                double freq = (double)SDL_GetPerformanceFrequency();
                int ran = 0;
                if (!last) last = now;
                acc += (double)(now - last) / freq * MODEL2_FPS;
                last = now;
                if (acc > 4.0) acc = 4.0;
                if (!g_m2_paused) {
                    if (audio) SDL_LockAudioDevice(audio);
                    while (acc >= 1.0 && ran < 3) {
                        model2_frame(b);
                        acc -= 1.0;
                        ran++;
                    }
                    if (model2_audio_avail(b) > 4096) model2_audio_drop(b, 2048);
                    if (audio) SDL_UnlockAudioDevice(audio);
                } else acc = 0.0;
                stat_frames += ran;
                {
                    double secs = (double)(now - stat_t) / freq;
                    if (secs >= 1.0) {
                        snprintf(g_fps_text, sizeof g_fps_text, "FPS %.1f", stat_frames / secs);
                        stat_frames = 0; stat_t = now;
                        nv_save(b);
                    }
                }
            }

            SDL_UpdateTexture(tex, NULL, model2_pixels(b), MODEL2_W * 4);
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            {
                int ww = 0, wh = 0, top = g_fs_hide ? 0 : MENU_H;
                SDL_Rect dst;
                SDL_GetRendererOutputSize(ren, &ww, &wh);
                {
                    int aw = ww, ah = wh - top;
                    if (ah < 1) ah = 1;
                    if (g_ui.integer && aw >= MODEL2_W && ah >= MODEL2_H) {
                        int s = aw / MODEL2_W < ah / MODEL2_H ? aw / MODEL2_W : ah / MODEL2_H;
                        dst.w = MODEL2_W * s; dst.h = MODEL2_H * s;
                    } else if (aw * 3 > ah * 4) {
                        dst.h = ah; dst.w = (ah * 4) / 3;
                    } else {
                        dst.w = aw; dst.h = (aw * 3) / 4;
                    }
                    dst.x = (ww - dst.w) / 2;
                    dst.y = top + (ah - dst.h) / 2;
                }
                SDL_RenderCopy(ren, tex, NULL, &dst);
                if (g_ui.crt > 0) draw_scanlines(ren, &dst, g_ui.crt);
                if (g_ui.show_fps && g_fps_text[0]) menu_text(ren, 6, top + 6, g_fps_text, (SDL_Color){255, 255, 0, 255});
                if (!g_fs_hide) {
                    SDL_Rect bar = {0, 0, ww, MENU_H};
                    SDL_SetRenderDrawColor(ren, 28, 32, 40, 255);
                    SDL_RenderFillRect(ren, &bar);
                    for (i = 0; i < 4; i++) {
                        SDL_Rect hl = {4 + i * MENU_SLOT, 2, MENU_SLOT - 4, MENU_H - 4};
                        if (g_menu == i + 1) { SDL_SetRenderDrawColor(ren, 60, 70, 90, 255); SDL_RenderFillRect(ren, &hl); }
                        menu_text(ren, 8 + i * MENU_SLOT, 7, g_menu_names[i], (SDL_Color){220, 224, 230, 255});
                    }
                    if (g_status[0]) menu_text(ren, 8 + 4 * MENU_SLOT + 12, 7, g_status, (SDL_Color){255, 210, 90, 255});
                    if (g_menu) {
                        char items[6][40];
                        int n = menu_items(g_menu, items), k;
                        SDL_Rect box = {box_x(g_menu, ww), MENU_H, MENU_BOX_W, 8 + 16 * n};
                        SDL_SetRenderDrawColor(ren, 36, 42, 54, 255);
                        SDL_RenderFillRect(ren, &box);
                        for (k = 0; k < n; k++) { menu_text(ren, box.x + 6, box.y + 6 + k * 16, items[k], (SDL_Color){240, 240, 240, 255}); if (g_menu == 2 && k == 1) ap_slider_draw(ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.crt, 0, 100); else if (g_menu == 4 && k == 0) ap_slider_draw(ren, box.x, box.y + 6 + k * 16, MENU_BOX_W, g_ui.volume, 0, 100); }
                    }
                }
            }
            SDL_RenderPresent(ren);
            if (!g_ui.vsync) SDL_Delay(1);
        }

        if (audio) SDL_CloseAudioDevice(audio);
        {
            Uint32 fl = SDL_GetWindowFlags(win);
            if (!(fl & (SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)))
                SDL_GetWindowSize(win, &g_ui.win_w, &g_ui.win_h);
            if (inipath[0]) ini_write(inipath);
        }
        g_m2_board = NULL;
        for (i = 0; i < npad; i++) SDL_GameControllerClose(pads[i]);
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
    }

    nv_save(b);
    model2_destroy(b);
    return 0;
}

#define _POSIX_C_SOURCE 200809L
#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#endif

#include "arcadeport/boards/leland.h"
#include "arcadeport/boards/cps2.h"
#include "arcadeport/boards/cps1.h"
#include "cps1_run.h"
#include "arcadeport/boards/pacman.h"
#include "arcadeport/boards/dkong.h"
#include "dkong_run.h"
#include "arcadeport/boards/invaders.h"
#include "invaders_run.h"
#include "arcadeport/boards/frogger.h"
#include "frogger_run.h"
#include "arcadeport/boards/centiped.h"
#include "centiped_run.h"
#include "arcadeport/boards/midtunit.h"
#include "midtunit_run.h"
#include "arcadeport/boards/simpsons.h"
#include "simpsons_run.h"
#include "arcadeport/boards/tmnt.h"
#include "tmnt_run.h"
#include "arcadeport/boards/model2.h"
#include "model2_run.h"
#include "arcadeport/boards/galaga.h"
#include "arcadeport/boards/williams.h"
#include "arcadeport/boards/atarivec.h"
#include "controls_ui.h"
#include "slider_ui.h"
static ap_slider_drag g_apslider;

extern int pacman_app_is_set(const char *name);
extern int pacman_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                          int overlay_id, const char *zip, const char *machine_arg,
                          int nframes, const char *framedir, const char *script, const char *wavpath,
                          const char *exe_dir, const char *ini_base);
extern int galaga_app_is_set(const char *name);
extern int galaga_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                          int overlay_id, const char *zip, const char *machine_arg,
                          int nframes, const char *framedir, const char *script, const char *wavpath,
                          const char *exe_dir, const char *ini_base);
extern int williams_app_is_set(const char *name);
extern int williams_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                          int overlay_id, const char *zip, const char *machine_arg,
                          int nframes, const char *framedir, const char *script, const char *wavpath,
                          const char *exe_dir, const char *ini_base);
extern int atarivec_app_is_set(const char *name);
extern int atarivec_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                          int overlay_id, const char *zip, const char *machine_arg,
                          int nframes, const char *framedir, const char *script, const char *wavpath,
                          const char *exe_dir, const char *ini_base);
extern int cps2_app_is_set(const char *name);
extern int cps2_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                 int overlay_id, const char *zip, const char *machine_arg,
                 int nframes, const char *framedir, const char *script, const char *wavpath,
                 const char *exe_dir, const char *ini_base);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

#define MENU_H 22
#define MENU_SLOT 64
#define MENU_BOX_W 168
/* Smallest window: one 1x game picture plus the menu bar. */
#define MIN_WIN_W LELAND_W
#define MIN_WIN_H (LELAND_H + MENU_H)

typedef struct settings {
    int scale;
    int fullscreen;
    int vsync;
    int crt;
    int volume;
    int mute;
    int sensitivity;
    int service;
    int key_left, key_right, key_gas, key_nitro;
    int player;
    int show_fps;
    int win_w, win_h;   /* restored (not maximized) window size, 0 = from scale */
    int maximized;
    int integer_scale;  /* whole-number picture scale inside the window */
} settings;

static settings g_set;
static leland_t *g_board;
static int g_have_game;
static char g_status[160];
static char g_exe[1024];
static char g_ini[1100];
static char g_log[1100];
static ap_controls g_ctl;
static int g_fs_hide;   /* fullscreen: hide the drawn top menu bar */
static size_t g_dir_len;    /* length of the exe directory prefix in g_ini */
static int g_embedded;      /* the game image came from this exe */
static int g_frame_no;
static volatile int g_audio_under;
static int stat_log_due;

static void setup_controls(void);
static void defaults(void) {
    memset(&g_set, 0, sizeof g_set);
    g_set.scale = 2;
    g_set.vsync = 1;
    g_set.crt = 25;
    g_set.volume = 80;
    g_set.sensitivity = 80;
    g_set.show_fps = 1;
    g_set.integer_scale = 0;
    g_set.key_left = SDL_SCANCODE_LEFT;
    g_set.key_right = SDL_SCANCODE_RIGHT;
    g_set.key_gas = SDL_SCANCODE_Z;
    g_set.key_nitro = SDL_SCANCODE_X;
    setup_controls();
}

/* Super Off-Road: per-player keyboard + gamepad bindings. */
static void setup_controls(void) {
    static const int dk[3][6] = {
        {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_5, SDL_SCANCODE_1},
        {SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_6, SDL_SCANCODE_2},
        {SDL_SCANCODE_F, SDL_SCANCODE_H, SDL_SCANCODE_T, SDL_SCANCODE_G, SDL_SCANCODE_7, SDL_SCANCODE_3}};
    static const int dp[6] = {AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 0), AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 1),
        AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A),
        AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START)};
    static const int dpd[4] = {AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT), -1, -1};
    int p, a;
    ap_controls_init(&g_ctl, 3);
    ap_controls_action(&g_ctl, AP_LEFT, "Steer Left", "left");
    ap_controls_action(&g_ctl, AP_RIGHT, "Steer Right", "right");
    ap_controls_action(&g_ctl, AP_B1, "Gas", "gas");
    ap_controls_action(&g_ctl, AP_B2, "Nitro", "nitro");
    ap_controls_action(&g_ctl, AP_COIN, "Coin", "coin");
    ap_controls_action(&g_ctl, AP_START, "Start", "start");
    for (p = 0; p < 3; p++) {
        const int acts[6] = {AP_LEFT, AP_RIGHT, AP_B1, AP_B2, AP_COIN, AP_START};
        for (a = 0; a < 6; a++) {
            g_ctl.def_key[p][acts[a]] = dk[p][a];
            g_ctl.def_pad[p][acts[a]] = dp[a];
        }
        (void)dpd;
    }
    ap_controls_reset(&g_ctl, -1);
}

static void exe_path(void) {
#ifdef _WIN32
    GetModuleFileNameA(NULL, g_exe, sizeof g_exe);
#else
    ssize_t n = readlink("/proc/self/exe", g_exe, sizeof g_exe - 1);
    if (n < 0) n = 0;
    g_exe[n] = 0;
#endif
    snprintf(g_ini, sizeof g_ini, "%s", g_exe);
    {
        char *slash = strrchr(g_ini, '/');
        char *bslash = strrchr(g_ini, '\\');
        char *cut = slash > bslash ? slash : bslash;
        if (cut) {
            /* Settings and log are named after the exe, so two packed games
               in one folder keep separate files: SuperOffRoad.exe uses
               SuperOffRoad.ini, arcadeport.exe keeps arcadeport.ini. */
            char base[256];
            char *ext;
            snprintf(base, sizeof base, "%s", g_exe + (cut + 1 - g_ini));
            ext = strrchr(base, '.');
            if (ext && (strcmp(ext, ".exe") == 0 || strcmp(ext, ".EXE") == 0)) *ext = 0;
            if (!base[0]) snprintf(base, sizeof base, "arcadeport");
            g_dir_len = (size_t)(cut + 1 - g_ini);
            snprintf(cut + 1, sizeof g_ini - g_dir_len, "%s.ini", base);
            snprintf(g_log, sizeof g_log, "%s", g_ini);
            {
                char *dot = strrchr(g_log, '.');
                if (dot) snprintf(dot, sizeof g_log - (size_t)(dot - g_log), ".log");
            }
        } else {
            snprintf(g_ini, sizeof g_ini, "arcadeport.ini");
            snprintf(g_log, sizeof g_log, "arcadeport.log");
        }
    }
}

static void append_log(const char *text) {
    FILE *f;
    if (!g_log[0] || !text || !text[0]) return;
    f = fopen(g_log, "a");
    if (!f) return;
    fputs(text, f);
    if (text[strlen(text) - 1] != '\n') fputc('\n', f);
    fclose(f);
}

static void note_load(const char *status) {
    const char *detail = g_board ? leland_load_log(g_board) : "";
    append_log(status);
    if (detail && detail[0]) append_log(detail);
}

static int write_ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", LELAND_W, LELAND_H);
    for (i = 0; i < LELAND_W * LELAND_H; i++) {
        uint8_t rgb[3];
        rgb[0] = (uint8_t)((px[i] >> 16) & 255);
        rgb[1] = (uint8_t)((px[i] >> 8) & 255);
        rgb[2] = (uint8_t)(px[i] & 255);
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    return 0;
}

static void log_cpus(int frame) {
    leland_cpu_state st;
    char line[240];
    leland_read_cpu(g_board, &st);
    snprintf(line, sizeof line,
             "frame %d blank=%d master PC=%04x IFF=%u slave PC=%04x sound %04x:%04x irqs=%d\n",
             frame, st.blank, st.master_pc, st.master_iff, st.slave_pc, st.sound_cs, st.sound_ip, st.irqs);
    append_log(line);
    if (st.blank) {
        snprintf(g_status, sizeof g_status, "blank f%d master %04x slave %04x sound %04x:%04x",
                 frame, st.master_pc, st.slave_pc, st.sound_cs, st.sound_ip);
    }
}

static void load_ini(void) {
    FILE *f = fopen(g_ini, "r");
    char line[128];
    defaults();
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int v = 0;
        if (sscanf(line, "scale=%d", &v) == 1) g_set.scale = v;
        else if (sscanf(line, "fullscreen=%d", &v) == 1) g_set.fullscreen = v;
        else if (sscanf(line, "vsync=%d", &v) == 1) g_set.vsync = v;
        else if (sscanf(line, "crt=%d", &v) == 1) g_set.crt = v;
        else if (sscanf(line, "volume=%d", &v) == 1) g_set.volume = v;
        else if (sscanf(line, "mute=%d", &v) == 1) g_set.mute = v;
        else if (sscanf(line, "sensitivity=%d", &v) == 1) g_set.sensitivity = v;
        else if (sscanf(line, "service=%d", &v) == 1) g_set.service = v;
        else if (sscanf(line, "key_left=%d", &v) == 1) g_set.key_left = v;
        else if (sscanf(line, "key_right=%d", &v) == 1) g_set.key_right = v;
        else if (sscanf(line, "key_gas=%d", &v) == 1) g_set.key_gas = v;
        else if (sscanf(line, "key_nitro=%d", &v) == 1) g_set.key_nitro = v;
        else if (sscanf(line, "player=%d", &v) == 1) g_set.player = v;
        else if (sscanf(line, "show_fps=%d", &v) == 1) g_set.show_fps = v;
        else if (sscanf(line, "win_w=%d", &v) == 1) g_set.win_w = v;
        else if (sscanf(line, "win_h=%d", &v) == 1) g_set.win_h = v;
        else if (sscanf(line, "maximized=%d", &v) == 1) g_set.maximized = v;
        else if (sscanf(line, "integer_scale=%d", &v) == 1) g_set.integer_scale = v;
    }
    fclose(f);
    /* Older inis: P1 keyboard follows the old key_* values until rebind. */
    g_ctl.def_key[0][AP_LEFT] = g_set.key_left;
    g_ctl.def_key[0][AP_RIGHT] = g_set.key_right;
    g_ctl.def_key[0][AP_B1] = g_set.key_gas;
    g_ctl.def_key[0][AP_B2] = g_set.key_nitro;
    ap_controls_load(&g_ctl, g_ini);
    if (g_set.scale < 1) g_set.scale = 1;
    if (g_set.scale > 6) g_set.scale = 6;
    if (g_set.crt < 0) g_set.crt = 0;
    if (g_set.crt > 100) g_set.crt = 100;
    if (g_set.volume < 0) g_set.volume = 0;
    if (g_set.volume > 100) g_set.volume = 100;
    if (g_set.sensitivity < 10) g_set.sensitivity = 10;
    if (g_set.sensitivity > 200) g_set.sensitivity = 200;
    if (g_set.win_w < MIN_WIN_W || g_set.win_h < MIN_WIN_H || g_set.win_w > 16384 || g_set.win_h > 16384)
        g_set.win_w = g_set.win_h = 0;
}

static void save_ini(void) {
    FILE *f = fopen(g_ini, "w");
    if (!f) return;
    fprintf(f, "scale=%d\nfullscreen=%d\nvsync=%d\ncrt=%d\nvolume=%d\nmute=%d\n",
            g_set.scale, g_set.fullscreen, g_set.vsync, g_set.crt, g_set.volume, g_set.mute);
    fprintf(f, "sensitivity=%d\nservice=%d\nplayer=%d\nshow_fps=%d\n", g_set.sensitivity, g_set.service, g_set.player, g_set.show_fps);
    fprintf(f, "win_w=%d\nwin_h=%d\nmaximized=%d\ninteger_scale=%d\n",
            g_set.win_w, g_set.win_h, g_set.maximized, g_set.integer_scale);
    fprintf(f, "key_left=%d\nkey_right=%d\nkey_gas=%d\nkey_nitro=%d\n",
            g_set.key_left, g_set.key_right, g_set.key_gas, g_set.key_nitro);
    ap_controls_write(f, &g_ctl);
    fclose(f);
}

static int overlay_open(FILE **out, uint32_t *size) {
    FILE *f = fopen(g_exe, "rb");
    uint8_t tail[8];
    if (!f) return 0;
    if (fseek(f, -8, SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    if (fread(tail, 1, 8, f) != 8) {
        fclose(f);
        return 0;
    }
    if (memcmp(tail + 4, "APGX", 4) != 0) {
        fclose(f);
        return 0;
    }
    *size = (uint32_t)tail[0] | ((uint32_t)tail[1] << 8) | ((uint32_t)tail[2] << 16) | ((uint32_t)tail[3] << 24);
    if (fseek(f, -((long)*size + 8), SEEK_END) != 0) {
        fclose(f);
        return 0;
    }
    *out = f;
    return 1;
}

static uint32_t bgr233(uint8_t raw) {
    static const uint8_t pal3[8] = {0, 36, 73, 109, 146, 182, 219, 255};
    static const uint8_t pal2[4] = {0, 85, 170, 255};
    return 0xff000000u | ((uint32_t)pal3[raw & 7] << 16) | ((uint32_t)pal3[(raw >> 3) & 7] << 8) | pal2[(raw >> 6) & 3];
}

static int run_demo(const char *dump) {
    static const uint8_t prog[] = {
        0x3e, 0x03, 0xd3, 0xc9, 0x3e, 0x07, 0x21, 0x00, 0xf0, 0x77, 0x76
    };
    leland_t *b = leland_create(LELAND_OFFROAD);
    const uint8_t halt = 0x76;
    if (!b) return 1;
    leland_load_region(b, "master", prog, sizeof prog);
    leland_load_region(b, "slave", &halt, 1);
    leland_run(b, 400);
    leland_render(b);
    if (leland_pixels(b)[0] != bgr233(0x07)) {
        fprintf(stderr, "demo frame mismatch\n");
        leland_destroy(b);
        return 1;
    }
    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (!f) {
            leland_destroy(b);
            return 1;
        }
        fwrite(leland_pixels(b), 4, (size_t)LELAND_W * LELAND_H, f);
        fclose(f);
    }
    leland_destroy(b);
    printf("demo frame: ok\n");
    return 0;
}

static const uint8_t *glyph(char c) {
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

static void draw_text(SDL_Renderer *r, int x, int y, const char *s, SDL_Color col) {
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, 255);
    for (; *s; s++, x += 6) {
        const uint8_t *rows = glyph(*s);
        int row, colb;
        for (row = 0; row < 7; row++)
            for (colb = 0; colb < 5; colb++)
                if (rows[row] & (0x10 >> colb)) {
                    SDL_Rect px = {x + colb, y + row, 1, 1};
                    SDL_RenderFillRect(r, &px);
                }
    }
}

static void audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 2;
    int i;
    (void)ud;
    if (!g_board || g_set.mute || !g_have_game) {
        memset(stream, 0, (size_t)len);
        return;
    }
    if (leland_audio_fill(g_board) < n) g_audio_under++;
    leland_mix(g_board, dst, n);
    for (i = 0; i < n; i++) dst[i] = (int16_t)((int)dst[i] * g_set.volume / 100);
}

static void apply_crt(uint32_t *dst, const uint32_t *src) {
    int i;
    int keep = 100 - g_set.crt / 2;
    if (keep < 20) keep = 20;
    for (i = 0; i < LELAND_W * LELAND_H; i++) {
        uint32_t p = src[i];
        if ((i / LELAND_W) & 1) {
            uint32_t r = ((p >> 16) & 255) * (unsigned)keep / 100;
            uint32_t g = ((p >> 8) & 255) * (unsigned)keep / 100;
            uint32_t b = (p & 255) * (unsigned)keep / 100;
            p = 0xff000000u | (r << 16) | (g << 8) | b;
        }
        dst[i] = p;
    }
}

static const char *machine_name(leland_machine id) {
    if (id == LELAND_OFFROADT) return "Super Off-Road Track-Pak";
    if (id == LELAND_OFFROADT2P) return "Super Off-Road Track-Pak 2P";
    return "Super Off-Road";
}

static const char *machine_tag(leland_machine id) {
    if (id == LELAND_OFFROADT) return "offroadt";
    if (id == LELAND_OFFROADT2P) return "offroadt2p";
    return "offroad";
}

/* EEPROM + battery RAM live in <exe dir>/<set>.nv, beside the ini. Only
   the window app reads and writes it; headless runs start clean so their
   output stays comparable with MAME. */
static void nv_path(char *out, size_t n) {
    snprintf(out, n, "%.*s%s.nv", (int)g_dir_len, g_ini, machine_tag(leland_machine_id(g_board)));
}

static void nv_load(void) {
    char path[1200], line[1300];
    size_t need = leland_nvram_size(), got;
    uint8_t *buf;
    FILE *f;
    if (!g_board || !g_have_game) return;
    nv_path(path, sizeof path);
    f = fopen(path, "rb");
    if (!f) return;
    buf = (uint8_t *)malloc(need + 1);
    got = buf ? fread(buf, 1, need + 1, f) : 0;
    fclose(f);
    if (buf && got == need && leland_nvram_load(g_board, buf, need) == 0)
        snprintf(line, sizeof line, "save data loaded from %s", path);
    else
        snprintf(line, sizeof line, "save data in %s ignored (wrong size or format)", path);
    free(buf);
    append_log(line);
}

static void nv_save(void) {
    char path[1200];
    size_t need = leland_nvram_size();
    uint8_t *buf;
    FILE *f;
    if (!g_board || !g_have_game) return;
    buf = (uint8_t *)malloc(need);
    if (!buf) return;
    leland_nvram_save(g_board, buf);
    nv_path(path, sizeof path);
    f = fopen(path, "wb");
    if (f) {
        fwrite(buf, 1, need, f);
        fclose(f);
    }
    free(buf);
}

static int menu_count(int menu) {
    static const int counts[5] = {4, 4, 6, 2, 1};
    if (menu < 1 || menu > 5) return 0;
    if (menu == 1 && g_embedded) return 3;
    return counts[menu - 1];
}

static int menu_box_x(int menu, int win_w) {
    int x = 8 + (menu - 1) * MENU_SLOT;
    if (x + MENU_BOX_W > win_w) x = win_w - MENU_BOX_W;
    return x < 0 ? 0 : x;
}

/* Fit the 4:3 picture into the area under the menu bar and center it.
   Integer mode uses the largest whole multiple that fits. */
static void leland_fullscreen(SDL_Window *win, int on) {
    g_fs_hide = on;
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

#define MENU_TOP (g_fs_hide ? 0 : MENU_H)
static void layout(int win_w, int win_h, SDL_Rect *dst) {
    int aw = win_w, ah = win_h - MENU_TOP;
    if (aw < 1) aw = 1;
    if (ah < 1) ah = 1;
    if (g_set.integer_scale) {
        int s = aw / LELAND_W < ah / LELAND_H ? aw / LELAND_W : ah / LELAND_H;
        if (s < 1) s = 1;
        dst->w = LELAND_W * s;
        dst->h = LELAND_H * s;
    } else if (labs((long)aw * LELAND_H - (long)ah * LELAND_W) < LELAND_W) {
        /* 4:3 within a pixel of rounding: fill edge to edge, no bars. */
        dst->w = aw;
        dst->h = ah;
    } else if ((long)aw * LELAND_H > (long)ah * LELAND_W) {
        dst->h = ah;
        dst->w = ah * LELAND_W / LELAND_H;
    } else {
        dst->w = aw;
        dst->h = aw * LELAND_H / LELAND_W;
    }
    dst->x = (win_w - dst->w) / 2;
    dst->y = MENU_TOP + (ah - dst->h) / 2;
}

/* Client size whose game area (below the menu bar) is exactly 4:3.
   by_width: keep the width and derive the height, else the reverse. */
static void snap43(int by_width, int *w, int *h) {
    int gw = *w, gh = *h - MENU_H;
    if (by_width) gh = gw * LELAND_H / LELAND_W;
    else gw = gh * LELAND_W / LELAND_H;
    if (gw < LELAND_W || gh < LELAND_H) {
        gw = LELAND_W;
        gh = LELAND_H;
    }
    *w = gw;
    *h = gh + MENU_H;
}

#ifdef _WIN32
/* Lock the window border to 4:3 while the user drags it. SDL2 has no hook
   for this, so the SDL window procedure is subclassed for WM_SIZING only. */
static WNDPROC g_prev_proc;
static LRESULT CALLBACK sizing_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SIZING && lp) {
        RECT *r = (RECT *)lp;
        RECT frame = {0, 0, 0, 0};
        int fw, fh, cw, ch, by_width;
        AdjustWindowRectEx(&frame, (DWORD)GetWindowLongW(h, GWL_STYLE), FALSE,
                           (DWORD)GetWindowLongW(h, GWL_EXSTYLE));
        fw = frame.right - frame.left;
        fh = frame.bottom - frame.top;
        cw = (r->right - r->left) - fw;
        ch = (r->bottom - r->top) - fh;
        if (wp == WMSZ_LEFT || wp == WMSZ_RIGHT) by_width = 1;
        else if (wp == WMSZ_TOP || wp == WMSZ_BOTTOM) by_width = 0;
        else by_width = (long)(ch - MENU_H) * LELAND_W <= (long)cw * LELAND_H; /* corner: larger side wins */
        snap43(by_width, &cw, &ch);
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

/* Windows runs a modal loop while the border is dragged, so the main loop
   stops. Repaint the last frame from the resize events meanwhile, so the
   picture follows the border live. */
static SDL_Window *g_qp_win;
static SDL_Renderer *g_qp_ren;
static SDL_Texture *g_qp_tex;
static void draw_text(SDL_Renderer *r, int x, int y, const char *s, SDL_Color col);
static int SDLCALL live_resize(void *ud, SDL_Event *ev) {
    static const char *names[5] = {"Game", "Controls", "Video", "Audio", "Options"};
    (void)ud;
    if (ev->type == SDL_WINDOWEVENT && g_qp_ren &&
        (ev->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev->window.event == SDL_WINDOWEVENT_EXPOSED)) {
        int w, h, i;
        SDL_Rect dst, bar;
        SDL_GetRendererOutputSize(g_qp_ren, &w, &h);
        layout(w, h, &dst);
        bar.x = 0; bar.y = 0; bar.w = w; bar.h = MENU_H;
        SDL_SetRenderDrawColor(g_qp_ren, 12, 14, 18, 255);
        SDL_RenderClear(g_qp_ren);
        SDL_SetRenderDrawColor(g_qp_ren, 28, 32, 40, 255);
        SDL_RenderFillRect(g_qp_ren, &bar);
        for (i = 0; i < 5; i++) draw_text(g_qp_ren, 8 + i * MENU_SLOT, 7, names[i], (SDL_Color){220, 224, 230, 255});
        SDL_RenderCopy(g_qp_ren, g_qp_tex, NULL, &dst);
        SDL_RenderPresent(g_qp_ren);
    }
    return 1;
}
#endif

/* Remember the restored size and the maximized flag; returns 1 if changed. */
static int remember_window(SDL_Window *win) {
    Uint32 fl = SDL_GetWindowFlags(win);
    int changed = 0;
    if (fl & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MINIMIZED)) return 0;
    if (fl & SDL_WINDOW_MAXIMIZED) {
        if (!g_set.maximized) changed = 1;
        g_set.maximized = 1;
    } else {
        int w, h;
        SDL_GetWindowSize(win, &w, &h);
        if (g_set.maximized || w != g_set.win_w || h != g_set.win_h) changed = 1;
        g_set.maximized = 0;
        g_set.win_w = w;
        g_set.win_h = h;
    }
    return changed;
}

static leland_machine parse_machine(const char *s) {
    if (s && strcmp(s, "offroadt2p") == 0) return LELAND_OFFROADT2P;
    if (s && strcmp(s, "offroadt") == 0) return LELAND_OFFROADT;
    return LELAND_OFFROAD;
}


/* --script "f200-203:coin1,f260-262:start1,f300-:gas1,f300-:left1"
   Held inputs for the headless runner. fA-B holds frames A..B, fA-
   holds from A on, fA is one frame. Names: coin1..3, start1, start2,
   nitro1..3, gas1..3, left1..3, right1..3 (wheel turns while held). */
#define SCRIPT_MAX 64
typedef struct script_item {
    int from, to;
    char name[12];
} script_item;
static script_item g_script[SCRIPT_MAX];
static int g_script_n;

static void script_parse(const char *text) {
    const char *p = text;
    g_script_n = 0;
    while (*p && g_script_n < SCRIPT_MAX) {
        script_item *it = &g_script[g_script_n];
        int n = 0;
        while (*p == ' ' || *p == ',') p++;
        if (*p != 'f') break;
        p++;
        it->from = atoi(p);
        while (*p >= '0' && *p <= '9') p++;
        it->to = it->from;
        if (*p == '-') {
            p++;
            if (*p >= '0' && *p <= '9') {
                it->to = atoi(p);
                while (*p >= '0' && *p <= '9') p++;
            } else {
                it->to = 0x7fffffff;
            }
        }
        if (*p != ':') break;
        p++;
        while (*p && *p != ',' && n < (int)sizeof it->name - 1) it->name[n++] = *p++;
        it->name[n] = 0;
        g_script_n++;
    }
}

static void script_apply(int frame, leland_controls *ctl) {
    int i;
    memset(ctl, 0, sizeof *ctl);
    for (i = 0; i < g_script_n; i++) {
        const script_item *it = &g_script[i];
        const char *nm = it->name;
        int k;
        if (frame < it->from || frame > it->to) continue;
        k = nm[strlen(nm) - 1] - '1';
        if (k < 0 || k > 2) continue;
        if (strncmp(nm, "coin", 4) == 0) ctl->coin[k] = 1;
        else if (strncmp(nm, "start", 5) == 0) {
            if (k < 2) ctl->start[k] = 1;
            ctl->nitro[k] = 1; /* the 3-player boards start on the nitro button */
        } else if (strncmp(nm, "nitro", 5) == 0) ctl->nitro[k] = 1;
        else if (strncmp(nm, "gas", 3) == 0) ctl->pedal[k] = 255;
        else if (strncmp(nm, "left", 4) == 0) ctl->wheel_delta[k] -= 2;
        else if (strncmp(nm, "right", 5) == 0) ctl->wheel_delta[k] += 2;
    }
}


/* 16-bit mono PCM header at LSND rate (44100 Hz). */
static void wav_put32(FILE *f, unsigned long v) {
    unsigned char b[4];
    b[0] = (unsigned char)(v & 0xff); b[1] = (unsigned char)((v >> 8) & 0xff);
    b[2] = (unsigned char)((v >> 16) & 0xff); b[3] = (unsigned char)((v >> 24) & 0xff);
    fwrite(b, 1, 4, f);
}
static void wav_put16(FILE *f, unsigned v) {
    unsigned char b[2];
    b[0] = (unsigned char)(v & 0xff); b[1] = (unsigned char)((v >> 8) & 0xff);
    fwrite(b, 1, 2, f);
}
static void wav_header(FILE *f, long samples) {
    unsigned long data = (unsigned long)samples * 2;
    fwrite("RIFF", 1, 4, f); wav_put32(f, 36 + data);
    fwrite("WAVEfmt ", 1, 8, f); wav_put32(f, 16);
    wav_put16(f, 1); wav_put16(f, 1); wav_put32(f, 44100); wav_put32(f, 88200);
    wav_put16(f, 2); wav_put16(f, 16);
    fwrite("data", 1, 4, f); wav_put32(f, data);
}

/* ---------------- Phase 8b: zip versions + Version Selector ------------- */
#define AP_MAXVER 96
typedef struct ap_zipver { int cps2; int pm; int gg; int wm; int av; int c1; int dk; int iv; int fr; int cp; int mt; int sp; int m2; int tt; int id; char set[32]; char label[200]; } ap_zipver;

static uint8_t *ap_slurp(const char *path, size_t *n) {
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

/* All supported sets fully present in the zip (fast Central Directory scan). */
static int ap_zip_versions(const char *path, ap_zipver *out, int max) {
    size_t n = 0;
    uint8_t *zip = ap_slurp(path, &n);
    int ids[AP_MAXVER], nc, i, k = 0, m;
    if (!zip) return 0;
    for (m = LELAND_OFFROAD; m <= LELAND_OFFROADT2P && k < max; m++) {
        leland_t *b = leland_create((leland_machine)m);
        char err[160];
        if (b && leland_load_zip_mem(b, zip, n, err, sizeof err) == 0 && !strstr(leland_load_log(b), "MISMATCH")) {
            out[k].cps2 = 0;
            out[k].pm = 0;
            out[k].gg = 0;
            out[k].wm = 0;
            out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
            out[k].id = m;
            snprintf(out[k].set, sizeof out[k].set, "%s", m == LELAND_OFFROAD ? "offroad" : m == LELAND_OFFROADT ? "offroadt" : "offroadt2p");
            snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", machine_name((leland_machine)m), out[k].set);
            k++;
        }
        if (b) leland_destroy(b);
    }
    nc = cps2_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 1;
        out[k].pm = 0;
        out[k].gg = 0;
            out[k].wm = 0;
            out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", cps2_set_name((cps2_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", cps2_title((cps2_machine)ids[i]), out[k].set);
        k++;
    }
    nc = pacman_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0;
        out[k].pm = 1;
        out[k].gg = 0;
            out[k].wm = 0;
            out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", pacman_set_name((pacman_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", pacman_title((pacman_machine)ids[i]), out[k].set);
        k++;
    }
    nc = galaga_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0;
        out[k].pm = 0;
        out[k].gg = 1;
        out[k].wm = 0;
        out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", galaga_set_name((galaga_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", galaga_title((galaga_machine)ids[i]), out[k].set);
        k++;
    }
    nc = williams_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0;
        out[k].pm = 0;
        out[k].gg = 0;
        out[k].wm = 1;
        out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", williams_set_name((williams_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", williams_title((williams_machine)ids[i]), out[k].set);
        k++;
    }
    nc = atarivec_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0;
        out[k].pm = 0;
        out[k].gg = 0;
        out[k].wm = 0;
        out[k].av = 1; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", atarivec_set_name((atarivec_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", atarivec_title((atarivec_machine)ids[i]), out[k].set);
        k++;
    }
    nc = cps1_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0; out[k].pm = 0; out[k].gg = 0; out[k].wm = 0; out[k].av = 0; out[k].c1 = 1; out[k].dk = 0; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", cps1_set_name((cps1_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", cps1_title((cps1_machine)ids[i]), out[k].set);
        k++;
    }
    nc = dkong_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0; out[k].pm = 0; out[k].gg = 0; out[k].wm = 0; out[k].av = 0; out[k].c1 = 0; out[k].dk = 1; out[k].iv = 0; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", dkong_set_name((dkong_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", dkong_title((dkong_machine)ids[i]), out[k].set);
        k++;
    }
    nc = invaders_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0; out[k].pm = 0; out[k].gg = 0; out[k].wm = 0; out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 1; out[k].fr = 0; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", invaders_set_name((invaders_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", invaders_title((invaders_machine)ids[i]), out[k].set);
        k++;
    }
    nc = frogger_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        out[k].cps2 = 0; out[k].pm = 0; out[k].gg = 0; out[k].wm = 0; out[k].av = 0; out[k].c1 = 0; out[k].dk = 0; out[k].iv = 0; out[k].fr = 1; out[k].cp = 0; out[k].mt = 0; out[k].sp = 0; out[k].tt = 0;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", frogger_set_name((frogger_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", frogger_title((frogger_machine)ids[i]), out[k].set);
        k++;
    }
    nc = centiped_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        memset(&out[k], 0, sizeof out[k]); out[k].cp = 1;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", centiped_set_name((centiped_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", centiped_title((centiped_machine)ids[i]), out[k].set);
        k++;
    }
    nc = midtunit_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        memset(&out[k], 0, sizeof out[k]);
        out[k].mt = 1;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", midtunit_set_name((midtunit_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", midtunit_title((midtunit_machine)ids[i]), out[k].set);
        k++;
    }
    nc = simpsons_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        memset(&out[k], 0, sizeof out[k]);
        out[k].sp = 1;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", simpsons_set_name((simpsons_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", simpsons_title((simpsons_machine)ids[i]), out[k].set);
        k++;
    }
    nc = tmnt_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        memset(&out[k], 0, sizeof out[k]);
        out[k].tt = 1;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", tmnt_set_name((tmnt_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", tmnt_title((tmnt_machine)ids[i]), out[k].set);
        k++;
    }
    nc = model2_zip_variants(zip, n, ids, AP_MAXVER);
    for (i = 0; i < nc && k < max; i++) {
        memset(&out[k], 0, sizeof out[k]);
        out[k].m2 = 1;
        out[k].id = ids[i];
        snprintf(out[k].set, sizeof out[k].set, "%s", model2_set_name((model2_machine)ids[i]));
        snprintf(out[k].label, sizeof out[k].label, "%s   [%s]", model2_title((model2_machine)ids[i]), out[k].set);
        k++;
    }
    free(zip);
    return k;
}

static void ap_zip_stem(const char *path, char *stem, size_t n) {
    const char *b1 = strrchr(path, '/'), *b2 = strrchr(path, '\\'), *bn = path;
    size_t k;
    if (b1 && b1 + 1 > bn) bn = b1 + 1;
    if (b2 && b2 + 1 > bn) bn = b2 + 1;
    for (k = 0; bn[k] && bn[k] != '.' && k + 1 < n; k++) {
        char c = bn[k];
        stem[k] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    stem[k] = 0;
}

/* Picks the version to run. Returns index into v, or -1 if the user cancelled.
   interactive = 0 (headless runs, Linux builds) keeps the automatic choice:
   the set named like the zip file, else the first (parent) set. */
static int ap_pick_version(const char *path, const ap_zipver *v, int nv, int interactive) {
    char stem[64];
    int i, pre = 0;
    const char *labels[AP_MAXVER];
    if (nv <= 0) return -1;
    ap_zip_stem(path, stem, sizeof stem);
    for (i = 0; i < nv; i++)
        if (strcmp(v[i].set, stem) == 0) { pre = i; break; }
    /* puckman.zip also holds Pac-Man (Midway, the US set): start on that one. */
    /* Phase 20: simpsons.zip defaults to the 2-player set with character select. */
    if (v[pre].sp && strcmp(stem, "simpsons") == 0)
        for (i = 0; i < nv; i++)
            if (v[i].sp && strcmp(v[i].set, "simpsons2p") == 0) { pre = i; break; }
    if (v[pre].pm && strcmp(stem, "puckman") == 0)
        for (i = 0; i < nv; i++)
            if (v[i].pm && strcmp(v[i].set, "pacman") == 0) { pre = i; break; }
    if (nv == 1 || !interactive) return pre;
    for (i = 0; i < nv && i < AP_MAXVER; i++) labels[i] = v[i].label;
    {
        const char *b1 = strrchr(path, '/'), *b2 = strrchr(path, '\\'), *bn = path;
        int r;
        if (b1 && b1 + 1 > bn) bn = b1 + 1;
        if (b2 && b2 + 1 > bn) bn = b2 + 1;
        r = ap_version_dialog(bn, labels, nv, pre);
        if (r == -2) return pre;
        return r;
    }
}

#ifdef _WIN32
/* Starts a fresh arcadeport.exe with "<zip> --machine <set>" and returns 1. */
static int ap_relaunch_with(const char *zip, const char *set) {
    wchar_t exe[1024], wz[1200], ws[64], cmd[2600];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    if (!GetModuleFileNameW(NULL, exe, 1024)) return 0;
    MultiByteToWideChar(CP_UTF8, 0, zip, -1, wz, 1200);
    MultiByteToWideChar(CP_UTF8, 0, set, -1, ws, 64);
    swprintf(cmd, 2600, L"\"%ls\" \"%ls\" --machine %ls", exe, wz, ws);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}
#endif

int main(int argc, char **argv) {
    int i;
    const char *dump = NULL;
    const char *zip = NULL;
    const char *machine_arg = NULL;
    int demo = 0;
    int check = 0;
    int trace = 0;
    int nframes = 0;
    const char *framedir = NULL;
    const char *script = NULL;
    const char *wavpath = NULL;
    FILE *wav = NULL;
    long wav_samples = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "/?") == 0) {
            puts("ArcadePort runtime\n"
                 "usage: arcadeport [game.zip]            play a MAME zip you own (or drop it on the exe)\n"
                 "       arcadeport --demo                one synthetic frame\n"
                 "       arcadeport game.zip --frames N --dump-frames DIR --script \"f150-160:coin1,...\" --dump-wav out.wav\n"
                 "                                        headless, comparable run\n"
                 "       arcadeport --help                this text");
            return 0;
        }
        if (strcmp(argv[i], "--demo") == 0) demo = 1;
        else if (strcmp(argv[i], "--check") == 0) check = 1;
        else if (strcmp(argv[i], "--trace") == 0) trace = 1;
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) nframes = atoi(argv[++i]);
        else if (strcmp(argv[i], "--dump-frames") == 0 && i + 1 < argc) framedir = argv[++i];
        else if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) script = argv[++i];
        else if (strcmp(argv[i], "--dump-wav") == 0 && i + 1 < argc) wavpath = argv[++i];
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump = argv[++i];
        else if (strcmp(argv[i], "--machine") == 0 && i + 1 < argc) machine_arg = argv[++i];
        else if (argv[i][0] != '-') zip = argv[i];
    }
#ifdef _WIN32
    /* Phase 7c: a zip dropped on arcadeport.exe arrives as argv[1]. Re-read the
       command line as UTF-16 and convert to UTF-8 / ANSI so paths with
       non-ASCII folder names (and several AvP regions in one merged zip)
       open correctly whatever the active code page is. */
    if (zip) {
        int wargc = 0, k;
        wchar_t **wargv = CommandLineToArgvW(GetCommandLineW(), &wargc);
        static char u8zip[1200];
        if (wargv) {
            for (k = 1; k < wargc; k++) {
                if (wargv[k][0] == L'-') {
                    if (wcscmp(wargv[k], L"--frames") == 0 || wcscmp(wargv[k], L"--dump-frames") == 0 ||
                        wcscmp(wargv[k], L"--script") == 0 || wcscmp(wargv[k], L"--dump-wav") == 0 ||
                        wcscmp(wargv[k], L"--dump") == 0 || wcscmp(wargv[k], L"--machine") == 0) k++;
                    continue;
                }
                if (WideCharToMultiByte(CP_UTF8, 0, wargv[k], -1, u8zip, sizeof u8zip, NULL, NULL) > 0) {
                    FILE *zf = fopen(u8zip, "rb");
                    if (zf) { fclose(zf); zip = u8zip; }
                    else {
                        static char azip[1200];
                        if (WideCharToMultiByte(CP_ACP, 0, wargv[k], -1, azip, sizeof azip, NULL, NULL) > 0) {
                            zf = fopen(azip, "rb");
                            if (zf) { fclose(zf); zip = azip; }
                        }
                    }
                }
                break;
            }
            LocalFree(wargv);
        }
    }
#endif
    if (demo) return run_demo(dump);
    exe_path();
    load_ini();
    {
        /* CPS-2 dispatch: an embedded APG1 image with a CPS-2 machine id,
           --machine avsp..., or a zip that loads as a CPS-2 set. */
        int cps2_id = 0, pm_id = 0, gg_id = 0, wm_id = 0, av_id = 0, c1_id = 0, dk_id = 0, iv_id = 0, fr_id = 0, cp_id = 0, mt_id = 0, sp_id = 0, m2_id = 0, tt_id = 0;
        FILE *ov2 = NULL;
        uint32_t ov2_size = 0;
        uint8_t *ovbuf = NULL;
        if (cps2_app_is_set(machine_arg)) cps2_id = cps2_app_is_set(machine_arg);
        else if (pacman_app_is_set(machine_arg)) pm_id = pacman_app_is_set(machine_arg);
        else if (galaga_app_is_set(machine_arg)) gg_id = galaga_app_is_set(machine_arg);
        else if (williams_app_is_set(machine_arg)) wm_id = williams_app_is_set(machine_arg);
        else if (atarivec_app_is_set(machine_arg)) av_id = atarivec_app_is_set(machine_arg);
        else if (cps1_app_is_set(machine_arg)) c1_id = cps1_app_is_set(machine_arg);
        else if (dkong_app_is_set(machine_arg)) dk_id = dkong_app_is_set(machine_arg);
        else if (invaders_app_is_set(machine_arg)) iv_id = invaders_app_is_set(machine_arg);
        else if (frogger_app_is_set(machine_arg)) fr_id = frogger_app_is_set(machine_arg);
        else if (centiped_app_is_set(machine_arg)) cp_id = centiped_app_is_set(machine_arg);
        else if (midtunit_app_is_set(machine_arg)) mt_id = midtunit_app_is_set(machine_arg);
        else if (simpsons_app_is_set(machine_arg)) sp_id = simpsons_app_is_set(machine_arg);
        else if (model2_app_is_set(machine_arg)) m2_id = model2_app_is_set(machine_arg);
        else if (tmnt_app_is_set(machine_arg)) tt_id = tmnt_app_is_set(machine_arg);
        if (!machine_arg && overlay_open(&ov2, &ov2_size)) {
            char magic[4];
            uint8_t bb[4];
            if (fread(magic, 1, 4, ov2) == 4 && memcmp(magic, "APG1", 4) == 0 && fread(bb, 1, 4, ov2) == 4) {
                int mid = (int)((uint32_t)bb[0] | ((uint32_t)bb[1] << 8) | ((uint32_t)bb[2] << 16) | ((uint32_t)bb[3] << 24));
                if (cps2_is_machine(mid) || pacman_is_machine(mid) || galaga_is_machine(mid) || williams_is_machine(mid) || atarivec_is_machine(mid) || cps1_is_machine(mid) || dkong_is_machine(mid) || invaders_is_machine(mid) || frogger_is_machine(mid) || centiped_is_machine(mid) || midtunit_is_machine(mid) || simpsons_is_machine(mid) || model2_is_machine(mid) || tmnt_is_machine(mid)) {
                    if (pacman_is_machine(mid)) pm_id = mid; else if (galaga_is_machine(mid)) gg_id = mid; else if (williams_is_machine(mid)) wm_id = mid; else if (atarivec_is_machine(mid)) av_id = mid; else if (cps1_is_machine(mid)) c1_id = mid; else if (dkong_is_machine(mid)) dk_id = mid; else if (invaders_is_machine(mid)) iv_id = mid; else if (frogger_is_machine(mid)) fr_id = mid; else if (centiped_is_machine(mid)) cp_id = mid; else if (midtunit_is_machine(mid)) mt_id = mid; else if (simpsons_is_machine(mid)) sp_id = mid; else if (model2_is_machine(mid)) m2_id = mid; else if (tmnt_is_machine(mid)) tt_id = mid; else cps2_id = mid;
                    ovbuf = (uint8_t *)malloc(ov2_size);
                    fseek(ov2, -((long)ov2_size + 8), SEEK_END);
                    if (ovbuf && fread(ovbuf, 1, ov2_size, ov2) != ov2_size) { free(ovbuf); ovbuf = NULL; cps2_id = 0; pm_id = 0; gg_id = 0; wm_id = 0; av_id = 0; c1_id = 0; dk_id = 0; iv_id = 0; fr_id = 0; cp_id = 0; mt_id = 0; sp_id = 0; m2_id = 0; tt_id = 0; }
                }
            }
            fclose(ov2);
        }
        if (!cps2_id && !pm_id && !gg_id && !wm_id && !av_id && !c1_id && !dk_id && !iv_id && !fr_id && !cp_id && !mt_id && !sp_id && !m2_id && !tt_id && !machine_arg && zip) {
            /* Phase 8b: probe every supported set (the old probe only tried
               AvP Europe, so ddtod/ddsom zips fell through to the Leland
               loader and failed). Several versions -> Version Selector. */
            static ap_zipver vers[AP_MAXVER];
            int nv = ap_zip_versions(zip, vers, AP_MAXVER);
            if (nv > 0) {
                int interactive = !(nframes > 0 || check || dump);
                int pick = ap_pick_version(zip, vers, nv, interactive);
                if (pick < 0) return 0; /* Cancel */
                machine_arg = vers[pick].set;
                if (vers[pick].cps2) cps2_id = vers[pick].id;
                if (vers[pick].pm) pm_id = vers[pick].id;
                if (vers[pick].gg) gg_id = vers[pick].id;
                if (vers[pick].wm) wm_id = vers[pick].id;
                if (vers[pick].av) av_id = vers[pick].id;
                if (vers[pick].c1) c1_id = vers[pick].id;
                if (vers[pick].dk) dk_id = vers[pick].id;
                if (vers[pick].iv) iv_id = vers[pick].id;
                if (vers[pick].fr) fr_id = vers[pick].id;
                if (vers[pick].cp) cp_id = vers[pick].id;
                if (vers[pick].mt) mt_id = vers[pick].id;
                if (vers[pick].sp) sp_id = vers[pick].id;
                if (vers[pick].m2) m2_id = vers[pick].id;
                if (vers[pick].tt) tt_id = vers[pick].id;
            } else {
                const char *b1 = strrchr(zip, '/'), *b2 = strrchr(zip, '\\'), *bn = zip;
                char msg[512];
                if (b1 && b1 + 1 > bn) bn = b1 + 1;
                if (b2 && b2 + 1 > bn) bn = b2 + 1;
                snprintf(msg, sizeof msg, "%s: this version of ArcadePort does not support this zip (no matching game ROM set found).", bn);
                fprintf(stderr, "%s\n", msg);
                append_log(msg);
                if (nframes <= 0 && !check && !dump) {
                    if (SDL_Init(SDL_INIT_VIDEO) == 0) {
                        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Unsupported zip - ArcadePort", msg, NULL);
                        SDL_Quit();
                    }
                }
                free(ovbuf);
                return 1;
            }
        }
        if (gg_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = galaga_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? gg_id : 0, zip,
                                machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (av_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = atarivec_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? av_id : 0, zip,
                                machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (wm_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = williams_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? wm_id : 0, zip,
                                machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (pm_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = pacman_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? pm_id : 0, zip,
                                machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (dk_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = dkong_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? dk_id : 0, zip,
                               machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (iv_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = invaders_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? iv_id : 0, zip,
                               machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (fr_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = frogger_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? fr_id : 0, zip,
                               machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (cp_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = centiped_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? cp_id : 0, zip,
                               machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (m2_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = model2_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? m2_id : 0, zip,
                                machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (tt_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = tmnt_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? tt_id : 0, zip,
                              machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (sp_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = simpsons_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? sp_id : 0, zip,
                                  machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (mt_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = midtunit_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? mt_id : 0, zip,
                               machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (c1_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = cps1_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? c1_id : 0, zip,
                              machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
        if (cps2_id) {
            char dir[1100], base[300];
            int rc;
            snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
            snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
            { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
            rc = cps2_app_run(argc, argv, ovbuf, ovbuf ? ov2_size : 0, ovbuf ? cps2_id : 0, zip,
                              machine_arg, nframes, framedir, script, wavpath, dir, base);
            free(ovbuf);
            return rc;
        }
    }
    {
        /* Start a fresh log for this run instead of appending to old runs. */
        FILE *lf = g_log[0] ? fopen(g_log, "w") : NULL;
        if (lf) fclose(lf);
    }

    {
        FILE *ov = NULL;
        uint32_t ov_size = 0;
        leland_machine id = parse_machine(machine_arg);
        char err[160];
        if (!machine_arg && overlay_open(&ov, &ov_size)) {
            char magic[4];
            uint32_t mid = 0;
            uint8_t b[4];
            if (fread(magic, 1, 4, ov) == 4 && memcmp(magic, "APG1", 4) == 0 && fread(b, 1, 4, ov) == 4) {
                mid = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
                if (mid <= LELAND_OFFROADT2P) id = (leland_machine)mid;
            }
            fclose(ov);
            ov = NULL;
        }
        g_board = leland_create(id);
        if (!g_board) return 1;
        if (overlay_open(&ov, &ov_size)) {
            if (leland_read_gamebin(g_board, ov) == 0) {
                g_have_game = 1;
                g_embedded = 1;
                snprintf(g_status, sizeof g_status, "%s  (embedded copy)", machine_name(id));
            }
            fclose(ov);
        }
        if (!g_have_game && zip) {
            if (leland_load_zip(g_board, zip, err, sizeof err) == 0) {
                g_have_game = 1;
                snprintf(g_status, sizeof g_status, "%s", machine_name(id));
                note_load(g_status);
            } else {
                snprintf(g_status, sizeof g_status, "%s", err);
                note_load(g_status);
            }
        }
        if (nframes > 0) {
            int f;
            if (!g_have_game) {
                fprintf(stderr, "%s\n", g_status[0] ? g_status : "no game image");
                append_log(g_status);
                leland_destroy(g_board);
                return 1;
            }
            if (framedir) {
#ifdef _WIN32
                _mkdir(framedir);
#else
                mkdir(framedir, 0755);
#endif
            }
            fprintf(stderr, "log %s\n", g_log);
            fputs(leland_load_log(g_board), stderr);
            if (script) script_parse(script);
            if (wavpath) {
                wav = fopen(wavpath, "wb");
                if (!wav) fprintf(stderr, "could not write %s\n", wavpath);
                else wav_header(wav, 0);
            }
            for (f = 0; f < nframes; f++) {
                char path[512];
                if (g_script_n) {
                    leland_controls sc;
                    script_apply(f, &sc);
                    leland_set_controls(g_board, &sc);
                }
                leland_frame(g_board);
                if (wav) {
                    const int16_t *smp;
                    int ns = leland_frame_audio(g_board, &smp);
                    int k;
                    for (k = 0; k < ns; k++) {
                        unsigned char le[2];
                        le[0] = (unsigned char)(smp[k] & 0xff);
                        le[1] = (unsigned char)((smp[k] >> 8) & 0xff);
                        fwrite(le, 1, 2, wav);
                    }
                    wav_samples += ns;
                }
                if (framedir) {
                    snprintf(path, sizeof path, "%s/frame_%04d.ppm", framedir, f);
                    if (write_ppm(path, leland_pixels(g_board)) != 0) {
                        fprintf(stderr, "could not write %s\n", path);
                        break;
                    }
                }
                if (trace || f == 0 || f + 1 == nframes) log_cpus(f);
                else {
                    leland_cpu_state st;
                    leland_read_cpu(g_board, &st);
                    if (st.blank) log_cpus(f);
                }
            }
            log_cpus(nframes > 0 ? nframes - 1 : 0);
            if (wav) {
                fseek(wav, 0, SEEK_SET);
                wav_header(wav, wav_samples);
                fclose(wav);
                printf("wav %ld samples\n", wav_samples);
            }
            printf("frames %d\n", nframes);
            leland_destroy(g_board);
            return 0;
        }
        if (!g_have_game && !g_status[0])
            snprintf(g_status, sizeof g_status, "No game - Game Load or drop a zip");
        if (check) {
            if (!g_have_game) {
                fprintf(stderr, "%s\n", g_status);
                leland_destroy(g_board);
                return 1;
            }
            leland_run(g_board, 200);
            printf("loaded %s\n", machine_name(leland_machine_id(g_board)));
            leland_destroy(g_board);
            return 0;
        }
    }

    nv_load();
    /* Real pixels on scaled Windows desktops, so the menu text, the FPS
       overlay and integer scaling stay sharp instead of being stretched. */
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    {
        SDL_Window *win;
        SDL_Renderer *ren;
        SDL_Texture *tex;
        SDL_AudioDeviceID audio;
        SDL_AudioSpec want, have;
        uint32_t *crt_buf = (uint32_t *)malloc(sizeof(uint32_t) * LELAND_W * LELAND_H);
        int menu = 0;
        int paused = 0;
        Uint64 last_tick = 0;
        double frame_acc = 0.0;
        Uint64 stat_t = SDL_GetPerformanceCounter();
        int stat_frames = 0, stat_presents = 0, stat_under0 = 0;
        double stat_busy_ms = 0, stat_busy_max = 0;
        double fps_emu = 0, fps_present = 0, fps_pct = 0;
        int log_secs = 0;
        int nv_secs = 0;
        /* Non-Windows: after a resize settles, snap a restored window to a
           4:3 game area (Windows locks the border during the drag instead,
           and leaves Aero Snap layouts alone). */
        Uint32 snap_due = 0;
        int snap_w = 0, snap_h = 0;
        /* Maximize a few frames after the window is up, so the window
           manager has seen the saved size and Restore returns to it. */
        int max_pending = g_set.maximized && !g_set.fullscreen ? 3 : 0;
        int typing = 0;
        int binding = 0;
        char typed[512];
        int quit = 0;
        SDL_GameController *pad[3] = {0, 0, 0};
        const char *menus[5] = {"Game", "Controls", "Video", "Audio", "Options"};
        typed[0] = 0;
        if (!crt_buf) return 1;
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
        {
            int ww = g_set.win_w, wh = g_set.win_h;
            Uint32 flags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
            if (!ww || !wh) {
                /* First launch: half the screen width, 4:3 game area. */
                ap_default_window_size(MENU_H, &ww, &wh);
            }
            snap43(1, &ww, &wh); /* older inis may hold a non-4:3 size */
            if (g_set.fullscreen) { flags |= SDL_WINDOW_FULLSCREEN_DESKTOP; g_fs_hide = 1; }
            win = SDL_CreateWindow(g_embedded && g_have_game ? machine_name(leland_machine_id(g_board)) : "ArcadePort",
                                   SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww, wh, flags);
            if (!win) {
                fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
                return 1;
            }
            SDL_SetWindowMinimumSize(win, MIN_WIN_W, MIN_WIN_H);
#ifdef _WIN32
            hook_sizing(win);
#endif
        }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (g_set.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, LELAND_W, LELAND_H);
        SDL_GetWindowSize(win, &snap_w, &snap_h);
#ifdef _WIN32
        g_qp_win = win;
        g_qp_ren = ren;
        g_qp_tex = tex;
        SDL_AddEventWatch(live_resize, NULL);
#endif
        memset(&want, 0, sizeof want);
        want.freq = 44100;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = 1024;
        want.callback = audio_cb;
        audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio) {
            char line[200];
            SDL_PauseAudioDevice(audio, 0);
            snprintf(line, sizeof line, "audio: %s driver, %d Hz, %d ch, buffer %d",
                     SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "?",
                     have.freq, have.channels, have.samples);
            append_log(line);
        } else {
            char line[200];
            snprintf(line, sizeof line, "audio: could not open device: %s", SDL_GetError());
            append_log(line);
        }

        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            leland_controls ctl;
            int win_w, win_h, dw, dh, dx, dy;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) quit = 1;
                else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
#ifndef _WIN32
                    snap_due = SDL_GetTicks() + 150;
                    if (!snap_due) snap_due = 1;
#endif
                }
                else if (ev.type == SDL_DROPFILE && ev.drop.file && g_embedded) {
                    snprintf(g_status, sizeof g_status, "This exe has its game built in");
                    SDL_free(ev.drop.file);
                } else if (ev.type == SDL_DROPFILE && ev.drop.file) {
                    char err[160];
                    int cps2_drop = 0;
#ifdef _WIN32
                    {
                        /* Phase 8b: any supported zip dropped into the window:
                           list its versions (selector if several) and start
                           the chosen set in a fresh process. */
                        static ap_zipver dv[AP_MAXVER];
                        int dnv = ap_zip_versions(ev.drop.file, dv, AP_MAXVER);
                        if (dnv > 0) {
                            int pick = ap_pick_version(ev.drop.file, dv, dnv, 1);
                            if (pick >= 0 && ap_relaunch_with(ev.drop.file, dv[pick].set)) {
                                SDL_free(ev.drop.file);
                                quit = 1;
                                continue;
                            }
                            if (pick < 0) {
                                SDL_free(ev.drop.file);
                                continue;
                            }
                        }
                    }
#endif
                    nv_save();
                    if (leland_load_zip(g_board, ev.drop.file, err, sizeof err) == 0) {
                        g_have_game = 1;
                        nv_load();
                        paused = 0;
                        g_frame_no = 0;
                        snprintf(g_status, sizeof g_status, "dropped %s", machine_name(leland_machine_id(g_board)));
                        note_load(g_status);
                    } else {
                        cps2_t *probe = cps2_create(CPS2_AVSP);
                        char perr[160];
                        if (probe && cps2_load_zip(probe, ev.drop.file, perr, sizeof perr) == 0) cps2_drop = 1;
                        if (probe) cps2_destroy(probe);
                    }
                    if (cps2_drop) {
                        /* Phase 7c: a CPS-2 zip (e.g. merged avsp.zip) dropped on the window. */
                        char *dargv[2];
                        char dir[1100], base[300];
                        int rc;
                        dargv[0] = argv[0]; dargv[1] = ev.drop.file;
                        snprintf(dir, sizeof dir, "%.*s", (int)g_dir_len, g_ini);
                        snprintf(base, sizeof base, "%s", g_ini + g_dir_len);
                        { char *dot = strrchr(base, '.'); if (dot) *dot = 0; }
                        nv_save();
                        leland_destroy(g_board);
                        SDL_DestroyTexture(tex); SDL_DestroyRenderer(ren); SDL_DestroyWindow(win);
                        SDL_Quit();
                        rc = cps2_app_run(2, dargv, NULL, 0, 0, ev.drop.file, NULL, 0, NULL, NULL, NULL, dir, base);
                        SDL_free(ev.drop.file);
                        return rc;
                    } else {

                        snprintf(g_status, sizeof g_status, "%s", err);
                        note_load(g_status);
                    }
                    SDL_free(ev.drop.file);
                } else if (ev.type == SDL_CONTROLLERDEVICEADDED && ev.cdevice.which < 3) {
                    if (!pad[ev.cdevice.which])
                        pad[ev.cdevice.which] = SDL_GameControllerOpen(ev.cdevice.which);
                } else if (ev.type == SDL_KEYDOWN && binding) {
                    int sc = ev.key.keysym.scancode;
                    if (binding == 1) g_set.key_left = sc;
                    else if (binding == 2) g_set.key_right = sc;
                    else if (binding == 3) g_set.key_gas = sc;
                    else g_set.key_nitro = sc;
                    binding++;
                    if (binding > 4) {
                        binding = 0;
                        save_ini();
                        snprintf(g_status, sizeof g_status, "Keys saved");
                    }
                } else if (ev.type == SDL_KEYDOWN && typing) {
                    if (ev.key.keysym.sym == SDLK_RETURN) {
                        char err[160];
                        typing = 0;
                        nv_save();
                        if (leland_load_zip(g_board, typed, err, sizeof err) == 0) {
                            g_have_game = 1;
                            nv_load();
                            paused = 0;
                            g_frame_no = 0;
                            snprintf(g_status, sizeof g_status, "%s", machine_name(leland_machine_id(g_board)));
                            note_load(g_status);
                        } else {
                            snprintf(g_status, sizeof g_status, "%s", err);
                            note_load(g_status);
                        }
                    } else if (ev.key.keysym.sym == SDLK_BACKSPACE) {
                        size_t n = strlen(typed);
                        if (n) typed[n - 1] = 0;
                    } else if (ev.key.keysym.sym == SDLK_ESCAPE) typing = 0;
                    else if (ev.key.keysym.sym >= 32 && ev.key.keysym.sym < 127 && strlen(typed) < sizeof typed - 1) {
                        size_t n = strlen(typed);
                        typed[n] = (char)ev.key.keysym.sym;
                        typed[n + 1] = 0;
                    }
                } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) menu = 0;
                else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_RETURN && !ev.key.repeat &&
                         (SDL_GetModState() & KMOD_ALT) && !binding && !typing) {
                    g_set.fullscreen = !g_set.fullscreen;
                    leland_fullscreen(win, g_set.fullscreen);
                    save_ini();
                }
                else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11 && !ev.key.repeat) {
                    g_set.show_fps = !g_set.show_fps;
                    save_ini();
                }
                else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    int x = ev.button.x, y = ev.button.y;
                    int cur_w, cur_h, box_x;
                    SDL_GetWindowSize(win, &cur_w, &cur_h);
                    box_x = menu > 0 ? menu_box_x(menu, cur_w) : 0;
                    if (y < MENU_H) {
                        int slot = x >= 8 ? (x - 8) / MENU_SLOT : -1;
                        menu = (slot >= 0 && slot < 5) ? slot + 1 : 0;
                    } else if (menu && x >= box_x && x < box_x + MENU_BOX_W &&
                               y < MENU_H + 4 + 16 * menu_count(menu)) {
                        int item = (y - MENU_H - 4) / 16;
                        if (y < MENU_H + 4) item = 0;
                        if (menu == 1 && g_embedded) item++; /* no Load zip */
                        if (menu == 1) {
                            if (item == 0) {
                                typing = 1;
                                typed[0] = 0;
                                menu = 0;
                                snprintf(g_status, sizeof g_status, "Type the zip path, then Enter");
                            }
                            else if (item == 1 && g_have_game) { nv_save(); leland_reset(g_board); paused = 0; }
                            else if (item == 2) paused = !paused;
                            else if (item == 3) quit = 1;
                        } else if (menu == 2) {
                            if (item == 0) {
                                ap_slider_begin(&g_apslider, &g_set.sensitivity, 10, 200, 10, box_x, MENU_BOX_W, x);
                                save_ini();
                            } else if (item == 1) {
                                binding = 1;
                                menu = 0;
                                snprintf(g_status, sizeof g_status, "Press steer-left, steer-right, gas, nitro");
                            } else if (item == 2) {
                                g_set.player = (g_set.player + 1) % leland_machine_players(g_board);
                                save_ini();
                            } else if (item == 3) {
                                menu = 0;
#ifdef _WIN32
                                if (ap_controls_dialog(win, &g_ctl)) {
                                    g_ctl.loaded = 1;
                                    if (g_ctl.key[0][AP_LEFT]) g_set.key_left = g_ctl.key[0][AP_LEFT];
                                    if (g_ctl.key[0][AP_RIGHT]) g_set.key_right = g_ctl.key[0][AP_RIGHT];
                                    if (g_ctl.key[0][AP_B1]) g_set.key_gas = g_ctl.key[0][AP_B1];
                                    if (g_ctl.key[0][AP_B2]) g_set.key_nitro = g_ctl.key[0][AP_B2];
                                    save_ini();
                                    snprintf(g_status, sizeof g_status, "Controls saved");
                                }
#endif
                            }
                        } else if (menu == 3) {
                            if (item == 0) {
                                /* Snap the window to an exact multiple. */
                                g_set.scale = g_set.scale % 4 + 1;
                                if (!g_set.fullscreen) {
                                    SDL_RestoreWindow(win);
                                    SDL_SetWindowSize(win, LELAND_W * g_set.scale, LELAND_H * g_set.scale + MENU_H);
                                    g_set.maximized = 0;
                                    g_set.win_w = LELAND_W * g_set.scale;
                                    g_set.win_h = LELAND_H * g_set.scale + MENU_H;
                                }
                                save_ini();
                            } else if (item == 1) {
                                g_set.integer_scale = !g_set.integer_scale;
                                save_ini();
                            } else if (item == 2) {
                                g_set.fullscreen = !g_set.fullscreen;
                                leland_fullscreen(win, g_set.fullscreen);
                                save_ini();
                            } else if (item == 3) {
                                ap_slider_begin(&g_apslider, &g_set.crt, 0, 100, 5, box_x, MENU_BOX_W, x);
                                save_ini();
                            } else if (item == 4) {
                                g_set.vsync = !g_set.vsync;
                                save_ini();
                                snprintf(g_status, sizeof g_status, "Vsync applies the next launch");
                            } else if (item == 5) {
                                g_set.show_fps = !g_set.show_fps;
                                save_ini();
                            }
                        } else if (menu == 4) {
                            if (item == 0) {
                                ap_slider_begin(&g_apslider, &g_set.volume, 0, 100, 5, box_x, MENU_BOX_W, x);
                                save_ini();
                            } else if (item == 1) {
                                g_set.mute = !g_set.mute;
                                save_ini();
                            }
                        } else if (menu == 5 && item == 0) {
                            g_set.service = !g_set.service;
                            save_ini();
                        }
                    } else menu = 0;
                }
                if (ev.type == SDL_MOUSEMOTION && g_apslider.active) ap_slider_motion(&g_apslider, ev.motion.x);
                if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && ap_slider_end(&g_apslider)) save_ini();
                if (ev.type == SDL_KEYDOWN && menu) {
                    SDL_Scancode ssc = ev.key.keysym.scancode;
                    if (menu == 2 && ap_slider_key(ssc, &g_set.sensitivity, 10, 200, 10)) save_ini();
                    else if (menu == 3 && ap_slider_key(ssc, &g_set.crt, 0, 100, 5)) save_ini();
                    else if (menu == 4 && ap_slider_key(ssc, &g_set.volume, 0, 100, 5)) save_ini();
                }
            }
            if (snap_due && SDL_TICKS_PASSED(SDL_GetTicks(), snap_due)) {
                Uint32 fl = SDL_GetWindowFlags(win);
                snap_due = 0;
                if (!(fl & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MINIMIZED))) {
                    int cw, ch, nw, nh, by_width;
                    SDL_GetWindowSize(win, &cw, &ch);
                    if (!snap_w) {
                        snap_w = cw;
                        snap_h = ch;
                    }
                    by_width = abs(cw - snap_w) * LELAND_H >= abs(ch - snap_h) * LELAND_W;
                    nw = cw;
                    nh = ch;
                    snap43(by_width, &nw, &nh);
                    if (abs(nw - cw) > 1 || abs(nh - ch) > 1) SDL_SetWindowSize(win, nw, nh);
                    snap_w = nw;
                    snap_h = nh;
                }
            }
            keys = SDL_GetKeyboardState(NULL);
            memset(&ctl, 0, sizeof ctl);
            ctl.service = g_set.service;
            if (!typing && !binding && g_set.player >= 0 && g_set.player < LELAND_PLAYERS) {
                int step = g_set.sensitivity / 8;
                if (step < 1) step = 1;
                if (keys[g_set.key_left]) ctl.wheel_delta[g_set.player] -= step;
                if (keys[g_set.key_right]) ctl.wheel_delta[g_set.player] += step;
                if (keys[g_set.key_gas]) ctl.pedal[g_set.player] = 255;
                if (keys[g_set.key_nitro]) ctl.nitro[g_set.player] = 1;
                if (keys[SDL_SCANCODE_5]) ctl.coin[0] = 1;
                if (keys[SDL_SCANCODE_1]) ctl.start[0] = 1;
                if (keys[SDL_SCANCODE_2]) ctl.start[1] = 1;
            }
            /* Phase 7d bindings: keyboard per player, plus digital pad bindings.
               The classic analog steering / trigger behaviour stays as well. */
            {
                int np = leland_machine_players(g_board);
                for (i = 0; i < np && i < 3; i++) {
                    int step = g_set.sensitivity / 8;
                    if (step < 1) step = 1;
                    if (i != g_set.player) {
                        if (ap_key_down(&g_ctl, keys, i, AP_LEFT)) ctl.wheel_delta[i] -= step;
                        if (ap_key_down(&g_ctl, keys, i, AP_RIGHT)) ctl.wheel_delta[i] += step;
                        if (ap_key_down(&g_ctl, keys, i, AP_B1)) ctl.pedal[i] = 255;
                        if (ap_key_down(&g_ctl, keys, i, AP_B2)) ctl.nitro[i] = 1;
                    } else if (g_ctl.loaded) {
                        /* Rebound P1: use the dialog bindings instead of the legacy keys. */
                        ctl.wheel_delta[i] = 0; ctl.pedal[i] = 0; ctl.nitro[i] = 0;
                        if (ap_key_down(&g_ctl, keys, i, AP_LEFT)) ctl.wheel_delta[i] -= step;
                        if (ap_key_down(&g_ctl, keys, i, AP_RIGHT)) ctl.wheel_delta[i] += step;
                        if (ap_key_down(&g_ctl, keys, i, AP_B1)) ctl.pedal[i] = 255;
                        if (ap_key_down(&g_ctl, keys, i, AP_B2)) ctl.nitro[i] = 1;
                    }
                    if (ap_key_down(&g_ctl, keys, i, AP_COIN)) ctl.coin[i] = 1;
                    if (ap_key_down(&g_ctl, keys, i, AP_START)) ctl.start[i] = 1;
                }
            }
            for (i = 0; i < 3; i++) {
                int p = i;
                Sint16 axis, trig;
                if (!pad[i] || p >= leland_machine_players(g_board)) continue;
                axis = SDL_GameControllerGetAxis(pad[i], SDL_CONTROLLER_AXIS_LEFTX);
                ctl.wheel_delta[p] += (int)axis * g_set.sensitivity / (32767 * 8);
                trig = SDL_GameControllerGetAxis(pad[i], SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
                if (trig > 800) ctl.pedal[p] = (int)trig * 255 / 32767;
                if (SDL_GameControllerGetButton(pad[i], SDL_CONTROLLER_BUTTON_A)) ctl.nitro[p] = 1;
                {
                    int step = g_set.sensitivity / 8;
                    if (step < 1) step = 1;
                    if (g_ctl.pad[p][AP_LEFT] != AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 0) && ap_pad_down(&g_ctl, pad[i], p, AP_LEFT)) ctl.wheel_delta[p] -= step;
                    if (g_ctl.pad[p][AP_RIGHT] != AP_PAD_AXIS(SDL_CONTROLLER_AXIS_LEFTX, 1) && ap_pad_down(&g_ctl, pad[i], p, AP_RIGHT)) ctl.wheel_delta[p] += step;
                    if (g_ctl.pad[p][AP_B1] != AP_PAD_AXIS(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 1) && ap_pad_down(&g_ctl, pad[i], p, AP_B1)) ctl.pedal[p] = 255;
                    if (g_ctl.pad[p][AP_B2] != AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A) && ap_pad_down(&g_ctl, pad[i], p, AP_B2)) ctl.nitro[p] = 1;
                    if (ap_pad_down(&g_ctl, pad[i], p, AP_COIN)) ctl.coin[p] = 1;
                    if (ap_pad_down(&g_ctl, pad[i], p, AP_START)) ctl.start[p] = 1;
                }
            }
            if (g_have_game) {
                leland_set_controls(g_board, &ctl);
                if (!paused) {
                    /* Run board frames at the board's own 65.95 Hz, paced by
                       the clock, and nudged by the audio queue so sound
                       neither runs dry nor piles up. */
                    Uint64 now = SDL_GetPerformanceCounter();
                    double freq = (double)SDL_GetPerformanceFrequency();
                    int ran = 0;
                    Uint64 t0 = now;
                    double busy_ms;
                    (void)t0;
                    if (!last_tick) last_tick = now;
                    frame_acc += (double)(now - last_tick) / freq * LELAND_FPS;
                    last_tick = now;
                    if (frame_acc > 4.0) frame_acc = 4.0;
                    /* No audio-queue correction here: the old one removed a
                       pending frame on every loop pass while the queue was
                       high, which slowed the game. Speed follows the clock. */
                    while (frame_acc >= 1.0 && ran < 3) {
                        leland_frame(g_board);
                        frame_acc -= 1.0;
                        ran++;
                        g_frame_no++;
                        if ((g_frame_no % 60) == 0) log_cpus(g_frame_no);
                    }
                    if (!ran && audio && leland_audio_fill(g_board) < 1000) {
                        leland_frame(g_board);
                        g_frame_no++;
                        ran++;
                    }
                    stat_frames += ran;
                    busy_ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / freq;
                    stat_busy_ms += busy_ms;
                    if (busy_ms > stat_busy_max) stat_busy_max = busy_ms;
                } else {
                    last_tick = 0;
                    frame_acc = 0;
                }
            }
            if (g_have_game) apply_crt(crt_buf, leland_pixels(g_board));
            else memset(crt_buf, 0, sizeof(uint32_t) * (size_t)LELAND_W * LELAND_H);
            SDL_UpdateTexture(tex, NULL, crt_buf, LELAND_W * 4);
            SDL_GetRendererOutputSize(ren, &win_w, &win_h);
            {
                SDL_Rect vp;
                layout(win_w, win_h, &vp);
                dx = vp.x;
                dy = vp.y;
                dw = vp.w;
                dh = vp.h;
            }
            SDL_SetRenderDrawColor(ren, 12, 14, 18, 255);
            SDL_RenderClear(ren);
            {
                SDL_Rect bar = {0, 0, win_w, MENU_H};
                SDL_Rect dst = {dx, dy, dw, dh};
                if (!g_fs_hide) {
                SDL_SetRenderDrawColor(ren, 28, 32, 40, 255);
                SDL_RenderFillRect(ren, &bar);
                for (i = 0; i < 5; i++) {
                    SDL_Color col = {220, 224, 230, 255};
                    if (menu == i + 1) col = (SDL_Color){255, 196, 64, 255};
                    draw_text(ren, 8 + i * MENU_SLOT, 7, menus[i], col);
                }
                }
                SDL_RenderCopy(ren, tex, NULL, &dst);
                if (menu && !g_fs_hide) {
                    SDL_Rect box = {menu_box_x(menu, win_w), MENU_H, MENU_BOX_W, 8 + 16 * menu_count(menu)};
                    const char *items[6];
                    char line[64], crt_line[32];
                    int n = 0;
                    SDL_SetRenderDrawColor(ren, 36, 42, 54, 255);
                    SDL_RenderFillRect(ren, &box);
                    if (menu == 1 && g_embedded) {
                        items[0] = "Reset";
                        items[1] = paused ? "Resume" : "Pause";
                        items[2] = "Quit";
                        n = 3;
                    } else if (menu == 1) {
                        items[0] = "Load zip";
                        items[1] = "Reset";
                        items[2] = paused ? "Resume" : "Pause";
                        items[3] = "Quit";
                        n = 4;
                    } else if (menu == 2) {
                        snprintf(line, sizeof line, "Steer %d", g_set.sensitivity);
                        items[0] = line;
                        items[1] = "Bind keys";
                        items[2] = "Next player";
#ifdef _WIN32
                        items[3] = "Controls...";
                        n = 4;
#else
                        n = 3;
#endif
                    } else if (menu == 3) {
                        snprintf(line, sizeof line, "Window size %dx", g_set.scale);
                        items[0] = line;
                        items[1] = g_set.integer_scale ? "Integer scale on" : "Integer scale off";
#ifdef _WIN32
                        items[2] = g_set.fullscreen ? "Window (Alt+Enter)" : "Fullscreen (Alt+Enter)";
#else
                        items[2] = g_set.fullscreen ? "Window" : "Fullscreen";
#endif
                        snprintf(crt_line, sizeof crt_line, "CRT %d%%", g_set.crt); items[3] = crt_line;
                        items[4] = g_set.vsync ? "Vsync on" : "Vsync off";
                        items[5] = g_set.show_fps ? "FPS display on" : "FPS display off";
                        n = 6;
                    } else if (menu == 4) {
                        snprintf(line, sizeof line, "Vol %d%%", g_set.volume);
                        items[0] = line;
                        items[1] = g_set.mute ? "Unmute" : "Mute";
                        n = 2;
                    } else {
                        items[0] = g_set.service ? "Service on" : "Service off";
                        n = 1;
                    }
                    for (i = 0; i < n; i++) {
                        draw_text(ren, box.x + 6, box.y + 6 + i * 16, items[i], (SDL_Color){240, 240, 240, 255});
                        if (menu == 2 && i == 0) ap_slider_draw(ren, box.x, box.y + 6 + i * 16, MENU_BOX_W, g_set.sensitivity, 10, 200);
                        else if (menu == 3 && i == 3) ap_slider_draw(ren, box.x, box.y + 6 + i * 16, MENU_BOX_W, g_set.crt, 0, 100);
                        else if (menu == 4 && i == 0) ap_slider_draw(ren, box.x, box.y + 6 + i * 16, MENU_BOX_W, g_set.volume, 0, 100);
                    }
                }
                if (!g_fs_hide && win_w > 8 + 5 * MENU_SLOT + 40)
                    draw_text(ren, 8 + 5 * MENU_SLOT + 8, 7, typing && typed[0] ? typed : g_status,
                              (SDL_Color){160, 176, 190, 255});
            }
            stat_presents++;
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double el = (double)(now - stat_t) / (double)SDL_GetPerformanceFrequency();
                if (el >= 1.0) {
                    fps_emu = stat_frames / el;
                    fps_present = stat_presents / el;
                    fps_pct = fps_emu * 100.0 / LELAND_FPS;
                    log_secs++;
                    if (log_secs >= 5) {
                        log_secs = 0;
                        char line[200];
                        snprintf(line, sizeof line,
                                 "timing: %.1f game fps (%.0f%%), %.1f present fps, %.2f ms/game frame (max %.2f), audio queue %d, underruns %d",
                                 fps_emu, fps_pct, fps_present,
                                 stat_frames ? stat_busy_ms / stat_frames : 0.0, stat_busy_max,
                                 g_board ? leland_audio_fill(g_board) : 0, g_audio_under - stat_under0);
                        append_log(line);
                        stat_under0 = g_audio_under;
                    }
                    stat_t = now;
                    stat_frames = stat_presents = 0;
                    stat_busy_ms = stat_busy_max = 0;
                    stat_log_due = 1;
                    if (remember_window(win)) save_ini();
                    if (++nv_secs >= 30) {
                        nv_secs = 0;
                        nv_save();
                    }
                }
            }
            if (g_set.show_fps) {
                char txt[48];
                int len, px = dw >= 2 * LELAND_W ? 2 : 1;
                SDL_Rect bg;
                snprintf(txt, sizeof txt, "%.1f FPS %d%%", fps_emu, (int)(fps_pct + 0.5));
                len = (int)strlen(txt);
                /* Top-right corner of the picture, whatever the window size. */
                bg.x = dx + dw - len * 6 * px - 10;
                bg.y = dy + 4;
                if (bg.x < dx + 2) bg.x = dx + 2;
                bg.w = len * 6 * px + 6;
                bg.h = 7 * px + 4;
                SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
                SDL_RenderFillRect(ren, &bg);
                SDL_SetRenderDrawColor(ren, 255, 230, 80, 255);
                {
                    int cx = bg.x + 3;
                    const char *q;
                    for (q = txt; *q; q++, cx += 6 * px) {
                        const uint8_t *rows = glyph(*q);
                        int row, colb;
                        for (row = 0; row < 7; row++)
                            for (colb = 0; colb < 5; colb++)
                                if (rows[row] & (0x10 >> colb)) {
                                    SDL_Rect r2 = {cx + colb * px, bg.y + 2 + row * px, px, px};
                                    SDL_RenderFillRect(ren, &r2);
                                }
                    }
                }
            }
            SDL_RenderPresent(ren);
            if (max_pending && --max_pending == 0) SDL_MaximizeWindow(win);
            if (!g_set.vsync) {
                /* Cap the loop near 4 ms without vsync, but sleep precisely. */
                SDL_Delay(2);
            }
        }
        remember_window(win);
        save_ini();
        nv_save();
        if (audio) SDL_CloseAudioDevice(audio);
        for (i = 0; i < 3; i++)
            if (pad[i]) SDL_GameControllerClose(pad[i]);
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        free(crt_buf);
    }
    leland_destroy(g_board);
    SDL_Quit();
    return 0;
}

#ifdef _WIN32
/* Phase 8b: called by the CPS-2 window when a zip is dropped on it. */
int ap_runtime_open_dropped(const char *zip) {
    static ap_zipver dv[AP_MAXVER];
    int dnv = ap_zip_versions(zip, dv, AP_MAXVER);
    int pick;
    if (dnv <= 0) return 0;
    pick = ap_pick_version(zip, dv, dnv, 1);
    if (pick < 0) return 0;
    return ap_relaunch_with(zip, dv[pick].set);
}
#endif

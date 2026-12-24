/* CPS-2 path of the ArcadePort runtime: Aliens vs. Predator (all six
   regional sets). Called from arcadeport.c when the loaded game image or
   zip is a CPS-2 set. Window: 4:3 picture, smooth resize, FPS overlay,
   stereo 44.1 kHz QSound audio, .ini settings and .nv EEPROM beside the exe. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/cps2.h"
#include "controls_ui.h"
#include "slider_ui.h"
static ap_slider_drag g_cslider;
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

int cps2_app_is_set(const char *name);
int cps2_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                 int overlay_id, const char *zip, const char *machine_arg,
                 int nframes, const char *framedir, const char *script, const char *wavpath,
                 const char *exe_dir, const char *ini_base);

int cps2_app_is_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 16; i <= CPS2_LAST; i++)
        if (strcmp(name, cps2_set_name((cps2_machine)i)) == 0) return i;
    return 0;
}

static int set_from_name(const char *name) { return cps2_app_is_set(name); }

/* Try every regional set; prefer the one named by the zip stem, else USA-less
   default: the first that loads cleanly (Europe), unless prefer is set. */
static cps2_t *load_zip_any(const char *zip, int prefer, char *err, size_t errlen) {
    int order[CPS2_LAST - 16 + 1];
    int i, nord = 0;
    char stem[64] = "";
    /* Prefer the set named by the zip file (ddtod.zip -> ddtod), so a merged
       zip boots its parent set rather than whichever clone loads first. */
    if (zip) {
        const char *b1 = strrchr(zip, '/'), *b2 = strrchr(zip, '\\'), *bn = zip;
        size_t k;
        if (b1 && b1 + 1 > bn) bn = b1 + 1;
        if (b2 && b2 + 1 > bn) bn = b2 + 1;
        for (k = 0; bn[k] && bn[k] != '.' && k + 1 < sizeof stem; k++) {
            char ch = bn[k];
            stem[k] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
        }
        stem[k] = 0;
    }
    for (i = 16; i <= CPS2_LAST; i++)
        if (stem[0] && strcmp(stem, cps2_set_name((cps2_machine)i)) == 0) order[nord++] = i;
    for (i = 16; i <= CPS2_LAST; i++)
        if (!(nord && order[0] == i)) order[nord++] = i;
    if (prefer) {
        cps2_t *b = cps2_create((cps2_machine)prefer);
        if (b && cps2_load_zip(b, zip, err, errlen) == 0) return b;
        if (b) cps2_destroy(b);
        return NULL;
    }
    for (i = 0; i < nord; i++) {
        cps2_t *b = cps2_create((cps2_machine)order[i]);
        if (!b) continue;
        if (cps2_load_zip(b, zip, err, errlen) == 0 && !strstr(cps2_load_log(b), "MISMATCH")) return b;
        cps2_destroy(b);
    }
    return NULL;
}

static void try_dsp(cps2_t *b, const char *dir1, const char *zip) {
    char path[1200];
    const char *dirs[3];
    int i;
    dirs[0] = dir1;
    dirs[1] = NULL;
    dirs[2] = NULL;
    if (zip) {
        static char zd[1100];
        const char *s1 = strrchr(zip, '/'), *s2 = strrchr(zip, '\\');
        const char *cut = s1 > s2 ? s1 : s2;
        if (cut) { size_t n = (size_t)(cut - zip); if (n > 1099) n = 1099; memcpy(zd, zip, n); zd[n] = 0; dirs[1] = zd; }
        else dirs[1] = ".";
    }
    for (i = 0; i < 3; i++) {
        FILE *f;
        long n;
        uint8_t *buf;
        if (!dirs[i]) continue;
        snprintf(path, sizeof path, "%s%sqsound.zip", dirs[i], dirs[i][0] && dirs[i][strlen(dirs[i]) - 1] != '/' && dirs[i][strlen(dirs[i]) - 1] != '\\' ? "/" : "");
        f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
        buf = (uint8_t *)malloc((size_t)n);
        if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n) cps2_load_qsound_zip_mem(b, buf, (size_t)n);
        free(buf);
        fclose(f);
        return;
    }
}

static int write_ppm(const char *path, const uint32_t *px) {
    FILE *f = fopen(path, "wb");
    int i;
    if (!f) return -1;
    fprintf(f, "P6\n%d %d\n255\n", CPS2_W, CPS2_H);
    for (i = 0; i < CPS2_W * CPS2_H; i++) { fputc((int)(px[i] >> 16) & 255, f); fputc((int)(px[i] >> 8) & 255, f); fputc((int)px[i] & 255, f); }
    fclose(f);
    return 0;
}

static void script_controls(const char *script, int frame, cps2_controls *c) {
    /* items "from-to:name", names coin1 start1 b1_1 b2_1 b3_1 up1 down1 left1 right1 ... */
    const char *p = script;
    memset(c, 0, sizeof *c);
    if (!script) return;
    while (*p) {
        int from = atoi(p), to, k;
        const char *colon;
        while (*p && *p != '-' && *p != ':') p++;
        to = from;
        if (*p == '-') { p++; to = (*p >= '0' && *p <= '9') ? atoi(p) : 0x7fffffff; while (*p >= '0' && *p <= '9') p++; }
        if (*p != ':') break;
        colon = ++p;
        while (*p && *p != ',') p++;
        k = p[-1] - '1';
        if (k >= 0 && k < 4 && frame >= from && frame <= to) {
            size_t n = (size_t)(p - colon);
            if (!strncmp(colon, "coin", 4)) c->coin[k] = 1;
            else if (!strncmp(colon, "start", 5)) c->start[k] = 1;
            else if (!strncmp(colon, "b1", 2) || !strncmp(colon, "gas", 3)) c->b1[k] = 1;
            else if (!strncmp(colon, "b2", 2) || !strncmp(colon, "nitro", 5)) c->b2[k] = 1;
            else if (!strncmp(colon, "b3", 2)) c->b3[k] = 1;
            else if (!strncmp(colon, "b4", 2)) c->b4[k] = 1;
            else if (!strncmp(colon, "up", 2)) c->up[k] = 1;
            else if (!strncmp(colon, "down", 4)) c->down[k] = 1;
            else if (!strncmp(colon, "left", 4)) c->left[k] = 1;
            else if (!strncmp(colon, "right", 5)) c->right[k] = 1;
            (void)n;
        }
        if (*p == ',') p++;
    }
}

typedef struct ini_s { int volume, mute, show_fps, crt, scale, no_spell_pause; } ini_s;

static void ini_read(const char *path, ini_s *s) {
    FILE *f = fopen(path, "r");
    char line[200];
    s->volume = 80; s->mute = 0; s->show_fps = 1; s->crt = 25; s->scale = 2; s->no_spell_pause = 0;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int v;
        if (sscanf(line, "volume=%d", &v) == 1) s->volume = v;
        else if (sscanf(line, "mute=%d", &v) == 1) s->mute = v;
        else if (sscanf(line, "show_fps=%d", &v) == 1) s->show_fps = v;
        else if (sscanf(line, "crt=%d", &v) == 1) s->crt = v;
        else if (sscanf(line, "no_spell_pause=%d", &v) == 1) s->no_spell_pause = v != 0;
    }
    fclose(f);
}

static cps2_t *g_cb_board;
static ini_s *g_cb_ini;
static volatile int g_under;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 4, i, got;
    (void)ud;
    if (!g_cb_board || g_cb_ini->mute) { memset(stream, 0, (size_t)len); return; }
    if (cps2_audio_avail(g_cb_board) < n) g_under++;
    got = cps2_audio_take(g_cb_board, dst, n);
    for (i = 0; i < got * 2; i++) dst[i] = (int16_t)((int)dst[i] * g_cb_ini->volume / 100);
    if (got < n) memset(dst + got * 2, 0, (size_t)(n - got) * 4);
}

static void logline(const char *path, const char *s) {
    FILE *f = fopen(path, "a");
    if (!f) return;
    fputs(s, f); fputc('\n', f);
    fclose(f);
}

/* 5x7 digits for the FPS overlay */
static const uint8_t *glyph(char c) {
    static const uint8_t d[12][7] = {
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},
        {31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
        {0,0,0,0,0,0,4},{0,17,2,4,8,17,0}};
    static const uint8_t F[7] = {31,16,16,30,16,16,16}, P[7] = {30,17,17,30,16,16,16}, S[7] = {15,16,16,14,1,1,30};
    static const uint8_t z[7] = {0,0,0,0,0,0,0};
    if (c >= '0' && c <= '9') return d[c - '0'];
    if (c == '.') return d[10];
    if (c == '%') return d[11];
    if (c == 'F') return F;
    if (c == 'P') return P;
    if (c == 'S') return S;
    return z;
}


static ap_controls g_cctl;
static int c_fs_hide;  /* fullscreen hides the drawn top menu bar */
#define CTOP (c_fs_hide ? 0 : CMENU_H)

/* Alien vs. Predator: 3 players; Up Down Left Right Attack Jump Special Coin Start.
   (Ready for 4 players / 4 buttons: raise num_players and enable AP_B4.) */
static int g_dd;  /* Phase 8: D&D (4 players, 4 buttons) */
static int g_nsp_avail;  /* Phase 9: No Spell-Pause available for this set */

static void csetup_controls(void) {
    static const int dk[3][9] = {
        {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_5, SDL_SCANCODE_1},
        {SDL_SCANCODE_R, SDL_SCANCODE_F, SDL_SCANCODE_D, SDL_SCANCODE_G, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_Q, SDL_SCANCODE_6, SDL_SCANCODE_2},
        {SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_7, SDL_SCANCODE_3}};
    static const int dp[9] = {AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
        AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
        AP_PAD_BTN(SDL_CONTROLLER_BUTTON_X), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_B),
        AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START)};
    static const int acts[9] = {AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT, AP_B1, AP_B2, AP_B3, AP_COIN, AP_START};
    int p, a;
    ap_controls_init(&g_cctl, 3);
    ap_controls_action(&g_cctl, AP_UP, "Up", "up");
    ap_controls_action(&g_cctl, AP_DOWN, "Down", "down");
    ap_controls_action(&g_cctl, AP_LEFT, "Left", "left");
    ap_controls_action(&g_cctl, AP_RIGHT, "Right", "right");
    ap_controls_action(&g_cctl, AP_B1, "Attack", "attack");
    ap_controls_action(&g_cctl, AP_B2, "Jump", "jump");
    ap_controls_action(&g_cctl, AP_B3, "Special", "special");
    ap_controls_action(&g_cctl, AP_COIN, "Coin", "coin");
    ap_controls_action(&g_cctl, AP_START, "Start", "start");
    for (p = 0; p < 3; p++)
        for (a = 0; a < 9; a++) { g_cctl.def_key[p][acts[a]] = dk[p][a]; g_cctl.def_pad[p][acts[a]] = dp[a]; }
    ap_controls_reset(&g_cctl, -1);
    if (g_dd) {
        /* Dungeons & Dragons: 4 players, buttons Attack, Jump, Magic / Item, Select. */
        static const int dk4[4][10] = {
            {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_5, SDL_SCANCODE_1},
            {SDL_SCANCODE_R, SDL_SCANCODE_F, SDL_SCANCODE_D, SDL_SCANCODE_G, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_6, SDL_SCANCODE_2},
            {SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L, SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_7, SDL_SCANCODE_3},
            {SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_DIVIDE, SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_8, SDL_SCANCODE_4}};
        static const int dp4[10] = {AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_X), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_A), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_B),
            AP_PAD_BTN(SDL_CONTROLLER_BUTTON_Y), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_BACK), AP_PAD_BTN(SDL_CONTROLLER_BUTTON_START)};
        static const int acts4[10] = {AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT, AP_B1, AP_B2, AP_B3, AP_B4, AP_COIN, AP_START};
        g_cctl.num_players = 4;
        ap_controls_action(&g_cctl, AP_B3, "Magic / Item", "magic");
        ap_controls_action(&g_cctl, AP_B4, "Select", "select");
        for (p = 0; p < 4; p++)
            for (a = 0; a < 10; a++) { g_cctl.def_key[p][acts4[a]] = dk4[p][a]; g_cctl.def_pad[p][acts4[a]] = dp4[a]; }
        ap_controls_reset(&g_cctl, -1);
    }
}

/* ---- Phase 7c: same top menu bar as the Leland runtime, for CPS-2 ---- */
#include <SDL_syswm.h>
#define CMENU_H 22
#define CMENU_SLOT 64
#define CMENU_BOX_W 176
#define CMENU_NW 384   /* CPS-2 picture shown as 4:3, same as Leland 320x240 */
#define CMENU_NH 288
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

static int cmenu_box_x(int menu, int win_w) {
    int x = 8 + (menu - 1) * CMENU_SLOT;
    if (x + CMENU_BOX_W > win_w) x = win_w - CMENU_BOX_W;
    return x < 0 ? 0 : x;
}

/* Fit the 4:3 picture into the area under the menu bar and center it. */
static void cmenu_layout(int win_w, int win_h, int integer_scale, SDL_Rect *dst) {
    int aw = win_w, ah = win_h - CTOP;
    if (aw < 1) aw = 1;
    if (ah < 1) ah = 1;
    if (integer_scale) {
        int s = aw / CMENU_NW < ah / CMENU_NH ? aw / CMENU_NW : ah / CMENU_NH;
        if (s < 1) s = 1;
        dst->w = CMENU_NW * s;
        dst->h = CMENU_NH * s;
    } else if (labs((long)aw * 3 - (long)ah * 4) < 4) {
        dst->w = aw; dst->h = ah;
    } else if ((long)aw * 3 > (long)ah * 4) {
        dst->h = ah; dst->w = ah * 4 / 3;
    } else {
        dst->w = aw; dst->h = aw * 3 / 4;
    }
    dst->x = (win_w - dst->w) / 2;
    dst->y = CTOP + (ah - dst->h) / 2;
}

#ifdef _WIN32
static void csnap43(int by_width, int *w, int *h) {
    int gw = *w, gh = *h - CMENU_H;
    if (by_width) gh = gw * 3 / 4;
    else gw = gh * 4 / 3;
    if (gw < CMENU_NW || gh < CMENU_NH) { gw = CMENU_NW; gh = CMENU_NH; }
    *w = gw;
    *h = gh + CMENU_H;
}

#endif

#ifdef _WIN32
/* Lock the window border so the game area under the menu bar stays 4:3. */
static WNDPROC c_prev_proc;
static LRESULT CALLBACK csizing_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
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
        else by_width = (long)(ch - CMENU_H) * 4 <= (long)cw * 3;
        csnap43(by_width, &cw, &ch);
        if (wp == WMSZ_LEFT || wp == WMSZ_TOPLEFT || wp == WMSZ_BOTTOMLEFT) r->left = r->right - (cw + fw);
        else r->right = r->left + cw + fw;
        if (wp == WMSZ_TOP || wp == WMSZ_TOPLEFT || wp == WMSZ_TOPRIGHT) r->top = r->bottom - (ch + fh);
        else r->bottom = r->top + ch + fh;
        return TRUE;
    }
    return CallWindowProcW(c_prev_proc, h, msg, wp, lp);
}

static void chook_sizing(SDL_Window *win) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (SDL_GetWindowWMInfo(win, &info) && info.subsystem == SDL_SYSWM_WINDOWS && info.info.win.window)
        c_prev_proc = (WNDPROC)SetWindowLongPtrW(info.info.win.window, GWLP_WNDPROC, (LONG_PTR)csizing_proc);
}
#endif

/* Live repaint while Windows runs its modal resize loop. */
static SDL_Renderer *cq_ren;
static SDL_Texture *cq_tex;
static int SDLCALL clive_resize(void *ud, SDL_Event *ev) {
    static const char *names[5] = {"Game", "Controls", "Video", "Audio", "Options"};
    (void)ud;
    if (ev->type == SDL_WINDOWEVENT && cq_ren &&
        (ev->window.event == SDL_WINDOWEVENT_SIZE_CHANGED || ev->window.event == SDL_WINDOWEVENT_EXPOSED)) {
        int w, h, i;
        SDL_Rect dst, bar;
        SDL_GetRendererOutputSize(cq_ren, &w, &h);
        cmenu_layout(w, h, 0, &dst);
        bar.x = 0; bar.y = 0; bar.w = w; bar.h = CMENU_H;
        SDL_SetRenderDrawColor(cq_ren, 12, 14, 18, 255);
        SDL_RenderClear(cq_ren);
        SDL_SetRenderDrawColor(cq_ren, 28, 32, 40, 255);
        SDL_RenderFillRect(cq_ren, &bar);
        for (i = 0; i < 5; i++) menu_text(cq_ren, 8 + i * CMENU_SLOT, 7, names[i], (SDL_Color){220, 224, 230, 255});
        if (cq_tex) SDL_RenderCopy(cq_ren, cq_tex, NULL, &dst);
        SDL_RenderPresent(cq_ren);
    }
    return 1;
}

typedef struct cset_s {
    int scale, fullscreen, vsync, integer_scale;
    int win_w, win_h;
    int key[8]; /* up down left right b1 b2 b3 start */
} cset_s;
static const int ckey_def[8] = {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
                               SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_1};
static const char *ckey_name[8] = {"cps2_key_up", "cps2_key_down", "cps2_key_left", "cps2_key_right",
                                   "cps2_key_b1", "cps2_key_b2", "cps2_key_b3", "cps2_key_start"};

static void cset_read(const char *path, cset_s *s) {
    FILE *f = fopen(path, "r");
    char line[200];
    int i;
    s->scale = 2; s->fullscreen = 0; s->vsync = 1; s->integer_scale = 0; s->win_w = 0; s->win_h = 0;
    for (i = 0; i < 8; i++) s->key[i] = ckey_def[i];
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        int v;
        if (sscanf(line, "scale=%d", &v) == 1) s->scale = v;
        else if (sscanf(line, "fullscreen=%d", &v) == 1) s->fullscreen = v;
        else if (sscanf(line, "vsync=%d", &v) == 1) s->vsync = v;
        else if (sscanf(line, "integer_scale=%d", &v) == 1) s->integer_scale = v;
        else if (sscanf(line, "win_w=%d", &v) == 1) s->win_w = v;
        else if (sscanf(line, "win_h=%d", &v) == 1) s->win_h = v;
        for (i = 0; i < 8; i++) {
            char k[40];
            snprintf(k, sizeof k, "%s=%%d", ckey_name[i]);
            if (sscanf(line, k, &v) == 1 && v > 0 && v < SDL_NUM_SCANCODES) s->key[i] = v;
        }
    }
    fclose(f);
    if (s->scale < 1) s->scale = 1;
    if (s->scale > 6) s->scale = 6;
}

static void cset_write(const char *path, const cset_s *s, const ini_s *ini) {
    FILE *f = fopen(path, "w");
    int i;
    if (!f) return;
    fprintf(f, "volume=%d\nmute=%d\nshow_fps=%d\ncrt=%d\n", ini->volume, ini->mute, ini->show_fps, ini->crt);
    fprintf(f, "no_spell_pause=%d\n", ini->no_spell_pause);
    fprintf(f, "scale=%d\nfullscreen=%d\nvsync=%d\ninteger_scale=%d\n", s->scale, s->fullscreen, s->vsync, s->integer_scale);
    for (i = 0; i < 8; i++) fprintf(f, "%s=%d\n", ckey_name[i], s->key[i]);
    fprintf(f, "win_w=%d\nwin_h=%d\n", s->win_w, s->win_h);
    ap_controls_write(f, &g_cctl);
    fclose(f);
}

int cps2_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                 int overlay_id, const char *zip, const char *machine_arg,
                 int nframes, const char *framedir, const char *script, const char *wavpath,
                 const char *exe_dir, const char *ini_base) {
    cps2_t *b = NULL;
    char err[200] = "", logp[1200], nvpath[1200], inipath[1200], line[400];
    int prefer = set_from_name(machine_arg);
    int f;
    int cli_nsp = 0, ai;
    for (ai = 1; ai < argc; ai++) if (argv && strcmp(argv[ai], "--no-spell-pause") == 0) cli_nsp = 1;
    snprintf(logp, sizeof logp, "%s%s.log", exe_dir, ini_base);
    snprintf(inipath, sizeof inipath, "%s%s.ini", exe_dir, ini_base);
    if (overlay && overlay_id) {
        /* Windows tmpfile() writes to the drive root, which is often not
           writable, so use a temporary file in the exe's folder. */
        char tp[1300];
        FILE *tmp;
        snprintf(tp, sizeof tp, "%s%s.gamebin.tmp", exe_dir, ini_base);
        tmp = fopen(tp, "w+b");
        b = cps2_create((cps2_machine)overlay_id);
        if (!b || !tmp) return 1;
        fwrite(overlay, 1, overlay_size, tmp);
        rewind(tmp);
        if (cps2_read_gamebin(b, tmp) != 0) { fclose(tmp); remove(tp); cps2_destroy(b); return 1; }
        fclose(tmp);
        remove(tp);
    } else if (zip) {
        b = load_zip_any(zip, prefer, err, sizeof err);
        if (!b) { fprintf(stderr, "CPS-2 load failed: %s\n", err); return 1; }
    }
    if (!b) return 1;
    try_dsp(b, exe_dir, zip);
    snprintf(nvpath, sizeof nvpath, "%s%s.nv", exe_dir, cps2_set_name(cps2_machine_id(b)));
    fputs(cps2_load_log(b), stderr);

    if (nframes > 0) {
        FILE *wav = NULL;
        if (cli_nsp) cps2_set_no_spell_pause(b, 1);
        long total = 0;
        if (framedir) {
#ifdef _WIN32
            _mkdir(framedir);
#else
            mkdir(framedir, 0755);
#endif
        }
        if (wavpath) wav = fopen(wavpath, "wb");
        for (f = 0; f < nframes; f++) {
            cps2_controls c;
            int n;
            static int16_t buf[16384];
            script_controls(script, f, &c);
            if (script) cps2_set_controls(b, &c);
            cps2_frame(b);
            n = cps2_audio_avail(b);
            if (n > 8192) n = 8192;
            n = cps2_audio_take(b, buf, n);
            total += n;
            if (wav) fwrite(buf, 4, (size_t)n, wav);
            if (framedir && (f % 60 == 0 || f == nframes - 1)) {
                char p[600];
                snprintf(p, sizeof p, "%s/frame_%04d.ppm", framedir, f);
                write_ppm(p, cps2_pixels(b));
            }
        }
        if (wav) fclose(wav);
        printf("cps2 %s frames %d audio %ld\n", cps2_set_name(cps2_machine_id(b)), nframes, total);
        cps2_destroy(b);
        return 0;
    }

    /* load EEPROM */
    {
        FILE *nf = fopen(nvpath, "rb");
        if (nf) {
            size_t need = cps2_nvram_size();
            uint8_t *buf = (uint8_t *)malloc(need + 1);
            size_t got = buf ? fread(buf, 1, need + 1, nf) : 0;
            if (buf && got == need) cps2_nvram_load(b, buf, need);
            free(buf);
            fclose(nf);
        }
    }

    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) return 1;
    {
        ini_s ini;
        SDL_Window *win;
        SDL_Renderer *ren;
        SDL_Texture *tex;
        SDL_AudioDeviceID audio;
        SDL_AudioSpec want, have;
        SDL_GameController *pads[4] = {0, 0, 0, 0};
        int npl;
        uint32_t *fb = (uint32_t *)malloc(sizeof(uint32_t) * CPS2_W * CPS2_H);
        int quit = 0, paused = 0, npad = 0, i;
        double acc = 0;
        Uint64 last = 0, stat_t;
        int stat_frames = 0, stat_under0 = 0, secs = 0, nv_secs = 0;
        double busy_sum = 0, busy_max = 0;
        char title[200];
        cset_s cs;
        int menu = 0, binding = 0;
        char mstatus[120];
        const char *menus[5] = {"Game", "Controls", "Video", "Audio", "Options"};
        mstatus[0] = 0;
        ini_read(inipath, &ini);
        cset_read(inipath, &cs);
        g_dd = cps2_is_dd(cps2_machine_id(b));
        /* Phase 9: opt-in No Spell-Pause (D&D only; off = arcade behaviour) */
        if (cli_nsp) ini.no_spell_pause = 1;
        g_nsp_avail = cps2_spell_sites(b) > 0;
        cps2_set_no_spell_pause(b, g_nsp_avail && ini.no_spell_pause);
        csetup_controls();
        {
            /* Older inis: P1 keyboard follows the old cps2_key_* values until rebound. */
            static const int la[8] = {AP_UP, AP_DOWN, AP_LEFT, AP_RIGHT, AP_B1, AP_B2, AP_B3, AP_START};
            int k;
            for (k = 0; k < 8; k++) g_cctl.def_key[0][la[k]] = cs.key[k];
            ap_controls_load(&g_cctl, inipath);
        }
        snprintf(title, sizeof title, "%s - ArcadePort", cps2_title(cps2_machine_id(b)));
        {
            Uint32 wflags = SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE;
            int ww0 = cs.win_w, wh0 = cs.win_h;
            if (cs.fullscreen) { wflags |= SDL_WINDOW_FULLSCREEN_DESKTOP; c_fs_hide = 1; }
            if (ww0 < CMENU_NW || wh0 < CMENU_NH + CMENU_H || ww0 > 16384 || wh0 > 16384) {
                /* First launch: half the screen width, 4:3 game area. */
                ap_default_window_size(CMENU_H, &ww0, &wh0);
            }
            win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, ww0, wh0, wflags);
        }
        if (!win || !fb) return 1;
        SDL_SetWindowMinimumSize(win, CMENU_NW, CMENU_NH + CMENU_H);
#ifdef _WIN32
        chook_sizing(win);
#endif
        (void)0;
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | (cs.vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
        if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1"); /* smooth scaling */
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, CPS2_W, CPS2_H);
        SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
        cq_ren = ren; cq_tex = tex;
        SDL_AddEventWatch(clive_resize, NULL);
        SDL_EventState(SDL_DROPFILE, SDL_ENABLE);
        memset(&want, 0, sizeof want);
        want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = audio_cb;
        g_cb_board = b; g_cb_ini = &ini;
        audio = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (audio) SDL_PauseAudioDevice(audio, 0);
        npl = g_dd ? 4 : 3;
        for (i = 0; i < SDL_NumJoysticks() && npad < npl; i++)
            if (SDL_IsGameController(i)) pads[npad++] = SDL_GameControllerOpen(i);
        snprintf(line, sizeof line, "CPS-2 %s started: %d Hz stereo audio, %s", cps2_set_name(cps2_machine_id(b)), have.freq,
                 SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "no audio");
        logline(logp, line);
        stat_t = SDL_GetPerformanceCounter();
        while (!quit) {
            SDL_Event ev;
            const Uint8 *keys;
            cps2_controls c;
            int ww, wh, dw, dh;
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_QUIT) quit = 1;
                if (ev.type == SDL_DROPFILE && ev.drop.file) {
#ifdef _WIN32
                    /* Phase 8b: a zip dropped into the CPS-2 window is opened
                       (with the Version Selector when it holds several). */
                    if (!overlay && ap_runtime_open_dropped(ev.drop.file)) quit = 1;
                    else snprintf(mstatus, sizeof mstatus, "This zip has no supported game");
#else
                    snprintf(mstatus, sizeof mstatus, "Drop zips on arcadeport.exe or use the Builder");
#endif
                    SDL_free(ev.drop.file);
                }
                if (binding && ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE) { binding = 0; mstatus[0] = 0; }
                    else {
                        cs.key[binding - 1] = ev.key.keysym.scancode;
                        binding++;
                        if (binding > 8) { binding = 0; cset_write(inipath, &cs, &ini); snprintf(mstatus, sizeof mstatus, "Keys saved"); }
                        else snprintf(mstatus, sizeof mstatus, "Press key for %s", (const char *[]){"Up", "Down", "Left", "Right", "Button 1", "Button 2", "Button 3", "Start"}[binding - 1]);
                    }
                    continue;
                }
                if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
                    int x = ev.button.x, y = ev.button.y, cur_w, cur_h, box_x;
#ifdef _WIN32
                    static const int counts[5] = {3, 3, 6, 2, 1};
#else
                    static const int counts[5] = {3, 2, 6, 2, 1};
#endif
                    SDL_GetWindowSize(win, &cur_w, &cur_h);
                    box_x = menu > 0 ? cmenu_box_x(menu, cur_w) : 0;
                    if (y < CMENU_H) {
                        int slot = x >= 8 ? (x - 8) / CMENU_SLOT : -1;
                        menu = (slot >= 0 && slot < 5) ? slot + 1 : 0;
                    } else if (menu && x >= box_x && x < box_x + CMENU_BOX_W && y < CMENU_H + 4 + 16 * (counts[menu - 1] + (menu == 5 && g_nsp_avail ? 1 : 0))) {
                        int item = (y - CMENU_H - 4) / 16, keep_menu = 0;
                        if (y < CMENU_H + 4) item = 0;
                        if (menu == 1) {
                            if (item == 0) { cps2_reset(b); paused = 0; }
                            else if (item == 1) paused = !paused;
                            else if (item == 2) quit = 1;
                        } else if (menu == 2) {
                            if (item == 0) {
                                binding = 1;
                                snprintf(mstatus, sizeof mstatus, "Press key for Up");
                            } else if (item == 1) {
                                int k;
                                for (k = 0; k < 8; k++) cs.key[k] = ckey_def[k];
                                cset_write(inipath, &cs, &ini);
                                snprintf(mstatus, sizeof mstatus, "Default keys restored");
#ifdef _WIN32
                            } else if (item == 2) {
                                if (ap_controls_dialog(win, &g_cctl)) {
                                    g_cctl.loaded = 1;
                                    cset_write(inipath, &cs, &ini);
                                    snprintf(mstatus, sizeof mstatus, "Controls saved");
                                }
#endif
                            }
                        } else if (menu == 3) {
                            if (item == 0) {
                                cs.scale = cs.scale % 4 + 1;
                                if (!cs.fullscreen) {
                                    SDL_RestoreWindow(win);
                                    SDL_SetWindowSize(win, CMENU_NW * cs.scale, CMENU_NH * cs.scale + CMENU_H);
                                }
                                cset_write(inipath, &cs, &ini);
                            } else if (item == 1) { cs.integer_scale = !cs.integer_scale; cset_write(inipath, &cs, &ini); }
                            else if (item == 2) {
                                cs.fullscreen = !cs.fullscreen;
                                c_fs_hide = cs.fullscreen;
                                SDL_SetWindowFullscreen(win, cs.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                                cset_write(inipath, &cs, &ini);
                            } else if (item == 3) { ap_slider_begin(&g_cslider, &ini.crt, 0, 100, 5, box_x, CMENU_BOX_W, x); cset_write(inipath, &cs, &ini); keep_menu = 1; }
                            else if (item == 4) { cs.vsync = !cs.vsync; cset_write(inipath, &cs, &ini); snprintf(mstatus, sizeof mstatus, "Vsync applies the next launch"); }
                            else if (item == 5) { ini.show_fps = !ini.show_fps; cset_write(inipath, &cs, &ini); }
                        } else if (menu == 4) {
                            if (item == 0) { ap_slider_begin(&g_cslider, &ini.volume, 0, 100, 5, box_x, CMENU_BOX_W, x); keep_menu = 1; }
                            else if (item == 1) ini.mute = !ini.mute;
                            cset_write(inipath, &cs, &ini);
                        } else if (menu == 5 && item == 0) { ini.show_fps = !ini.show_fps; cset_write(inipath, &cs, &ini); }
                        else if (menu == 5 && item == 1 && g_nsp_avail) {
                            ini.no_spell_pause = !ini.no_spell_pause;
                            cps2_set_no_spell_pause(b, ini.no_spell_pause);
                            cset_write(inipath, &cs, &ini);
                            snprintf(mstatus, sizeof mstatus, ini.no_spell_pause ? "No Spell-Pause on" : "No Spell-Pause off (arcade)");
                        }
                        if (!keep_menu) menu = 0;
                    } else menu = 0;
                }
                if (ev.type == SDL_MOUSEMOTION && g_cslider.active) ap_slider_motion(&g_cslider, ev.motion.x);
                if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT && ap_slider_end(&g_cslider)) cset_write(inipath, &cs, &ini);
                if (ev.type == SDL_KEYDOWN && menu) {
                    SDL_Scancode ssc = ev.key.keysym.scancode;
                    if (menu == 3 && ap_slider_key(ssc, &ini.crt, 0, 100, 5)) cset_write(inipath, &cs, &ini);
                    else if (menu == 4 && ap_slider_key(ssc, &ini.volume, 0, 100, 5)) cset_write(inipath, &cs, &ini);
                }
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    if (ev.key.keysym.scancode == SDL_SCANCODE_ESCAPE) { if (menu) menu = 0; else quit = 1; }
                    if (ev.key.keysym.scancode == SDL_SCANCODE_F11) ini.show_fps = !ini.show_fps;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_P) paused = !paused;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_F5) { cps2_reset(b); }
                    if (ev.key.keysym.scancode == SDL_SCANCODE_F6) ini.crt = (ini.crt + 25) % 125;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_M) ini.mute = !ini.mute;
                    if (ev.key.keysym.scancode == SDL_SCANCODE_RETURN && (SDL_GetModState() & KMOD_ALT)) {
                        Uint32 fl = SDL_GetWindowFlags(win);
                        cs.fullscreen = (fl & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : 1;
                        c_fs_hide = cs.fullscreen;
                        SDL_SetWindowFullscreen(win, cs.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        cset_write(inipath, &cs, &ini);
                    }
                }
            }
            keys = SDL_GetKeyboardState(NULL);
            memset(&c, 0, sizeof c);
            if (!g_cctl.loaded) {
            c.up[0] = keys[cs.key[0]]; c.down[0] = keys[cs.key[1]];
            c.left[0] = keys[cs.key[2]]; c.right[0] = keys[cs.key[3]];
            c.b1[0] = keys[cs.key[4]] || keys[SDL_SCANCODE_LCTRL];
            c.b2[0] = keys[cs.key[5]] || keys[SDL_SCANCODE_LALT];
            c.b3[0] = keys[cs.key[6]] || keys[SDL_SCANCODE_SPACE];
            c.coin[0] = keys[SDL_SCANCODE_5]; c.start[0] = keys[cs.key[7]];
            c.coin[1] = keys[SDL_SCANCODE_6]; c.start[1] = keys[SDL_SCANCODE_2];
            if (g_dd) {
                c.b4[0] = keys[SDL_SCANCODE_V];
                c.b4[1] = keys[SDL_SCANCODE_W];
                c.coin[2] = keys[SDL_SCANCODE_7]; c.start[2] = keys[SDL_SCANCODE_3];
                c.up[2] = keys[SDL_SCANCODE_I]; c.down[2] = keys[SDL_SCANCODE_K];
                c.left[2] = keys[SDL_SCANCODE_J]; c.right[2] = keys[SDL_SCANCODE_L];
                c.b1[2] = keys[SDL_SCANCODE_U]; c.b2[2] = keys[SDL_SCANCODE_O]; c.b3[2] = keys[SDL_SCANCODE_P];
                c.b4[2] = keys[SDL_SCANCODE_LEFTBRACKET];
                c.coin[3] = keys[SDL_SCANCODE_8]; c.start[3] = keys[SDL_SCANCODE_4];
                c.up[3] = keys[SDL_SCANCODE_KP_8]; c.down[3] = keys[SDL_SCANCODE_KP_5];
                c.left[3] = keys[SDL_SCANCODE_KP_4]; c.right[3] = keys[SDL_SCANCODE_KP_6];
                c.b1[3] = keys[SDL_SCANCODE_KP_7]; c.b2[3] = keys[SDL_SCANCODE_KP_9];
                c.b3[3] = keys[SDL_SCANCODE_KP_DIVIDE]; c.b4[3] = keys[SDL_SCANCODE_KP_MULTIPLY];
            }
            c.up[1] = keys[SDL_SCANCODE_R]; c.down[1] = keys[SDL_SCANCODE_F];
            c.left[1] = keys[SDL_SCANCODE_D]; c.right[1] = keys[SDL_SCANCODE_G];
            c.b1[1] = keys[SDL_SCANCODE_A]; c.b2[1] = keys[SDL_SCANCODE_S]; c.b3[1] = keys[SDL_SCANCODE_Q];
            for (i = 0; i < npad && i < npl; i++) {
                SDL_GameController *p = pads[i];
                int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
                int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
                if (!p) continue;
                c.left[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || ax < -12000;
                c.right[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || ax > 12000;
                c.up[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_UP) || ay < -12000;
                c.down[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || ay > 12000;
                c.b1[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_X);
                c.b2[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_A);
                c.b3[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_B);
                if (g_dd) c.b4[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_Y);
                c.start[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_START);
                c.coin[i] |= SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_BACK);
            }
            } else {
                /* Phase 7d Controls dialog bindings (keyboard + gamepad per player). */
                for (i = 0; i < npl; i++) {
                    SDL_GameController *p = i < npad ? pads[i] : NULL;
                    c.up[i] = ap_key_down(&g_cctl, keys, i, AP_UP) || ap_pad_down(&g_cctl, p, i, AP_UP);
                    c.down[i] = ap_key_down(&g_cctl, keys, i, AP_DOWN) || ap_pad_down(&g_cctl, p, i, AP_DOWN);
                    c.left[i] = ap_key_down(&g_cctl, keys, i, AP_LEFT) || ap_pad_down(&g_cctl, p, i, AP_LEFT);
                    c.right[i] = ap_key_down(&g_cctl, keys, i, AP_RIGHT) || ap_pad_down(&g_cctl, p, i, AP_RIGHT);
                    c.b1[i] = ap_key_down(&g_cctl, keys, i, AP_B1) || ap_pad_down(&g_cctl, p, i, AP_B1);
                    c.b2[i] = ap_key_down(&g_cctl, keys, i, AP_B2) || ap_pad_down(&g_cctl, p, i, AP_B2);
                    c.b3[i] = ap_key_down(&g_cctl, keys, i, AP_B3) || ap_pad_down(&g_cctl, p, i, AP_B3);
                    if (g_dd) c.b4[i] = ap_key_down(&g_cctl, keys, i, AP_B4) || ap_pad_down(&g_cctl, p, i, AP_B4);
                    c.coin[i] = ap_key_down(&g_cctl, keys, i, AP_COIN) || ap_pad_down(&g_cctl, p, i, AP_COIN);
                    c.start[i] = ap_key_down(&g_cctl, keys, i, AP_START) || ap_pad_down(&g_cctl, p, i, AP_START);
                    if (p) {
                        int ax = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
                        int ay = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTY);
                        c.left[i] |= ax < -12000; c.right[i] |= ax > 12000;
                        c.up[i] |= ay < -12000; c.down[i] |= ay > 12000;
                    }
                }
            }
            cps2_set_controls(b, &c);
            {
                Uint64 now = SDL_GetPerformanceCounter();
                double freq = (double)SDL_GetPerformanceFrequency();
                int ran = 0;
                Uint64 t0 = now;
                if (!last) last = now;
                acc += (double)(now - last) / freq * CPS2_FPS;
                last = now;
                if (acc > 4.0) acc = 4.0;
                if (!paused) {
                    while (acc >= 1.0 && ran < 3) { cps2_frame(b); acc -= 1.0; ran++; }
                } else acc = 0;
                stat_frames += ran;
                if (ran) {
                    double ms = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / freq / ran;
                    busy_sum += ms * ran;
                    if (ms > busy_max) busy_max = ms;
                }
            }
            /* drop excess audio so latency stays bounded */
            if (audio && cps2_audio_avail(b) > 44100 / 5) {
                static int16_t junk[8192];
                SDL_LockAudioDevice(audio);
                while (cps2_audio_avail(b) > 44100 / 10) cps2_audio_take(b, junk, 2048);
                SDL_UnlockAudioDevice(audio);
            }
            memcpy(fb, cps2_pixels(b), sizeof(uint32_t) * CPS2_W * CPS2_H);
            if (ini.crt) {
                int y, x, keep = 100 - ini.crt / 2;
                if (keep < 20) keep = 20;
                for (y = 1; y < CPS2_H; y += 2)
                    for (x = 0; x < CPS2_W; x++) {
                        uint32_t p = fb[y * CPS2_W + x];
                        fb[y * CPS2_W + x] = 0xff000000u | ((((p >> 16) & 255) * (unsigned)keep / 100) << 16) |
                            ((((p >> 8) & 255) * (unsigned)keep / 100) << 8) | ((p & 255) * (unsigned)keep / 100);
                    }
            }
            SDL_UpdateTexture(tex, NULL, fb, CPS2_W * 4);
            SDL_GetRendererOutputSize(ren, &ww, &wh);
            /* 4:3 picture fitted in the window */
            {
                SDL_Rect lay;
                cmenu_layout(ww, wh, cs.integer_scale, &lay);
                dw = lay.w; dh = lay.h;
            }
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            {
                SDL_Rect dst;
                cmenu_layout(ww, wh, cs.integer_scale, &dst);
                SDL_RenderCopy(ren, tex, NULL, &dst);
                if (ini.show_fps) {
                    double el = (double)(SDL_GetPerformanceCounter() - stat_t) / (double)SDL_GetPerformanceFrequency();
                    static char txt[40] = "";
                    static double shown_fps = 0;
                    int px = dh / 224, len, cx;
                    const char *q;
                    SDL_Rect bg;
                    if (px < 1) px = 1;
                    if (el >= 0.5) {
                        shown_fps = stat_frames / el;
                        snprintf(txt, sizeof txt, "%.1f FPS %d%%", shown_fps, (int)(shown_fps * 100.0 / CPS2_FPS + 0.5));
                        if (el >= 1.0) {
                            if (++secs >= 5) {
                                snprintf(line, sizeof line, "timing: %.1f game fps, %.2f ms/game frame (max %.2f), audio underruns %d",
                                         shown_fps, stat_frames ? busy_sum / stat_frames : 0.0, busy_max, g_under - stat_under0);
                                logline(logp, line);
                                secs = 0;
                            }
                            if (++nv_secs >= 10) {
                                FILE *nf = fopen(nvpath, "wb");
                                if (nf) { uint8_t *nb = (uint8_t *)malloc(cps2_nvram_size()); if (nb) { cps2_nvram_save(b, nb); fwrite(nb, 1, cps2_nvram_size(), nf); free(nb); } fclose(nf); }
                                nv_secs = 0;
                            }
                            stat_t = SDL_GetPerformanceCounter(); stat_frames = 0; busy_sum = 0; busy_max = 0; stat_under0 = g_under;
                        }
                    }
                    len = (int)strlen(txt);
                    bg.x = dst.x + dw - len * 6 * px - 10; bg.y = dst.y + 4; bg.w = len * 6 * px + 6; bg.h = 7 * px + 4;
                    if (len) {
                        int row, colb;
                        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
                        SDL_RenderFillRect(ren, &bg);
                        SDL_SetRenderDrawColor(ren, 255, 230, 80, 255);
                        for (q = txt, cx = bg.x + 3; *q; q++, cx += 6 * px)
                            for (row = 0; row < 7; row++)
                                for (colb = 0; colb < 5; colb++)
                                    if (glyph(*q)[row] & (0x10 >> colb)) { SDL_Rect r2 = {cx + colb * px, bg.y + 2 + row * px, px, px}; SDL_RenderFillRect(ren, &r2); }
                    }
                }
            }
            {
                SDL_Rect bar = {0, 0, ww, CMENU_H};
                if (!c_fs_hide) {
                SDL_SetRenderDrawColor(ren, 28, 32, 40, 255);
                SDL_RenderFillRect(ren, &bar);
                for (i = 0; i < 5; i++)
                    menu_text(ren, 8 + i * CMENU_SLOT, 7, menus[i],
                              menu == i + 1 ? (SDL_Color){255, 196, 64, 255} : (SDL_Color){220, 224, 230, 255});
                if (ww > 8 + 5 * CMENU_SLOT + 40 && mstatus[0])
                    menu_text(ren, 8 + 5 * CMENU_SLOT + 8, 7, mstatus, (SDL_Color){160, 176, 190, 255});
                if (menu) {
                    SDL_Rect box = {cmenu_box_x(menu, ww), CMENU_H, CMENU_BOX_W, 0};
                    const char *items[6];
                    char ml[64], mv[64];
                    int n = 0, k;
                    if (menu == 1) {
                        items[0] = "Reset"; items[1] = paused ? "Resume" : "Pause"; items[2] = "Quit"; n = 3;
                    } else if (menu == 2) {
                        items[0] = "Bind keys"; items[1] = "Default keys"; n = 2;
#ifdef _WIN32
                        items[2] = "Controls..."; n = 3; /* Phase 8b: was clickable but never drawn */
#endif
                    } else if (menu == 3) {
                        snprintf(ml, sizeof ml, "Window size %dx", cs.scale);
                        items[0] = ml;
                        items[1] = cs.integer_scale ? "Integer scale on" : "Integer scale off";
                        items[2] = cs.fullscreen ? "Window" : "Fullscreen";
                        snprintf(mv, sizeof mv, "CRT %d%%", ini.crt);
                        items[3] = mv;
                        items[4] = cs.vsync ? "Vsync on" : "Vsync off";
                        items[5] = ini.show_fps ? "FPS display on" : "FPS display off";
                        n = 6;
                    } else if (menu == 4) {
                        snprintf(ml, sizeof ml, "Vol %d%%", ini.volume);
                        items[0] = ml; items[1] = ini.mute ? "Unmute" : "Mute"; n = 2;
                    } else {
                        items[0] = ini.show_fps ? "FPS display on" : "FPS display off"; n = 1;
                        if (g_nsp_avail) { items[1] = ini.no_spell_pause ? "No Spell-Pause on" : "No Spell-Pause off"; n = 2; }
                    }
                    box.h = 8 + 16 * n;
                    SDL_SetRenderDrawColor(ren, 36, 42, 54, 255);
                    SDL_RenderFillRect(ren, &box);
                    for (k = 0; k < n; k++) { menu_text(ren, box.x + 6, box.y + 6 + k * 16, items[k], (SDL_Color){240, 240, 240, 255}); if (menu == 3 && k == 3) ap_slider_draw(ren, box.x, box.y + 6 + k * 16, CMENU_BOX_W, ini.crt, 0, 100); else if (menu == 4 && k == 0) ap_slider_draw(ren, box.x, box.y + 6 + k * 16, CMENU_BOX_W, ini.volume, 0, 100); }
                }
            }
                }
            SDL_RenderPresent(ren);
        }
        SDL_DelEventWatch(clive_resize, NULL);
        {
            FILE *nf = fopen(nvpath, "wb");
            if (nf) { uint8_t *nb = (uint8_t *)malloc(cps2_nvram_size()); if (nb) { cps2_nvram_save(b, nb); fwrite(nb, 1, cps2_nvram_size(), nf); free(nb); } fclose(nf); }
        }
        if (audio) SDL_CloseAudioDevice(audio);
        {
            Uint32 fl = SDL_GetWindowFlags(win);
            if (!(fl & (SDL_WINDOW_FULLSCREEN_DESKTOP | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
                SDL_GetWindowSize(win, &cs.win_w, &cs.win_h);
            }
            cset_write(inipath, &cs, &ini);
        }
        SDL_DestroyTexture(tex);
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        free(fb);
    }
    cps2_destroy(b);
    SDL_Quit();
    return 0;
}

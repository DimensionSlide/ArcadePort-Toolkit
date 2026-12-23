/* Sega Model 2 Original (Daytona USA) path of the ArcadePort runtime (Phase 18).
   496x384 @ 57.524 Hz landscape 4:3, stereo 44.1 kHz Sega Model 1 sound board
   (M68000 + 2x MultiPCM), analog wheel/gas/brake + keyboard + gamepad + VR1-VR4 +
   4-speed shifter, optional CRT scanlines, Alt+Enter fullscreen, .nv backup SRAM. */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "arcadeport/boards/model2.h"
#include "model2_run.h"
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

static model2_t *g_m2_board;
static int g_m2_mute = 0;
static int g_m2_paused = 0;
static int g_m2_gear = 0; /* 0=neutral, 1..4 */

static void SDLCALL m2_audio_cb(void *ud, Uint8 *stream, int len) {
    int16_t *dst = (int16_t *)stream;
    int n = len / 4; /* stereo 16-bit: 4 bytes per frame */
    int got;
    (void)ud;
    if (!g_m2_board || g_m2_paused) { memset(stream, 0, (size_t)len); return; }
    got = model2_audio_take(g_m2_board, dst, n);
    if (got < n) memset(dst + got * 2, 0, (size_t)(n - got) * 4u);
    if (g_m2_mute) memset(stream, 0, (size_t)len);
}

static void read_controls(const Uint8 *keys, SDL_GameController **pads, int npad, model2_controls *c) {
    int steer = 0x80, accel = 0, brake = 0;
    memset(c, 0, sizeof *c);

    if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A])  steer = 0x18;
    if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) steer = 0xe8;
    if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_Z]) accel = 0xff;
    if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_X]) brake = 0xff;

    if (keys[SDL_SCANCODE_5]) c->coin = 1;
    if (keys[SDL_SCANCODE_1] || keys[SDL_SCANCODE_RETURN]) c->start = 1;
    if (keys[SDL_SCANCODE_F2]) c->test = 1;
    if (keys[SDL_SCANCODE_9]) c->service = 1;

    /* View buttons VR1..VR4: Q/E/R/T or V/B/N/M */
    if (keys[SDL_SCANCODE_Q] || keys[SDL_SCANCODE_V]) c->vr[0] = 1;
    if (keys[SDL_SCANCODE_E] || keys[SDL_SCANCODE_B]) c->vr[1] = 1;
    if (keys[SDL_SCANCODE_R] || keys[SDL_SCANCODE_N]) c->vr[2] = 1;
    if (keys[SDL_SCANCODE_T] || keys[SDL_SCANCODE_M]) c->vr[3] = 1;

    /* Manual 4-speed shifter: U/I/O/P or F7..F10 */
    if (keys[SDL_SCANCODE_U]) g_m2_gear = 1;
    if (keys[SDL_SCANCODE_I]) g_m2_gear = 2;
    if (keys[SDL_SCANCODE_O]) g_m2_gear = 3;
    if (keys[SDL_SCANCODE_P]) g_m2_gear = 4;

    if (npad > 0 && pads[0]) {
        SDL_GameController *p = pads[0];
        int lx = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_LEFTX);
        int rt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        int lt = SDL_GameControllerGetAxis(p, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        if (abs(lx) > 3200) {
            int s = 128 + (lx * 127) / 32768;
            if (s < 0) s = 0; else if (s > 255) s = 255;
            steer = s;
        }
        if (rt > 1000) { int v = (rt * 255) / 32767; if (v > accel) accel = v; }
        if (lt > 1000) { int v = (lt * 255) / 32767; if (v > brake) brake = v; }
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_A)) accel = 0xff;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_B) ||
            SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_X)) brake = 0xff;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_BACK))  c->coin = 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_START)) c->start = 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_UP))    c->vr[0] = 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) c->vr[1] = 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_DOWN))  c->vr[2] = 1;
        if (SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_DPAD_LEFT))  c->vr[3] = 1;
    }

    c->steer = (uint8_t)steer;
    c->accel = (uint8_t)accel;
    c->brake = (uint8_t)brake;
    c->gear  = g_m2_gear;
}

static void draw_scanlines(SDL_Renderer *ren, const SDL_Rect *dst, int strength) {
    int y, lh = dst->h / (MODEL2_H * 2);
    if (strength <= 0) return;
    if (lh < 1) lh = 1;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, (Uint8)(strength * 2));
    for (y = 0; y < MODEL2_H; y += 2) {
        SDL_Rect l = { dst->x, dst->y + (int)((long)y * dst->h / MODEL2_H), dst->w, lh };
        SDL_RenderFillRect(ren, &l);
    }
}

int model2_app_run(int argc, char **argv, const uint8_t *overlay, size_t overlay_size,
                   int overlay_id, const char *zip, const char *machine_arg,
                   int nframes, const char *framedir, const char *script, const char *wavpath,
                   const char *exe_dir, const char *ini_base) {
    model2_t *b = NULL;
    char err[256] = "";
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

    if (exe_dir && exe_dir[0] && ini_base && ini_base[0])
        snprintf(g_nv_path, sizeof g_nv_path, "%s/%s.nv", exe_dir, ini_base);
    nv_load(b);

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
        int npad = 0, i, quit = 0, crt = 0;
        Uint64 last = 0;
        double acc = 0.0;

        for (i = 0; i < SDL_NumJoysticks() && npad < 4; i++)
            if (SDL_IsGameController(i)) {
                SDL_GameController *gc = SDL_GameControllerOpen(i);
                if (gc) pads[npad++] = gc;
            }

        snprintf(title, sizeof title, "%s - ArcadePort", model2_title(model2_machine_id(b)));
        win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               MODEL2_W * 2, MODEL2_H * 2,
                               SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); model2_destroy(b); SDL_Quit(); return 1; }
        ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
        if (!ren) { SDL_DestroyWindow(win); model2_destroy(b); SDL_Quit(); return 1; }
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MODEL2_W, MODEL2_H);

        g_m2_board = b;
        memset(&want, 0, sizeof want);
        want.freq = 44100;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        want.callback = m2_audio_cb;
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
                if (ev.type == SDL_DROPFILE && ev.drop.file) {
                    #ifdef _WIN32
                    ap_runtime_open_dropped(ev.drop.file);
#endif
                    SDL_free(ev.drop.file);
                }
                if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
                    SDL_Scancode sc = ev.key.keysym.scancode;
                    SDL_Keymod mod = SDL_GetModState();
                    if (sc == SDL_SCANCODE_ESCAPE) quit = 1;
                    if (sc == SDL_SCANCODE_F5) model2_reset(b);
                    if (sc == SDL_SCANCODE_F6) crt = (crt + 25) % 100;
                    if (sc == SDL_SCANCODE_PAUSE || (sc == SDL_SCANCODE_P && (mod & KMOD_CTRL))) g_m2_paused = !g_m2_paused;
                    if (sc == SDL_SCANCODE_M && (mod & KMOD_CTRL)) g_m2_mute = !g_m2_mute;
                    if (sc == SDL_SCANCODE_RETURN && (mod & KMOD_ALT)) {
                        Uint32 fl = SDL_GetWindowFlags(win);
                        SDL_SetWindowFullscreen(win, (fl & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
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
            }

            SDL_UpdateTexture(tex, NULL, model2_pixels(b), MODEL2_W * 4);
            SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
            SDL_RenderClear(ren);
            {
                int ww = 0, wh = 0;
                SDL_Rect dst;
                SDL_GetRendererOutputSize(ren, &ww, &wh);
                if (ww * 3 > wh * 4) {
                    dst.h = wh;
                    dst.w = (wh * 4) / 3;
                    dst.x = (ww - dst.w) / 2;
                    dst.y = 0;
                } else {
                    dst.w = ww;
                    dst.h = (ww * 3) / 4;
                    dst.x = 0;
                    dst.y = (wh - dst.h) / 2;
                }
                SDL_RenderCopy(ren, tex, NULL, &dst);
                if (crt > 0) draw_scanlines(ren, &dst, crt);
            }
            SDL_RenderPresent(ren);
            SDL_Delay(1);
        }

        if (audio) SDL_CloseAudioDevice(audio);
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

#include "arcadeport/hw.h"

#include <SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Windows-target stub. SDL2 is the host library, so the same file also
   builds on Linux for the smoke test. The core and the Leland profile
   do not include this file. */

#define FB_W 320
#define FB_H 240

typedef struct sdl_state {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    int quit;
    int scale;
} sdl_state;

static int sdl_init(ap_backend *backend, const ap_frame_info *info, int scale) {
    sdl_state *st;
    int w, h;
    if (scale < 1) scale = 1;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return -1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    w = info->width * scale;
    h = info->height * scale;
    st = (sdl_state *)calloc(1, sizeof(*st));
    if (!st) return -1;
    st->scale = scale;
    st->window = SDL_CreateWindow("ArcadePort",
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  w, h, SDL_WINDOW_SHOWN);
    if (!st->window) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        free(st);
        return -1;
    }
    st->renderer = SDL_CreateRenderer(st->window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!st->renderer) {
        st->renderer = SDL_CreateRenderer(st->window, -1, 0);
    }
    if (!st->renderer) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(st->window);
        free(st);
        return -1;
    }
    SDL_RenderSetLogicalSize(st->renderer, info->width, info->height);
    SDL_RenderSetIntegerScale(st->renderer, SDL_TRUE);
    st->texture = SDL_CreateTexture(st->renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING,
                                    info->width, info->height);
    if (!st->texture) {
        fprintf(stderr, "SDL_CreateTexture: %s\n", SDL_GetError());
        SDL_DestroyRenderer(st->renderer);
        SDL_DestroyWindow(st->window);
        free(st);
        return -1;
    }
    backend->userdata = st;
    return 0;
}

static void sdl_shutdown(ap_backend *backend) {
    sdl_state *st = (sdl_state *)backend->userdata;
    if (!st) return;
    if (st->texture) SDL_DestroyTexture(st->texture);
    if (st->renderer) SDL_DestroyRenderer(st->renderer);
    if (st->window) SDL_DestroyWindow(st->window);
    free(st);
    backend->userdata = NULL;
    SDL_Quit();
}

static void sdl_present(ap_backend *backend, const uint32_t *argb,
                        int width, int height, int pitch_px) {
    sdl_state *st = (sdl_state *)backend->userdata;
    uint32_t *pixels = NULL;
    int pitch = 0;
    int y;
    if (!st || !st->texture) return;
    if (SDL_LockTexture(st->texture, NULL, (void **)&pixels, &pitch) != 0) return;
    for (y = 0; y < height; y++) {
        memcpy((uint8_t *)pixels + (size_t)y * (size_t)pitch,
               argb + (size_t)y * (size_t)pitch_px,
               (size_t)width * sizeof(uint32_t));
    }
    SDL_UnlockTexture(st->texture);
    SDL_RenderClear(st->renderer);
    SDL_RenderCopy(st->renderer, st->texture, NULL, NULL);
    SDL_RenderPresent(st->renderer);
}

static uint32_t sdl_poll(ap_backend *backend) {
    sdl_state *st = (sdl_state *)backend->userdata;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) st->quit = 1;
        if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) st->quit = 1;
    }
    return st->quit ? 1u : 0u;
}

static int sdl_quit(ap_backend *backend) {
    sdl_state *st = (sdl_state *)backend->userdata;
    return st && st->quit;
}

static void fill_pattern(uint32_t *fb, int frame) {
    int y, x;
    static const uint32_t bars[8] = {
        0xffc00000, 0xffc06000, 0xffc0c000, 0xff00a000,
        0xff0080c0, 0xff2020c0, 0xff8020a0, 0xffe0e0e0
    };
    for (y = 0; y < FB_H; y++) {
        for (x = 0; x < FB_W; x++) {
            fb[(size_t)y * FB_W + (size_t)x] = bars[(x / 40) & 7];
        }
    }
    {
        int bx = (frame * 3) % (FB_W - 24);
        int by = 100 + ((frame / 2) % 40);
        for (y = 0; y < 24; y++) {
            for (x = 0; x < 24; x++) {
                fb[(size_t)(by + y) * FB_W + (size_t)(bx + x)] = 0xffffffff;
            }
        }
    }
}

int main(int argc, char **argv) {
    ap_backend backend;
    ap_frame_info info;
    uint32_t *fb;
    int scale = 3;
    int frame = 0;
    int limit = 0;
    const char *env;
    if (argc > 1) scale = atoi(argv[1]);
    if (scale < 1) scale = 1;
    env = getenv("AP_EXIT_FRAMES");
    if (env && *env) limit = atoi(env);
    info.width = FB_W;
    info.height = FB_H;
    info.refresh_num = 65955649;
    info.refresh_den = 1000000;
    memset(&backend, 0, sizeof backend);
    backend.init = sdl_init;
    backend.shutdown = sdl_shutdown;
    backend.present = sdl_present;
    backend.poll_input = sdl_poll;
    backend.should_quit = sdl_quit;
    if (backend.init(&backend, &info, scale) != 0) return 1;
    fb = (uint32_t *)malloc((size_t)FB_W * FB_H * sizeof(uint32_t));
    if (!fb) {
        backend.shutdown(&backend);
        return 1;
    }
    fprintf(stderr, "ArcadePort window %dx%d logical, integer scale %d\n", FB_W, FB_H, scale);
    while (!backend.should_quit(&backend)) {
        fill_pattern(fb, frame);
        backend.present(&backend, fb, FB_W, FB_H, FB_W);
        if (backend.poll_input(&backend) & 1u) break;
        frame++;
        if (limit > 0 && frame >= limit) break;
        if (limit == 0) SDL_Delay(16);
    }
    fprintf(stderr, "presented %d frames\n", frame);
    free(fb);
    backend.shutdown(&backend);
    return frame > 0 ? 0 : 1;
}

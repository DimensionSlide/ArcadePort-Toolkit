/* Shared lightweight SDL2 horizontal slider helper for ArcadePort player menus.
   Used for all incremental settings (Volume, CRT strength, Steering sensitivity)
   so mouse drag, click-to-jump, keyboard Left/Right/Home/End, live preview and
   .ini persistence behave identically in every game window. */
#ifndef ARCADEPORT_SLIDER_UI_H
#define ARCADEPORT_SLIDER_UI_H

#include <SDL.h>

typedef struct ap_slider_drag {
    int active;
    int *val;
    int min_v, max_v, step_v;
    int track_x, track_w;
} ap_slider_drag;

#define AP_SLIDER_LABEL_W 68

static inline int ap_slider_clamp(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int ap_slider_set_from_x(ap_slider_drag *d, int mx) {
    int v;
    if (!d || !d->val || d->track_w <= 1) return 0;
    if (mx <= d->track_x) v = d->min_v;
    else if (mx >= d->track_x + d->track_w) v = d->max_v;
    else {
        long num = (long)(mx - d->track_x) * (long)(d->max_v - d->min_v) + d->track_w / 2;
        v = d->min_v + (int)(num / d->track_w);
    }
    v = ap_slider_clamp(v, d->min_v, d->max_v);
    if (*d->val != v) { *d->val = v; return 1; }
    return 0;
}

static inline void ap_slider_begin(ap_slider_drag *d, int *val, int min_v, int max_v, int step_v,
                                   int box_x, int box_w, int mx) {
    d->active = 1;
    d->val = val;
    d->min_v = min_v;
    d->max_v = max_v;
    d->step_v = step_v > 0 ? step_v : 5;
    d->track_x = box_x + AP_SLIDER_LABEL_W;
    d->track_w = box_w - AP_SLIDER_LABEL_W - 8;
    if (d->track_w < 24) d->track_w = 24;
    if (mx >= d->track_x - 4) {
        ap_slider_set_from_x(d, mx);
    } else {
        /* Clicking the label nudges up by step_v (wrapping only if already at max). */
        int nv = *val + d->step_v;
        if (nv > max_v) nv = min_v;
        *val = nv;
    }
}

static inline int ap_slider_motion(ap_slider_drag *d, int mx) {
    if (!d || !d->active) return 0;
    return ap_slider_set_from_x(d, mx);
}

static inline int ap_slider_end(ap_slider_drag *d) {
    if (!d || !d->active) return 0;
    d->active = 0;
    return 1;
}

static inline int ap_slider_key(SDL_Scancode sc, int *val, int min_v, int max_v, int step_v) {
    int nv = *val;
    if (!val) return 0;
    if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_MINUS || sc == SDL_SCANCODE_KP_MINUS) nv -= step_v;
    else if (sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_EQUALS || sc == SDL_SCANCODE_KP_PLUS) nv += step_v;
    else if (sc == SDL_SCANCODE_HOME) nv = min_v;
    else if (sc == SDL_SCANCODE_END) nv = max_v;
    else return 0;
    nv = ap_slider_clamp(nv, min_v, max_v);
    if (nv != *val) { *val = nv; return 1; }
    return 0;
}

static inline void ap_slider_draw(SDL_Renderer *ren, int box_x, int row_y, int box_w,
                                  int val, int min_v, int max_v) {
    int tx = box_x + AP_SLIDER_LABEL_W;
    int tw = box_w - AP_SLIDER_LABEL_W - 8;
    int span = max_v - min_v;
    int fill_w, kx;
    SDL_Rect trough, fill, thumb;
    if (tw < 24 || span <= 0) return;
    val = ap_slider_clamp(val, min_v, max_v);
    fill_w = (int)((long)(val - min_v) * tw / span);
    trough.x = tx; trough.y = row_y + 2; trough.w = tw; trough.h = 4;
    SDL_SetRenderDrawColor(ren, 18, 22, 30, 255);
    SDL_RenderFillRect(ren, &trough);
    SDL_SetRenderDrawColor(ren, 70, 82, 102, 255);
    SDL_RenderDrawRect(ren, &trough);
    if (fill_w > 0) {
        fill.x = tx; fill.y = row_y + 2; fill.w = fill_w; fill.h = 4;
        SDL_SetRenderDrawColor(ren, 85, 175, 255, 255);
        SDL_RenderFillRect(ren, &fill);
    }
    kx = tx + fill_w - 3;
    if (kx < tx - 2) kx = tx - 2;
    if (kx > tx + tw - 4) kx = tx + tw - 4;
    thumb.x = kx; thumb.y = row_y - 2; thumb.w = 6; thumb.h = 12;
    SDL_SetRenderDrawColor(ren, 236, 240, 248, 255);
    SDL_RenderFillRect(ren, &thumb);
    SDL_SetRenderDrawColor(ren, 40, 50, 66, 255);
    SDL_RenderDrawRect(ren, &thumb);
}

#endif /* ARCADEPORT_SLIDER_UI_H */

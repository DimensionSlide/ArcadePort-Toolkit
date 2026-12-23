/* Shared vector renderer (Phase 13). See include/arcadeport/vector.h. */
#include "arcadeport/vector.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct vec_view {
    int w, h, ww, wh;
    int gw, gh;           /* glow buffer (quarter size) */
    float *acc;           /* w * h * 3 */
    float *glow, *tmp;    /* gw * gh * 3 */
    float persist, beam, gain, glowk;
};

vec_view *vec_create(int width, int height, int world_w, int world_h) {
    vec_view *v = (vec_view *)calloc(1, sizeof *v);
    if (!v) return NULL;
    v->w = width; v->h = height; v->ww = world_w; v->wh = world_h;
    v->gw = (width + 3) / 4; v->gh = (height + 3) / 4;
    v->acc = (float *)calloc((size_t)width * height * 3, sizeof(float));
    v->glow = (float *)calloc((size_t)v->gw * v->gh * 3, sizeof(float));
    v->tmp = (float *)calloc((size_t)v->gw * v->gh * 3, sizeof(float));
    if (!v->acc || !v->glow || !v->tmp) { vec_destroy(v); return NULL; }
    v->persist = 0.30f;
    v->beam = (float)height / 384.0f * 1.35f;
    if (v->beam < 1.2f) v->beam = 1.2f;
    v->gain = 1.15f;
    v->glowk = 0.55f;
    return v;
}
void vec_destroy(vec_view *v) {
    if (!v) return;
    free(v->acc); free(v->glow); free(v->tmp); free(v);
}
void vec_clear(vec_view *v) { memset(v->acc, 0, (size_t)v->w * v->h * 3 * sizeof(float)); }
void vec_set_persistence(vec_view *v, float p) { v->persist = p < 0 ? 0 : p > 0.9f ? 0.9f : p; }
void vec_set_beam(vec_view *v, float width_px, float gain, float glow) { v->beam = width_px; v->gain = gain; v->glowk = glow; }
int vec_width(const vec_view *v) { return v->w; }
int vec_height(const vec_view *v) { return v->h; }

static inline void plot(vec_view *v, int x, int y, float cov, const float *col) {
    float *p;
    if (x < 0 || y < 0 || x >= v->w || y >= v->h || cov <= 0.0f) return;
    p = v->acc + ((size_t)y * v->w + x) * 3;
    p[0] += col[0] * cov; p[1] += col[1] * cov; p[2] += col[2] * cov;
}

static void draw_seg(vec_view *v, float x0, float y0, float x1, float y1, const float *col) {
    float hw = v->beam * 0.5f, dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    int i, j, a, b;
    if (len < 0.25f) {                              /* a dot */
        int r = (int)(hw + 1.5f);
        int cx = (int)floorf(x0), cy = (int)floorf(y0);
        for (j = cy - r; j <= cy + r; j++)
            for (i = cx - r; i <= cx + r; i++) {
                float ddx = (float)i + 0.5f - x0, ddy = (float)j + 0.5f - y0;
                float d = sqrtf(ddx * ddx + ddy * ddy);
                plot(v, i, j, fminf(1.0f, fmaxf(0.0f, hw + 0.5f - d)), col);
            }
        return;
    }
    {
        float ux = dx / len, uy = dy / len;
        x0 -= ux * hw * 0.8f; y0 -= uy * hw * 0.8f; x1 += ux * hw * 0.8f; y1 += uy * hw * 0.8f;
        dx = x1 - x0; dy = y1 - y0;
    }
    if (fabsf(dx) >= fabsf(dy)) {                   /* x major */
        float m = dy / dx, k = 1.0f / sqrtf(1.0f + m * m);
        int xa = (int)floorf(fminf(x0, x1)), xb = (int)floorf(fmaxf(x0, x1));
        int rr = (int)(hw + 1.5f + fabsf(m) * 0.5f);
        for (a = xa; a <= xb; a++) {
            float xc = (float)a + 0.5f, yl, t;
            t = (xc - x0) / dx;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            yl = y0 + t * dy;
            if (xc < fminf(x0, x1) - 0.5f || xc > fmaxf(x0, x1) + 0.5f) continue;
            for (b = (int)floorf(yl) - rr; b <= (int)floorf(yl) + rr; b++) {
                float d = fabsf((float)b + 0.5f - yl) * k;
                plot(v, a, b, fminf(1.0f, fmaxf(0.0f, hw + 0.5f - d)) * k, col);
            }
        }
    } else {                                        /* y major */
        float m = dx / dy, k = 1.0f / sqrtf(1.0f + m * m);
        int ya = (int)floorf(fminf(y0, y1)), yb = (int)floorf(fmaxf(y0, y1));
        int rr = (int)(hw + 1.5f + fabsf(m) * 0.5f);
        for (b = ya; b <= yb; b++) {
            float yc = (float)b + 0.5f, xl, t;
            t = (yc - y0) / dy;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            xl = x0 + t * dx;
            if (yc < fminf(y0, y1) - 0.5f || yc > fmaxf(y0, y1) + 0.5f) continue;
            for (a = (int)floorf(xl) - rr; a <= (int)floorf(xl) + rr; a++) {
                float d = fabsf((float)a + 0.5f - xl) * k;
                plot(v, a, b, fminf(1.0f, fmaxf(0.0f, hw + 0.5f - d)) * k, col);
            }
        }
    }
}

static void blur_pass(const float *src, float *dst, int w, int h, int horiz) {
    int x, y, c;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            for (c = 0; c < 3; c++) {
                float s = 0.0f, wsum = 0.0f;
                int k;
                for (k = -3; k <= 3; k++) {
                    int xx = horiz ? x + k : x, yy = horiz ? y : y + k;
                    float wt = (float)(4 - (k < 0 ? -k : k));
                    if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                    s += src[((size_t)yy * w + xx) * 3 + c] * wt; wsum += wt;
                }
                dst[((size_t)y * w + x) * 3 + c] = s / 16.0f;
                (void)wsum;
            }
}

void vec_render(vec_view *v, const vg_list *list, uint32_t *out) {
    size_t i, n = (size_t)v->w * v->h * 3;
    int x, y, c, k;
    float sx = (float)v->w / (float)v->ww / 65536.0f, sy = (float)v->h / (float)v->wh / 65536.0f;
    float px = 0.0f, py = 0.0f;
    for (i = 0; i < n; i++) v->acc[i] *= v->persist;
    for (k = 0; k < list->n; k++) {
        const vg_point *p = &list->p[k];
        float cx = (float)p->x * sx, cy = (float)p->y * sy;
        if (k == 0) { px = cx; py = cy; }
        if (p->inten > 0) {
            float b = ((float)p->inten / 255.0f) * (1.0f - v->persist) * v->gain;
            float col[3];
            col[0] = (float)((p->rgb >> 16) & 255) / 255.0f * b;
            col[1] = (float)((p->rgb >> 8) & 255) / 255.0f * b;
            col[2] = (float)(p->rgb & 255) / 255.0f * b;
            draw_seg(v, px, py, cx, cy, col);
        }
        px = cx; py = cy;
    }
    /* glow: quarter-size box downsample, separable blur, bilinear-ish add */
    memset(v->glow, 0, (size_t)v->gw * v->gh * 3 * sizeof(float));
    for (y = 0; y < v->h; y++)
        for (x = 0; x < v->w; x++)
            for (c = 0; c < 3; c++)
                v->glow[((size_t)(y / 4) * v->gw + x / 4) * 3 + c] += v->acc[((size_t)y * v->w + x) * 3 + c] * (1.0f / 16.0f);
    blur_pass(v->glow, v->tmp, v->gw, v->gh, 1);
    blur_pass(v->tmp, v->glow, v->gw, v->gh, 0);
    blur_pass(v->glow, v->tmp, v->gw, v->gh, 1);
    blur_pass(v->tmp, v->glow, v->gw, v->gh, 0);
    for (y = 0; y < v->h; y++)
        for (x = 0; x < v->w; x++) {
            float fx = ((float)x + 0.5f) / 4.0f - 0.5f, fy = ((float)y + 0.5f) / 4.0f - 0.5f;
            int gx = (int)floorf(fx), gy = (int)floorf(fy), ch;
            float tx = fx - (float)gx, ty = fy - (float)gy, rgb[3];
            uint32_t o = 0xff000000u;
            for (ch = 0; ch < 3; ch++) {
                float g00, g10, g01, g11, g;
                int x0 = gx < 0 ? 0 : gx, x1 = gx + 1 >= v->gw ? v->gw - 1 : gx + 1;
                int y0 = gy < 0 ? 0 : gy, y1 = gy + 1 >= v->gh ? v->gh - 1 : gy + 1;
                g00 = v->glow[((size_t)y0 * v->gw + x0) * 3 + ch]; g10 = v->glow[((size_t)y0 * v->gw + x1) * 3 + ch];
                g01 = v->glow[((size_t)y1 * v->gw + x0) * 3 + ch]; g11 = v->glow[((size_t)y1 * v->gw + x1) * 3 + ch];
                g = (g00 * (1 - tx) + g10 * tx) * (1 - ty) + (g01 * (1 - tx) + g11 * tx) * ty;
                {
                    float val = v->acc[((size_t)y * v->w + x) * 3 + ch] + g * v->glowk * 3.0f;
                    if (val > 1.0f) val = 1.0f;
                    rgb[ch] = powf(val, 0.85f);
                }
            }
            o |= ((uint32_t)(rgb[0] * 255.0f + 0.5f) << 16) | ((uint32_t)(rgb[1] * 255.0f + 0.5f) << 8) | (uint32_t)(rgb[2] * 255.0f + 0.5f);
            out[(size_t)y * v->w + x] = o;
        }
}

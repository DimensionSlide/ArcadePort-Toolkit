/* Shared vector renderer (Phase 13, optimized Phase 19). See include/arcadeport/vector.h. */
#include "arcadeport/vector.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { GAMMA_LUT_SIZE = 4096 };
static uint8_t g_gamma_lut[GAMMA_LUT_SIZE + 1];
static int g_gamma_ready = 0;

static void init_gamma_lut(void) {
    int i;
    if (g_gamma_ready) return;
    for (i = 0; i <= GAMMA_LUT_SIZE; i++) {
        float v = powf((float)i / (float)GAMMA_LUT_SIZE, 0.85f);
        int b = (int)(v * 255.0f + 0.5f);
        g_gamma_lut[i] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
    }
    g_gamma_ready = 1;
}

struct vec_view {
    int w, h, ww, wh;
    int gw, gh;           /* glow buffer (quarter size, 4x4 tile grid) */
    float *acc;           /* w * h * 3 */
    float *glow, *tmp;    /* gw * gh * 3 */
    uint8_t *tile_nz;     /* gw * gh: 1 if 4x4 block in acc has any non-zero pixel */
    uint8_t *glow_nz;     /* gw * gh: 1 if glow cell is non-zero */
    float persist, beam, gain, glowk;
};

vec_view *vec_create(int width, int height, int world_w, int world_h) {
    vec_view *v = (vec_view *)calloc(1, sizeof *v);
    if (!v) return NULL;
    init_gamma_lut();
    v->w = width; v->h = height; v->ww = world_w; v->wh = world_h;
    v->gw = (width + 3) / 4; v->gh = (height + 3) / 4;
    v->acc = (float *)calloc((size_t)width * height * 3, sizeof(float));
    v->glow = (float *)calloc((size_t)v->gw * v->gh * 3, sizeof(float));
    v->tmp = (float *)calloc((size_t)v->gw * v->gh * 3, sizeof(float));
    v->tile_nz = (uint8_t *)calloc((size_t)v->gw * v->gh, 1);
    v->glow_nz = (uint8_t *)calloc((size_t)v->gw * v->gh, 1);
    if (!v->acc || !v->glow || !v->tmp || !v->tile_nz || !v->glow_nz) { vec_destroy(v); return NULL; }
    v->persist = 0.30f;
    v->beam = (float)height / 384.0f * 1.35f;
    if (v->beam < 1.2f) v->beam = 1.2f;
    v->gain = 1.15f;
    v->glowk = 0.55f;
    return v;
}
void vec_destroy(vec_view *v) {
    if (!v) return;
    free(v->acc); free(v->glow); free(v->tmp); free(v->tile_nz); free(v->glow_nz); free(v);
}
void vec_clear(vec_view *v) {
    memset(v->acc, 0, (size_t)v->w * v->h * 3 * sizeof(float));
    memset(v->tile_nz, 0, (size_t)v->gw * v->gh);
}
void vec_set_persistence(vec_view *v, float p) { v->persist = p < 0 ? 0 : p > 0.9f ? 0.9f : p; }
void vec_set_beam(vec_view *v, float width_px, float gain, float glow) { v->beam = width_px; v->gain = gain; v->glowk = glow; }
int vec_width(const vec_view *v) { return v->w; }
int vec_height(const vec_view *v) { return v->h; }

static inline void plot(vec_view *v, int x, int y, float cov, const float *col) {
    float *p;
    if ((unsigned)x >= (unsigned)v->w || (unsigned)y >= (unsigned)v->h || cov <= 0.0f) return;
    p = v->acc + ((size_t)y * v->w + x) * 3;
    p[0] += col[0] * cov; p[1] += col[1] * cov; p[2] += col[2] * cov;
    v->tile_nz[(size_t)(y >> 2) * v->gw + (x >> 2)] = 1;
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
                float cov = hw + 0.5f - d;
                if (cov > 0.0f) plot(v, i, j, cov > 1.0f ? 1.0f : cov, col);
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
        float xmin = x0 < x1 ? x0 : x1, xmax = x0 > x1 ? x0 : x1;
        int xa = (int)floorf(xmin), xb = (int)floorf(xmax);
        int rr = (int)(hw + 1.5f + fabsf(m) * 0.5f);
        float inv_dx = 1.0f / dx;
        for (a = xa; a <= xb; a++) {
            float xc = (float)a + 0.5f, yl, t;
            if (xc < xmin - 0.5f || xc > xmax + 0.5f) continue;
            t = (xc - x0) * inv_dx;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            yl = y0 + t * dy;
            {
                int b0 = (int)floorf(yl) - rr, b1 = b0 + 2 * rr;
                for (b = b0; b <= b1; b++) {
                    float d = fabsf((float)b + 0.5f - yl) * k;
                    float cov = hw + 0.5f - d;
                    if (cov > 0.0f) plot(v, a, b, (cov > 1.0f ? 1.0f : cov) * k, col);
                }
            }
        }
    } else {                                        /* y major */
        float m = dx / dy, k = 1.0f / sqrtf(1.0f + m * m);
        float ymin = y0 < y1 ? y0 : y1, ymax = y0 > y1 ? y0 : y1;
        int ya = (int)floorf(ymin), yb = (int)floorf(ymax);
        int rr = (int)(hw + 1.5f + fabsf(m) * 0.5f);
        float inv_dy = 1.0f / dy;
        for (b = ya; b <= yb; b++) {
            float yc = (float)b + 0.5f, xl, t;
            if (yc < ymin - 0.5f || yc > ymax + 0.5f) continue;
            t = (yc - y0) * inv_dy;
            if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;
            xl = x0 + t * dx;
            {
                int a0 = (int)floorf(xl) - rr, a1 = a0 + 2 * rr;
                for (a = a0; a <= a1; a++) {
                    float d = fabsf((float)a + 0.5f - xl) * k;
                    float cov = hw + 0.5f - d;
                    if (cov > 0.0f) plot(v, a, b, (cov > 1.0f ? 1.0f : cov) * k, col);
                }
            }
        }
    }
}

static void blur_horiz(const float *src, float *dst, int w, int h) {
    int y, x;
    const float inv16 = 1.0f / 16.0f;
    for (y = 0; y < h; y++) {
        const float *srow = src + (size_t)y * w * 3;
        float *drow = dst + (size_t)y * w * 3;
        int any = 0;
        for (x = 0; x < w * 3; x++) if (srow[x] != 0.0f) { any = 1; break; }
        if (!any) { memset(drow, 0, (size_t)w * 3 * sizeof(float)); continue; }
        for (x = 0; x < w; x++) {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            int k0 = x < 3 ? -x : -3;
            int k1 = x + 3 >= w ? (w - 1 - x) : 3;
            int k;
            for (k = k0; k <= k1; k++) {
                float wt = (float)(4 - (k < 0 ? -k : k));
                const float *p = srow + (size_t)(x + k) * 3;
                r += p[0] * wt; g += p[1] * wt; b += p[2] * wt;
            }
            drow[x * 3 + 0] = r * inv16;
            drow[x * 3 + 1] = g * inv16;
            drow[x * 3 + 2] = b * inv16;
        }
    }
}

static void blur_vert(const float *src, float *dst, int w, int h) {
    int y, x;
    const float inv16 = 1.0f / 16.0f;
    size_t stride = (size_t)w * 3;
    for (y = 0; y < h; y++) {
        float *drow = dst + (size_t)y * stride;
        int k0 = y < 3 ? -y : -3;
        int k1 = y + 3 >= h ? (h - 1 - y) : 3;
        memset(drow, 0, stride * sizeof(float));
        for (int k = k0; k <= k1; k++) {
            float wt = (float)(4 - (k < 0 ? -k : k)) * inv16;
            const float *srow = src + (size_t)(y + k) * stride;
            for (x = 0; x < (int)stride; x++) drow[x] += srow[x] * wt;
        }
    }
}

static inline uint8_t gamma_u8(float val) {
    if (val <= 0.0f) return 0;
    if (val >= 1.0f) return 255;
    return g_gamma_lut[(int)(val * (float)GAMMA_LUT_SIZE + 0.5f)];
}

void vec_render(vec_view *v, const vg_list *list, uint32_t *out) {
    int x, y, k, bx, by;
    float sx = (float)v->w / (float)v->ww / 65536.0f, sy = (float)v->h / (float)v->wh / 65536.0f;
    float px = 0.0f, py = 0.0f;
    float persist = v->persist;
    float *acc = v->acc;
    int w = v->w, h = v->h, gw = v->gw, gh = v->gh;
    float glow_scale = v->glowk * 3.0f;

    /* 1. Persistence decay: only touch active 4x4 tiles */
    for (by = 0; by < gh; by++) {
        for (bx = 0; bx < gw; bx++) {
            size_t ti = (size_t)by * gw + bx;
            if (!v->tile_nz[ti]) continue;
            int y0 = by * 4, y1 = y0 + 4 < h ? y0 + 4 : h;
            int x0 = bx * 4, x1 = x0 + 4 < w ? x0 + 4 : w;
            int any = 0;
            for (y = y0; y < y1; y++) {
                float *p = acc + ((size_t)y * w + x0) * 3;
                int cnt = (x1 - x0) * 3;
                for (x = 0; x < cnt; x++) {
                    float a = p[x] * persist;
                    if (a < 1e-4f) p[x] = 0.0f;
                    else { p[x] = a; any = 1; }
                }
            }
            if (!any) v->tile_nz[ti] = 0;
        }
    }

    /* 2. Rasterize vector segments */
    for (k = 0; k < list->n; k++) {
        const vg_point *p = &list->p[k];
        float cx = (float)p->x * sx, cy = (float)p->y * sy;
        if (k == 0) { px = cx; py = cy; }
        if (p->inten > 0) {
            float b = ((float)p->inten / 255.0f) * (1.0f - persist) * v->gain;
            float col[3];
            col[0] = (float)((p->rgb >> 16) & 255) * (1.0f / 255.0f) * b;
            col[1] = (float)((p->rgb >> 8) & 255) * (1.0f / 255.0f) * b;
            col[2] = (float)(p->rgb & 255) * (1.0f / 255.0f) * b;
            draw_seg(v, px, py, cx, cy, col);
        }
        px = cx; py = cy;
    }

    /* 3. Quarter-size box downsample: only active 4x4 tiles */
    memset(v->glow, 0, (size_t)gw * gh * 3 * sizeof(float));
    for (by = 0; by < gh; by++) {
        for (bx = 0; bx < gw; bx++) {
            size_t ti = (size_t)by * gw + bx;
            if (!v->tile_nz[ti]) continue;
            int y0 = by * 4, y1 = y0 + 4 < h ? y0 + 4 : h;
            int x0 = bx * 4, x1 = x0 + 4 < w ? x0 + 4 : w;
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            for (y = y0; y < y1; y++) {
                const float *p = acc + ((size_t)y * w + x0) * 3;
                for (x = x0; x < x1; x++, p += 3) { sr += p[0]; sg += p[1]; sb += p[2]; }
            }
            v->glow[ti * 3 + 0] = sr * (1.0f / 16.0f);
            v->glow[ti * 3 + 1] = sg * (1.0f / 16.0f);
            v->glow[ti * 3 + 2] = sb * (1.0f / 16.0f);
        }
    }

    /* 4. Separable blur on quarter-size glow buffer */
    blur_horiz(v->glow, v->tmp, gw, gh);
    blur_vert(v->tmp, v->glow, gw, gh);
    blur_horiz(v->glow, v->tmp, gw, gh);
    blur_vert(v->tmp, v->glow, gw, gh);

    /* Mark non-zero glow cells (with 1-cell margin for bilinear upsample) */
    for (by = 0; by < gh; by++) {
        const float *gr = v->glow + (size_t)by * gw * 3;
        uint8_t *gn = v->glow_nz + (size_t)by * gw;
        for (bx = 0; bx < gw; bx++) {
            const float *p = gr + bx * 3;
            gn[bx] = (p[0] > 1e-4f || p[1] > 1e-4f || p[2] > 1e-4f) ? 1 : 0;
        }
    }

    /* 5. Composite active/glowing 4x4 tiles, fast-fill black tiles */
    for (by = 0; by < gh; by++) {
        int y0 = by * 4, y1 = y0 + 4 < h ? y0 + 4 : h;
        int gy_lo = by > 0 ? by - 1 : 0, gy_hi = by + 1 < gh ? by + 1 : gh - 1;
        for (bx = 0; bx < gw; bx++) {
            int x0 = bx * 4, x1 = x0 + 4 < w ? x0 + 4 : w;
            size_t ti = (size_t)by * gw + bx;
            int active = v->tile_nz[ti];
            if (!active) {
                int gx_lo = bx > 0 ? bx - 1 : 0, gx_hi = bx + 1 < gw ? bx + 1 : gw - 1;
                for (int gy = gy_lo; gy <= gy_hi && !active; gy++) {
                    const uint8_t *gn = v->glow_nz + (size_t)gy * gw;
                    for (int gx = gx_lo; gx <= gx_hi; gx++) { if (gn[gx]) { active = 1; break; } }
                }
            }
            if (!active) {
                for (y = y0; y < y1; y++) {
                    uint32_t *orow = out + (size_t)y * w + x0;
                    for (x = x0; x < x1; x++) orow[x - x0] = 0xff000000u;
                }
                continue;
            }
            for (y = y0; y < y1; y++) {
                int gy = (y - 2) >> 2;
                float ty = ((float)y + 0.5f) * 0.25f - 0.5f - (float)gy;
                float ity = 1.0f - ty;
                int gy0 = gy < 0 ? 0 : gy;
                int gy1 = gy + 1 >= gh ? gh - 1 : gy + 1;
                const float *gr0 = v->glow + (size_t)gy0 * gw * 3;
                const float *gr1 = v->glow + (size_t)gy1 * gw * 3;
                const float *arow = acc + (size_t)y * w * 3;
                uint32_t *orow = out + (size_t)y * w;
                for (x = x0; x < x1; x++) {
                    int gx = (x - 2) >> 2;
                    float tx = ((float)x + 0.5f) * 0.25f - 0.5f - (float)gx;
                    float itx = 1.0f - tx;
                    int gx0 = gx < 0 ? 0 : gx;
                    int gx1 = gx + 1 >= gw ? gw - 1 : gx + 1;
                    const float *p00 = gr0 + gx0 * 3, *p10 = gr0 + gx1 * 3;
                    const float *p01 = gr1 + gx0 * 3, *p11 = gr1 + gx1 * 3;
                    const float *a = arow + x * 3;
                    float w00 = itx * ity, w10 = tx * ity, w01 = itx * ty, w11 = tx * ty;
                    float r = a[0] + (p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) * glow_scale;
                    float g = a[1] + (p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) * glow_scale;
                    float b = a[2] + (p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) * glow_scale;
                    orow[x] = 0xff000000u | ((uint32_t)gamma_u8(r) << 16) | ((uint32_t)gamma_u8(g) << 8) | (uint32_t)gamma_u8(b);
                }
            }
        }
    }
}

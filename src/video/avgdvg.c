/* Atari DVG / AVG vector generators (Phase 13). See include/arcadeport/avgdvg.h. */
#include "arcadeport/avgdvg.h"

#include <stdlib.h>
#include <string.h>

struct vgen {
    int type;
    uint32_t membase;
    int width, height;
    uint8_t prom[256];
    vg_read_fn rd;
    void *ctx;
    uint8_t colorram[16];
    /* state */
    int pc, sp, dvx, dvy, data;
    int stack[4];
    int state_latch, op, halt, sync_halt;
    int scale, intensity, xpos, ypos;
    int dvy12, timer, int_latch, bin_scale, color;
    int xcenter, ycenter;
    int flip_x, flip_y;
    /* timing */
    uint64_t time;           /* master clock time of the next state */
    uint64_t halt_vis;       /* time at which the halt flag becomes visible (0 = none) */
    int halt_pending;
    vg_list *buf, *disp;
    unsigned long frames;
};

static inline int OP0(const vgen_t *v) { return v->op & 1; }
static inline int OP1(const vgen_t *v) { return (v->op >> 1) & 1; }
static inline int OP2(const vgen_t *v) { return (v->op >> 2) & 1; }
static inline int OP3(const vgen_t *v) { return (v->op >> 3) & 1; }

vgen_t *vg_create(int type, uint32_t membase, int width, int height, const uint8_t *prom, vg_read_fn rd, void *ctx) {
    vgen_t *v = (vgen_t *)calloc(1, sizeof *v);
    if (!v) return NULL;
    v->buf = (vg_list *)calloc(1, sizeof(vg_list));
    v->disp = (vg_list *)calloc(1, sizeof(vg_list));
    if (!v->buf || !v->disp) { vg_destroy(v); return NULL; }
    v->type = type; v->membase = membase; v->width = width; v->height = height;
    memcpy(v->prom, prom, 256);
    v->rd = rd; v->ctx = ctx;
    if (type == VG_DVG) { v->xcenter = 512; v->ycenter = 512; }
    else { v->xcenter = (width / 2) << 16; v->ycenter = (height / 2) << 16; }
    vg_reset_cold(v);
    return v;
}
void vg_destroy(vgen_t *v) {
    if (!v) return;
    free(v->buf); free(v->disp); free(v);
}

void vg_reset_cold(vgen_t *v) {
    v->pc = v->sp = v->dvx = v->dvy = v->data = 0;
    memset(v->stack, 0, sizeof v->stack);
    v->state_latch = v->op = 0;
    v->scale = v->intensity = v->xpos = v->ypos = 0;
    v->dvy12 = v->timer = v->int_latch = v->bin_scale = v->color = 0;
    v->time = 0; v->halt_vis = 0; v->halt_pending = 0;
    v->buf->n = 0; v->disp->n = 0;
    v->halt = v->sync_halt = 1;
}

void vg_set_flip(vgen_t *v, int fx, int fy) { v->flip_x = fx != 0; v->flip_y = fy != 0; }
void vg_set_colorram(vgen_t *v, const uint8_t *r) { memcpy(v->colorram, r, 16); }
const vg_list *vg_display(const vgen_t *v) { return v->disp; }
unsigned long vg_frames(const vgen_t *v) { return v->frames; }
int vg_pending(const vgen_t *v) { return v->buf->n; }

static void flip(const vgen_t *v, int *x, int *y) {
    if (v->flip_x) *x += (v->xcenter - *x) << 1;
    if (v->flip_y) *y += (v->ycenter - *y) << 1;
}

static void add_point(vgen_t *v, int x, int y, uint32_t rgb, int inten) {
    vg_point *p;
    if (v->buf->n >= VG_MAXPTS) return;
    p = &v->buf->p[v->buf->n++];
    p->x = x; p->y = y; p->rgb = rgb; p->inten = (uint8_t)(inten < 0 ? 0 : inten > 255 ? 255 : inten);
}

static void flush(vgen_t *v) {
    int i;
    for (i = 0; i < v->buf->n && v->disp->n < VG_MAXPTS; i++) v->disp->p[v->disp->n++] = v->buf->p[i];
    v->buf->n = 0;
}
static void clear_list(vgen_t *v) { v->disp->n = 0; v->frames++; }

static uint32_t rgb111(int c) { return ((c & 4) ? 0xff0000u : 0) | ((c & 2) ? 0x00ff00u : 0) | ((c & 1) ? 0x0000ffu : 0); }
static int pal4(int x) { return (x & 15) * 17; }

/* ------------------------------------------------------------ DVG */

static void dvg_draw_to(vgen_t *v, int x, int y, int inten) {
    flip(v, &x, &y);
    if (!((x | y) & 0x400))
        add_point(v, (v->width / 2 + x - 512) * 65536, (v->height / 2 + 512 - y) * 65536, 0xffffffu, pal4(inten));
}

static int dvg_gostrobe(vgen_t *v) {
    int scale, fin, dx, dy, mx, my, cycles, c = 0;
    if (v->op == 0xf) {
        scale = (v->scale + (((v->dvy & 0x800) >> 11) | (((v->dvx & 0x800) ^ 0x800) >> 10) | ((v->dvx & 0x800) >> 9))) & 0xf;
        v->dvy &= 0xf00; v->dvx &= 0xf00;
    } else scale = (v->scale + v->op) & 0xf;
    fin = 0xfff - (((2 << scale) & 0x7ff) ^ 0xfff);
    dx = (v->dvx & 0x400) ? -1 : 1;
    dy = (v->dvy & 0x400) ? -1 : 1;
    mx = (v->dvx << 2) & 0xfff;
    my = (v->dvy << 2) & 0xfff;
    cycles = 8 * fin;
    while (fin--) {
        /* two cascaded 7497 bit-rate multipliers per axis */
        int countx = 0, county = 0, bit;
        for (bit = 0; bit < 12; bit++) {
            if ((c & ((1 << (bit + 1)) - 1)) == ((1 << bit) - 1)) {
                if (mx & (1 << (11 - bit))) countx = 1;
                if (my & (1 << (11 - bit))) county = 1;
            }
        }
        c = (c + 1) & 0xfff;
        if (countx) {
            if (!(v->ypos & 0x400) && ((v->xpos ^ (v->xpos + dx)) & 0x400)) {
                if ((v->xpos + dx) & 0x400) dvg_draw_to(v, v->xpos, v->ypos, v->intensity);
                else dvg_draw_to(v, (v->xpos + dx) & 0xfff, v->ypos, 0);
            }
            v->xpos = (v->xpos + dx) & 0xfff;
        }
        if (county) {
            if (!(v->xpos & 0x400) && ((v->ypos ^ (v->ypos + dy)) & 0x400)) {
                if ((v->ypos + dy) & 0x400) dvg_draw_to(v, v->xpos, v->ypos, v->intensity);
                else dvg_draw_to(v, v->xpos, (v->ypos + dy) & 0xfff, 0);
            }
            v->ypos = (v->ypos + dy) & 0xfff;
        }
    }
    dvg_draw_to(v, v->xpos, v->ypos, v->intensity);
    return cycles;
}

static int dvg_handler(vgen_t *v, int st) {
    switch (st) {
    case 0: if (!OP0(v)) { v->sp = (v->sp + 1) & 0xf; v->stack[v->sp & 3] = v->pc; } return 0;
    case 1: if (OP0(v)) { v->pc = v->stack[v->sp & 3]; v->sp = (v->sp - 1) & 0xf; } else v->pc = v->dvy; return 0;
    case 2: return dvg_gostrobe(v);
    case 3:
        v->halt = OP0(v);
        if (!OP0(v)) { v->xpos = v->dvx & 0xfff; v->ypos = v->dvy & 0xfff; dvg_draw_to(v, v->xpos, v->ypos, 0); }
        return 0;
    case 7: v->dvx = (v->dvx & 0xff) | ((v->data & 0xf) << 8); v->intensity = v->data >> 4; return 0;
    case 6:
        v->dvx &= 0xf00;
        if (v->op != 0xf) v->dvx = (v->dvx & 0xf00) | v->data;
        if (OP1(v) && OP3(v)) v->scale = v->intensity;
        v->pc++;
        return 0;
    case 5:
        v->dvy = (v->dvy & 0xff) | ((v->data & 0xf) << 8);
        v->op = v->data >> 4;
        if (v->op == 0xf) { v->dvx &= 0xf00; v->dvy &= 0xf00; }
        return 0;
    default: /* 4 */
        v->dvy &= 0xf00;
        if (v->op == 0xf) dvg_handler(v, 7);
        else v->dvy = (v->dvy & 0xf00) | v->data;
        v->pc++;
        return 0;
    }
}

/* ------------------------------------------------------------ AVG */

static int avg_strobe3_common(vgen_t *v) {
    int cycles = 0;
    v->halt = OP0(v);
    if (!OP0(v) && !OP2(v)) {
        if (OP1(v)) cycles = 0x100 - (v->timer & 0xff);
        else cycles = 0x8000 - v->timer;
        v->timer = 0;
        v->xpos += ((((v->dvx >> 3) ^ 0x200) - 0x200) * cycles * (v->scale ^ 0xff)) >> 4;
        v->ypos -= ((((v->dvy >> 3) ^ 0x200) - 0x200) * cycles * (v->scale ^ 0xff)) >> 4;
    }
    if (OP2(v)) {
        cycles = 0x8000 - v->timer;
        v->timer = 0;
        v->xpos = v->xcenter; v->ypos = v->ycenter;
        add_point(v, v->xpos, v->ypos, 0, 0);
    }
    return cycles;
}

static int avg_strobe2_common(vgen_t *v) {
    if (OP2(v)) {
        if (OP0(v)) {
            v->pc = v->dvy << 1;
            if (v->dvy == 0) { clear_list(v); flush(v); }
        } else v->pc = v->stack[v->sp & 3];
    } else if (v->dvy12) {
        v->scale = v->dvy & 0xff;
        v->bin_scale = (v->dvy >> 8) & 7;
    }
    return 0;
}

static void shift_timer(vgen_t *v) {
    v->timer >>= 1;
    v->timer |= 0x4000 | (OP1(v) << 7);
}

static int avg_handler(vgen_t *v, int st) {
    int cycles, i;
    switch (st) {
    case 0: v->dvy = (v->dvy & 0x1f00) | v->data; v->pc++; return 0;
    case 1:
        v->dvy12 = (v->data >> 4) & 1;
        v->op = v->data >> 5;
        v->int_latch = 0;
        v->dvy = (v->dvy12 << 12) | ((v->data & 0xf) << 8);
        v->dvx = 0;
        v->pc++;
        return 0;
    case 2: v->dvx = (v->dvx & 0x1f00) | v->data; v->pc++; return 0;
    case 3:
        v->int_latch = v->data >> 4;
        v->dvx = ((v->int_latch & 1) << 12) | ((v->data & 0xf) << 8) | (v->dvx & 0xff);
        v->pc++;
        return 0;
    case 4:
        if (OP0(v)) v->stack[v->sp & 3] = v->pc;
        else {
            i = 0;
            while ((((v->dvy ^ (v->dvy << 1)) & 0x1000) == 0) && (((v->dvx ^ (v->dvx << 1)) & 0x1000) == 0) && (i++ < 16)) {
                v->dvy = (v->dvy & 0x1000) | ((v->dvy << 1) & 0x1fff);
                v->dvx = (v->dvx & 0x1000) | ((v->dvx << 1) & 0x1fff);
                shift_timer(v);
            }
            if (OP1(v)) v->timer &= 0xff;
        }
        return 0;
    case 5:
        if (!OP2(v)) {
            for (i = v->bin_scale; i > 0; i--) shift_timer(v);
            if (OP1(v)) v->timer &= 0xff;
        }
        if (OP2(v)) {
            if (OP1(v)) v->sp = (v->sp - 1) & 0xf; else v->sp = (v->sp + 1) & 0xf;
        }
        return 0;
    case 6:
        if (!OP2(v) && !v->dvy12) {
            if (v->type == VG_AVG_TEMPEST) {
                if (v->dvy & 0x800) v->color = v->dvy & 0xf; else v->intensity = (v->dvy >> 4) & 0xf;
            } else { v->intensity = v->dvy & 0xff; v->color = (v->dvy >> 8) & 0xf; }
        }
        return avg_strobe2_common(v);
    default: /* 7 */
        cycles = avg_strobe3_common(v);
        if (!OP0(v) && !OP2(v)) {
            if (v->type == VG_AVG_TEMPEST) {
                int d = v->colorram[v->color & 15], x = v->xpos, y = v->ypos, inten;
                int b3 = (~d >> 3) & 1, b2 = (~d >> 2) & 1, b1 = (~d >> 1) & 1, b0 = (~d) & 1;
                int r = b1 * 0xf3 + b0 * 0x0c, g = b3 * 0xf3, b = b2 * 0xf3;
                flip(v, &x, &y);
                inten = pal4(((v->int_latch >> 1) == 1) ? v->intensity : (v->int_latch & 0xe));
                add_point(v, y - v->ycenter + v->xcenter, x - v->xcenter + v->ycenter,
                          ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b, inten);
            } else {
                /* Star Wars intensity DAC: 12k / 24k / 47k current summing network */
                static const double full = 1.0 + 0.5 + 12000.0 / 47000.0;
                double dac = ((v->int_latch >> 3) & 1) * 1.0 + ((v->int_latch >> 2) & 1) * 0.5 + ((v->int_latch >> 1) & 1) * (12000.0 / 47000.0);
                int inten = (int)(dac / full * v->intensity + 0.5);
                add_point(v, v->xpos, v->ypos, rgb111(v->color & 7), inten);
            }
        }
        return cycles;
    }
}

/* ------------------------------------------------------------ state machine */

static int state_addr(const vgen_t *v) {
    if (v->type == VG_DVG) {
        int a = ((((v->state_latch >> 4) ^ 1) & 1) << 7) | (v->state_latch & 0xf);
        if (OP3(v)) a |= (v->op & 7) << 4;
        return a;
    }
    return (((v->state_latch >> 4) ^ 1) << 7) | (v->op << 4) | (v->state_latch & 0xf);
}

static void update_databus(vgen_t *v) {
    if (v->type == VG_DVG) v->data = v->rd(v->ctx, v->membase + (uint32_t)(v->pc << 1) + (uint32_t)(v->state_latch & 1));
    else if (v->type == VG_AVG_TEMPEST) v->data = v->rd(v->ctx, v->membase + (uint32_t)((v->pc ^ 1) & 0xffff));
    else v->data = v->rd(v->ctx, v->membase + (uint32_t)(v->pc & 0xffff));
}

void vg_run(vgen_t *v, uint64_t now) {
    while (v->time <= now) {
        int cycles = 0;
        v->state_latch = (v->state_latch & 0x10) | (v->prom[state_addr(v) & 0xff] & 0xf);
        if (v->state_latch & 8) {
            update_databus(v);
            cycles = (v->type == VG_DVG) ? dvg_handler(v, v->state_latch & 7) : avg_handler(v, v->state_latch & 7);
        }
        if (v->halt && !(v->state_latch & 0x10) && !v->halt_pending) { v->halt_pending = 1; v->halt_vis = v->time + (uint64_t)cycles; }
        v->state_latch = (v->halt << 4) | (v->state_latch & 0xf);
        v->time += (uint64_t)(cycles + 8);
    }
}

int vg_halted(vgen_t *v, uint64_t now) {
    if (v->halt_pending && now >= v->halt_vis) { v->sync_halt = 1; v->halt_pending = 0; }
    return v->sync_halt;
}

void vg_go_w(vgen_t *v) {
    if (v->type == VG_DVG) { v->dvy = 0; v->op = 0; }
    else { v->pc = 0; v->sp = 0; }
    if (v->sync_halt && v->buf->n > 10) clear_list(v);
    flush(v);
    v->halt = 0; v->sync_halt = 0; v->halt_pending = 0;
}

void vg_reset_w(vgen_t *v) {
    if (v->type == VG_DVG) { v->state_latch = 0; v->dvy = 0; v->op = 0; }
    else { v->state_latch = 0; v->bin_scale = 0; v->scale = 0; v->color = 0; }
    v->halt = 1; v->sync_halt = 1; v->halt_pending = 0;
}

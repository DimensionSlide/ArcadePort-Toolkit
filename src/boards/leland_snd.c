#include "arcadeport/boards/leland_snd.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Average 80186 clocks charged per instruction. The real chip averages
   somewhere around 8-12; a little fast is safer, since the program polls
   the DAC ready lines and a slow CPU would miss samples. */
#define CPI 7

/* DMA control bits */
#define D_DST_MEM 0x8000
#define D_DST_DEC 0x4000
#define D_DST_INC 0x2000
#define D_SRC_MEM 0x1000
#define D_SRC_DEC 0x0800
#define D_SRC_INC 0x0400
#define D_TC 0x0200
#define D_INT 0x0100
#define D_SYNC 0x00c0
#define D_TDRQ 0x0010
#define D_CHG 0x0004
#define D_ST 0x0002
#define D_WORD 0x0001

static void update_int(lsnd *s);
static void timer_elapsed(lsnd *s, int which);

/* ---------------------------------------------------------------- DACs */

static void clock_line(lsnd *s, int which, int state) {
    if (state) s->clock_active = (uint8_t)(s->clock_active | (1u << which));
    else s->clock_active = (uint8_t)(s->clock_active & ~(1u << which));
}

static void dac_w(lsnd *s, unsigned offset, uint16_t data, int mask) {
    int d = (int)(offset & 7);
    if (mask & 1) {
        if ((offset & 0x60) == 0x40) s->dma[0].drq = 0;
        else if ((offset & 0x60) == 0x60) s->dma[1].drq = 0;
        if (d < 6) s->dac[d] = (uint8_t)data;
        clock_line(s, d, 0);
        s->level_dirty = 1;
    }
    if ((mask & 2) && d < 6) {
        s->dacvol[d] = (uint8_t)(data >> 8);
        s->level_dirty = 1;
    }
}

static double mix_level(lsnd *s) {
    double v = 0.0;
    int i;
    for (i = 0; i < 6; i++) {
        /* 8-bit DAC whose reference swings +-volume. */
        double vol = s->dacvol[i] / 255.0;
        v += 0.2 * vol * ((s->dac[i] - 127.5) / 127.5);
    }
    v += ((int)(s->dac9 & 0x3ff) - 511.5) / 1023.0;
    return v;
}

/* ---------------------------------------------------------------- PITs */

static void pit_out(lsnd *s, int chip, int ch, int level) {
    lsnd_pit *p = &s->pit[chip][ch];
    if (p->out == level) return;
    p->out = (uint8_t)level;
    if (chip == 0) {
        if (ch < 2) s->dma[ch].drq = level;
        else clock_line(s, 2, level);
    } else {
        clock_line(s, 3 + ch, level);
    }
}

static uint32_t pit_value(const lsnd_pit *p) {
    switch (p->mode) {
    case 2: return p->out ? p->left + 1 : 1;
    case 3: return p->left * 2;
    default: return p->left;
    }
}

static void pit_load(lsnd *s, int chip, int ch, uint32_t n) {
    lsnd_pit *p = &s->pit[chip][ch];
    if (n == 0) n = 0x10000;
    if (p->armed && (p->mode == 2 || p->mode == 3)) {
        p->next = n;
        p->pending = 1;
        return;
    }
    p->reload = n;
    p->armed = 1;
    p->pending = 0;
    switch (p->mode) {
    case 2:
        p->left = n > 1 ? n - 1 : 1;
        pit_out(s, chip, ch, 1);
        break;
    case 3:
        p->left = (n + 1) / 2;
        pit_out(s, chip, ch, 1);
        break;
    default:
        p->left = n;
        if (p->mode == 0 || p->mode == 1) pit_out(s, chip, ch, 0);
        break;
    }
}

static void pit_w(lsnd *s, int chip, unsigned off, uint8_t data) {
    off &= 3;
    if (off == 3) {
        int sc = data >> 6;
        int rw = (data >> 4) & 3;
        int i;
        if (sc == 3) { /* read-back: latch the selected counts */
            if (!(data & 0x20))
                for (i = 0; i < 3; i++)
                    if (data & (2 << i)) {
                        lsnd_pit *p = &s->pit[chip][i];
                        if (!p->latched) { p->latch = (uint16_t)pit_value(p); p->latched = 1; p->rstate = 0; }
                    }
            return;
        }
        {
            lsnd_pit *p = &s->pit[chip][sc];
            if (rw == 0) {
                if (!p->latched) { p->latch = (uint16_t)pit_value(p); p->latched = 1; p->rstate = 0; }
                return;
            }
            p->rw = (uint8_t)rw;
            p->mode = (uint8_t)((data >> 1) & 7);
            if (p->mode > 5) p->mode = (uint8_t)(p->mode - 4);
            p->armed = 0;
            p->pending = 0;
            p->wstate = 0;
            p->rstate = 0;
            p->latched = 0;
            pit_out(s, chip, sc, p->mode == 0 ? 0 : 1);
        }
        return;
    }
    {
        lsnd_pit *p = &s->pit[chip][off];
        if (p->rw == 1) pit_load(s, chip, (int)off, data);
        else if (p->rw == 2) pit_load(s, chip, (int)off, (uint32_t)data << 8);
        else if (p->rw == 3) {
            if (!p->wstate) { p->wlo = data; p->wstate = 1; }
            else { p->wstate = 0; pit_load(s, chip, (int)off, p->wlo | ((uint32_t)data << 8)); }
        }
    }
}

static uint8_t pit_r(lsnd *s, int chip, unsigned off) {
    lsnd_pit *p;
    uint16_t v;
    uint8_t r;
    off &= 3;
    if (off == 3) return 0xff;
    p = &s->pit[chip][off];
    v = p->latched ? p->latch : (uint16_t)pit_value(p);
    if (p->rw == 1) r = (uint8_t)v;
    else if (p->rw == 2) r = (uint8_t)(v >> 8);
    else {
        r = p->rstate ? (uint8_t)(v >> 8) : (uint8_t)v;
        p->rstate ^= 1;
        if (p->rstate) return r; /* low byte read, high still to come */
    }
    p->latched = 0;
    return r;
}

static void pit_advance(lsnd *s, int chip, int ch, uint32_t t) {
    lsnd_pit *p = &s->pit[chip][ch];
    if (!p->armed) return;
    while (t) {
        if (p->left > t) { p->left -= t; return; }
        t -= p->left;
        switch (p->mode) {
        case 2:
            if (p->out) { pit_out(s, chip, ch, 0); p->left = 1; }
            else {
                if (p->pending) { p->reload = p->next; p->pending = 0; }
                pit_out(s, chip, ch, 1);
                p->left = p->reload > 1 ? p->reload - 1 : 1;
            }
            break;
        case 3:
            if (p->out) {
                pit_out(s, chip, ch, 0);
                p->left = p->reload / 2;
                if (!p->left) p->left = 1;
            } else {
                if (p->pending) { p->reload = p->next; p->pending = 0; }
                pit_out(s, chip, ch, 1);
                p->left = (p->reload + 1) / 2;
            }
            break;
        case 4: case 5:
            pit_out(s, chip, ch, 0);
            pit_out(s, chip, ch, 1);
            p->armed = 0;
            return;
        default:
            pit_out(s, chip, ch, 1);
            p->armed = 0;
            return;
        }
    }
}

/* ------------------------------------------------------------- memory */

static void periph_w(lsnd *s, unsigned offset, uint16_t data, int mask);
static uint16_t periph_r(lsnd *s, unsigned offset);

static int in_pcs(const lsnd *s, uint32_t a, int mem) {
    return s->pcs_mapped && s->pcs_mem == mem && a >= s->pcs_base && a < s->pcs_base + 0x300;
}

static int internal_mem(const lsnd *s, uint32_t a) {
    return (s->reloc & 0x1000) && (a >> 8) == (uint32_t)(s->reloc & 0xfff);
}
static uint16_t internal_r(lsnd *s, unsigned off);
static void internal_w(lsnd *s, unsigned off, uint16_t d);

static uint8_t mem_r(lsnd *s, uint32_t a) {
    a &= 0xfffff;
    if (internal_mem(s, a)) {
        uint16_t w = internal_r(s, (a >> 1) & 0x7f);
        return (a & 1) ? (uint8_t)(w >> 8) : (uint8_t)w;
    }
    if (in_pcs(s, a, 1)) {
        uint16_t w = periph_r(s, (a - s->pcs_base) >> 1);
        return (a & 1) ? (uint8_t)(w >> 8) : (uint8_t)w;
    }
    if (a < 0x20000) return s->ram[a & 0x3fff];
    return s->rom ? s->rom[a] : 0xff;
}

static void mem_w16(lsnd *s, uint32_t a, uint16_t v, int mask) {
    a &= 0xfffff;
    if (internal_mem(s, a)) {
        internal_w(s, (a >> 1) & 0x7f, v);
        return;
    }
    if (in_pcs(s, a & ~1u, 1)) {
        periph_w(s, ((a & ~1u) - s->pcs_base) >> 1, v, mask);
        return;
    }
    if (a < 0x20000) {
        if (mask & 1) s->ram[(a & ~1u) & 0x3fff] = (uint8_t)v;
        if (mask & 2) s->ram[(a | 1u) & 0x3fff] = (uint8_t)(v >> 8);
    }
}

static void cb_write(void *ctx, uint32_t a, uint8_t v) {
    lsnd *s = (lsnd *)ctx;
    if (a & 1) mem_w16(s, a, (uint16_t)(v << 8), 2);
    else mem_w16(s, a, v, 1);
}

static void cb_write16(void *ctx, uint32_t a, uint16_t v) {
    lsnd *s = (lsnd *)ctx;
    a &= 0xfffff;
    if (!(a & 1) && (in_pcs(s, a, 1) || internal_mem(s, a))) { mem_w16(s, a, v, 3); return; }
    cb_write(ctx, a, (uint8_t)v);
    cb_write(ctx, a + 1, (uint8_t)(v >> 8));
}

static uint8_t cb_read(void *ctx, uint32_t a) { return mem_r((lsnd *)ctx, a); }

/* ------------------------------------------------- 80186 control block */

static int internal_port(const lsnd *s, uint16_t port) {
    return !(s->reloc & 0x1000) && (port >> 8) == (s->reloc & 0xff);
}

static void timer_restart(lsnd *s, int w) {
    lsnd_timer *t = &s->timer[w];
    int n;
    if (w != 2 && (t->control & 0x800c) == 0x8008) return;
    n = (t->control & 0x1000) ? t->max_b : t->max_a;
    if (!(t->control & 4)) { t->active = 1; t->rem = 4 * (n ? n : 0x10000); }
}

static void timer_sync(lsnd *s, int w) {
    lsnd_timer *t = &s->timer[w];
    if ((t->control & 0x8000) && !(t->control & 0x0c) && t->active)
        t->count = (uint16_t)(((t->control & 0x1000) ? t->max_b : t->max_a) - t->rem / 4);
}

static void timer_inc(lsnd *s, int w) {
    lsnd_timer *t = &s->timer[w];
    t->count++;
    if (t->count == ((t->control & 0x1002) == 0x1002 ? t->max_b : t->max_a)) timer_elapsed(s, w);
}

static void dma_xfer(lsnd *s, int which);

static void timer_elapsed(lsnd *s, int w) {
    lsnd_timer *t = &s->timer[w];
    t->control |= 0x0020;
    if (t->control & 0x2000) {
        s->status |= (uint16_t)(1u << w);
        update_int(s);
    }
    if (w == 2) {
        int i;
        for (i = 0; i < 2; i++)
            if ((s->dma[i].control & (D_TDRQ | D_ST)) == (D_TDRQ | D_ST)) dma_xfer(s, i);
        if ((s->timer[0].control & 0x800c) == 0x8008) timer_inc(s, 0);
        if ((s->timer[1].control & 0x800c) == 0x8008) timer_inc(s, 1);
    } else if (w == 0) {
        /* TMR OUT 0 paces the 10-bit DAC */
        if (!(t->control & 2) || (t->control & 0x1000)) clock_line(s, 6, 1);
        else clock_line(s, 6, 0);
    }
    if ((t->control & 1) || ((t->control & 2) && !(t->control & 0x1000))) {
        if ((t->control & 2) && !(t->control & 0x1000)) t->control |= 0x1000;
        else t->control &= (uint16_t)~0x1000;
        timer_restart(s, w);
    } else {
        t->active = 0;
        t->control &= (uint16_t)~0x9000;
    }
    t->count = 0;
}

static void timer_update(lsnd *s, int w, int nc, int na, int nb, int nctl) {
    lsnd_timer *t = &s->timer[w];
    int upd = 0;
    if (nc != -1) {
        if (t->control & 0x8000) { timer_sync(s, w); upd = 1; }
        t->count = (uint16_t)nc;
    }
    if (na != -1 && na != t->max_a) {
        if (t->control & 0x8000) { timer_sync(s, w); upd = 1; }
        t->max_a = (uint16_t)na;
    }
    if (nb != -1 && nb != t->max_b) {
        if (t->control & 0x8000) { timer_sync(s, w); upd = 1; }
        t->max_b = (uint16_t)nb;
    }
    if (nctl != -1) {
        uint16_t keep = (w == 2) ? 0x1fde : 0x1fc0;
        uint16_t diff;
        nctl = (nctl & ~keep) | (t->control & keep);
        if (!(nctl & 0x4000)) nctl = (nctl & ~0x8000) | (t->control & 0x8000);
        nctl &= ~0x4000;
        diff = (uint16_t)(nctl ^ t->control);
        if (diff) {
            if ((diff & 0x8000) && !(nctl & 0x8000)) { timer_sync(s, w); upd = 1; }
            else if ((diff & 0x8000) && (nctl & 0x8000) && !(nctl & 0xc)) upd = 1;
            if (!(diff & 0x8000) && (diff & 0x2000)) { timer_sync(s, w); upd = 1; }
        }
        if (!(nctl & 2)) nctl &= ~0x1000;
        t->control = (uint16_t)nctl;
    }
    if (upd) {
        if ((t->control & 0x8004) == 0x8000 && (!(t->control & 0x10) || t->active)) {
            int d = ((t->control & 0x1000) ? t->max_b : t->max_a) - t->count;
            if (d <= 0) d += 0x10000;
            t->active = 1;
            t->rem = 4 * d;
        } else {
            t->active = 0;
        }
    }
}

static void update_int(lsnd *s) {
    int pr, i, vector = 0;
    for (pr = 0; pr <= s->prio_mask; pr++) {
        if ((s->ctl_timer & 0x0f) == pr) {
            if (s->in_service & 1) return;
            if (s->status & 7) {
                vector = (s->status & 1) ? 0x08 : (s->status & 2) ? 0x12 : 0x13;
                s->ack_mask = 1;
                goto gen;
            }
        }
        for (i = 0; i < 2; i++)
            if ((s->ctl_dma[i] & 0x0f) == pr) {
                if (s->in_service & (4 << i)) return;
                if (s->request & (4 << i)) {
                    vector = 0x0a + i;
                    s->ack_mask = (uint16_t)(4 << i);
                    goto gen;
                }
            }
        for (i = 0; i < 4; i++)
            if ((s->ctl_ext[i] & 0x0f) == pr) {
                if ((s->in_service & (0x10 << i)) && !(s->ctl_ext[i] & 0x40)) return;
                if (s->request & (0x10 << i)) {
                    vector = 0x0c + i;
                    s->ack_mask = (uint16_t)(0x10 << i);
                    goto gen;
                } else if ((s->in_service & (0x10 << i)) && (s->ctl_ext[i] & 0x40)) return;
            }
    }
    s->pending = 0;
    return;
gen:
    s->poll = (uint16_t)(0x8000 | vector);
    s->pending = 1;
}

static int int_ack(lsnd *s) {
    int vector;
    s->pending = 0;
    if (s->ack_mask & 0xf0) {
        int i;
        for (i = 0; i < 4; i++) if (s->ack_mask & (0x10 << i)) break;
        if (i < 4 && !(s->ctl_ext[i] & 0x10)) s->request &= (uint16_t)~s->ack_mask;
    } else {
        s->request &= (uint16_t)~s->ack_mask;
    }
    s->in_service |= s->ack_mask;
    if (s->ack_mask == 1) {
        switch (s->poll & 0x1f) {
        case 0x08: s->status &= (uint16_t)~1; break;
        case 0x12: s->status &= (uint16_t)~2; break;
        case 0x13: s->status &= (uint16_t)~4; break;
        }
    }
    vector = s->poll & 0x1f;
    s->ack_mask = 0;
    s->poll &= (uint16_t)~0x8000;
    return vector;
}

static void eoi(lsnd *s, uint16_t data) {
    if (!(data & 0x8000)) {
        switch (data & 0x1f) {
        case 0x08: case 0x12: case 0x13: s->in_service &= (uint16_t)~1; break;
        case 0x0a: s->in_service &= (uint16_t)~4; break;
        case 0x0b: s->in_service &= (uint16_t)~8; break;
        case 0x0c: s->in_service &= (uint16_t)~0x10; break;
        case 0x0d: s->in_service &= (uint16_t)~0x20; break;
        case 0x0e: s->in_service &= (uint16_t)~0x40; break;
        case 0x0f: s->in_service &= (uint16_t)~0x80; break;
        }
    } else {
        int pr, i, done = 0;
        for (pr = 0; pr <= 7 && !done; pr++) {
            if ((s->ctl_timer & 7) == pr && (s->in_service & 1)) { s->in_service &= (uint16_t)~1; done = 1; }
            for (i = 0; i < 2 && !done; i++)
                if ((s->ctl_dma[i] & 7) == pr && (s->in_service & (4 << i))) { s->in_service &= (uint16_t)~(4 << i); done = 1; }
            for (i = 0; i < 4 && !done; i++)
                if ((s->ctl_ext[i] & 7) == pr && (s->in_service & (0x10 << i))) { s->in_service &= (uint16_t)~(0x10 << i); done = 1; }
        }
    }
    update_int(s);
}

static void ext_int(lsnd *s, int n, int state) {
    if (!(s->ext_state & (1 << n)) == !state) return;
    if (!state) {
        s->request &= (uint16_t)~(0x10 << n);
        s->ack_mask &= (uint16_t)~(0x10 << n);
        s->ext_state &= ~(1 << n);
    } else {
        s->request |= (uint16_t)(0x10 << n);
        s->ext_state |= 1 << n;
    }
    update_int(s);
}

static void chip_select(lsnd *s) {
    s->pcs_base = (uint32_t)(s->mem_periph & 0xffc0) << 4;
    s->pcs_mem = (s->mem_msize & 0x0040) ? 1 : 0;
    if (!s->pcs_mem) s->pcs_base &= 0xffff;
}

static uint16_t internal_r(lsnd *s, unsigned off) {
    int w;
    uint16_t t;
    switch (off) {
    case 0x10: return s->vec;
    case 0x12:
        if (s->poll & 0x8000) { uint16_t p = s->poll; int_ack(s); return p; }
        return s->poll;
    case 0x13: return s->poll;
    case 0x14:
        t = (uint16_t)(((s->ctl_timer >> 3) & 1) | ((s->ctl_dma[0] >> 1) & 4) | (s->ctl_dma[1] & 8) |
                       ((s->ctl_ext[0] << 1) & 0x10) | ((s->ctl_ext[1] << 2) & 0x20) |
                       ((s->ctl_ext[2] << 3) & 0x40) | ((s->ctl_ext[3] << 4) & 0x80));
        return t;
    case 0x15: return s->prio_mask;
    case 0x16: return s->in_service;
    case 0x17: return (uint16_t)((s->request & ~1) | ((s->status & 7) ? 1 : 0));
    case 0x18: return s->status;
    case 0x19: return s->ctl_timer;
    case 0x1a: return s->ctl_dma[0];
    case 0x1b: return s->ctl_dma[1];
    case 0x1c: case 0x1d: case 0x1e: case 0x1f: return s->ctl_ext[off - 0x1c];
    case 0x28: case 0x2c: case 0x30:
        w = (int)(off - 0x28) / 4; timer_sync(s, w); return s->timer[w].count;
    case 0x29: case 0x2d: case 0x31: return s->timer[(off - 0x29) / 4].max_a;
    case 0x2a: case 0x2e: return s->timer[(off - 0x2a) / 4].max_b;
    case 0x2b: case 0x2f: case 0x33: return s->timer[(off - 0x2b) / 4].control;
    case 0x50: return s->mem_upper;
    case 0x51: return s->mem_lower;
    case 0x52: return s->mem_periph;
    case 0x53: return s->mem_middle;
    case 0x54: return s->mem_msize;
    case 0x60: case 0x68: return (uint16_t)s->dma[(off - 0x60) / 8].src;
    case 0x61: case 0x69: return (uint16_t)(s->dma[(off - 0x61) / 8].src >> 16);
    case 0x62: case 0x6a: return (uint16_t)s->dma[(off - 0x62) / 8].dst;
    case 0x63: case 0x6b: return (uint16_t)(s->dma[(off - 0x63) / 8].dst >> 16);
    case 0x64: case 0x6c: return s->dma[(off - 0x64) / 8].count;
    case 0x65: case 0x6d: return s->dma[(off - 0x65) / 8].control;
    case 0x7f: return s->reloc;
    }
    return 0;
}

static void internal_w(lsnd *s, unsigned off, uint16_t d) {
    int w;
    switch (off) {
    case 0x10: s->vec = (uint16_t)(d & 0xf8); break;
    case 0x11: eoi(s, d); break;
    case 0x14:
        s->ctl_timer = (uint16_t)((s->ctl_timer & ~8) | ((d << 3) & 8));
        s->ctl_dma[0] = (uint16_t)((s->ctl_dma[0] & ~8) | ((d << 1) & 8));
        s->ctl_dma[1] = (uint16_t)((s->ctl_dma[1] & ~8) | (d & 8));
        s->ctl_ext[0] = (uint16_t)((s->ctl_ext[0] & ~8) | ((d >> 1) & 8));
        s->ctl_ext[1] = (uint16_t)((s->ctl_ext[1] & ~8) | ((d >> 2) & 8));
        s->ctl_ext[2] = (uint16_t)((s->ctl_ext[2] & ~8) | ((d >> 3) & 8));
        s->ctl_ext[3] = (uint16_t)((s->ctl_ext[3] & ~8) | ((d >> 4) & 8));
        update_int(s);
        break;
    case 0x15: s->prio_mask = (uint16_t)(d & 7); update_int(s); break;
    case 0x16: s->in_service = (uint16_t)(d & 0xff); update_int(s); break;
    case 0x17: s->request = (uint16_t)((s->request & ~0x0c) | (d & 0x0c)); update_int(s); break;
    case 0x18: s->status = (uint16_t)((s->status & ~0x8007) | (d & 0x8007)); update_int(s); break;
    case 0x19: s->ctl_timer = (uint16_t)(d & 0x0f); update_int(s); break;
    case 0x1a: s->ctl_dma[0] = (uint16_t)(d & 0x0f); update_int(s); break;
    case 0x1b: s->ctl_dma[1] = (uint16_t)(d & 0x0f); update_int(s); break;
    case 0x1c: s->ctl_ext[0] = (uint16_t)(d & 0x7f); update_int(s); break;
    case 0x1d: s->ctl_ext[1] = (uint16_t)(d & 0x7f); update_int(s); break;
    case 0x1e: s->ctl_ext[2] = (uint16_t)(d & 0x1f); update_int(s); break;
    case 0x1f: s->ctl_ext[3] = (uint16_t)(d & 0x1f); update_int(s); break;
    case 0x28: case 0x2c: case 0x30: w = (int)(off - 0x28) / 4; timer_update(s, w, d, -1, -1, -1); break;
    case 0x29: case 0x2d: case 0x31: w = (int)(off - 0x29) / 4; timer_update(s, w, -1, d, -1, -1); break;
    case 0x2a: case 0x2e: w = (int)(off - 0x2a) / 4; timer_update(s, w, -1, -1, d, -1); break;
    case 0x2b: case 0x2f: case 0x33: w = (int)(off - 0x2b) / 4; timer_update(s, w, -1, -1, -1, d); break;
    case 0x50: s->mem_upper = (uint16_t)(d | 0xc038); break;
    case 0x51: s->mem_lower = (uint16_t)((d & 0x3fff) | 0x0038); break;
    case 0x52: s->mem_periph = (uint16_t)(d | 0x0038); chip_select(s); break;
    case 0x53: s->mem_middle = (uint16_t)(d | 0x01f8); break;
    case 0x54: s->mem_msize = (uint16_t)(d | 0x8038); chip_select(s); s->pcs_mapped = 1; break;
    case 0x60: case 0x68: w = (int)(off - 0x60) / 8; s->dma[w].src = (s->dma[w].src & 0xf0000) | d; break;
    case 0x61: case 0x69: w = (int)(off - 0x61) / 8; s->dma[w].src = (s->dma[w].src & 0x0ffff) | (((uint32_t)d << 16) & 0xf0000); break;
    case 0x62: case 0x6a: w = (int)(off - 0x62) / 8; s->dma[w].dst = (s->dma[w].dst & 0xf0000) | d; break;
    case 0x63: case 0x6b: w = (int)(off - 0x63) / 8; s->dma[w].dst = (s->dma[w].dst & 0x0ffff) | (((uint32_t)d << 16) & 0xf0000); break;
    case 0x64: case 0x6c: s->dma[(off - 0x64) / 8].count = d; break;
    case 0x65: case 0x6d: {
        lsnd_dma *m = &s->dma[(off - 0x65) / 8];
        uint16_t c = d;
        int guard = 0x20000;
        if (!(c & D_CHG)) c = (uint16_t)((c & ~D_ST) | (m->control & D_ST));
        m->control = (uint16_t)(c & ~D_CHG);
        if ((m->control & (D_SYNC | D_ST | D_TDRQ)) == D_ST)
            while ((m->control & D_ST) && guard--) dma_xfer(s, (int)(off - 0x65) / 8);
        break;
    }
    case 0x7f: s->reloc = d; break;
    }
}

/* ------------------------------------------------- board peripherals */

static uint16_t periph_r(lsnd *s, unsigned offset) {
    unsigned sel = offset / 0x40;
    offset &= 0x3f;
    switch (sel) {
    case 0: return (uint16_t)((s->clock_active >> 1) & 0x3e);
    case 1: return s->command;
    case 2: return pit_r(s, 0, offset);
    case 3: return pit_r(s, 1, offset);
    }
    return 0xffff;
}

static void periph_w(lsnd *s, unsigned offset, uint16_t data, int mask) {
    unsigned sel = offset / 0x40;
    offset &= 0x3f;
    switch (sel) {
    case 1:
        s->response = (uint8_t)((mask & 1) ? data : (data >> 8));
        s->response_new = 1;
        break;
    case 2: if (mask & 1) pit_w(s, 0, offset, (uint8_t)data); break;
    case 3: if (mask & 1) pit_w(s, 1, offset, (uint8_t)data); break;
    case 4:
        if (mask == 3) {
            s->dac9 = data;
            clock_line(s, 6, 0);
            s->level_dirty = 1;
        }
        break;
    }
}

static void io_w16(lsnd *s, uint16_t port, uint16_t v, int mask) {
    uint32_t p = port & ~1u;
    if (in_pcs(s, p, 0)) { periph_w(s, (p - s->pcs_base) >> 1, v, mask); return; }
    dac_w(s, p >> 1, v, mask);
}

static uint16_t io_r16(lsnd *s, uint16_t port) {
    uint32_t p = port & ~1u;
    if (in_pcs(s, p, 0)) return periph_r(s, (p - s->pcs_base) >> 1);
    return 0xffff;
}

static uint8_t cb_in(void *ctx, uint16_t port) {
    lsnd *s = (lsnd *)ctx;
    uint16_t w = internal_port(s, port) ? internal_r(s, (port >> 1) & 0x7f) : io_r16(s, port);
    return (port & 1) ? (uint8_t)(w >> 8) : (uint8_t)w;
}

static void cb_out(void *ctx, uint16_t port, uint8_t v) {
    lsnd *s = (lsnd *)ctx;
    if (internal_port(s, port)) {
        internal_w(s, (port >> 1) & 0x7f, (port & 1) ? (uint16_t)(v << 8) : v);
        return;
    }
    if (port & 1) io_w16(s, port, (uint16_t)(v << 8), 2);
    else io_w16(s, port, v, 1);
}

static void cb_out16(void *ctx, uint16_t port, uint16_t v, int width) {
    lsnd *s = (lsnd *)ctx;
    if (internal_port(s, port)) {
        uint16_t d = (port & 1) ? (uint16_t)((v >> 8) | (v << 8)) : v;
        internal_w(s, (port >> 1) & 0x7f, d);
        return;
    }
    if (width == 1) { cb_out(ctx, port, (uint8_t)v); return; }
    if (port & 1) {
        cb_out(ctx, port, (uint8_t)v);
        cb_out(ctx, (uint16_t)(port + 1), (uint8_t)(v >> 8));
        return;
    }
    io_w16(s, port, v, 3);
}

static void dma_xfer(lsnd *s, int which) {
    lsnd_dma *d = &s->dma[which];
    int step;
    if (!(d->control & D_ST)) return;
    if (d->control & D_WORD) {
        uint16_t v;
        if (d->control & D_SRC_MEM) v = (uint16_t)(mem_r(s, d->src) | (mem_r(s, d->src + 1) << 8));
        else v = io_r16(s, (uint16_t)d->src);
        if (d->control & D_DST_MEM) cb_write16(s, d->dst, v);
        else cb_out16(s, (uint16_t)d->dst, v, 2);
        step = 2;
    } else {
        uint8_t v;
        if (d->control & D_SRC_MEM) v = mem_r(s, d->src);
        else v = cb_in(s, (uint16_t)d->src);
        if (d->control & D_DST_MEM) cb_write(s, d->dst, v);
        else cb_out(s, (uint16_t)d->dst, v);
        step = 1;
    }
    switch (d->control & (D_DST_INC | D_DST_DEC)) {
    case D_DST_DEC: d->dst -= (uint32_t)step; break;
    case D_DST_INC: d->dst += (uint32_t)step; break;
    }
    switch (d->control & (D_SRC_INC | D_SRC_DEC)) {
    case D_SRC_DEC: d->src -= (uint32_t)step; break;
    case D_SRC_INC: d->src += (uint32_t)step; break;
    }
    d->src &= 0xfffff;
    d->dst &= 0xfffff;
    d->count--;
    if (((d->control & D_TC) || !(d->control & D_SYNC)) && d->count == 0) d->control &= (uint16_t)~D_ST;
    if ((d->control & D_INT) && d->count == 0) {
        s->request |= (uint16_t)(4 << which);
        update_int(s);
    }
}

/* ------------------------------------------------------------ driver */

void lsnd_init(lsnd *s, const uint8_t *rom) {
    memset(s, 0, sizeof(*s));
    s->rom = rom;
    s->bus.read = cb_read;
    s->bus.write = cb_write;
    s->bus.in = cb_in;
    s->bus.out = cb_out;
    s->bus.out16 = cb_out16;
    s->bus.write16 = cb_write16;
    s->bus.ctx = s;
    s->t_per_sample = (double)LSND_CPU_HZ / LSND_RATE;
    s->last_control = 0;
    s->in_reset = 1;
    lsnd_reset(s);
}

void lsnd_reset(lsnd *s) {
    int c, i;
    i186_reset(&s->cpu);
    s->cpu.bus = &s->bus;
    s->prio_mask = 7;
    s->ctl_timer = 0x0f;
    s->ctl_dma[0] = s->ctl_dma[1] = 0x0f;
    for (i = 0; i < 4; i++) s->ctl_ext[i] = 0x0f;
    s->in_service = s->request = s->status = s->poll = s->ack_mask = 0;
    s->pending = 0;
    s->ext_state = 0;
    memset(s->timer, 0, sizeof s->timer);
    memset(s->dma, 0, sizeof s->dma);
    s->reloc = 0x20ff;
    s->mem_upper = 0xfffb;
    s->pcs_mapped = 0;
    for (c = 0; c < 2; c++)
        for (i = 0; i < 3; i++) {
            memset(&s->pit[c][i], 0, sizeof s->pit[c][i]);
            s->pit[c][i].out = 1;
        }
    s->clock_active = 0;
    s->budget = 0;
    s->level_dirty = 1;
}

void lsnd_control_w(lsnd *s, uint8_t data) {
    int diff = (s->last_control ^ data) & 0xf8;
    if (!diff) return;
    s->last_control = data;
    if ((diff & 0x80) && (data & 0x80)) lsnd_reset(s);
    s->in_reset = (data & 0x80) ? 0 : 1;
    ext_int(s, 0, (data & 0x20) ? 1 : 0);
    ext_int(s, 1, (data & 0x08) ? 1 : 0);
}

void lsnd_command_lo(lsnd *s, uint8_t v) { s->command = (uint16_t)((s->command & 0xff00) | v); }
void lsnd_command_hi(lsnd *s, uint8_t v) { s->command = (uint16_t)((s->command & 0x00ff) | (v << 8)); }

uint8_t lsnd_response(lsnd *s) {
    if (!s->response_new && !s->in_reset) {
        lsnd_run(s, 200);
        s->debt += 200;
    }
    s->response_new = 0;
    return s->response;
}

static void advance(lsnd *s, int cyc) {
    int c, i, ticks;
    /* PITs at 4 MHz */
    s->pit_frac += cyc;
    ticks = s->pit_frac >> 1;
    s->pit_frac &= 1;
    if (ticks)
        for (c = 0; c < 2; c++)
            for (i = 0; i < 3; i++) pit_advance(s, c, i, (uint32_t)ticks);
    for (i = 0; i < 3; i++) {
        lsnd_timer *t = &s->timer[i];
        if (!t->active || !(t->control & 0x8000)) continue;
        t->rem -= cyc;
        while (t->active && t->rem <= 0) {
            int32_t over = -t->rem;
            timer_elapsed(s, i);
            if (t->active) t->rem -= over;
        }
    }
    if (s->level_dirty) { s->level = mix_level(s); s->level_dirty = 0; }
    {
        double left = cyc;
        while (left > 0) {
            double need = s->t_per_sample - s->acc_t;
            double take = left < need ? left : need;
            s->acc += s->level * take;
            s->acc_t += take;
            left -= take;
            if (s->acc_t >= s->t_per_sample - 1e-9) {
                if (s->out_n < (int)(sizeof s->out / sizeof s->out[0]))
                    s->out[s->out_n++] = (float)(s->acc / s->acc_t);
                s->acc = 0;
                s->acc_t = 0;
            }
        }
    }
}

void lsnd_run(lsnd *s, int cycles) {
    if (s->debt) {
        int pay = s->debt < cycles ? s->debt : cycles;
        s->debt -= pay;
        cycles -= pay;
    }
    s->budget += cycles;
    while (s->budget > 0) {
        int cost;
        if (s->in_reset) {
            cost = (int)(s->budget > 64 ? 64 : s->budget);
            s->budget -= cost;
            advance(s, cost);
            continue;
        }
        if ((s->dma[0].drq && (s->dma[0].control & D_ST)) || (s->dma[1].drq && (s->dma[1].control & D_ST))) {
            int ch = s->last_dma ? 0 : 1;
            s->last_dma = !s->last_dma;
            if (!(s->dma[1].drq && (s->dma[1].control & D_ST))) ch = 0;
            else if (!(s->dma[0].drq && (s->dma[0].control & D_ST))) ch = 1;
            dma_xfer(s, ch);
            cost = 2;
        } else {
            if (s->pending && (s->cpu.flags & I186_IF) && !s->cpu.intr_pending)
                i186_request(&s->cpu, int_ack(s));
            i186_step(&s->cpu);
            s->instructions++;
            cost = CPI;
        }
        s->budget -= cost;
        advance(s, cost);
    }
}

void lsnd_debug(lsnd *s) {
    static int fr;
    int i;
    static int on = -1;
    if (on < 0) on = getenv("LSND_DEBUG") != NULL;
    if (!on || (++fr % 60)) return;
    fprintf(stderr, "snd f%d rst%d %04x:%04x if%d ins%u pend%d isv%02x req%02x st%02x pcs%d/%d@%05x reloc%04x clk%02x\n", fr, s->in_reset,
            s->cpu.cs, s->cpu.ip, (s->cpu.flags & I186_IF) ? 1 : 0, s->instructions, s->pending, s->in_service, s->request, s->status,
            s->pcs_mapped, s->pcs_mem, s->pcs_base, s->reloc, s->clock_active);
    fprintf(stderr, "  dac");
    for (i = 0; i < 6; i++) fprintf(stderr, " %02x/%02x", s->dac[i], s->dacvol[i]);
    fprintf(stderr, " d9 %03x  tmr", s->dac9);
    for (i = 0; i < 3; i++) fprintf(stderr, " %04x/%04x/%04x", s->timer[i].control, s->timer[i].max_a, s->timer[i].max_b);
    fprintf(stderr, "  dma %04x/%04x %04x/%04x  pit", s->dma[0].control, s->dma[0].count, s->dma[1].control, s->dma[1].count);
    for (i = 0; i < 6; i++) fprintf(stderr, " m%d:%u", s->pit[i / 3][i % 3].mode, s->pit[i / 3][i % 3].reload);
    fprintf(stderr, " ext %02x %02x tctl %02x\n", s->ctl_ext[0], s->ctl_ext[1], s->ctl_timer);
    s->instructions = 0;
}

int lsnd_take(lsnd *s, float *dst, int max) {
    int n = s->out_n < max ? s->out_n : max;
    memcpy(dst, s->out, (size_t)n * sizeof(float));
    if (n < s->out_n) memmove(s->out, s->out + n, (size_t)(s->out_n - n) * sizeof(float));
    s->out_n -= n;
    return n;
}

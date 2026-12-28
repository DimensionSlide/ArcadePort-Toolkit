/* Yamaha YM2151 (OPM) FM synthesizer. Original implementation from the public
   chip documentation (register map, algorithm diagrams, envelope-rate tables).
   See include/arcadeport/ym2151.h. */
#include "arcadeport/ym2151.h"

#include <math.h>
#include <string.h>

#define PI_ 3.14159265358979323846

static int g_tables_ready;
static int g_logsin[256];   /* attenuation of sin(), 1/256 log2 units */
static int g_exp[256];      /* 8191 * 2^(-i/256) */
static const uint8_t k_dt1_tab[4][32] = {
    {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7},
    {1,1,1,1,2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,16,16,16},
    {2,2,2,2,2,3,3,3,4,4,4,5,5,6,6,7,8,8,9,10,11,12,13,14,16,17,19,20,22,22,22,22}};
static const int k_dt2_cents[4] = {0, 600, 781, 950};
static const double k_pms_cents[8] = {0, 5, 10, 20, 50, 100, 400, 700};
/* Envelope increments per 8-step cycle (rows: rate group x low two bits). */
static const uint8_t k_eg_inc[19][8] = {
    {0,1,0,1,0,1,0,1}, {0,1,0,1,1,1,0,1}, {0,1,1,1,0,1,1,1}, {0,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1}, {1,1,1,2,1,1,1,2}, {1,2,1,2,1,2,1,2}, {1,2,2,2,1,2,2,2},
    {2,2,2,2,2,2,2,2}, {2,2,2,4,2,2,2,4}, {2,4,2,4,2,4,2,4}, {2,4,4,4,2,4,4,4},
    {4,4,4,4,4,4,4,4}, {4,4,4,8,4,4,4,8}, {4,8,4,8,4,8,4,8}, {4,8,8,8,4,8,8,8},
    {8,8,8,8,8,8,8,8}, {16,16,16,16,16,16,16,16}, {0,0,0,0,0,0,0,0}};
/* Register slot (bits 3-4 of the address) -> logical operator (M1, C1, M2, C2). */
static const int k_slot_to_op[4] = {0, 2, 1, 3};

static void build_tables(void) {
    int i;
    if (g_tables_ready) return;
    for (i = 0; i < 256; i++) {
        g_logsin[i] = (int)floor(-log(sin((i + 0.5) * PI_ / 512.0)) / log(2.0) * 256.0 + 0.5);
        g_exp[i] = (int)floor(8191.0 * pow(2.0, -(double)i / 256.0) + 0.5);
    }
    g_tables_ready = 1;
}

double ym2151_sample_rate(const ym2151_t *y) { return y->clock / 64.0; }

void ym2151_init(ym2151_t *y, double clock_hz) {
    build_tables();
    memset(y, 0, sizeof *y);
    y->clock = clock_hz;
    ym2151_reset(y);
}

void ym2151_reset(ym2151_t *y) {
    double clk = y->clock;
    int c, o;
    memset(y, 0, sizeof *y);
    y->clock = clk;
    for (c = 0; c < 8; c++) {
        y->rl[c] = 0xc0;
        for (o = 0; o < 4; o++) { y->op[c][o].eg_state = 4; y->op[c][o].eg_level = 1023; y->op[c][o].tl = 127; y->op[c][o].rr = 15; }
    }
    y->noise_lfsr = 1;
    y->noise_lfsr_lfo = 1;
}

/* ---- frequency ---- */
static double channel_hz(const ym2151_t *y, int c) {
    int kc = y->kc[c], o = kc >> 4, n = kc & 15;
    static const int semi[16] = {1, 2, 3, 3, 4, 5, 6, 6, 7, 8, 9, 9, 10, 11, 12, 12};
    double st = (double)((o - 4) * 12 + semi[n] - 9) + y->kf[c] / 64.0;
    return 440.0 * pow(2.0, st / 12.0);
}

static void op_update_inc(ym2151_t *y, int c, int o) {
    ym2151_op *p = &y->op[c][o];
    double f = channel_hz(y, c);
    double fs = y->clock / 64.0;
    int kc5 = y->kc[c] >> 2;
    int dt = p->dt1 & 3;
    double mul = p->mul ? (double)p->mul : 0.5;
    double dfs;
    f *= pow(2.0, k_dt2_cents[p->dt2 & 3] / 1200.0);
    f *= mul;
    dfs = k_dt1_tab[dt][kc5] * (fs / 1048576.0) * mul;
    f += (p->dt1 & 4) ? -dfs : dfs;
    if (f < 0) f = 0;
    p->inc = (uint32_t)(f / fs * 4294967296.0);
    p->rate_ks = kc5 >> (3 - (p->ks & 3));
}

static void channel_update_inc(ym2151_t *y, int c) {
    int o;
    for (o = 0; o < 4; o++) op_update_inc(y, c, o);
}

/* ---- key on / off ---- */
static void op_key(ym2151_op *p, int on) {
    if (on && !p->key) {
        p->phase = 0;
        p->eg_state = 0;
    } else if (!on && p->key) {
        if (p->eg_state != 4) p->eg_state = 3;
    }
    p->key = on;
}

void ym2151_write(ym2151_t *y, int a0, uint8_t d) {
    if (!a0) { y->addr = d; return; }
    {
        uint8_t r = y->addr;
        int c = r & 7, s = (r >> 3) & 3, o = k_slot_to_op[s];
        y->reg[r] = d;
        if (r < 0x20) {
            switch (r) {
            case 0x01: if (d & 2) y->lfo_phase = 0; break;
            case 0x08: {
                int ch = d & 7, k;
                for (k = 0; k < 4; k++) op_key(&y->op[ch][k_slot_to_op[k]], (d >> (3 + k)) & 1);
                break;
            }
            case 0x0f: y->ne = d >> 7; y->nfrq = d & 31; break;
            case 0x10: y->ta_val = (y->ta_val & 3) | (d << 2); break;
            case 0x11: y->ta_val = (y->ta_val & 0x3fc) | (d & 3); break;
            case 0x12: y->tb_val = d; break;
            case 0x14:
                y->csm = (d >> 7) & 1;
                y->en_a = (d >> 2) & 1;
                y->en_b = (d >> 3) & 1;
                if (d & 0x10) y->flag_a = 0;
                if (d & 0x20) y->flag_b = 0;
                if ((d & 1) && !y->ta_run) y->ta_cnt = 1024 - y->ta_val;
                if ((d & 2) && !y->tb_run) { y->tb_cnt = 256 - y->tb_val; y->tb_sub = 0; }
                y->ta_run = d & 1;
                y->tb_run = (d >> 1) & 1;
                break;
            case 0x18: y->lfrq = d; break;
            case 0x19: if (d & 0x80) y->pmd = d & 0x7f; else y->amd = d & 0x7f; break;
            case 0x1b: y->lfo_wave = d & 3; break;
            default: break;
            }
            return;
        }
        if (r < 0x40) {
            switch ((r - 0x20) >> 3) {
            case 0: y->rl[c] = d & 0xc0; y->fb[c] = (d >> 3) & 7; y->con[c] = d & 7; break;
            case 1: y->kc[c] = d & 0x7f; channel_update_inc(y, c); break;
            case 2: y->kf[c] = d >> 2; channel_update_inc(y, c); break;
            default: y->pms[c] = (d >> 4) & 7; y->ams[c] = d & 3; break;
            }
            return;
        }
        {
            ym2151_op *p = &y->op[c][o];
            switch ((r - 0x40) >> 5) {
            case 0: p->dt1 = (d >> 4) & 7; p->mul = d & 15; op_update_inc(y, c, o); break;
            case 1: p->tl = d & 0x7f; break;
            case 2: p->ks = d >> 6; p->ar = d & 31; op_update_inc(y, c, o); break;
            case 3: p->ams_en = d >> 7; p->d1r = d & 31; break;
            case 4: p->dt2 = d >> 6; p->d2r = d & 31; op_update_inc(y, c, o); break;
            default: p->d1l = d >> 4; p->rr = d & 15; break;
            }
        }
    }
}

uint8_t ym2151_read(const ym2151_t *y) { return (uint8_t)((y->flag_a ? 1 : 0) | (y->flag_b ? 2 : 0)); }
int ym2151_irq(const ym2151_t *y) { return (y->flag_a && y->en_a) || (y->flag_b && y->en_b); }

/* ---- envelope ---- */
static int eg_rate(int state, const ym2151_op *p) {
    int r, ks = p->rate_ks;
    switch (state) {
    case 0: r = p->ar ? 2 * p->ar + ks : 0; break;
    case 1: r = p->d1r ? 2 * p->d1r + ks : 0; break;
    case 2: r = p->d2r ? 2 * p->d2r + ks : 0; break;
    default: r = 4 * p->rr + 2 + ks; break;
    }
    return r > 63 ? 63 : r;
}

static void eg_step(ym2151_op *p, uint32_t cnt) {
    int r, sh, row, inc, sl;
    if (p->eg_state == 4) return;
    /* The decay-to-sustain transition does not depend on the first decay rate.
       TMNT uses D1R = 0 with D1L = 0, so D2R must start immediately. */
    if (p->eg_state == 1) {
        sl = (p->d1l == 15 ? 31 : p->d1l) << 5;
        if (p->eg_level >= sl) p->eg_state = 2;
    }
    r = eg_rate(p->eg_state, p);
    if (p->eg_state == 0 && r >= 62) { p->eg_level = 0; p->eg_state = 1; return; }
    if (r == 0) return;
    sh = 11 - (r >> 2);
    if (sh < 0) sh = 0;
    if (cnt & ((1u << sh) - 1)) return;
    row = r < 48 ? (r & 3) : (r < 60 ? 4 + ((r >> 2) - 12) * 4 + (r & 3) : 16);
    inc = k_eg_inc[row][(cnt >> sh) & 7];
    switch (p->eg_state) {
    case 0:
        if (p->eg_level > 0) p->eg_level += ((~p->eg_level) * inc) >> 4;
        if (p->eg_level <= 0) { p->eg_level = 0; p->eg_state = 1; }
        break;
    case 1:
        p->eg_level += inc;
        sl = (p->d1l == 15 ? 31 : p->d1l) << 5;
        if (p->eg_level >= sl) { p->eg_level = sl; p->eg_state = 2; }
        break;
    case 2:
        p->eg_level += inc;
        if (p->eg_level > 1023) p->eg_level = 1023;
        break;
    default:
        p->eg_level += inc;
        if (p->eg_level >= 1023) { p->eg_level = 1023; p->eg_state = 4; }
        break;
    }
}

/* ---- operator output ---- */
static int op_calc(const ym2151_op *p, int pm, int am_att) {
    int idx = (int)((p->phase >> 22) & 1023) + pm;
    int i, att, v;
    if (p->eg_state == 4) return 0;
    idx &= 1023;
    i = idx & 0x1ff;
    if (i & 0x100) i = 0xff - (i & 0xff); else i &= 0xff;
    att = p->eg_level + (p->tl << 3) + am_att;
    if (att > 1023) att = 1023;
    att = (g_logsin[i] + (att << 2));
    if ((att >> 8) >= 13) return 0;
    v = g_exp[att & 255] >> (att >> 8);
    return (idx & 0x200) ? -v : v;
}

static int noise_step(ym2151_t *y) {
    uint32_t b = ((y->noise_lfsr >> 0) ^ (y->noise_lfsr >> 3)) & 1;
    y->noise_lfsr = (y->noise_lfsr >> 1) | (b << 16);
    return (int)(y->noise_lfsr & 1);
}

void ym2151_step(ym2151_t *y, int *left, int *right) {
    int c, o, outl = 0, outr = 0;
    int lfo_am = 0, lfo_pm = 0;
    double lfo_inc_hz;
    /* LFO */
    lfo_inc_hz = 5.17e-5 * (double)((16 + (y->lfrq & 15)) << (y->lfrq >> 4));
    {
        uint32_t add = (uint32_t)(lfo_inc_hz / (y->clock / 64.0) * 4294967296.0), old = y->lfo_phase;
        y->lfo_phase += add;
        if (y->lfo_phase < old) {
            uint32_t b = ((y->noise_lfsr_lfo >> 0) ^ (y->noise_lfsr_lfo >> 2) ^ (y->noise_lfsr_lfo >> 3) ^ (y->noise_lfsr_lfo >> 5)) & 1;
            y->noise_lfsr_lfo = (y->noise_lfsr_lfo >> 1) | (b << 15);
            y->lfo_noise_val = (int)(y->noise_lfsr_lfo & 255);
        }
    }
    {
        int p = (int)(y->lfo_phase >> 24);
        switch (y->lfo_wave) {
        case 0: lfo_am = p; lfo_pm = p - 128; break;
        case 1: lfo_am = p & 128 ? 0 : 255; lfo_pm = p & 128 ? -128 : 127; break;
        case 2: { int t = p < 128 ? p * 2 : 255 - (p - 128) * 2; lfo_am = t; lfo_pm = t - 128; break; }
        default: lfo_am = y->lfo_noise_val; lfo_pm = y->lfo_noise_val - 128; break;
        }
    }
    /* noise */
    y->noise_cnt += 2;
    while (y->noise_cnt >= 32 - y->nfrq) { y->noise_cnt -= 32 - y->nfrq; y->noise_out = noise_step(y); }
    /* envelopes advance every third sample */
    y->busy++;
    if (y->busy >= 3) {
        y->busy = 0;
        y->eg_cnt++;
        for (c = 0; c < 8; c++)
            for (o = 0; o < 4; o++) eg_step(&y->op[c][o], y->eg_cnt);
    }
    for (c = 0; c < 8; c++) {
        int m1, c1, m2, c2, out = 0, fbm = 0;
        double pmmul = 1.0;
        int amadd[4];
        int amsh = y->ams[c];
        int amv = (lfo_am * y->amd) >> 7;
        if (amsh) amv <<= (amsh - 1); else amv = 0;
        for (o = 0; o < 4; o++) amadd[o] = y->op[c][o].ams_en ? amv : 0;
        if (y->pms[c] && y->pmd) {
            double cents = (lfo_pm / 128.0) * (y->pmd / 127.0) * k_pms_cents[y->pms[c]];
            pmmul = pow(2.0, cents / 1200.0);
        }
        /* feedback */
        if (y->fb[c]) fbm = (y->fb_prev[c][0] + y->fb_prev[c][1]) >> (10 - y->fb[c]);
        /* phase advance (done before output so key-on starts at phase 0) */
        m1 = op_calc(&y->op[c][0], fbm, amadd[0]);
        y->fb_prev[c][1] = y->fb_prev[c][0];
        y->fb_prev[c][0] = m1;
        switch (y->con[c]) {
        case 0: c1 = op_calc(&y->op[c][1], m1 >> 1, amadd[1]); m2 = op_calc(&y->op[c][2], c1 >> 1, amadd[2]); c2 = op_calc(&y->op[c][3], m2 >> 1, amadd[3]); out = c2; break;
        case 1: c1 = op_calc(&y->op[c][1], 0, amadd[1]); m2 = op_calc(&y->op[c][2], (m1 + c1) >> 1, amadd[2]); c2 = op_calc(&y->op[c][3], m2 >> 1, amadd[3]); out = c2; break;
        case 2: c1 = op_calc(&y->op[c][1], 0, amadd[1]); m2 = op_calc(&y->op[c][2], c1 >> 1, amadd[2]); c2 = op_calc(&y->op[c][3], (m1 + m2) >> 1, amadd[3]); out = c2; break;
        case 3: c1 = op_calc(&y->op[c][1], m1 >> 1, amadd[1]); m2 = op_calc(&y->op[c][2], 0, amadd[2]); c2 = op_calc(&y->op[c][3], (c1 + m2) >> 1, amadd[3]); out = c2; break;
        case 4: c1 = op_calc(&y->op[c][1], m1 >> 1, amadd[1]); m2 = op_calc(&y->op[c][2], 0, amadd[2]); c2 = op_calc(&y->op[c][3], m2 >> 1, amadd[3]); out = c1 + c2; break;
        case 5: c1 = op_calc(&y->op[c][1], m1 >> 1, amadd[1]); m2 = op_calc(&y->op[c][2], m1 >> 1, amadd[2]); c2 = op_calc(&y->op[c][3], m1 >> 1, amadd[3]); out = c1 + m2 + c2; break;
        case 6: c1 = op_calc(&y->op[c][1], m1 >> 1, amadd[1]); m2 = op_calc(&y->op[c][2], 0, amadd[2]); c2 = op_calc(&y->op[c][3], 0, amadd[3]); out = c1 + m2 + c2; break;
        default: c1 = op_calc(&y->op[c][1], 0, amadd[1]); m2 = op_calc(&y->op[c][2], 0, amadd[2]); c2 = op_calc(&y->op[c][3], 0, amadd[3]); out = m1 + c1 + m2 + c2; break;
        }
        if (c == 7 && y->ne) {
            /* noise replaces the last operator's tone: same envelope, random sign */
            const ym2151_op *p = &y->op[7][3];
            int att = p->eg_level + (p->tl << 3) + amadd[3], nv;
            if (att > 1023) att = 1023;
            att <<= 2;
            nv = (att >> 8) >= 13 ? 0 : (g_exp[att & 255] >> (att >> 8));
            if (p->eg_state == 4) nv = 0;
            nv = y->noise_out ? nv : -nv;
            if (y->con[7] >= 4) out = out - c2 + nv; else out = nv;
        }
        if (out > 32767) out = 32767; else if (out < -32768) out = -32768;
        if (y->rl[c] & 0x40) outl += out;
        if (y->rl[c] & 0x80) outr += out;
        /* advance phases */
        for (o = 0; o < 4; o++) {
            ym2151_op *p = &y->op[c][o];
            p->phase += pmmul == 1.0 ? p->inc : (uint32_t)((double)p->inc * pmmul);
        }
    }
    /* timers (one tick per output sample; timer B ticks every 16 samples) */
    if (y->ta_run) {
        if (--y->ta_cnt <= 0) {
            y->ta_cnt = 1024 - y->ta_val;
            y->flag_a = 1;
            if (y->csm) { int k; for (k = 0; k < 4; k++) if (!y->op[7][k].key) { y->op[7][k].phase = 0; y->op[7][k].eg_state = 0; } }
        }
    }
    if (y->tb_run) {
        if (++y->tb_sub >= 16) {
            y->tb_sub = 0;
            if (--y->tb_cnt <= 0) { y->tb_cnt = 256 - y->tb_val; y->flag_b = 1; }
        }
    }
    if (outl > 32767) outl = 32767; else if (outl < -32768) outl = -32768;
    if (outr > 32767) outr = 32767; else if (outr < -32768) outr = -32768;
    *left = outl;
    *right = outr;
}

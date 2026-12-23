#include "arcadeport/namco_wsg.h"

#include <stdlib.h>
#include <string.h>

#define QSIZE 32768 /* output samples queued (power of two) */
#define MAXV 8

struct namco_wsg {
    int voices, out_rate, enable;
    uint8_t regs[0x20];
    uint8_t prom[256];
    uint32_t freq[MAXV], counter[MAXV];
    uint8_t sel[MAXV], vol[MAXV];
    /* area-average resampler 192 kHz -> out_rate */
    double step, need, acc;
    int16_t q[QSIZE];
    unsigned rd, wr;
};

namco_wsg *namco_wsg_create(int voices, int out_rate) {
    namco_wsg *w;
    if (voices < 1 || voices > MAXV || out_rate < 8000 || out_rate > NAMCO_WSG_RATE) return NULL;
    w = (namco_wsg *)calloc(1, sizeof *w);
    if (!w) return NULL;
    w->voices = voices;
    w->out_rate = out_rate;
    w->step = (double)NAMCO_WSG_RATE / (double)out_rate;
    namco_wsg_reset(w);
    return w;
}

void namco_wsg_destroy(namco_wsg *w) { free(w); }

void namco_wsg_reset(namco_wsg *w) {
    memset(w->regs, 0, sizeof w->regs);
    memset(w->freq, 0, sizeof w->freq);
    memset(w->counter, 0, sizeof w->counter);
    memset(w->sel, 0, sizeof w->sel);
    memset(w->vol, 0, sizeof w->vol);
    w->enable = 1;
    w->acc = 0;
    w->need = w->step;
    w->rd = w->wr = 0;
}

void namco_wsg_set_waves(namco_wsg *w, const uint8_t *prom256) { memcpy(w->prom, prom256, 256); }

void namco_wsg_enable(namco_wsg *w, int on) { w->enable = on != 0; }

void namco_wsg_write(namco_wsg *w, int reg, uint8_t data) {
    int ch;
    reg &= 0x1f;
    data &= 0x0f;
    if (w->regs[reg] == data) return;
    w->regs[reg] = data;
    if (reg < 0x10) ch = (reg - 5) / 5;
    else if (reg == 0x10) ch = 0;
    else ch = (reg - 0x11) / 5;
    if (ch < 0 || ch >= w->voices) return;
    switch (reg - ch * 5) {
    case 0x05:
        w->sel[ch] = data & 7;
        break;
    case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: {
        uint32_t f = ch == 0 ? w->regs[0x10] : 0;
        f += (uint32_t)w->regs[ch * 5 + 0x11] << 4;
        f += (uint32_t)w->regs[ch * 5 + 0x12] << 8;
        f += (uint32_t)w->regs[ch * 5 + 0x13] << 12;
        f += (uint32_t)w->regs[ch * 5 + 0x14] << 16;
        w->freq[ch] = f;
        break;
    }
    case 0x15:
        w->vol[ch] = data;
        break;
    }
}

static void push(namco_wsg *w, int v) {
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    if (w->wr - w->rd >= QSIZE) w->rd++; /* overflow: drop the oldest */
    w->q[w->wr++ & (QSIZE - 1)] = (int16_t)v;
}

void namco_wsg_run(namco_wsg *w, int ticks) {
    while (ticks-- > 0) {
        int mix = 0, v;
        double s, take;
        if (w->enable) {
            for (v = 0; v < w->voices; v++) {
                int vol = w->vol[v];
                if (vol) {
                    /* MAME: OUTPUT_LEVEL(n) = n * 256 / voices, n = (sample - 8) * volume */
                    int pos = (int)((w->counter[v] >> 16) & 0x1f);
                    int smp = (int)(w->prom[(w->sel[v] & 7) * 32 + pos] & 0x0f) - 8;
                    mix += smp * vol * 256 / w->voices;
                    w->counter[v] += w->freq[v]; /* MAME only advances audible voices */
                }
            }
        }
        s = (double)mix;
        take = w->need < 1.0 ? w->need : 1.0;
        w->acc += s * take;
        w->need -= take;
        if (w->need <= 1e-9) {
            push(w, (int)(w->acc / w->step + (w->acc < 0 ? -0.5 : 0.5)));
            w->acc = s * (1.0 - take);
            w->need = w->step - (1.0 - take);
        }
    }
}

int namco_wsg_avail(const namco_wsg *w) { return (int)(w->wr - w->rd); }

int namco_wsg_take(namco_wsg *w, int16_t *out, int max) {
    int n = (int)(w->wr - w->rd);
    int i;
    if (n > max) n = max;
    for (i = 0; i < n; i++) out[i] = w->q[w->rd++ & (QSIZE - 1)];
    return n;
}

void namco_wsg_drop(namco_wsg *w, int keep) {
    int n = (int)(w->wr - w->rd);
    if (n > keep) w->rd += (unsigned)(n - keep);
}

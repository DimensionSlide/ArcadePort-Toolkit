/* TI TMS5220 speech synthesizer (Phase 13). See include/arcadeport/tms5220.h. */
#include "arcadeport/tms5220.h"

#include <stdlib.h>
#include <string.h>

#include "tms5220_tables.inc"

enum { RING = 8192, FIFO = 16 };

struct tms5220 {
    int clock, rate;
    uint8_t fifo[FIFO];
    int head, tail, count, bits_taken;
    int TALK, TALKD, SPEN, DDIS, buffer_low, buffer_empty, prev_talk;
    int IP, PC, sub;
    int new_e, new_p, new_k[10];
    int zpar, uv_zpar, OLDE, OLDP, inhibit, pitch_zero;
    int cur_e, cur_p, cur_k[10], prev_e;
    int pitch_count, rng, exc;
    int x[10], u[11];
    uint8_t latch;
    int ws, rs;
    /* timing / output */
    long clk_acc;
    int last_s, cur_s;
    double phase;
    float ring[RING];
    unsigned rd, wr;
    int io_ready;
};

static int talk_status(const tms5220_t *t) { return t->TALK || t->TALKD; }

tms5220_t *tms5220_create(int clock_hz, int sample_rate) {
    tms5220_t *t = (tms5220_t *)calloc(1, sizeof *t);
    if (!t) return NULL;
    t->clock = clock_hz; t->rate = sample_rate > 0 ? sample_rate : 44100;
    tms5220_reset(t);
    return t;
}
void tms5220_destroy(tms5220_t *t) { free(t); }
void tms5220_set_sample_rate(tms5220_t *t, int r) { t->rate = r > 0 ? r : 44100; }

void tms5220_reset(tms5220_t *t) {
    int clock = t->clock, rate = t->rate;
    memset(t, 0, sizeof *t);
    t->clock = clock; t->rate = rate;
    t->rng = 0x1fff;
    t->ws = t->rs = 1;
    t->sub = 1;
    t->zpar = t->uv_zpar = 1;
    t->OLDE = t->OLDP = 1;
    t->buffer_low = 1; t->buffer_empty = 1;
    t->io_ready = 1;
}

static void fifo_status(tms5220_t *t);

static int read_bits(tms5220_t *t, int n) {
    int v = 0;
    while (n--) {
        if (t->count > 0) {
            v = (v << 1) | ((t->fifo[t->head] >> t->bits_taken) & 1);
            if (++t->bits_taken >= 8) {
                t->count--;
                t->fifo[t->head] = 0;
                t->head = (t->head + 1) % FIFO;
                t->bits_taken = 0;
                fifo_status(t);
            }
        } else v <<= 1;
    }
    return v;
}

static void fifo_status(tms5220_t *t) {
    t->buffer_low = t->count <= 8;
    if (t->count == 0) {
        t->buffer_empty = 1;
        if (t->DDIS) t->TALK = t->SPEN = 0;
    } else t->buffer_empty = 0;
    if (t->prev_talk && !talk_status(t)) { t->DDIS = 0; t->prev_talk = 0; }
    t->prev_talk = talk_status(t);
}

static void zero_frame(tms5220_t *t) {
    int i;
    t->zpar = t->uv_zpar = 1;
    t->OLDE = t->OLDP = 1;
    t->new_e = 0; t->new_p = 0;
    for (i = 0; i < 4; i++) t->new_k[i] = 0;
    for (i = 4; i < 7; i++) t->new_k[i] = 0xf;
    for (i = 7; i < 10; i++) t->new_k[i] = 7;
}

static void data_write(tms5220_t *t, uint8_t d) {
    if (t->DDIS) {
        int old_low = t->buffer_low;
        if (t->count < FIFO) {
            t->fifo[t->tail] = d;
            t->tail = (t->tail + 1) % FIFO;
            t->count++;
            fifo_status(t);
            if (!t->SPEN && old_low && !t->buffer_low) {
                zero_frame(t);
                t->SPEN = 1;
                t->TALK = 1;                    /* fast start */
            }
        }
    } else {
        switch (d & 0x70) {
        case 0x60:                               /* SPEAK EXTERNAL */
            memset(t->fifo, 0, sizeof t->fifo);
            t->head = t->tail = t->count = t->bits_taken = 0;
            t->DDIS = 1;
            zero_frame(t);
            break;
        case 0x70: {                             /* RESET */
            int clock = t->clock, rate = t->rate;
            tms5220_reset(t);
            t->clock = clock; t->rate = rate;
            break;
        }
        default: break;                          /* NOP / VSM commands are not used */
        }
        fifo_status(t);
    }
}

void tms5220_data_w(tms5220_t *t, uint8_t d) { t->latch = d; }
void tms5220_wsq_w(tms5220_t *t, int level) {
    level = level != 0;
    if (level && !t->ws) data_write(t, t->latch);
    t->ws = level;
}
void tms5220_rsq_w(tms5220_t *t, int level) { t->rs = level != 0; }
uint8_t tms5220_status_r(tms5220_t *t) {
    return (uint8_t)((talk_status(t) << 7) | (t->buffer_low << 6) | (t->buffer_empty << 5));
}
int tms5220_readyq_r(const tms5220_t *t) { return !(t->count < FIFO || !t->DDIS); }
int tms5220_talking(const tms5220_t *t) { return t->TALKD; }

static int32_t mm(int32_t a, int32_t b) {
    while (a > 511) a -= 1024;
    while (a < -512) a += 1024;
    while (b > 16383) b -= 32768;
    while (b < -16384) b += 32768;
    return ((a * b) >> 9) | 1;
}

static int32_t lattice(tms5220_t *t) {
    int i;
    t->u[10] = mm(t->prev_e, t->exc << 6);
    for (i = 9; i >= 0; i--) t->u[i] = t->u[i + 1] - mm(t->cur_k[i], t->x[i]);
    for (i = 9; i >= 1; i--) t->x[i] = t->x[i - 1] + mm(t->cur_k[i - 1], t->u[i - 1]);
    t->x[0] = t->u[0];
    t->prev_e = t->cur_e;
    return t->u[0];
}

static int16_t clip_analog(int v) {
    if (v > 2047) v = 2047;
    else if (v < -2048) v = -2048;
    v &= ~0xf;
    return (int16_t)((v * 16) | ((v & 0x7f0) >> 3) | ((v & 0x400) >> 10));
}

static void parse_frame(tms5220_t *t) {
    int i, rep;
    t->uv_zpar = t->zpar = 0;
    fifo_status(t);
    if (t->DDIS && t->buffer_empty) return;
    t->new_e = read_bits(t, 4);
    fifo_status(t);
    if (t->DDIS && t->buffer_empty) return;
    if (t->new_e == 0 || t->new_e == 15) return;
    rep = read_bits(t, 1);
    t->new_p = read_bits(t, 6);
    t->uv_zpar = (t->new_p == 0);
    fifo_status(t);
    if (t->DDIS && t->buffer_empty) return;
    if (rep) return;
    {
        static const int kb[10] = {5, 5, 4, 4, 4, 4, 4, 3, 3, 3};
        for (i = 0; i < 4; i++) {
            t->new_k[i] = read_bits(t, kb[i]);
            fifo_status(t);
            if (t->DDIS && t->buffer_empty) return;
        }
        if (t->new_p == 0) return;
        for (i = 4; i < 10; i++) {
            t->new_k[i] = read_bits(t, kb[i]);
            fifo_status(t);
            if (t->DDIS && t->buffer_empty) return;
        }
    }
}

static int new_unvoiced(const tms5220_t *t) { return t->new_p == 0; }
static int new_silence(const tms5220_t *t) { return t->new_e == 0 || t->new_e == 15; }

static int16_t chip_sample(tms5220_t *t) {
    int16_t out = 0;
    int i;
    if (t->TALKD) {
        if (t->IP == 0 && t->PC == 12 && t->sub == 1) {
            t->IP = 0;
            parse_frame(t);
            if (t->new_e == 15) { t->TALK = t->SPEN = 0; fifo_status(t); }
            if ((!t->OLDP && new_unvoiced(t)) || (t->OLDP && !new_unvoiced(t)) ||
                (t->OLDE && !new_silence(t)) || (t->OLDP && new_silence(t)))
                t->inhibit = 1;
            else t->inhibit = 0;
        } else {
            int inh = t->inhibit && t->IP != 0;
            if (t->sub == 2) {
                int sh = t5220_interp[t->IP];
                switch (t->PC) {
                case 0:
                    if (t->IP == 0) t->pitch_zero = 0;
                    t->cur_e = (t->cur_e + ((((int)t5220_energy[t->new_e] - t->cur_e) * (1 - inh)) >> sh)) * (1 - t->zpar);
                    break;
                case 1:
                    t->cur_p = (t->cur_p + ((((int)t5220_pitch[t->new_p] - t->cur_p) * (1 - inh)) >> sh)) * (1 - t->zpar);
                    break;
                case 12: break;
                default: {
                    int k = t->PC - 2;
                    t->cur_k[k] = (t->cur_k[k] + ((((int)t5220_k[k][t->new_k[k]] - t->cur_k[k]) * (1 - inh)) >> sh)) *
                                  (1 - (k < 4 ? t->zpar : t->uv_zpar));
                    break;
                }
                }
            }
        }
        if (t->OLDP) t->exc = (t->rng & 1) ? ~0x3f : 0x40;
        else t->exc = t5220_chirp[t->pitch_count >= 51 ? 51 : t->pitch_count];
        for (i = 0; i < 20; i++) {
            int bit = ((t->rng >> 12) & 1) ^ ((t->rng >> 3) & 1) ^ ((t->rng >> 2) & 1) ^ (t->rng & 1);
            t->rng = ((t->rng << 1) | bit) & 0x1fff;
        }
        {
            int32_t s = lattice(t);
            while (s > 16383) s -= 32768;
            while (s < -16384) s += 32768;
            out = clip_analog(s);
        }
        t->sub++;
        if (t->sub == 2 && t->PC == 12) {
            if (t->IP == 7 && t->inhibit) t->pitch_zero = 1;
            if (t->IP == 7) {
                t->OLDE = new_silence(t);
                t->OLDP = new_unvoiced(t);
                if (!t->TALK && !t->SPEN) t->TALKD = t->TALK;
                t->TALKD = t->TALK;
                fifo_status(t);
                if (!t->TALK && t->SPEN) t->TALK = 1;
            }
            t->sub = 1; t->PC = 0; t->IP = (t->IP + 1) & 7;
        } else if (t->sub == 3) { t->sub = 1; t->PC++; }
        t->pitch_count++;
        if (t->pitch_count >= t->cur_p || t->pitch_zero) t->pitch_count = 0;
        t->pitch_count &= 0x1ff;
    } else {
        t->sub++;
        if (t->sub == 2 && t->PC == 12) {
            if (t->IP == 7) {
                t->TALKD = t->TALK;
                fifo_status(t);
                if (!t->TALK && t->SPEN) t->TALK = 1;
            }
            t->sub = 1; t->PC = 0; t->IP = (t->IP + 1) & 7;
        } else if (t->sub == 3) { t->sub = 1; t->PC++; }
    }
    return out;
}

void tms5220_run(tms5220_t *t, int clocks) {
    t->clk_acc += clocks;
    while (t->clk_acc >= 80) {
        t->clk_acc -= 80;
        t->last_s = t->cur_s;
        t->cur_s = chip_sample(t);
        /* host samples that fall between the previous and the current chip sample */
        {
            double chip_rate = (double)t->clock / 80.0;
            double step = chip_rate / (double)t->rate;
            while (t->phase < 1.0) {
                double f = t->phase;
                float v = (float)(t->last_s + (t->cur_s - t->last_s) * f) * (1.0f / 32768.0f);
                if (t->wr - t->rd < RING) t->ring[t->wr++ % RING] = v;
                t->phase += step;
            }
            t->phase -= 1.0;
        }
    }
}

int tms5220_avail(const tms5220_t *t) { return (int)(t->wr - t->rd); }
int tms5220_take(tms5220_t *t, float *out, int max) {
    int n = 0;
    while (n < max && t->rd != t->wr) out[n++] = t->ring[t->rd++ % RING];
    return n;
}
void tms5220_drop(tms5220_t *t) { t->rd = t->wr; }

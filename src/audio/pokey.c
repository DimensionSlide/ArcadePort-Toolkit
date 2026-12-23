/* Atari POKEY (Phase 13). See include/arcadeport/pokey.h. */
#include "arcadeport/pokey.h"

#include <stdlib.h>
#include <string.h>

enum { AUDCTL_15K = 0x01, AUDCTL_HP13 = 0x02, AUDCTL_HP24 = 0x04, AUDCTL_J34 = 0x08, AUDCTL_J12 = 0x10,
       AUDCTL_HI3 = 0x20, AUDCTL_HI1 = 0x40, AUDCTL_POLY9 = 0x80 };
enum { AUDC_NOPOLY5 = 0x80, AUDC_POLY4 = 0x40, AUDC_PURE = 0x20, AUDC_VOLONLY = 0x10 };
enum { RING = 8192 };

typedef struct pk_chan {
    uint8_t audf, audc;
    int cnt;        /* clock events left until the next borrow */
    int out;        /* square / poly output bit */
    int hp;         /* high-pass sample */
} pk_chan;

struct pokey {
    int clock, rate;
    pk_chan ch[4];
    uint8_t audctl, skctl, irqen, irqst;
    uint8_t p4, p5;                 /* poly4 / poly5 indexes */
    uint32_t l9, l17;               /* poly9 / poly17 states */
    int pre28, pre114;
    /* pots */
    pokey_pot_fn potfn;
    void *potctx;
    uint8_t allpot, potval[8], potlatch[8];
    int potgo, potcnt, potdiv;
    int potdone[8];
    /* audio */
    double phase, acc;
    int acc_n;
    float hp_prev_in, hp_prev_out;
    float ring[RING];
    unsigned rd, wr;
};

static uint8_t poly4[15], poly5[31];
static int poly_ready;

static void poly_init(void) {
    uint32_t l;
    int i;
    if (poly_ready) return;
    l = 0;
    for (i = 0; i < 15; i++) { l = (l << 1) | (~((l >> 2) ^ (l >> 3)) & 1); poly4[i] = (uint8_t)(l & 15); }
    l = 0;
    for (i = 0; i < 31; i++) { l = (l << 1) | (~((l >> 2) ^ (l >> 4)) & 1); poly5[i] = (uint8_t)(l & 31); }
    poly_ready = 1;
}
static uint32_t step17(uint32_t l) {
    uint32_t in8 = ((l >> 8) ^ (l >> 13)) & 1, in = l & 1;
    l >>= 1;
    l = (l & 0xff7fu) | (in8 << 7);
    return (in << 16) | l;
}
static uint32_t step9(uint32_t l) {
    uint32_t in = (l ^ (l >> 5)) & 1;
    return (l >> 1) | (in << 8);
}

pokey_t *pokey_create(int clock_hz, int sample_rate) {
    pokey_t *p = (pokey_t *)calloc(1, sizeof *p);
    if (!p) return NULL;
    poly_init();
    p->clock = clock_hz;
    p->rate = sample_rate > 0 ? sample_rate : 44100;
    pokey_reset(p);
    return p;
}
void pokey_destroy(pokey_t *p) { free(p); }
void pokey_set_pot(pokey_t *p, pokey_pot_fn fn, void *ctx) { p->potfn = fn; p->potctx = ctx; }
void pokey_set_sample_rate(pokey_t *p, int r) { p->rate = r > 0 ? r : 44100; }

static void reset_poly(pokey_t *p) {
    p->p4 = p->p5 = 0;
    p->l9 = step9(0x1ff);
    p->l17 = step17(0x1ffff);
}

void pokey_reset(pokey_t *p) {
    int i;
    pokey_pot_fn f = p->potfn; void *c = p->potctx;
    int clock = p->clock, rate = p->rate;
    memset(p, 0, sizeof *p);
    p->clock = clock; p->rate = rate; p->potfn = f; p->potctx = c;
    p->skctl = 3;
    for (i = 0; i < 4; i++) p->ch[i].cnt = 1;
    p->allpot = 0xff;
    reset_poly(p);
}

/* Opt-in power-on state used by the Centipede board: like MAME's pokey, SKCTL starts at 0 (poly counters held in reset)
   until the game writes it. The default (SKCTL = 3, counters running from power-on) is unchanged for every other board. */
void pokey_hold_reset(pokey_t *p) {
    p->skctl = 0;
    p->pre28 = p->pre114 = 0;
    reset_poly(p);
}

static int period(const pokey_t *p, int ch) {
    int hi;
    switch (ch) {
    case 0:
        if (p->audctl & AUDCTL_J12) return ((p->ch[1].audf << 8) | p->ch[0].audf) + ((p->audctl & AUDCTL_HI1) ? 7 : 1);
        return p->ch[0].audf + ((p->audctl & AUDCTL_HI1) ? 4 : 1);
    case 1: return p->ch[1].audf + 1;
    case 2:
        hi = (p->audctl & AUDCTL_HI3) != 0;
        if (p->audctl & AUDCTL_J34) return ((p->ch[3].audf << 8) | p->ch[2].audf) + (hi ? 7 : 1);
        return p->ch[2].audf + (hi ? 4 : 1);
    default: return p->ch[3].audf + 1;
    }
}
int pokey_channel_period(const pokey_t *p, int ch) { return period(p, ch); }
uint32_t pokey_poly17(const pokey_t *p) { return p->l17; }

static void potgo(pokey_t *p) {
    int i;
    p->allpot = 0;
    p->potcnt = 0; p->potdiv = 0; p->potgo = 1;
    for (i = 0; i < 8; i++) {
        int v = p->potfn ? p->potfn(p->potctx, i) : 228;
        if (v >= 228) v = 228;
        if (v < 0) v = 0;
        p->potval[i] = (uint8_t)v;
        p->potdone[i] = 0;
        if (v == 0) { p->allpot |= (uint8_t)(1 << i); p->potdone[i] = 1; p->potlatch[i] = 0; }
    }
}

static void pot_step(pokey_t *p) {
    int i;
    if (!p->potgo) return;
    p->potcnt++;
    for (i = 0; i < 8; i++) {
        if (!p->potdone[i] && (p->potval[i] < p->potcnt || p->potcnt >= 228)) {
            p->potdone[i] = 1;
            p->potlatch[i] = (uint8_t)(p->potcnt > 228 ? 228 : p->potcnt);
            p->allpot |= (uint8_t)(1 << i);
        }
    }
    if (p->potcnt >= 228) p->potgo = 0;
}

void pokey_write(pokey_t *p, int reg, uint8_t d) {
    int i;
    switch (reg & 15) {
    case 0: p->ch[0].audf = d; break;
    case 1: p->ch[0].audc = d; break;
    case 2: p->ch[1].audf = d; break;
    case 3: p->ch[1].audc = d; break;
    case 4: p->ch[2].audf = d; break;
    case 5: p->ch[2].audc = d; break;
    case 6: p->ch[3].audf = d; break;
    case 7: p->ch[3].audc = d; break;
    case 8: p->audctl = d; break;
    case 9: for (i = 0; i < 4; i++) p->ch[i].cnt = period(p, i); break;       /* STIMER */
    case 10: p->irqst &= (uint8_t)~0x00; break;                                /* SKREST */
    case 11: potgo(p); break;
    case 14: p->irqen = d; p->irqst &= d; break;
    case 15:
        p->skctl = d;
        if ((d & 3) == 0) { reset_poly(p); p->pre28 = p->pre114 = 0; }
        break;
    default: break;
    }
}

uint8_t pokey_read(pokey_t *p, int reg) {
    int r = reg & 15;
    if (r < 8) return p->potdone[r] ? p->potlatch[r] : (uint8_t)(p->potgo ? p->potcnt : 0);
    switch (r) {
    case 8: return (uint8_t)(p->allpot ^ 0xff);
    case 10: return (p->audctl & AUDCTL_POLY9) ? (uint8_t)(p->l9 & 0xff) : (uint8_t)((p->l17 >> 8) & 0xff);
    case 14: return (uint8_t)~p->irqst;
    case 15: return 0xff;
    default: return 0xff;
    }
}

int pokey_irq(const pokey_t *p) { return (p->irqst & p->irqen) != 0; }

static void process(pokey_t *p, int c) {
    pk_chan *ch = &p->ch[c];
    if ((ch->audc & AUDC_NOPOLY5) || (poly5[p->p5] & 1)) {
        if (ch->audc & AUDC_PURE) ch->out ^= 1;
        else if (ch->audc & AUDC_POLY4) ch->out = poly4[p->p4] & 1;
        else if (p->audctl & AUDCTL_POLY9) ch->out = (int)(p->l9 & 1);
        else ch->out = (int)(p->l17 & 1);
    }
}

static void borrow(pokey_t *p, int c) {
    p->ch[c].cnt = period(p, c);
    switch (c) {
    case 0:
        if (p->irqen & 1) p->irqst |= 1;
        if (!(p->audctl & AUDCTL_J12)) process(p, 0);
        break;
    case 1:
        if (p->irqen & 2) p->irqst |= 2;
        process(p, 1);
        break;
    case 2:
        if (!(p->audctl & AUDCTL_J34)) process(p, 2);
        if (p->audctl & AUDCTL_HP13) p->ch[0].hp = p->ch[0].out;
        break;
    default:
        if (p->irqen & 4) p->irqst |= 4;
        process(p, 3);
        if (p->audctl & AUDCTL_HP24) p->ch[1].hp = p->ch[1].out;
        break;
    }
}

static inline float level(const pokey_t *p) {
    int i, sum = 0;
    for (i = 0; i < 4; i++) {
        const pk_chan *ch = &p->ch[i];
        int o = ch->out;
        if (i == 0 && (p->audctl & AUDCTL_HP13)) o ^= ch->hp;
        if (i == 1 && (p->audctl & AUDCTL_HP24)) o ^= ch->hp;
        if (i == 0 && (p->audctl & AUDCTL_J12)) continue;
        if (i == 2 && (p->audctl & AUDCTL_J34)) continue;
        if (o || (ch->audc & AUDC_VOLONLY)) sum += ch->audc & 15;
    }
    return (float)sum;
}

void pokey_run(pokey_t *p, int clocks) {
    while (clocks-- > 0) {
        int base_tick = 0, t28 = 0, t114 = 0;
        if (!(p->skctl & 3)) {                 /* reset: no counting */
            p->acc += 0; p->acc_n++;
        } else {
            if (++p->p4 >= 15) p->p4 = 0;
            if (++p->p5 >= 31) p->p5 = 0;
            p->l9 = step9(p->l9);
            p->l17 = step17(p->l17);
            if (++p->pre28 >= 28) { p->pre28 = 0; t28 = 1; }
            if (++p->pre114 >= 114) { p->pre114 = 0; t114 = 1; }
            base_tick = (p->audctl & AUDCTL_15K) ? t114 : t28;
            if (t114 && ++p->potdiv >= 1) { p->potdiv = 0; pot_step(p); }
            /* channel 1 / 3 clocks */
            if ((p->audctl & AUDCTL_HI1) || base_tick) {
                if (--p->ch[0].cnt <= 0) {
                    if (p->audctl & AUDCTL_J12) { p->ch[0].cnt = period(p, 0); if (p->irqen & 1) p->irqst |= 1; borrow(p, 1); p->ch[1].cnt = period(p, 1); }
                    else borrow(p, 0);
                }
            }
            if ((p->audctl & AUDCTL_HI3) || base_tick) {
                if (--p->ch[2].cnt <= 0) {
                    if (p->audctl & AUDCTL_J34) { p->ch[2].cnt = period(p, 2); borrow(p, 3); p->ch[3].cnt = period(p, 3); borrow(p, 2); }
                    else borrow(p, 2);
                }
            }
            if (base_tick) {
                if (!(p->audctl & AUDCTL_J12) && --p->ch[1].cnt <= 0) borrow(p, 1);
                if (!(p->audctl & AUDCTL_J34) && --p->ch[3].cnt <= 0) borrow(p, 3);
            }
        }
        p->acc += level(p);
        p->acc_n++;
        p->phase += p->rate;
        if (p->phase >= p->clock) {
            float v = (float)(p->acc / (p->acc_n ? p->acc_n : 1)) * (1.0f / 60.0f);
            float o = v - p->hp_prev_in + 0.9995f * p->hp_prev_out;     /* DC blocker (about 3.5 Hz) */
            p->hp_prev_in = v; p->hp_prev_out = o;
            p->phase -= p->clock; p->acc = 0; p->acc_n = 0;
            if (p->wr - p->rd < RING) p->ring[p->wr++ % RING] = o;
        }
    }
}

int pokey_avail(const pokey_t *p) { return (int)(p->wr - p->rd); }
int pokey_take(pokey_t *p, float *out, int max) {
    int n = 0;
    while (n < max && p->rd != p->wr) out[n++] = p->ring[p->rd++ % RING];
    return n;
}
void pokey_drop(pokey_t *p) { p->rd = p->wr; }

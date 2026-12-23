/* Atari vector boards (Phase 13): Asteroids, Tempest, Star Wars. See atarivec.h. */
#include "arcadeport/boards/atarivec.h"
#include "arcadeport/avgdvg.h"
#include "arcadeport/boards/atari_mathbox.h"
#include "arcadeport/m6502.h"
#include "arcadeport/m6809.h"
#include "arcadeport/pokey.h"
#include "arcadeport/tms5220.h"
#include "arcadeport/vector.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct av_rom { const char *name; uint8_t region; uint16_t addr, size; uint32_t crc; } av_rom;
typedef struct av_set { const char *set, *parent, *title; int kind; int first, count; } av_set;
#include "atarivec_sets.inc"

enum { RG_MAIN = 0, RG_VROM = 1, RG_SND = 2, RG_PROM = 3, RG_MATRIX = 4 };
enum { CPU_HZ = 1512000, PERIOD = 6144 };
#define AQ 65536

/* ------------------------------------------------------------ Asteroids discrete sound */

typedef struct ast_ev { uint32_t at; uint8_t type; uint8_t val; } ast_ev;
enum { EV_SAUCER, EV_SAUCER_FIRE, EV_SAUCER_SEL, EV_THRUST, EV_SHIP_FIRE, EV_LIFE, EV_THUMP, EV_EXPLODE, EV_NOISE_RESET };

typedef struct ast_snd {
    int saucer_en, saucer_fire_en, saucer_sel, thrust_en, ship_fire_en, life_en;
    int thump_en, thump_data, expl_vol, expl_div;
    double warble, saucer_ph, thump_ph, life_ph, fire_t, fire_ph, sfire_t, sfire_ph;
    double thump_lp, expl_lp, thrust1, thrust2, hp_x, hp_y;
    double thrust_gain;
    uint32_t lfsr;
    double noise_acc, expl_acc;
    int noise_bit, expl_hold;
    uint32_t cycles_pending;
} ast_snd;

static double lp_step(double *y, double x, double fc, double dt) {
    double a = dt / (dt + 1.0 / (6.283185307179586 * fc));
    *y += a * (x - *y);
    return *y;
}

static void ast_noise_clock(ast_snd *s) {
    uint32_t fb = ~((s->lfsr >> 6) ^ (s->lfsr >> 14)) & 1u;
    s->lfsr = ((s->lfsr << 1) | fb) & 0xffffu;
    s->noise_bit = (int)fb;
}

/* One internal sample (dt seconds); the output is in the units of the original mixer (loudest source 1000). */
static double ast_sample(ast_snd *s, double dt) {
    double out = 0, v;
    /* noise: 12 kHz LFSR */
    s->noise_acc += dt * 12000.0;
    while (s->noise_acc >= 1.0) { s->noise_acc -= 1.0; ast_noise_clock(s); s->expl_acc += 1.0; if (s->expl_acc >= (double)s->expl_div) { s->expl_acc -= (double)s->expl_div; s->expl_hold = s->noise_bit; } }
    /* thump: 555 VCO fed by a 4 bit ladder DAC, low-passed at 480 Hz */
    if (s->thump_en) {
        double g = 1.0 / 6800 + 1.0 / 47000, sum = 4.3 / 6800, vdac, cur, tch, tdis = 0.00274, per, duty;
        static const double rr[4] = {220e3, 100e3, 47e3, 22e3};
        int i;
        for (i = 0; i < 4; i++) { g += 1.0 / rr[i]; if (s->thump_data & (1 << i)) sum += 3.5 / rr[i]; }
        vdac = sum / g;
        cur = (5.0 - 0.8 - vdac) / 22000.0;
        if (cur < 5e-6) cur = 5e-6;
        tch = 0.22e-6 * (5.0 / 3.0) / cur * 1.5;   /* period calibrated against the MAME discrete model */
        tdis *= 1.5;
        per = tch + tdis; duty = tch / per;
        s->thump_ph += dt / per; if (s->thump_ph >= 1.0) s->thump_ph -= 1.0;
        v = (s->thump_ph < duty ? 1.0 - duty : -duty) * 150.0;
    } else v = 0;
    out += lp_step(&s->thump_lp, v, 480.0, dt);
    /* saucer: slow triangle warble (5.75 / 8.25 Hz) sweeping a triangle carrier */
    if (s->saucer_en) {
        double wr = s->saucer_sel ? 5.75 : 8.25, tri, f, t2;
        s->warble += dt * wr; s->warble -= floor(s->warble);
        tri = (s->warble < 0.5 ? s->warble * 2.0 : 2.0 - s->warble * 2.0);
        f = tri * 920.0 + 750.0 - (s->saucer_sel ? 250.0 : 0.0);
        s->saucer_ph += dt * f; s->saucer_ph -= floor(s->saucer_ph);
        t2 = (s->saucer_ph < 0.5 ? s->saucer_ph * 4.0 - 1.0 : 3.0 - s->saucer_ph * 4.0);
        out += t2 * 38.0;
    } else s->warble = 0;
    /* ship fire / saucer fire: falling square zaps with decaying level */
    if (s->ship_fire_en) {
        double f = 820.0 - (820.0 - 110.0) / 0.28 * s->fire_t, amp, duty;
        if (f < 110.0) f = 110.0;
        amp = 7.0 + 46.0 * exp(-s->fire_t / 0.081);
        duty = (4500.0 / f + 67.0) / 100.0; if (duty > 0.95) duty = 0.95;
        s->fire_ph += dt * f; s->fire_ph -= floor(s->fire_ph);
        out += (s->fire_ph < duty ? 1.0 - duty : -duty) * amp;
        s->fire_t += dt;
    } else { s->fire_t = 0; s->fire_ph = 0; }
    if (s->saucer_fire_en) {
        double f = 830.0 - (830.0 - 630.0) / 0.28 * s->sfire_t, amp, duty;
        if (f < 630.0) f = 630.0;
        amp = 7.0 + 42.5 * exp(-s->sfire_t / 0.3);
        duty = (4500.0 / f + 67.0) / 100.0; if (duty > 0.95) duty = 0.95;
        s->sfire_ph += dt * f; s->sfire_ph -= floor(s->sfire_ph);
        out += (s->sfire_ph < duty ? 1.0 - duty : -duty) * amp;
        s->sfire_t += dt;
    } else { s->sfire_t = 0; s->sfire_ph = 0; }
    /* extra ship: 3 kHz tone */
    if (s->life_en) { s->life_ph += dt * 3000.0; s->life_ph -= floor(s->life_ph); out += (s->life_ph < 0.5 ? 50.0 : -50.0); }
    /* thrust rumble: noise through 72 Hz / 160 Hz low-passes */
    {
        double n = s->thrust_en ? (s->noise_bit ? 0.5 : -0.5) : 0.0;
        double a = lp_step(&s->thrust1, n, 72.0, dt);
        out += lp_step(&s->thrust2, a, 160.0, dt) * s->thrust_gain;
    }
    /* explosion: sample-and-hold noise scaled by the volume, low-passed at 52 Hz */
    v = (double)s->expl_hold * (double)s->expl_vol * (1000.0 / 15.0) * 0.5;
    out += lp_step(&s->expl_lp, v, 52.0, dt);
    /* DC blocker (the original mixes a DC offset that the speaker would not pass) */
    {
        double y = out - s->hp_x + (1.0 - 6.283185307179586 * 12.0 * dt) * s->hp_y;
        s->hp_x = out; s->hp_y = y;
        return y;
    }
}

static void ast_snd_init(ast_snd *s) {
    ast_snd t;
    int i;
    double dt = 1.0 / 44100.0 / 4.0, sum = 0;
    memset(s, 0, sizeof *s);
    s->expl_div = 12; s->thrust_gain = 1.0;
    /* normalise the thrust rumble to a fixed RMS (600 is the thrust weight of the original mixer) */
    t = *s; t.thrust_en = 1; t.thrust_gain = 1.0;
    for (i = 0; i < 400000; i++) {
        double a, y;
        t.noise_acc += dt * 12000.0;
        while (t.noise_acc >= 1.0) { t.noise_acc -= 1.0; ast_noise_clock(&t); }
        a = lp_step(&t.thrust1, t.noise_bit ? 0.5 : -0.5, 72.0, dt);
        y = lp_step(&t.thrust2, a, 160.0, dt);
        if (i > 20000) sum += y * y;
    }
    s->thrust_gain = 150.0 / sqrt(sum / 380000.0);
}

/* ------------------------------------------------------------ board */

typedef struct riot6532 {
    uint8_t ram[128];
    uint8_t out_a, ddr_a, out_b, ddr_b;
    uint8_t pin_a;                  /* external levels on PA6 / PA7 */
    int shift, timer_irq_en, timer_flag, pa7_flag, pa7_irq_en, pa7_pos;
    uint64_t expire;
    int active;
} riot6532;

typedef struct earom_t { uint8_t rom[64]; int addr, data, ctl, ck; } earom_t;
enum { EA_C1 = 1, EA_C2 = 2, EA_CS1 = 4 };

struct atarivec {
    int id, kind, loaded;
    const av_set *set;
    m6502 cpu;
    m6809 mcpu, scpu;
    uint8_t mem[0x10000];
    uint8_t bank1[0x2000];
    uint8_t srom[0x10000];
    uint8_t prom[256];
    uint8_t mprom[4096];
    uint8_t sram[0x2800];
    uint8_t asram[2][0x100];
    int ramsel, bank, irq_state;
    uint8_t colorram[16];
    vgen_t *vg;
    vec_view *vec;
    vg_list view;
    uint32_t pix[ATARIVEC_W * ATARIVEC_H];
    int w, h;
    pokey_t *pokey[4];
    tms5220_t *tms;
    tempest_mathbox tmb;
    sw_matrix swm;
    riot6532 riot;
    earom_t earom;
    uint8_t novram[256], novram_store[256];
    int soundlatch, mainlatch, sl_pend, ml_pend, adc_ch;
    uint8_t outlatch;
    int player_select;
    /* inputs */
    atarivec_controls in;
    int spin_pos;
    /* timing */
    uint64_t period_end, pk_last, snd_pk_last;
    uint64_t tms_acc;
    unsigned long frames, coins, sndw;
    int coin_prev[3];
    /* audio */
    int audio_rate;
    int16_t aq[AQ];
    unsigned ard, awr;
    ast_snd ast;
    ast_ev ev[2048];
    int nev;
    uint64_t frame_start;
    double samp_carry;
    char log[2048];
};

static const av_set *setp(int id) { return atarivec_is_machine(id) ? &av_sets[id - ATARIVEC_FIRST] : NULL; }
int atarivec_set_count(void) { return AV_NSETS; }
int atarivec_is_machine(int id) { return id >= ATARIVEC_FIRST && id < ATARIVEC_FIRST + AV_NSETS; }
const char *atarivec_set_name(atarivec_machine m) { const av_set *s = setp(m); return s ? s->set : ""; }
const char *atarivec_parent_name(atarivec_machine m) { const av_set *s = setp(m); return s ? s->parent : ""; }
const char *atarivec_title(atarivec_machine m) { const av_set *s = setp(m); return s ? s->title : ""; }
int atarivec_kind(atarivec_machine m) { const av_set *s = setp(m); return s ? s->kind : 0; }
int atarivec_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < AV_NSETS; i++)
        if (strcmp(av_sets[i].set, name) == 0) return ATARIVEC_FIRST + i;
    return 0;
}

static void blog(atarivec_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *atarivec_load_log(const atarivec_t *b) { return b->log; }

/* ------------------------------------------------------------ zip */

typedef struct zent { uint32_t crc, size, csize, local; uint16_t method, flags; } zent;
static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int zip_list(const uint8_t *zip, size_t n, zent **out, int *count) {
    size_t i;
    const uint8_t *eocd = NULL;
    uint32_t cd;
    uint16_t entries, e;
    zent *list;
    int k = 0;
    if (!zip || n < 22) return -1;
    for (i = n - 22 + 1; i-- > 0 && n - i <= 22 + 65535;)
        if (ru32(zip + i) == 0x06054b50u) { eocd = zip + i; break; }
    if (!eocd) return -1;
    entries = ru16(eocd + 10);
    cd = ru32(eocd + 16);
    list = (zent *)calloc(entries ? entries : 1, sizeof *list);
    if (!list) return -1;
    for (e = 0; e < entries; e++) {
        uint16_t nl, xl, cl;
        const uint8_t *h;
        if ((uint64_t)cd + 46 > n) break;
        h = zip + cd;
        if (ru32(h) != 0x02014b50u) break;
        nl = ru16(h + 28); xl = ru16(h + 30); cl = ru16(h + 32);
        if ((uint64_t)cd + 46 + nl > n) break;
        if (!(nl && h[46 + nl - 1] == '/')) {
            list[k].flags = ru16(h + 8);
            list[k].method = ru16(h + 10);
            list[k].crc = ru32(h + 16);
            list[k].csize = ru32(h + 20);
            list[k].size = ru32(h + 24);
            list[k].local = ru32(h + 42);
            k++;
        }
        cd += 46u + nl + xl + cl;
    }
    *out = list;
    *count = k;
    return 0;
}



static const zent *zip_find(const zent *l, int n, uint32_t crc, uint32_t size) {
    int i;
    for (i = 0; i < n; i++)
        if (l[i].crc == crc && l[i].size == size && !(l[i].flags & 1)) return &l[i];
    return NULL;
}

static int inflate_raw(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn) {
    z_stream zs;
    int rc;
    memset(&zs, 0, sizeof zs);
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -1;
    zs.next_in = (Bytef *)src; zs.avail_in = (uInt)sn;
    zs.next_out = dst; zs.avail_out = (uInt)dn;
    rc = inflate(&zs, Z_FINISH);
    inflateEnd(&zs);
    return (rc == Z_STREAM_END && zs.total_out == dn) ? 0 : -1;
}

static int set_present(const av_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const av_rom *r = &av_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int atarivec_zip_set_ok(atarivec_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!atarivec_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int atarivec_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < AV_NSETS && k < max; i++)
        if (set_present(&av_sets[i], l, n)) ids[k++] = ATARIVEC_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ audio plumbing */

static void aq_push(atarivec_t *b, double v) {
    int s;
    /* soft limiter above 24000 so loud effects never hard-clip */
    if (v > 24000.0) v = 24000.0 + 8767.0 * tanh((v - 24000.0) / 8767.0);
    else if (v < -24000.0) v = -24000.0 - 8767.0 * tanh((-v - 24000.0) / 8767.0);
    s = (int)lrint(v);
    if (s > 32767) s = 32767;
    if (s < -32768) s = -32768;
    b->aq[b->awr++ & (AQ - 1)] = (int16_t)s;
}

static uint64_t pk_now(const atarivec_t *b) { return b->kind == ATARIVEC_STARWARS ? b->scpu.cycles : b->cpu.cycles; }

static void sync_audio(atarivec_t *b) {
    uint64_t now = pk_now(b);
    int d, i;
    if (b->kind == ATARIVEC_ASTEROIDS || now <= b->pk_last) return;
    d = (int)(now - b->pk_last);
    b->pk_last = now;
    for (i = 0; i < (b->kind == ATARIVEC_TEMPEST ? 2 : 4); i++) pokey_run(b->pokey[i], d);
    if (b->tms) {
        b->tms_acc += (uint64_t)d * 4u;
        if (b->tms_acc >= 9) { tms5220_run(b->tms, (int)(b->tms_acc / 9)); b->tms_acc %= 9; }
    }
}

/* Mixes whatever the chips produced since the last call into the 44.1 kHz queue. */
static void mix_chips(atarivec_t *b) {
    float tmp[4][2048];
    float tt[2048];
    int n, i, k, np = b->kind == ATARIVEC_TEMPEST ? 2 : 4;
    double pg = b->kind == ATARIVEC_TEMPEST ? 0.5 : 0.2;
    n = pokey_avail(b->pokey[0]);
    for (i = 1; i < np; i++) { int a = pokey_avail(b->pokey[i]); if (a < n) n = a; }
    if (n > 2048) n = 2048;
    for (i = 0; i < np; i++) pokey_take(b->pokey[i], tmp[i], n);
    for (i = 0; i < np; i++) { int extra = pokey_avail(b->pokey[i]); (void)extra; }
    if (b->tms) {
        int tn = tms5220_avail(b->tms);
        if (tn > n) tn = n;
        memset(tt, 0, sizeof tt);
        tms5220_take(b->tms, tt, tn);
        /* if the speech chip produced fewer samples than the pokeys keep the rest silent */
    }
    for (k = 0; k < n; k++) {
        double v = 0;
        for (i = 0; i < np; i++) v += tmp[i][k];
        v *= pg;
        if (b->tms) v += tt[k] * 0.5;
        aq_push(b, v * (b->kind == ATARIVEC_TEMPEST ? 128000.0 : 35000.0));
    }
}

/* ------------------------------------------------------------ 6532 RIOT (Star Wars sound board) */

static void riot_pa6(atarivec_t *b, int lvl) { b->riot.pin_a = (uint8_t)((b->riot.pin_a & ~0x40) | (lvl ? 0x40 : 0)); }
static void riot_pa7(atarivec_t *b, int lvl) {
    riot6532 *r = &b->riot;
    int old = (r->pin_a >> 7) & 1;
    r->pin_a = (uint8_t)((r->pin_a & ~0x80) | (lvl ? 0x80 : 0));
    if (lvl != old && (lvl ? r->pa7_pos : !r->pa7_pos)) r->pa7_flag = 1;
}
static void riot_tick(atarivec_t *b) {
    riot6532 *r = &b->riot;
    if (r->active && b->scpu.cycles >= r->expire) { r->timer_flag = 1; r->active = 0; }
}
static int riot_irq(atarivec_t *b) {
    riot6532 *r = &b->riot;
    riot_tick(b);
    return (r->timer_flag && r->timer_irq_en) || (r->pa7_flag && r->pa7_irq_en);
}
static void riot_pa_out(atarivec_t *b, uint8_t old_pins) {
    riot6532 *r = &b->riot;
    uint8_t pins = (uint8_t)((r->out_a & r->ddr_a) | ~r->ddr_a);
    sync_audio(b);
    if ((pins ^ old_pins) & 1) tms5220_wsq_w(b->tms, pins & 1);
    if ((pins ^ old_pins) & 2) tms5220_rsq_w(b->tms, (pins >> 1) & 1);
}
static uint8_t riot_pins_a(atarivec_t *b) {
    riot6532 *r = &b->riot;
    uint8_t in = (uint8_t)(0x3b | r->pin_a);
    if (tms5220_readyq_r(b->tms)) in |= 0x04;
    return (uint8_t)((r->out_a & r->ddr_a) | (in & ~r->ddr_a));
}
static uint8_t riot_read(atarivec_t *b, int off) {
    riot6532 *r = &b->riot;
    uint64_t now = b->scpu.cycles;
    uint8_t v;
    riot_tick(b);
    if (!(off & 4)) {
        switch (off & 3) {
        case 0: return riot_pins_a(b);
        case 1: return r->ddr_a;
        case 2:
            sync_audio(b);
            return (uint8_t)((r->out_b & r->ddr_b) | (tms5220_status_r(b->tms) & ~r->ddr_b));
        default: return r->ddr_b;
        }
    }
    if (off & 1) {
        v = (uint8_t)((r->timer_flag ? 0x80 : 0) | (r->pa7_flag ? 0x40 : 0));
        r->pa7_flag = 0;
        return v;
    }
    r->timer_irq_en = (off & 8) != 0;
    if (r->active) v = (uint8_t)((r->expire - now - 1) >> r->shift);
    else v = (uint8_t)(0xff - ((now - r->expire) & 0xff));
    r->timer_flag = 0;
    return v;
}
static void riot_write(atarivec_t *b, int off, uint8_t d) {
    riot6532 *r = &b->riot;
    static const int sh[4] = {0, 3, 6, 10};
    uint8_t old = (uint8_t)((r->out_a & r->ddr_a) | ~r->ddr_a);
    if (!(off & 4)) {
        switch (off & 3) {
        case 0: r->out_a = d; riot_pa_out(b, old); break;
        case 1: r->ddr_a = d; riot_pa_out(b, old); break;
        case 2: r->out_b = d; sync_audio(b); tms5220_data_w(b->tms, (uint8_t)((r->out_b & r->ddr_b) | ~r->ddr_b)); break;
        default: r->ddr_b = d; sync_audio(b); tms5220_data_w(b->tms, (uint8_t)((r->out_b & r->ddr_b) | ~r->ddr_b)); break;
        }
        return;
    }
    if (off & 0x10) {
        r->shift = sh[off & 3];
        r->timer_irq_en = (off & 8) != 0;
        r->timer_flag = 0;
        r->active = 1;
        r->expire = b->scpu.cycles + ((uint64_t)d << r->shift) + 1;
    } else {
        r->pa7_pos = off & 1;
        r->pa7_irq_en = (off & 2) != 0;
    }
}

/* ------------------------------------------------------------ Tempest EAROM (ER2055) */

static void earom_update(earom_t *e) {
    switch (e->ctl & (EA_C1 | EA_C2)) {
    case 0: e->rom[e->addr] &= (uint8_t)e->data; break;
    case EA_C2: e->rom[e->addr] = 0xff; break;
    default: break;
    }
}
static void earom_control(earom_t *e, uint8_t d) {
    int n = ((d >> 3) & 1 ? EA_CS1 : 0) | ((d >> 2) & 1 ? 0 : EA_C1) | ((d >> 1) & 1 ? EA_C2 : 0);
    int ck = d & 1, old = e->ctl;
    e->ctl = n;
    if ((n & EA_CS1) && n != old) earom_update(e);
    if ((n & EA_CS1) && e->ck && !ck && (n & EA_C1)) e->data = e->rom[e->addr];
    e->ck = ck;
}

/* ------------------------------------------------------------ buses */

static int vg_done(atarivec_t *b) { return vg_halted(b->vg, b->kind == ATARIVEC_STARWARS ? b->mcpu.cycles * 8u : b->cpu.cycles * 8u); }

static uint8_t vg_rd(void *ctx, uint32_t a) {
    atarivec_t *b = (atarivec_t *)ctx;
    return b->mem[a & (b->kind == ATARIVEC_ASTEROIDS ? 0x7fffu : 0xffffu)];
}

static void ast_event(atarivec_t *b, int type, int val) {
    if (b->nev < (int)(sizeof b->ev / sizeof b->ev[0])) {
        ast_ev *e = &b->ev[b->nev++];
        e->at = (uint32_t)(b->cpu.cycles - b->frame_start);
        e->type = (uint8_t)type;
        e->val = (uint8_t)val;
    }
    b->sndw++;
}

/* ---- Asteroids */
static uint8_t ast_rd(void *ctx, uint16_t a) {
    atarivec_t *b = (atarivec_t *)ctx;
    a &= 0x7fff;
    if (a < 0x200) return b->mem[a];
    if (a < 0x300) return b->asram[b->ramsel][a - 0x200];
    if (a < 0x400) return b->asram[!b->ramsel][a - 0x300];
    if (a >= 0x2000 && a < 0x2008) {
        int raw = ((b->cpu.cycles & 0x100) ? 0x02 : 0) | (vg_done(b) ? 0 : 0x04) | (b->in.btn[2] ? 0x08 : 0) | (b->in.btn[0] ? 0x10 : 0);
        return (raw >> (a & 7)) & 1 ? 0x80 : 0x7f;
    }
    if (a >= 0x2400 && a < 0x2408) {
        int raw = (b->in.coin[0] ? 1 : 0) | (b->in.coin[1] ? 2 : 0) | (b->in.coin[2] ? 4 : 0) | (b->in.start[0] ? 8 : 0) |
                  (b->in.start[1] ? 0x10 : 0) | (b->in.btn[1] ? 0x20 : 0) | (b->in.right ? 0x40 : 0) | (b->in.left ? 0x80 : 0);
        return (raw >> (a & 7)) & 1 ? 0x80 : 0x7f;
    }
    if (a >= 0x2800 && a < 0x2804) {
        static const uint8_t dsw = 0x84;   /* English, 3 ships, 1 coin 1 play */
        int s = a & 3;
        int za = (dsw >> (6 - 2 * s)) & 1, zb = (dsw >> (7 - 2 * s)) & 1;
        return (uint8_t)(0xfc | (zb << 1) | za);
    }
    if ((a >= 0x4000 && a < 0x4800) || (a >= 0x5000 && a < 0x5800) || a >= 0x6800) return b->mem[a];
    return 0;
}
static void ast_wr(void *ctx, uint16_t a, uint8_t d) {
    atarivec_t *b = (atarivec_t *)ctx;
    a &= 0x7fff;
    if (a < 0x200) { b->mem[a] = d; return; }
    if (a < 0x300) { b->asram[b->ramsel][a - 0x200] = d; return; }
    if (a < 0x400) { b->asram[!b->ramsel][a - 0x300] = d; return; }
    if (a >= 0x4000 && a < 0x4800) { b->mem[a] = d; return; }
    switch (a) {
    case 0x3000: vg_go_w(b->vg); break;
    case 0x3200: b->ramsel = (d >> 2) & 1; break;
    case 0x3600:
        ast_event(b, EV_EXPLODE, d);
        break;
    case 0x3a00: ast_event(b, EV_THUMP, d); break;
    case 0x3e00: ast_event(b, EV_NOISE_RESET, 0); break;
    default:
        if (a >= 0x3c00 && a < 0x3c08) {
            static const uint8_t ty[6] = {EV_SAUCER, EV_SAUCER_FIRE, EV_SAUCER_SEL, EV_THRUST, EV_SHIP_FIRE, EV_LIFE};
            if ((a & 7) < 6) ast_event(b, ty[a & 7], (d >> 7) & 1);
        }
        break;
    }
}

/* ---- Tempest */
static int tmp_pot(void *ctx, int pot);
typedef struct potctx { atarivec_t *b; int idx; } potctx;
static potctx potctxs[2];

static uint8_t tmp_in1(const atarivec_t *b) { return (uint8_t)(0xf0 | (b->spin_pos & 15)); }
static uint8_t tmp_in2(const atarivec_t *b) {
    return (uint8_t)(0x87 | (b->in.btn[1] ? 0 : 0x08) | (b->in.btn[0] ? 0 : 0x10) | (b->in.start[0] ? 0 : 0x20) | (b->in.start[1] ? 0 : 0x40));
}
static int tmp_pot(void *ctx, int pot) {
    potctx *p = (potctx *)ctx;
    uint8_t v = p->idx == 0 ? tmp_in1(p->b) : tmp_in2(p->b);
    return (v & (1 << pot)) ? 0 : 228;
}

static uint8_t tmp_rd(void *ctx, uint16_t a) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a < 0x800 || (a >= 0x2000 && a < 0x4000) || a >= 0x9000) return b->mem[a];
    switch (a) {
    case 0x0c00:
        return (uint8_t)(0x3f & ~((b->in.coin[2] ? 1 : 0) | (b->in.coin[1] ? 2 : 0) | (b->in.coin[0] ? 4 : 0))) |
               (uint8_t)(vg_done(b) ? 0x40 : 0) | (uint8_t)((b->cpu.cycles & 0x100) ? 0x80 : 0);
    case 0x0d00: return 0x00;
    case 0x0e00: return 0x00;
    case 0x6040: return 0;
    case 0x6050: return (uint8_t)b->earom.data;
    case 0x6060: return tempest_mathbox_lo(&b->tmb);
    case 0x6070: return tempest_mathbox_hi(&b->tmb);
    default: break;
    }
    if (a >= 0x60c0 && a < 0x60e0) { sync_audio(b); return pokey_read(b->pokey[(a >> 4) & 1], a & 15); }
    return 0;
}
static void tmp_wr(void *ctx, uint16_t a, uint8_t d) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a < 0x800 || (a >= 0x2000 && a < 0x3000)) { b->mem[a] = d; return; }
    if (a >= 0x800 && a < 0x810) { b->colorram[a & 15] = d; vg_set_colorram(b->vg, b->colorram); return; }
    if (a >= 0x6000 && a < 0x6040) { b->earom.addr = a & 0x3f; b->earom.data = d; return; }
    if (a >= 0x6080 && a < 0x60a0) { tempest_mathbox_go(&b->tmb, a - 0x6080, d); return; }
    if (a >= 0x60c0 && a < 0x60e0) { sync_audio(b); pokey_write(b->pokey[(a >> 4) & 1], a & 15, d); b->sndw++; return; }
    switch (a) {
    case 0x4000: vg_set_flip(b->vg, (d >> 3) & 1, (d >> 4) & 1); break;
    case 0x4800: vg_go_w(b->vg); break;
    case 0x5000: b->cpu.irq = 0; break;
    case 0x5800: vg_reset_w(b->vg); break;
    case 0x6040: earom_control(&b->earom, d); break;
    case 0x60e0: b->player_select = (d & 4) != 0; break;
    default: break;
    }
}

/* ---- Star Wars main CPU */
static uint8_t sw_rd(void *ctx, uint16_t a) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a < 0x4300) return b->mem[a];
    if (a < 0x4400) {
        const atarivec_controls *c = &b->in;
        if (a < 0x4320) return (uint8_t)(0xdf & ~((c->coin[1] ? 1 : 0) | (c->coin[0] ? 2 : 0) | (c->service ? 0x10 : 0) |
                                               (c->btn[1] ? 0x40 : 0) | (c->btn[0] ? 0x80 : 0)));
        if (a < 0x4340) {
            uint64_t now = b->mcpu.cycles * 8u;
            return (uint8_t)(0x34 & ~((c->btn[3] ? 0x10 : 0) | (c->btn[2] ? 0x20 : 0))) | (uint8_t)(vg_done(b) ? 0x40 : 0) |
                   (uint8_t)(sw_matrix_busy(&b->swm, now) ? 0x80 : 0);
        }
        if (a < 0x4360) return 0x96;
        if (a < 0x4380) return 0x02;
        if (a < 0x43a0) return b->adc_ch == 0 ? (uint8_t)c->stick_y : b->adc_ch == 1 ? (uint8_t)c->stick_x : 0;
        return 0;
    }
    if (a == 0x4400) { b->ml_pend = 0; riot_pa6(b, 0); return (uint8_t)b->mainlatch; }
    if (a == 0x4401) return (uint8_t)((b->sl_pend ? 0x80 : 0) | (b->ml_pend ? 0x40 : 0));
    if (a >= 0x4500 && a < 0x4600) return (uint8_t)(b->novram[a & 0xff] | 0xf0);
    if (a == 0x4700 || a == 0x4701 || a == 0x4703) return sw_matrix_read(&b->swm, a - 0x4700);
    if (a >= 0x4800 && a < 0x5000) return b->mem[a];
    if (a >= 0x5000 && a < 0x6000) return b->swm.ram[a - 0x5000];
    if (a >= 0x6000 && a < 0x8000) return b->bank ? b->bank1[a - 0x6000] : b->mem[a];
    if (a >= 0x8000) return b->mem[a];
    return 0;
}
static void sw_wr(void *ctx, uint16_t a, uint8_t d) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a < 0x3000) { b->mem[a] = d; return; }
    if (a >= 0x4800 && a < 0x5000) { b->mem[a] = d; return; }
    if (a >= 0x5000 && a < 0x6000) { b->swm.ram[a - 0x5000] = d; return; }
    if (a >= 0x4500 && a < 0x4600) { b->novram[a & 0xff] = d & 0x0f; return; }
    if (a >= 0x4600 && a < 0x4620) { vg_go_w(b->vg); return; }
    if (a >= 0x4620 && a < 0x4640) { vg_reset_w(b->vg); return; }
    if (a >= 0x4660 && a < 0x4680) { b->mcpu.irq = 0; return; }
    if (a >= 0x4680 && a < 0x46a0 && (a & 0x18) == 0) {
        int q = a & 7, v = (d >> 7) & 1;
        if (q == 4) b->bank = v;
        if (q == 7 && !v && (b->outlatch & 0x80)) memcpy(b->novram, b->novram_store, 256);
        b->outlatch = (uint8_t)((b->outlatch & ~(1 << q)) | (v << q));
        return;
    }
    if (a >= 0x46a0 && a < 0x46c0) { memcpy(b->novram_store, b->novram, 256); return; }
    if (a >= 0x46c0 && a < 0x46c4) { b->adc_ch = a & 3; return; }
    if (a == 0x46e0) {
        uint64_t c = b->scpu.cycles;
        b->sl_pend = b->ml_pend = 0; riot_pa6(b, 0); riot_pa7(b, 0);
        m6809_reset(&b->scpu);
        b->scpu.cycles = c;
        return;
    }
    if (a >= 0x4700 && a < 0x4708) { sw_matrix_write(&b->swm, a - 0x4700, d, b->mcpu.cycles * 8u); return; }
    if (a == 0x4400) { b->soundlatch = d; b->sl_pend = 1; riot_pa7(b, 1); b->sndw++; return; }
}

/* ---- Star Wars sound CPU */
static uint8_t sws_rd(void *ctx, uint16_t a) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a >= 0x0800 && a < 0x1000) { b->sl_pend = 0; riot_pa7(b, 0); return (uint8_t)b->soundlatch; }
    if (a >= 0x1000 && a < 0x1080) return b->riot.ram[a & 0x7f];
    if (a >= 0x1080 && a < 0x10a0) return riot_read(b, a & 0x1f);
    if (a >= 0x2000 && a < 0x2800) return b->sram[a - 0x2000];
    if ((a >= 0x4000 && a < 0x8000) || a >= 0xb000) return b->srom[a];
    return 0;
}
static void sws_wr(void *ctx, uint16_t a, uint8_t d) {
    atarivec_t *b = (atarivec_t *)ctx;
    if (a < 0x0800) { b->mainlatch = d; b->ml_pend = 1; riot_pa6(b, 1); return; }
    if (a >= 0x1000 && a < 0x1080) { b->riot.ram[a & 0x7f] = d; return; }
    if (a >= 0x1080 && a < 0x10a0) { riot_write(b, a & 0x1f, d); return; }
    if (a >= 0x1800 && a < 0x1840) {
        int off = a & 0x3f;
        sync_audio(b);
        pokey_write(b->pokey[(off >> 3) & 3], (off & 7) | ((off & 0x20) >> 2), d);
        b->sndw++;
        return;
    }
    if (a >= 0x2000 && a < 0x2800) b->sram[a - 0x2000] = d;
}

/* ------------------------------------------------------------ nvram, load, reset */

size_t atarivec_nvram_size(const atarivec_t *b) { return b->kind == ATARIVEC_TEMPEST ? 64 : b->kind == ATARIVEC_STARWARS ? 256 : 0; }
const uint8_t *atarivec_nvram(const atarivec_t *b) { return b->kind == ATARIVEC_TEMPEST ? b->earom.rom : b->novram_store; }
int atarivec_set_nvram(atarivec_t *b, const uint8_t *data, size_t n) {
    if (!data || n != atarivec_nvram_size(b)) return -1;
    if (b->kind == ATARIVEC_TEMPEST) memcpy(b->earom.rom, data, 64);
    else { memcpy(b->novram_store, data, 256); memcpy(b->novram, data, 256); }
    return 0;
}

atarivec_t *atarivec_create(atarivec_machine m) {
    atarivec_t *b;
    if (!atarivec_is_machine(m)) return NULL;
    b = (atarivec_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m; b->set = setp(m); b->kind = b->set->kind;
    b->audio_rate = 44100;
    memset(b->earom.rom, 0xff, sizeof b->earom.rom);
    return b;
}

void atarivec_destroy(atarivec_t *b) {
    int i;
    if (!b) return;
    if (b->vg) vg_destroy(b->vg);
    if (b->vec) vec_destroy(b->vec);
    for (i = 0; i < 4; i++) if (b->pokey[i]) pokey_destroy(b->pokey[i]);
    if (b->tms) tms5220_destroy(b->tms);
    free(b);
}
atarivec_machine atarivec_machine_id(const atarivec_t *b) { return b->id; }
int atarivec_width(const atarivec_t *b) { return b->w; }
int atarivec_height(const atarivec_t *b) { return b->h; }
double atarivec_fps(const atarivec_t *b) { return (double)CPU_HZ / (PERIOD * (b->kind == ATARIVEC_STARWARS ? 6 : 4)); }

void atarivec_reset(atarivec_t *b) {
    m6502_bus bus6;
    m6809_bus mb, sb;
    double gain = b->ast.thrust_gain;
    int i;
    if (!b->loaded) return;
    memset(&bus6, 0, sizeof bus6); memset(&mb, 0, sizeof mb); memset(&sb, 0, sizeof sb);
    if (b->kind == ATARIVEC_ASTEROIDS) { memset(b->mem, 0, 0x400); memset(b->mem + 0x4000, 0, 0x800); }
    else if (b->kind == ATARIVEC_TEMPEST) { memset(b->mem, 0, 0x800); memset(b->mem + 0x2000, 0, 0x1000); }
    else { memset(b->mem, 0, 0x3000); memset(b->mem + 0x4800, 0, 0x800); }
    memset(b->asram, 0, sizeof b->asram);
    memset(b->sram, 0, sizeof b->sram);
    memset(&b->riot, 0, sizeof b->riot);
    memset(b->colorram, 0, sizeof b->colorram);
    b->riot.shift = 0;
    b->ramsel = b->bank = b->soundlatch = b->mainlatch = b->sl_pend = b->ml_pend = b->adc_ch = b->player_select = 0;
    b->outlatch = 0xff;
    b->spin_pos = 0;
    b->earom.ctl = b->earom.ck = b->earom.addr = b->earom.data = 0;
    memcpy(b->novram, b->novram_store, 256);
    b->nev = 0; b->samp_carry = 0; b->tms_acc = 0;
    memset(&b->in, 0, sizeof b->in);
    b->in.stick_x = b->in.stick_y = 128;
    memset(b->coin_prev, 0, sizeof b->coin_prev);
    if (b->vg) vg_reset_cold(b->vg);
    tempest_mathbox_reset(&b->tmb);
    sw_matrix_reset(&b->swm);
    for (i = 0; i < 4; i++) if (b->pokey[i]) pokey_reset(b->pokey[i]);
    if (b->tms) tms5220_reset(b->tms);
    if (b->kind == ATARIVEC_ASTEROIDS) { ast_snd_init(&b->ast); if (gain > 0) b->ast.thrust_gain = gain; }
    if (b->kind == ATARIVEC_STARWARS) {
        mb.ctx = b; mb.read = sw_rd; mb.write = sw_wr;
        sb.ctx = b; sb.read = sws_rd; sb.write = sws_wr;
        m6809_init(&b->mcpu, &mb); m6809_init(&b->scpu, &sb);
        m6809_reset(&b->mcpu); m6809_reset(&b->scpu);
        b->mcpu.irq = 0;
        b->period_end = b->mcpu.cycles;
        b->pk_last = b->scpu.cycles;
    } else {
        bus6.ctx = b;
        bus6.read = b->kind == ATARIVEC_ASTEROIDS ? ast_rd : tmp_rd;
        bus6.write = b->kind == ATARIVEC_ASTEROIDS ? ast_wr : tmp_wr;
        m6502_init(&b->cpu, &bus6);
        m6502_reset(&b->cpu);
        b->period_end = b->cpu.cycles;
        b->pk_last = b->cpu.cycles;
    }
    b->frame_start = b->kind == ATARIVEC_STARWARS ? b->mcpu.cycles : b->cpu.cycles;
    b->frames = 0;
}

static void copy_reload(atarivec_t *b) {
    if (b->kind == ATARIVEC_TEMPEST) {
        int i, big = 0;
        for (i = 0; i < b->set->count; i++) {
            const av_rom *r = &av_roms[b->set->first + i];
            if (r->region == RG_MAIN && r->addr == 0xd000 && r->size == 0x1000) big = 1;
        }
        if (big) memcpy(b->mem + 0xf000, b->mem + 0xd000, 0x1000);
        else memcpy(b->mem + 0xf800, b->mem + 0xd800, 0x800);
    } else if (b->kind == ATARIVEC_STARWARS) {
        memcpy(b->srom + 0xc000, b->srom + 0x4000, 0x4000);
    }
}

static int finish_load(atarivec_t *b) {
    int i;
    if (b->vg) { vg_destroy(b->vg); b->vg = NULL; }
    if (b->vec) { vec_destroy(b->vec); b->vec = NULL; }
    for (i = 0; i < 4; i++) if (b->pokey[i]) { pokey_destroy(b->pokey[i]); b->pokey[i] = NULL; }
    if (b->tms) { tms5220_destroy(b->tms); b->tms = NULL; }
    copy_reload(b);
    if (b->kind == ATARIVEC_ASTEROIDS) {
        b->vg = vg_create(VG_DVG, 0x4000, 1044, 788, b->prom, vg_rd, b);
        b->w = ATARIVEC_W; b->h = ATARIVEC_H;
        b->vec = vec_create(b->w, b->h, 1044, 788);
    } else if (b->kind == ATARIVEC_TEMPEST) {
        b->vg = vg_create(VG_AVG_TEMPEST, 0x2000, 580, 570, b->prom, vg_rd, b);
        b->w = ATARIVEC_H; b->h = ATARIVEC_W;
        b->vec = vec_create(b->w, b->h, 570, 580);
        for (i = 0; i < 2; i++) {
            b->pokey[i] = pokey_create(CPU_HZ, b->audio_rate);
            potctxs[i].b = b; potctxs[i].idx = i;
            pokey_set_pot(b->pokey[i], tmp_pot, &potctxs[i]);
        }
    } else {
        b->vg = vg_create(VG_AVG_STARWARS, 0x0000, 250, 280, b->prom, vg_rd, b);
        b->w = ATARIVEC_W; b->h = ATARIVEC_H;
        b->vec = vec_create(b->w, b->h, 250, 280);
        for (i = 0; i < 4; i++) b->pokey[i] = pokey_create(CPU_HZ, b->audio_rate);
        b->tms = tms5220_create(672000, b->audio_rate);
        sw_matrix_init(&b->swm, b->mprom, b->mprom + 0x400, b->mprom + 0x800, b->mprom + 0xc00);
    }
    if (!b->vg || !b->vec) return -1;
    b->loaded = 1;
    atarivec_reset(b);
    return 0;
}

int atarivec_load_zip_mem(atarivec_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const av_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->mem, 0, sizeof b->mem); memset(b->bank1, 0, sizeof b->bank1); memset(b->srom, 0, sizeof b->srom);
    memset(b->prom, 0, sizeof b->prom); memset(b->mprom, 0, sizeof b->mprom);
    for (i = 0; i < s->count; i++) {
        const av_rom *r = &av_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst, *tmp;
        size_t cap, base = 0;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case RG_MAIN: dst = b->mem; cap = sizeof b->mem; break;
        case RG_VROM: dst = b->mem; cap = sizeof b->mem; base = 0x3000; break;
        case RG_SND: dst = b->srom; cap = sizeof b->srom; break;
        case RG_PROM: dst = b->prom; cap = sizeof b->prom; break;
        default: dst = b->mprom; cap = sizeof b->mprom; break;
        }
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn || base + r->addr + (size_t)r->size > cap) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        lh = zip + e->local;
        if (ru32(lh) != 0x04034b50u) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        payload = lh + 30 + ru16(lh + 26) + ru16(lh + 28);
        if ((uint64_t)(payload - zip) + e->csize > zn) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        tmp = (uint8_t *)malloc(r->size ? r->size : 1);
        if (!tmp) { free(l); if (err) snprintf(err, errlen, "out of memory"); return -1; }
        if (e->method == 0 && e->csize == e->size) memcpy(tmp, payload, r->size);
        else if (e->method == 8 && inflate_raw(payload, e->csize, tmp, r->size) == 0) { /* ok */ }
        else { blog(b, "MISSING %s (cannot inflate)\n", r->name); bad++; free(tmp); continue; }
        sum = (uint32_t)crc32(0, tmp, r->size);
        if (sum != r->crc) { blog(b, "ROM %s CRC %08x expected %08x MISMATCH\n", r->name, sum, r->crc); bad++; }
        else blog(b, "ROM %s %u bytes CRC %08x ok\n", r->name, (unsigned)r->size, sum);
        memcpy(dst + base + r->addr, tmp, r->size);
        /* Star Wars: the first ROM holds bank 0 ($6000) and bank 1 (the second half) of the banked window */
        if (b->kind == ATARIVEC_STARWARS && r->region == RG_MAIN && r->addr == 0x6000 && r->size == 0x4000) memcpy(b->bank1, tmp + 0x2000, 0x2000);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int atarivec_load_zip(atarivec_t *b, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    uint8_t *zip;
    long sz;
    int rc;
    if (!f) { if (err) snprintf(err, errlen, "could not open zip"); return -1; }
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    rewind(f);
    if (sz < 22 || sz > 256L * 1024 * 1024) { fclose(f); if (err) snprintf(err, errlen, "zip size is not usable"); return -1; }
    zip = (uint8_t *)malloc((size_t)sz);
    if (!zip || fread(zip, 1, (size_t)sz, f) != (size_t)sz) { free(zip); fclose(f); if (err) snprintf(err, errlen, "could not read zip"); return -1; }
    fclose(f);
    rc = atarivec_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

/* gamebin: "APG1", machine id, 5 chunks (name[16], size, bytes) */
static void put32(FILE *f, uint32_t v) {
    uint8_t t[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    fwrite(t, 1, 4, f);
}
static int get32(FILE *f, uint32_t *v) {
    uint8_t t[4];
    if (fread(t, 1, 4, f) != 4) return -1;
    *v = ru32(t);
    return 0;
}
static int put_chunk(FILE *f, const char *name, const uint8_t *p, uint32_t n) {
    char nm[16];
    memset(nm, 0, sizeof nm);
    strncpy(nm, name, 15);
    if (fwrite(nm, 1, 16, f) != 16) return -1;
    put32(f, n);
    return fwrite(p, 1, n, f) == n ? 0 : -1;
}
int atarivec_write_gamebin(const atarivec_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 5);
    if (put_chunk(out, "main", b->mem, sizeof b->mem)) return -1;
    if (put_chunk(out, "bank1", b->bank1, sizeof b->bank1)) return -1;
    if (put_chunk(out, "sound", b->srom, sizeof b->srom)) return -1;
    if (put_chunk(out, "prom", b->prom, sizeof b->prom)) return -1;
    if (put_chunk(out, "matrix", b->mprom, sizeof b->mprom)) return -1;
    return 0;
}
int atarivec_read_gamebin(atarivec_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, size, i;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 5) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "main") == 0) { dst = b->mem; want = sizeof b->mem; }
        else if (strcmp(nm, "bank1") == 0) { dst = b->bank1; want = sizeof b->bank1; }
        else if (strcmp(nm, "sound") == 0) { dst = b->srom; want = sizeof b->srom; }
        else if (strcmp(nm, "prom") == 0) { dst = b->prom; want = sizeof b->prom; }
        else if (strcmp(nm, "matrix") == 0) { dst = b->mprom; want = sizeof b->mprom; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Atari vector set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

/* ------------------------------------------------------------ run */

void atarivec_set_controls(atarivec_t *b, const atarivec_controls *c) {
    int i;
    b->in = *c;
    b->spin_pos = (b->spin_pos + c->spin) & 15;
    b->in.spin = 0;
    for (i = 0; i < 3; i++) {
        if (c->coin[i] && !b->coin_prev[i]) b->coins++;
        b->coin_prev[i] = c->coin[i] != 0;
    }
}

static void ast_apply(ast_snd *s, const ast_ev *e) {
    static const int divs[4] = {12, 6, 3, 5};
    switch (e->type) {
    case EV_SAUCER: s->saucer_en = e->val; break;
    case EV_SAUCER_FIRE: s->saucer_fire_en = e->val; break;
    case EV_SAUCER_SEL: s->saucer_sel = e->val; break;
    case EV_THRUST: s->thrust_en = e->val; break;
    case EV_SHIP_FIRE: s->ship_fire_en = e->val; break;
    case EV_LIFE: s->life_en = e->val; break;
    case EV_THUMP: s->thump_en = (e->val & 0x10) != 0; s->thump_data = e->val & 15; break;
    case EV_EXPLODE: s->expl_vol = (e->val & 0x3c) >> 2; s->expl_div = divs[e->val >> 6]; break;
    case EV_NOISE_RESET: s->lfsr = 0; break;
    default: break;
    }
}

static void ast_generate(atarivec_t *b, uint64_t frame_cycles) {
    double want = (double)frame_cycles * (double)b->audio_rate / (double)CPU_HZ + b->samp_carry;
    int n = (int)want, i, k, ei = 0;
    double dt = 1.0 / ((double)b->audio_rate * 4.0), scale = 65534.0 / 1761.0 * 1.4 * 0.65;
    b->samp_carry = want - n;
    for (i = 0; i < n; i++) {
        double acc = 0;
        for (k = 0; k < 4; k++) {
            while (ei < b->nev && (uint64_t)b->ev[ei].at * (uint64_t)b->audio_rate < (uint64_t)(i * 4 + k) * CPU_HZ / 4) ast_apply(&b->ast, &b->ev[ei++]);
            acc += ast_sample(&b->ast, dt);
        }
        aq_push(b, acc / 4.0 * scale);
    }
    while (ei < b->nev) ast_apply(&b->ast, &b->ev[ei++]);
    b->nev = 0;
}

void atarivec_frame(atarivec_t *b) {
    int periods = b->kind == ATARIVEC_STARWARS ? 6 : 4, p;
    uint64_t fstart;
    if (!b->loaded) return;
    fstart = b->kind == ATARIVEC_STARWARS ? b->mcpu.cycles : b->cpu.cycles;
    b->frame_start = fstart;
    for (p = 0; p < periods; p++) {
        b->period_end += PERIOD;
        if (b->kind == ATARIVEC_STARWARS) {
            b->mcpu.irq = 1;
            while (b->mcpu.cycles < b->period_end) {
                m6809_step(&b->mcpu);
                vg_run(b->vg, b->mcpu.cycles * 8u);
                while (b->scpu.cycles < b->mcpu.cycles) { b->scpu.irq = riot_irq(b); m6809_step(&b->scpu); }
            }
        } else {
            if (b->kind == ATARIVEC_ASTEROIDS) b->cpu.nmi = 1; else b->cpu.irq = 1;
            while (b->cpu.cycles < b->period_end) {
                m6502_step(&b->cpu);
                if (b->kind == ATARIVEC_ASTEROIDS) b->cpu.nmi = 0;
                vg_run(b->vg, b->cpu.cycles * 8u);
            }
        }
    }
    if (b->kind == ATARIVEC_ASTEROIDS) ast_generate(b, b->cpu.cycles - fstart);
    else { sync_audio(b); mix_chips(b); }
    b->frames++;
}

const uint32_t *atarivec_render(atarivec_t *b) {
    const vg_list *src;
    if (!b->loaded) return b->pix;
    src = vg_display(b->vg);
    if (b->kind == ATARIVEC_TEMPEST) {
        int i, n = src->n;
        b->view.n = n;
        for (i = 0; i < n; i++) {
            /* the tube is mounted rotated: window (x, y) -> portrait (y, W - x) */
            b->view.p[i] = src->p[i];
            b->view.p[i].x = src->p[i].y;
            b->view.p[i].y = 580 * 65536 - src->p[i].x;
        }
        vec_render(b->vec, &b->view, b->pix);
    } else vec_render(b->vec, src, b->pix);
    return b->pix;
}

void atarivec_set_audio_rate(atarivec_t *b, int rate) {
    int i;
    if (rate < 8000 || rate > 192000) rate = 44100;
    b->audio_rate = rate;
    for (i = 0; i < 4; i++) if (b->pokey[i]) pokey_set_sample_rate(b->pokey[i], rate);
    if (b->tms) tms5220_set_sample_rate(b->tms, rate);
}
int atarivec_audio_avail(const atarivec_t *b) { return (int)(b->awr - b->ard); }
int atarivec_audio_take(atarivec_t *b, int16_t *out, int max) {
    int n = atarivec_audio_avail(b), i;
    if (n > max) n = max;
    for (i = 0; i < n; i++) out[i] = b->aq[b->ard++ & (AQ - 1)];
    return n;
}
void atarivec_audio_drop(atarivec_t *b, int keep) {
    int n = atarivec_audio_avail(b);
    if (n > keep) b->ard += (unsigned)(n - keep);
}

uint32_t atarivec_pc(const atarivec_t *b, int cpu) {
    if (b->kind == ATARIVEC_STARWARS) return cpu ? b->scpu.pc : b->mcpu.pc;
    return b->cpu.pc;
}
uint8_t atarivec_peek(atarivec_t *b, uint16_t addr) { return b->mem[addr]; }
unsigned long atarivec_frames_run(const atarivec_t *b) { return b->frames; }
unsigned long atarivec_vector_frames(const atarivec_t *b) { return b->vg ? vg_frames(b->vg) : 0; }
int atarivec_vector_points(const atarivec_t *b) { return b->vg ? vg_display(b->vg)->n : 0; }
unsigned long atarivec_coins(const atarivec_t *b) { return b->coins; }
unsigned long atarivec_sound_writes(const atarivec_t *b) { return b->sndw; }

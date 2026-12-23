/* Namco Galaga triple-Z80 board: Galaga and Dig Dug.
   Hardware reference: BSD-3-Clause MAME galaga driver (memory map, interrupt
   timing, video rules, 05XX starfield, Namco 06XX/51XX/53XX/54XX behaviour).
   The custom I/O chips are behavioural models (no MCU ROMs are needed). */
#include "arcadeport/boards/galaga.h"
#include "arcadeport/namco_wsg.h"
#include "arcadeport/z80.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct gg_rom { const char *name; uint8_t region; uint16_t off, size; uint32_t crc; } gg_rom;
typedef struct gg_set { const char *set, *parent, *title; int kind; int first, count; } gg_set;
#include "galaga_sets.inc"

enum { KIND_GALAGA = 0, KIND_DIGDUG = 1 };
enum { R_MAIN = 0, R_SUB, R_SUB2, R_GFX1, R_GFX2, R_GFX3, R_GFX4, R_PROMS, R_WAVE, R_COUNT };
enum { ROM_CPU = 0x4000, GFX1_SIZE = 0x1000, GFX2_SIZE = 0x4000, GFX3_SIZE = 0x1000, GFX4_SIZE = 0x1000,
       PROM_SIZE = 0x220, WAVE_SIZE = 0x200 };
#define CPU_HZ 3072000.0
#define CYC_LINE 192                 /* 3.072 MHz / (6.144 MHz / 384 px) */
#define CYC_FRAME (264 * CYC_LINE)   /* 50688 */
#define CYC_VBLANK (224 * CYC_LINE)  /* vblank starts after the 224 visible lines */
#define CYC_SUB2_NMI1 (64 * CYC_LINE)
#define CYC_SUB2_NMI2 (192 * CYC_LINE)
#define SLICE 256
#define AQ 16384 /* mixed audio ring (power of two) */

typedef struct gg_cx { galaga_t *b; int idx; } gg_cx;
#define WSG_GAIN 0.5625
#define NZ_GAIN 120000.0

typedef struct nz_voice {
    int on;
    long left;
    double env, decay, a, lp1, lp2, gain;
} nz_voice;

struct galaga {
    int id;
    const gg_set *set;
    int dd; /* Dig Dug */
    z80_t cpu[3];
    z80_bus bus[3];
    gg_cx cx[3];
    int64_t cpu_cyc[3];
    int run[3];
    int64_t cyc, frame_base, wsg_cyc;
    uint8_t rom[3][ROM_CPU];
    uint8_t gfx1[GFX1_SIZE], gfx2[GFX2_SIZE], gfx3[GFX3_SIZE], gfx4[GFX4_SIZE];
    uint8_t proms[PROM_SIZE], wave[WAVE_SIZE];
    uint8_t chars[256 * 64];      /* Galaga: 2 bpp 8x8; Dig Dug: 1 bpp 8x8 */
    uint8_t bgtiles[256 * 64];    /* Dig Dug playfield tiles, 2 bpp */
    uint8_t sprites[256 * 256];   /* 16x16, 2 bpp */
    uint32_t rgb[96];
    uint8_t vram[0x800], r1[0x400], r2[0x400], r3[0x400];
    uint8_t mlatch[8], vlatch[8];
    int main_irq_mask, sub_irq_mask, sub2_nmi_mask;
    /* Namco 06XX */
    uint8_t n06_ctrl;
    int64_t n06_next, n06_per;
    /* Namco 51XX (behavioural) */
    int n51_mode, n51_remap, n51_idx, n51_coincred, n51_started;
    int n51_cpc[2], n51_cpr[2], n51_ins[2], n51_credits;
    uint8_t n51_lastcoins;
    int n51_lastfire[2], n51_pend[2];
    int n53_idx;
    /* Namco 54XX (behavioural noise) */
    int n54_args, n54_cmdprev;
    nz_voice nz[2];
    uint32_t nz_lfsr;
    /* Dig Dug EAROM (ER2055) */
    uint8_t earom[64], earom_ctl, earom_addr, earom_data, earom_in;
    /* video latches / starfield */
    uint16_t star_lfsr;
    int star_enable, star_pre, star_post, star_a, star_b;
    uint8_t dd_bgsel, dd_bgbank, dd_txmode, dd_bgdis;
    /* inputs */
    uint8_t in0, in1, dswa, dswb;
    int up_prev, h_prev, v_prev, axis_last;
    namco_wsg *wsg;
    int audio_rate;
    int16_t aq[AQ];
    unsigned ard, awr;
    int loaded;
    unsigned long frames;
    uint32_t native[GALAGA_NATIVE_W * GALAGA_NATIVE_H];
    uint32_t pix[GALAGA_W * GALAGA_H];
    char log[2048];
};

/* ------------------------------------------------------------ tables */

int galaga_set_count(void) { return GG_NSETS; }
int galaga_is_machine(int id) { return id >= GALAGA_FIRST && id < GALAGA_FIRST + GG_NSETS; }
static const gg_set *setp(int id) { return galaga_is_machine(id) ? &gg_sets[id - GALAGA_FIRST] : NULL; }
const char *galaga_set_name(galaga_machine m) { const gg_set *s = setp(m); return s ? s->set : ""; }
const char *galaga_parent_name(galaga_machine m) { const gg_set *s = setp(m); return s ? s->parent : ""; }
const char *galaga_title(galaga_machine m) { const gg_set *s = setp(m); return s ? s->title : ""; }
int galaga_is_digdug(galaga_machine m) { const gg_set *s = setp(m); return s && s->kind == KIND_DIGDUG; }
int galaga_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < GG_NSETS; i++)
        if (strcmp(gg_sets[i].set, name) == 0) return GALAGA_FIRST + i;
    return 0;
}

static void blog(galaga_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *galaga_load_log(const galaga_t *b) { return b->log; }

/* ------------------------------------------------------------ zip */

static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct zent { uint32_t crc, size, csize, local; uint16_t method, flags; } zent;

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
    z_stream z;
    int rc;
    memset(&z, 0, sizeof z);
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return -1;
    z.next_in = (Bytef *)src; z.avail_in = (uInt)sn;
    z.next_out = dst; z.avail_out = (uInt)dn;
    rc = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    return (rc == Z_STREAM_END && z.total_out == dn) ? 0 : -1;
}

static int set_present(const gg_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const gg_rom *r = &gg_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int galaga_zip_set_ok(galaga_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!galaga_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int galaga_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < GG_NSETS && k < max; i++)
        if (set_present(&gg_sets[i], l, n)) ids[k++] = GALAGA_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ setup */

static void decode_gfx(galaga_t *b) {
    static const int txo[8] = {64, 65, 66, 67, 0, 1, 2, 3};
    static const int sxo[16] = {0, 1, 2, 3, 64, 65, 66, 67, 128, 129, 130, 131, 192, 193, 194, 195};
    int c, x, y, nspr = b->dd ? 256 : 128;
    memset(b->chars, 0, sizeof b->chars);
    memset(b->bgtiles, 0, sizeof b->bgtiles);
    memset(b->sprites, 0, sizeof b->sprites);
    for (c = 0; c < 256; c++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                if (b->dd) { /* 1 bpp, 8 bytes per tile, bit order reversed (x 0 = lowest bit) */
                    b->chars[c * 64 + y * 8 + x] = (uint8_t)((b->gfx1[c * 8 + y] >> x) & 1);
                } else {
                    int bit = c * 128 + y * 8 + txo[x];
                    int p0 = (b->gfx1[bit >> 3] >> (7 - (bit & 7))) & 1;
                    int p1 = (b->gfx1[(bit + 4) >> 3] >> (7 - ((bit + 4) & 7))) & 1;
                    b->chars[c * 64 + y * 8 + x] = (uint8_t)(p0 * 2 + p1);
                }
            }
    if (b->dd)
        for (c = 0; c < 256; c++)
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++) {
                    int bit = c * 128 + y * 8 + txo[x];
                    int p0 = (b->gfx3[bit >> 3] >> (7 - (bit & 7))) & 1;
                    int p1 = (b->gfx3[(bit + 4) >> 3] >> (7 - ((bit + 4) & 7))) & 1;
                    b->bgtiles[c * 64 + y * 8 + x] = (uint8_t)(p0 * 2 + p1);
                }
    for (c = 0; c < nspr; c++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                int yo = y < 8 ? y * 8 : 256 + (y - 8) * 8;
                int bit = c * 512 + yo + sxo[x];
                int p0 = (b->gfx2[bit >> 3] >> (7 - (bit & 7))) & 1;
                int p1 = (b->gfx2[(bit + 4) >> 3] >> (7 - ((bit + 4) & 7))) & 1;
                b->sprites[c * 256 + y * 16 + x] = (uint8_t)(p0 * 2 + p1);
            }
}

static void build_palette(galaga_t *b) {
    static const int map[4] = {0x00, 0x47, 0x97, 0xde};
    int i;
    for (i = 0; i < 32; i++) {
        unsigned p = b->proms[i];
        int r = 0x21 * (int)(p & 1) + 0x47 * (int)((p >> 1) & 1) + 0x97 * (int)((p >> 2) & 1);
        int g = 0x21 * (int)((p >> 3) & 1) + 0x47 * (int)((p >> 4) & 1) + 0x97 * (int)((p >> 5) & 1);
        int bl = 0x47 * (int)((p >> 6) & 1) + 0x97 * (int)((p >> 7) & 1);
        b->rgb[i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
    }
    for (i = 0; i < 64; i++) /* the 05XX starfield colours */
        b->rgb[32 + i] = 0xff000000u | ((uint32_t)map[i & 3] << 16) | ((uint32_t)map[(i >> 2) & 3] << 8) | (uint32_t)map[(i >> 4) & 3];
}

static int finish_load(galaga_t *b) {
    decode_gfx(b);
    build_palette(b);
    namco_wsg_set_waves(b->wsg, b->wave);
    b->loaded = 1;
    galaga_reset(b);
    return 0;
}

galaga_t *galaga_create(galaga_machine m) {
    galaga_t *b;
    if (!galaga_is_machine(m)) return NULL;
    b = (galaga_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->dd = b->set->kind == KIND_DIGDUG;
    b->audio_rate = 44100;
    b->wsg = namco_wsg_create(3, b->audio_rate);
    if (!b->wsg) { free(b); return NULL; }
    return b;
}

void galaga_destroy(galaga_t *b) {
    if (!b) return;
    namco_wsg_destroy(b->wsg);
    free(b);
}

galaga_machine galaga_machine_id(const galaga_t *b) { return b->id; }

void galaga_set_audio_rate(galaga_t *b, int rate) {
    namco_wsg *w;
    if (rate < 8000 || rate > 192000 || rate == b->audio_rate) return;
    w = namco_wsg_create(3, rate);
    if (!w) return;
    namco_wsg_destroy(b->wsg);
    b->wsg = w;
    b->audio_rate = rate;
    namco_wsg_set_waves(b->wsg, b->wave);
    b->ard = b->awr = 0;
}

/* ------------------------------------------------------------ custom chips */

static void wsg_sync(galaga_t *b, int64_t now) {
    int64_t t = (now - b->wsg_cyc) / 16; /* 3.072 MHz / 192 kHz */
    if (t > 0) {
        namco_wsg_run(b->wsg, (int)t);
        b->wsg_cyc += t * 16;
    }
}

/* Namco 51XX: coin / credit / input controller. Commands (MAME namco51.cpp):
   01 + 4 args set coinage, 02 credit mode with start buttons, 03 / 04 joystick
   remap off / on, 05 switch mode. Credit mode returns credits (BCD), P1 and P2
   bytes. The remap table was measured against MAME's MB8843 ROM run. */
static void n51_reset(galaga_t *b) {
    b->n51_mode = 0; b->n51_remap = 0; b->n51_idx = 0; b->n51_coincred = 0; b->n51_started = 0;
    b->n51_cpc[0] = b->n51_cpc[1] = 1; b->n51_cpr[0] = b->n51_cpr[1] = 1;
    b->n51_ins[0] = b->n51_ins[1] = 0; b->n51_credits = 0; b->n51_lastcoins = 0;
    b->n51_lastfire[0] = b->n51_lastfire[1] = 0; b->n51_pend[0] = b->n51_pend[1] = 0;
}

static void n51_write(galaga_t *b, uint8_t d) {
    d &= 7;
    if (b->n51_coincred) {
        switch (b->n51_coincred--) {
        case 4: b->n51_cpc[0] = d; break;
        case 3: b->n51_cpr[0] = d; break;
        case 2: b->n51_cpc[1] = d; break;
        case 1: b->n51_cpr[1] = d; break;
        }
        return;
    }
    switch (d) {
    case 1: b->n51_coincred = 4; b->n51_credits = 0; break;
    case 2: b->n51_mode = 1; break;
    case 3: b->n51_remap = 0; break;
    case 4: b->n51_remap = 1; break;
    case 5: b->n51_mode = 0; break;
    default: break;
    }
}

static uint8_t n51_joy(galaga_t *b, int p) {
    static const uint8_t remap[16] = {8, 0, 2, 1, 4, 0xa, 3, 0xb, 6, 7, 9, 0xc, 5, 0xd, 0xe, 0xf}; /* index = pressed U R D L */
    int nib = p == 0 ? (b->in0 & 0x0f) : (b->in0 >> 4);
    int fire = !(b->in1 & (p == 0 ? 1 : 2));
    int joy = nib, edge_out = b->n51_pend[p];
    b->n51_pend[p] = fire && !b->n51_lastfire[p];
    b->n51_lastfire[p] = fire;
    if (!b->n51_started) return 0xff;
    if (b->n51_remap) joy = remap[(~nib) & 0x0f];
    joy |= (edge_out ^ 1) << 4;
    joy |= (fire ^ 1) << 5;
    return (uint8_t)joy;
}

/* The 51XX's own microcontroller watches the coin and start inputs all the
   time, not only when the main CPU asks, so this runs once per frame. */
static void n51_poll(galaga_t *b) {
    int in, toggle;
    if (b->n51_mode != 1) { b->n51_lastcoins = (uint8_t)((~b->in1) & 0xff); return; }
    in = (~b->in1) & 0xff;
    toggle = in ^ b->n51_lastcoins;
    b->n51_lastcoins = (uint8_t)in;
    if (b->n51_cpc[0] > 0) {
        if (b->n51_credits < 99) {
            if (toggle & in & 0x10) {
                if (++b->n51_ins[0] >= b->n51_cpc[0]) { b->n51_credits += b->n51_cpr[0]; b->n51_ins[0] = 0; }
            }
            if (toggle & in & 0x20) {
                if (++b->n51_ins[1] >= (b->n51_cpc[1] ? b->n51_cpc[1] : 1)) { b->n51_credits += b->n51_cpr[1]; b->n51_ins[1] = 0; }
            }
            if (toggle & in & 0x40) b->n51_credits++;
            if (b->n51_credits > 99) b->n51_credits = 99;
        }
    } else b->n51_credits = 100; /* free play */
    if ((toggle & in & 0x04) && b->n51_credits >= 1) { b->n51_credits--; b->n51_started = 1; }
    if ((toggle & in & 0x08) && b->n51_credits >= 2) { b->n51_credits -= 2; b->n51_started = 1; }
}

static uint8_t n51_read(galaga_t *b) {
    int idx = b->n51_idx++ % 3;
    if (b->n51_mode == 0) { /* switch mode: raw ports */
        return idx == 0 ? b->in1 : idx == 1 ? b->in0 : 0xff;
    }
    if (idx == 0) return (uint8_t)((b->n51_credits / 10) * 16 + b->n51_credits % 10);
    return n51_joy(b, idx - 1);
}

/* Namco 53XX (Dig Dug): in the mode Dig Dug uses it returns the two DIP banks. */
static uint8_t n53_read(galaga_t *b) { return (b->n53_idx++ & 1) ? b->dswb : b->dswa; }

/* Namco 54XX (Galaga): noise generator. Commands: 0x = nop, 1x = play type A,
   2x = play type B, 3x / 4x = set parameters of A / B (4 bytes follow),
   5x play C, 6x parameters of C (5 bytes), 7x volume. The two types Galaga
   uses (the player explosion) are modelled as low-pass filtered noise with a
   decaying envelope (measured against MAME's audio). */
static void nz_start(galaga_t *b, int v, double cutoff, double tau, double gain) {
    nz_voice *n = &b->nz[v];
    double dt = 1.0 / (double)b->audio_rate;
    n->on = 1;
    n->env = 1.0;
    n->decay = exp(-dt / tau);
    n->a = 1.0 - exp(-2.0 * 3.14159265358979 * cutoff * dt);
    n->gain = gain;
    n->left = (long)(2.75 * (double)b->audio_rate); /* the 54XX noise runs for about 2.7 s */
}

static void n54_write(galaga_t *b, uint8_t d) {
    if (b->n54_args > 0) { b->n54_args--; return; }
    if (d == b->n54_cmdprev) return; /* the same command repeated within one transfer plays once */
    b->n54_cmdprev = d;
    switch (d >> 4) {
    case 1: nz_start(b, 0, 330.0, 0.85, 1.0); break;
    case 2: nz_start(b, 1, 190.0, 1.05, 1.0); break;
    case 3: case 4: b->n54_args = 4; break;
    case 6: b->n54_args = 5; break;
    default: break;
    }
}

/* Namco 06XX: bus controller. ctrl bits 0-3 chip selects, bit 4 read, bits
   5-7 clock divider; while selected it pulses the main CPU's NMI every
   divider * 64 CPU clocks (first pulse suppressed for reads). */
static void n06_ctrl_w(galaga_t *b, uint8_t v, int64_t now) {
    b->n06_ctrl = v;
    if ((v & 0xe0) == 0) { b->n06_next = -1; return; }
    b->n06_per = (int64_t)(1 << ((v & 0xe0) >> 5)) * 64;
    b->n06_next = (now / 64 + 1) * 64;
    if (v & 0x10) {
        b->n06_next += b->n06_per;
        b->n51_idx = 0;
        b->n53_idx = 0;
    } else b->n54_cmdprev = -1;
}

static uint8_t n06_data_r(galaga_t *b) {
    uint8_t r = 0xff;
    if (!(b->n06_ctrl & 0x10)) return 0;
    if (b->n06_ctrl & 1) r &= n51_read(b);
    if ((b->n06_ctrl & 2) && b->dd) r &= n53_read(b);
    return r;
}

static void n06_data_w(galaga_t *b, uint8_t d) {
    if (b->n06_ctrl & 0x10) return;
    if (b->n06_ctrl & 1) n51_write(b, d);
    if ((b->n06_ctrl & 8) && !b->dd) n54_write(b, d);
}

/* ER2055 EAROM (Dig Dug): CK=1 C1=2 C2=4 CS1=8 CS2=16 */
static void earom_update(galaga_t *b) {
    switch (b->earom_ctl & 6) {
    case 0: b->earom[b->earom_addr] &= b->earom_data; break;
    case 4: b->earom[b->earom_addr] = 0xff; break;
    default: break;
    }
}
static void earom_control(galaga_t *b, uint8_t d) {
    uint8_t old = b->earom_ctl, ck = (uint8_t)(d & 1);
    b->earom_ctl = (uint8_t)((old & 1) | ((d & 2) ? 0 : 2) | ((d & 4) ? 4 : 0) | ((d & 8) ? 8 : 0) | 16);
    if ((b->earom_ctl & 24) == 24 && b->earom_ctl != old) earom_update(b);
    old = b->earom_ctl;
    if (ck) b->earom_ctl |= 1; else b->earom_ctl &= (uint8_t)~1;
    if ((b->earom_ctl & 24) == 24 && b->earom_ctl != old && !ck) {
        if (b->earom_ctl & 2) b->earom_in = b->earom[b->earom_addr];
        earom_update(b);
    }
}

/* ------------------------------------------------------------ memory map */

static uint8_t dsw_r(galaga_t *b, int off) { return (uint8_t)(((b->dswb >> off) & 1) | (((b->dswa >> off) & 1) << 1)); }

static uint8_t rd_mem(galaga_t *b, int cpu, uint16_t a, int fx) {
    if (a < 0x4000) return b->rom[cpu][a];
    if (a >= 0x8000) {
        if (a < 0x8800) return b->vram[a & 0x7ff];
        if (a >= 0x8800 && a < 0x8c00) return b->r1[a & 0x3ff];
        if (a >= 0x9000 && a < 0x9400) return b->r2[a & 0x3ff];
        if (a >= 0x9800 && a < 0x9c00) return b->r3[a & 0x3ff];
        if (b->dd && a >= 0xb800 && a < 0xb840) return b->earom_in;
        return 0;
    }
    if (!b->dd && a >= 0x6800 && a < 0x6808) return dsw_r(b, a & 7);
    if (a >= 0x7000 && a < 0x7100) return fx ? n06_data_r(b) : 0xff;
    if (a == 0x7100) return b->n06_ctrl;
    return 0;
}

static void latch_m(galaga_t *b, int bit, int v) {
    b->mlatch[bit] = (uint8_t)v;
    switch (bit) {
    case 0:
        b->main_irq_mask = v;
        if (!v) b->cpu[0].irq = 0;
        break;
    case 1:
        b->sub_irq_mask = v;
        if (!v) b->cpu[1].irq = 0;
        break;
    case 2: b->sub2_nmi_mask = !v; break;
    case 3: {
        int i;
        if (v && !b->run[1]) {
            for (i = 1; i < 3; i++) {
                memset(&b->cpu[i], 0, sizeof b->cpu[i]);
                b->cpu[i].bus = &b->bus[i];
                z80_reset(&b->cpu[i]);
                b->cpu_cyc[i] = b->cyc > b->cpu_cyc[i] ? b->cyc : b->cpu_cyc[i];
            }
            b->run[1] = b->run[2] = 1;
        } else if (!v) {
            b->run[1] = b->run[2] = 0;
            n51_reset(b);
            b->n53_idx = 0; b->n54_args = 0; b->n54_cmdprev = -1;
        }
        break;
    }
    default: break;
    }
}

static void latch_v(galaga_t *b, int bit, int v) {
    b->vlatch[bit] = (uint8_t)v;
    if (b->dd) {
        b->dd_bgsel = (uint8_t)(b->vlatch[0] | (b->vlatch[1] << 1));
        b->dd_bgbank = (uint8_t)((b->vlatch[4] << 4) | (b->vlatch[5] << 5));
        b->dd_txmode = b->vlatch[2];
        b->dd_bgdis = b->vlatch[3];
    }
}

static void wr_mem(galaga_t *b, int cpu, uint16_t a, uint8_t d) {
    int64_t now = b->cpu_cyc[cpu];
    if (a < 0x4000) return;
    if (a >= 0x8000) {
        if (a < 0x8800) b->vram[a & 0x7ff] = d;
        else if (a >= 0x8800 && a < 0x8c00) b->r1[a & 0x3ff] = d;
        else if (a >= 0x9000 && a < 0x9400) b->r2[a & 0x3ff] = d;
        else if (a >= 0x9800 && a < 0x9c00) b->r3[a & 0x3ff] = d;
        else if (a >= 0xa000 && a < 0xa008) latch_v(b, a & 7, d & 1);
        else if (b->dd && a >= 0xb800 && a < 0xb840) { b->earom_addr = a & 0x3f; b->earom_data = d; }
        else if (b->dd && a == 0xb840) earom_control(b, d);
        return;
    }
    if (a >= 0x6800 && a < 0x6820) { wsg_sync(b, now); namco_wsg_write(b->wsg, a & 0x1f, d); return; }
    if (a >= 0x6820 && a < 0x6828) { latch_m(b, a & 7, d & 1); return; }
    if (a >= 0x7000 && a < 0x7100) { n06_data_w(b, d); return; }
    if (a == 0x7100) n06_ctrl_w(b, d, now);
}

static uint8_t bus_read(void *ctx, uint16_t a) {
    gg_cx *c = (gg_cx *)ctx;
    return rd_mem(c->b, c->idx, a, 1);
}
static void bus_write(void *ctx, uint16_t a, uint8_t d) {
    gg_cx *c = (gg_cx *)ctx;
    wr_mem(c->b, c->idx, a, d);
}
static uint8_t bus_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0; }
static void bus_out(void *ctx, uint16_t port, uint8_t d) { (void)ctx; (void)port; (void)d; }

uint8_t galaga_peek(galaga_t *b, uint16_t addr) { return rd_mem(b, 0, addr, 0); }
uint32_t galaga_pc(const galaga_t *b, int cpu) { return b->cpu[cpu < 0 ? 0 : cpu > 2 ? 2 : cpu].pc; }
unsigned long galaga_frames_run(const galaga_t *b) { return b->frames; }
int galaga_credits(const galaga_t *b) { return b->n51_credits; }
int galaga_noise_active(const galaga_t *b) { return b->nz[0].on || b->nz[1].on; }

void galaga_reset(galaga_t *b) {
    int i;
    for (i = 0; i < 3; i++) {
        b->cx[i].b = b; b->cx[i].idx = i;
        b->bus[i].read = bus_read; b->bus[i].write = bus_write; b->bus[i].in = bus_in; b->bus[i].out = bus_out;
        b->bus[i].ctx = &b->cx[i];
        memset(&b->cpu[i], 0, sizeof b->cpu[i]);
        b->cpu[i].bus = &b->bus[i];
        z80_reset(&b->cpu[i]);
        b->cpu_cyc[i] = 0;
        b->run[i] = i == 0;
    }
    memset(b->vram, 0, sizeof b->vram);
    memset(b->r1, 0, sizeof b->r1); memset(b->r2, 0, sizeof b->r2); memset(b->r3, 0, sizeof b->r3);
    memset(b->mlatch, 0, sizeof b->mlatch); memset(b->vlatch, 0, sizeof b->vlatch);
    b->main_irq_mask = b->sub_irq_mask = 0; b->sub2_nmi_mask = 1;
    b->n06_ctrl = 0; b->n06_next = -1; b->n06_per = 0;
    n51_reset(b);
    b->n53_idx = 0; b->n54_args = 0; b->n54_cmdprev = -1;
    memset(b->nz, 0, sizeof b->nz);
    b->nz_lfsr = 0xace1u;
    memset(b->earom, 0xff, sizeof b->earom);
    b->earom_ctl = 0; b->earom_addr = 0; b->earom_data = 0; b->earom_in = 0;
    b->star_lfsr = 0x7fff; b->star_enable = 0; b->star_pre = b->star_post = 0; b->star_a = b->star_b = 0;
    b->dd_bgsel = b->dd_bgbank = b->dd_txmode = b->dd_bgdis = 0;
    if (b->dd) { b->dswa = 0x99; b->dswb = 0x24; } /* factory defaults of MAME's dig dug inputs */
    else { b->dswa = 0xf7; b->dswb = 0x97; }
    b->in0 = 0xff; b->in1 = 0xff;
    b->cyc = b->frame_base = b->wsg_cyc = 0;
    b->frames = 0;
    b->up_prev = b->h_prev = b->v_prev = 0; b->axis_last = 0;
    b->ard = b->awr = 0;
    namco_wsg_reset(b->wsg);
}

/* ------------------------------------------------------------ input */

void galaga_set_controls(galaga_t *b, const galaga_controls *c) {
    int u = 0, d = 0, l = 0, r = 0, f = 0, h, v, i;
    uint8_t in0 = 0xff, in1 = 0xff;
    /* upright cabinet: one stick and one button, both players use them in turn */
    for (i = 0; i < 2; i++) { u |= c->up[i]; d |= c->down[i]; l |= c->left[i]; r |= c->right[i]; f |= c->fire[i]; }
    if (u && d) u = d = 0;
    if (l && r) l = r = 0;
    if (!b->dd) u = d = 0; /* Galaga: 2-way stick */
    h = l || r; v = u || d;
    if (h && v) { /* Dig Dug 4-way stick: the newest axis wins */
        if (!b->v_prev && b->h_prev) b->axis_last = 1;
        else if (!b->h_prev && b->v_prev) b->axis_last = 0;
        if (b->axis_last) l = r = 0; else u = d = 0;
    } else if (h) b->axis_last = 0;
    else if (v) b->axis_last = 1;
    b->h_prev = l || r; b->v_prev = u || d;
    if (b->dd) {
        if (u) in0 &= (uint8_t)~0x01;
        if (r) in0 &= (uint8_t)~0x02;
        if (d) in0 &= (uint8_t)~0x04;
        if (l) in0 &= (uint8_t)~0x08;
    } else {
        if (r) in0 &= (uint8_t)~0x02;
        if (l) in0 &= (uint8_t)~0x08;
    }
    if (f) in1 &= (uint8_t)~0x01;
    if (c->start[0]) in1 &= (uint8_t)~0x04;
    if (c->start[1]) in1 &= (uint8_t)~0x08;
    if (c->coin[0]) in1 &= (uint8_t)~0x10;
    if (c->coin[1]) in1 &= (uint8_t)~0x20;
    if (c->service) in1 &= (uint8_t)~0x40;
    b->in0 = in0; b->in1 = in1;
}

/* ------------------------------------------------------------ video */

static int tile_index(int col, int row) {
    row += 2;
    col -= 2;
    if (col & 0x20) return row + ((col & 0x1f) << 5);
    return col + (row << 5);
}

/* One 16x16 sprite. lut[pix] = ARGB colour or 0 for a transparent pen. */
static void draw_sprite(galaga_t *b, int code, const uint32_t *lut, int fx, int fy, int sx, int sy, int xmin, int xmax) {
    int x, y;
    const uint8_t *src = b->sprites + (code & (b->dd ? 255 : 127)) * 256;
    for (y = 0; y < 16; y++) {
        int dy = sy + y;
        if (dy < 0 || dy > 223) continue;
        for (x = 0; x < 16; x++) {
            int dx = sx + x, px;
            uint32_t c;
            if (dx < xmin || dx > xmax) continue;
            px = src[(fy ? 15 - y : y) * 16 + (fx ? 15 - x : x)];
            c = lut[px];
            if (c) b->native[dy * GALAGA_NATIVE_W + dx] = c;
        }
    }
}

static void sprite_lut(galaga_t *b, int color, uint32_t *lut) {
    int p;
    for (p = 0; p < 4; p++) {
        int v = b->proms[(b->dd ? 0x20 : 0x120) + color * 4 + p] & 0x0f;
        lut[p] = v == 15 ? 0 : b->rgb[(b->dd ? 16 : 0) + v];
    }
}

static uint16_t star_next(uint16_t l) {
    unsigned bit = (unsigned)((l >> 0) ^ (l >> 3) ^ (l >> 5) ^ (l >> 10)) & 1u;
    return (uint16_t)((l >> 1) | (bit << 15));
}

static void draw_starfield(galaga_t *b) {
    int x, y, n;
    if (!b->star_enable) return;
    for (n = b->star_pre; n > 0; n--) b->star_lfsr = star_next(b->star_lfsr);
    for (y = 0; y < 224; y++)
        for (x = 16; x < 16 + 256; x++) {
            uint16_t l = b->star_lfsr;
            if ((l & 0xfa14) == 0x7800) {
                int set = (((l >> 10) & 1) << 1) | ((l >> 8) & 1);
                if (b->star_a == set || b->star_b == set) {
                    int c = ((l >> 5) & 7) | ((l << 3) & 0x18) | ((l << 2) & 0x20);
                    c = (~c) & 0x3f;
                    b->native[y * GALAGA_NATIVE_W + x] = b->rgb[32 + c];
                }
            }
            b->star_lfsr = star_next(l);
        }
    for (n = b->star_post; n > 0; n--) b->star_lfsr = star_next(b->star_lfsr);
}

static void render_galaga(galaga_t *b) {
    int col, row, x, y, offs, i;
    for (i = 0; i < GALAGA_NATIVE_W * GALAGA_NATIVE_H; i++) b->native[i] = 0xff000000u;
    draw_starfield(b);
    for (offs = 0; offs < 0x80; offs += 2) {
        static const int gfx_offs[2][2] = {{0, 1}, {2, 3}};
        uint32_t lut[4];
        int sprite = b->r1[0x380 + offs] & 0x7f, color = b->r1[0x381 + offs] & 0x3f;
        int sx = b->r2[0x381 + offs] - 40 + 0x100 * (b->r3[0x381 + offs] & 3);
        int sy = 256 - b->r2[0x380 + offs] + 1;
        int flipx = b->r3[0x380 + offs] & 1, flipy = (b->r3[0x380 + offs] >> 1) & 1;
        int sizex = (b->r3[0x380 + offs] >> 2) & 1, sizey = (b->r3[0x380 + offs] >> 3) & 1;
        sy -= 16 * sizey;
        sy = (sy & 0xff) - 32;
        sprite_lut(b, color, lut);
        for (y = 0; y <= sizey; y++)
            for (x = 0; x <= sizex; x++)
                draw_sprite(b, sprite + gfx_offs[y ^ (sizey * flipy)][x ^ (sizex * flipx)], lut, flipx, flipy,
                            sx + 16 * x, sy + 16 * y, 0, GALAGA_NATIVE_W - 1);
    }
    for (row = 0; row < 28; row++)
        for (col = 0; col < 36; col++) {
            int idx = tile_index(col, row);
            const uint8_t *t = b->chars + (b->vram[idx] & 0x7f) * 64;
            const uint8_t *ct = b->proms + 0x20 + (b->vram[idx + 0x400] & 0x3f) * 4;
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++) {
                    int v = ct[t[y * 8 + x]] & 0x0f;
                    if (v != 15) b->native[(row * 8 + y) * GALAGA_NATIVE_W + col * 8 + x] = b->rgb[16 + v];
                }
        }
}

static void render_digdug(galaga_t *b) {
    int col, row, x, y, offs;
    for (row = 0; row < 28; row++)
        for (col = 0; col < 36; col++) {
            int idx = tile_index(col, row);
            int code = b->gfx4[idx | (b->dd_bgsel << 10)];
            int color = (b->dd_bgdis ? 0xf : (code >> 4)) | b->dd_bgbank;
            const uint8_t *t = b->bgtiles + code * 64;
            const uint8_t *ct = b->proms + 0x120 + color * 4;
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++)
                    b->native[(row * 8 + y) * GALAGA_NATIVE_W + col * 8 + x] = b->rgb[ct[t[y * 8 + x]] & 0x0f];
        }
    for (row = 0; row < 28; row++)
        for (col = 0; col < 36; col++) {
            int idx = tile_index(col, row);
            int code = b->vram[idx], color;
            const uint8_t *t = b->chars + (code & 0x7f) * 64;
            if (b->dd_txmode) color = code & 0x0f;
            else color = ((code >> 4) & 0x0e) | ((code >> 3) & 2);
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++)
                    if (t[y * 8 + x]) b->native[(row * 8 + y) * GALAGA_NATIVE_W + col * 8 + x] = b->rgb[color];
        }
    for (offs = 0; offs < 0x80; offs += 2) {
        static const int gfx_offs[2][2] = {{0, 1}, {2, 3}};
        uint32_t lut[4];
        int sprite = b->r1[0x380 + offs], color = b->r1[0x381 + offs] & 0x3f;
        int sx = b->r2[0x381 + offs] - 40 + 1;
        int sy = 256 - b->r2[0x380 + offs] + 1;
        int flipx = b->r3[0x380 + offs] & 1, flipy = (b->r3[0x380 + offs] >> 1) & 1;
        int size = (sprite & 0x80) >> 7;
        if (size) sprite = (sprite & 0xc0) | ((sprite & ~0xc0) << 2);
        sy -= 16 * size;
        sy = (sy & 0xff) - 32;
        sprite_lut(b, color, lut);
        for (y = 0; y <= size; y++)
            for (x = 0; x <= size; x++) {
                int code = sprite + gfx_offs[y ^ (size * flipy)][x ^ (size * flipx)];
                int px = (sx + 16 * x) & 0xff;
                draw_sprite(b, code, lut, flipx, flipy, px, sy + 16 * y, 16, 271);
                draw_sprite(b, code, lut, flipx, flipy, px + 0x100, sy + 16 * y, 16, 271);
            }
    }
}

static void render(galaga_t *b) {
    int x, y;
    if (b->dd) render_digdug(b); else render_galaga(b);
    /* ROT90: native 288x224 -> portrait 224x288 (native left edge becomes the top) */
    for (y = 0; y < GALAGA_H; y++)
        for (x = 0; x < GALAGA_W; x++)
            b->pix[y * GALAGA_W + x] = b->native[(GALAGA_NATIVE_H - 1 - x) * GALAGA_NATIVE_W + y];
}

const uint32_t *galaga_pixels(const galaga_t *b) { return b->pix; }

/* ------------------------------------------------------------ run */

static void run_to(galaga_t *b, int64_t target) {
    while (b->cyc < target) {
        int64_t t = b->cyc + SLICE;
        int i;
        if (t > target) t = target;
        if (b->n06_next > b->cyc && b->n06_next < t) t = b->n06_next;
        for (i = 0; i < 3; i++) {
            if (!b->run[i]) { b->cpu_cyc[i] = t; continue; }
            while (b->cpu_cyc[i] < t) {
                int c = z80_step(&b->cpu[i]);
                b->cpu_cyc[i] += c > 0 ? c : 4;
            }
        }
        b->cyc = t;
        while (b->n06_next >= 0 && b->n06_next <= b->cyc) {
            b->cpu[0].nmi = 1;
            b->n06_next += b->n06_per;
        }
    }
}

static void star_latch(galaga_t *b) {
    static const int pre_x[8] = {0, 1, 2, 3, -4, -3, -2, -1};
    int ix = b->vlatch[0] | (b->vlatch[1] << 1) | (b->vlatch[2] << 2);
    b->star_pre = 22 * 256 + pre_x[ix];
    b->star_post = 10 * 256;
    b->star_a = b->vlatch[3];
    b->star_b = b->vlatch[4] | 2;
    b->star_enable = b->vlatch[5];
    if (!b->star_enable) b->star_lfsr = 0x7fff;
}

static int nz_sample(galaga_t *b) {
    double mix = 0.0;
    int i;
    for (i = 0; i < 2; i++) {
        nz_voice *n = &b->nz[i];
        double w;
        if (!n->on) continue;
        b->nz_lfsr = b->nz_lfsr * 1664525u + 1013904223u;
        w = ((double)(int32_t)(b->nz_lfsr) / 2147483648.0);
        n->lp1 += n->a * (w - n->lp1);
        n->lp2 += n->a * (n->lp1 - n->lp2);
        mix += n->lp2 * n->env * n->gain;
        n->env *= n->decay;
        if (n->env < 0.03 || --n->left <= 0) n->on = 0;
    }
    return (int)(mix * NZ_GAIN);
}

static void audio_frame(galaga_t *b) {
    int16_t tmp[1024];
    int n;
    wsg_sync(b, b->cyc);
    while ((n = namco_wsg_take(b->wsg, tmp, 1024)) > 0) {
        int i;
        for (i = 0; i < n; i++) {
            int v = (int)(tmp[i] * WSG_GAIN);
            if (!b->dd) v += nz_sample(b);
            if (v > 32767) v = 32767;
            if (v < -32768) v = -32768;
            if (b->awr - b->ard >= AQ) b->ard++;
            b->aq[b->awr++ & (AQ - 1)] = (int16_t)v;
        }
    }
}

void galaga_frame(galaga_t *b) {
    if (!b->loaded) return;
    n51_poll(b);
    star_latch(b);
    run_to(b, b->frame_base + CYC_SUB2_NMI1);
    if (b->sub2_nmi_mask && b->run[2]) b->cpu[2].nmi = 1;
    run_to(b, b->frame_base + CYC_SUB2_NMI2);
    if (b->sub2_nmi_mask && b->run[2]) b->cpu[2].nmi = 1;
    run_to(b, b->frame_base + CYC_VBLANK);
    render(b);                              /* the picture is taken as vblank starts */
    if (b->main_irq_mask) b->cpu[0].irq = 1; /* level-triggered: the handler clears it via the latch */
    if (b->sub_irq_mask && b->run[1]) b->cpu[1].irq = 1;
    run_to(b, b->frame_base + CYC_FRAME);
    b->frame_base += CYC_FRAME;
    audio_frame(b);
    b->frames++;
}

int galaga_audio_avail(const galaga_t *b) { return (int)(b->awr - b->ard); }
int galaga_audio_take(galaga_t *b, int16_t *out, int max) {
    int n = (int)(b->awr - b->ard), i;
    if (n > max) n = max;
    for (i = 0; i < n; i++) out[i] = b->aq[b->ard++ & (AQ - 1)];
    return n;
}
void galaga_audio_drop(galaga_t *b, int keep) {
    int n = (int)(b->awr - b->ard);
    if (n > keep) b->ard += (unsigned)(n - keep);
}

/* ------------------------------------------------------------ loading */

int galaga_load_zip_mem(galaga_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const gg_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->rom, 0, sizeof b->rom);
    memset(b->gfx1, 0, sizeof b->gfx1); memset(b->gfx2, 0, sizeof b->gfx2);
    memset(b->gfx3, 0, sizeof b->gfx3); memset(b->gfx4, 0, sizeof b->gfx4);
    memset(b->proms, 0, sizeof b->proms); memset(b->wave, 0, sizeof b->wave);
    for (i = 0; i < s->count; i++) {
        const gg_rom *r = &gg_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst = NULL, *tmp;
        size_t cap = 0;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case R_MAIN: dst = b->rom[0]; cap = ROM_CPU; break;
        case R_SUB: dst = b->rom[1]; cap = ROM_CPU; break;
        case R_SUB2: dst = b->rom[2]; cap = ROM_CPU; break;
        case R_GFX1: dst = b->gfx1; cap = GFX1_SIZE; break;
        case R_GFX2: dst = b->gfx2; cap = GFX2_SIZE; break;
        case R_GFX3: dst = b->gfx3; cap = GFX3_SIZE; break;
        case R_GFX4: dst = b->gfx4; cap = GFX4_SIZE; break;
        case R_PROMS: dst = b->proms; cap = PROM_SIZE; break;
        default: dst = b->wave; cap = WAVE_SIZE; break;
        }
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn || r->off + (size_t)r->size > cap) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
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
        memcpy(dst + r->off, tmp, r->size);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int galaga_load_zip(galaga_t *b, const char *path, char *err, size_t errlen) {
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
    rc = galaga_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

/* gamebin: "APG1", machine id, 9 chunks (name[16], size, bytes) */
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

int galaga_write_gamebin(const galaga_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 9);
    if (put_chunk(out, "main", b->rom[0], ROM_CPU)) return -1;
    if (put_chunk(out, "sub", b->rom[1], ROM_CPU)) return -1;
    if (put_chunk(out, "sub2", b->rom[2], ROM_CPU)) return -1;
    if (put_chunk(out, "gfx1", b->gfx1, GFX1_SIZE)) return -1;
    if (put_chunk(out, "gfx2", b->gfx2, GFX2_SIZE)) return -1;
    if (put_chunk(out, "gfx3", b->gfx3, GFX3_SIZE)) return -1;
    if (put_chunk(out, "gfx4", b->gfx4, GFX4_SIZE)) return -1;
    if (put_chunk(out, "proms", b->proms, PROM_SIZE)) return -1;
    if (put_chunk(out, "namco", b->wave, WAVE_SIZE)) return -1;
    return 0;
}

int galaga_read_gamebin(galaga_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, i, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 9) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "main") == 0) { dst = b->rom[0]; want = ROM_CPU; }
        else if (strcmp(nm, "sub") == 0) { dst = b->rom[1]; want = ROM_CPU; }
        else if (strcmp(nm, "sub2") == 0) { dst = b->rom[2]; want = ROM_CPU; }
        else if (strcmp(nm, "gfx1") == 0) { dst = b->gfx1; want = GFX1_SIZE; }
        else if (strcmp(nm, "gfx2") == 0) { dst = b->gfx2; want = GFX2_SIZE; }
        else if (strcmp(nm, "gfx3") == 0) { dst = b->gfx3; want = GFX3_SIZE; }
        else if (strcmp(nm, "gfx4") == 0) { dst = b->gfx4; want = GFX4_SIZE; }
        else if (strcmp(nm, "proms") == 0) { dst = b->proms; want = PROM_SIZE; }
        else if (strcmp(nm, "namco") == 0) { dst = b->wave; want = WAVE_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Galaga board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

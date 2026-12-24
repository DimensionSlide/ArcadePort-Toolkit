/* Nintendo Donkey Kong board (TKG-04). Hardware reference: BSD-3-Clause MAME dkong driver
   (memory map, 8257 sprite DMA, per-scanline sprite buffer, sound CPU wiring). */
#include "arcadeport/boards/dkong.h"
#include "arcadeport/i8048.h"
#include "arcadeport/z80.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct dk_rom { const char *name; uint8_t region; uint16_t off, size; uint32_t crc; } dk_rom;
typedef struct dk_set { const char *set, *parent, *title; int first, count; } dk_set;
#include "dkong_sets.inc"

enum { R_MAIN = 0, R_SND = 1, R_GFX1 = 2, R_GFX2 = 3, R_PROMS = 4 };
enum { MAIN_SIZE = 0x4000, SND_SIZE = 0x1800, GFX1_SIZE = 0x1000, GFX2_SIZE = 0x2000, PROM_SIZE = 0x300 };
#define CYC_LINE 192                 /* 3.072 MHz / (6.144 MHz / 384) */
#define CYC_FRAME (264 * CYC_LINE)
#define MCU_PER_LINE 25              /* 6 MHz / 15 = 400 kHz machine cycles: 6600 per frame, 25 per line */
#define AUDIO_RING 16384
#define DK_PI 3.14159265358979323846

struct dkong {
    int id;
    const dk_set *set;
    z80_t cpu;
    z80_bus bus;
    i8048_t mcu;
    uint8_t main[MAIN_SIZE], snd[SND_SIZE], gfx1[GFX1_SIZE], gfx2[GFX2_SIZE], proms[PROM_SIZE];
    uint8_t tiles[256 * 64];     /* decoded 8x8, pens 0-3 */
    uint8_t sprites[128 * 256];  /* decoded 16x16 */
    uint32_t rgb[256];
    uint8_t ram[0xc00];          /* 6000-6bff */
    uint8_t sram[0x400];         /* 7000-73ff sprite RAM */
    uint8_t vram[0x400];         /* 7400-77ff */
    uint8_t dma[16];             /* P8257 registers */
    uint16_t dma16[8];
    int dma_ff;
    uint8_t nmi_mask, flip, sprite_bank, pal_bank, drq;
    uint8_t in0, in1, in2, dsw0;
    uint8_t cmd;                 /* 7c00 sound command latch (raw) */
    uint8_t l6h;                 /* 7d00-7d07 sound signal latch */
    uint8_t mcu_p2;              /* P2 as written by the 8035 */
    uint8_t dac;
    int loaded;
    int64_t cyc, frame_base;
    unsigned long frames;
    /* audio */
    int audio_rate;
    int16_t ring[AUDIO_RING];
    int rd, wr, count;
    double acc, accn;            /* DAC integration inside the current output sample */
    double lp_x1, lp_x2, lp_y1, lp_y2, hp_x, hp_y, hq_x, hq_y; /* output filters: 1.9 kHz Sallen-Key low pass, 34 Hz coupling high pass */
    uint8_t prev6h;
    double boom_gain;            /* 1.0, or louder for the power-on thump */
    double rc;                   /* signal-decay capacitor state, 1.0 = charged */
    int mcu_over;                /* MCU cycles run past the end of the previous scanline */
    double mcu_pos;              /* MCU cycles consumed in the audio timeline */
    double fx_t[5];
    double fx_ph[5];              /* effect clocks, <0 = idle */
    uint32_t noise;
    uint32_t native[DKONG_NATIVE_W * DKONG_NATIVE_H];
    uint32_t pix[DKONG_W * DKONG_H];
    char log[2048];
};

/* ------------------------------------------------------------ tables */

int dkong_set_count(void) { return DK_NSETS; }
int dkong_is_machine(int id) { return id >= DKONG_FIRST && id < DKONG_FIRST + DK_NSETS; }
static const dk_set *setp(int id) { return dkong_is_machine(id) ? &dk_sets[id - DKONG_FIRST] : NULL; }
const char *dkong_set_name(dkong_machine m) { const dk_set *s = setp(m); return s ? s->set : ""; }
const char *dkong_parent_name(dkong_machine m) { const dk_set *s = setp(m); return s ? s->parent : ""; }
const char *dkong_title(dkong_machine m) { const dk_set *s = setp(m); return s ? s->title : ""; }
int dkong_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < DK_NSETS; i++)
        if (strcmp(dk_sets[i].set, name) == 0) return DKONG_FIRST + i;
    return 0;
}

static void blog(dkong_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *dkong_load_log(const dkong_t *b) { return b->log; }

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

static int set_present(const dk_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const dk_rom *r = &dk_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int dkong_zip_set_ok(dkong_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!dkong_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int dkong_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < DK_NSETS && k < max; i++)
        if (set_present(&dk_sets[i], l, n)) ids[k++] = DKONG_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ setup */

/* ------------------------------------------------------------ setup */

/* Resistor-network response for the PROM codes of the 2K/2J colour PROMs (index = (2J nibble << 4) | 2K nibble).
   Measured as the 24-bit colours MAME 0.276 computes from its resistor model; used because the blue level
   depends on the other bits (emitter stage), so it is not a sum of independent weights. */
static const struct { uint8_t code; uint32_t rgb; } pal_codes[] = {
    {0x00,0xfefcff}, {0x03,0xf8f91a}, {0x0a,0xf5bca0}, {0x0b,0xf4ba15}, {0x13,0xee7511}, {0x15,0xf057e8},
    {0x1a,0xec3194}, {0x1d,0xeb0ce2}, {0x1f,0xe8070a}, {0x2e,0xd69e9f}, {0x5f,0xac0507}, {0x6c,0x9e9dff},
    {0x7f,0x8e0406}, {0xe0,0x14f3ff}, {0xe3,0x11ef12}, {0xfc,0x0403ff}, {0xfd,0x0402dc}, {0xff,0x000000}};

static uint32_t palette_entry(const dkong_t *b, int i) {
    static const int rl[8] = {20, 60, 100, 130, 158, 172, 214, 232}, gl[8] = {7, 49, 87, 117, 157, 186, 215, 243}, bl[4] = {10, 160, 220, 255};
    unsigned k = b->proms[i] & 15, j = b->proms[0x100 + i] & 15, code = (j << 4) | k;
    unsigned r, g, bb, n;
    if ((i & 3) == 0) return 0xff000000u; /* tri-state background is real black */
    for (n = 0; n < sizeof pal_codes / sizeof pal_codes[0]; n++)
        if (pal_codes[n].code == code) return 0xff000000u | pal_codes[n].rgb;
    r = (~(j >> 1)) & 7; g = (((~(j << 2)) & 4) | ((~(k >> 2)) & 3)) & 7; bb = (~k) & 3; /* the PROM bits are inverted */
    return 0xff000000u | ((uint32_t)rl[r] << 16) | ((uint32_t)gl[g] << 8) | (uint32_t)bl[bb];
}

static void decode_gfx(dkong_t *b) {
    int c, x, y, i;
    for (c = 0; c < 256; c++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                int msb = (b->gfx1[0x800 + c * 8 + y] >> (7 - x)) & 1, lsb = (b->gfx1[c * 8 + y] >> (7 - x)) & 1;
                b->tiles[c * 64 + y * 8 + x] = (uint8_t)(msb * 2 + lsb);
            }
    for (c = 0; c < 128; c++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                int o = c * 16 + y + (x >= 8 ? 0x800 : 0), bit = 7 - (x & 7);
                int msb = (b->gfx2[0x1000 + o] >> bit) & 1, lsb = (b->gfx2[o] >> bit) & 1;
                b->sprites[c * 256 + y * 16 + x] = (uint8_t)(msb * 2 + lsb);
            }
    for (i = 0; i < 256; i++) b->rgb[i] = palette_entry(b, i);
}

static int finish_load(dkong_t *b) {
    memcpy(b->snd + 0x800, b->snd, 0x800); /* s_3i_b is mapped twice (ROM_RELOAD) */
    decode_gfx(b);
    b->loaded = 1;
    dkong_reset(b);
    return 0;
}

dkong_t *dkong_create(dkong_machine m) {
    dkong_t *b;
    if (!dkong_is_machine(m)) return NULL;
    b = (dkong_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->audio_rate = 44100;
    return b;
}
void dkong_destroy(dkong_t *b) { free(b); }
dkong_machine dkong_machine_id(const dkong_t *b) { return b->id; }
void dkong_set_audio_rate(dkong_t *b, int rate) { if (rate >= 8000 && rate <= 192000) b->audio_rate = rate; }

/* ------------------------------------------------------------ DMA (sprite list copy 6900 -> 7000) */

static uint8_t rd_mem(dkong_t *b, uint16_t a, int effects);
static void wr_mem(dkong_t *b, uint16_t a, uint8_t d);

static void dma_run(dkong_t *b) {
    /* Memory-to-memory transfer: channel 0 is the source address, channel 1 the destination and
       its terminal count (low 14 bits = bytes - 1) sets the length. */
    uint16_t src = b->dma16[0], dst = b->dma16[2];
    int n = (b->dma16[3] & 0x3fff) + 1, i;
    if (n > 0x400) n = 0x400;
    for (i = 0; i < n; i++) wr_mem(b, (uint16_t)(dst + i), rd_mem(b, (uint16_t)(src + i), 0));
    b->cyc += n * 8; /* the Z80 is held while the 8257 owns the bus: 8 clocks per byte (a read and a write cycle of 4 clocks each); measured best of 3/4/6/8, see PROGRESS */
}

/* ------------------------------------------------------------ memory map */

static uint8_t rd_mem(dkong_t *b, uint16_t a, int effects) {
    if (a < 0x4000) return b->main[a];
    if (a >= 0x6000 && a < 0x6c00) return b->ram[a - 0x6000];
    if (a >= 0x7000 && a < 0x7400) return b->sram[a - 0x7000];
    if (a >= 0x7400 && a < 0x7800) return b->vram[a - 0x7400];
    if (a >= 0x7800 && a < 0x7810) return b->dma[a & 15];
    switch (a) {
    case 0x7c00: return b->in0;
    case 0x7c80: return b->in1;
    case 0x7d00: { uint8_t v = b->in2; if (!((b->mcu_p2 >> 4) & 1)) v |= 0x40; (void)effects; return v; }
    case 0x7d80: return b->dsw0;
    default: break;
    }
    return 0xff;
}
static uint8_t bus_read(void *ctx, uint16_t a) { return rd_mem((dkong_t *)ctx, a, 1); }

static void wr_mem(dkong_t *b, uint16_t a, uint8_t d) {
    if (a >= 0x6000 && a < 0x6c00) { b->ram[a - 0x6000] = d; return; }
    if (a >= 0x7000 && a < 0x7400) { b->sram[a - 0x7000] = d; return; }
    if (a >= 0x7400 && a < 0x7800) { b->vram[a - 0x7400] = d; return; }
    if (a >= 0x7800 && a < 0x7810) {
        int r = a & 15;
        if (r < 8) { /* channel address / count registers: low byte first, then high byte (shared flip-flop) */
            uint16_t v = b->dma16[r];
            v = b->dma_ff ? (uint16_t)((v & 0x00ff) | (d << 8)) : (uint16_t)((v & 0xff00) | d);
            b->dma16[r] = v;
            b->dma_ff ^= 1;
            b->dma[r] = d;
        } else { b->dma[r] = d; b->dma_ff = 0; }
        return;
    }
    if (a >= 0x7d00 && a < 0x7d08) { b->l6h = (uint8_t)((b->l6h & ~(1u << (a & 7))) | ((d & 1u) << (a & 7))); return; }
    switch (a) {
    case 0x7c00: b->cmd = d; break;
    case 0x7d80: b->mcu.irq_line = d ? 1 : 0; break;
    case 0x7d82: b->flip = d & 1; break;
    case 0x7d83: b->sprite_bank = d & 1; break;
    case 0x7d84: b->nmi_mask = d & 1; if (!b->nmi_mask) b->cpu.nmi = 0; break;
    case 0x7d85: { uint8_t was = b->drq; b->drq = d & 1; if (b->drq && !was) dma_run(b); } break;
    case 0x7d86: b->pal_bank = (uint8_t)((b->pal_bank & ~1) | (d & 1)); break;
    case 0x7d87: b->pal_bank = (uint8_t)((b->pal_bank & ~2) | ((d & 1) << 1)); break;
    default: break;
    }
}
static void bus_write(void *ctx, uint16_t a, uint8_t d) { wr_mem((dkong_t *)ctx, a, d); }
static uint8_t bus_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xff; }
static void bus_out(void *ctx, uint16_t port, uint8_t d) { (void)ctx; (void)port; (void)d; }

uint8_t dkong_peek(dkong_t *b, uint16_t addr) { return rd_mem(b, addr, 0); }
uint32_t dkong_pc(const dkong_t *b) { return b->cpu.pc; }
unsigned long dkong_frames_run(const dkong_t *b) { return b->frames; }

/* ------------------------------------------------------------ sound CPU wiring */

static uint8_t mcu_xin(void *ctx, uint8_t addr) {
    dkong_t *b = (dkong_t *)ctx;
    uint8_t page = (uint8_t)(b->mcu_p2 & 0x47);
    if (page & 0x40) return (uint8_t)((~b->cmd) & 0x0f); /* command latch (inverted), voice status = 0 */
    return b->snd[0x1000 + (page & 7) * 256 + addr];
}
static uint8_t mcu_p2_in(void *ctx) {
    dkong_t *b = (dkong_t *)ctx;
    uint8_t v = (uint8_t)((b->mcu_p2 & ~0x20) | (((b->l6h >> 3) & 1) << 5));
    return (uint8_t)(v ^ 0x20);
}
static void mcu_p1_out(void *ctx, uint8_t v) { ((dkong_t *)ctx)->dac = v; }
static void mcu_p2_out(void *ctx, uint8_t v) { ((dkong_t *)ctx)->mcu_p2 = v; }
static int mcu_t0(void *ctx) { return !((((dkong_t *)ctx)->l6h >> 5) & 1); }
static int mcu_t1(void *ctx) { return !((((dkong_t *)ctx)->l6h >> 4) & 1); }

void dkong_reset(dkong_t *b) {
    int i;
    b->bus.read = bus_read; b->bus.write = bus_write; b->bus.in = bus_in; b->bus.out = bus_out; b->bus.ctx = b;
    memset(&b->cpu, 0, sizeof b->cpu);
    b->cpu.bus = &b->bus;
    z80_reset(&b->cpu);
    memset(b->ram, 0, sizeof b->ram); memset(b->sram, 0, sizeof b->sram); memset(b->vram, 0, sizeof b->vram);
    memset(b->dma, 0, sizeof b->dma); memset(b->dma16, 0, sizeof b->dma16); b->dma_ff = 0;
    memset(&b->mcu, 0, sizeof b->mcu);
    b->mcu.rom = b->snd; b->mcu.ctx = b; b->mcu.xin = mcu_xin; b->mcu.p2_in = mcu_p2_in;
    b->mcu.p1_out = mcu_p1_out; b->mcu.p2_out = mcu_p2_out; b->mcu.t0 = mcu_t0; b->mcu.t1 = mcu_t1;
    i8048_reset(&b->mcu);
    b->nmi_mask = b->flip = b->sprite_bank = b->pal_bank = b->drq = 0;
    b->in0 = 0; b->in1 = 0; b->in2 = 0; b->dsw0 = 0x80; /* upright, 3 lives, bonus 7000, 1 coin / 1 credit */
    b->cmd = 0; b->l6h = 0; b->mcu_p2 = 0xff; b->dac = 0;
    b->cyc = b->frame_base = 0;
    b->frames = 0;
    b->rd = b->wr = b->count = 0;
    b->acc = b->accn = 0; b->mcu_pos = 0;
    for (i = 0; i < 5; i++) b->fx_t[i] = -1;
    b->noise = 0x1234567;
    b->mcu_over = 0; b->prev6h = 0; b->rc = 1.0;
    b->lp_x1 = b->lp_x2 = b->lp_y1 = b->lp_y2 = b->hp_x = b->hp_y = b->hq_x = b->hq_y = 0;
    b->fx_t[2] = 0; b->boom_gain = 1.6; /* the board thumps once at power-on (seen in MAME) */
}

/* ------------------------------------------------------------ input */

void dkong_set_controls(dkong_t *b, const dkong_controls *c) {
    uint8_t in0 = 0, in1 = 0, in2 = 0;
    /* 4-way sticks: horizontal wins over vertical when both axes are held */
    if (c->right[0]) in0 |= 0x01;
    if (c->left[0]) in0 |= 0x02;
    if (c->up[0]) in0 |= 0x04;
    if (c->down[0]) in0 |= 0x08;
    if (c->jump[0]) in0 |= 0x10;
    if (c->right[1]) in1 |= 0x01;
    if (c->left[1]) in1 |= 0x02;
    if (c->up[1]) in1 |= 0x04;
    if (c->down[1]) in1 |= 0x08;
    if (c->jump[1]) in1 |= 0x10;
    if (c->service) in2 |= 0x01;
    if (c->start[0]) in2 |= 0x04;
    if (c->start[1]) in2 |= 0x08;
    if (c->coin[0] || c->coin[1]) in2 |= 0x80;
    b->in0 = in0; b->in1 = in1; b->in2 = in2;
}

/* ------------------------------------------------------------ video */

static void draw_line(dkong_t *b, int y) { /* y = raw scanline 16..239 */
    uint32_t *row = &b->native[(y - 16) * DKONG_NATIVE_W];
    const uint8_t *cc = b->proms + 0x200;
    int x, offs, num = 0, ty = b->flip ? 255 - y : y;
    int add_y = b->flip ? 0xf7 : 0xf9, add_x = 0xf7;
    int vf = (y - 1) & 0xff;
    if (b->flip) vf ^= 0xff;
    for (x = 0; x < 256; x++) {
        int tx = b->flip ? 255 - x : x;
        int tile = (ty >> 3) * 32 + (tx >> 3);
        int col = (cc[tile & 31] & 15) | (b->pal_bank << 4);
        int pen = b->tiles[b->vram[tile] * 64 + (ty & 7) * 8 + (tx & 7)];
        row[x] = b->rgb[col * 4 + pen];
    }
    for (offs = b->sprite_bank << 9; num < 16 && offs < (b->sprite_bank << 9) + 0x200; offs += 4) {
        int sy = b->sram[offs];
        if (((sy + add_y + 1 + vf) & 0xf0) == 0xf0) {
            int code = (b->sram[offs + 1] & 0x7f) + ((b->sram[offs + 2] & 0x40) << 1);
            int color = (b->sram[offs + 2] & 0x0f) + 16 * b->pal_bank;
            int flipx = b->sram[offs + 2] & 0x80, flipy = b->sram[offs + 1] & 0x80;
            int sx = (b->sram[offs + 3] + add_x + 1) & 0xff;
            int r = (sy + add_y + 1 + vf) & 0x0f, k, pass;
            if (b->flip) { sx = (sx ^ 0xff) - 15; flipx = !flipx; }
            if (flipy) r = 15 - r;
            for (pass = 0; pass < 2; pass++) {
                int base = pass ? (b->flip ? sx + 256 : sx - 256) : sx;
                for (k = 0; k < 16; k++) {
                    int px = base + k, pen = b->sprites[code * 256 + r * 16 + (flipx ? 15 - k : k)];
                    if (pen && px >= 0 && px < 256) row[px] = b->rgb[color * 4 + pen];
                }
            }
            num++;
        }
    }
}

static void render(dkong_t *b) {
    int x, y;
    for (y = 16; y < 240; y++) draw_line(b, y);
    /* ROT90 (portrait, left side of the cabinet monitor up): pix(x, y) = native(row = x, col = W-1-y) */
    for (y = 0; y < DKONG_H; y++)
        for (x = 0; x < DKONG_W; x++)
            b->pix[y * DKONG_W + x] = b->native[x * DKONG_NATIVE_W + (DKONG_NATIVE_W - 1 - y)];
}
const uint32_t *dkong_pixels(const dkong_t *b) { return b->pix; }

/* ------------------------------------------------------------ audio */

static void push_sample(dkong_t *b, double v) {
    int s;
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    s = (int)(v * 30000.0);
    if (b->count < AUDIO_RING) { b->ring[b->wr] = (int16_t)s; b->wr = (b->wr + 1) % AUDIO_RING; b->count++; }
}

/* Approximations of the three discrete effects (walk, jump, boom) and the two spare triggers.
   t = seconds since the trigger. */
/* The board's amplifier: DAC -> 2-pole low pass (5.6k/5.6k, 22n/10n = 1916 Hz, Q 0.74) -> AC coupling
   (1k + 4.7uF = 34 Hz, then ~32 Hz), which removes the DAC's DC level. */
#define DAC_GAIN 0.00784 /* output units (1.0 = 30000) per DAC step */
static double out_filter(dkong_t *b, double x) {
    double w0 = 2.0 * DK_PI * 1916.0 / b->audio_rate, q = 0.74, al = sin(w0) / (2.0 * q), c = cos(w0);
    double b0 = (1 - c) / 2, b1 = 1 - c, b2 = (1 - c) / 2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    double y = (b0 * x + b1 * b->lp_x1 + b2 * b->lp_x2 - a1 * b->lp_y1 - a2 * b->lp_y2) / a0, hy, k;
    b->lp_x2 = b->lp_x1; b->lp_x1 = x; b->lp_y2 = b->lp_y1; b->lp_y1 = y;
    k = 1.0 / (1.0 + 2.0 * DK_PI * 34.0 / b->audio_rate);
    hy = k * (b->hp_y + y - b->hp_x);
    b->hp_x = y; b->hp_y = hy;
    /* second coupling stage: 150 ohm * 33 uF (the amplifier's input network, ~32 Hz) */
    k = 1.0 / (1.0 + 2.0 * DK_PI * 32.0 / b->audio_rate);
    y = k * (b->hq_y + hy - b->hq_x);
    b->hq_x = hy; b->hq_y = y;
    return y;
}

static double effects(dkong_t *b, double dt) {
    double out = 0;
    int i;
    for (i = 0; i < 5; i++) {
        double t = b->fx_t[i];
        if (t < 0) continue;
        switch (i) {
        case 0: { /* walk: short ~440-480 Hz footstep chirp, fast exponential decay (~0.11 s) */
            double f, env;
            if (t > 0.11) { b->fx_t[i] = -1; break; }
            f = 480.0 - 50.0 * sin(DK_PI * t / 0.11);
            b->fx_ph[i] += 2.0 * DK_PI * f * dt;
            if (b->fx_ph[i] > 2.0 * DK_PI) b->fx_ph[i] -= 2.0 * DK_PI;
            env = exp(-t / 0.032) * (t < 0.004 ? t / 0.004 : 1.0);
            out += 0.20 * env * (0.88 * sin(b->fx_ph[i]) + 0.12 * sin(2.0 * b->fx_ph[i]));
            break; }
        case 1: { /* jump: ~9.8 Hz warble between ~335 and ~465 Hz after ~260 Hz attack (~0.60 s) */
            double base, f, env;
            if (t > 0.60) { b->fx_t[i] = -1; break; }
            base = 400.0 - 140.0 * exp(-t / 0.045);
            f = base - 66.0 * cos(2.0 * DK_PI * 9.8 * t);
            b->fx_ph[i] += 2.0 * DK_PI * f * dt;
            if (b->fx_ph[i] > 2.0 * DK_PI) b->fx_ph[i] -= 2.0 * DK_PI;
            env = (t < 0.008 ? t / 0.008 : 1.0) * (t < 0.28 ? 1.0 : exp(-(t - 0.28) / 0.15));
            if (t > 0.54) env *= (0.60 - t) / 0.06;
            out += 0.11 * env * (0.88 * sin(b->fx_ph[i]) + 0.12 * sin(2.0 * b->fx_ph[i]));
            break; }
        case 2: { /* boom/stomp: decaying ~130 Hz thump, ~0.72 s */
            double env;
            if (t > 0.74) { b->fx_t[i] = -1; break; }
            b->fx_ph[i] += 2.0 * DK_PI * 130.0 * dt;
            if (b->fx_ph[i] > 2.0 * DK_PI) b->fx_ph[i] -= 2.0 * DK_PI;
            env = exp(-t / 0.23) * (t < 0.025 ? t / 0.025 : 1.0);
            if (t > 0.64) env *= (0.74 - t) / 0.10;
            out += b->boom_gain * 0.44 * env * sin(b->fx_ph[i]);
            break; }
        default: /* spare triggers: short bleep */
            if (t > 0.10) { b->fx_t[i] = -1; break; }
            out += 0.08 * sin(2 * DK_PI * 880.0 * t) * (1 - t / 0.10);
            break;
        }
        if (b->fx_t[i] >= 0) b->fx_t[i] += dt;
    }
    return out;
}

static void audio_run(dkong_t *b, int mcu_cycles) {
    double per_sample = 400000.0 / b->audio_rate;
    int c;
    uint8_t rise = (uint8_t)(b->l6h & ~b->prev6h);
    b->prev6h = b->l6h;
    if (rise & 1) { b->fx_t[0] = 0; b->fx_ph[0] = 0; }
    if (rise & 2) { b->fx_t[1] = 0; b->fx_ph[1] = 0; }
    if (rise & 4) { b->fx_t[2] = 0; b->fx_ph[2] = 0; b->boom_gain = 1.0; }
    if (rise & 0x40) b->fx_t[3] = 0;
    if (rise & 0x80) b->fx_t[4] = 0;
    c = b->mcu_over; /* cycles the last step ran past the previous line count toward this one */
    while (c < mcu_cycles) {
        int used = i8048_step(&b->mcu);
        double dac, g;
        /* P2.7 high: full level; low: the signal decays with R20 10k * C32 10uF = 0.1 s (MAME: DAC * (P2.7 + RC)) */
        if (b->mcu_p2 & 0x80) { b->rc = 1.0; g = 1.0; }
        else { b->rc *= 0.999975; g = b->rc; }
        dac = (double)b->dac * DAC_GAIN * g;
        b->acc += dac * used; b->accn += used;
        b->mcu_pos += used;
        c += used;
        while (b->accn >= per_sample) { /* box filter over one output sample */
            double over = b->accn - per_sample;
            double mix = (b->acc - dac * over) / per_sample;
            push_sample(b, out_filter(b, mix) + effects(b, 1.0 / b->audio_rate));
            b->acc = dac * over; b->accn = over;
        }
    }
    b->mcu_over = c - mcu_cycles;
}

int dkong_audio_avail(const dkong_t *b) { return b->count; }
int dkong_audio_take(dkong_t *b, int16_t *out, int max) {
    int n = b->count < max ? b->count : max, i;
    for (i = 0; i < n; i++) { out[i] = b->ring[b->rd]; b->rd = (b->rd + 1) % AUDIO_RING; }
    b->count -= n;
    return n;
}
void dkong_audio_drop(dkong_t *b, int keep) {
    while (b->count > keep) { b->rd = (b->rd + 1) % AUDIO_RING; b->count--; }
}

/* ------------------------------------------------------------ run */

static void run_to(dkong_t *b, int64_t target) {
    while (b->cyc < target) {
        int t = z80_step(&b->cpu);
        b->cyc += t > 0 ? t : 4;
    }
}

void dkong_frame(dkong_t *b) {
    int line;
    if (!b->loaded) return;
    for (line = 0; line < 264; line++) {
        if (line == 240) {
            render(b);
            if (b->nmi_mask) b->cpu.nmi = 1;
        }
        run_to(b, b->frame_base + (int64_t)(line + 1) * CYC_LINE);
        audio_run(b, MCU_PER_LINE);
    }
    b->frame_base += CYC_FRAME;
    b->frames++;
}

/* ------------------------------------------------------------ loading */

int dkong_load_zip_mem(dkong_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const dk_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->main, 0, sizeof b->main); memset(b->snd, 0, sizeof b->snd); memset(b->gfx1, 0, sizeof b->gfx1);
    memset(b->gfx2, 0, sizeof b->gfx2); memset(b->proms, 0, sizeof b->proms);
    for (i = 0; i < s->count; i++) {
        const dk_rom *r = &dk_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst, *tmp;
        size_t cap;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case R_MAIN: dst = b->main; cap = MAIN_SIZE; break;
        case R_SND: dst = b->snd; cap = SND_SIZE; break;
        case R_GFX1: dst = b->gfx1; cap = GFX1_SIZE; break;
        case R_GFX2: dst = b->gfx2; cap = GFX2_SIZE; break;
        default: dst = b->proms; cap = PROM_SIZE; break;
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

int dkong_load_zip(dkong_t *b, const char *path, char *err, size_t errlen) {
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
    rc = dkong_load_zip_mem(b, zip, (size_t)sz, err, errlen);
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

int dkong_write_gamebin(const dkong_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 5);
    if (put_chunk(out, "maincpu", b->main, MAIN_SIZE)) return -1;
    if (put_chunk(out, "soundcpu", b->snd, SND_SIZE)) return -1;
    if (put_chunk(out, "gfx1", b->gfx1, GFX1_SIZE)) return -1;
    if (put_chunk(out, "gfx2", b->gfx2, GFX2_SIZE)) return -1;
    if (put_chunk(out, "proms", b->proms, PROM_SIZE)) return -1;
    return 0;
}

int dkong_read_gamebin(dkong_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, i, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 5) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "maincpu") == 0) { dst = b->main; want = MAIN_SIZE; }
        else if (strcmp(nm, "soundcpu") == 0) { dst = b->snd; want = SND_SIZE; }
        else if (strcmp(nm, "gfx1") == 0) { dst = b->gfx1; want = GFX1_SIZE; }
        else if (strcmp(nm, "gfx2") == 0) { dst = b->gfx2; want = GFX2_SIZE; }
        else if (strcmp(nm, "proms") == 0) { dst = b->proms; want = PROM_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Donkey Kong board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

/* Konami Frogger board (Galaxian-derived video, two 8255s, sound Z80 with one AY-3-8910). Hardware reference:
   BSD-3-Clause MAME galaxian driver (frogger address map, 8255 wiring, sound map, tilemap column scroll, nibble swaps). */
#include "arcadeport/boards/frogger.h"
#include "arcadeport/ay8910.h"
#include "arcadeport/z80.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct fr_rom { const char *name; uint8_t region; uint16_t off, size; uint32_t crc; } fr_rom;
typedef struct fr_set { const char *set, *parent, *title; int first, count; } fr_set;
#include "frogger_sets.inc"

enum { R_MAIN = 0, R_SND = 1, R_GFX1 = 2, R_PROMS = 3 };
enum { MAIN_SIZE = 0x4000, SND_SIZE = 0x2000, GFX1_SIZE = 0x1000, PROM_SIZE = 0x20 };
#define CYC_LINE 192                  /* 3.072 MHz / (18.432 MHz / 1152) */
#define CYC_FRAME (264 * CYC_LINE)
#define SND_CLOCK (14318181.0 / 8.0)  /* sound Z80 and AY-3-8910 clock */
#define SND_PER_LINE (SND_CLOCK * 1152.0 / 18432000.0)
#define AUDIO_RING 16384
#define FR_PI 3.14159265358979323846

typedef struct ppi { uint8_t ctrl, out[3]; } ppi_t;

struct frogger {
    int id;
    const fr_set *set;
    z80_t cpu, scpu;
    z80_bus bus, sbus;
    uint8_t main[MAIN_SIZE], snd[SND_SIZE], gfx1[GFX1_SIZE], proms[PROM_SIZE];
    uint8_t tiles[256 * 64];      /* decoded 8x8, pens 0-3 */
    uint8_t sprites[64 * 256];    /* decoded 16x16 */
    uint32_t rgb[32];
    uint8_t ram[0x800];           /* 8000-87ff */
    uint8_t vram[0x400];          /* a800-abff (mirrored) */
    uint8_t oram[0x100];          /* b000-b0ff (mirrored): column scroll/colour, sprites */
    uint8_t ram_vb[0x800];
    uint16_t pc_vb;               /* main CPU program counter at the start of vertical blank (test hook) */
    uint8_t srm[0x400];           /* sound RAM 4000-43ff */
    uint8_t in0, in1, in2;        /* ports as the game sees them (active low) */
    uint8_t pend0, pend1, pend2;  /* ports waiting for the next vertical blank */
    uint8_t irq_en, nmi_line, flipx, flipy;
    ppi_t ppi[2];
    uint8_t latch, sctl;          /* sound command latch, sound control (bit 3 clocks the sound IRQ, bit 4 mutes) */
    int sirq_pending;
    int loaded;
    int64_t cyc, frame_base;
    int64_t scyc;                 /* sound CPU cycles run since reset */
    double sbudget;
    int ay_div;
    ay8910_t ay;
    unsigned long frames;
    /* audio */
    int audio_rate;
    int16_t ring[AUDIO_RING];
    int rd, wr, count;
    double acc, accn, tpos;
    double lp1, lp2, hp_x, hp_y;
    uint32_t native[FROGGER_NATIVE_W * FROGGER_NATIVE_H];
    uint32_t pix[FROGGER_W * FROGGER_H];
    char log[2048];
};

/* ------------------------------------------------------------ tables */

int frogger_set_count(void) { return FR_NSETS; }
int frogger_is_machine(int id) { return id >= FROGGER_FIRST && id < FROGGER_FIRST + FR_NSETS; }
static const fr_set *setp(int id) { return frogger_is_machine(id) ? &fr_sets[id - FROGGER_FIRST] : NULL; }
const char *frogger_set_name(frogger_machine m) { const fr_set *s = setp(m); return s ? s->set : ""; }
const char *frogger_parent_name(frogger_machine m) { const fr_set *s = setp(m); return s ? s->parent : ""; }
const char *frogger_title(frogger_machine m) { const fr_set *s = setp(m); return s ? s->title : ""; }
int frogger_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < FR_NSETS; i++)
        if (strcmp(fr_sets[i].set, name) == 0) return FROGGER_FIRST + i;
    return 0;
}

static void blog(frogger_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *frogger_load_log(const frogger_t *b) { return b->log; }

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

static int set_present(const fr_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const fr_rom *r = &fr_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int frogger_zip_set_ok(frogger_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!frogger_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int frogger_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < FR_NSETS && k < max; i++)
        if (set_present(&fr_sets[i], l, n)) ids[k++] = FROGGER_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ setup */

/* Resistor-network weights of the colour PROM (same method as MAME's resistor weight calculation):
   red and green have 1000 / 470 / 220 ohm resistors, blue 470 / 220 ohm, all against a 470 ohm pull-down,
   scaled so that the red/green full-scale value is 224. */
static void build_palette(frogger_t *b) {
    static const double rr[3] = {1000, 470, 220}, br[2] = {470, 220};
    double rw[3], bw[2], vall, scale, g;
    int i, n;
    g = 0;
    for (n = 0; n < 3; n++) g += 1.0 / rr[n];
    vall = g / (g + 1.0 / 470.0);
    scale = 224.0 / vall;
    for (n = 0; n < 3; n++) {
        double gt = g;
        rw[n] = (1.0 / rr[n]) / (gt + 1.0 / 470.0) * scale;
    }
    g = 0;
    for (n = 0; n < 2; n++) g += 1.0 / br[n];
    for (n = 0; n < 2; n++) bw[n] = (1.0 / br[n]) / (g + 1.0 / 470.0) * scale;
    for (i = 0; i < 32; i++) {
        unsigned p = b->proms[i];
        int r = (int)(rw[0] * (p & 1) + rw[1] * ((p >> 1) & 1) + rw[2] * ((p >> 2) & 1) + 0.5);
        int gr = (int)(rw[0] * ((p >> 3) & 1) + rw[1] * ((p >> 4) & 1) + rw[2] * ((p >> 5) & 1) + 0.5);
        int bl = (int)(bw[0] * ((p >> 6) & 1) + bw[1] * ((p >> 7) & 1) + 0.5);
        b->rgb[i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)gr << 8) | (uint32_t)bl;
    }
}

static uint8_t swap01(uint8_t v) { return (uint8_t)((v & 0xfc) | ((v & 1) << 1) | ((v >> 1) & 1)); }

static void decode_gfx(frogger_t *b) {
    int c, x, y;
    for (c = 0; c < 256; c++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                int p0 = (b->gfx1[c * 8 + y] >> (7 - x)) & 1, p1 = (b->gfx1[0x800 + c * 8 + y] >> (7 - x)) & 1;
                b->tiles[c * 64 + y * 8 + x] = (uint8_t)(p0 * 2 + p1);
            }
    for (c = 0; c < 64; c++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                int o = c * 32 + (y & 7) + (y >= 8 ? 16 : 0) + (x >= 8 ? 8 : 0), bit = 7 - (x & 7);
                int p0 = (b->gfx1[o] >> bit) & 1, p1 = (b->gfx1[0x800 + o] >> bit) & 1;
                b->sprites[c * 256 + y * 16 + x] = (uint8_t)(p0 * 2 + p1);
            }
}

static int finish_load(frogger_t *b) {
    int i;
    for (i = 0; i < 0x800; i++) b->snd[i] = swap01(b->snd[i]);     /* first sound ROM: D0 and D1 swapped */
    for (i = 0x800; i < 0x1000; i++) b->gfx1[i] = swap01(b->gfx1[i]); /* second graphics ROM: D0 and D1 swapped */
    decode_gfx(b);
    build_palette(b);
    b->loaded = 1;
    frogger_reset(b);
    return 0;
}

frogger_t *frogger_create(frogger_machine m) {
    frogger_t *b;
    if (!frogger_is_machine(m)) return NULL;
    b = (frogger_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->audio_rate = 44100;
    return b;
}
void frogger_destroy(frogger_t *b) { free(b); }
frogger_machine frogger_machine_id(const frogger_t *b) { return b->id; }
void frogger_set_audio_rate(frogger_t *b, int rate) { if (rate >= 8000 && rate <= 192000) b->audio_rate = rate; }

/* ------------------------------------------------------------ 8255 (mode 0) */

static uint8_t ppi0_in(frogger_t *b, int port) { return port == 0 ? b->in0 : port == 1 ? b->in1 : b->in2; }

static void ppi1_out(frogger_t *b, int port, uint8_t d) {
    if (port == 0) b->latch = d;
    else if (port == 1) {
        uint8_t old = b->sctl;
        b->sctl = d;
        if ((old & 0x08) && !(d & 0x08)) b->sirq_pending = 1; /* inverse of bit 3 clocks the sound IRQ flip-flop */
    }
}

static void ppi_outputs(frogger_t *b, int n, int port) { if (n == 1) ppi1_out(b, port, b->ppi[1].out[port]); }

static uint8_t ppi_read(frogger_t *b, int n, int reg) {
    ppi_t *p = &b->ppi[n];
    uint8_t in = 0, v;
    switch (reg) {
    case 0:
        if (p->ctrl & 0x10) return n == 0 ? ppi0_in(b, 0) : 0;
        return p->out[0];
    case 1:
        if (p->ctrl & 0x02) return n == 0 ? ppi0_in(b, 1) : 0;
        return p->out[1];
    case 2:
        if (n == 0) in = ppi0_in(b, 2);
        v = 0;
        v |= (p->ctrl & 0x08) ? (uint8_t)(in & 0xf0) : (uint8_t)(p->out[2] & 0xf0);
        v |= (p->ctrl & 0x01) ? (uint8_t)(in & 0x0f) : (uint8_t)(p->out[2] & 0x0f);
        return v;
    default: return p->ctrl;
    }
}

static void ppi_write(frogger_t *b, int n, int reg, uint8_t d) {
    ppi_t *p = &b->ppi[n];
    switch (reg) {
    case 0: p->out[0] = d; ppi_outputs(b, n, 0); break;
    case 1: p->out[1] = d; ppi_outputs(b, n, 1); break;
    case 2: p->out[2] = d; ppi_outputs(b, n, 2); break;
    default:
        if (d & 0x80) { /* mode set: output latches are cleared and driven out */
            p->ctrl = d;
            p->out[0] = p->out[1] = p->out[2] = 0;
            ppi_outputs(b, n, 0); ppi_outputs(b, n, 1); ppi_outputs(b, n, 2);
        } else { /* bit set / reset of port C */
            int bit = (d >> 1) & 7;
            if (d & 1) p->out[2] |= (uint8_t)(1u << bit); else p->out[2] &= (uint8_t)~(1u << bit);
            ppi_outputs(b, n, 2);
        }
        break;
    }
}

/* ------------------------------------------------------------ memory map (main CPU) */

static uint8_t rd_mem(frogger_t *b, uint16_t a) {
    if (a < 0x4000) return b->main[a];
    if (a >= 0x8000 && a < 0x8800) return b->ram[a - 0x8000];
    if (a >= 0x8800 && a < 0x9000) return 0xff; /* watchdog reset */
    if (a >= 0xa800 && a < 0xb000) return b->vram[a & 0x3ff];
    if (a >= 0xb000 && a < 0xb800) return b->oram[a & 0xff];
    if (a >= 0xc000) {
        uint16_t off = (uint16_t)(a - 0xc000);
        uint8_t r = 0xff;
        if (off & 0x1000) r &= ppi_read(b, 1, (off >> 1) & 3);
        if (off & 0x2000) r &= ppi_read(b, 0, (off >> 1) & 3);
        return r;
    }
    return 0xff;
}
static uint8_t bus_read(void *ctx, uint16_t a) { return rd_mem((frogger_t *)ctx, a); }

static void wr_mem(frogger_t *b, uint16_t a, uint8_t d) {
    if (a >= 0x8000 && a < 0x8800) { b->ram[a - 0x8000] = d; return; }
    if (a >= 0xa800 && a < 0xb000) { b->vram[a & 0x3ff] = d; return; }
    if (a >= 0xb000 && a < 0xb800) { b->oram[a & 0xff] = d; return; }
    if (a >= 0xb800 && a < 0xc000) {
        switch (a & 0x1c) {
        case 0x08: b->irq_en = d & 1; if (!b->irq_en) b->nmi_line = 0; break;
        case 0x0c: b->flipy = d & 1; break;
        case 0x10: b->flipx = d & 1; break;
        default: break; /* coin counters */
        }
        return;
    }
    if (a >= 0xc000) {
        uint16_t off = (uint16_t)(a - 0xc000);
        if (off & 0x1000) ppi_write(b, 1, (off >> 1) & 3, d);
        if (off & 0x2000) ppi_write(b, 0, (off >> 1) & 3, d);
    }
}
static void bus_write(void *ctx, uint16_t a, uint8_t d) { wr_mem((frogger_t *)ctx, a, d); }
static uint8_t bus_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xff; }
static void bus_out(void *ctx, uint16_t port, uint8_t d) { (void)ctx; (void)port; (void)d; }

uint8_t frogger_peek(frogger_t *b, uint16_t addr) { return rd_mem(b, addr); }
uint8_t frogger_peek_vblank(const frogger_t *b, uint16_t addr) {
    if (addr == 0x9000) return (uint8_t)b->pc_vb; /* test hook: PC at vblank, low and high byte */
    if (addr == 0x9001) return (uint8_t)(b->pc_vb >> 8);
    return (addr >= 0x8000 && addr < 0x8800) ? b->ram_vb[addr - 0x8000] : 0;
}
uint32_t frogger_pc(const frogger_t *b) { return b->cpu.pc; }
unsigned long frogger_frames_run(const frogger_t *b) { return b->frames; }

/* ------------------------------------------------------------ sound CPU */

static uint8_t sound_timer(frogger_t *b) {
    /* Konami sound timer: the sound CPU clock times 8 counts through 16*16*2*8*5*2 = 40960 states; frogger swaps bits 3 and 5 */
    uint32_t cycles = (uint32_t)((uint64_t)b->scyc * 8 % 40960u);
    uint8_t hibit = 0, v;
    if (cycles >= 20480u) { hibit = 1; cycles -= 20480u; }
    v = (uint8_t)((hibit << 7) | (((cycles >> 14) & 1) << 6) | (((cycles >> 13) & 1) << 5) | (((cycles >> 11) & 1) << 4) | 0x0e);
    return (uint8_t)((v & 0xd7) | ((v & 0x08) << 2) | ((v & 0x20) >> 2));
}

static uint8_t srd(void *ctx, uint16_t a) {
    frogger_t *b = (frogger_t *)ctx;
    a &= 0x7fff;
    if (a < 0x2000) return b->snd[a];
    if (a >= 0x4000 && a < 0x6000) return b->srm[a & 0x3ff];
    return 0;
}
static void swr(void *ctx, uint16_t a, uint8_t d) {
    frogger_t *b = (frogger_t *)ctx;
    a &= 0x7fff;
    if (a >= 0x4000 && a < 0x6000) b->srm[a & 0x3ff] = d;
}
static uint8_t sin_(void *ctx, uint16_t port) {
    frogger_t *b = (frogger_t *)ctx;
    if (port & 0x40) {
        if (b->ay.latch == 14) return b->latch;
        if (b->ay.latch == 15) return sound_timer(b);
        return ay8910_read(&b->ay);
    }
    return 0xff;
}
static void sout(void *ctx, uint16_t port, uint8_t d) {
    frogger_t *b = (frogger_t *)ctx;
    if (port & 0x40) ay8910_data(&b->ay, d);
    else if (port & 0x80) ay8910_address(&b->ay, d);
}

void frogger_reset(frogger_t *b) {
    b->bus.read = bus_read; b->bus.write = bus_write; b->bus.in = bus_in; b->bus.out = bus_out; b->bus.ctx = b;
    b->sbus.read = srd; b->sbus.write = swr; b->sbus.in = sin_; b->sbus.out = sout; b->sbus.ctx = b;
    memset(&b->cpu, 0, sizeof b->cpu); b->cpu.bus = &b->bus; z80_reset(&b->cpu); b->cpu.exact_idx_timing = 1;
    memset(&b->scpu, 0, sizeof b->scpu); b->scpu.bus = &b->sbus; z80_reset(&b->scpu); b->scpu.exact_idx_timing = 1;
    memset(b->ram, 0, sizeof b->ram); memset(b->vram, 0, sizeof b->vram); memset(b->oram, 0, sizeof b->oram);
    memset(b->srm, 0, sizeof b->srm); memset(b->ram_vb, 0, sizeof b->ram_vb);
    memset(b->ppi, 0, sizeof b->ppi);
    b->ppi[0].ctrl = b->ppi[1].ctrl = 0x9b; /* 8255 reset state: mode 0, every port an input */
    b->in0 = b->pend0 = 0xff; b->in1 = b->pend1 = 0xfc; b->in2 = b->pend2 = 0xf1; /* 3 lives, 1 coin / 1 credit, upright */
    b->irq_en = b->nmi_line = b->flipx = b->flipy = 0;
    b->latch = b->sctl = 0; b->sirq_pending = 0;
    b->cyc = b->frame_base = 0; b->scyc = 0; b->sbudget = 0; b->ay_div = 0;
    b->frames = 0;
    ay8910_init(&b->ay);
    b->ay.noise_prescale = 1;
    b->rd = b->wr = b->count = 0;
    b->acc = b->accn = b->tpos = 0;
    b->lp1 = b->lp2 = b->hp_x = b->hp_y = 0;
}

/* ------------------------------------------------------------ input */
void frogger_set_controls(frogger_t *b, const frogger_controls *c) {
    uint8_t i0 = 0xff, i1 = 0xfc, i2 = 0xf1;
    /* 4-way sticks: horizontal wins over vertical when both axes are held */
    int up0 = c->up[0], down0 = c->down[0], up1 = c->up[1], down1 = c->down[1];
    if (c->left[0] || c->right[0]) up0 = down0 = 0;
    if (c->left[1] || c->right[1]) up1 = down1 = 0;
    if (c->right[0]) i0 &= (uint8_t)~0x10;
    if (c->left[0]) i0 &= (uint8_t)~0x20;
    if (up0) i2 &= (uint8_t)~0x10;
    if (down0) i2 &= (uint8_t)~0x40;
    if (up1) i0 &= (uint8_t)~0x01;
    if (c->right[1]) i1 &= (uint8_t)~0x10;
    if (c->left[1]) i1 &= (uint8_t)~0x20;
    if (down1) i2 &= (uint8_t)~0x01;
    if (c->service) i0 &= (uint8_t)~0x04;
    if (c->coin[1]) i0 &= (uint8_t)~0x40;
    if (c->coin[0]) i0 &= (uint8_t)~0x80;
    if (c->start[1]) i1 &= (uint8_t)~0x40;
    if (c->start[0]) i1 &= (uint8_t)~0x80;
    b->pend0 = i0; b->pend1 = i1; b->pend2 = i2;
}

/* ------------------------------------------------------------ video */

static void draw_line(frogger_t *b, int y) { /* y = raw scanline 16..239 */
    uint32_t *row = &b->native[(y - 16) * FROGGER_NATIVE_W];
    int x, n;
    for (x = 0; x < 256; x++) row[x] = x < 128 ? 0xff000047u : 0xff000000u; /* blue water half behind the tiles */
    for (x = 0; x < 256; x++) {
        int col = x >> 3;
        int scroll = (uint8_t)((b->oram[col * 2] >> 4) | (b->oram[col * 2] << 4)); /* nibbles swapped entering the adder */
        int ty = (y + scroll) & 255;
        int attr = b->oram[col * 2 + 1] & 7;
        int color = ((attr >> 1) & 3) | ((attr << 2) & 4);
        int pen = b->tiles[b->vram[(ty >> 3) * 32 + col] * 64 + (ty & 7) * 8 + (x & 7)];
        if (pen) row[x] = b->rgb[color * 4 + pen];
    }
    for (n = 7; n >= 0; n--) {
        const uint8_t *s = &b->oram[0x40 + n * 4];
        int b0 = (uint8_t)((s[0] >> 4) | (s[0] << 4));
        int sy = (uint8_t)(240 - (b0 - (n < 3 ? 1 : 0)));
        int code = s[1] & 0x3f, flipx = s[1] & 0x40, flipy = s[1] & 0x80;
        int attr = s[2] & 7, color = ((attr >> 1) & 3) | ((attr << 2) & 4);
        int sx = (uint8_t)(s[3] + 1), r = y - sy, k;
        if (r < 0 || r > 15) continue;
        if (flipy) r = 15 - r;
        for (k = 0; k < 16; k++) {
            int px = sx + k, pen = b->sprites[code * 256 + r * 16 + (flipx ? 15 - k : k)];
            if (pen && px >= 17 && px < 256) row[px] = b->rgb[color * 4 + pen]; /* the first 17 pixels are clipped at the line buffer */
        }
    }
}

static void present(frogger_t *b) {
    int x, y;
    /* ROT90 (portrait, clockwise): pix(x, y) = native(row = H-1-x, col = y) */
    for (y = 0; y < FROGGER_H; y++)
        for (x = 0; x < FROGGER_W; x++) {
            int r = FROGGER_NATIVE_H - 1 - x, c = y;
            if (b->flipy) r = FROGGER_NATIVE_H - 1 - r;
            if (b->flipx) c = FROGGER_NATIVE_W - 1 - c;
            b->pix[y * FROGGER_W + x] = b->native[r * FROGGER_NATIVE_W + c];
        }
}
const uint32_t *frogger_pixels(const frogger_t *b) { return b->pix; }

/* ------------------------------------------------------------ audio */

static void push_sample(frogger_t *b, double v) {
    int s;
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    s = (int)(v * 30000.0);
    if (b->count < AUDIO_RING) { b->ring[b->wr] = (int16_t)s; b->wr = (b->wr + 1) % AUDIO_RING; b->count++; }
}

#define AY_GAIN 2.4 /* output units (1.0 = 30000) for all three channels at full volume; fitted against MAME, see PROGRESS */

static void audio_tick(frogger_t *b) { /* one AY step: clock / 8 */
    double dt = 1.0 / (SND_CLOCK / 8.0), v = ay8910_tick(&b->ay, 1) / 383.0 * AY_GAIN * (3.0 / 3.0);
    if (b->sctl & 0x10) v = 0; /* PPI port B bit 4 = sound disable */
    b->acc += v; b->accn += 1;
    b->tpos += dt;
    if (b->tpos >= 1.0 / b->audio_rate) {
        double s = b->acc / b->accn, w;
        b->tpos -= 1.0 / b->audio_rate;
        b->acc = b->accn = 0;
        /* one-pole low pass then AC coupling */
        w = 1.0 - exp(-2.0 * FR_PI * 6000.0 / b->audio_rate);
        b->lp1 += w * (s - b->lp1);
        {
            double k = 1.0 / (1.0 + 2.0 * FR_PI * 20.0 / b->audio_rate), y = k * (b->hp_y + b->lp1 - b->hp_x);
            b->hp_x = b->lp1; b->hp_y = y;
            push_sample(b, y);
        }
    }
}

int frogger_audio_avail(const frogger_t *b) { return b->count; }
int frogger_audio_take(frogger_t *b, int16_t *out, int max) {
    int n = b->count < max ? b->count : max, i;
    for (i = 0; i < n; i++) { out[i] = b->ring[b->rd]; b->rd = (b->rd + 1) % AUDIO_RING; }
    b->count -= n;
    return n;
}
void frogger_audio_drop(frogger_t *b, int keep) {
    while (b->count > keep) { b->rd = (b->rd + 1) % AUDIO_RING; b->count--; }
}

static void sound_run(frogger_t *b) { /* one scanline of the sound CPU */
    b->sbudget += SND_PER_LINE;
    while (b->sbudget >= 1.0) {
        int t, take = 0;
        if (b->sirq_pending) { b->scpu.irq = 1; b->sirq_pending = 0; } /* HOLD_LINE: stays until acknowledged */
        if (b->scpu.irq && b->scpu.iff1 && !b->scpu.ei_delay) take = 1;
        t = z80_step(&b->scpu);
        if (t <= 0) t = 4;
        if (take) { b->scpu.irq = 0; t += 13; } /* accepting a maskable interrupt (IM 1) costs 13 T-states that the core does not count */
        b->scyc += t;
        b->sbudget -= t;
        b->ay_div += t;
        while (b->ay_div >= 8) { b->ay_div -= 8; audio_tick(b); }
    }
}

/* ------------------------------------------------------------ run */

static void run_to(frogger_t *b, int64_t target) {
    while (b->cyc < target) {
        int t = z80_step(&b->cpu);
        b->cyc += t > 0 ? t : 4;
    }
}

void frogger_frame(frogger_t *b) {
    int i;
    if (!b->loaded) return;
    /* MAME starts the screen in vertical blank, so the CPU's time zero is the start of vblank (line 240) and a frame
       here runs lines 240..263 and then 0..239. */
    for (i = 0; i < 264; i++) {
        int line = (i + 240) % 264;
        if (i == 0) { /* start of vertical blank */
            memcpy(b->ram_vb, b->ram, sizeof b->ram_vb);
            b->pc_vb = b->cpu.pc;
            if (b->irq_en && !b->nmi_line) { b->nmi_line = 1; b->cpu.nmi = 1; b->cyc += 11; } /* the CPU core does not count the 11 T-states of accepting an NMI */
        }
        if (line >= 16 && line < 240) draw_line(b, line); /* drawn before the CPU runs this line, like MAME's partial updates */
        run_to(b, b->frame_base + (int64_t)(i + 1) * CYC_LINE);
        sound_run(b);
    }
    present(b);
    /* the next vertical blank begins here: MAME's frame callback reads the inputs now (as they stood during this frame) */
    b->in0 = b->pend0; b->in1 = b->pend1; b->in2 = b->pend2;
    b->frame_base += CYC_FRAME;
    b->frames++;
}

/* ------------------------------------------------------------ loading */

int frogger_load_zip_mem(frogger_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const fr_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->main, 0, sizeof b->main); memset(b->snd, 0, sizeof b->snd); memset(b->gfx1, 0, sizeof b->gfx1);
    memset(b->proms, 0, sizeof b->proms);
    for (i = 0; i < s->count; i++) {
        const fr_rom *r = &fr_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst, *tmp;
        size_t cap;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case R_MAIN: dst = b->main; cap = MAIN_SIZE; break;
        case R_SND: dst = b->snd; cap = SND_SIZE; break;
        case R_GFX1: dst = b->gfx1; cap = GFX1_SIZE; break;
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

int frogger_load_zip(frogger_t *b, const char *path, char *err, size_t errlen) {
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
    rc = frogger_load_zip_mem(b, zip, (size_t)sz, err, errlen);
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

int frogger_write_gamebin(const frogger_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 4);
    if (put_chunk(out, "maincpu", b->main, MAIN_SIZE)) return -1;
    if (put_chunk(out, "audiocpu", b->snd, SND_SIZE)) return -1;
    if (put_chunk(out, "gfx1", b->gfx1, GFX1_SIZE)) return -1;
    if (put_chunk(out, "proms", b->proms, PROM_SIZE)) return -1;
    return 0;
}

int frogger_read_gamebin(frogger_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, i, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 4) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "maincpu") == 0) { dst = b->main; want = MAIN_SIZE; }
        else if (strcmp(nm, "audiocpu") == 0) { dst = b->snd; want = SND_SIZE; }
        else if (strcmp(nm, "gfx1") == 0) { dst = b->gfx1; want = GFX1_SIZE; }
        else if (strcmp(nm, "proms") == 0) { dst = b->proms; want = PROM_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Frogger board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

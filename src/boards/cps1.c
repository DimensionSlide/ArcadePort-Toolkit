/* Capcom CPS-1 board (Phase 14): Street Fighter II family. 68000 (Musashi, MIT),
   Z80 + YM2151 + OKI MSM6295 sound, CPS-A / CPS-B video. Behaviour follows the
   BSD-3-Clause MAME cps1 driver as a hardware reference. Bring your own files:
   no ROM data lives here. */
#include "arcadeport/boards/cps1.h"
#include "arcadeport/okim6295.h"
#include "arcadeport/ym2151.h"
#include "arcadeport/z80.h"
#include "m68k.h"
#include "m68k_bus.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define ROM_SIZE 0x400000u
#define MAIN_KEEP 0x200000u   /* bytes of the 68000 ROM kept in a game image (sets use <= 0x180000) */
#define GFX_SIZE 0x600000u
#define Z_SIZE 0x18000u
#define OKI_SIZE 0x40000u
#define GFXRAM_WORDS 0x18000
#define OBJ_WORDS 0x400
#define AUDIO_Q 16384

typedef struct c1_rom { const char *name; uint8_t region, mode; uint32_t offset, size, crc; } c1_rom;
/* region: 0 main (68000), 1 gfx (64-bit word interleave), 2 audio Z80, 3 OKI samples.
   mode (main): 0 even bytes, 1 odd bytes, 2 little-endian words. */
typedef struct c1_set { const char *set, *parent, *title; int cfg, first, count, m68k_hz; } c1_set;
enum { CPS1_CFG_B11 = 0, CPS1_CFG_B21 = 1 };
#include "cps1_sets.inc"

/* CPS-B variant: where the layer control, priority masks and palette control live,
   how the layer-enable bits are wired, the board-ID read-back and the extra-button port. */
typedef struct c1_cfg { int id_off, id_val, layer, pal, prio[4], mask[3], in2, mult; } c1_cfg;
static const c1_cfg k_cfg[2] = {
    /* CPS-B-11 (sf2 World 910522) */
    { 0x32, 0x0401, 0x26, 0x30, {0x28, 0x2a, 0x2c, 0x2e}, {0x08, 0x10, 0x20}, 0x36, 0 },
    /* CPS-B-21 (Champion Edition / Hyper Fighting): no ID read-back, multiply registers */
    { -1, 0, 0x26, 0x30, {0x28, 0x2a, 0x2c, 0x2e}, {0x02, 0x04, 0x08}, 0x36, 1 },
};

struct cps1 {
    int id;
    const c1_set *set;
    const c1_cfg *cfg;
    uint8_t *rom;             /* 0x400000, big-endian bytes */
    uint8_t *gfx;             /* 0x600000 raw (as loaded, 64-bit interleave) */
    uint8_t zrom[Z_SIZE];
    uint8_t oki_rom[OKI_SIZE];
    uint8_t *t8a, *t8b, *t16, *t32;
    uint32_t n8, n16, n32;

    uint16_t ram[0x8000];
    uint16_t gfxram[GFXRAM_WORDS];
    uint16_t cps_a[0x20], cps_b[0x20];
    uint16_t objbuf[OBJ_WORDS];
    uint32_t mult_a, mult_b;

    z80_t z80;
    z80_bus zbus;
    uint8_t zram[0x800];
    int zbank;
    uint8_t latch, latch2;
    double zdebt, zcredit;
    ym2151_t ym;
    okim6295_t oki;
    double oki_acc;
    int oki_last;

    cps1_controls ctl;

    uint32_t pal[0xc00];
    uint32_t pixels[CPS1_W * CPS1_H];
    uint16_t spr_col[CPS1_W * CPS1_H];
    uint8_t spr_on[CPS1_W * CPS1_H];
    uint16_t line_col[3][CPS1_W];
    uint8_t line_pen[3][CPS1_W];
    uint8_t line_grp[3][CPS1_W];
    uint8_t line_opq[3][CPS1_W];

    int16_t aq[AUDIO_Q * 2];
    int aq_head, aq_count;
    double rs_pos;
    int16_t rs_prev[2], rs_cur[2];
    int rs_primed;

    char log[8192];
    size_t log_len;
    int loaded;
};

/* Calibrated against MAME (pixel-exact title, select and fight screens): the visible window starts
   64 pixels / 16 lines into the 512 x 256 bitmap; objects use bitmap coordinates; mixer gains were
   matched to MAME's output level (YM2151 about 0.35 and OKI 0.30 of full scale in its sound routes). */
#define C1_WIN_X 64
#define C1_WIN_Y 16
#define C1_SPR_X (-64)
#define C1_SPR_Y (-16)
#define C1_GAIN_YM 0.74
#define C1_GAIN_OKI 1.10

static cps1_t *g_cur;

static void blog(cps1_t *b, const char *fmt, ...) {
    va_list ap;
    int n;
    if (b->log_len >= sizeof b->log - 1) return;
    va_start(ap, fmt);
    n = vsnprintf(b->log + b->log_len, sizeof b->log - b->log_len, fmt, ap);
    va_end(ap);
    if (n > 0) b->log_len += (size_t)n;
    if (b->log_len >= sizeof b->log) b->log_len = sizeof b->log - 1;
}
const char *cps1_load_log(const cps1_t *b) { return b->log; }

/* ------------------------------------------------------------ set table */

int cps1_set_count(void) { return C1_NSETS; }
int cps1_is_machine(int id) { return id >= CPS1_FIRST && id < CPS1_FIRST + C1_NSETS; }
static const c1_set *setp(int id) { return &c1_sets[id - CPS1_FIRST]; }
const char *cps1_set_name(cps1_machine m) { return cps1_is_machine(m) ? setp(m)->set : ""; }
const char *cps1_parent_name(cps1_machine m) { return cps1_is_machine(m) ? setp(m)->parent : ""; }
const char *cps1_title(cps1_machine m) { return cps1_is_machine(m) ? setp(m)->title : ""; }
int cps1_machine_by_set(const char *set) {
    int i;
    if (!set) return 0;
    for (i = 0; i < C1_NSETS; i++) if (strcmp(c1_sets[i].set, set) == 0) return CPS1_FIRST + i;
    return 0;
}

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
static int set_present(const c1_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const c1_rom *r = &c1_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}
int cps1_zip_set_ok(cps1_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!cps1_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}
int cps1_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < C1_NSETS && k < max; i++)
        if (set_present(&c1_sets[i], l, n)) ids[k++] = CPS1_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ graphics */

/* MAME numbers bits MSB-first inside each byte; the four bit planes of eight pixels
   are four consecutive bytes. */
static uint8_t pen_at(const uint8_t *g, uint32_t bit) {
    uint32_t p = 0;
    int k;
    static const int plane[4] = { 0, 8, 16, 24 };
    for (k = 0; k < 4; k++) {
        uint32_t bb = bit + (uint32_t)plane[k];
        p |= (uint32_t)((g[bb >> 3] >> (7 - (bb & 7))) & 1) << k;
    }
    return (uint8_t)p;
}
/* Tile of size n (8, 16, 32): row stride n*4 bits, each group of 8 pixels 32 bits apart. */
static uint8_t pen_n(const uint8_t *g, uint32_t tile_bits, int n, int x, int y) {
    uint32_t bit = tile_bits + (uint32_t)y * (uint32_t)(4 * n) + (uint32_t)(x & 7) + (uint32_t)(x >> 3) * 32u;
    return pen_at(g, bit);
}

static int decode_gfx(cps1_t *b) {
    uint32_t t, code;
    int x, y;
    b->n8 = GFX_SIZE / 64;
    b->n16 = GFX_SIZE / 128;
    b->n32 = GFX_SIZE / 512;
    free(b->t8a); free(b->t8b); free(b->t16); free(b->t32);
    b->t8a = (uint8_t *)malloc((size_t)b->n8 * 64);
    b->t8b = (uint8_t *)malloc((size_t)b->n8 * 64);
    b->t16 = (uint8_t *)malloc((size_t)b->n16 * 256);
    b->t32 = (uint8_t *)malloc((size_t)b->n32 * 1024);
    if (!b->t8a || !b->t8b || !b->t16 || !b->t32) return -1;
    for (t = 0; t < b->n8; t++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                b->t8a[t * 64 + y * 8 + x] = pen_n(b->gfx, t * 512u, 16, x, y);
                b->t8b[t * 64 + y * 8 + x] = pen_n(b->gfx, t * 512u + 32u, 16, x, y);
            }
    for (t = 0; t < b->n16; t++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) b->t16[t * 256 + y * 16 + x] = pen_n(b->gfx, t * 1024u, 16, x, y);
    for (code = 0; code < b->n32; code++)
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) b->t32[code * 1024 + y * 32 + x] = pen_n(b->gfx, code * 4096u, 32, x, y);
    return 0;
}

/* Graphics ROM bank mapper (CPS-B 'STF29' / 'S9263B' tables, identical for these boards).
   type 0 objects (16x16), 1 scroll 1 (8x8), 2 scroll 2 (16x16), 3 scroll 3 (32x32).
   Returns the tile number in that layer's size, or -1 when the code is not mapped. */
static int gfx_map(int type, int code) {
    static const int shift_of[4] = { 1, 0, 1, 3 };
    int sh = shift_of[type];
    uint32_t c = (uint32_t)code << sh;
    uint32_t base;
    if (type == 0 && c <= 0x7fff) base = 0;
    else if (type == 0 && c >= 0x8000 && c <= 0xffff) base = 0x8000;
    else if (type == 0 && c >= 0x10000 && c <= 0x11fff) base = 0x10000;
    else if (type == 3 && c >= 0x2000 && c <= 0x3fff) base = 0x10000;
    else if (type == 1 && c >= 0x4000 && c <= 0x4fff) base = 0x10000;
    else if (type == 2 && c >= 0x5000 && c <= 0x7fff) base = 0x10000;
    else return -1;
    return (int)((base + (c & 0x7fff)) >> sh);
}

/* ------------------------------------------------------------ memory map */

static uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

static uint16_t in1(const cps1_t *b) {
    uint16_t v = 0xffff;
    const cps1_controls *c = &b->ctl;
    int p;
    for (p = 0; p < 2; p++) {
        int sh = p * 8;
        if (c->right[p]) v &= (uint16_t)~(0x01 << sh);
        if (c->left[p]) v &= (uint16_t)~(0x02 << sh);
        if (c->down[p]) v &= (uint16_t)~(0x04 << sh);
        if (c->up[p]) v &= (uint16_t)~(0x08 << sh);
        if (c->btn[p][0]) v &= (uint16_t)~(0x10 << sh);
        if (c->btn[p][1]) v &= (uint16_t)~(0x20 << sh);
        if (c->btn[p][2]) v &= (uint16_t)~(0x40 << sh);
    }
    return v;
}
/* The three kick buttons come through the CPS-B 'in2' register (the SF2 harness). */
static uint16_t in2(const cps1_t *b) {
    uint16_t v = 0xff;
    const cps1_controls *c = &b->ctl;
    int p;
    for (p = 0; p < 2; p++) {
        int sh = p * 4;
        if (c->btn[p][3]) v &= (uint16_t)~(0x01 << sh);
        if (c->btn[p][4]) v &= (uint16_t)~(0x02 << sh);
        if (c->btn[p][5]) v &= (uint16_t)~(0x04 << sh);
    }
    return v;
}
static uint16_t in0(const cps1_t *b) {
    uint16_t v = 0xff;
    const cps1_controls *c = &b->ctl;
    if (c->coin[0]) v &= (uint16_t)~0x01;
    if (c->coin[1]) v &= (uint16_t)~0x02;
    if (c->service) v &= (uint16_t)~0x04;
    if (c->start[0]) v &= (uint16_t)~0x10;
    if (c->start[1]) v &= (uint16_t)~0x20;
    return v;
}

static uint16_t cpsb_read(const cps1_t *b, int w) {
    const c1_cfg *cf = b->cfg;
    int off = w * 2;
    if (cf->id_off >= 0 && off == cf->id_off) return (uint16_t)cf->id_val;
    if (off == cf->in2) return in2(b);
    if (cf->mult) {
        uint32_t prod = b->mult_a * b->mult_b;
        if (off == 0x04) return (uint16_t)prod;
        if (off == 0x06) return (uint16_t)(prod >> 16);
    }
    return b->cps_b[w];
}
uint16_t cps1_cpsb(const cps1_t *b, int w) { return b->cps_b[w & 0x1f]; }

static uint16_t bus_read(void *ctx, uint32_t a) {
    cps1_t *b = (cps1_t *)ctx;
    a &= 0xffffff;
    if (a < 0x400000) return rd16be(b->rom + (a & ~1u));
    if (a >= 0x800000 && a <= 0x800007) return in1(b);
    if (a >= 0x800018 && a <= 0x80001f) {
        switch ((a - 0x800018) >> 1) {
        case 0: return (uint16_t)((in0(b) << 8) | 0xff);
        case 1: return (uint16_t)((0xff << 8) | 0xff);   /* DSWA */
        case 2: return (uint16_t)((0xfc << 8) | 0xff);   /* DSWB */
        default: return (uint16_t)((0x9f << 8) | 0xff);  /* DSWC */
        }
    }
    if (a >= 0x800140 && a <= 0x80017f) return cpsb_read(b, (int)((a - 0x800140) >> 1));
    if (a >= 0x900000 && a <= 0x92ffff) return b->gfxram[(a - 0x900000) >> 1];
    if (a >= 0xff0000) return b->ram[(a - 0xff0000) >> 1];
    return 0xffff;
}
static uint16_t bus_fetch(void *ctx, uint32_t a) { return bus_read(ctx, a); }
static void bus_write(void *ctx, uint32_t a, uint16_t v, uint32_t mask) {
    cps1_t *b = (cps1_t *)ctx;
    uint16_t *p = NULL;
    a &= 0xffffff;
    if (a >= 0xff0000) p = &b->ram[(a - 0xff0000) >> 1];
    else if (a >= 0x900000 && a <= 0x92ffff) p = &b->gfxram[(a - 0x900000) >> 1];
    else if (a >= 0x800100 && a <= 0x80013f) p = &b->cps_a[(a - 0x800100) >> 1];
    else if (a >= 0x800140 && a <= 0x80017f) {
        int w = (int)((a - 0x800140) >> 1);
        p = &b->cps_b[w];
        if (b->cfg->mult) {
            if (w * 2 == 0x00) b->mult_a = (uint16_t)((b->mult_a & ~mask) | (v & mask));
            if (w * 2 == 0x02) b->mult_b = (uint16_t)((b->mult_b & ~mask) | (v & mask));
        }
    } else if (a >= 0x800180 && a <= 0x800187) { if (mask & 0xff) b->latch = (uint8_t)v; return; }
    else if (a >= 0x800188 && a <= 0x80018f) { if (mask & 0xff) b->latch2 = (uint8_t)v; return; }
    if (p) *p = (uint16_t)((*p & ~mask) | (v & mask));
}
static const m68k_bus_ops g_bus = { bus_read, bus_fetch, bus_write };
static void select_board(cps1_t *b) { g_cur = b; m68k_bus_set(&g_bus, b); }

/* ------------------------------------------------------------ Z80 sound */

static uint8_t z_read(void *ctx, uint16_t a) {
    cps1_t *b = (cps1_t *)ctx;
    if (a < 0x8000) return b->zrom[a];
    if (a < 0xc000) return b->zrom[0x10000u + (uint32_t)b->zbank * 0x4000u + (a - 0x8000u)];
    if (a >= 0xd000 && a < 0xd800) return b->zram[a - 0xd000];
    if (a == 0xf001) return ym2151_read(&b->ym);
    if (a == 0xf002) return okim6295_read(&b->oki);
    if (a == 0xf008) return b->latch;
    if (a == 0xf00a) return b->latch2;
    return 0xff;
}
static void z_write(void *ctx, uint16_t a, uint8_t v) {
    cps1_t *b = (cps1_t *)ctx;
    if (a >= 0xd000 && a < 0xd800) { b->zram[a - 0xd000] = v; return; }
    if (a == 0xf000) ym2151_write(&b->ym, 0, v);
    else if (a == 0xf001) ym2151_write(&b->ym, 1, v);
    else if (a == 0xf002) okim6295_write(&b->oki, v);
    else if (a == 0xf004) b->zbank = v & 1;
    else if (a == 0xf006) okim6295_set_pin7(&b->oki, v & 1);
}
static uint8_t z_in(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void z_out(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

/* ------------------------------------------------------------ video */

static uint32_t cps_base_words(const cps1_t *b, int reg, int boundary) {
    uint32_t base = (uint32_t)b->cps_a[reg] * 256u;
    base &= ~(uint32_t)(boundary - 1);
    return (base & 0x3ffff) / 2;
}

static void build_palette(cps1_t *b) {
    uint32_t base = cps_base_words(b, 0x0a / 2, 0x0400);
    int ctrl = b->cps_b[b->cfg->pal / 2];
    int page, off, slot = 0;
    for (page = 0; page < 6; page++) {
        if (!((ctrl >> page) & 1)) continue; /* disabled pages take no space in the table */
        for (off = 0; off < 0x200; off++) {
            int p = b->gfxram[(base + (uint32_t)(slot * 0x200 + off)) % GFXRAM_WORDS];
            int bright = 0x0f + ((p >> 12) << 1);
            int r = ((p >> 8) & 0x0f) * 0x11 * bright / 0x2d;
            int g = ((p >> 4) & 0x0f) * 0x11 * bright / 0x2d;
            int bl = (p & 0x0f) * 0x11 * bright / 0x2d;
            b->pal[0x200 * page + off] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
        }
        slot++;
    }
}

/* One scroll layer's pixels for screen row sy: layer 0 = scroll 1 (8x8), 1 = scroll 2 (16x16), 2 = scroll 3 (32x32). */
static void layer_line(cps1_t *b, int layer, int sy) {
    uint16_t *col = b->line_col[layer];
    uint8_t *pen_o = b->line_pen[layer], *grp = b->line_grp[layer], *opq = b->line_opq[layer];
    int lc = b->cps_b[b->cfg->layer / 2];
    int vc = b->cps_a[0x22 / 2];
    int size = layer == 0 ? 8 : (layer == 1 ? 16 : 32), x;
    uint32_t mapbase;
    memset(opq, 0, CPS1_W);
    if (!(lc & b->cfg->mask[layer])) return;
    mapbase = cps_base_words(b, (0x02 + layer * 2) / 2, 0x4000);
    for (x = 0; x < CPS1_W; x++) {
        int scrx = b->cps_a[(0x0c + layer * 4) / 2];
        int scry = b->cps_a[(0x0e + layer * 4) / 2];
        int py = sy + C1_WIN_Y, px = x + C1_WIN_X;
        int wx, wy, tx, ty, idx, code, attr, c, fx, fy, pen, ix, iy;
        const uint8_t *tile;
        if (layer == 1 && (vc & 1)) {
            int otheroffs = b->cps_a[0x20 / 2];
            uint32_t other = cps_base_words(b, 0x08 / 2, 0x0800);
            scrx += b->gfxram[(other + (uint32_t)((py + otheroffs) & 0x3ff)) % GFXRAM_WORDS];
        }
        wx = (px + scrx) & (size * 64 - 1);   /* every map is 64 x 64 tiles */
        wy = (py + scry) & (size * 64 - 1);
        tx = wx / size;
        ty = wy / size;
        if (layer == 0) idx = (ty & 0x1f) + ((tx & 0x3f) << 5) + ((ty & 0x20) << 6);
        else if (layer == 1) idx = (ty & 0x0f) + ((tx & 0x3f) << 4) + ((ty & 0x30) << 6);
        else idx = (ty & 0x07) + ((tx & 0x3f) << 3) + ((ty & 0x38) << 6);
        code = b->gfxram[(mapbase + (uint32_t)idx * 2) % GFXRAM_WORDS];
        attr = b->gfxram[(mapbase + (uint32_t)idx * 2 + 1) % GFXRAM_WORDS];
        c = gfx_map(layer + 1, code);
        if (c < 0) continue;
        fx = (attr & 0x20) ? 1 : 0;
        fy = (attr & 0x40) ? 1 : 0;
        ix = wx % size; iy = wy % size;
        if (fx) ix = size - 1 - ix;
        if (fy) iy = size - 1 - iy;
        if (layer == 0) {
            const uint8_t *set = (idx & 0x20) ? b->t8b : b->t8a;
            if ((uint32_t)c >= b->n8) continue;
            tile = set + (uint32_t)c * 64;
        } else if (layer == 1) {
            if ((uint32_t)c >= b->n16) continue;
            tile = b->t16 + (uint32_t)c * 256;
        } else {
            if ((uint32_t)c >= b->n32) continue;
            tile = b->t32 + (uint32_t)c * 1024;
        }
        pen = tile[iy * size + ix];
        if (pen == 15) continue;
        col[x] = (uint16_t)((attr & 0x1f) * 16 + pen + (layer == 0 ? 0x200 : (layer == 1 ? 0x400 : 0x600)));
        pen_o[x] = (uint8_t)pen;
        grp[x] = (uint8_t)((attr & 0x0180) >> 7);
        opq[x] = 1;
    }
}


static void draw_sprite16(cps1_t *b, int code, int colour, int flipx, int flipy, int sx, int sy) {
    int x, y;
    const uint8_t *tile;
    int c = gfx_map(0, code);
    if (c < 0 || (uint32_t)c >= b->n16) return;
    tile = b->t16 + (uint32_t)c * 256;
    for (y = 0; y < 16; y++) {
        int py = sy + y;
        if (py < 0 || py >= CPS1_H) continue;
        for (x = 0; x < 16; x++) {
            int px = sx + x, pen;
            if (px < 0 || px >= CPS1_W) continue;
            pen = tile[(flipy ? 15 - y : y) * 16 + (flipx ? 15 - x : x)];
            if (pen == 15) continue;
            b->spr_on[py * CPS1_W + px] = 1;
            b->spr_col[py * CPS1_W + px] = (uint16_t)((colour & 0x1f) * 16 + pen);
        }
    }
}

static int wrap_pos(int v, int lo) { /* bring a 9-bit coordinate into [lo, lo + 512) */
    v &= 0x1ff;
    while (v < lo) v += 512;
    while (v >= lo + 512) v -= 512;
    return v;
}

/* Objects: four words each (x, y, code, attr); the list ends at attr 0xff00. They are drawn
   from the last entry to the first, so entry 0 ends up on top. */
static void draw_sprites(cps1_t *b) {
    const uint16_t *base = b->objbuf;
    int last = -4, i, k;
    memset(b->spr_on, 0, sizeof b->spr_on);
    for (k = 0; k < OBJ_WORDS; k += 4) {
        if ((base[k + 3] & 0xff00) == 0xff00) { last = k - 4; break; }
    }
    if (k >= OBJ_WORDS) last = OBJ_WORDS - 4;
    for (i = last; i >= 0; i -= 4) {
        int x = base[i], y = base[i + 1], code = base[i + 2], colour = base[i + 3];
        int col = colour & 0x1f;
        int fx = (colour & 0x20) != 0, fy = (colour & 0x40) != 0;
        if (colour & 0xff00) {
            int nx = ((colour & 0x0f00) >> 8) + 1, ny = ((colour & 0xf000) >> 12) + 1, nxs, nys;
            for (nys = 0; nys < ny; nys++)
                for (nxs = 0; nxs < nx; nxs++) {
                    int c = (code & ~0xf) + (((fx ? code + (nx - 1) - nxs : code + nxs)) & 0xf) + 0x10 * (fy ? ny - 1 - nys : nys);
                    int sx = wrap_pos(x + nxs * 16 + C1_SPR_X, -32) , sy = wrap_pos(y + nys * 16 + C1_SPR_Y, -32);
                    draw_sprite16(b, c, col, fx, fy, sx, sy);
                }
        } else {
            draw_sprite16(b, code, col, fx, fy, wrap_pos(x + C1_SPR_X, -32), wrap_pos(y + C1_SPR_Y, -32));
        }
    }
}

static void render_frame(cps1_t *b) {
    const c1_cfg *cf = b->cfg;
    int lc = b->cps_b[cf->layer / 2];
    int order[4], sy, x, slot, g;
    uint16_t fgmask[4];
    build_palette(b);
    order[0] = (lc >> 6) & 3; order[1] = (lc >> 8) & 3; order[2] = (lc >> 10) & 3; order[3] = (lc >> 12) & 3;
    for (g = 0; g < 4; g++) fgmask[g] = (uint16_t)(b->cps_b[cf->prio[g] / 2] & 0x7fff);
    draw_sprites(b);
    for (sy = 0; sy < CPS1_H; sy++) {
        uint8_t pm[CPS1_W];
        uint32_t *row = &b->pixels[sy * CPS1_W];
        int l;
        for (l = 0; l < 3; l++) layer_line(b, l, sy);
        memset(pm, 0, sizeof pm);
        for (x = 0; x < CPS1_W; x++) row[x] = b->pal[0xbff];
        for (slot = 0; slot < 4; slot++) {
            int lay = order[slot];
            if (lay == 0) {
                for (x = 0; x < CPS1_W; x++)
                    if (b->spr_on[sy * CPS1_W + x] && !(pm[x] & 2)) row[x] = b->pal[b->spr_col[sy * CPS1_W + x]];
            } else if (lay <= 3) {
                int L = lay - 1;
                for (x = 0; x < CPS1_W; x++)
                    if (b->line_opq[L][x]) row[x] = b->pal[b->line_col[L][x] & 0xfff];
                if (slot + 1 < 4 && order[slot + 1] == 0)
                    for (x = 0; x < CPS1_W; x++)
                        if (b->line_opq[L][x] && ((fgmask[b->line_grp[L][x]] >> b->line_pen[L][x]) & 1)) pm[x] |= 2;
            }
        }
    }
}

const uint32_t *cps1_pixels(const cps1_t *b) { return b->pixels; }

/* ------------------------------------------------------------ create / load */

cps1_t *cps1_create(cps1_machine m) {
    cps1_t *b;
    if (!cps1_is_machine(m)) return NULL;
    b = (cps1_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->cfg = &k_cfg[b->set->cfg];
    b->rom = (uint8_t *)calloc(ROM_SIZE, 1);
    b->gfx = (uint8_t *)calloc(GFX_SIZE, 1);
    if (!b->rom || !b->gfx) { cps1_destroy(b); return NULL; }
    ym2151_init(&b->ym, 3579545.0);
    okim6295_init(&b->oki, 1000000.0, 1);
    okim6295_set_rom(&b->oki, b->oki_rom, OKI_SIZE);
    return b;
}
void cps1_destroy(cps1_t *b) {
    if (!b) return;
    free(b->rom); free(b->gfx);
    free(b->t8a); free(b->t8b); free(b->t16); free(b->t32);
    free(b);
}
cps1_machine cps1_machine_id(const cps1_t *b) { return b->id; }

static void place(cps1_t *b, const c1_rom *r, const uint8_t *d) {
    uint32_t i;
    switch (r->region) {
    case 0:
        for (i = 0; i < r->size; i++) {
            uint32_t a = r->mode == 2 ? ((r->offset + i) ^ 1u) : r->offset + 2 * i;
            if (a < ROM_SIZE) b->rom[a] = d[i];
        }
        break;
    case 1:
        for (i = 0; i < r->size; i++) {
            uint32_t a = (r->offset & ~7u) + (i >> 1) * 8u + (r->offset & 7u) + (i & 1u);
            if (a < GFX_SIZE) b->gfx[a] = d[i];
        }
        break;
    case 2:
        for (i = 0; i < r->size; i++) {
            uint32_t a = i < 0x8000 ? i : 0x10000u + (i - 0x8000u);
            if (a < Z_SIZE) b->zrom[a] = d[i];
        }
        break;
    default:
        for (i = 0; i < r->size; i++) if (r->offset + i < OKI_SIZE) b->oki_rom[r->offset + i] = d[i];
        break;
    }
}

static int finish_load(cps1_t *b) {
    if (decode_gfx(b) != 0) return -1;
    b->loaded = 1;
    cps1_reset(b);
    return 0;
}

int cps1_load_zip_mem(cps1_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const c1_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0; b->log_len = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->rom, 0, ROM_SIZE); memset(b->gfx, 0, GFX_SIZE);
    memset(b->zrom, 0, sizeof b->zrom); memset(b->oki_rom, 0, sizeof b->oki_rom);
    for (i = 0; i < s->count; i++) {
        const c1_rom *r = &c1_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *tmp;
        const uint8_t *lh, *payload;
        uint32_t sum;
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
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
        place(b, r, tmp);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int cps1_load_zip(cps1_t *b, const char *path, char *err, size_t errlen) {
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
    rc = cps1_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

/* gamebin: "APG1", machine id, 4 chunks (name[16], size, bytes) */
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
int cps1_write_gamebin(const cps1_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 4);
    if (put_chunk(out, "main", b->rom, MAIN_KEEP)) return -1;
    if (put_chunk(out, "gfx", b->gfx, GFX_SIZE)) return -1;
    if (put_chunk(out, "audio", b->zrom, Z_SIZE)) return -1;
    if (put_chunk(out, "oki", b->oki_rom, OKI_SIZE)) return -1;
    return 0;
}
int cps1_read_gamebin(cps1_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, size, i;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 4) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "main") == 0) { dst = b->rom; want = MAIN_KEEP; }
        else if (strcmp(nm, "gfx") == 0) { dst = b->gfx; want = GFX_SIZE; }
        else if (strcmp(nm, "audio") == 0) { dst = b->zrom; want = Z_SIZE; }
        else if (strcmp(nm, "oki") == 0) { dst = b->oki_rom; want = OKI_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0; b->log_len = 0;
    blog(b, "CPS-1 set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

/* ------------------------------------------------------------ run */

void cps1_reset(cps1_t *b) {
    memset(b->ram, 0, sizeof b->ram);
    memset(b->gfxram, 0, sizeof b->gfxram);
    memset(b->cps_a, 0, sizeof b->cps_a);
    memset(b->cps_b, 0, sizeof b->cps_b);
    memset(b->objbuf, 0, sizeof b->objbuf);
    memset(b->zram, 0, sizeof b->zram);
    memset(b->pal, 0, sizeof b->pal);
    b->mult_a = b->mult_b = 0;
    b->zbank = 0;
    b->latch = b->latch2 = 0;
    b->zdebt = b->zcredit = 0;
    b->oki_acc = 0; b->oki_last = 0;
    b->aq_head = b->aq_count = 0;
    b->rs_primed = 0; b->rs_pos = 0;
    ym2151_reset(&b->ym);
    okim6295_reset(&b->oki);
    okim6295_set_pin7(&b->oki, 1);
    b->zbus.read = z_read; b->zbus.write = z_write; b->zbus.in = z_in; b->zbus.out = z_out; b->zbus.ctx = b;
    b->z80.bus = &b->zbus;
    z80_reset(&b->z80);
    select_board(b);
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
}

static void push_audio(cps1_t *b, int16_t l, int16_t r) {
    const double step = ym2151_sample_rate(&b->ym) / 44100.0;
    if (!b->rs_primed) {
        b->rs_prev[0] = l; b->rs_prev[1] = r;
        b->rs_cur[0] = l; b->rs_cur[1] = r;
        b->rs_primed = 1;
        b->rs_pos = 0;
    }
    b->rs_prev[0] = b->rs_cur[0]; b->rs_prev[1] = b->rs_cur[1];
    b->rs_cur[0] = l; b->rs_cur[1] = r;
    while (b->rs_pos < 1.0) {
        int k;
        if (b->aq_count < AUDIO_Q) {
            int idx = (b->aq_head + b->aq_count) % AUDIO_Q;
            for (k = 0; k < 2; k++)
                b->aq[idx * 2 + k] = (int16_t)(b->rs_prev[k] + (b->rs_cur[k] - b->rs_prev[k]) * b->rs_pos);
            b->aq_count++;
        }
        b->rs_pos += step;
    }
    b->rs_pos -= 1.0;
}

/* Z80 and sound chips: one YM2151 sample is 64 clocks of the shared 3.579545 MHz crystal. */
static void run_sound(cps1_t *b, double z80_cycles) {
    b->zcredit += z80_cycles;
    while (b->zcredit >= 64.0) {
        int l, r, o;
        b->zcredit -= 64.0;
        b->zdebt += 64.0;
        while (b->zdebt > 0) {
            int t;
            b->z80.irq = (uint8_t)ym2151_irq(&b->ym);
            t = z80_step(&b->z80);
            if (t <= 0) t = 4;
            b->zdebt -= t;
        }
        ym2151_step(&b->ym, &l, &r);
        b->oki_acc += okim6295_sample_rate(&b->oki) / ym2151_sample_rate(&b->ym);
        if (b->oki_acc >= 1.0) { b->oki_acc -= 1.0; b->oki_last = okim6295_step(&b->oki); }
        o = b->oki_last;
        l = (int)(l * C1_GAIN_YM) + (int)(o * C1_GAIN_OKI);
        r = (int)(r * C1_GAIN_YM) + (int)(o * C1_GAIN_OKI);
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        push_audio(b, (int16_t)l, (int16_t)r);
    }
}

static void latch_objram(cps1_t *b) {
    uint32_t base = cps_base_words(b, 0, 0x0800);
    int i;
    for (i = 0; i < OBJ_WORDS; i++) b->objbuf[i] = b->gfxram[(base + (uint32_t)i) % GFXRAM_WORDS];
}

static void cps1_frame_ex(cps1_t *b, int do_render) {
    const double m68k_per_line = (double)b->set->m68k_hz / CPS1_FPS / 262.0; /* 10 MHz sf2, 12 MHz sf2ce/sf2hf (MAME machine config) */
    const double z80_per_line = 3579545.0 / CPS1_FPS / 262.0;
    int line;
    select_board(b);
    for (line = 0; line < 262; line++) {
        double debt = m68k_per_line;
        if (line == 240) {
            m68k_set_irq(2); /* vblank: level 2 */
            latch_objram(b);
        }
        while (debt > 0) {
            int used = m68k_execute(32);
            debt -= used > 0 ? used : 4;
        }
        m68k_set_irq(0);
        run_sound(b, z80_per_line);
    }
    if (do_render) render_frame(b);
}

void cps1_frame(cps1_t *b) { cps1_frame_ex(b, 1); }
void cps1_frame_novideo(cps1_t *b) { cps1_frame_ex(b, 0); }

int cps1_audio_avail(const cps1_t *b) { return b->aq_count; }
int cps1_audio_take(cps1_t *b, int16_t *lr, int frames) {
    int i;
    if (frames > b->aq_count) frames = b->aq_count;
    for (i = 0; i < frames; i++) {
        lr[i * 2] = b->aq[b->aq_head * 2];
        lr[i * 2 + 1] = b->aq[b->aq_head * 2 + 1];
        b->aq_head = (b->aq_head + 1) % AUDIO_Q;
    }
    b->aq_count -= frames;
    return frames;
}

void cps1_set_controls(cps1_t *b, const cps1_controls *c) { b->ctl = *c; }
uint32_t cps1_pc(const cps1_t *b) { select_board((cps1_t *)b); return m68k_get_reg(NULL, M68K_REG_PC); }
/* The 68000's view of a word (ROM, input ports, CPS-B, RAM); used by tests to check the input wiring. */
uint16_t cps1_read16(const cps1_t *b, uint32_t addr) { return bus_read((void *)b, addr); }
uint16_t cps1_ram16(const cps1_t *b, uint32_t addr) {
    if (addr < 0xff0000 || addr > 0xfffffe) return 0;
    return b->ram[((addr & 0xffff) >> 1)];
}

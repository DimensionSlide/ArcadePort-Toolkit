/* Namco Pac-Man board: Pac-Man / Puck Man and Ms. Pac-Man families.
   Hardware reference: BSD-3-Clause MAME pacman driver (memory map, video
   rules, Ms. Pac-Man auxiliary board decryption and address traps). */
#include "arcadeport/boards/pacman.h"
#include "arcadeport/namco_wsg.h"
#include "arcadeport/z80.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct pm_rom { const char *name; uint8_t region; uint16_t off, size; uint32_t crc; } pm_rom;
typedef struct pm_set { const char *set, *parent, *title; int kind; int first, count; } pm_set;
#include "pacman_sets.inc"

enum { KIND_PACMAN = 0, KIND_WOODPEK = 1, KIND_MSPAC = 2 };
enum { R_MAIN = 0, R_GFX = 1, R_PROMS = 2, R_WAVE = 3 };
enum { MAIN_SIZE = 0x10000, GFX_SIZE = 0x2000, PROM_SIZE = 0x120, WAVE_SIZE = 0x200 };
#define CPU_HZ 3072000.0
#define CYC_LINE 192                 /* 3.072 MHz / (6.144 MHz / 384 px) */
#define CYC_FRAME (264 * CYC_LINE)   /* 50688 */
#define CYC_VBLANK (224 * CYC_LINE)  /* vblank starts after the 224 visible lines */

struct pacman {
    int id;
    const pm_set *set;
    z80_t cpu;
    z80_bus bus;
    namco_wsg *wsg;
    int audio_rate;
    uint8_t main_raw[MAIN_SIZE];  /* as loaded from the zip */
    uint8_t lo[MAIN_SIZE];        /* CPU view, Pac-Man bank (or the plain ROM) */
    uint8_t hi[MAIN_SIZE];        /* Ms. Pac-Man bank: decrypted aux ROMs overlaid */
    uint8_t gfx_raw[GFX_SIZE];
    uint8_t proms[PROM_SIZE];
    uint8_t wave[WAVE_SIZE];
    uint8_t tiles[256 * 64];      /* decoded 8x8, 2 bpp */
    uint8_t sprites[64 * 256];    /* decoded 16x16 */
    uint32_t rgb[32];
    uint8_t ram[0x1000];          /* 4000-4fff: vram, colour ram, nop zone, work ram + sprites */
    uint8_t spr2[16];             /* 5060-506f */
    uint8_t ms_bank;              /* 1 = Ms. Pac-Man code visible */
    uint8_t irq_mask, vec, flip, coin_ctr;
    uint8_t in0, in1, dsw1;
    int coin_swap;
    int loaded;
    int up_prev, h_prev, v_prev, axis_last;
    int64_t cyc, frame_base, wsg_cyc;
    unsigned long frames;
    uint32_t native[PACMAN_NATIVE_W * PACMAN_NATIVE_H];
    uint32_t pix[PACMAN_W * PACMAN_H];
    char log[2048];
};

/* ------------------------------------------------------------ tables */

int pacman_set_count(void) { return PM_NSETS; }
int pacman_is_machine(int id) { return id >= PACMAN_FIRST && id < PACMAN_FIRST + PM_NSETS; }
static const pm_set *setp(int id) { return pacman_is_machine(id) ? &pm_sets[id - PACMAN_FIRST] : NULL; }
const char *pacman_set_name(pacman_machine m) { const pm_set *s = setp(m); return s ? s->set : ""; }
const char *pacman_parent_name(pacman_machine m) { const pm_set *s = setp(m); return s ? s->parent : ""; }
const char *pacman_title(pacman_machine m) { const pm_set *s = setp(m); return s ? s->title : ""; }
int pacman_is_mspacman_board(pacman_machine m) { const pm_set *s = setp(m); return s && s->kind == KIND_MSPAC; }
int pacman_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < PM_NSETS; i++)
        if (strcmp(pm_sets[i].set, name) == 0) return PACMAN_FIRST + i;
    return 0;
}

static void blog(pacman_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *pacman_load_log(const pacman_t *b) { return b->log; }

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

static int set_present(const pm_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const pm_rom *r = &pm_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int pacman_zip_set_ok(pacman_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!pacman_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int pacman_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < PM_NSETS && k < max; i++)
        if (set_present(&pm_sets[i], l, n)) ids[k++] = PACMAN_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ setup */

static int bitswap(unsigned v, int nbits, const int *src) {
    int i, out = 0;
    for (i = 0; i < nbits; i++) out |= (int)((v >> src[i]) & 1u) << (nbits - 1 - i);
    return out;
}

/* Ms. Pac-Man auxiliary board: decrypts u5/u6/u7 into the "hi" bank and
   installs the forty 8-byte patches (MAME init_mspacman). */
static void mspacman_init(pacman_t *b) {
    static const int a_u7[12] = {11, 3, 7, 9, 10, 8, 6, 5, 4, 2, 1, 0};
    static const int a_u5[11] = {8, 7, 5, 9, 10, 6, 3, 4, 2, 1, 0};
    static const int a_u6[11] = {3, 7, 9, 10, 8, 6, 5, 4, 2, 1, 0};
    static const int d_pat[8] = {0, 4, 5, 7, 6, 3, 2, 1};
    static const struct { uint16_t dst, src; } patch[] = {
        {0x0410, 0x8008}, {0x08e0, 0x81d8}, {0x0a30, 0x8118}, {0x0bd0, 0x80d8}, {0x0c20, 0x8120},
        {0x0e58, 0x8168}, {0x0ea8, 0x8198}, {0x1000, 0x8020}, {0x1008, 0x8010}, {0x1288, 0x8098},
        {0x1348, 0x8048}, {0x1688, 0x8088}, {0x16b0, 0x8188}, {0x16d8, 0x80c8}, {0x16f8, 0x81c8},
        {0x19a8, 0x80a8}, {0x19b8, 0x81a8}, {0x2060, 0x8148}, {0x2108, 0x8018}, {0x21a0, 0x81a0},
        {0x2298, 0x80a0}, {0x23e0, 0x80e8}, {0x2418, 0x8000}, {0x2448, 0x8058}, {0x2470, 0x8140},
        {0x2488, 0x8080}, {0x24b0, 0x8180}, {0x24d8, 0x80c0}, {0x24f8, 0x81c0}, {0x2748, 0x8050},
        {0x2780, 0x8090}, {0x27b8, 0x8190}, {0x2800, 0x8028}, {0x2b20, 0x8100}, {0x2b30, 0x8110},
        {0x2bf0, 0x81d0}, {0x2cc0, 0x80d0}, {0x2cd8, 0x80e0}, {0x2cf0, 0x81e0}, {0x2d60, 0x8160}};
    uint8_t *rom = b->lo, *drom = b->hi;
    int i, j, k;
    memcpy(rom, b->main_raw, MAIN_SIZE);
    memset(drom, 0, MAIN_SIZE);
    for (i = 0; i < 0x1000; i++) {
        drom[0x0000 + i] = rom[0x0000 + i];
        drom[0x1000 + i] = rom[0x1000 + i];
        drom[0x2000 + i] = rom[0x2000 + i];
        drom[0x3000 + i] = (uint8_t)bitswap(rom[0xb000 + bitswap((unsigned)i, 12, a_u7)], 8, d_pat);
    }
    for (i = 0; i < 0x800; i++) {
        drom[0x8000 + i] = (uint8_t)bitswap(rom[0x8000 + bitswap((unsigned)i, 11, a_u5)], 8, d_pat);
        drom[0x8800 + i] = (uint8_t)bitswap(rom[0x9800 + bitswap((unsigned)i, 11, a_u6)], 8, d_pat);
        drom[0x9000 + i] = (uint8_t)bitswap(rom[0x9000 + bitswap((unsigned)i, 11, a_u6)], 8, d_pat);
        drom[0x9800 + i] = rom[0x1800 + i];
    }
    for (i = 0; i < 0x1000; i++) {
        drom[0xa000 + i] = rom[0x2000 + i];
        drom[0xb000 + i] = rom[0x3000 + i];
    }
    for (k = 0; k < (int)(sizeof patch / sizeof patch[0]); k++)
        for (j = 0; j < 8; j++) drom[patch[k].dst + j] = drom[patch[k].src + j];
    for (i = 0; i < 0x1000; i++) {
        rom[0x8000 + i] = rom[0x0000 + i];
        rom[0x9000 + i] = rom[0x1000 + i];
        rom[0xa000 + i] = rom[0x2000 + i];
        rom[0xb000 + i] = rom[0x3000 + i];
    }
}

static void decode_gfx(pacman_t *b) {
    static const int txo[8] = {64, 65, 66, 67, 0, 1, 2, 3};
    static const int sxo[16] = {64, 65, 66, 67, 128, 129, 130, 131, 192, 193, 194, 195, 0, 1, 2, 3};
    int c, x, y;
    for (c = 0; c < 256; c++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                int bit = c * 128 + y * 8 + txo[x];
                int p0 = (b->gfx_raw[bit >> 3] >> (7 - (bit & 7))) & 1;
                int p1 = (b->gfx_raw[(bit + 4) >> 3] >> (7 - ((bit + 4) & 7))) & 1;
                b->tiles[c * 64 + y * 8 + x] = (uint8_t)(p0 * 2 + p1);
            }
    for (c = 0; c < 64; c++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                int yo = y < 8 ? y * 8 : 256 + (y - 8) * 8;
                int bit = 0x1000 * 8 + c * 512 + yo + sxo[x];
                int p0 = (b->gfx_raw[bit >> 3] >> (7 - (bit & 7))) & 1;
                int p1 = (b->gfx_raw[(bit + 4) >> 3] >> (7 - ((bit + 4) & 7))) & 1;
                b->sprites[c * 256 + y * 16 + x] = (uint8_t)(p0 * 2 + p1);
            }
}

static void build_palette(pacman_t *b) {
    static const int rw[3] = {0x21, 0x47, 0x97}, bw[2] = {0x51, 0xae};
    int i;
    for (i = 0; i < 32; i++) {
        unsigned p = b->proms[i];
        int r = rw[0] * (int)(p & 1) + rw[1] * (int)((p >> 1) & 1) + rw[2] * (int)((p >> 2) & 1);
        int g = rw[0] * (int)((p >> 3) & 1) + rw[1] * (int)((p >> 4) & 1) + rw[2] * (int)((p >> 5) & 1);
        int bl = bw[0] * (int)((p >> 6) & 1) + bw[1] * (int)((p >> 7) & 1);
        b->rgb[i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
    }
}

static int finish_load(pacman_t *b) {
    if (b->set->kind == KIND_MSPAC) mspacman_init(b);
    else memcpy(b->lo, b->main_raw, MAIN_SIZE);
    decode_gfx(b);
    build_palette(b);
    namco_wsg_set_waves(b->wsg, b->wave);
    b->loaded = 1;
    pacman_reset(b);
    return 0;
}

pacman_t *pacman_create(pacman_machine m) {
    pacman_t *b;
    if (!pacman_is_machine(m)) return NULL;
    b = (pacman_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->audio_rate = 44100;
    b->wsg = namco_wsg_create(3, b->audio_rate);
    if (!b->wsg) { free(b); return NULL; }
    b->coin_swap = strcmp(b->set->set, "pacmanpe") == 0; /* Petaco bootleg: coin slots are swapped */
    return b;
}

void pacman_destroy(pacman_t *b) {
    if (!b) return;
    namco_wsg_destroy(b->wsg);
    free(b);
}

pacman_machine pacman_machine_id(const pacman_t *b) { return b->id; }

void pacman_set_audio_rate(pacman_t *b, int rate) {
    namco_wsg *w;
    if (rate < 8000 || rate > 192000 || rate == b->audio_rate) return;
    w = namco_wsg_create(3, rate);
    if (!w) return;
    namco_wsg_destroy(b->wsg);
    b->wsg = w;
    b->audio_rate = rate;
    namco_wsg_set_waves(b->wsg, b->wave);
}

/* ------------------------------------------------------------ memory map */

static void wsg_sync(pacman_t *b) {
    int64_t t = (b->cyc - b->wsg_cyc) / 16; /* 3.072 MHz / 192 kHz */
    if (t > 0) {
        namco_wsg_run(b->wsg, (int)t);
        b->wsg_cyc += t * 16;
    }
}

/* Ms. Pac-Man address traps: any access latches the visible bank. */
static int ms_trap(uint16_t a) {
    if (a >= 0x3ff8 && a <= 0x3fff) return 2;
    if ((a >= 0x0038 && a <= 0x003f) || (a >= 0x03b0 && a <= 0x03b7) || (a >= 0x1600 && a <= 0x1607) ||
        (a >= 0x2120 && a <= 0x2127) || (a >= 0x3ff0 && a <= 0x3ff7) || (a >= 0x8000 && a <= 0x8007) ||
        (a >= 0x97f0 && a <= 0x97f7))
        return 1;
    return 0;
}

static uint8_t rd_mem(pacman_t *b, uint16_t a, int effects) {
    if (a & 0x4000) {
        if (a & 0x1000) {
            switch ((a >> 6) & 3) {
            case 0: return b->in0;
            case 1: return b->in1;
            case 2: return b->dsw1;
            default: return 0x00;
            }
        }
        switch ((a >> 10) & 3) {
        case 0: return b->ram[a & 0x3ff];
        case 1: return b->ram[0x400 + (a & 0x3ff)];
        case 2: return 0xbf; /* open bus reads (MAME pacman_read_nop) */
        default: return b->ram[0xc00 + (a & 0x3ff)];
        }
    }
    switch (b->set->kind) {
    case KIND_MSPAC: {
        int t = ms_trap(a);
        if (t == 1) { if (effects) b->ms_bank = 0; return b->lo[a]; }
        if (t == 2) { if (effects) b->ms_bank = 1; return b->hi[a]; }
        return b->ms_bank ? b->hi[a] : b->lo[a];
    }
    case KIND_WOODPEK: return b->lo[a];
    default: return b->lo[a & 0x3fff];
    }
}

static uint8_t bus_read(void *ctx, uint16_t a) { return rd_mem((pacman_t *)ctx, a, 1); }

static void latch_write(pacman_t *b, int bit, int v) {
    switch (bit) {
    case 0:
        b->irq_mask = (uint8_t)v;
        if (!v) b->cpu.irq = 0;
        break;
    case 1:
        wsg_sync(b);
        namco_wsg_enable(b->wsg, v);
        break;
    case 3: b->flip = (uint8_t)v; break; /* upright cabinet: never flipped in play */
    case 7: b->coin_ctr = (uint8_t)v; break;
    default: break;
    }
}

static void bus_write(void *ctx, uint16_t a, uint8_t d) {
    pacman_t *b = (pacman_t *)ctx;
    if (a & 0x4000) {
        if (a & 0x1000) {
            switch ((a >> 6) & 3) {
            case 0: latch_write(b, a & 7, d & 1); break;
            case 1:
                if ((a & 0x30) < 0x20) { wsg_sync(b); namco_wsg_write(b->wsg, a & 0x1f, d); }
                else if ((a & 0x30) == 0x20) b->spr2[a & 15] = d;
                break;
            default: break; /* 5080 nop, 50c0 watchdog (not modelled: the CPU never hangs here) */
            }
            return;
        }
        switch ((a >> 10) & 3) {
        case 0: b->ram[a & 0x3ff] = d; break;
        case 1: b->ram[0x400 + (a & 0x3ff)] = d; break;
        case 2: break;
        default: b->ram[0xc00 + (a & 0x3ff)] = d; break;
        }
        return;
    }
    if (b->set->kind == KIND_MSPAC) {
        int t = ms_trap(a);
        if (t) b->ms_bank = (uint8_t)(t == 2);
    }
}

static uint8_t bus_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xff; }
static void bus_out(void *ctx, uint16_t port, uint8_t d) {
    pacman_t *b = (pacman_t *)ctx;
    if ((port & 0xff) == 0) { /* Pac-Man only: IM 2 vector latch */
        b->vec = d;
        b->cpu.irq_vec = d;
        b->cpu.irq_vec_set = 1;
    }
}

uint8_t pacman_peek(pacman_t *b, uint16_t addr) { return rd_mem(b, addr, 0); }
uint32_t pacman_pc(const pacman_t *b) { return b->cpu.pc; }
unsigned long pacman_frames_run(const pacman_t *b) { return b->frames; }

void pacman_reset(pacman_t *b) {
    b->bus.read = bus_read; b->bus.write = bus_write; b->bus.in = bus_in; b->bus.out = bus_out;
    b->bus.ctx = b;
    memset(&b->cpu, 0, sizeof b->cpu);
    b->cpu.bus = &b->bus;
    z80_reset(&b->cpu);
    memset(b->ram, 0, sizeof b->ram);
    memset(b->spr2, 0, sizeof b->spr2);
    b->ms_bank = 1; /* aux board decode is latched on at power-up and by every vblank vector fetch */
    b->irq_mask = 0; b->vec = 0; b->flip = 0; b->coin_ctr = 0;
    b->in0 = 0xff; b->in1 = 0xff; b->dsw1 = 0xc9; /* 1 coin/1 credit, 3 lives, bonus 10000, normal */
    b->cyc = b->frame_base = b->wsg_cyc = 0;
    b->frames = 0;
    b->up_prev = b->h_prev = b->v_prev = 0;
    b->axis_last = 0;
    namco_wsg_reset(b->wsg);
}

/* ------------------------------------------------------------ input */

void pacman_set_controls(pacman_t *b, const pacman_controls *c) {
    int u = 0, d = 0, l = 0, r = 0, h, v, i;
    uint8_t in0 = 0xff, in1 = 0xff;
    /* upright cabinet: one stick, both players use it in turn, so P2 is merged in */
    for (i = 0; i < 2; i++) { u |= c->up[i]; d |= c->down[i]; l |= c->left[i]; r |= c->right[i]; }
    if (u && d) u = d = 0;
    if (l && r) l = r = 0;
    h = l || r; v = u || d;
    if (h && v) { /* 4-way stick: the newest axis wins */
        if (!b->v_prev && b->h_prev) b->axis_last = 1;
        else if (!b->h_prev && b->v_prev) b->axis_last = 0;
        if (b->axis_last) l = r = 0; else u = d = 0;
    } else if (h) b->axis_last = 0;
    else if (v) b->axis_last = 1;
    b->h_prev = l || r; b->v_prev = u || d;
    if (u) in0 &= (uint8_t)~0x01;
    if (l) in0 &= (uint8_t)~0x02;
    if (r) in0 &= (uint8_t)~0x04;
    if (d) in0 &= (uint8_t)~0x08;
    if (c->coin[b->coin_swap ? 1 : 0]) in0 &= (uint8_t)~0x20;
    if (c->coin[b->coin_swap ? 0 : 1]) in0 &= (uint8_t)~0x40;
    if (c->service) in0 &= (uint8_t)~0x80;
    if (c->start[0]) in1 &= (uint8_t)~0x20;
    if (c->start[1]) in1 &= (uint8_t)~0x40;
    b->in0 = in0; b->in1 = in1;
}

/* ------------------------------------------------------------ video */

static int tile_index(int col, int row) {
    row += 2;
    col -= 2;
    if (col & 0x20) return row + ((col & 0x1f) << 5);
    return col + (row << 5);
}

static void draw_sprite(pacman_t *b, int code, int color, int fx, int fy, int sx, int sy) {
    int x, y;
    const uint8_t *ct = b->proms + 32 + color * 4;
    const uint8_t *src = b->sprites + (code & 63) * 256;
    for (y = 0; y < 16; y++) {
        int dy = sy + y;
        if (dy < 0 || dy > 223) continue;
        for (x = 0; x < 16; x++) {
            int dx = sx + x, px;
            if (dx < 16 || dx > 271) continue;
            px = src[(fy ? 15 - y : y) * 16 + (fx ? 15 - x : x)];
            if ((ct[px] & 0x0f) == 0) continue; /* pen maps to colour 0 = transparent */
            b->native[dy * PACMAN_NATIVE_W + dx] = b->rgb[ct[px] & 0x0f];
        }
    }
}

static void render(pacman_t *b) {
    int col, row, x, y, offs;
    const uint8_t *spr = b->ram + 0xc00 + 0x3f0;
    for (row = 0; row < 28; row++)
        for (col = 0; col < 36; col++) {
            int idx = tile_index(col, row);
            const uint8_t *t = b->tiles + b->ram[idx] * 64;
            const uint8_t *ct = b->proms + 32 + (b->ram[0x400 + idx] & 0x1f) * 4;
            for (y = 0; y < 8; y++)
                for (x = 0; x < 8; x++)
                    b->native[(row * 8 + y) * PACMAN_NATIVE_W + col * 8 + x] = b->rgb[ct[t[y * 8 + x]] & 0x0f];
        }
    for (offs = 14; offs > 4; offs -= 2) {
        int sx = 272 - b->spr2[offs + 1], sy = b->spr2[offs] - 31;
        int color = spr[offs + 1] & 0x1f, code = spr[offs] >> 2, fx = spr[offs] & 1, fy = (spr[offs] >> 1) & 1;
        draw_sprite(b, code, color, fx, fy, sx, sy);
        draw_sprite(b, code, color, fx, fy, sx - 256, sy);
    }
    for (offs = 4; offs >= 0; offs -= 2) { /* first two sprites sit one pixel off (hardware quirk) */
        int sx = 272 - b->spr2[offs + 1], sy = b->spr2[offs] - 31 + 1;
        int color = spr[offs + 1] & 0x1f, code = spr[offs] >> 2, fx = spr[offs] & 1, fy = (spr[offs] >> 1) & 1;
        draw_sprite(b, code, color, fx, fy, sx, sy);
        draw_sprite(b, code, color, fx, fy, sx - 256, sy);
    }
    /* ROT90: native 288x224 -> portrait 224x288 (native left edge becomes the top) */
    for (y = 0; y < PACMAN_H; y++)
        for (x = 0; x < PACMAN_W; x++)
            b->pix[y * PACMAN_W + x] = b->native[(PACMAN_NATIVE_H - 1 - x) * PACMAN_NATIVE_W + y];
}

const uint32_t *pacman_pixels(const pacman_t *b) { return b->pix; }

/* ------------------------------------------------------------ run */

static void run_to(pacman_t *b, int64_t target) {
    while (b->cyc < target) {
        int can = b->cpu.irq && b->cpu.iff1 && !b->cpu.ei_delay;
        int t = z80_step(&b->cpu);
        (void)can;
        b->cyc += t > 0 ? t : 4;
    }
}

void pacman_frame(pacman_t *b) {
    if (!b->loaded) return;
    run_to(b, b->frame_base + CYC_VBLANK);
    render(b);                       /* the picture is taken as vblank starts */
    if (b->irq_mask) b->cpu.irq = 1; /* level-triggered: the handler clears it via $5000 */
    run_to(b, b->frame_base + CYC_FRAME);
    b->frame_base += CYC_FRAME;
    wsg_sync(b);
    b->frames++;
}

int pacman_audio_avail(const pacman_t *b) { return namco_wsg_avail(b->wsg); }
int pacman_audio_take(pacman_t *b, int16_t *out, int max) { return namco_wsg_take(b->wsg, out, max); }
void pacman_audio_drop(pacman_t *b, int keep) { namco_wsg_drop(b->wsg, keep); }

/* ------------------------------------------------------------ loading */

int pacman_load_zip_mem(pacman_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const pm_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->main_raw, 0, sizeof b->main_raw);
    memset(b->gfx_raw, 0, sizeof b->gfx_raw);
    memset(b->proms, 0, sizeof b->proms);
    memset(b->wave, 0, sizeof b->wave);
    for (i = 0; i < s->count; i++) {
        const pm_rom *r = &pm_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst = NULL, *tmp;
        size_t cap = 0;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case R_MAIN: dst = b->main_raw; cap = MAIN_SIZE; break;
        case R_GFX: dst = b->gfx_raw; cap = GFX_SIZE; break;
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

int pacman_load_zip(pacman_t *b, const char *path, char *err, size_t errlen) {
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
    rc = pacman_load_zip_mem(b, zip, (size_t)sz, err, errlen);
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

int pacman_write_gamebin(const pacman_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 4);
    if (put_chunk(out, "maincpu", b->main_raw, MAIN_SIZE)) return -1;
    if (put_chunk(out, "gfx", b->gfx_raw, GFX_SIZE)) return -1;
    if (put_chunk(out, "proms", b->proms, PROM_SIZE)) return -1;
    if (put_chunk(out, "namco", b->wave, WAVE_SIZE)) return -1;
    return 0;
}

int pacman_read_gamebin(pacman_t *b, FILE *in) {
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
        if (strcmp(nm, "maincpu") == 0) { dst = b->main_raw; want = MAIN_SIZE; }
        else if (strcmp(nm, "gfx") == 0) { dst = b->gfx_raw; want = GFX_SIZE; }
        else if (strcmp(nm, "proms") == 0) { dst = b->proms; want = PROM_SIZE; }
        else if (strcmp(nm, "namco") == 0) { dst = b->wave; want = WAVE_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Pac-Man board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

/* Atari Centipede board. Hardware reference: BSD-3-Clause MAME centiped driver (memory map, trackball counter and
   direction latch, ER2055 EAROM, 32V interrupt timer, palette RAM decoding, sprite layout). The 6502 and POKEY are
   the repository's own cores (also used by the Atari vector games). */
#include "arcadeport/boards/centiped.h"
#include "arcadeport/m6502.h"
#include "arcadeport/pokey.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static FILE *g_rndlog; /* test hook: every value the game reads from POKEY's RANDOM register, one byte each */
void centiped_set_rndlog(FILE *f) { g_rndlog = f; }

typedef struct cp_rom { const char *name; uint8_t region; uint16_t off, size; uint32_t crc; } cp_rom;
typedef struct cp_set { const char *set, *parent, *title; int first, count; } cp_set;
#include "centiped_sets.inc"

enum { R_MAIN = 0, R_GFX1 = 1 };
enum { MAIN_SIZE = 0x2000, GFX1_SIZE = 0x1000 }; /* program ROM is 2000-3fff */
#define CPU_HZ 1512000
#define LINES 256
#define CYC_FRAME (CPU_HZ / 60) /* 25200 */
#define AUDIO_RING 16384
#define WATCHDOG_FRAMES 8
#define CENTIPED_GAIN 3.5 /* fitted to MAME 0.276 (RMS ratio over 2600 frames); MAME models the opamp stage as a 5 V reference, exact scaling unknown */

/* ER2055 control bits (as in MAME's er2055 device) */
enum { E_CK = 1, E_C1 = 2, E_C2 = 4, E_CS1 = 8, E_CS2 = 16 };

struct centiped {
    int id;
    const cp_set *set;
    m6502 cpu;
    uint8_t main[MAIN_SIZE], gfx1[GFX1_SIZE];
    uint8_t tiles[256 * 64];      /* 8x8, pens 0-3 */
    uint8_t sprites[128 * 128];   /* 8x16, pens 0-3 */
    uint8_t ram[0x400];           /* 0000-03ff */
    uint8_t vram[0x3c0];          /* 0400-07bf */
    uint8_t sram[0x40];           /* 07c0-07ff */
    uint8_t pal[16];              /* palette RAM 1400-140f */
    uint8_t ram_vb[0x400];
    uint8_t dsw1, dsw2;
    int rev4;                     /* the parent set uses the "centiped4" input definition (1 player, no cocktail) */
    uint8_t in1, in3;             /* as the game sees them (active low) */
    uint8_t pend1, pend3;
    uint8_t pos[4];               /* trackball positions: TRACK0_X, TRACK0_Y, TRACK1_X, TRACK1_Y */
    int held_dx[2], held_dy[2];   /* counts per frame while a key / stick direction is held */
    int mouse_dx[2], mouse_dy[2]; /* mouse counts waiting for the next frame */
    uint8_t oldpos[4], sign[4];
    int flip;
    int vblank, vbl_visible;
    int wd_count;
    unsigned long wd_resets;
    uint8_t earom[64]; uint8_t e_addr, e_data, e_ctl;
    pokey_t *pokey;
    uint64_t pk_last;
    int loaded;
    uint8_t cur_op;               /* opcode being executed (for the POKEY access cycle) */
    int64_t cyc;
    unsigned long frames;
    uint8_t outlatch;
    int drawn;                    /* last scanline already drawn this frame */
    /* audio */
    int audio_rate;
    int16_t ring[AUDIO_RING];
    int rd, wr, count;
    double lp;
    uint32_t native[CENTIPED_NATIVE_W * CENTIPED_NATIVE_H];
    uint32_t pix[CENTIPED_W * CENTIPED_H];
    char log[2048];
};

int centiped_set_count(void) { return CP_NSETS; }
int centiped_is_machine(int id) { return id >= CENTIPED_FIRST && id < CENTIPED_FIRST + CP_NSETS; }
static const cp_set *setp(int id) { return centiped_is_machine(id) ? &cp_sets[id - CENTIPED_FIRST] : NULL; }
const char *centiped_set_name(centiped_machine m) { const cp_set *s = setp(m); return s ? s->set : ""; }
const char *centiped_parent_name(centiped_machine m) { const cp_set *s = setp(m); return s ? s->parent : ""; }
const char *centiped_title(centiped_machine m) { const cp_set *s = setp(m); return s ? s->title : ""; }
int centiped_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < CP_NSETS; i++)
        if (strcmp(cp_sets[i].set, name) == 0) return CENTIPED_FIRST + i;
    return 0;
}

static void blog(centiped_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *centiped_load_log(const centiped_t *b) { return b->log; }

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

static int set_present(const cp_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const cp_rom *r = &cp_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int centiped_zip_set_ok(centiped_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!centiped_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int centiped_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < CP_NSETS && k < max; i++)
        if (set_present(&cp_sets[i], l, n)) ids[k++] = CENTIPED_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ setup */

static void decode_gfx(centiped_t *b) {
    int c, x, y;
    /* tiles: two planes, the first half of the ROM is the LOW bit (checked against MAME screenshots: text and mushrooms) */
    for (c = 0; c < 256; c++)
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                int p0 = (b->gfx1[c * 8 + y] >> (7 - x)) & 1, p1 = (b->gfx1[0x800 + c * 8 + y] >> (7 - x)) & 1;
                b->tiles[c * 64 + y * 8 + x] = (uint8_t)(p1 * 2 + p0);
            }
    /* sprites 8x16: planes {second half, first half}; the second half is the high bit */
    for (c = 0; c < 128; c++)
        for (y = 0; y < 16; y++)
            for (x = 0; x < 8; x++) {
                int p0 = (b->gfx1[0x800 + c * 16 + y] >> (7 - x)) & 1, p1 = (b->gfx1[c * 16 + y] >> (7 - x)) & 1;
                b->sprites[c * 128 + y * 8 + x] = (uint8_t)(p0 * 2 + p1);
            }
}

static int finish_load(centiped_t *b) {
    decode_gfx(b);
    b->loaded = 1;
    centiped_reset(b);
    return 0;
}

centiped_t *centiped_create(centiped_machine m) {
    centiped_t *b;
    if (!centiped_is_machine(m)) return NULL;
    b = (centiped_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->rev4 = m == CENTIPED_FIRST;
    b->audio_rate = 44100;
    memset(b->earom, 0xff, sizeof b->earom);
    return b;
}
void centiped_destroy(centiped_t *b) { if (b) { if (b->pokey) pokey_destroy(b->pokey); free(b); } }
centiped_machine centiped_machine_id(const centiped_t *b) { return b->id; }
void centiped_set_audio_rate(centiped_t *b, int rate) {
    if (rate >= 8000 && rate <= 192000) { b->audio_rate = rate; if (b->pokey) pokey_set_sample_rate(b->pokey, rate); }
}

const uint8_t *centiped_nvram(const centiped_t *b) { return b->earom; }
void centiped_set_nvram(centiped_t *b, const uint8_t *data, size_t n) { if (n == sizeof b->earom) memcpy(b->earom, data, n); }

/* ------------------------------------------------------------ memory map */

/* The 6502 core counts an instruction's cycles when it finishes, but POKEY's free-running poly counters (RANDOM) must be
   read at the cycle of the access itself. Estimate the cycle (0-based, inside the instruction) at which an absolute-address
   access happens from the opcode: abs / abs,X / abs,Y / (zp),Y accesses happen on the instruction's last cycle. */
static int access_offset(centiped_t *b, int is_write) {
    uint8_t op = b->cur_op;
    int cc = op & 3, bbb = (op >> 2) & 7;
    if (cc == 1) {                       /* ALU group and STA */
        switch (bbb) {
        case 3: return 3;                /* abs */
        case 4: return op == 0x91 ? 5 : 4; /* (zp),Y */
        case 0: return 5;                /* (zp,X) */
        case 6: case 7: return op == 0x99 || op == 0x9d ? 4 : 3; /* abs,Y / abs,X */
        default: return 2;
        }
    }
    if (bbb == 3) {                      /* abs forms of the other groups: LDX LDY STX STY BIT CPX CPY JMP, shifts and INC / DEC */
        if (cc == 2 && ((op >> 5) != 4 && (op >> 5) != 5)) return is_write ? 5 : 3; /* read-modify-write: read on 4, write on 5 / 6 */
        return 3;
    }
    if (bbb == 7) return 3;
    return 2;
}

static void pk_sync_at(centiped_t *b, int off) {
    uint64_t now = b->cpu.cycles + (uint64_t)off;
    if (now > b->pk_last) { pokey_run(b->pokey, (int)(now - b->pk_last)); b->pk_last = now; }
}

static void pk_sync(centiped_t *b) {
    uint64_t now = b->cpu.cycles;
    if (now > b->pk_last) { pokey_run(b->pokey, (int)(now - b->pk_last)); b->pk_last = now; }
}

/* Trackball counter: 4 bits of position plus a direction bit that only changes when the position changes. */
static uint8_t trackball(centiped_t *b, int idx, uint8_t sw) {
    uint8_t np;
    if (b->flip) idx += 2;
    np = b->pos[idx];
    if (np != b->oldpos[idx]) {
        b->sign[idx] = (uint8_t)((np - b->oldpos[idx]) & 0x80);
        b->oldpos[idx] = np;
    }
    return (uint8_t)((sw & 0x70) | (b->oldpos[idx] & 0x0f) | b->sign[idx]);
}

static uint8_t rd_mem(centiped_t *b, uint16_t a) {
    a &= 0x3fff;
    if (a < 0x400) return b->ram[a];
    if (a < 0x7c0) return b->vram[a - 0x400];
    if (a < 0x800) return b->sram[a - 0x7c0];
    if (a == 0x800) return b->dsw1;
    if (a == 0x801) return b->dsw2;
    if (a == 0xc00) return trackball(b, 0, (uint8_t)(0x20 | (b->vblank ? 0x40 : 0) | (b->rev4 ? 0x10 : 0)));
    if (a == 0xc01) return b->in1;
    if (a == 0xc02) return trackball(b, 1, 0);
    if (a == 0xc03) return b->in3;
    if (a >= 0x1000 && a < 0x1010) {
        /* MAME's POKEY read handler only forces a scheduler sync: the value returned is the chip's state at the previous
           access (the sync point), and the chip catches up to this access afterwards. */
        uint8_t v = pokey_read(b->pokey, a & 15);
        pk_sync_at(b, access_offset(b, 0));
        if ((a & 15) == 10 && g_rndlog) fputc(v, g_rndlog); /* test hook, see centiped_set_rndlog() */
        return v;
    }
    if (a >= 0x1700 && a < 0x1740) return b->e_data;
    if (a >= 0x2000) return b->main[a - 0x2000];
    return 0;
}

static void earom_update(centiped_t *b) {
    switch (b->e_ctl & (E_C1 | E_C2)) {
    case 0: b->earom[b->e_addr] &= b->e_data; break;        /* write needs a prior erase: AND with the old contents */
    case E_C2: b->earom[b->e_addr] = 0xff; break;           /* erase */
    default: break;
    }
}
static void earom_control(centiped_t *b, uint8_t d) {
    uint8_t old = b->e_ctl, n = (uint8_t)(old & E_CK);
    /* CK = D0, C1 = /D1, C2 = D2, CS1 = D3, /CS2 = ground */
    n |= (d & 2) ? 0 : E_C1;
    n |= (d & 4) ? E_C2 : 0;
    n |= (d & 8) ? E_CS1 : 0;
    n |= E_CS2;
    b->e_ctl = n;
    if (!((n & (E_CS1 | E_CS2)) != (E_CS1 | E_CS2) || n == old)) earom_update(b);
    { /* clock */
        uint8_t o2 = b->e_ctl;
        if (d & 1) b->e_ctl |= E_CK; else b->e_ctl &= (uint8_t)~E_CK;
        if ((b->e_ctl & (E_CS1 | E_CS2)) == (E_CS1 | E_CS2) && b->e_ctl != o2 && !(d & 1)) {
            if (b->e_ctl & E_C1) b->e_data = b->earom[b->e_addr];
            earom_update(b);
        }
    }
}

static void wr_mem(centiped_t *b, uint16_t a, uint8_t d) {
    a &= 0x3fff;
    if (a < 0x400) { b->ram[a] = d; return; }
    if (a < 0x7c0) { b->vram[a - 0x400] = d; return; }
    if (a < 0x800) { b->sram[a - 0x7c0] = d; return; }
    if (a >= 0x1000 && a < 0x1010) { pk_sync_at(b, access_offset(b, 1)); pokey_write(b->pokey, a & 15, d); return; }
    if (a >= 0x1400 && a < 0x1410) { b->pal[a & 15] = d; return; }
    if (a >= 0x1600 && a < 0x1640) { b->e_addr = (uint8_t)(a & 0x3f); b->e_data = d; return; }
    if (a == 0x1680) { earom_control(b, d); return; }
    if (a == 0x1800) { b->cpu.irq = 0; return; }
    if (a >= 0x1c00 && a < 0x1c08) {
        int bit = a & 7;
        if (d & 0x80) b->outlatch |= (uint8_t)(1u << bit); else b->outlatch &= (uint8_t)~(1u << bit);
        if (bit == 7) b->flip = (d >> 7) & 1;
        return;
    }
    if (a == 0x2000) { b->wd_count = 0; return; }
}

static uint8_t bus_read(void *ctx, uint16_t a) { return rd_mem((centiped_t *)ctx, a); }
static void bus_write(void *ctx, uint16_t a, uint8_t d) { wr_mem((centiped_t *)ctx, a, d); }

uint8_t centiped_peek(centiped_t *b, uint16_t addr) {
    addr &= 0x3fff;
    if ((addr >= 0x1000 && addr < 0x1010) || addr == 0xc00 || addr == 0xc02) return 0; /* reads with side effects */
    return rd_mem(b, addr);
}
uint8_t centiped_peek_ram(const centiped_t *b, uint16_t addr) { return addr < 0x400 ? b->ram_vb[addr] : 0; }
uint32_t centiped_pc(const centiped_t *b) { return b->cpu.pc; }
unsigned long centiped_frames_run(const centiped_t *b) { return b->frames; }
unsigned long centiped_watchdog_resets(const centiped_t *b) { return b->wd_resets; }

void centiped_reset(centiped_t *b) {
    m6502_bus bus;
    uint8_t nv[64];
    int audio_rate = b->audio_rate;
    memcpy(nv, b->earom, sizeof nv);
    bus.ctx = b; bus.read = bus_read; bus.write = bus_write;
    memset(b->ram, 0, sizeof b->ram); memset(b->vram, 0, sizeof b->vram); memset(b->sram, 0, sizeof b->sram);
    memset(b->pal, 0, sizeof b->pal); memset(b->ram_vb, 0, sizeof b->ram_vb);
    /* DIP defaults (MAME): English, 3 lives, bonus 12000, easy, 1 credit minimum; 1 coin / 1 credit, no bonus coins */
    b->dsw1 = 0x54; b->dsw2 = 0x02;
    b->in1 = b->pend1 = 0xff; b->in3 = b->pend3 = 0xff;
    if (b->rev4) { b->in1 = b->pend1 = 0xff; }
    memset(b->pos, 0, sizeof b->pos);
    memset(b->held_dx, 0, sizeof b->held_dx); memset(b->held_dy, 0, sizeof b->held_dy);
    memset(b->mouse_dx, 0, sizeof b->mouse_dx); memset(b->mouse_dy, 0, sizeof b->mouse_dy);
    memset(b->oldpos, 0, sizeof b->oldpos); memset(b->sign, 0, sizeof b->sign);
    b->flip = 0; b->outlatch = 0; b->vblank = 1;
    b->e_addr = b->e_data = b->e_ctl = 0;
    b->wd_count = 0;
    b->cyc = 0; b->frames = 0; b->drawn = -1;
    b->rd = b->wr = b->count = 0; b->lp = 0;
    if (b->pokey) pokey_destroy(b->pokey);
    b->pokey = pokey_create(CPU_HZ, audio_rate);
    pokey_hold_reset(b->pokey);
    memset(&b->cpu, 0, sizeof b->cpu);
    m6502_init(&b->cpu, &bus);
    m6502_reset(&b->cpu);
    b->pk_last = b->cpu.cycles;
    memcpy(b->earom, nv, sizeof nv);
}

/* ------------------------------------------------------------ input */
void centiped_set_controls(centiped_t *b, const centiped_controls *c) {
    uint8_t i1 = 0xff, i3 = 0xff;
    int p;
    if (b->rev4) i1 = 0xff; /* rev 4: start 2 / cocktail fire inputs are unused (they read 1) */
    if (c->start[0]) i1 &= (uint8_t)~0x01;
    if (c->start[1] && !b->rev4) i1 &= (uint8_t)~0x02;
    if (c->fire[0]) i1 &= (uint8_t)~0x04;
    if (c->fire[1] && !b->rev4) i1 &= (uint8_t)~0x08;
    if (c->coin[0]) i1 &= (uint8_t)~0x20;
    if (c->coin[1]) i1 &= (uint8_t)~0x40;
    if (c->service) i1 &= (uint8_t)~0x80;
    /* joystick bits (only the test mode looks at them): player 1 up/down/left/right = bits 4/5/6/7 */
    if (c->up[0]) i3 &= (uint8_t)~0x10;
    if (c->down[0]) i3 &= (uint8_t)~0x20;
    if (c->left[0]) i3 &= (uint8_t)~0x40;
    if (c->right[0]) i3 &= (uint8_t)~0x80;
    if (c->up[1]) i3 &= (uint8_t)~0x02;
    if (c->down[1]) i3 &= (uint8_t)~0x01;
    if (c->right[1]) i3 &= (uint8_t)~0x04;
    if (c->left[1]) i3 &= (uint8_t)~0x08;
    if (b->rev4) i3 |= 0x0f;
    b->pend1 = i1; b->pend3 = i3;
    for (p = 0; p < 2; p++) {
        b->held_dx[p] = (c->right[p] - c->left[p]) * CENTIPED_KEY_STEP;
        b->held_dy[p] = (c->down[p] - c->up[p]) * CENTIPED_KEY_STEP;
        b->mouse_dx[p] += c->dx[p]; /* mouse counts add up until the next frame uses them */
        b->mouse_dy[p] += c->dy[p];
    }
}

/* ------------------------------------------------------------ video */

static uint32_t pal_rgb(uint8_t d) {
    int r = (d & 1) ? 0 : 255, g = (d & 2) ? 0 : 255, bl = (d & 4) ? 0 : 255;
    if (!(d & 8)) { if (bl) bl = 0xc0; else if (g) g = 0xc0; }
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}
/* palette RAM is used only where bit 2 of the address is set: 1404-1407 characters, 140c-140f sprites */
static uint32_t char_rgb(const centiped_t *b, int pen) { return pal_rgb(b->pal[4 + pen]); }
static uint32_t spr_rgb(const centiped_t *b, int color, int pen) { return pal_rgb(b->pal[12 + ((color >> (2 * (pen - 1))) & 3)]); }

static void draw_lines(centiped_t *b, int y0, int y1) { /* inclusive native scanlines 0..239 */
    int y, x, o;
    if (y0 < 0) y0 = 0;
    if (y1 > 239) y1 = 239;
    for (y = y0; y <= y1; y++) {
        int ty = y >> 3, fy = y & 7;
        for (x = 0; x < 256; x++) {
            int tx = x >> 3, fx = x & 7;
            int idx = ty * 32 + tx, data = idx < 0x3c0 ? b->vram[idx] : 0;
            int code = (data & 0x3f) + 0x40;
            int sx = (data & 0x40) ? 7 - fx : fx, sy = (data & 0x80) ? 7 - fy : fy;
            b->native[y * 256 + x] = char_rgb(b, b->tiles[code * 64 + sy * 8 + sx]);
        }
        for (o = 0; o < 16; o++) {
            int sp = b->sram[o];
            int code = ((sp & 0x3e) >> 1) | ((sp & 1) << 6);
            int color = b->sram[o + 0x30] & 0x3f;
            int flipx = (sp >> 6) & 1, flipy = (sp >> 7) & 1;
            int sxp = b->sram[o + 0x20], syp = 240 - b->sram[o + 0x10];
            int ry = y - syp, minx = b->flip ? 8 : 0, maxx = b->flip ? 255 : 247;
            if (ry < 0 || ry >= 16) continue;
            if (flipy) ry = 15 - ry;
            for (x = 0; x < 8; x++) {
                int px = sxp + x, pen = b->sprites[code * 128 + ry * 8 + (flipx ? 7 - x : x)];
                if (!pen || px < minx || px > maxx) continue;
                /* a pen is transparent when its two colour-code bits are 0 */
                if (((color >> (2 * (pen - 1))) & 3) == 0) continue;
                b->native[y * 256 + px] = spr_rgb(b, color, pen);
            }
        }
    }
}

static void present(centiped_t *b) {
    int x, y;
    /* ROT270 (portrait, counter-clockwise): pix(x, y) = native(row = x, col = W-1-y) */
    for (y = 0; y < CENTIPED_H; y++)
        for (x = 0; x < CENTIPED_W; x++)
            b->pix[y * CENTIPED_W + x] = b->native[x * CENTIPED_NATIVE_W + (CENTIPED_NATIVE_W - 1 - y)];
}
const uint32_t *centiped_pixels(const centiped_t *b) { return b->pix; }

/* ------------------------------------------------------------ audio */

static void push_sample(centiped_t *b, double v) {
    int s;
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    s = (int)(v * 30000.0);
    if (b->count < AUDIO_RING) { b->ring[b->wr] = (int16_t)s; b->wr = (b->wr + 1) % AUDIO_RING; b->count++; }
}
int centiped_audio_avail(const centiped_t *b) { return b->count; }
int centiped_audio_take(centiped_t *b, int16_t *out, int max) {
    int n = b->count < max ? b->count : max, i;
    for (i = 0; i < n; i++) { out[i] = b->ring[b->rd]; b->rd = (b->rd + 1) % AUDIO_RING; }
    b->count -= n;
    return n;
}
void centiped_audio_drop(centiped_t *b, int keep) {
    while (b->count > keep) { b->rd = (b->rd + 1) % AUDIO_RING; b->count--; }
}

static void mix_pokey(centiped_t *b) {
    float tmp[2048];
    int n, i;
    double a = 1.0 - exp(-2.0 * 3.14159265358979 * 4823.0 / (double)b->audio_rate); /* 3.3k / 0.01uF output low pass */
    for (;;) {
        n = pokey_take(b->pokey, tmp, 2048);
        if (n <= 0) break;
        for (i = 0; i < n; i++) {
            b->lp += a * ((double)tmp[i] - b->lp);
            push_sample(b, b->lp * CENTIPED_GAIN);
        }
    }
}

/* ------------------------------------------------------------ frame */

static void run_to(centiped_t *b, int64_t target) {
    while (b->cyc < target) {
        int t;
        b->cur_op = rd_mem(b, b->cpu.pc); /* ROM / RAM only: a side-effect-free peek in practice (code never runs from I/O) */
        t = m6502_step(&b->cpu);
        b->cyc += t > 0 ? t : 2;
    }
}

void centiped_frame(centiped_t *b) {
    int i;
    if (!b->loaded) return;
    /* Time zero is the start of vertical blank (scanline 240), like MAME's screen. The 32V timer fires every 16 lines:
       on lines 16, 80, 144, 208 it clears the IRQ line, on lines 48, 112, 176, 240 it asserts it. */
    for (i = 0; i < LINES; i++) {
        int line = (i + 240) % LINES;
        if (i == 0) {
            b->vblank = 1;
            b->drawn = -1;
            memcpy(b->ram_vb, b->ram, sizeof b->ram_vb);
            if (++b->wd_count >= WATCHDOG_FRAMES) { /* the watchdog bites after 8 vblanks without a kick */
                uint8_t nv[64];
                memcpy(nv, b->earom, sizeof nv);
                b->wd_resets++;
                b->wd_count = 0;
                centiped_reset(b);
                memcpy(b->earom, nv, sizeof nv);
                b->vblank = 1; b->drawn = -1;
            }
        }
        if (line == 0) b->vblank = 0;
        if (line % 16 == 0) {
            if (line & 16) b->cpu.irq = ((line - 1) & 32) ? 1 : 0;
            draw_lines(b, b->drawn + 1, line);
            if (line <= 239) b->drawn = line; else b->drawn = 239;
        }
        run_to(b, (int64_t)b->frames * CYC_FRAME + (int64_t)(i + 1) * CYC_FRAME / LINES);
    }
    pk_sync(b);
    mix_pokey(b);
    present(b);
    /* next vertical blank: MAME's frame callback reads the inputs now */
    b->in1 = b->pend1; b->in3 = b->pend3;
    for (i = 0; i < 2; i++) { /* trackball: the board counts X backwards (the driver reverses TRACK0_X), so screen-right = counts down */
        b->pos[i * 2] = (uint8_t)(b->pos[i * 2] - (b->held_dx[i] + b->mouse_dx[i]));
        b->pos[i * 2 + 1] = (uint8_t)(b->pos[i * 2 + 1] + (b->held_dy[i] + b->mouse_dy[i]));
        b->mouse_dx[i] = b->mouse_dy[i] = 0;
    }
    b->frames++;
}

/* ------------------------------------------------------------ loading */

int centiped_load_zip_mem(centiped_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const cp_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->main, 0, sizeof b->main); memset(b->gfx1, 0, sizeof b->gfx1);
    for (i = 0; i < s->count; i++) {
        const cp_rom *r = &cp_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst, *tmp;
        size_t cap;
        const uint8_t *lh, *payload;
        uint32_t sum;
        size_t off = r->off;
        if (r->region == R_MAIN) { dst = b->main; cap = MAIN_SIZE; off -= 0x2000; } else { dst = b->gfx1; cap = GFX1_SIZE; }
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn || off + (size_t)r->size > cap) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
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
        memcpy(dst + off, tmp, r->size);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int centiped_load_zip(centiped_t *b, const char *path, char *err, size_t errlen) {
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
    rc = centiped_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

/* gamebin: "APG1", machine id, 2 chunks (name[16], size, bytes) */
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

int centiped_write_gamebin(const centiped_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 2);
    if (put_chunk(out, "maincpu", b->main, MAIN_SIZE)) return -1;
    if (put_chunk(out, "gfx1", b->gfx1, GFX1_SIZE)) return -1;
    return 0;
}

int centiped_read_gamebin(centiped_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, i, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 2) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "maincpu") == 0) { dst = b->main; want = MAIN_SIZE; }
        else if (strcmp(nm, "gfx1") == 0) { dst = b->gfx1; want = GFX1_SIZE; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Centipede board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

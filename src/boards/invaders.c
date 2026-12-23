/* Taito / Midway Space Invaders board (Midway PCB #739, Taito TV / SV boards). Hardware reference: BSD-3-Clause
   MAME mw8080bw driver (memory map, interrupt lines, shifter, bitmap video, colour overlay). */
#include "arcadeport/boards/invaders.h"
#include "arcadeport/i8080.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct iv_rom { const char *name; uint16_t off, size; uint32_t crc; } iv_rom;
typedef struct iv_set { const char *set, *parent, *title; int first, count; } iv_set;
#include "invaders_sets.inc"

enum { ROM_SIZE = 0x2000, LINES = 262, CYC_LINE = 128 };
#define AUDIO_RING 16384
#define IV_PI 3.14159265358979323846

struct invaders {
    int id;
    const iv_set *set;
    int taito;                   /* 1: Taito TV / SV board (other input wiring) */
    i8080_t cpu;
    uint8_t rom[ROM_SIZE];
    uint8_t ram[0x2000];         /* 2000-3fff (mirrored at 6000-7fff) */
    uint8_t ram_vb[0x2000];      /* copy of the RAM taken when the frame is drawn (line 224), for comparing with MAME */
    uint8_t in0, in1, in2;       /* assembled input ports */
    uint8_t pin0, pin1, pin2;    /* inputs set by the frontend; they reach the ports at the start of vblank (line 224), like MAME's frame callback */
    uint8_t p1, p2;              /* sound port latches (ports 3 and 5) */
    uint16_t shift_data;
    uint8_t shift_count;
    int vector;                  /* pending interrupt opcode, 0 = none */
    int cyc;                     /* cycles ahead of the current line budget */
    int loaded;
    unsigned long frames;
    /* audio */
    int audio_rate;
    int16_t ring[AUDIO_RING];
    int rd, wr, count;
    double sample_acc;
    double fx_t[12];             /* effect clocks, <0 = idle */
    double ufo_ph, ufo_lfo, noise_lp, noise_lp2, noise_lpb, noise_lp2b, base_lvl;
    uint32_t noise;
    uint32_t pix[INVADERS_W * INVADERS_H];
    char log[2048];
};

int invaders_set_count(void) { return IV_NSETS; }
int invaders_is_machine(int id) { return id >= INVADERS_FIRST && id < INVADERS_FIRST + IV_NSETS; }
static const iv_set *setp(int id) { return invaders_is_machine(id) ? &iv_sets[id - INVADERS_FIRST] : NULL; }
const char *invaders_set_name(invaders_machine m) { const iv_set *s = setp(m); return s ? s->set : ""; }
const char *invaders_parent_name(invaders_machine m) { const iv_set *s = setp(m); return s ? s->parent : ""; }
const char *invaders_title(invaders_machine m) { const iv_set *s = setp(m); return s ? s->title : ""; }
int invaders_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < IV_NSETS; i++)
        if (strcmp(iv_sets[i].set, name) == 0) return INVADERS_FIRST + i;
    return 0;
}

static void blog(invaders_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *invaders_load_log(const invaders_t *b) { return b->log; }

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

static int set_present(const iv_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const iv_rom *r = &iv_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int invaders_zip_set_ok(invaders_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!invaders_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int invaders_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < IV_NSETS && k < max; i++)
        if (set_present(&iv_sets[i], l, n)) ids[k++] = INVADERS_FIRST + i;
    free(l);
    return k;
}


/* ------------------------------------------------------------ board */

static uint8_t bus_read(void *ctx, uint16_t a) {
    invaders_t *b = (invaders_t *)ctx;
    a &= 0x7fff;
    if (a < 0x2000) return b->rom[a];
    if (a < 0x4000 || a >= 0x6000) return b->ram[a & 0x1fff];
    return 0xff; /* 4000-5fff: no ROM fitted */
}
static void bus_write(void *ctx, uint16_t a, uint8_t v) {
    invaders_t *b = (invaders_t *)ctx;
    a &= 0x7fff;
    if (a >= 0x2000 && a < 0x4000) b->ram[a - 0x2000] = v;
    else if (a >= 0x6000) b->ram[a - 0x6000] = v;
}
static uint8_t bus_in(void *ctx, uint8_t port) {
    invaders_t *b = (invaders_t *)ctx;
    switch (port & 3) {
    case 0: return b->in0;
    case 1: return b->in1;
    case 2: return b->in2;
    default: return (uint8_t)((b->shift_data >> (8 - b->shift_count)) & 0xff);
    }
}
static void sound_ports(invaders_t *b, int port, uint8_t v);
static void bus_out(void *ctx, uint8_t port, uint8_t v) {
    invaders_t *b = (invaders_t *)ctx;
    switch (port & 7) {
    case 2: b->shift_count = v & 7; break;
    case 3: sound_ports(b, 3, v); break;
    case 4: b->shift_data = (uint16_t)((b->shift_data >> 8) | ((uint16_t)v << 8)); break;
    case 5: sound_ports(b, 5, v); break;
    default: break; /* 6: watchdog */
    }
}

void invaders_reset(invaders_t *b) {
    int i;
    memset(&b->cpu, 0, sizeof b->cpu);
    b->cpu.read = bus_read; b->cpu.write = bus_write; b->cpu.in = bus_in; b->cpu.out = bus_out; b->cpu.ctx = b;
    i8080_reset(&b->cpu);
    memset(b->ram, 0, sizeof b->ram);
    b->shift_data = 0; b->shift_count = 0; b->vector = 0; b->cyc = 0;
    b->p1 = b->p2 = 0; b->frames = 0;
    b->sample_acc = 0; b->noise = 0x1234567; b->noise_lp = 0; b->ufo_ph = b->ufo_lfo = 0;
    b->rd = b->wr = b->count = 0;
    for (i = 0; i < 12; i++) b->fx_t[i] = -1;
    b->fx_t[8] = 0.033 - 0.0011; /* fleet 4 thump */ b->noise_lp2 = 0; b->base_lvl = 0; /* the board thumps once at power-on (seen in MAME) */
    invaders_set_controls(b, &(invaders_controls){{0}, {0}, {0}, {0}, {0}, 0});
    b->in0 = b->pin0; b->in1 = b->pin1; b->in2 = b->pin2;
}

/* Input wiring (upright cabinet, factory DIP switches: 3 ships, extra ship at 1500, coin info on). The
   parent also puts the P1 controls on port 0; the Taito boards tie port 0 high instead. */
void invaders_set_controls(invaders_t *b, const invaders_controls *c) {
    uint8_t ctl = 0, in1 = 0;
    if (c->fire[0] || c->fire[1]) ctl |= 0x10;
    if (c->left[0] || c->left[1]) ctl |= 0x20;
    if (c->right[0] || c->right[1]) ctl |= 0x40;
    in1 = (uint8_t)(b->taito ? 0x88 : 0x08);
    if (!(c->coin[0] || c->coin[1])) in1 |= 0x01;
    if (c->start[1]) in1 |= 0x02;
    if (c->start[0]) in1 |= 0x04;
    b->pin1 = (uint8_t)(in1 | ctl);
    b->pin2 = ctl;
    b->pin0 = b->taito ? (uint8_t)(0xff & ~(c->service ? 1 : 0)) : (uint8_t)(0x08 | ctl);
}

/* ------------------------------------------------------------ video */

#define COL_WHITE 0xfffefefeu
#define COL_GREEN 0xff1efe1eu
#define COL_RED 0xfffe1e1eu

static void render(invaders_t *b) {
    int x, y;
    for (y = 0; y < INVADERS_NATIVE_H; y++) {
        const uint8_t *row = &b->ram[0x400 + y * 32];
        for (x = 0; x < INVADERS_NATIVE_W; x++) {
            int sx = y, sy = INVADERS_NATIVE_W - 1 - x; /* ROT270 (as MAME draws the cabinet monitor) */
            int idx = x - 4, lit = idx >= 0 && ((row[idx >> 3] >> (idx & 7)) & 1);
            uint32_t col = 0xff000000u;
            if (lit) {
                col = COL_WHITE;
                if (sy >= 184 && sy < 240) col = COL_GREEN;
                else if (sy >= 240 && sx >= 16 && sx < 134) col = COL_GREEN;
                else if (sy >= 32 && sy < 62) col = COL_RED;
            }
            b->pix[sy * INVADERS_W + sx] = col;
        }
    }
}
const uint32_t *invaders_pixels(const invaders_t *b) { return b->pix; }

/* ------------------------------------------------------------ audio */

static void push_sample(invaders_t *b, double v) {
    int s;
    if (v > 1.0) v = 1.0;
    if (v < -1.0) v = -1.0;
    s = (int)(v * 30000.0);
    if (b->count < AUDIO_RING) { b->ring[b->wr] = (int16_t)s; b->wr = (b->wr + 1) % AUDIO_RING; b->count++; }
}

/* effect slots */
enum { FX_UFO = 0, FX_SHOT, FX_BASE, FX_INV, FX_BONUS, FX_F1, FX_F2, FX_F3, FX_F4, FX_UFOHIT };

static void sound_ports(invaders_t *b, int port, uint8_t v) {
    uint8_t old = port == 3 ? b->p1 : b->p2, rise = (uint8_t)(v & ~old), fall = (uint8_t)(~v & old);
    if (port == 3) {
        b->p1 = v;
        if (rise & 1) b->fx_t[FX_UFO] = 0;
        if (fall & 1) b->fx_t[FX_UFO] = -1;
        if (rise & 2) b->fx_t[FX_SHOT] = 0;
        if (rise & 4) b->fx_t[FX_BASE] = 0;
        if (rise & 8) b->fx_t[FX_INV] = 0;
        if (rise & 16) b->fx_t[FX_BONUS] = 0;
    } else {
        int i;
        b->p2 = v;
        for (i = 0; i < 4; i++) if (rise & (1 << i)) b->fx_t[FX_F1 + i] = 0;
        if (rise & 16) b->fx_t[FX_UFOHIT] = 0;
    }
}

static double noise_next(invaders_t *b) { /* white noise, +-1 */
    b->noise ^= b->noise << 13; b->noise ^= b->noise >> 17; b->noise ^= b->noise << 5;
    return (b->noise & 0x8000) ? 1.0 : -1.0;
}

/* One cycle of the fleet "thump" as measured from MAME's output (units of its 27.6k peak): a 5 ms positive spike
   followed by a negative plateau; the circuit repeats it 3-4 times, then the negative level decays. */
static double thump_cycle(double ms) {
    static const double k[][2] = {{0, 0.03}, {2, 0.60}, {4, 0.97}, {6, 0.78}, {8, 0.05}, {10, -0.27}, {12, -0.33}, {14, -0.31},
                                  {16, -0.27}, {18, -0.22}, {22, -0.15}, {30, -0.10}};
    int i;
    for (i = 0; i < 11; i++)
        if (ms < k[i + 1][0]) return k[i][1] + (k[i + 1][1] - k[i][1]) * (ms - k[i][0]) / (k[i + 1][0] - k[i][0]);
    return k[11][1];
}

/* siren frequency over one 0.14 s sweep (measured: 800 Hz up to 4100 Hz and back) */
static double ufo_freq(double p) {
    static const double up[8] = {800, 850, 900, 1100, 1350, 1750, 2400, 3950}, dn[8] = {3950, 3200, 2150, 1600, 1300, 1050, 950, 800};
    const double *t = p < 0.5 ? up : dn;
    double x = (p < 0.5 ? p : p - 0.5) * 2.0 * 7.0, f;
    int i = (int)x;
    if (i > 6) i = 6;
    f = x - i;
    return t[i] * pow(t[i + 1] / t[i], f);
}

static double effects(invaders_t *b, double dt) {
    static const double fl_period[4] = {16.4, 19.0, 20.2, 21.9};
    static const int fl_cycles[4] = {4, 3, 3, 3};
    double out = 0;
    int i;
    for (i = 0; i < 10; i++) {
        double t = b->fx_t[i];
        if (t < 0) continue;
        switch (i) {
        case FX_UFO: /* square-wave siren, +-0.19, swept by a 7 Hz oscillator */
            b->ufo_lfo += dt / 0.14;
            if (b->ufo_lfo >= 1.0) b->ufo_lfo -= 1.0;
            b->ufo_ph += ufo_freq(b->ufo_lfo) * dt;
            if (b->ufo_ph >= 1.0) b->ufo_ph -= 1.0;
            out += b->ufo_ph < 0.5 ? 0.193 : -0.193;
            break;
        case FX_SHOT: /* 2.8 kHz tone for 0.37 s, then a short decaying noise pop */
            if (t < 0.37) out += 0.028 * sin(2 * IV_PI * 2800.0 * t);
            else if (t < 0.6) { b->noise_lp += 0.25 * (noise_next(b) - b->noise_lp); b->noise_lpb += 0.25 * (b->noise_lp - b->noise_lpb); out += 0.057 / 0.269 * b->noise_lpb * exp(-(t - 0.37) / 0.08); }
            else b->fx_t[i] = -1;
            break;
        case FX_BASE: /* player explosion: band-limited noise while the line is high, then it dies away */
            b->noise_lp += 0.25 * (noise_next(b) - b->noise_lp); b->noise_lpb += 0.25 * (b->noise_lp - b->noise_lpb);
            if (b->p1 & 4) b->base_lvl = 1.0; else b->base_lvl *= exp(-dt / 0.2);
            if (!(b->p1 & 4) && b->base_lvl < 0.01) { b->fx_t[i] = -1; break; }
            out += 0.19 / 0.269 * b->base_lvl * b->noise_lpb;
            break;
        case FX_INV: /* invader hit: noise fading out over 0.34 s */
            if (t > 0.34) { b->fx_t[i] = -1; break; }
            b->noise_lp2 += 0.25 * (noise_next(b) - b->noise_lp2); b->noise_lp2b += 0.25 * (b->noise_lp2 - b->noise_lp2b);
            out += 0.057 / 0.269 * (t < 0.04 ? 1.0 : (0.34 - t) / 0.30) * b->noise_lp2b;
            break;
        case FX_BONUS: /* not heard in the compared run: a plain warble (approximation) */
            if (t > 0.8) { b->fx_t[i] = -1; break; }
            out += 0.08 * sin(2 * IV_PI * 1400.0 * t) * (((int)(t * 12) & 1) ? 1.0 : 0.0);
            break;
        case FX_UFOHIT: /* not heard in the compared run: a falling whistle (approximation) */
            if (t > 0.5) { b->fx_t[i] = -1; break; }
            out += 0.10 * sin(2 * IV_PI * (1800.0 - 2200.0 * t) * t) * (1 - t / 0.5);
            break;
        default: { /* fleet: a thump that starts about 33 ms after the trigger */
            int n = i - FX_F1;
            double ms = (t - 0.033) * 1000.0, T = fl_period[n], endc = T * fl_cycles[n];
            if (ms < 0) break;
            if (ms < endc) {
                int cyc = (int)(ms / T);
                out += 0.92 * (cyc ? 0.88 : 1.0) * thump_cycle(ms - cyc * T);
            } else if (ms < endc + 120.0) {
                out += 0.92 * 0.88 * thump_cycle(14.0) * exp(-(ms - endc) / 10.0) ;
            } else b->fx_t[i] = -1;
            break; }
        }
        if (b->fx_t[i] >= 0) b->fx_t[i] += dt;
    }
    return out;
}

static void audio_line(invaders_t *b) {
    double per_line = b->audio_rate / INVADERS_FPS / LINES;
    b->sample_acc += per_line;
    while (b->sample_acc >= 1.0) {
        double x = effects(b, 1.0 / b->audio_rate);
        b->sample_acc -= 1.0;
        if (!(b->p1 & 0x20) && b->frames > 6) x = 0; /* amplifier enable (the power-on thump comes before the game sets it) */
        push_sample(b, x);
    }
}

int invaders_audio_avail(const invaders_t *b) { return b->count; }
int invaders_audio_take(invaders_t *b, int16_t *out, int max) {
    int n = b->count < max ? b->count : max, i;
    for (i = 0; i < n; i++) { out[i] = b->ring[b->rd]; b->rd = (b->rd + 1) % AUDIO_RING; }
    b->count -= n;
    return n;
}
void invaders_audio_drop(invaders_t *b, int keep) {
    while (b->count > keep) { b->rd = (b->rd + 1) % AUDIO_RING; b->count--; }
}

/* ------------------------------------------------------------ run */

void invaders_frame(invaders_t *b) {
    int line;
    if (!b->loaded) return;
    for (line = 0; line < LINES; line++) {
        if (line == 96 && b->cpu.inte) b->vector = 0xcf;
        if (line == 224) {
            b->in0 = b->pin0; b->in1 = b->pin1; b->in2 = b->pin2;
            memcpy(b->ram_vb, b->ram, sizeof b->ram_vb);
            render(b);
            if (b->cpu.inte) b->vector = 0xd7;
        }
        b->cyc -= CYC_LINE;
        while (b->cyc < 0) {
            if (b->vector && b->cpu.inte && !b->cpu.ei_delay) {
                b->cyc += i8080_interrupt(&b->cpu, (uint8_t)b->vector);
                b->vector = 0;
                continue;
            }
            b->cyc += i8080_step(&b->cpu);
        }
        audio_line(b);
    }
    b->frames++;
}

uint32_t invaders_pc(const invaders_t *b) { return b->cpu.pc; }
uint8_t invaders_peek(invaders_t *b, uint16_t addr) { return bus_read(b, addr); }
uint8_t invaders_peek_vblank(const invaders_t *b, uint16_t addr) { return (addr >= 0x2000 && addr < 0x4000) ? b->ram_vb[addr - 0x2000] : 0; }
unsigned long invaders_frames_run(const invaders_t *b) { return b->frames; }

/* ------------------------------------------------------------ loading */

static int finish_load(invaders_t *b) {
    b->taito = b->id != INVADERS_FIRST; /* index 0 = the Midway parent */
    b->loaded = 1;
    invaders_reset(b);
    return 0;
}

invaders_t *invaders_create(invaders_machine m) {
    invaders_t *b;
    if (!invaders_is_machine(m)) return NULL;
    b = (invaders_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->audio_rate = 44100;
    return b;
}
void invaders_destroy(invaders_t *b) { free(b); }
invaders_machine invaders_machine_id(const invaders_t *b) { return b->id; }
void invaders_set_audio_rate(invaders_t *b, int rate) { if (rate >= 8000 && rate <= 192000) b->audio_rate = rate; }

int invaders_load_zip_mem(invaders_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const iv_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < s->count; i++) {
        const iv_rom *r = &iv_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *tmp;
        const uint8_t *lh, *payload;
        uint32_t sum;
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn || r->off + (size_t)r->size > ROM_SIZE) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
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
        memcpy(b->rom + r->off, tmp, r->size);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int invaders_load_zip(invaders_t *b, const char *path, char *err, size_t errlen) {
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
    rc = invaders_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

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


int invaders_write_gamebin(const invaders_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 1);
    return put_chunk(out, "maincpu", b->rom, ROM_SIZE);
}

int invaders_read_gamebin(invaders_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 1) return -1;
    if (fread(nm, 1, 16, in) != 16) return -1;
    nm[16] = 0;
    if (get32(in, &size) || strcmp(nm, "maincpu") != 0 || size != ROM_SIZE || fread(b->rom, 1, size, in) != size) return -1;
    b->log[0] = 0;
    blog(b, "Space Invaders board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}

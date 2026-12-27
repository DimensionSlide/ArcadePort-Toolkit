/*
 * Midway T-Unit arcade board (Phase 16).
 * First supported title: Mortal Kombat (mk rev 5.0, mkr4 rev 4.0).
 * Built to be shared by Mortal Kombat II and NBA Jam in later phases.
 *
 * Hardware reference: MAME BSD-3-Clause midtunit / midtunit_v / williamssound
 * drivers (Copyright Alex Pasadyn, Zsolt Vasvari, Ernesto Corvi, Aaron Giles).
 */
#include "arcadeport/boards/midtunit.h"
#include "arcadeport/tms34010.h"
#include "arcadeport/m6809.h"
#include "arcadeport/ym2151.h"
#include "arcadeport/okim6295.h"
#include "arcadeport/dcs.h"

#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <zlib.h>

#include "midtunit_sets.inc"

enum {
    MAIN_ROM_SIZE = 0x100000,  /* 1 MB TMS34010 program ROM */
    GFX_ROM_SIZE  = 0x1000000, /* 16 MB max GFX ROM (MK uses 6 MB, MK2 12 MB, NBA Jam 8 MB) */
    SND_CPU_SIZE  = 0x50000,   /* 320 KB 6809 sound ROM region */
    SND_OKI_SIZE  = 0x100000,  /* 1 MB OKI ADPCM ROM region */
    DCS_ROM_SIZE  = 0x300000,  /* 3 MB DCS sound ROMs (6 x 512 KB, u2..u7) */
    RAM_WORDS     = 0x40000,   /* 512 KB main RAM (0x01000000..0x013fffff) */
    CMOS_WORDS    = 0x2000,    /* 16 KB CMOS NVRAM (0x01400000..0x0141ffff) */
    VRAM_WORDS    = 0x80000,   /* 1 MB local VRAM (512 x 1024 x 16-bit) */
    PAL_ENTRIES   = 32768,     /* xRGB555 palette (0x01800000..0x0187ffff) */
    AUDIO_RING    = 16384
};

/* Screen & clock constants (from MAME midtunit.cpp) */
#define CPU_CLOCK_HZ     6250000.0 /* 50 MHz / 8 TMS34010 states */
#define SND_CPU_HZ       2000000.0
#define YM_CLOCK_HZ      3579545.0
#define OKI_CLOCK_HZ     1000000.0
#define VTOTAL_LINES     289
#define VIS_Y0           20
#define VIS_Y1           274
#define VIS_X0           100
#define VIS_X1           500
#define XPOSMASK         0x3ff
#define YPOSMASK         0x1ff

/* DMA register indices */
enum {
    DMA_LRSKIP = 0,
    DMA_COMMAND,
    DMA_OFFSETLO,
    DMA_OFFSETHI,
    DMA_XSTART,
    DMA_YSTART,
    DMA_WIDTH,
    DMA_HEIGHT,
    DMA_PALETTE,
    DMA_COLOR,
    DMA_SCALE_X,
    DMA_SCALE_Y,
    DMA_TOPCLIP,
    DMA_BOTCLIP,
    DMA_UNKNOWN_E,
    DMA_CONFIG,
    DMA_LEFTCLIP,
    DMA_RIGHTCLIP
};

enum { PIXEL_SKIP = 0, PIXEL_COLOR = 1, PIXEL_COPY = 2 };

/* MK T-Unit protection table (MAME midtunit_m.cpp) */
static const uint8_t s_mk_prot_values[] = {
    0x13, 0x27, 0x0f, 0x1f, 0x3e, 0x3d, 0x3b, 0x37,
    0x2e, 0x1c, 0x38, 0x31, 0x22, 0x05, 0x0a, 0x15,
    0x2b, 0x16, 0x2d, 0x1a, 0x34, 0x28, 0x10, 0x21,
    0x03, 0x06, 0x0c, 0x19, 0x32, 0x24, 0x09, 0x13,
    0x27, 0x0f, 0x1f, 0x3e, 0x3d, 0x3b, 0x37, 0x2e,
    0x1c, 0x38, 0x31, 0x22, 0x05, 0x0a, 0x15, 0x2b,
    0x16, 0x2d, 0x1a, 0x34, 0x28, 0x10, 0x21, 0x03,
    0xff
};

/* NBA Jam protection table (from MAME midtunit_m.cpp, BSD-3-Clause) */
static const uint32_t s_nbajam_prot_values[128] = {
    0x21283b3bu, 0x2439383bu, 0x31283b3bu, 0x302b3938u, 0x31283b3bu, 0x302b3938u, 0x232f2f2fu, 0x26383b3bu,
    0x21283b3bu, 0x2439383bu, 0x312a1224u, 0x302b1120u, 0x312a1224u, 0x302b1120u, 0x232d283bu, 0x26383b3bu,
    0x2b3b3b3bu, 0x2e2e2e2eu, 0x39383b1bu, 0x383b3b1bu, 0x3b3b3b1bu, 0x3a3a3a1au, 0x2b3b3b3bu, 0x2e2e2e2eu,
    0x2b39383bu, 0x2e2e2e2eu, 0x393a1a18u, 0x383b1b1bu, 0x3b3b1b1bu, 0x3a3a1a18u, 0x2b39383bu, 0x2e2e2e2eu,
    0x01202b3bu, 0x0431283bu, 0x11202b3bu, 0x1021283bu, 0x11202b3bu, 0x1021283bu, 0x03273b3bu, 0x06302b39u,
    0x09302b39u, 0x0c232f2fu, 0x19322e06u, 0x18312a12u, 0x19322e06u, 0x18312a12u, 0x0b31283bu, 0x0e26383bu,
    0x03273b3bu, 0x06302b39u, 0x11202b3bu, 0x1021283bu, 0x13273938u, 0x12243938u, 0x03273b3bu, 0x06302b39u,
    0x0b31283bu, 0x0e26383bu, 0x19322e06u, 0x18312a12u, 0x1b332f05u, 0x1a302b11u, 0x0b31283bu, 0x0e26383bu,
    0x21283b3bu, 0x2439383bu, 0x31283b3bu, 0x302b3938u, 0x31283b3bu, 0x302b3938u, 0x232f2f2fu, 0x26383b3bu,
    0x21283b3bu, 0x2439383bu, 0x312a1224u, 0x302b1120u, 0x312a1224u, 0x302b1120u, 0x232d283bu, 0x26383b3bu,
    0x2b3b3b3bu, 0x2e2e2e2eu, 0x39383b1bu, 0x383b3b1bu, 0x3b3b3b1bu, 0x3a3a3a1au, 0x2b3b3b3bu, 0x2e2e2e2eu,
    0x2b39383bu, 0x2e2e2e2eu, 0x393a1a18u, 0x383b1b1bu, 0x3b3b1b1bu, 0x3a3a1a18u, 0x2b39383bu, 0x2e2e2e2eu,
    0x01202b3bu, 0x0431283bu, 0x11202b3bu, 0x1021283bu, 0x11202b3bu, 0x1021283bu, 0x03273b3bu, 0x06302b39u,
    0x09302b39u, 0x0c232f2fu, 0x19322e06u, 0x18312a12u, 0x19322e06u, 0x18312a12u, 0x0b31283bu, 0x0e26383bu,
    0x03273b3bu, 0x06302b39u, 0x11202b3bu, 0x1021283bu, 0x13273938u, 0x12243938u, 0x03273b3bu, 0x06302b39u,
    0x0b31283bu, 0x0e26383bu, 0x19322e06u, 0x18312a12u, 0x1b332f05u, 0x1a302b11u, 0x0b31283bu, 0x0e26383bu
};

/* Williams ADPCM OKI bank offsets in 1 MB region */
static const uint32_t s_oki_bank_off[8] = {
    0x40000, 0x40000, 0x20000, 0x00000,
    0xe0000, 0xc0000, 0xa0000, 0x80000
};

struct midtunit {
    int id;
    const midtunit_set_def *set;
    int loaded;

    /* Main CPU */
    tms34010_t cpu;

    /* ROMs (heap allocated) */
    uint8_t  *main_rom;   /* MAIN_ROM_SIZE (little-endian 16-bit words) */
    uint8_t  *gfx_rom;    /* GFX_ROM_SIZE */
    uint8_t  *snd_rom;    /* SND_CPU_SIZE */
    uint8_t  *oki_rom;    /* SND_OKI_SIZE */
    uint8_t  *oki_view;   /* 0x40000 bytes: 0x00000..0x1ffff banked, 0x20000..0x3ffff fixed */
    uint8_t  *dcs_rom;    /* DCS_ROM_SIZE (6 x 512 KB, compact) */
    dcs_audio_t dcs;      /* Midway DCS Audio 2K (MK2) */

    /* RAM & Video */
    uint16_t *ram;        /* RAM_WORDS */
    uint16_t *vram;       /* VRAM_WORDS */
    uint16_t  cmos[CMOS_WORDS];
    uint16_t  pal_raw[PAL_ENTRIES];
    uint32_t  pal_argb[PAL_ENTRIES];
    uint32_t  fb[MIDTUNIT_W * MIDTUNIT_H];
    uint16_t  scanbuf[600];

    /* Video / DMA state */
    uint16_t  control;
    uint8_t   videobank_select;
    uint8_t   gfx_rom_large;
    uint32_t  gfxbank_offset[2];
    uint16_t  dma_reg[18];
    int       dma_cycles_left;
    int       dma_just_started;

    /* Protection & CMOS */
    uint8_t   cmos_we;
    uint8_t   mk_prot_index;
    uint16_t    nbajam_prot_queue[5];
    uint8_t     nbajam_prot_index;
    uint16_t    mk2_prot_data;
    uint8_t   hidden_ram[43]; /* 6809 0xfb9c..0xfbc6 */

    /* Inputs (active low) */
    uint16_t  in0, in1, in2, dsw;
    uint16_t  pend_in0, pend_in1, pend_in2;

    /* Williams ADPCM Sound Board */
    m6809     snd_cpu;
    uint8_t   snd_ram[0x2000];
    uint8_t   snd_bank;
    uint8_t   oki_bank;
    uint8_t   snd_latch;
    uint8_t   snd_talkback;
    uint8_t   snd_halted;
    uint8_t   fake_sound_state;
    uint8_t   dac_val;
    ym2151_t  ym;
    okim6295_t oki;
    int       ym_last_l, ym_last_r;
    int       oki_last;

    /* Audio timing & ring buffer (mono 16-bit) */
    int       audio_rate;
    double    snd_cyc_acc;
    double    ym_acc;
    double    oki_acc;
    double    out_acc;
    int16_t   ring[AUDIO_RING];
    int       ring_rd, ring_wr, ring_cnt;

    /* Timing & debug */
    unsigned long frames;
    FILE     *trace_fp;
    uint64_t  trace_rem;
    char      load_log[1024];
};

/* ---- Set catalog ---- */

int midtunit_set_count(void) { return (int)(sizeof(midtunit_sets) / sizeof(midtunit_sets[0])); }

static const midtunit_set_def *find_set(int id)
{
    int n = midtunit_set_count();
    for (int i = 0; i < n; i++)
        if (midtunit_sets[i].id == id) return &midtunit_sets[i];
    return NULL;
}

int midtunit_is_machine(int id) { return find_set(id) != NULL; }
const char *midtunit_set_name(midtunit_machine m) { const midtunit_set_def *s = find_set(m); return s ? s->name : ""; }
const char *midtunit_parent_name(midtunit_machine m) { const midtunit_set_def *s = find_set(m); return s ? s->parent : ""; }
const char *midtunit_title(midtunit_machine m) { const midtunit_set_def *s = find_set(m); return s ? s->title : ""; }

int midtunit_machine_by_set(const char *set)
{
    if (!set) return 0;
    int n = midtunit_set_count();
    for (int i = 0; i < n; i++)
        if (strcmp(midtunit_sets[i].name, set) == 0) return midtunit_sets[i].id;
    return 0;
}

int midtunit_is_nbajam(midtunit_machine m)
{
    const midtunit_set_def *s = find_set(m);
    return (s && s->game_kind == 1) ? 1 : 0;
}
int midtunit_is_mk2(midtunit_machine m)
{
    const midtunit_set_def *s = find_set(m);
    return (s && s->game_kind == 2) ? 1 : 0;
}

int midtunit_num_players(midtunit_machine m)
{
    return midtunit_is_nbajam(m) ? 4 : 2;
}

/* ---- Palette helper (xRGB_555 -> ARGB8888) ---- */

static inline uint32_t xrgb555_to_argb(uint16_t v)
{
    uint32_t r = (v >> 10) & 31u;
    uint32_t g = (v >> 5) & 31u;
    uint32_t b = v & 31u;
    r = (r << 3) | (r >> 2);
    g = (g << 3) | (g >> 2);
    b = (b << 3) | (b >> 2);
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

/* ---- Williams ADPCM Sound Board ---- */

static void adpcm_select_oki_bank(midtunit_t *b, uint8_t bank)
{
    bank &= 7u;
    if (b->oki_bank == bank) return;
    b->oki_bank = bank;
    memcpy(b->oki_view, b->oki_rom + s_oki_bank_off[bank], 0x20000);
}

static void adpcm_reset_board(midtunit_t *b, int assert_reset)
{
    if (assert_reset) {
        b->snd_bank = 0;
        b->snd_halted = 1;
        b->snd_cpu.irq = 0;
        b->snd_cpu.firq = 0;
        ym2151_reset(&b->ym);
        okim6295_reset(&b->oki);
        b->oki_bank = 0xff;
        adpcm_select_oki_bank(b, 0);
    } else {
        b->snd_halted = 0;
        m6809_reset(&b->snd_cpu);
    }
}

static uint8_t snd_read(void *ctx, uint16_t addr)
{
    midtunit_t *b = (midtunit_t *)ctx;
    if (addr < 0x2000)
        return b->snd_ram[addr];
    if (addr >= 0x2400 && addr <= 0x27ff)
        return (addr & 1) ? ym2151_read(&b->ym) : 0xff;
    if (addr >= 0x2c00 && addr <= 0x2fff)
        return okim6295_read(&b->oki);
    if (addr >= 0x3000 && addr <= 0x33ff) {
        b->snd_cpu.irq = 0;
        return b->snd_latch;
    }
    if (addr >= 0x4000 && addr <= 0xbfff) {
        uint32_t off = 0x10000u + (uint32_t)(b->snd_bank & 7u) * 0x8000u + (addr - 0x4000u);
        return (off < SND_CPU_SIZE) ? b->snd_rom[off] : 0xff;
    }
    {
        uint16_t hbase = (b->set && b->set->game_kind == 1) ? 0xfbaau : 0xfb9cu;
        if (addr >= hbase && addr < (uint16_t)(hbase + 43))
            return b->hidden_ram[addr - hbase];
    }
    if (addr >= 0xc000) {
        uint32_t off = 0x10000u + 0x4000u + 7u * 0x8000u + (addr - 0xc000u);
        return (off < SND_CPU_SIZE) ? b->snd_rom[off] : 0xff;
    }
    return 0xff;
}

static void snd_write(void *ctx, uint16_t addr, uint8_t data)
{
    midtunit_t *b = (midtunit_t *)ctx;
    if (addr < 0x2000) {
        b->snd_ram[addr] = data;
        return;
    }
    if (addr >= 0x2000 && addr <= 0x23ff) {
        b->snd_bank = data & 7u;
        return;
    }
    if (addr >= 0x2400 && addr <= 0x27ff) {
        ym2151_write(&b->ym, addr & 1, data);
        b->snd_cpu.firq = ym2151_irq(&b->ym);
        return;
    }
    if (addr >= 0x2800 && addr <= 0x2bff) {
        b->dac_val = data;
        return;
    }
    if (addr >= 0x2c00 && addr <= 0x2fff) {
        okim6295_write(&b->oki, data);
        return;
    }
    if (addr >= 0x3400 && addr <= 0x37ff) {
        adpcm_select_oki_bank(b, data);
        return;
    }
    if (addr >= 0x3c00 && addr <= 0x3fff) {
        b->snd_talkback = data;
        return;
    }
    {
        uint16_t hbase = (b->set && b->set->game_kind == 1) ? 0xfbaau : 0xfb9cu;
        if (addr >= hbase && addr < (uint16_t)(hbase + 43)) {
            b->hidden_ram[addr - hbase] = data;
            return;
        }
    }
}

static void push_audio_sample(midtunit_t *b, int16_t s);
/* Phase 20: the DCS output of MK2 matches MAME 0.276 sample for sample, but its
   peak is only about 1000 while MK / NBA Jam reach about 8000-9000, so on real
   speakers MK2 sounded "almost no sound". Lift it by 6x (about +15.6 dB) with a
   soft limiter above 24000 so nothing hard-clips. */
static void dcs_push_cb(void *ctx, int16_t s)
{
    double v = (double)s * 6.0;
    if (v > 24000.0) v = 24000.0 + 8767.0 * tanh((v - 24000.0) / 8767.0);
    else if (v < -24000.0) v = -24000.0 - 8767.0 * tanh((-v - 24000.0) / 8767.0);
    if (v > 32767.0) v = 32767.0;
    if (v < -32768.0) v = -32768.0;
    push_audio_sample((midtunit_t *)ctx, (int16_t)lrint(v));
}
static void push_audio_sample(midtunit_t *b, int16_t s)
{
    if (b->ring_cnt < AUDIO_RING) {
        b->ring[b->ring_wr] = s;
        b->ring_wr = (b->ring_wr + 1) % AUDIO_RING;
        b->ring_cnt++;
    }
}

static void adpcm_step_scanline(midtunit_t *b)
{
    /* One scanline = 1 / (54.706840 * 289) seconds */
    const double line_sec = 1.0 / (MIDTUNIT_FPS * VTOTAL_LINES);
    b->snd_cyc_acc += SND_CPU_HZ * line_sec;
    b->ym_acc      += (YM_CLOCK_HZ / 64.0) * line_sec;
    b->oki_acc     += (OKI_CLOCK_HZ / 132.0) * line_sec;
    b->out_acc     += (double)b->audio_rate * line_sec;

    int snd_cyc = (int)b->snd_cyc_acc;
    b->snd_cyc_acc -= snd_cyc;
    if (!b->snd_halted) {
        while (snd_cyc > 0) {
            int used = m6809_step(&b->snd_cpu);
            snd_cyc -= (used > 0 ? used : 1);
        }
    }

    int ym_steps = (int)b->ym_acc;
    b->ym_acc -= ym_steps;
    for (int i = 0; i < ym_steps; i++) {
        ym2151_step(&b->ym, &b->ym_last_l, &b->ym_last_r);
        b->snd_cpu.firq = ym2151_irq(&b->ym);
    }

    int oki_steps = (int)b->oki_acc;
    b->oki_acc -= oki_steps;
    for (int i = 0; i < oki_steps; i++) {
        b->oki_last = okim6295_step(&b->oki);
    }

    int out_steps = (int)b->out_acc;
    b->out_acc -= out_steps;
    /* Mix YM2151 (0.10), AD7524 DAC (0.10), OKI6295 (0.15) */
    int ym_mono = (b->ym_last_l + b->ym_last_r) / 2;
    int dac_s = ((int)b->dac_val - 128) * 128; /* +-16384 */
    double mixed = ym_mono * 0.20 + b->oki_last * 0.37 + dac_s * 0.24;
    if (mixed > 32767.0) mixed = 32767.0;
    if (mixed < -32768.0) mixed = -32768.0;
    int16_t s = (int16_t)mixed;
    for (int i = 0; i < out_steps; i++)
        push_audio_sample(b, s);
}

/* ---- T-Unit DMA Blitter ---- */

static inline uint16_t extract_bits(const uint8_t *base, uint32_t bit_off, uint32_t mask)
{
    uint32_t byte_off = bit_off >> 3;
    if (byte_off + 1 >= GFX_ROM_SIZE) return 0;
    uint32_t word = (uint32_t)base[byte_off] | ((uint32_t)base[byte_off + 1] << 8);
    return (uint16_t)((word >> (bit_off & 7u)) & mask);
}

static void midtunit_dma_draw(midtunit_t *b, int command, int bpp_code,
                              uint32_t offset, int xpos, int ypos,
                              int width_px, int height_px,
                              uint16_t pal, uint16_t color,
                              int xflip, int yflip, int skip, int scale,
                              int preskip, int postskip,
                              int startskip_px, int endskip_px,
                              int xstep, int ystep,
                              int leftclip, int rightclip, int topclip, int botclip)
{
    const int bpp = bpp_code ? bpp_code : 8;
    const uint32_t mask = (1u << bpp) - 1u;
    const int zero_op    = (command & 0x04) ? PIXEL_COLOR : ((command & 0x01) ? PIXEL_COPY : PIXEL_SKIP);
    const int nonzero_op = (command & 0x08) ? PIXEL_COLOR : ((command & 0x02) ? PIXEL_COPY : PIXEL_SKIP);
    if (zero_op == PIXEL_SKIP && nonzero_op == PIXEL_SKIP) return;

    const uint8_t *base = b->gfx_rom;
    const int height = height_px << 8;
    const int step_x = scale ? xstep : 0x100;
    int sy = ypos;
    int iy = 0;

    while (iy < height) {
        const int startskip = startskip_px << 8;
        int width = width_px << 8;
        int sx = xpos;
        int ix = 0;
        uint32_t o = offset;
        int pre = 0, post = 0;

        if (skip) {
            uint8_t val = (uint8_t)extract_bits(base, o, 0xffu);
            o += 8;
            pre = (val & 0x0f) << (preskip + 8);
            int tx = pre / step_x;
            sx = xflip ? ((sx - tx) & XPOSMASK) : ((sx + tx) & XPOSMASK);
            ix += tx * step_x;
            post = ((val >> 4) & 0x0f) << (postskip + 8);
            width -= post;
        }

        if (sy < topclip || sy > botclip)
            goto clipy;

        if (ix < startskip) {
            int tx = ((startskip - ix) / step_x) * step_x;
            ix += tx;
            o += (uint32_t)((tx >> 8) * bpp);
        }

        if ((width >> 8) > width_px - endskip_px)
            width = (width_px - endskip_px) << 8;

        uint16_t *d = &b->vram[sy * 512];

        while (ix < width) {
            if (sx >= leftclip && sx <= rightclip) {
                if (zero_op == nonzero_op) {
                    if (zero_op == PIXEL_COLOR)
                        d[sx] = color;
                    else if (zero_op == PIXEL_COPY)
                        d[sx] = (uint16_t)(extract_bits(base, o, mask) | pal);
                } else {
                    uint16_t pixel = extract_bits(base, o, mask);
                    if (pixel) {
                        if (nonzero_op == PIXEL_COLOR)
                            d[sx] = color;
                        else if (nonzero_op == PIXEL_COPY)
                            d[sx] = (uint16_t)(pixel | pal);
                    } else {
                        if (zero_op == PIXEL_COLOR)
                            d[sx] = color;
                        else if (zero_op == PIXEL_COPY)
                            d[sx] = pal;
                    }
                }
            }

            sx = xflip ? ((sx - 1) & XPOSMASK) : ((sx + 1) & XPOSMASK);
            if (!scale) {
                ix += 0x100;
                o += (uint32_t)bpp;
            } else {
                int tx = ix >> 8;
                ix += step_x;
                tx = (ix >> 8) - tx;
                o += (uint32_t)(bpp * tx);
            }
        }

    clipy:
        sy = yflip ? ((sy - 1) & YPOSMASK) : ((sy + 1) & YPOSMASK);
        if (!scale) {
            iy += 0x100;
            int w = width_px;
            if (skip) {
                offset += 8;
                w -= (pre + post) >> 8;
                if (w > 0) offset += (uint32_t)(w * bpp);
            } else {
                offset += (uint32_t)(w * bpp);
            }
        } else {
            int ty = iy >> 8;
            iy += ystep;
            ty = (iy >> 8) - ty;
            if (!skip) {
                offset += (uint32_t)(ty * width_px * bpp);
            } else if (ty--) {
                o = offset + 8;
                int w = width_px - ((pre + post) >> 8);
                if (w > 0) o += (uint32_t)(w * bpp);
                while (ty-- > 0) {
                    uint8_t val = (uint8_t)extract_bits(base, o, 0xffu);
                    o += 8;
                    int pr = (val & 0x0f) << preskip;
                    int po = ((val >> 4) & 0x0f) << postskip;
                    w = width_px - pr - po;
                    if (w > 0) o += (uint32_t)(w * bpp);
                }
                offset = o;
            }
        }
    }
}

static uint16_t dma_r(midtunit_t *b, uint32_t reg)
{
    reg &= 0x0fu;
    if (reg == 0) reg = 1;
    return b->dma_reg[reg];
}

static void dma_w(midtunit_t *b, uint32_t reg, uint16_t data)
{
    static const uint8_t reg_map[2][16] = {
        { 0,1,2,3,4,5,6,7,8,9,10,11,16,17,14,15 },
        { 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15 }
    };
    int regbank = (b->dma_reg[DMA_CONFIG] >> 5) & 1;
    int regnum = reg_map[regbank][reg & 0x0fu];
    b->dma_reg[regnum] = data;

    if (regnum != DMA_COMMAND)
        return;

    int command = b->dma_reg[DMA_COMMAND];
    tms34010_set_irq_line(&b->cpu, 0, 0);
    if (!(command & 0x8000)) {
        b->dma_cycles_left = 0;
        return;
    }

    int bpp_code = (command >> 12) & 7;
    int xpos = b->dma_reg[DMA_XSTART] & XPOSMASK;
    int ypos = b->dma_reg[DMA_YSTART] & YPOSMASK;
    int width = b->dma_reg[DMA_WIDTH] & 0x3ff;
    int height = b->dma_reg[DMA_HEIGHT] & 0x3ff;
    uint16_t pal = b->dma_reg[DMA_PALETTE] & 0x7f00u;
    uint16_t color = pal | (b->dma_reg[DMA_COLOR] & 0xffu);
    int xflip = (command >> 4) & 1;
    int yflip = (command >> 5) & 1;
    int skip  = (command >> 7) & 1;
    int preskip  = (command >> 8) & 3;
    int postskip = (command >> 10) & 3;
    int xstep = b->dma_reg[DMA_SCALE_X] ? b->dma_reg[DMA_SCALE_X] : 0x100;
    int ystep = b->dma_reg[DMA_SCALE_Y] ? b->dma_reg[DMA_SCALE_Y] : 0x100;
    int topclip   = b->dma_reg[DMA_TOPCLIP] & 0x1ff;
    int botclip   = b->dma_reg[DMA_BOTCLIP] & 0x1ff;
    int leftclip  = b->dma_reg[DMA_LEFTCLIP] & 0x3ff;
    int rightclip = b->dma_reg[DMA_RIGHTCLIP] & 0x3ff;

    uint32_t gfxoffset = (uint32_t)b->dma_reg[DMA_OFFSETLO] | ((uint32_t)b->dma_reg[DMA_OFFSETHI] << 16);
    if ((command & 0x0f) == 0x0c)
        gfxoffset = 0;
    if (!b->gfx_rom_large && gfxoffset >= 0x2000000u)
        gfxoffset -= 0x2000000u;
    if (gfxoffset >= 0xf8000000u)
        gfxoffset -= 0xf8000000u;

    int pixels = 0;
    if (gfxoffset < 0x10000000u) {
        int startskip, endskip;
        if (command & 0x40) {
            startskip = b->dma_reg[DMA_LRSKIP] & 0xff;
            endskip   = b->dma_reg[DMA_LRSKIP] >> 8;
        } else {
            startskip = 0;
            endskip   = b->dma_reg[DMA_LRSKIP];
        }
        int scale = (xstep != 0x100 || ystep != 0x100);
        midtunit_dma_draw(b, command, bpp_code, gfxoffset, xpos, ypos, width, height,
                          pal, color, xflip, yflip, skip, scale, preskip, postskip,
                          startskip, endskip, xstep, ystep, leftclip, rightclip, topclip, botclip);
        if (!scale)
            pixels = width * height;
        else if (xstep && ystep)
            pixels = ((width << 8) / xstep) * ((height << 8) / ystep);
    }

    /* 41 ns per pixel at 50 MHz (20 ns/cycle) */
    int cyc = (int)((41LL * pixels + 80) / 160);
    if (cyc < 1) cyc = 1;
    b->dma_cycles_left = cyc;
    b->dma_just_started = 1;
    tms34010_abort_timeslice(&b->cpu);
}

/* ---- Shift Register callbacks ---- */

static void to_shiftreg(void *ctx, uint32_t address, uint16_t *shiftreg)
{
    midtunit_t *b = (midtunit_t *)ctx;
    uint32_t idx = (address >> 3) & (VRAM_WORDS - 1);
    if (idx + 1024 <= VRAM_WORDS)
        memcpy(shiftreg, &b->vram[idx], 1024 * sizeof(uint16_t));
}

static void from_shiftreg(void *ctx, uint32_t address, uint16_t *shiftreg)
{
    midtunit_t *b = (midtunit_t *)ctx;
    uint32_t idx = (address >> 3) & (VRAM_WORDS - 1);
    if (idx + 1024 <= VRAM_WORDS)
        memcpy(&b->vram[idx], shiftreg, 1024 * sizeof(uint16_t));
}

/* ---- Main CPU Bus ---- */

static uint16_t main_read16(void *ctx, uint32_t bit_addr)
{
    midtunit_t *b = (midtunit_t *)ctx;

    /* Program ROM: 0xff800000..0xffffffff and mirror 0x1f800000..0x1fffffff */
    if (bit_addr >= 0xff800000u || (bit_addr >= 0x1f800000u && bit_addr <= 0x1fffffffu)) {
        uint32_t boff = ((bit_addr & 0x007fffffu) >> 3) & (MAIN_ROM_SIZE - 2);
        return (uint16_t)(b->main_rom[boff] | ((uint16_t)b->main_rom[boff + 1] << 8));
    }
    /* Main RAM: 0x01000000..0x013fffff */
    if (bit_addr >= 0x01000000u && bit_addr <= 0x013fffffu) {
        return b->ram[(bit_addr - 0x01000000u) >> 4];
    }
    /* VRAM: 0x00000000..0x003fffff */
    if (bit_addr <= 0x003fffffu) {
        uint32_t off = ((bit_addr >> 4) & 0x3ffffu) * 2u;
        if (b->videobank_select)
            return (uint16_t)((b->vram[off] & 0x00ffu) | (b->vram[off + 1] << 8));
        else
            return (uint16_t)((b->vram[off] >> 8) | (b->vram[off + 1] & 0xff00u));
    }
    /* GFX ROM: 0x02000000..0x07ffffff */
    if (bit_addr >= 0x02000000u && bit_addr <= 0x07ffffffu) {
        uint32_t off = (bit_addr - 0x02000000u) >> 4;
        uint32_t bank_base = b->gfxbank_offset[(off >> 21) & 1u];
        uint32_t boff = bank_base + (off & 0x001fffffu) * 2u;
        if (boff + 1 < GFX_ROM_SIZE)
            return (uint16_t)(b->gfx_rom[boff] | ((uint16_t)b->gfx_rom[boff + 1] << 8));
        return 0xffffu;
    }
    /* CMOS NVRAM: 0x01400000..0x0141ffff */
    if (bit_addr >= 0x01400000u && bit_addr <= 0x0141ffffu) {
        return b->cmos[(bit_addr - 0x01400000u) >> 4];
    }
    /* Inputs: 0x01600000..0x0160003f */
    if (bit_addr >= 0x01600000u && bit_addr <= 0x0160003fu) {
        switch ((bit_addr >> 4) & 3u) {
            case 0: return b->in0;
            case 1: return b->in1;
            case 2: return b->in2;
            case 3: return b->dsw;
        }
    }
    /* Palette RAM: 0x01800000..0x0187ffff */
    if (bit_addr >= 0x01800000u && bit_addr <= 0x0187ffffu) {
        return b->pal_raw[(bit_addr - 0x01800000u) >> 4];
    }
    /* DMA registers: 0x01a80000..0x01a800ff */
    if (bit_addr >= 0x01a80000u && bit_addr <= 0x01a800ffu) {
        return dma_r(b, (bit_addr - 0x01a80000u) >> 4);
    }
    /* Per-game protection */
    if (b->set && b->set->game_kind == 2) {
        /* MK2 protection (MAME midtunit_m.cpp init_mk2) */
        if ((bit_addr >= 0x01a190e0u && bit_addr <= 0x01a190ffu) ||
            (bit_addr >= 0x01a3d0c0u && bit_addr <= 0x01a3d0ffu)) {
            return b->mk2_prot_data;
        }
        if (bit_addr >= 0x01a191c0u && bit_addr <= 0x01a191dfu) {
            return b->mk2_prot_data >> 1;
        }
        if ((bit_addr >= 0x01d9d1e0u && bit_addr <= 0x01d9d1ffu) ||
            (bit_addr >= 0x01def920u && bit_addr <= 0x01def93fu)) {
            return 2;
        }
    } else if (b->set && b->set->game_kind == 1) {
        /* NBA Jam protection: 0x01b14020..0x01b2503f */
        if (bit_addr >= 0x01b14020u && bit_addr <= 0x01b2503fu) {
            uint16_t res = b->nbajam_prot_queue[b->nbajam_prot_index];
            if (b->nbajam_prot_index < 4) b->nbajam_prot_index++;
            return res;
        }
    } else {
        /* MK T-Unit protection: 0x01b00000..0x01b6ffff */
        if (bit_addr >= 0x01b00000u && bit_addr <= 0x01b6ffffu) {
            if (b->mk_prot_index >= sizeof(s_mk_prot_values))
                b->mk_prot_index = 0;
            uint16_t res = (uint16_t)s_mk_prot_values[b->mk_prot_index] << 9;
            b->mk_prot_index++;
            return res;
        }
    }
    /* Sound status: 0x01d00000..0x01d0001f */
    if (bit_addr >= 0x01d00000u && bit_addr <= 0x01d0001fu) {
        if (b->set && b->set->game_kind == 2) {
            return (uint16_t)(dcs_control_r(&b->dcs) >> 4);
        }
        if (b->fake_sound_state) {
            b->fake_sound_state--;
            return 0;
        }
        return 0xffffu;
    }
    /* Sound data read: 0x01d01020..0x01d0103f */
    if (bit_addr >= 0x01d01020u && bit_addr <= 0x01d0103fu) {
        if (b->set && b->set->game_kind == 2)
            return (uint16_t)(dcs_data_r(&b->dcs) & 0xffu);
        return 0xffffu;
    }
    return 0xffffu;
}

static void main_write16(void *ctx, uint32_t bit_addr, uint16_t data)
{
    midtunit_t *b = (midtunit_t *)ctx;

    /* Main RAM: 0x01000000..0x013fffff */
    if (bit_addr >= 0x01000000u && bit_addr <= 0x013fffffu) {
        b->ram[(bit_addr - 0x01000000u) >> 4] = data;
        return;
    }
    /* VRAM: 0x00000000..0x003fffff */
    if (bit_addr <= 0x003fffffu) {
        uint32_t off = ((bit_addr >> 4) & 0x3ffffu) * 2u;
        if (b->videobank_select) {
            b->vram[off]     = (uint16_t)((data & 0xffu) | ((b->dma_reg[DMA_PALETTE] & 0xffu) << 8));
            b->vram[off + 1] = (uint16_t)(((data >> 8) & 0xffu) | (b->dma_reg[DMA_PALETTE] & 0xff00u));
        } else {
            b->vram[off]     = (uint16_t)((b->vram[off] & 0xffu) | ((data & 0xffu) << 8));
            b->vram[off + 1] = (uint16_t)((b->vram[off + 1] & 0xffu) | (data & 0xff00u));
        }
        return;
    }
    /* CMOS NVRAM: 0x01400000..0x0141ffff */
    if (bit_addr >= 0x01400000u && bit_addr <= 0x0141ffffu) {
        b->cmos[(bit_addr - 0x01400000u) >> 4] = data;
        b->cmos_we = 0;
        return;
    }
    /* CMOS enable: 0x01480000..0x014fffff */
    if (bit_addr >= 0x01480000u && bit_addr <= 0x014fffffu) {
        b->cmos_we = 1;
        return;
    }
    /* Palette RAM: 0x01800000..0x0187ffff */
    if (bit_addr >= 0x01800000u && bit_addr <= 0x0187ffffu) {
        uint32_t idx = (bit_addr - 0x01800000u) >> 4;
        b->pal_raw[idx] = data;
        b->pal_argb[idx] = xrgb555_to_argb(data);
        return;
    }
    /* DMA registers: 0x01a80000..0x01a800ff */
    if (bit_addr >= 0x01a80000u && bit_addr <= 0x01a800ffu) {
        dma_w(b, (bit_addr - 0x01a80000u) >> 4, data);
        return;
    }
    /* Per-game protection */
    if (b->set && b->set->game_kind == 2) {
        if ((bit_addr >= 0x00f20c60u && bit_addr <= 0x00f20c7fu) ||
            (bit_addr >= 0x00f42820u && bit_addr <= 0x00f4283fu)) {
            b->mk2_prot_data = data;
            return;
        }
    } else if (b->set && b->set->game_kind == 1) {
        /* NBA Jam protection: 0x01b14020..0x01b2503f */
        if (bit_addr >= 0x01b14020u && bit_addr <= 0x01b2503fu) {
            uint32_t word_off = (bit_addr - 0x01b14020u) >> 4;
            int table_index = (int)((word_off >> 6) & 0x7fu);
            uint32_t protval = s_nbajam_prot_values[table_index];
            b->nbajam_prot_queue[0] = data;
            b->nbajam_prot_queue[1] = (uint16_t)(((protval >> 24) & 0xffu) << 9);
            b->nbajam_prot_queue[2] = (uint16_t)(((protval >> 16) & 0xffu) << 9);
            b->nbajam_prot_queue[3] = (uint16_t)(((protval >>  8) & 0xffu) << 9);
            b->nbajam_prot_queue[4] = (uint16_t)(((protval >>  0) & 0xffu) << 9);
            b->nbajam_prot_index = 0;
            return;
        }
    } else {
        /* MK T-Unit protection: 0x01b00000..0x01b6ffff */
        if (bit_addr >= 0x01b00000u && bit_addr <= 0x01b6ffffu) {
            int first_val = (data >> 9) & 0x3f;
            size_t i;
            for (i = 0; i < sizeof(s_mk_prot_values); i++) {
                if (s_mk_prot_values[i] == first_val) {
                    b->mk_prot_index = (uint8_t)i;
                    break;
                }
            }
            if (i == sizeof(s_mk_prot_values))
                b->mk_prot_index = 0;
            return;
        }
    }
    /* Sound write: 0x01d01020..0x01d0103f */
    if (bit_addr >= 0x01d01020u && bit_addr <= 0x01d0103fu) {
        uint32_t off = (bit_addr - 0x01d01020u) >> 4;
        if (b->set && b->set->game_kind == 2) {
            if (off == 1) {
                dcs_reset_w(&b->dcs, (data & 0x100u) ? 1 : 0);
                dcs_data_w(&b->dcs, data & 0xffu);
            }
            return;
        }
        if (off == 1) {
            int rst = (~data & 0x100) ? 1 : 0;
            if (rst != b->snd_halted)
                adpcm_reset_board(b, rst);
            b->snd_latch = (uint8_t)(data & 0xffu);
            if (!b->snd_halted)
                b->snd_cpu.irq = 1;
            b->fake_sound_state = 128;
        }
        return;
    }
    /* Watchdog: 0x01d81060..0x01d8107f (no-op) */
    if (bit_addr >= 0x01d81060u && bit_addr <= 0x01d8107fu) {
        return;
    }
    /* T-Unit control: 0x01f00000..0x01f0001f (and 0x01b00000..0x01b0001f when not MK1 prot) */
    if ((bit_addr >= 0x01f00000u && bit_addr <= 0x01f0001fu) ||
        (bit_addr >= 0x01b00000u && bit_addr <= 0x01b0001fu)) {
        b->control = data;
        if (!(b->control & 0x0080) || !b->gfx_rom_large)
            b->gfxbank_offset[0] = 0x000000;
        else
            b->gfxbank_offset[0] = 0x800000;
        b->videobank_select = (uint8_t)((b->control >> 5) & 1);
        return;
    }
}

static void trace_hook(void *ctx, uint32_t pc, uint16_t op)
{
    midtunit_t *b = (midtunit_t *)ctx;
    if (!b->trace_fp || b->trace_rem == 0) return;
    fprintf(b->trace_fp, "%08X %04X\n", pc, op);
    b->trace_rem--;
    if (b->trace_rem == 0)
        b->cpu.trace_cb = NULL;
}

/* ---- Scanline renderer ---- */

static void render_scanline(midtunit_t *b, int y)
{
    tms34010_display_params_t p;
    tms34010_get_display_params(&b->cpu, &p);

    /* Match MAME tms340x0 dynamic visarea: [heblnk..hsblnk-1] x [veblnk..vsblnk-1] */
    int vis_y0 = (p.veblnk > 0 && p.vsblnk > p.veblnk) ? p.veblnk : VIS_Y0;
    int row = y - vis_y0;
    if (row < 0 || row >= MIDTUNIT_H) return;

    uint32_t *dst = &b->fb[row * MIDTUNIT_W];
    if (!p.enabled || y >= p.vsblnk) {
        for (int x = 0; x < MIDTUNIT_W; x++)
            dst[x] = 0xff000000u;
        return;
    }

    const uint16_t *src = &b->vram[(p.rowaddr << 9) & 0x3fe00u];
    int coladdr = p.coladdr << 1;
    int vis_x0 = (p.hsblnk > p.heblnk) ? p.heblnk : VIS_X0;
    int he = p.heblnk;
    int hs = p.hsblnk;

    for (int i = 0; i < MIDTUNIT_W; i++) {
        int x = vis_x0 + i;
        if (x < he || x >= hs) {
            dst[i] = 0xff000000u;
        } else {
            uint16_t pen = src[(coladdr + (x - he)) & 0x1ff] & 0x7fffu;
            dst[i] = b->pal_argb[pen];
        }
    }
}

/* ---- Lifecycle ---- */

midtunit_t *midtunit_create(midtunit_machine m)
{
    const midtunit_set_def *s = find_set(m);
    if (!s) return NULL;
    midtunit_t *b = (midtunit_t *)calloc(1, sizeof(midtunit_t));
    if (!b) return NULL;
    b->id = m;
    b->set = s;
    b->audio_rate = 44100;
    b->gfx_rom_large = (s->game_kind == 2) ? 1 : 0;
    b->gfxbank_offset[0] = 0x000000;
    b->gfxbank_offset[1] = 0x400000;
    b->in0 = 0xffffu;
    b->in1 = 0xffffu;
    b->in2 = 0xffffu;
    b->pend_in0 = 0xffffu;
    b->pend_in1 = 0xffffu;
    b->pend_in2 = 0xffffu;
    b->dsw = (s->game_kind == 2) ? 0xfc7du : (s->game_kind == 1) ? 0x7ffdu : 0xfe7du; /* Default DIP switches (MAME midtunit.cpp) */

    b->main_rom = (uint8_t *)calloc(1, MAIN_ROM_SIZE);
    b->gfx_rom  = (uint8_t *)calloc(1, GFX_ROM_SIZE);
    b->snd_rom  = (uint8_t *)calloc(1, SND_CPU_SIZE);
    b->oki_rom  = (uint8_t *)calloc(1, SND_OKI_SIZE);
    b->oki_view = (uint8_t *)calloc(1, 0x40000);
    b->dcs_rom  = (uint8_t *)calloc(1, DCS_ROM_SIZE);
    b->ram      = (uint16_t *)calloc(RAM_WORDS, sizeof(uint16_t));
    b->vram     = (uint16_t *)calloc(VRAM_WORDS, sizeof(uint16_t));

    if (!b->main_rom || !b->gfx_rom || !b->snd_rom || !b->oki_rom ||
        !b->oki_view || !b->dcs_rom || !b->ram || !b->vram) {
        midtunit_destroy(b);
        return NULL;
    }

    tms34010_init(&b->cpu, b, main_read16, main_write16);
    b->cpu.to_shiftreg = to_shiftreg;
    b->cpu.from_shiftreg = from_shiftreg;
    b->cpu.pixperclock = 2;
    b->cpu.screen_width = MIDTUNIT_W;
    b->cpu.cycles_per_line = (int)(CPU_CLOCK_HZ / (MIDTUNIT_FPS * VTOTAL_LINES));

    m6809_bus sbus = { b, snd_read, snd_write };
    m6809_init(&b->snd_cpu, &sbus);
    ym2151_init(&b->ym, YM_CLOCK_HZ);
    okim6295_init(&b->oki, OKI_CLOCK_HZ, 1); /* PIN7_HIGH */
    okim6295_set_rom(&b->oki, b->oki_view, 0x40000);
    dcs_init(&b->dcs, b->dcs_rom);

    return b;
}

void midtunit_destroy(midtunit_t *b)
{
    if (!b) return;
    free(b->main_rom);
    free(b->gfx_rom);
    free(b->snd_rom);
    free(b->oki_rom);
    free(b->oki_view);
    free(b->dcs_rom);
    free(b->ram);
    free(b->vram);
    free(b);
}

void midtunit_reset(midtunit_t *b)
{
    if (!b) return;
    memset(b->ram, 0, RAM_WORDS * sizeof(uint16_t));
    memset(b->vram, 0, VRAM_WORDS * sizeof(uint16_t));
    memset(b->pal_raw, 0, sizeof(b->pal_raw));
    for (int i = 0; i < PAL_ENTRIES; i++) b->pal_argb[i] = 0xff000000u;
    memset(b->fb, 0, sizeof(b->fb));
    memset(b->dma_reg, 0, sizeof(b->dma_reg));
    memset(b->snd_ram, 0, sizeof(b->snd_ram));
    memset(b->hidden_ram, 0, sizeof(b->hidden_ram));

    b->control = 0;
    b->videobank_select = 0;
    b->gfxbank_offset[0] = 0x000000;
    b->gfxbank_offset[1] = 0x400000;
    b->dma_cycles_left = 0;
    b->cmos_we = 0;
    b->mk_prot_index = 0;
    memset(b->nbajam_prot_queue, 0, sizeof(b->nbajam_prot_queue));
    b->nbajam_prot_index = 0;
    b->mk2_prot_data = 0;
    b->fake_sound_state = 0;
    b->snd_latch = 0;
    b->dac_val = 0x80;
    b->ym_last_l = b->ym_last_r = b->oki_last = 0;
    b->snd_cyc_acc = b->ym_acc = b->oki_acc = b->out_acc = 0.0;
    b->ring_rd = b->ring_wr = b->ring_cnt = 0;
    b->frames = 0;

    /* Prepare fixed upper OKI bank */
    memcpy(b->oki_view + 0x20000, b->oki_rom + 0x60000, 0x20000);
    b->oki_bank = 0xff;
    adpcm_select_oki_bank(b, 0);

    tms34010_reset(&b->cpu);
    if (b->set && b->set->game_kind == 2) {
        dcs_reset(&b->dcs);
    } else {
        adpcm_reset_board(b, 1);
        adpcm_reset_board(b, 0);
    }
}

midtunit_machine midtunit_machine_id(const midtunit_t *b) { return b ? b->id : 0; }

/* ---- Controls & Frame ---- */

void midtunit_set_controls(midtunit_t *b, const midtunit_controls *c)
{
    if (!b || !c) return;
    uint16_t i0 = 0xffffu, i1 = 0xffffu, i2 = 0xffffu;
    /* IN0: P1 (bits 0..6), P2 (bits 8..14) */
    if (c->up[0])     i0 &= ~0x0001u;
    if (c->down[0])   i0 &= ~0x0002u;
    if (c->left[0])   i0 &= ~0x0004u;
    if (c->right[0])  i0 &= ~0x0008u;
    if (c->btn[0][0]) i0 &= ~0x0010u; /* P1 High Punch */
    if (c->btn[0][1]) i0 &= ~0x0020u; /* P1 Block */
    if (c->btn[0][2]) i0 &= ~0x0040u; /* P1 High Kick */

    if (c->up[1])     i0 &= ~0x0100u;
    if (c->down[1])   i0 &= ~0x0200u;
    if (c->left[1])   i0 &= ~0x0400u;
    if (c->right[1])  i0 &= ~0x0800u;
    if (c->btn[1][0]) i0 &= ~0x1000u; /* P2 High Punch */
    if (c->btn[1][1]) i0 &= ~0x2000u; /* P2 Block */
    if (c->btn[1][2]) i0 &= ~0x4000u; /* P2 High Kick */

    /* IN1: Coins, Starts, Service */
    if (c->coin[0])   i1 &= ~0x0001u;
    if (c->coin[1])   i1 &= ~0x0002u;
    if (c->start[0])  i1 &= ~0x0004u;
    if (c->start[1])  i1 &= ~0x0020u;
    if (c->service)   i1 &= ~0x0040u;

    if (b->set && b->set->game_kind == 1) {
        /* NBA Jam: IN1 has P3/P4 Coin & Start; IN2 has P3/P4 stick + 3 buttons */
        if (c->coin[2])   i1 &= ~0x0080u;
        if (c->coin[3])   i1 &= ~0x0100u;
        if (c->start[2])  i1 &= ~0x0200u;
        if (c->start[3])  i1 &= ~0x0400u;

        if (c->up[2])     i2 &= ~0x0001u;
        if (c->down[2])   i2 &= ~0x0002u;
        if (c->left[2])   i2 &= ~0x0004u;
        if (c->right[2])  i2 &= ~0x0008u;
        if (c->btn[2][0]) i2 &= ~0x0010u; /* P3 Shoot / Block */
        if (c->btn[2][1]) i2 &= ~0x0020u; /* P3 Pass / Steal */
        if (c->btn[2][2]) i2 &= ~0x0040u; /* P3 Turbo */

        if (c->up[3])     i2 &= ~0x0100u;
        if (c->down[3])   i2 &= ~0x0200u;
        if (c->left[3])   i2 &= ~0x0400u;
        if (c->right[3])  i2 &= ~0x0800u;
        if (c->btn[3][0]) i2 &= ~0x1000u; /* P4 Shoot / Block */
        if (c->btn[3][1]) i2 &= ~0x2000u; /* P4 Pass / Steal */
        if (c->btn[3][2]) i2 &= ~0x4000u; /* P4 Turbo */
    } else if (b->set && b->set->game_kind == 2) {
        /* MK2: IN2 holds P1/P2 Low Punch, Low Kick, Block 2 */
        if (c->btn[0][3]) i2 &= ~0x0001u; /* P1 Low Punch */
        if (c->btn[0][4]) i2 &= ~0x0002u; /* P1 Low Kick */
        if (c->btn[0][5]) i2 &= ~0x0004u; /* P1 Block 2 */
        if (c->btn[1][3]) i2 &= ~0x0010u; /* P2 Low Punch */
        if (c->btn[1][4]) i2 &= ~0x0020u; /* P2 Low Kick */
        if (c->btn[1][5]) i2 &= ~0x0040u; /* P2 Block 2 */
    } else {
        /* MK: IN1 holds P1/P2 Low Punch, Low Kick, Block 2 */
        if (c->btn[1][3]) i1 &= ~0x0200u; /* P2 Low Punch */
        if (c->btn[1][4]) i1 &= ~0x0400u; /* P2 Low Kick */
        if (c->btn[1][5]) i1 &= ~0x0800u; /* P2 Block 2 */
        if (c->btn[0][3]) i1 &= ~0x1000u; /* P1 Low Punch */
        if (c->btn[0][4]) i1 &= ~0x2000u; /* P1 Low Kick */
        if (c->btn[0][5]) i1 &= ~0x8000u; /* P1 Block 2 */
    }

    b->pend_in0 = i0;
    b->pend_in1 = i1;
    b->pend_in2 = i2;
}

void midtunit_frame(midtunit_t *b)
{
    if (!b || !b->loaded) return;

    b->in0 = b->pend_in0;
    b->in1 = b->pend_in1;
    b->in2 = b->pend_in2;

    const double cpl = CPU_CLOCK_HZ / (MIDTUNIT_FPS * VTOTAL_LINES);
    double cyc_acc = 0.0;

    for (int y = 0; y < VTOTAL_LINES; y++) {
        tms34010_scanline_begin(&b->cpu, y);

        cyc_acc += cpl;
        int rem = (int)cyc_acc;
        cyc_acc -= rem;

        while (rem > 0) {
            int chunk = rem;
            if (b->dma_cycles_left > 0 && b->dma_cycles_left < chunk)
                chunk = b->dma_cycles_left;
            int ran = tms34010_run(&b->cpu, chunk);
            rem -= ran;
            if (b->dma_just_started) {
                b->dma_just_started = 0;
            } else if (b->dma_cycles_left > 0) {
                b->dma_cycles_left -= ran;
                if (b->dma_cycles_left <= 0) {
                    b->dma_cycles_left = 0;
                    b->dma_reg[DMA_COMMAND] &= ~0x8000u;
                    tms34010_set_irq_line(&b->cpu, 0, 1);
                }
            }
        }

        render_scanline(b, y);
        tms34010_scanline_end(&b->cpu, y);
        if (b->set && b->set->game_kind == 2)
            dcs_step_scanline(&b->dcs, b->audio_rate, dcs_push_cb, b);
        else
            adpcm_step_scanline(b);
    }

    b->frames++;
}

const uint32_t *midtunit_pixels(const midtunit_t *b) { return b ? b->fb : NULL; }

/* ---- CMOS NVRAM ---- */

const uint8_t *midtunit_nvram(const midtunit_t *b) { return b ? (const uint8_t *)b->cmos : NULL; }

void midtunit_set_nvram(midtunit_t *b, const uint8_t *data, size_t n)
{
    if (!b || !data) return;
    if (n > MIDTUNIT_NV_SIZE) n = MIDTUNIT_NV_SIZE;
    memcpy(b->cmos, data, n);
}

/* ---- Audio ring API ---- */

void midtunit_set_audio_rate(midtunit_t *b, int rate)
{
    if (b && rate >= 8000 && rate <= 96000) b->audio_rate = rate;
}

int midtunit_audio_avail(const midtunit_t *b) { return b ? b->ring_cnt : 0; }

int midtunit_audio_take(midtunit_t *b, int16_t *out, int max)
{
    if (!b || !out || max <= 0) return 0;
    int n = b->ring_cnt < max ? b->ring_cnt : max;
    for (int i = 0; i < n; i++) {
        out[i] = b->ring[b->ring_rd];
        b->ring_rd = (b->ring_rd + 1) % AUDIO_RING;
    }
    b->ring_cnt -= n;
    return n;
}

void midtunit_audio_drop(midtunit_t *b, int keep)
{
    if (!b) return;
    while (b->ring_cnt > keep) {
        b->ring_rd = (b->ring_rd + 1) % AUDIO_RING;
        b->ring_cnt--;
    }
}

/* ---- Debug helpers ---- */

uint32_t midtunit_pc(const midtunit_t *b) { return b ? b->cpu.pc : 0; }
uint16_t midtunit_peek_ram(const midtunit_t *b, uint32_t word_offset) {
    return (b && word_offset < RAM_WORDS) ? b->ram[word_offset] : 0;
}
unsigned long midtunit_frames_run(const midtunit_t *b) { return b ? b->frames : 0; }

void midtunit_set_trace(midtunit_t *b, FILE *f, uint64_t max_insns)
{
    if (!b) return;
    b->trace_fp = f;
    b->trace_rem = max_insns;
    b->cpu.trace_cb = (f && max_insns > 0) ? trace_hook : NULL;
}

/* ---- Minimal ZIP reader (central directory, stored + deflate) ---- */

typedef struct {
    const char *name;
    uint16_t    name_len;
    uint16_t    method;
    uint32_t    crc;
    uint32_t    comp_size;
    uint32_t    uncomp_size;
    uint32_t    lh_off;
} zip_ent;

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int parse_zip_cd(const uint8_t *z, size_t zn, zip_ent *ents, int max_ents)
{
    if (!z || zn < 22) return -1;
    size_t eocd = zn - 22;
    size_t min_eocd = zn > 65557 ? zn - 65557 : 0;
    while (eocd > min_eocd && rd32le(z + eocd) != 0x06054b50u) eocd--;
    if (rd32le(z + eocd) != 0x06054b50u) return -1;

    uint16_t count = rd16le(z + eocd + 10);
    uint32_t cd_off = rd32le(z + eocd + 16);
    if (cd_off >= zn) return -1;

    int out = 0;
    size_t p = cd_off;
    for (int i = 0; i < count && p + 46 <= zn; i++) {
        if (rd32le(z + p) != 0x02014b50u) break;
        uint16_t method = rd16le(z + p + 10);
        uint32_t crc    = rd32le(z + p + 16);
        uint32_t csz    = rd32le(z + p + 20);
        uint32_t usz    = rd32le(z + p + 24);
        uint16_t nlen   = rd16le(z + p + 28);
        uint16_t xlen   = rd16le(z + p + 30);
        uint16_t clen   = rd16le(z + p + 32);
        uint32_t lhoff  = rd32le(z + p + 42);
        if (p + 46 + nlen + xlen + clen > zn) break;
        if (out < max_ents) {
            ents[out].name = (const char *)(z + p + 46);
            ents[out].name_len = nlen;
            ents[out].method = method;
            ents[out].crc = crc;
            ents[out].comp_size = csz;
            ents[out].uncomp_size = usz;
            ents[out].lh_off = lhoff;
            out++;
        }
        p += 46 + nlen + xlen + clen;
    }
    return out;
}

static int zip_extract(const uint8_t *z, size_t zn, const zip_ent *e, uint8_t *dst)
{
    if (e->lh_off + 30 > zn) return -1;
    if (rd32le(z + e->lh_off) != 0x04034b50u) return -1;
    uint16_t nlen = rd16le(z + e->lh_off + 26);
    uint16_t xlen = rd16le(z + e->lh_off + 28);
    size_t data_off = (size_t)e->lh_off + 30 + nlen + xlen;
    if (data_off + e->comp_size > zn) return -1;

    if (e->method == 0) {
        if (e->comp_size != e->uncomp_size) return -1;
        memcpy(dst, z + data_off, e->uncomp_size);
        return 0;
    }
    if (e->method == 8) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        zs.next_in = (Bytef *)(z + data_off);
        zs.avail_in = (uInt)e->comp_size;
        zs.next_out = (Bytef *)dst;
        zs.avail_out = (uInt)e->uncomp_size;
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -1;
        int rc = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        return (rc == Z_STREAM_END && zs.total_out == e->uncomp_size) ? 0 : -1;
    }
    return -1;
}

static int find_zip_rom(const zip_ent *ents, int nents, const midtunit_rom_ent *r)
{
    /* Match by exact CRC + size first (handles merged-set subfolder names!) */
    for (int i = 0; i < nents; i++) {
        if (ents[i].uncomp_size == r->size && ents[i].crc == r->crc)
            return i;
    }
    return -1;
}

int midtunit_zip_set_ok(midtunit_machine id, const uint8_t *zip, size_t zip_size)
{
    const midtunit_set_def *s = find_set(id);
    if (!s || !zip) return 0;
    zip_ent ents[256];
    int n = parse_zip_cd(zip, zip_size, ents, 256);
    if (n <= 0) return 0;
    for (int i = 0; i < s->nroms; i++) {
        if (find_zip_rom(ents, n, &s->roms[i]) < 0) return 0;
    }
    return 1;
}

int midtunit_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max)
{
    int found = 0;
    int nsets = midtunit_set_count();
    for (int i = 0; i < nsets && found < max; i++) {
        if (midtunit_zip_set_ok(midtunit_sets[i].id, zip, zip_size))
            ids[found++] = midtunit_sets[i].id;
    }
    return found;
}

int midtunit_load_zip_mem(midtunit_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen)
{
    if (!b || !b->set || !zip) {
        if (err && errlen) snprintf(err, errlen, "invalid arguments");
        return -1;
    }
    zip_ent ents[256];
    int nents = parse_zip_cd(zip, zip_size, ents, 256);
    if (nents <= 0) {
        if (err && errlen) snprintf(err, errlen, "not a valid zip archive");
        return -1;
    }

    memset(b->main_rom, 0, MAIN_ROM_SIZE);
    memset(b->gfx_rom,  0, GFX_ROM_SIZE);
    memset(b->snd_rom,  0, SND_CPU_SIZE);
    memset(b->oki_rom,  0, SND_OKI_SIZE);
    memset(b->dcs_rom,  0xff, DCS_ROM_SIZE);

    uint8_t *tmp = NULL;
    size_t tmp_cap = 0;

    for (int i = 0; i < b->set->nroms; i++) {
        const midtunit_rom_ent *r = &b->set->roms[i];
        int ei = find_zip_rom(ents, nents, r);
        if (ei < 0) {
            free(tmp);
            if (err && errlen)
                snprintf(err, errlen, "missing ROM %s (crc %08x, size %u)", r->name, r->crc, r->size);
            return -1;
        }
        if (r->size > tmp_cap) {
            free(tmp);
            tmp = (uint8_t *)malloc(r->size);
            if (!tmp) return -1;
            tmp_cap = r->size;
        }
        if (zip_extract(zip, zip_size, &ents[ei], tmp) != 0) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "failed to extract %s", r->name);
            return -1;
        }
        uint32_t got_crc = (uint32_t)crc32(0, tmp, r->size);
        if (got_crc != r->crc) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "CRC mismatch on %s", r->name);
            return -1;
        }

        uint8_t *dst = NULL;
        size_t dst_cap = 0;
        if (r->region == 0) { dst = b->main_rom; dst_cap = MAIN_ROM_SIZE; }
        else if (r->region == 1) { dst = b->gfx_rom; dst_cap = GFX_ROM_SIZE; }
        else if (r->region == 2) { dst = b->snd_rom; dst_cap = SND_CPU_SIZE; }
        else if (r->region == 3) { dst = b->oki_rom; dst_cap = SND_OKI_SIZE; }
        else if (r->region == 4) {
            /* DCS 6 x 512 KB ROMs: MAME offsets 0x0, 0x200000, ..., 0xa00000 -> compact slot * 0x80000 */
            uint32_t slot = r->offset >> 21;
            if (slot < 6u && r->size <= 0x80000u)
                memcpy(b->dcs_rom + slot * 0x80000u, tmp, r->size);
            continue;
        }

        if (r->stride == 1) {
            if (r->offset + r->size <= dst_cap)
                memcpy(dst + r->offset, tmp, r->size);
            /* MK OKI ROM_RELOAD: 0x00000->0x40000 and 0x80000->0xc0000 */
            if (r->region == 3 && r->size == 0x40000u && (r->offset == 0x0u || r->offset == 0x80000u)) {
                memcpy(dst + r->offset + 0x40000u, tmp, 0x40000u);
            }
            /* NBA Jam sound CPU ROM_RELOAD: 0x10000 (128 KB) -> 0x30000 */
            if (r->region == 2 && r->size == 0x20000u && r->offset == 0x10000u) {
                memcpy(dst + 0x30000u, tmp, 0x20000u);
            }
        } else {
            for (uint32_t j = 0; j < r->size; j++) {
                uint32_t pos = r->offset + j * r->stride;
                if (pos < dst_cap) dst[pos] = tmp[j];
                /* nbajamp1/nbajamp2 maincpu ROM_RELOAD: 0x00000/1 (256 KB) -> 0x80000/1 */
                if (r->region == 0 && r->stride == 2 && r->size == 0x40000u && r->offset < 2u) {
                    uint32_t pos2 = pos + 0x80000u;
                    if (pos2 < dst_cap) dst[pos2] = tmp[j];
                }
            }
        }
    }

    free(tmp);
    b->loaded = 1;
    snprintf(b->load_log, sizeof(b->load_log), "Loaded %s (%d ROMs)", b->set->name, b->set->nroms);
    midtunit_reset(b);
    return 0;
}

int midtunit_load_zip(midtunit_t *b, const char *path, char *err, size_t errlen)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        if (err && errlen) snprintf(err, errlen, "cannot open %s", path);
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return -1; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    int rc = midtunit_load_zip_mem(b, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}

const char *midtunit_load_log(const midtunit_t *b) { return b ? b->load_log : ""; }

/* ---- APG1 Gamebin serialization (compressed with zlib for small packed exes) ---- */

static int write_u32le(FILE *f, uint32_t v)
{
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    return fwrite(b, 1, 4, f) == 4 ? 0 : -1;
}

static int read_u32le(FILE *f, uint32_t *v)
{
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) return -1;
    *v = rd32le(b);
    return 0;
}

static int write_zblob(FILE *f, const uint8_t *src, uint32_t raw_len)
{
    uLongf ccap = compressBound(raw_len);
    uint8_t *cbuf = (uint8_t *)malloc(ccap);
    if (!cbuf) return -1;
    uLongf clen = ccap;
    if (compress2(cbuf, &clen, src, raw_len, 6) != Z_OK) { free(cbuf); return -1; }
    int rc = 0;
    if (write_u32le(f, raw_len) != 0 || write_u32le(f, (uint32_t)clen) != 0 ||
        fwrite(cbuf, 1, clen, f) != clen)
        rc = -1;
    free(cbuf);
    return rc;
}

static int read_zblob(FILE *f, uint8_t *dst, uint32_t dst_cap)
{
    uint32_t raw_len = 0, clen = 0;
    if (read_u32le(f, &raw_len) != 0 || read_u32le(f, &clen) != 0) return -1;
    if (raw_len > dst_cap || clen > 32u * 1024u * 1024u) return -1;
    uint8_t *cbuf = (uint8_t *)malloc(clen);
    if (!cbuf) return -1;
    if (fread(cbuf, 1, clen, f) != clen) { free(cbuf); return -1; }
    uLongf dlen = raw_len;
    int rc = (uncompress(dst, &dlen, cbuf, clen) == Z_OK && dlen == raw_len) ? 0 : -1;
    free(cbuf);
    return rc;
}

int midtunit_write_gamebin(const midtunit_t *b, FILE *out)
{
    if (!b || !b->loaded || !out) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    if (write_u32le(out, (uint32_t)b->id) != 0) return -1;
    /* Store actual used GFX size (6 MB for MK, 8 MB for NBA Jam, 12 MB for MK2) */
    uint32_t gfx_len = (b->set && b->set->game_kind == 2) ? 0xc00000u
                     : (b->set && b->set->game_kind == 1) ? 0x800000u : 0x600000u;
    if (write_zblob(out, b->main_rom, MAIN_ROM_SIZE) != 0) return -1;
    if (write_zblob(out, b->gfx_rom, gfx_len) != 0) return -1;
    if (b->set && b->set->game_kind == 2) {
        if (write_zblob(out, b->dcs_rom, DCS_ROM_SIZE) != 0) return -1;
    } else {
        if (write_zblob(out, b->snd_rom, SND_CPU_SIZE) != 0) return -1;
        if (write_zblob(out, b->oki_rom, SND_OKI_SIZE) != 0) return -1;
    }
    return 0;
}

int midtunit_read_gamebin(midtunit_t *b, FILE *in)
{
    if (!b || !in) return -1;
    char magic[4];
    uint32_t mid = 0;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (read_u32le(in, &mid) != 0) return -1;
    if ((int)mid != b->id) return -1;
    memset(b->gfx_rom, 0, GFX_ROM_SIZE);
    if (read_zblob(in, b->main_rom, MAIN_ROM_SIZE) != 0) return -1;
    if (read_zblob(in, b->gfx_rom, GFX_ROM_SIZE) != 0) return -1;
    if (b->set && b->set->game_kind == 2) {
        if (read_zblob(in, b->dcs_rom, DCS_ROM_SIZE) != 0) return -1;
    } else {
        if (read_zblob(in, b->snd_rom, SND_CPU_SIZE) != 0) return -1;
        if (read_zblob(in, b->oki_rom, SND_OKI_SIZE) != 0) return -1;
    }
    b->loaded = 1;
    midtunit_reset(b);
    return 0;
}

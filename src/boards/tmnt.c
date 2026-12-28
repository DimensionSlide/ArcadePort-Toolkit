/*
 * Konami TMNT (1989) arcade board driver (Phase 20 stage 2).
 * Hardware behaviour derived from MAME 0.276 BSD-3-Clause sources:
 *   - src/mame/konami/tmnt.cpp
 *   - src/mame/konami/k052109.cpp, k051960.cpp
 *   - src/devices/sound/k007232.cpp, upd7759.cpp
 */
#include "arcadeport/boards/tmnt.h"
#include "arcadeport/z80.h"
#include "arcadeport/ym2151.h"
#include "m68k.h"
#include "../boards/m68k_bus.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "tmnt_sets.inc"

#define MAIN_ROM_SIZE  0x60000u
#define AUDIO_ROM_SIZE 0x8000u
#define TILE_ROM_SIZE  0x100000u
#define SPR_ROM_SIZE   0x200000u
#define PROM_SIZE      0x200u
#define PCM_ROM_SIZE   0x20000u
#define UPD_ROM_SIZE   0x20000u
#define TITLE_ROM_SIZE 0x80000u
#define AUDIO_RING_CAP 65536
#define AUDIO_COMP_CAP 3840 /* 20 ms at up to 192 kHz */
#define M68K_HZ        8000000.0
#define Z80_HZ         3579545.0

/* ---------------- K007232 PCM ---------------- */
typedef struct {
    uint32_t addr, start, counter, step;
    int play;
    int vol[2];
} k232_ch;
typedef struct {
    k232_ch ch[2];
    uint8_t wreg[16];
} k007232_t;

static void k232_reset(k007232_t *k) {
    memset(k, 0, sizeof(*k));
    for (int i = 0; i < 2; i++) k->ch[i].counter = 0x1000;
    k->ch[0].vol[0] = 255; k->ch[0].vol[1] = 0;
    k->ch[1].vol[0] = 0;   k->ch[1].vol[1] = 255;
}

static void k232_write(k007232_t *k, int offset, uint8_t data) {
    offset &= 15;
    k->wreg[offset] = data;
    if (offset == 12 || offset == 13) return;
    int ci = offset >= 6 ? 1 : 0;
    int reg = ci ? 6 : 0;
    int o = offset - reg;
    k232_ch *c = &k->ch[ci];
    if (o == 0 || o == 1) c->step = (uint32_t)(((k->wreg[reg + 1] & 0x0f) << 8) | k->wreg[reg]);
    else if (o >= 2 && o <= 4) c->start = (uint32_t)(((k->wreg[reg + 4] & 1) << 16) | (k->wreg[reg + 3] << 8) | k->wreg[reg + 2]);
    else if (o == 5) {
        if (c->start < PCM_ROM_SIZE) { c->play = 1; c->addr = c->start; c->counter = 0x1000; }
    }
}

static uint8_t k232_read(k007232_t *k, int offset) {
    if (offset == 5 || offset == 11) {
        k232_ch *c = &k->ch[offset == 11 ? 1 : 0];
        if (c->start < PCM_ROM_SIZE) { c->play = 1; c->addr = c->start; c->counter = 0x1000; }
    }
    return 0;
}

/* one sample at clock/128 */
static void k232_sample(k007232_t *k, const uint8_t *rom, int *l, int *r) {
    int32_t ls = 0, rs = 0;
    for (int i = 0; i < 2; i++) {
        k232_ch *c = &k->ch[i];
        if (!c->play) continue;
        int vol_a = c->vol[0] * 2, vol_b = c->vol[1] * 2;
        uint32_t addr = c->addr & 0x1ffff;
        while (c->counter <= c->step) {
            uint8_t s = rom[addr++ & (PCM_ROM_SIZE - 1)];
            if ((s & 0x80) || addr >= PCM_ROM_SIZE) {
                if (k->wreg[13] & (1 << i)) addr = c->start;
                else { c->play = 0; break; }
            }
            c->counter += 0x1000 - c->step;
        }
        c->addr = addr;
        if (!c->play) continue;
        c->counter -= 32;
        int out = (rom[addr & (PCM_ROM_SIZE - 1)] & 0x7f) - 0x40;
        ls += out * vol_a;
        rs += out * vol_b;
    }
    *l = ls; *r = rs;
}

/* ---------------- uPD7759 (master / stand-alone mode) ---------------- */
enum { U_IDLE, U_DROP_DRQ, U_START, U_FIRST_REQ, U_LAST_SAMPLE, U_DUMMY1, U_ADDR_MSB,
       U_ADDR_LSB, U_DUMMY2, U_BLOCK_HEADER, U_NIBBLE_COUNT, U_NIBBLE_MSN, U_NIBBLE_LSN };
#define FRAC_BITS 20
#define FRAC_ONE (1 << FRAC_BITS)

static const int upd_step[16][16] = {
    { 0,  0,  1,  2,  3,   5,   7,  10,  0,   0,  -1,  -2,  -3,   -5,   -7,  -10 },
    { 0,  1,  2,  3,  4,   6,   8,  13,  0,  -1,  -2,  -3,  -4,   -6,   -8,  -13 },
    { 0,  1,  2,  4,  5,   7,  10,  15,  0,  -1,  -2,  -4,  -5,   -7,  -10,  -15 },
    { 0,  1,  3,  4,  6,   9,  13,  19,  0,  -1,  -3,  -4,  -6,   -9,  -13,  -19 },
    { 0,  2,  3,  5,  8,  11,  15,  23,  0,  -2,  -3,  -5,  -8,  -11,  -15,  -23 },
    { 0,  2,  4,  7, 10,  14,  19,  29,  0,  -2,  -4,  -7, -10,  -14,  -19,  -29 },
    { 0,  3,  5,  8, 12,  16,  22,  33,  0,  -3,  -5,  -8, -12,  -16,  -22,  -33 },
    { 1,  4,  7, 10, 15,  20,  29,  43, -1,  -4,  -7, -10, -15,  -20,  -29,  -43 },
    { 1,  4,  8, 13, 18,  25,  35,  53, -1,  -4,  -8, -13, -18,  -25,  -35,  -53 },
    { 1,  6, 10, 16, 22,  31,  43,  64, -1,  -6, -10, -16, -22,  -31,  -43,  -64 },
    { 2,  7, 12, 19, 27,  37,  51,  76, -2,  -7, -12, -19, -27,  -37,  -51,  -76 },
    { 2,  9, 16, 24, 34,  46,  64,  96, -2,  -9, -16, -24, -34,  -46,  -64,  -96 },
    { 3, 11, 19, 29, 41,  57,  79, 117, -3, -11, -19, -29, -41,  -57,  -79, -117 },
    { 4, 13, 24, 36, 50,  69,  96, 143, -4, -13, -24, -36, -50,  -69,  -96, -143 },
    { 4, 16, 29, 44, 62,  85, 118, 175, -4, -16, -29, -44, -62,  -85, -118, -175 },
    { 6, 20, 36, 54, 76, 104, 144, 214, -6, -20, -36, -54, -76, -104, -144, -214 },
};
static const int upd_state_table[16] = { -1, -1, 0, 0, 1, 2, 2, 3, -1, -1, 0, 0, 1, 2, 2, 3 };

typedef struct {
    const uint8_t *rom;
    uint32_t pos;
    int fifo_in, reset, start, drq;
    int state, clocks_left, nibbles_left, repeat_count;
    int post_drq_state, post_drq_clocks;
    int req_sample, last_sample, block_header, sample_rate, first_valid_header;
    uint32_t offset, repeat_offset;
    int adpcm_state, adpcm_data, sample;
} upd_t;

static uint8_t upd_rb(const upd_t *u, uint32_t a) { return u->rom[a & (UPD_ROM_SIZE - 1)]; }

static void upd_core_reset(upd_t *u) {
    u->pos = 0; u->state = U_IDLE; u->clocks_left = 0; u->nibbles_left = 0; u->repeat_count = 0;
    u->post_drq_state = U_IDLE; u->post_drq_clocks = 0; u->req_sample = 0; u->last_sample = 0;
    u->block_header = 0; u->sample_rate = 0; u->first_valid_header = 0; u->offset = 0; u->repeat_offset = 0;
    u->adpcm_state = 0; u->adpcm_data = 0; u->sample = 0;
}

static void upd_init(upd_t *u, const uint8_t *rom) {
    memset(u, 0, sizeof(*u));
    u->rom = rom;
    u->reset = 1; u->start = 1;
    upd_core_reset(u);
}

static void upd_update_adpcm(upd_t *u, int data) {
    u->sample += upd_step[u->adpcm_state][data];
    u->adpcm_state += upd_state_table[data];
    if (u->adpcm_state < 0) u->adpcm_state = 0;
    else if (u->adpcm_state > 15) u->adpcm_state = 15;
}

static void upd_advance(upd_t *u) {
    switch (u->state) {
    case U_IDLE: u->clocks_left = 4; break;
    case U_DROP_DRQ:
        u->drq = 0; u->clocks_left = u->post_drq_clocks; u->state = u->post_drq_state; break;
    case U_START:
        u->req_sample = u->fifo_in;
        u->clocks_left = 70; u->state = U_FIRST_REQ; break;
    case U_FIRST_REQ:
        u->drq = 1; u->clocks_left = 44; u->state = U_LAST_SAMPLE; break;
    case U_LAST_SAMPLE:
        u->last_sample = upd_rb(u, 0);
        u->drq = 1; u->clocks_left = 28;
        u->state = (u->req_sample > u->last_sample) ? U_IDLE : U_DUMMY1; break;
    case U_DUMMY1:
        u->drq = 1; u->clocks_left = 32; u->state = U_ADDR_MSB; break;
    case U_ADDR_MSB:
        u->offset = (uint32_t)upd_rb(u, (uint32_t)u->req_sample * 2 + 5) << 9;
        u->drq = 1; u->clocks_left = 44; u->state = U_ADDR_LSB; break;
    case U_ADDR_LSB:
        u->offset |= (uint32_t)upd_rb(u, (uint32_t)u->req_sample * 2 + 6) << 1;
        u->drq = 1; u->clocks_left = 36; u->state = U_DUMMY2; break;
    case U_DUMMY2:
        u->offset++; u->first_valid_header = 0;
        u->drq = 1; u->clocks_left = 36; u->state = U_BLOCK_HEADER; break;
    case U_BLOCK_HEADER:
        if (u->repeat_count) { u->repeat_count--; u->offset = u->repeat_offset; }
        u->block_header = upd_rb(u, u->offset++);
        u->drq = 1;
        switch (u->block_header & 0xc0) {
        case 0x00:
            u->clocks_left = 1024 * ((u->block_header & 0x3f) + 1);
            u->state = (u->block_header == 0 && u->first_valid_header) ? U_IDLE : U_BLOCK_HEADER;
            u->sample = 0; u->adpcm_state = 0; break;
        case 0x40:
            u->sample_rate = (u->block_header & 0x3f) + 1;
            u->nibbles_left = 256; u->clocks_left = 36; u->state = U_NIBBLE_MSN; break;
        case 0x80:
            u->sample_rate = (u->block_header & 0x3f) + 1;
            u->clocks_left = 36; u->state = U_NIBBLE_COUNT; break;
        default:
            u->repeat_count = (u->block_header & 7) + 1;
            u->repeat_offset = u->offset;
            u->clocks_left = 36; u->state = U_BLOCK_HEADER; break;
        }
        if (u->block_header != 0) u->first_valid_header = 1;
        break;
    case U_NIBBLE_COUNT:
        u->nibbles_left = upd_rb(u, u->offset++) + 1;
        u->drq = 1; u->clocks_left = 36; u->state = U_NIBBLE_MSN; break;
    case U_NIBBLE_MSN:
        u->adpcm_data = upd_rb(u, u->offset++);
        upd_update_adpcm(u, u->adpcm_data >> 4);
        u->drq = 1;
        u->clocks_left = u->sample_rate * 4;
        if (--u->nibbles_left == 0) u->state = U_BLOCK_HEADER; else u->state = U_NIBBLE_LSN;
        break;
    case U_NIBBLE_LSN:
        upd_update_adpcm(u, u->adpcm_data & 15);
        u->clocks_left = u->sample_rate * 4;
        if (--u->nibbles_left == 0) u->state = U_BLOCK_HEADER; else u->state = U_NIBBLE_MSN;
        break;
    }
    if (u->drq) {
        u->post_drq_state = u->state;
        u->post_drq_clocks = u->clocks_left - 21;
        u->state = U_DROP_DRQ;
        u->clocks_left = 21;
    }
}

static void upd_reset_w(upd_t *u, int state) {
    int old = u->reset;
    u->reset = state != 0;
    if (old && !u->reset) { upd_core_reset(u); u->drq = 0; }
}
static void upd_start_w(upd_t *u, int state) {
    int old = u->start;
    u->start = state != 0;
    if (u->state == U_IDLE && old && !u->start && u->reset) u->state = U_START;
}
static void upd_port_w(upd_t *u, uint8_t d) { u->fifo_in = d; }
static int upd_busy_r(const upd_t *u) { return u->state == U_IDLE; }

/* one sample at clock/4 */
static int upd_sample_out(upd_t *u) {
    int out = 0;
    if (u->state != U_IDLE) {
        out = u->sample;
        uint32_t pos = u->pos + 4 * FRAC_ONE;
        int32_t clocks_left = u->clocks_left;
        while (pos >= FRAC_ONE) {
            int c = (int)(pos >> FRAC_BITS);
            if (c > clocks_left) c = clocks_left;
            pos -= (uint32_t)c * FRAC_ONE;
            clocks_left -= c;
            if (clocks_left == 0) {
                upd_advance(u);
                if (u->state == U_IDLE) break;
                clocks_left = u->clocks_left;
            }
        }
        u->clocks_left = clocks_left;
        u->pos = pos;
    }
    return out;
}

/* ---------------- board ---------------- */
struct tmnt {
    tmnt_machine machine;
    int set_idx;
    uint8_t *main_rom, *audio_rom, *tile_rom, *spr_rom, *proms, *pcm_rom, *upd_rom, *title_rom;
    uint8_t *tile_dec; /* 4bpp unpacked, 64 bytes per tile */
    uint8_t *spr_dec;  /* 4bpp unpacked, 256 bytes per 16x16 sprite */
    int16_t *title_pcm; /* decoded title music, 0x40000 samples */

    uint8_t ram[0x4000];
    uint8_t pal_ram[0x1000];
    uint32_t pal_rgb[1024];

    uint8_t k109_ram[0x6000];
    uint8_t k109_charrombank[4];
    uint8_t k109_scrollctrl, k109_addrmap, k109_romsubbank;
    uint8_t k109_tileflip_enable, k109_flipscreen, k109_rmrd;

    uint8_t spr_ram[0x400];
    uint8_t k937[8];
    int spr_flip, spr_readroms, spr_shadow_cfg;
    uint8_t spr_bank[3];
    int priorityflag;

    uint8_t soundlatch;
    uint8_t sres;
    int irq5_mask, last_snd;
    int z80_irq;

    tmnt_controls ctrl;
    z80_t z80;
    z80_bus zbus;
    uint8_t zram[0x800];
    ym2151_t ym;
    k007232_t k232;
    upd_t upd;
    int title_playing;
    double title_pos;

    uint32_t pixels[TMNT_W * TMNT_H];
    unsigned long frames;
    double z80_credit;

    int audio_rate;
    int16_t audio_ring[AUDIO_RING_CAP];
    int audio_r, audio_w, audio_count;
    double ym_acc, k232_acc, upd_acc, out_acc;
    int k232_l, k232_r, upd_out;
    float comp_buf[AUDIO_COMP_CAP];
    int comp_count, comp_hold;
    double comp_scale;
    char load_log[512];
};

static tmnt_t *g_cur;

static inline uint8_t pal5bit(uint16_t v) { return (uint8_t)((v << 3) | (v >> 2)); }

static void update_palette_entry(tmnt_t *b, int idx) {
    uint16_t raw = (uint16_t)(((uint16_t)b->pal_ram[idx * 2] << 8) | b->pal_ram[idx * 2 + 1]);
    uint8_t r = pal5bit(raw & 0x1fu);
    uint8_t g = pal5bit((raw >> 5) & 0x1fu);
    uint8_t bl = pal5bit((raw >> 10) & 0x1fu);
    b->pal_rgb[idx] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

/* ---- ROM decode (init_tmnt) ---- */
static uint32_t bitswap32_chunky(uint32_t d) {
    static const int order[32] = {31,27,23,19,15,11,7,3,30,26,22,18,14,10,6,2,29,25,21,17,13,9,5,1,28,24,20,16,12,8,4,0};
    uint32_t o = 0;
    for (int i = 0; i < 32; i++) o |= ((d >> order[i]) & 1u) << (31 - i);
    return o;
}
static uint32_t rd32le_mem(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void wr32le_mem(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static void chunky_to_planar(uint8_t *rom, uint32_t bytes) {
    for (uint32_t i = 0; i < bytes; i += 4) wr32le_mem(rom + i, bitswap32_chunky(rd32le_mem(rom + i)));
}

static void decode_graphics(tmnt_t *b) {
    static const uint8_t pick[10][8] = {
        { 3, 3, 3, 3, 3, 3, 3, 3 },
        { 0, 0, 5, 5, 5, 5, 5, 5 },
        { 1, 1, 0, 0, 0, 7, 7, 7 },
        { 2, 2, 1, 1, 1, 0, 0, 9 },
        { 4, 4, 2, 2, 2, 1, 1, 0 },
        { 5, 6, 4, 4, 4, 2, 2, 1 },
        { 6, 5, 6, 6, 6, 4, 4, 2 },
        { 7, 7, 7, 7, 8, 6, 6, 4 },
        { 8, 8, 8, 8, 7, 8, 8, 6 },
        { 9, 9, 9, 9, 9, 9, 9, 8 }
    };
    chunky_to_planar(b->tile_rom, TILE_ROM_SIZE);
    chunky_to_planar(b->spr_rom, SPR_ROM_SIZE);
    uint32_t len = SPR_ROM_SIZE / 4;
    uint32_t *tmp = (uint32_t *)malloc(SPR_ROM_SIZE);
    if (!tmp) return;
    for (uint32_t A = 0; A < len; A++) tmp[A] = rd32le_mem(b->spr_rom + A * 4);
    for (uint32_t A = 0; A < len; A++) {
        int entry = b->proms[(A & 0x7f800u) >> 11] & 7;
        uint32_t B = A & 0x7fc00u;
        for (int i = 0; i < 10; i++) B |= ((A >> pick[i][entry]) & 1u) << i;
        wr32le_mem(b->spr_rom + A * 4, tmp[B]);
    }
    free(tmp);

    /* tiles: 8x8 4bpp, planes {24,16,8,0} */
    for (uint32_t t = 0; t < TILE_ROM_SIZE / 32u; t++) {
        const uint8_t *src = b->tile_rom + t * 32u;
        uint8_t *dst = b->tile_dec + t * 64u;
        for (int y = 0; y < 8; y++) {
            for (int x = 0; x < 8; x++) {
                int sh = 7 - x;
                dst[y * 8 + x] = (uint8_t)((((src[y*4+3] >> sh) & 1) << 3) | (((src[y*4+2] >> sh) & 1) << 2) |
                                           (((src[y*4+1] >> sh) & 1) << 1) | (((src[y*4+0] >> sh) & 1)));
            }
        }
    }
    /* sprites: reverse plane order {24,16,8,0} (K051960_PLANEORDER_MIA) */
    for (uint32_t s = 0; s < SPR_ROM_SIZE / 128u; s++) {
        const uint8_t *src = b->spr_rom + s * 128u;
        uint8_t *dst = b->spr_dec + s * 256u;
        for (int y = 0; y < 16; y++) {
            int ry = (y < 8) ? y : (y - 8) + 16;
            for (int x = 0; x < 16; x++) {
                int bit = (x < 8) ? (7 - x) : (7 - (x - 8));
                int half = (x < 8) ? 0 : 32;
                int q0 = (src[ry * 4 + half + 0] >> bit) & 1; /* plane bit offset 0  -> pen bit 0 */
                int q1 = (src[ry * 4 + half + 1] >> bit) & 1; /* plane bit offset 8  -> pen bit 1 */
                int q2 = (src[ry * 4 + half + 2] >> bit) & 1; /* plane bit offset 16 -> pen bit 2 */
                int q3 = (src[ry * 4 + half + 3] >> bit) & 1; /* plane bit offset 24 -> pen bit 3 */
                dst[y * 16 + x] = (uint8_t)((q3 << 3) | (q2 << 2) | (q1 << 1) | q0);
            }
        }
    }
    /* title music: Yamaha FP samples */
    for (int i = 0; i < 0x40000; i++) {
        int val = b->title_rom[2 * i] + b->title_rom[2 * i + 1] * 256;
        int v = (val >> 3) ^ 0x1e00;
        b->title_pcm[i] = (int16_t)((int16_t)(v << 6) >> ((v >> 10) & 7));
    }
}

/* ---- K052109 ---- */
static uint8_t k109_read(tmnt_t *b, uint16_t offset) {
    offset &= 0x3fffu;
    if (!b->k109_rmrd) return b->k109_ram[offset];
    int code = (offset & 0x1fff) >> 5;
    int color = b->k109_romsubbank;
    int bank = b->k109_charrombank[(color & 0x0c) >> 2] >> 2;
    code |= ((color & 0x03) << 8) | ((color & 0x10) << 6) | ((color & 0x0c) << 9) | (bank << 13);
    uint32_t addr = ((uint32_t)code << 5) + (offset & 0x1fu);
    return b->tile_rom[addr & (TILE_ROM_SIZE - 1)];
}

static void k109_write(tmnt_t *b, uint16_t offset, uint8_t data) {
    offset &= 0x3fffu;
    b->k109_ram[offset] = data;
    if ((offset & 0x1fffu) < 0x1800u) return;
    if (offset == 0x1c00) b->k109_addrmap = data;
    else if (offset == 0x1c80) b->k109_scrollctrl = data;
    else if (offset == 0x1d80) { b->k109_charrombank[0] = data & 0x0f; b->k109_charrombank[1] = (data >> 4) & 0x0f; }
    else if (offset == 0x1e00 || offset == 0x3e00) b->k109_romsubbank = data;
    else if (offset == 0x1e80) { b->k109_flipscreen = data & 1u; b->k109_tileflip_enable = (data & 0x06u) >> 1; }
    else if (offset == 0x1f00) { b->k109_charrombank[2] = data & 0x0f; b->k109_charrombank[3] = (data >> 4) & 0x0f; }
}

/* word access with A12 not connected */
static uint16_t k109_word_r(tmnt_t *b, uint32_t a) {
    uint32_t off = (a - 0x100000u) >> 1;
    off = ((off & 0x3000u) >> 1) | (off & 0x07ffu);
    return (uint16_t)((k109_read(b, (uint16_t)off) << 8) | k109_read(b, (uint16_t)(off + 0x2000u)));
}
static void k109_word_w(tmnt_t *b, uint32_t a, uint16_t v, uint32_t mask) {
    uint32_t off = (a - 0x100000u) >> 1;
    off = ((off & 0x3000u) >> 1) | (off & 0x07ffu);
    if (mask & 0xff00u) k109_write(b, (uint16_t)off, (uint8_t)(v >> 8));
    if (mask & 0x00ffu) k109_write(b, (uint16_t)(off + 0x2000u), (uint8_t)v);
}

/* ---- K051960 / K051937 ---- */
static int spr_romoffset;

static uint8_t k960_fetch(tmnt_t *b, int byte) {
    int addr = spr_romoffset + (b->spr_bank[0] << 8) + ((b->spr_bank[1] & 0x03) << 16);
    int code = (addr & 0x3ffe0) >> 5;
    int off1 = addr & 0x1f;
    int color = ((b->spr_bank[1] & 0xfc) >> 2) + ((b->spr_bank[2] & 0x03) << 6);
    code |= (color & 0x10) << 9;
    addr = (code << 7) | (off1 << 2) | byte;
    return b->spr_rom[(uint32_t)addr & (SPR_ROM_SIZE - 1)];
}

static uint8_t k960_r(tmnt_t *b, int offset) {
    offset &= 0x3ff;
    if (b->spr_readroms) {
        spr_romoffset = (offset & 0x3fc) >> 2;
        return k960_fetch(b, offset & 3);
    }
    return b->spr_ram[offset];
}
static void k960_w(tmnt_t *b, int offset, uint8_t data) { b->spr_ram[offset & 0x3ff] = data; }

static uint8_t k937_r(tmnt_t *b, int offset, int vblank) {
    offset &= 7;
    if (b->spr_readroms && offset >= 4 && offset < 8) return k960_fetch(b, offset & 3);
    if (offset == 0) return (uint8_t)vblank;
    return 0;
}
static void k937_w(tmnt_t *b, int offset, uint8_t data) {
    offset &= 7;
    b->k937[offset] = data;
    if (offset == 0) {
        b->spr_flip = (data >> 3) & 1;
        b->spr_readroms = (data >> 5) & 1;
    } else if (offset == 1) {
        b->spr_shadow_cfg = data & 0x07;
    } else if (offset >= 2 && offset < 5) {
        b->spr_bank[offset - 2] = data;
    }
}

/* ---- inputs ---- */
static int is_2p(const tmnt_t *b) { return !tmnt_sets[b->set_idx].is_4p; }

static uint8_t player_port(const tmnt_t *b, int p) {
    const tmnt_controls *c = &b->ctrl;
    uint8_t v = 0xff;
    if (is_2p(b) && p >= 2) return 0xff;
    if (c->left[p])  v &= (uint8_t)~0x01;
    if (c->right[p]) v &= (uint8_t)~0x02;
    if (c->up[p])    v &= (uint8_t)~0x04;
    if (c->down[p])  v &= (uint8_t)~0x08;
    if (c->btn[p][0]) v &= (uint8_t)~0x10;
    if (c->btn[p][1]) v &= (uint8_t)~0x20;
    /* Start is bit 0x80 of the player port. MAME marks it IPT_UNKNOWN on the
       4-player sets, but after a coin those sets show PRESS START, and this
       bit is what leaves that screen. */
    if (p < 4 && c->start[p]) v &= (uint8_t)~0x80;
    return v;
}

static uint8_t coin_port(const tmnt_t *b) {
    const tmnt_controls *c = &b->ctrl;
    uint8_t v = 0xff;
    if (c->coin[0]) v &= (uint8_t)~0x01;
    if (c->coin[1]) v &= (uint8_t)~0x02;
    if (!is_2p(b)) {
        if (c->coin[2]) v &= (uint8_t)~0x04;
        if (c->coin[3]) v &= (uint8_t)~0x08;
    }
    if (c->service) v &= (uint8_t)~0x10;
    return v;
}

/* DSW defaults (active low): coinage 1C_1C, lives 2, difficulty normal, demo sounds on */
static uint8_t dsw_port(const tmnt_t *b, int n) {
    if (n == 1) return 0xff;
    if (n == 2) return 0x5e;
    uint8_t v = 0xff;
    if (b->ctrl.test) v &= (uint8_t)~0x04;
    return v;
}

static int g_vblank;

/* ---- 68000 bus ---- */
static uint16_t bus_read(void *ctx, uint32_t a) {
    tmnt_t *b = (tmnt_t *)ctx;
    a &= 0xfffffe;
    if (a < 0x060000) return (uint16_t)((b->main_rom[a] << 8) | b->main_rom[a + 1]);
    if (a >= 0x060000 && a < 0x064000) { uint32_t o = a - 0x060000; return (uint16_t)((b->ram[o] << 8) | b->ram[o + 1]); }
    if (a >= 0x080000 && a < 0x081000) {
        /* palette, low byte only: byte index = (a - base) >> 1 */
        uint32_t i = (a - 0x080000) >> 1;
        return (uint16_t)(0xff00 | b->pal_ram[i]);
    }
    if (a >= 0x0a0000 && a < 0x0a0020) {
        switch (a & 0x1e) {
        case 0x00: return (uint16_t)(0xff00 | coin_port(b));
        case 0x02: return (uint16_t)(0xff00 | player_port(b, 0));
        case 0x04: return (uint16_t)(0xff00 | player_port(b, 1));
        case 0x06: return (uint16_t)(0xff00 | player_port(b, 2));
        case 0x10: return (uint16_t)(0xff00 | dsw_port(b, 1));
        case 0x12: return (uint16_t)(0xff00 | dsw_port(b, 2));
        case 0x14: return (uint16_t)(0xff00 | player_port(b, 3));
        case 0x18: return (uint16_t)(0xff00 | dsw_port(b, 3));
        default: return 0xffff;
        }
    }
    if (a >= 0x100000 && a < 0x108000) return k109_word_r(b, a);
    if (a >= 0x140000 && a < 0x140008) {
        int o = (int)((a - 0x140000) >> 1) * 2;
        return (uint16_t)((k937_r(b, o, g_vblank) << 8) | k937_r(b, o + 1, g_vblank));
    }
    if (a >= 0x140400 && a < 0x140800) {
        int o = (int)(a - 0x140400);
        return (uint16_t)((k960_r(b, o) << 8) | k960_r(b, o + 1));
    }
    return 0xffff;
}
static uint16_t bus_fetch(void *ctx, uint32_t a) { return bus_read(ctx, a); }

static void byte_write(tmnt_t *b, uint32_t a, uint8_t v);

static void bus_write(void *ctx, uint32_t a, uint16_t v, uint32_t mask) {
    tmnt_t *b = (tmnt_t *)ctx;
    a &= 0xfffffe;
    if (a >= 0x060000 && a < 0x064000) {
        uint32_t o = a - 0x060000;
        if (mask & 0xff00) b->ram[o] = (uint8_t)(v >> 8);
        if (mask & 0x00ff) b->ram[o + 1] = (uint8_t)v;
        return;
    }
    if (a >= 0x080000 && a < 0x081000) {
        if (mask & 0x00ff) {
            uint32_t i = (a - 0x080000) >> 1;
            b->pal_ram[i] = (uint8_t)v;
            update_palette_entry(b, (int)(i >> 1));
        }
        return;
    }
    if (a >= 0x100000 && a < 0x108000) { k109_word_w(b, a, v, mask); return; }
    if (mask & 0xff00) byte_write(b, a, (uint8_t)(v >> 8));
    if (mask & 0x00ff) byte_write(b, a + 1, (uint8_t)v);
}

static void byte_write(tmnt_t *b, uint32_t a, uint8_t v) {
    if (a >= 0x0a0000 && a < 0x0a0002) {
        /* either byte lane carries the control bits */
        if (b->last_snd == 0x08 && (v & 0x08) == 0) b->z80_irq = 1;
        b->last_snd = v & 0x08;
        b->irq5_mask = (v & 0x20) ? 1 : 0;
        if (!b->irq5_mask) m68k_set_irq(0);
        b->k109_rmrd = (v & 0x80) ? 1 : 0;
        return;
    }
    if (a == 0x0a0009) { b->soundlatch = v; return; }
    if (a >= 0x0c0000 && a < 0x0c0002) {
        if (!(a & 1)) b->priorityflag = (v & 0x0c) >> 2;
        return;
    }
    if (a >= 0x140000 && a < 0x140008) { k937_w(b, (int)(a - 0x140000), v); return; }
    if (a >= 0x140400 && a < 0x140800) { k960_w(b, (int)(a - 0x140400), v); return; }
}

static const m68k_bus_ops g_bus = { bus_read, bus_fetch, bus_write };
static void select_board(tmnt_t *b) { g_cur = b; m68k_bus_set(&g_bus, b); }

/* ---- Z80 sound CPU ---- */
static uint8_t z_read(void *ctx, uint16_t a) {
    tmnt_t *b = (tmnt_t *)ctx;
    if (a < 0x8000) return b->audio_rom[a];
    if (a >= 0x8000 && a < 0x8800) return b->zram[a - 0x8000];
    if (a == 0x9000) return b->sres;
    if (a == 0xa000) return b->soundlatch;
    if (a >= 0xb000 && a <= 0xb00d) return k232_read(&b->k232, a - 0xb000);
    if (a == 0xc000 || a == 0xc001) return ym2151_read(&b->ym);
    if (a == 0xf000) return (uint8_t)upd_busy_r(&b->upd);
    return 0xff;
}
static void z_write(void *ctx, uint16_t a, uint8_t v) {
    tmnt_t *b = (tmnt_t *)ctx;
    if (a >= 0x8000 && a < 0x8800) { b->zram[a - 0x8000] = v; return; }
    if (a == 0x9000) {
        upd_reset_w(&b->upd, (v >> 1) & 1);
        if (v & 0x04) { if (!b->title_playing) { b->title_playing = 1; b->title_pos = 0; } }
        else b->title_playing = 0;
        b->sres = v;
        return;
    }
    if (a >= 0xb000 && a <= 0xb00d) {
        k232_write(&b->k232, a - 0xb000, v);
        if ((a - 0xb000) == 12) {
            b->k232.ch[0].vol[0] = (v >> 4) * 0x11; b->k232.ch[0].vol[1] = 0;
            b->k232.ch[1].vol[0] = 0; b->k232.ch[1].vol[1] = (v & 0x0f) * 0x11;
        }
        return;
    }
    if (a == 0xc000 || a == 0xc001) { ym2151_write(&b->ym, a & 1, v); return; }
    if (a == 0xd000) { upd_port_w(&b->upd, v); return; }
    if (a == 0xe000) { upd_start_w(&b->upd, !((v >> 0) & 1)); return; }
}
static uint8_t z_in(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void z_out(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

static void push_audio_sample(tmnt_t *b, int16_t l, int16_t r) {
    if (b->audio_count + 2 > AUDIO_RING_CAP) {
        b->audio_r = (b->audio_r + 2) & (AUDIO_RING_CAP - 1);
        b->audio_count -= 2;
    }
    b->audio_ring[b->audio_w] = l;
    b->audio_w = (b->audio_w + 1) & (AUDIO_RING_CAP - 1);
    b->audio_ring[b->audio_w] = r;
    b->audio_w = (b->audio_w + 1) & (AUDIO_RING_CAP - 1);
    b->audio_count += 2;
}

static int clip16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

/* MAME 0.276 enables its output compressor by default. Keep the board's
   channel gains, and reduce only passages that exceed full scale. */
static void flush_compressed_audio(tmnt_t *b) {
    double peak = 0.0;
    for (int i = 0; i < b->comp_count; i++) {
        double v = b->comp_buf[i];
        if (v < 0) v = -v;
        if (v > peak) peak = v;
    }
    peak /= 32768.0;
    double cur = b->comp_scale;
    if (peak * b->comp_scale > 1.0) {
        b->comp_scale = 1.0 / peak;
        b->comp_hold = 10; /* 200 ms */
    } else if (b->comp_hold != 0) {
        b->comp_hold--;
    } else if (b->comp_scale < 1.0 && peak * 1.01 * b->comp_scale < 1.0) {
        b->comp_scale *= 1.01;
        if (b->comp_scale > 1.0) b->comp_scale = 1.0;
    }
    double prev = 0.0;
    for (int i = 0; i < b->comp_count; i++) {
        double v = b->comp_buf[i];
        if (i > 0 && cur != b->comp_scale) {
            double next = cur < b->comp_scale ? cur + 0.01 : cur - 0.01;
            if ((cur < b->comp_scale && next > b->comp_scale) ||
                (cur > b->comp_scale && next < b->comp_scale)) next = b->comp_scale;
            if ((v * cur < prev && v * next < prev) ||
                (v * cur > prev && v * next > prev)) cur = next;
        }
        double out = v * cur;
        /* Avoid clipping during the short transition to a lower gain. */
        if (out > 32700.0) { cur = 32700.0 / v; out = 32700.0; }
        else if (out < -32700.0) { cur = -32700.0 / v; out = -32700.0; }
        prev = out;
        int m = clip16((int)out);
        push_audio_sample(b, (int16_t)m, (int16_t)m);
    }
    b->comp_count = 0;
}

static void run_sound(tmnt_t *b, double z80_cycles) {
    b->z80_credit += z80_cycles;
    const double ym_rate = Z80_HZ / 64.0;
    const double out_rate = b->audio_rate > 0 ? (double)b->audio_rate : 48000.0;
    while (b->z80_credit >= 1.0) {
        int prev = b->z80.iff1;
        int t = z80_step(&b->z80);
        if (t <= 0) t = 4;
        if (prev && !b->z80.iff1 && b->z80.irq) b->z80.irq = 0;
        if (b->z80_irq && !b->z80.irq) { b->z80.irq = 1; b->z80_irq = 0; }
        b->z80_credit -= t;
        b->ym_acc += t;
        while (b->ym_acc >= 64.0) {
            int yl, yr;
            b->ym_acc -= 64.0;
            ym2151_step(&b->ym, &yl, &yr);
            /* K007232 at clock/128 = half YM rate */
            b->k232_acc += 0.5;
            if (b->k232_acc >= 1.0) { b->k232_acc -= 1.0; k232_sample(&b->k232, b->pcm_rom, &b->k232_l, &b->k232_r); }
            /* uPD7759 at 640kHz/4 = 160000 Hz */
            b->upd_acc += 160000.0 / ym_rate;
            while (b->upd_acc >= 1.0) { b->upd_acc -= 1.0; b->upd_out = upd_sample_out(&b->upd); }
            int title = 0;
            if (b->title_playing) {
                int idx = (int)b->title_pos;
                if (idx >= 0x40000) { b->title_playing = 0; }
                else title = b->title_pcm[idx];
                b->title_pos += 20000.0 / ym_rate;
            }
            int pcm = b->k232_l + b->k232_r;
            double mix = (yl + yr) + pcm * 0.33 + b->upd_out * (128.0) * 0.60 + title * 0.5;
            int block = (int)(out_rate / 50.0);
            if (block < 1) block = 1;
            if (block > AUDIO_COMP_CAP) block = AUDIO_COMP_CAP;
            b->out_acc += out_rate / ym_rate;
            while (b->out_acc >= 1.0) {
                b->out_acc -= 1.0;
                b->comp_buf[b->comp_count++] = (float)mix;
                if (b->comp_count >= block) flush_compressed_audio(b);
            }
        }
    }
}

/* ---- rendering ---- */
#define VIS_X 96
#define VIS_Y 16

static void draw_layer(tmnt_t *b, int layer, int opaque) {
    const uint8_t *cram = &b->k109_ram[layer * 0x800];
    const uint8_t *vram1 = &b->k109_ram[0x2000 + layer * 0x800];
    const uint8_t *vram2 = &b->k109_ram[0x4000 + layer * 0x800];
    int dx = (layer == 0) ? 0 : 6;
    int dy = 0;
    int flip = b->k109_flipscreen;
    int scroll_x_rows[256];
    int scroll_y_cols[64];
    int mode_row = 0, mode_col = 0;
    int base_sx = 0, base_sy = 0;
    memset(scroll_x_rows, 0, sizeof scroll_x_rows);
    memset(scroll_y_cols, 0, sizeof scroll_y_cols);
    if (layer == 1 || layer == 2) {
        uint8_t sc = b->k109_scrollctrl;
        int ybase = layer == 1 ? 0x1800 : 0x3800;
        int xbase = layer == 1 ? 0x1a00 : 0x3a00;
        const uint8_t *sram = &b->k109_ram[xbase];
        int rowmask = layer == 1 ? 0x03 : 0x18;
        int row32 = layer == 1 ? 0x02 : 0x10;
        int row256 = layer == 1 ? 0x03 : 0x18;
        int colbit = layer == 1 ? 0x04 : 0x20;
        if ((sc & rowmask) == row32) {
            mode_row = 1;
            base_sy = b->k109_ram[ybase + 0x0c];
            for (int rr = 0; rr < 32; rr++)
                scroll_x_rows[(rr + base_sy / 8) & 31] = sram[16 * rr] + 256 * sram[16 * rr + 1];
        } else if ((sc & rowmask) == row256) {
            mode_row = 2;
            base_sy = b->k109_ram[ybase + 0x0c];
            for (int rr = 0; rr < 256; rr++)
                scroll_x_rows[(rr + base_sy) & 255] = sram[2 * rr] + 256 * sram[2 * rr + 1];
        } else if (sc & colbit) {
            mode_col = 1;
            base_sx = sram[0] + 256 * sram[1];
            for (int c = 0; c < 64; c++)
                scroll_y_cols[(c + base_sx / 8) & 63] = b->k109_ram[ybase + c];
        } else {
            base_sx = sram[0] + 256 * sram[1];
            base_sy = b->k109_ram[ybase + 0x0c];
        }
    }
    int colorbase = layer == 0 ? 0 : layer == 1 ? 32 : 40;
    int addrmap6 = (b->k109_addrmap & 0x40) != 0;
    int flipy_en = (b->k109_tileflip_enable & 2) != 0;

    for (int py = 0; py < TMNT_H; py++) {
        int scr_y = (flip ? (TMNT_H - 1 - py) : py) + VIS_Y;
        uint32_t *dst = &b->pixels[py * TMNT_W];
        int sy_base = (scr_y + base_sy - dy) & 255;
        int sx_row = base_sx;
        if (mode_row == 1) sx_row = scroll_x_rows[(sy_base >> 3) & 31];
        else if (mode_row == 2) sx_row = scroll_x_rows[sy_base & 255];
        for (int px = 0; px < TMNT_W; px++) {
            int scr_x = (flip ? (TMNT_W - 1 - px) : px) + VIS_X;
            int mx = (scr_x + sx_row - dx) & 511;
            int my = sy_base;
            if (mode_col) my = (scr_y + scroll_y_cols[(mx >> 3) & 63] - dy) & 255;
            int ti = ((my >> 3) << 6) | (mx >> 3);
            int code = vram1[ti] + 256 * vram2[ti];
            int color = cram[ti];
            int bank = b->k109_charrombank[(color & 0x0c) >> 2];
            if (!addrmap6) color = (color & 0xf3) | ((bank & 0x03) << 2);
            bank >>= 2;
            int fy = (flipy_en && (color & 0x02)) ? 1 : 0;
            code |= ((color & 0x03) << 8) | ((color & 0x10) << 6) | ((color & 0x0c) << 9) | (bank << 13);
            int col = colorbase + ((color & 0xe0) >> 5);
            int tx = mx & 7;
            int ty = fy ? 7 - (my & 7) : (my & 7);
            uint8_t pen = b->tile_dec[((uint32_t)(code & 0x7fff) << 6) | (uint32_t)(ty * 8 + tx)];
            if (pen || opaque) dst[px] = b->pal_rgb[((col << 4) + pen) & 1023];
        }
    }
}

static void draw_sprites(tmnt_t *b) {
    static const int xoffset[8] = { 0, 1, 4, 5, 16, 17, 20, 21 };
    static const int yoffset[8] = { 0, 2, 8, 10, 32, 34, 40, 42 };
    static const int width[8] =  { 1, 2, 1, 2, 4, 2, 4, 8 };
    static const int height[8] = { 1, 1, 2, 2, 2, 4, 4, 8 };
    int sorted[128];
    for (int i = 0; i < 128; i++) sorted[i] = -1;
    for (int offs = 0; offs < 0x400; offs += 8)
        if (b->spr_ram[offs] & 0x80) sorted[b->spr_ram[offs] & 0x7f] = offs;

    for (int pc = 0; pc < 128; pc++) {
        int offs = sorted[pc];
        if (offs < 0) continue;
        int code = b->spr_ram[offs + 2] + ((b->spr_ram[offs + 1] & 0x1f) << 8);
        int color = b->spr_ram[offs + 3];
        int shadow = (!(b->spr_shadow_cfg & 4) && ((b->spr_shadow_cfg & 2) || (color & 0x80))) ^ (b->spr_shadow_cfg & 1);
        code |= (color & 0x10) << 9;
        color = 16 + (color & 0x0f);
        int size = (b->spr_ram[offs + 1] & 0xe0) >> 5;
        int w = width[size], h = height[size];
        if (w >= 2) code &= ~0x01;
        if (h >= 2) code &= ~0x02;
        if (w >= 4) code &= ~0x04;
        if (h >= 4) code &= ~0x08;
        if (w >= 8) code &= ~0x10;
        if (h >= 8) code &= ~0x20;
        int ox = (256 * b->spr_ram[offs + 6] + b->spr_ram[offs + 7]) & 0x1ff;
        int oy = 256 - ((256 * b->spr_ram[offs + 4] + b->spr_ram[offs + 5]) & 0x1ff);
        int flipx = b->spr_ram[offs + 6] & 0x02;
        int flipy = b->spr_ram[offs + 4] & 0x02;
        int zoomx = (b->spr_ram[offs + 6] & 0xfc) >> 2;
        int zoomy = (b->spr_ram[offs + 4] & 0xfc) >> 2;
        zoomx = 0x10000 / 128 * (128 - zoomx);
        zoomy = 0x10000 / 128 * (128 - zoomy);
        if (b->spr_flip) {
            ox = 512 - (zoomx * w >> 12) - ox;
            oy = 256 - (zoomy * h >> 12) - oy;
            flipx = !flipx;
            flipy = !flipy;
        }
        for (int y = 0; y < h; y++) {
            int sy = oy + ((zoomy * y + (1 << 11)) >> 12);
            int zh = (oy + ((zoomy * (y + 1) + (1 << 11)) >> 12)) - sy;
            if (zoomx == 0x10000 && zoomy == 0x10000) { sy = oy + 16 * y; zh = 16; }
            for (int x = 0; x < w; x++) {
                int c = code;
                int sx = ox + ((zoomx * x + (1 << 11)) >> 12);
                int zw = (ox + ((zoomx * (x + 1) + (1 << 11)) >> 12)) - sx;
                if (zoomx == 0x10000 && zoomy == 0x10000) { sx = ox + 16 * x; zw = 16; }
                c += flipx ? xoffset[w - 1 - x] : xoffset[x];
                c += flipy ? yoffset[h - 1 - y] : yoffset[y];
                if (zw <= 0 || zh <= 0) continue;
                sx &= 0x1ff;
                const uint8_t *tile = b->spr_dec + ((uint32_t)(c & 0x3fff) << 8);
                int inc_x = (16 << 16) / zw, inc_y = (16 << 16) / zh;
                if (zw == 16 && zh == 16 && zoomx == 0x10000 && zoomy == 0x10000) { inc_x = 0x10000; inc_y = 0x10000; }
                for (int py = sy - VIS_Y; py < sy - VIS_Y + zh; py++) {
                    if (py < 0 || py >= TMNT_H) continue;
                    int ty = ((py - (sy - VIS_Y)) * inc_y) >> 16;
                    if (ty > 15) ty = 15;
                    if (flipy) ty = 15 - ty;
                    for (int px = sx - VIS_X; px < sx - VIS_X + zw; px++) {
                        int tx = ((px - (sx - VIS_X)) * inc_x) >> 16;
                        if (tx > 15) tx = 15;
                        if (flipx) tx = 15 - tx;
                        uint8_t pen = tile[ty * 16 + tx];
                        if (!pen) continue;
                        int wx = px;
                        if (wx < 0 || wx >= TMNT_W) {
                            /* wrap around the 512-wide sprite space */
                            if (wx + 512 >= 0 && wx + 512 < TMNT_W) wx += 512;
                            else if (wx - 512 >= 0 && wx - 512 < TMNT_W) wx -= 512;
                            else continue;
                        }
                        uint32_t *d = &b->pixels[py * TMNT_W + wx];
                        if (shadow && pen == 15) {
                            uint32_t cur = *d;
                            uint32_t rr = (((cur >> 16) & 255) * 3) / 4;
                            uint32_t gg = (((cur >> 8) & 255) * 3) / 4;
                            uint32_t bb = ((cur & 255) * 3) / 4;
                            *d = 0xff000000u | (rr << 16) | (gg << 8) | bb;
                        } else {
                            *d = b->pal_rgb[((color << 4) + pen) & 1023];
                        }
                    }
                }
            }
        }
    }
}

static void render_frame(tmnt_t *b) {
    /* background colour comes from the foreground palette (colour 0, pen 0)?
       layer 2 is drawn opaque, so it supplies the backdrop. */
    draw_layer(b, 2, 1);
    if (b->priorityflag & 1) draw_sprites(b);
    draw_layer(b, 1, 0);
    if (!(b->priorityflag & 1)) draw_sprites(b);
    draw_layer(b, 0, 0);
}

/* ---- frame ---- */
void tmnt_frame(tmnt_t *b) {
    const double m_per_line = M68K_HZ / TMNT_FPS / 256.0;
    const double z_per_line = Z80_HZ / TMNT_FPS / 256.0;
    select_board(b);
    for (int line = 0; line < 256; line++) {
        g_vblank = (line >= 240) ? 1 : 0;
        if (line == 240 && b->irq5_mask) m68k_set_irq(5);
        double debt = m_per_line;
        while (debt > 0) {
            int used = m68k_execute(32);
            debt -= used > 0 ? used : 4;
        }
        run_sound(b, z_per_line);
    }
    render_frame(b);
    b->frames++;
}

/* ---- ZIP reader (same pattern as simpsons.c) ---- */
typedef struct {
    char     name[128];
    uint32_t crc;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint16_t method;
    uint32_t lfh_off;
} s_zip_ent;

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int s_parse_zip(const uint8_t *z, size_t zn, s_zip_ent *ents, int max_ents) {
    if (zn < 22) return 0;
    size_t eocd = zn;
    size_t min_pos = zn > 65557 ? zn - 65557 : 0;
    for (size_t i = zn - 22; ; i--) {
        if (rd32le(z + i) == 0x06054b50u) { eocd = i; break; }
        if (i == min_pos) break;
    }
    if (eocd == zn) return 0;
    uint32_t cd_off = rd32le(z + eocd + 16);
    uint16_t total  = rd16le(z + eocd + 10);
    size_t pos = cd_off;
    int n = 0;
    for (int i = 0; i < total && n < max_ents && pos + 46 <= zn; i++) {
        if (rd32le(z + pos) != 0x02014b50u) break;
        uint16_t method = rd16le(z + pos + 10);
        uint32_t crc    = rd32le(z + pos + 16);
        uint32_t csz    = rd32le(z + pos + 20);
        uint32_t usz    = rd32le(z + pos + 24);
        uint16_t nlen   = rd16le(z + pos + 28);
        uint16_t xlen   = rd16le(z + pos + 30);
        uint16_t clen   = rd16le(z + pos + 32);
        uint32_t lfh    = rd32le(z + pos + 42);
        if (pos + 46 + nlen > zn) break;
        size_t cp = nlen < 127 ? nlen : 127;
        memcpy(ents[n].name, z + pos + 46, cp);
        ents[n].name[cp] = 0;
        ents[n].crc = crc;
        ents[n].comp_size = csz;
        ents[n].uncomp_size = usz;
        ents[n].method = method;
        ents[n].lfh_off = lfh;
        n++;
        pos += 46 + nlen + xlen + clen;
    }
    return n;
}

static int s_extract_zip(const uint8_t *z, size_t zn, const s_zip_ent *e, uint8_t *dst) {
    if (e->lfh_off + 30 > zn || rd32le(z + e->lfh_off) != 0x04034b50u) return -1;
    uint16_t nlen = rd16le(z + e->lfh_off + 26);
    uint16_t xlen = rd16le(z + e->lfh_off + 28);
    size_t data_off = e->lfh_off + 30 + nlen + xlen;
    if (data_off + e->comp_size > zn) return -1;
    if (e->method == 0) {
        if (e->comp_size != e->uncomp_size) return -1;
        memcpy(dst, z + data_off, e->uncomp_size);
        return 0;
    }
    if (e->method == 8) {
        z_stream st;
        memset(&st, 0, sizeof(st));
        st.next_in = (Bytef *)(z + data_off);
        st.avail_in = e->comp_size;
        st.next_out = dst;
        st.avail_out = e->uncomp_size;
        if (inflateInit2(&st, -MAX_WBITS) != Z_OK) return -1;
        int rc = inflate(&st, Z_FINISH);
        inflateEnd(&st);
        return (rc == Z_STREAM_END && st.total_out == e->uncomp_size) ? 0 : -1;
    }
    return -1;
}
static int s_find_rom(const s_zip_ent *ents, int nents, const tmnt_rom_entry_t *r) {
    for (int i = 0; i < nents; i++)
        if (ents[i].crc == r->crc && ents[i].uncomp_size == r->length) return i;
    return -1;
}

int tmnt_set_count(void) { return (int)tmnt_nsets; }
int tmnt_is_machine(int id) { return id >= TMNT_FIRST && id < TMNT_FIRST + (int)tmnt_nsets; }
const char *tmnt_set_name(tmnt_machine m) { return tmnt_is_machine(m) ? tmnt_sets[m - TMNT_FIRST].name : ""; }
const char *tmnt_parent_name(tmnt_machine m) {
    if (!tmnt_is_machine(m)) return "";
    return tmnt_sets[m - TMNT_FIRST].parent ? tmnt_sets[m - TMNT_FIRST].parent : tmnt_sets[m - TMNT_FIRST].name;
}
const char *tmnt_title(tmnt_machine m) { return tmnt_is_machine(m) ? tmnt_sets[m - TMNT_FIRST].desc : ""; }
int tmnt_machine_by_set(const char *set) {
    if (!set) return 0;
    for (size_t i = 0; i < tmnt_nsets; i++)
        if (strcmp(tmnt_sets[i].name, set) == 0) return TMNT_FIRST + (int)i;
    return 0;
}
int tmnt_num_players(tmnt_machine m) { return (tmnt_is_machine(m) && tmnt_sets[m - TMNT_FIRST].is_4p) ? 4 : 2; }

int tmnt_zip_set_ok(tmnt_machine id, const uint8_t *zip, size_t zip_size) {
    if (!tmnt_is_machine(id)) return 0;
    s_zip_ent ents[128];
    int n = s_parse_zip(zip, zip_size, ents, 128);
    const tmnt_set_def_t *s = &tmnt_sets[id - TMNT_FIRST];
    for (size_t i = 0; i < s->nroms; i++)
        if (s_find_rom(ents, n, &s->roms[i]) < 0) return 0;
    return 1;
}

int tmnt_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max) {
    int out = 0;
    for (size_t i = 0; i < tmnt_nsets && out < max; i++) {
        int id = TMNT_FIRST + (int)i;
        if (tmnt_zip_set_ok(id, zip, zip_size)) ids[out++] = id;
    }
    return out;
}

tmnt_t *tmnt_create(tmnt_machine m) {
    if (!tmnt_is_machine(m)) return NULL;
    tmnt_t *b = (tmnt_t *)calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->machine = m;
    b->set_idx = m - TMNT_FIRST;
    b->audio_rate = 48000;
    b->comp_scale = 1.0;
    b->main_rom = calloc(1, MAIN_ROM_SIZE);
    b->audio_rom = calloc(1, AUDIO_ROM_SIZE);
    b->tile_rom = calloc(1, TILE_ROM_SIZE);
    b->spr_rom = calloc(1, SPR_ROM_SIZE);
    b->proms = calloc(1, PROM_SIZE);
    b->pcm_rom = calloc(1, PCM_ROM_SIZE);
    b->upd_rom = calloc(1, UPD_ROM_SIZE);
    b->title_rom = calloc(1, TITLE_ROM_SIZE);
    b->tile_dec = calloc(1, (TILE_ROM_SIZE / 32) * 64);
    b->spr_dec = calloc(1, (SPR_ROM_SIZE / 128) * 256);
    b->title_pcm = calloc(0x40000, sizeof(int16_t));
    if (!b->main_rom || !b->audio_rom || !b->tile_rom || !b->spr_rom || !b->proms || !b->pcm_rom ||
        !b->upd_rom || !b->title_rom || !b->tile_dec || !b->spr_dec || !b->title_pcm) {
        tmnt_destroy(b);
        return NULL;
    }
    b->zbus.read = z_read; b->zbus.write = z_write; b->zbus.in = z_in; b->zbus.out = z_out; b->zbus.ctx = b;
    b->z80.bus = &b->zbus;
    ym2151_init(&b->ym, Z80_HZ);
    upd_init(&b->upd, b->upd_rom);
    return b;
}

void tmnt_destroy(tmnt_t *b) {
    if (!b) return;
    free(b->main_rom); free(b->audio_rom); free(b->tile_rom); free(b->spr_rom); free(b->proms);
    free(b->pcm_rom); free(b->upd_rom); free(b->title_rom);
    free(b->tile_dec); free(b->spr_dec); free(b->title_pcm);
    free(b);
}

void tmnt_reset(tmnt_t *b) {
    select_board(b);
    memset(b->ram, 0, sizeof b->ram);
    memset(b->pal_ram, 0, sizeof b->pal_ram);
    for (int i = 0; i < 1024; i++) update_palette_entry(b, i);
    memset(b->k109_ram, 0, sizeof b->k109_ram);
    memset(b->k109_charrombank, 0, sizeof b->k109_charrombank);
    b->k109_scrollctrl = b->k109_addrmap = b->k109_romsubbank = 0;
    b->k109_tileflip_enable = b->k109_flipscreen = b->k109_rmrd = 0;
    memset(b->spr_ram, 0, sizeof b->spr_ram);
    memset(b->k937, 0, sizeof b->k937);
    memset(b->spr_bank, 0, sizeof b->spr_bank);
    b->spr_flip = b->spr_readroms = b->spr_shadow_cfg = 0;
    b->priorityflag = 0;
    b->soundlatch = 0; b->sres = 0; b->irq5_mask = 0; b->last_snd = 0; b->z80_irq = 0;
    b->frames = 0;
    b->audio_r = b->audio_w = b->audio_count = 0;
    b->comp_count = b->comp_hold = 0;
    b->comp_scale = 1.0;
    b->z80_credit = 0;
    b->ym_acc = b->k232_acc = b->upd_acc = b->out_acc = 0;
    b->title_playing = 0; b->title_pos = 0;
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    m68k_set_irq(0);
    memset(b->zram, 0, sizeof b->zram);
    z80_reset(&b->z80);
    ym2151_reset(&b->ym);
    k232_reset(&b->k232);
    upd_init(&b->upd, b->upd_rom);
    /* MACHINE_RESET(tmnt): UPD /ST = 1, /RESET = 0 */
    upd_start_w(&b->upd, 1);
    upd_reset_w(&b->upd, 0);
}

tmnt_machine tmnt_machine_id(const tmnt_t *b) { return b->machine; }

int tmnt_load_zip_mem(tmnt_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    s_zip_ent ents[128];
    int nents = s_parse_zip(zip, zip_size, ents, 128);
    const tmnt_set_def_t *s = &tmnt_sets[b->set_idx];
    for (size_t i = 0; i < s->nroms; i++) {
        const tmnt_rom_entry_t *r = &s->roms[i];
        int ei = s_find_rom(ents, nents, r);
        if (ei < 0) { if (err && errlen) snprintf(err, errlen, "Missing ROM %s (crc %08x)", r->name, r->crc); return -1; }
        uint8_t *tmp = malloc(r->length);
        if (!tmp) return -1;
        if (s_extract_zip(zip, zip_size, &ents[ei], tmp) != 0) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "Failed to extract %s", r->name);
            return -1;
        }
        if ((uint32_t)crc32(0, tmp, r->length) != r->crc) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "CRC mismatch on %s", r->name);
            return -1;
        }
        uint8_t *dst = NULL; uint32_t cap = 0;
        switch (r->region) {
        case TMNT_REG_MAIN:  dst = b->main_rom;  cap = MAIN_ROM_SIZE; break;
        case TMNT_REG_AUDIO: dst = b->audio_rom; cap = AUDIO_ROM_SIZE; break;
        case TMNT_REG_TILES: dst = b->tile_rom;  cap = TILE_ROM_SIZE; break;
        case TMNT_REG_SPR:   dst = b->spr_rom;   cap = SPR_ROM_SIZE; break;
        case TMNT_REG_PROMS: dst = b->proms;     cap = PROM_SIZE; break;
        case TMNT_REG_PCM:   dst = b->pcm_rom;   cap = PCM_ROM_SIZE; break;
        case TMNT_REG_UPD:   dst = b->upd_rom;   cap = UPD_ROM_SIZE; break;
        case TMNT_REG_TITLE: dst = b->title_rom; cap = TITLE_ROM_SIZE; break;
        }
        if (r->stride == 1) {
            if (r->offset + r->length <= cap) memcpy(dst + r->offset, tmp, r->length);
        } else if (r->stride == 2) {
            for (uint32_t k = 0; k < r->length; k++)
                if (r->offset + 2 * k < cap) dst[r->offset + 2 * k] = tmp[k];
        } else {
            uint32_t words = r->length / 2;
            for (uint32_t w = 0; w < words; w++) {
                uint32_t d = r->offset + w * 4;
                if (d + 1 < cap) { dst[d] = tmp[w * 2]; dst[d + 1] = tmp[w * 2 + 1]; }
            }
        }
        free(tmp);
    }
    decode_graphics(b);
    snprintf(b->load_log, sizeof b->load_log, "Loaded %s (%zu ROMs verified)", s->name, s->nroms);
    tmnt_reset(b);
    return 0;
}

int tmnt_load_zip(tmnt_t *b, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { if (err && errlen) snprintf(err, errlen, "Cannot open %s", path); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return -1; }
    uint8_t *buf = malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    int rc = tmnt_load_zip_mem(b, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}
const char *tmnt_load_log(const tmnt_t *b) { return b->load_log; }

/* ---- gamebin ---- */
/* ---- APG1 Gamebin serialization (zlib-compressed) ---- */
static int s_wr32le(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    return fwrite(b, 1, 4, f) == 4 ? 0 : -1;
}
static int s_rd32le(FILE *f, uint32_t *out) {
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) return -1;
    *out = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return 0;
}
static int s_write_zblob(FILE *f, const uint8_t *src, uint32_t raw_len) {
    uLongf cap = compressBound(raw_len);
    uint8_t *z = (uint8_t *)malloc(cap);
    if (!z) return -1;
    if (compress2(z, &cap, src, raw_len, 6) != Z_OK) { free(z); return -1; }
    int rc = (s_wr32le(f, raw_len) == 0 && s_wr32le(f, (uint32_t)cap) == 0 && fwrite(z, 1, cap, f) == cap) ? 0 : -1;
    free(z);
    return rc;
}
static int s_read_zblob(FILE *f, uint8_t *dst, uint32_t max_len) {
    uint32_t raw_len = 0, z_len = 0;
    if (s_rd32le(f, &raw_len) != 0 || s_rd32le(f, &z_len) != 0 || raw_len > max_len || z_len > max_len + 65536u) return -1;
    uint8_t *z = (uint8_t *)malloc(z_len);
    if (!z) return -1;
    if (fread(z, 1, z_len, f) != z_len) { free(z); return -1; }
    uLongf out_len = raw_len;
    int rc = (uncompress(dst, &out_len, z, z_len) == Z_OK && out_len == raw_len) ? 0 : -1;
    free(z);
    return rc;
}


int tmnt_write_gamebin(const tmnt_t *b, FILE *out) {
    if (!b || !out) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    if (s_wr32le(out, (uint32_t)b->machine) != 0) return -1;
    if (s_write_zblob(out, b->main_rom, MAIN_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->audio_rom, AUDIO_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->tile_rom, TILE_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->spr_rom, SPR_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->proms, PROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->pcm_rom, PCM_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->upd_rom, UPD_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->title_rom, TITLE_ROM_SIZE) != 0) return -1;
    return 0;
}

int tmnt_read_gamebin(tmnt_t *b, FILE *in) {
    char magic[4];
    uint32_t mid;
    if (!b || !in) return -1;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (s_rd32le(in, &mid) != 0 || (int)mid != b->machine) return -1;
    if (s_read_zblob(in, b->main_rom, MAIN_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->audio_rom, AUDIO_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->tile_rom, TILE_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->spr_rom, SPR_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->proms, PROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->pcm_rom, PCM_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->upd_rom, UPD_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->title_rom, TITLE_ROM_SIZE) != 0) return -1;
    decode_graphics(b);
    tmnt_reset(b);
    return 0;
}

void tmnt_set_controls(tmnt_t *b, const tmnt_controls *c) { b->ctrl = *c; }
const uint32_t *tmnt_pixels(const tmnt_t *b) { return b->pixels; }
void tmnt_set_audio_rate(tmnt_t *b, int rate) {
    if (rate > 0 && rate != b->audio_rate) {
        if (b->comp_count) flush_compressed_audio(b);
        b->audio_rate = rate;
    }
}
int tmnt_audio_avail(const tmnt_t *b) { return b->audio_count; }
int tmnt_audio_take(tmnt_t *b, int16_t *out, int max) {
    int n = b->audio_count < max ? b->audio_count : max;
    for (int i = 0; i < n; i++) {
        out[i] = b->audio_ring[b->audio_r];
        b->audio_r = (b->audio_r + 1) & (AUDIO_RING_CAP - 1);
    }
    b->audio_count -= n;
    return n;
}
void tmnt_audio_drop(tmnt_t *b, int keep) {
    if (b->audio_count <= keep) return;
    int drop = b->audio_count - keep;
    b->audio_r = (b->audio_r + drop) & (AUDIO_RING_CAP - 1);
    b->audio_count = keep;
}
uint32_t tmnt_pc(const tmnt_t *b) { select_board((tmnt_t *)b); return m68k_get_reg(NULL, M68K_REG_PC); }
unsigned long tmnt_frames_run(const tmnt_t *b) { return b->frames; }

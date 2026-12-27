/*
 * Konami GX072 — The Simpsons board driver (Phase 17).
 * Hardware behaviour derived from MAME 0.276 BSD-3-Clause sources:
 *   - mame/konami/simpsons.cpp (Ernesto Corvi)
 *   - mame/konami/k052109.cpp (Fabio Priuli, Acho A. Tang, R. Belmont)
 *   - mame/konami/k053246_k053247_k055673.cpp (David Haywood)
 *   - mame/konami/k053251.cpp (Fabio Priuli, Acho A. Tang, R. Belmont)
 */
#include "arcadeport/boards/simpsons.h"
#include "arcadeport/konami_cpu.h"
#include "arcadeport/z80.h"
#include "arcadeport/ym2151.h"
#include "arcadeport/k053260.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "simpsons_sets.inc"

/* ---- Sizes ---- */
#define MAIN_ROM_SIZE   0x80000u  /* 512 KB */
#define AUDIO_ROM_SIZE  0x28000u  /* 160 KB (32K fixed + 32K gap + 96K banks) */
#define TILE_ROM_SIZE   0x100000u /* 1 MB */
#define SPR_ROM_SIZE    0x400000u /* 4 MB */
#define SND_ROM_SIZE    0x140000u /* 1.25 MB */
#define AUDIO_RING_CAP  65536

/* ---- ER5911 8-bit serial EEPROM (128 x 8) ---- */
typedef struct {
    uint8_t mem[128];
    int cs, clk, di;
    int state;   /* 0=idle/wait-start, 1=cmd(9 bits: 2 op + 7 addr), 2=read(8), 3=write(8) */
    int bits;
    uint16_t shift;
    int addr;
    int ewen;
    int dout;
} er5911_t;

static void er5911_init(er5911_t *e) {
    memset(e, 0, sizeof(*e));
    memset(e->mem, 0xff, sizeof(e->mem));
    e->dout = 1;
}

static void er5911_pins(er5911_t *e, int cs, int clk, int di) {
    int prev_clk = e->clk;
    e->di = di ? 1 : 0;
    if (!cs) {
        e->cs = 0;
        e->clk = clk ? 1 : 0;
        e->state = 0;
        e->bits = 0;
        e->shift = 0;
        e->dout = 1;
        return;
    }
    e->cs = 1;
    e->clk = clk ? 1 : 0;
    if (!prev_clk && e->clk) {
        /* Rising edge of CLK */
        if (e->state == 0) {
            if (e->di) {
                e->state = 1;
                e->bits = 0;
                e->shift = 0;
            }
        } else if (e->state == 1) {
            e->shift = (uint16_t)((e->shift << 1) | (uint16_t)e->di);
            e->bits++;
            if (e->bits == 11) { /* ER5911_8BIT: 2 opcode + 9 command_address_bits */
                int op = (e->shift >> 9) & 3;
                int raw_addr = e->shift & 0x1ff;
                int addr = raw_addr & 0x7f;
                e->addr = addr;
                if (op == 2) {
                    /* READ */
                    e->state = 2;
                    e->bits = 0;
                    e->shift = e->mem[addr];
                    e->dout = 0; /* dummy 0 bit */
                } else if (op == 1 || op == 3) {
                    /* WRITE (opcode 3 maps to WRITE on ER5911) */
                    e->state = 3;
                    e->bits = 0;
                    e->shift = 0;
                } else {
                    /* op == 0: EWDS/EWEN/ERAL */
                    int sub = (raw_addr >> 7) & 3;
                    if (sub == 3) e->ewen = 1;
                    else if (sub == 0) e->ewen = 0;
                    else if (sub == 2) { if (e->ewen) memset(e->mem, 0xff, sizeof(e->mem)); }
                    else if (sub == 1) { e->state = 4; e->bits = 0; e->shift = 0; }
                    if (sub != 1) { e->state = 0; e->dout = 1; }
                }
            }
        } else if (e->state == 2) {
            /* READ data bits MSB first */
            e->dout = (e->shift >> 7) & 1;
            e->shift = (uint16_t)((e->shift << 1) & 0xffu);
            e->bits++;
            if (e->bits == 8) {
                e->addr = (e->addr + 1) & 0x7f;
                e->shift = e->mem[e->addr];
                e->bits = 0;
            }
        } else if (e->state == 3 || e->state == 4) {
            /* WRITE / WRAL data bits */
            e->shift = (uint16_t)((e->shift << 1) | (uint16_t)e->di);
            e->bits++;
            if (e->bits == 8) {
                if (e->ewen) {
                    if (e->state == 3) e->mem[e->addr] = (uint8_t)e->shift;
                    else memset(e->mem, (uint8_t)e->shift, sizeof(e->mem));
                }
                e->state = 0;
                e->dout = 1;
            }
        }
    }
}

/* ---- Board struct ---- */
struct simpsons {
    simpsons_machine machine;
    int              set_idx;

    konami_cpu_t     maincpu;

    /* Sound CPU & chips (Z80 @ 3.579545 MHz, YM2151, K053260) */
    z80_t            z80;
    z80_bus          zbus;
    ym2151_t         ym;
    k053260_t        k260;
    uint8_t          z80_ram[0x800];
    uint8_t          audio_bank;
    int              nmi_blocked;
    int              sh1_accum;
    double           z80_credit;
    double           snd_phase;
    int              last_l, last_r;

    /* ROMs */
    uint8_t *main_rom;   /* 512 KB */
    uint8_t *audio_rom;  /* 160 KB */
    uint8_t *tile_rom;   /* 1 MB raw (for RMRD) */
    uint8_t *spr_rom;    /* 4 MB raw (for OBJCHA) */
    uint8_t *snd_rom;    /* 1.25 MB K053260 */
    uint8_t *tile_dec;   /* 32768 tiles * 64 bytes (4bpp unpacked) */
    uint8_t *spr_dec;    /* 32768 sprites * 256 bytes (4bpp unpacked) */
    uint8_t  default_ee[128];

    /* RAM & Banking */
    uint8_t  main_ram[0x2000];  /* 0x4000..0x5fff */
    uint8_t  extra_ram[0x1000]; /* 0x3000..0x3fff when video_bank == 1 */
    uint8_t  main_bank;         /* 0..63 -> 0x6000..0x7fff */
    uint8_t  palette_sel;       /* 0 or 1 */
    uint8_t  video_sel;         /* 0 or 1 */
    uint8_t  firq_enabled;

    /* Palette (2048 xBGR_555) */
    uint8_t  pal_ram[0x1000];
    uint32_t pal_rgb[2048];
    uint32_t pal_shd[2048];

    /* K052109 */
    uint8_t  k109_ram[0x4000];
    uint8_t  k109_charrombank[4];
    uint8_t  k109_scrollctrl;
    uint8_t  k109_addrmap;
    uint8_t  k109_romsubbank;
    uint8_t  k109_tileflip_enable;
    uint8_t  k109_flipscreen;
    uint8_t  k109_irq_enabled;
    uint8_t  k109_rmrd;

    /* K053246 / K053247 */
    uint16_t spriteram[0x800];   /* CPU-side 4 KB */
    uint16_t k247_ram[0x800];    /* DMA'd 4 KB */
    uint8_t  k246_regs[8];
    uint8_t  k246_objcha;

    /* K053251 */
    uint8_t  k251_ram[16];
    int      k251_pal_idx[5];

    /* Per-frame cached colorbases & priorities */
    int      layer_colorbase[3];
    int      sprite_colorbase;
    int      layerpri[3];

    /* EEPROM */
    er5911_t eeprom;

    /* Controls */
    simpsons_controls ctrl;

    /* Framebuffer & Priority buffer */
    uint32_t pixels[SIMPSONS_W * SIMPSONS_H];
    uint8_t  pribuf[SIMPSONS_W * SIMPSONS_H];
    unsigned long frames;

    /* Audio ring (stereo interleaved L,R) */
    int      audio_rate;
    int16_t  audio_ring[AUDIO_RING_CAP];
    int      audio_r, audio_w, audio_count;

    char     load_log[1024];
};

/* ---- Palette helpers ---- */
static inline uint8_t pal5bit(uint16_t v) {
    return (uint8_t)((v << 3) | (v >> 2));
}

static void update_palette_entry(simpsons_t *b, int idx) {
    uint16_t raw = (uint16_t)(((uint16_t)b->pal_ram[idx * 2] << 8) | b->pal_ram[idx * 2 + 1]);
    /* xBGR_555: bits 0..4=R, 5..9=G, 10..14=B */
    uint8_t r = pal5bit(raw & 0x1fu);
    uint8_t g = pal5bit((raw >> 5) & 0x1fu);
    uint8_t bl = pal5bit((raw >> 10) & 0x1fu);
    b->pal_rgb[idx] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
    /* MAME default shadow factor = 0.6 */
    uint8_t sr = (uint8_t)((r * 154) >> 8);
    uint8_t sg = (uint8_t)((g * 154) >> 8);
    uint8_t sb = (uint8_t)((bl * 154) >> 8);
    b->pal_shd[idx] = 0xff000000u | ((uint32_t)sr << 16) | ((uint32_t)sg << 8) | (uint32_t)sb;
}

/* ---- GFX decode ---- */
static void decode_tiles(simpsons_t *b) {
    /* k052109 charlayout: 8x8, 4bpp, planes {24,16,8,0}, x {0..7}, y {0*32..7*32}, size 32 bytes */
    uint32_t ntiles = TILE_ROM_SIZE / 32u;
    for (uint32_t t = 0; t < ntiles; t++) {
        const uint8_t *src = b->tile_rom + t * 32u;
        uint8_t *dst = b->tile_dec + t * 64u;
        for (int y = 0; y < 8; y++) {
            uint8_t b0 = src[y * 4 + 0]; /* plane 3 (offset 0) */
            uint8_t b1 = src[y * 4 + 1]; /* plane 2 (offset 8) */
            uint8_t b2 = src[y * 4 + 2]; /* plane 1 (offset 16) */
            uint8_t b3 = src[y * 4 + 3]; /* plane 0 (offset 24) */
            for (int x = 0; x < 8; x++) {
                int sh = 7 - x;
                uint8_t pen = (uint8_t)(
                    (((b3 >> sh) & 1u) << 3) |
                    (((b2 >> sh) & 1u) << 2) |
                    (((b1 >> sh) & 1u) << 1) |
                    (((b0 >> sh) & 1u) << 0));
                dst[y * 8 + x] = pen;
            }
        }
    }
}

static void decode_sprites(simpsons_t *b) {
    /* k053247 spritelayout: 16x16, 4bpp, planes {0,1,2,3},
       x = {2*4,3*4,0*4,1*4, 6*4,7*4,4*4,5*4, 10*4,11*4,8*4,9*4, 14*4,15*4,12*4,13*4},
       y = row * 64 bits (8 bytes), size 128 bytes */
    static const uint8_t xnib[16] = { 2,3,0,1, 6,7,4,5, 10,11,8,9, 14,15,12,13 };
    uint32_t nspr = SPR_ROM_SIZE / 128u;
    for (uint32_t s = 0; s < nspr; s++) {
        const uint8_t *src = b->spr_rom + s * 128u;
        uint8_t *dst = b->spr_dec + s * 256u;
        for (int y = 0; y < 16; y++) {
            const uint8_t *row = src + y * 8;
            for (int x = 0; x < 16; x++) {
                int nib = xnib[x];
                uint8_t byte = row[nib >> 1];
                uint8_t pen = (nib & 1) ? (byte & 0x0fu) : (byte >> 4);
                dst[y * 16 + x] = pen;
            }
        }
    }
}

/* ---- K053251 ---- */
static void k251_reset_indexes(simpsons_t *b) {
    b->k251_pal_idx[0] = 32 * ((b->k251_ram[9] >> 0) & 0x03);
    b->k251_pal_idx[1] = 32 * ((b->k251_ram[9] >> 2) & 0x03);
    b->k251_pal_idx[2] = 32 * ((b->k251_ram[9] >> 4) & 0x03);
    b->k251_pal_idx[3] = 16 * ((b->k251_ram[10] >> 0) & 0x07);
    b->k251_pal_idx[4] = 16 * ((b->k251_ram[10] >> 3) & 0x07);
}

static void k251_write(simpsons_t *b, uint16_t off, uint8_t data) {
    off &= 0x0fu;
    data &= 0x3fu;
    b->k251_ram[off] = data;
    if (off == 9 || off == 10) k251_reset_indexes(b);
}

/* ---- K052109 ---- */
static uint8_t k109_read(simpsons_t *b, uint16_t offset) {
    if (!b->k109_rmrd) {
        return b->k109_ram[offset & 0x3fffu];
    }
    int code = (offset & 0x1fff) >> 5;
    int color = b->k109_romsubbank;
    int bank = b->k109_charrombank[(color & 0x0c) >> 2] >> 2;
    /* simpsons tile_callback */
    code |= ((color & 0x3f) << 8) | (bank << 14);
    uint32_t addr = ((uint32_t)(code << 5) + (offset & 0x1fu)) & (TILE_ROM_SIZE - 1u);
    return b->tile_rom[addr];
}

static void k109_write(simpsons_t *b, uint16_t offset, uint8_t data) {
    offset &= 0x3fffu;
    b->k109_ram[offset] = data;
    if ((offset & 0x1fffu) < 0x1800u) return;
    if (offset == 0x1c00) {
        b->k109_addrmap = data;
    } else if (offset == 0x1c80) {
        b->k109_scrollctrl = data;
    } else if (offset == 0x1d00) {
        b->k109_irq_enabled = (data & 0x04u) ? 1u : 0u;
        if (!b->k109_irq_enabled) konami_set_irq(&b->maincpu, 0);
    } else if (offset == 0x1d80) {
        b->k109_charrombank[0] = data & 0x0fu;
        b->k109_charrombank[1] = (data >> 4) & 0x0fu;
    } else if (offset == 0x1e00 || offset == 0x3e00) {
        b->k109_romsubbank = data;
    } else if (offset == 0x1e80) {
        b->k109_flipscreen = data & 1u;
        b->k109_tileflip_enable = (data & 0x06u) >> 1;
    } else if (offset == 0x1f00) {
        b->k109_charrombank[2] = data & 0x0fu;
        b->k109_charrombank[3] = (data >> 4) & 0x0fu;
    }
}

/* ---- K053246 / K053247 ---- */
static uint8_t k246_read(simpsons_t *b, uint16_t off) {
    if (b->k246_objcha) {
        uint32_t addr = ((uint32_t)b->k246_regs[6] << 17)
                      | ((uint32_t)b->k246_regs[7] << 9)
                      | ((uint32_t)b->k246_regs[4] << 1)
                      | ((off & 1u) ^ 1u);
        return b->spr_rom[addr & (SPR_ROM_SIZE - 1u)];
    }
    return 0;
}

static void object_dma(simpsons_t *b) {
    uint16_t *dst = b->k247_ram;
    const uint16_t *src = b->spriteram;
    int num_inactive = 256;
    for (int i = 0; i < 256; i++) {
        if ((src[0] & 0x8000u) && (src[0] & 0x00ffu)) {
            memcpy(dst, src, 8 * sizeof(uint16_t));
            dst += 8;
            num_inactive--;
        }
        src += 8;
    }
    while (num_inactive-- > 0) {
        dst[0] = 0;
        dst += 8;
    }
}

/* ---- Input helpers ---- */
static uint8_t read_player_port(const simpsons_t *b, int p) {
    if (!simpsons_sets[b->set_idx].is_4p && p >= 2)
        return 0xffu;
    const simpsons_controls *c = &b->ctrl;
    uint8_t v = 0xffu;
    if (c->left[p])   v &= (uint8_t)~0x01u;
    if (c->right[p])  v &= (uint8_t)~0x02u;
    if (c->up[p])     v &= (uint8_t)~0x04u;
    if (c->down[p])   v &= (uint8_t)~0x08u;
    if (c->btn[p][0]) v &= (uint8_t)~0x10u; /* Attack */
    if (c->btn[p][1]) v &= (uint8_t)~0x20u; /* Jump */
    if (c->start[p])  v &= (uint8_t)~0x80u;
    return v;
}

static uint8_t read_coin_port(const simpsons_t *b) {
    const simpsons_controls *c = &b->ctrl;
    uint8_t v = 0xffu;
    if (c->coin[0]) v &= (uint8_t)~0x01u;
    if (c->coin[1]) v &= (uint8_t)~0x02u;
    if (simpsons_sets[b->set_idx].is_4p) {
        if (c->coin[2]) v &= (uint8_t)~0x04u;
        if (c->coin[3]) v &= (uint8_t)~0x08u;
    } else {
        if (c->service) v &= (uint8_t)~0x10u;
    }
    return v;
}

static uint8_t read_test_port(const simpsons_t *b) {
    uint8_t v = 0xceu; /* bits 7,6,3,2,1 active low unknown -> 1 */
    if (!b->ctrl.test) v |= 0x01u; /* bit 0 active low service/test switch */
    if (b->eeprom.dout) v |= 0x10u;
    v |= 0x20u; /* eeprom ready = 1 */
    return v;
}

/* ---- Sound CPU (Z80 + YM2151 + K053260) ---- */
static uint8_t z80_mem_read(void *ctx, uint16_t addr) {
    simpsons_t *b = (simpsons_t *)ctx;
    if (addr < 0x8000u) return b->audio_rom[addr];
    if (addr < 0xc000u) {
        uint32_t bank_off = (b->audio_bank < 2) ? 0x10000u : (0x10000u + (uint32_t)(b->audio_bank - 2) * 0x4000u);
        uint32_t off = bank_off + (addr & 0x3fffu);
        return (off < AUDIO_ROM_SIZE) ? b->audio_rom[off] : 0xffu;
    }
    if (addr >= 0xf000u && addr <= 0xf7ffu) return b->z80_ram[addr & 0x7ffu];
    if (addr == 0xf800u || addr == 0xf801u) return ym2151_read(&b->ym);
    if (addr >= 0xfc00u && addr <= 0xfc2fu) return k053260_read(&b->k260, (uint8_t)(addr & 0x3fu));
    return 0xffu;
}

static void z80_mem_write(void *ctx, uint16_t addr, uint8_t v) {
    simpsons_t *b = (simpsons_t *)ctx;
    if (addr >= 0xf000u && addr <= 0xf7ffu) { b->z80_ram[addr & 0x7ffu] = v; return; }
    if (addr == 0xf800u || addr == 0xf801u) { ym2151_write(&b->ym, addr & 1, v); return; }
    if (addr == 0xfa00u) {
        b->z80.nmi = 0;
        b->nmi_blocked = 4;
        return;
    }
    if (addr >= 0xfc00u && addr <= 0xfc2fu) { k053260_write(&b->k260, (uint8_t)(addr & 0x3fu), v); return; }
    if (addr == 0xfe00u) { b->audio_bank = v & 7u; return; }
}

static uint8_t z80_io_in(void *ctx, uint16_t port) { (void)ctx; (void)port; return 0xffu; }
static void z80_io_out(void *ctx, uint16_t port, uint8_t v) { (void)ctx; (void)port; (void)v; }

static void push_audio_sample(simpsons_t *b, int16_t l, int16_t r) {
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

static void run_sound(simpsons_t *b, double z80_cycles) {
    b->z80_credit += z80_cycles;
    const double chip_rate = 3579545.0 / 64.0; /* 55930.390625 Hz */
    const double out_rate = (b->audio_rate > 0) ? (double)b->audio_rate : 48000.0;
    const double step_out = out_rate / chip_rate;

    while (b->z80_credit >= 1.0) {
        int prev_iff1 = b->z80.iff1;
        int t = z80_step(&b->z80);
        if (t <= 0) t = 4;
        /* HOLD_LINE semantics for main->Z80 IRQ: clear once Z80 accepts it */
        if (prev_iff1 && !b->z80.iff1 && b->z80.irq)
            b->z80.irq = 0;

        b->z80_credit -= (double)t;
        if (b->nmi_blocked > 0) {
            b->nmi_blocked -= t;
            if (b->nmi_blocked < 0) b->nmi_blocked = 0;
        }
        b->sh1_accum += t;
        while (b->sh1_accum >= 64) {
            b->sh1_accum -= 64;
            if (b->nmi_blocked == 0)
                b->z80.nmi = 1;

            int ymL = 0, ymR = 0, kL = 0, kR = 0;
            ym2151_step(&b->ym, &ymL, &ymR);
            k053260_step(&b->k260, &kL, &kR);
            /* Simpsons PCB: only YM2151 left channel is connected, routed to both L and R */
            int mixL = ymL + kL;
            int mixR = ymL + kR;
            if (mixL > 32767) mixL = 32767; else if (mixL < -32768) mixL = -32768;
            if (mixR > 32767) mixR = 32767; else if (mixR < -32768) mixR = -32768;

            b->snd_phase += step_out;
            while (b->snd_phase >= 1.0) {
                b->snd_phase -= 1.0;
                push_audio_sample(b, (int16_t)mixL, (int16_t)mixR);
            }
        }
    }
}

/* ---- Main CPU Memory Map ---- */
static uint8_t main_read(void *ctx, uint16_t addr) {
    simpsons_t *b = (simpsons_t *)ctx;
    if (addr < 0x1000u && b->palette_sel) {
        return b->pal_ram[addr];
    }
    if (addr >= 0x1f80u && addr <= 0x1fffu) {
        switch (addr) {
            case 0x1f80: return read_coin_port(b);
            case 0x1f81: return read_test_port(b);
            case 0x1f90: return read_player_port(b, 0);
            case 0x1f91: return read_player_port(b, 1);
            case 0x1f92: return read_player_port(b, 2);
            case 0x1f93: return read_player_port(b, 3);
            case 0x1fc4: b->z80.irq = 1; return 0x00u;
            case 0x1fc6: case 0x1fc7: return k053260_main_read(&b->k260, (uint8_t)(addr - 0x1fc6u));
            case 0x1fc8: case 0x1fc9: return k246_read(b, addr - 0x1fc8u);
            case 0x1fca: return 0x00u; /* watchdog */
            default:     return k109_read(b, addr);
        }
    }
    if (addr < 0x2000u) {
        return k109_read(b, addr);
    }
    if (addr < 0x4000u) {
        if (!b->video_sel) {
            return k109_read(b, addr);
        }
        if (addr < 0x3000u) {
            uint16_t off = (addr - 0x2000u) >> 1;
            return (addr & 1u) ? (uint8_t)(b->spriteram[off] & 0xffu)
                               : (uint8_t)(b->spriteram[off] >> 8);
        }
        return b->extra_ram[addr - 0x3000u];
    }
    if (addr < 0x6000u) {
        return b->main_ram[addr - 0x4000u];
    }
    if (addr < 0x8000u) {
        uint32_t off = ((uint32_t)b->main_bank << 13) | (addr & 0x1fffu);
        return b->main_rom[off & (MAIN_ROM_SIZE - 1u)];
    }
    return b->main_rom[0x78000u + (addr - 0x8000u)];
}

static void main_write(void *ctx, uint16_t addr, uint8_t data) {
    simpsons_t *b = (simpsons_t *)ctx;
    if (addr < 0x1000u && b->palette_sel) {
        b->pal_ram[addr] = data;
        update_palette_entry(b, addr >> 1);
        return;
    }
    if (addr >= 0x1fa0u && addr <= 0x1fa7u) {
        b->k246_regs[addr - 0x1fa0u] = data;
        return;
    }
    if (addr >= 0x1fb0u && addr <= 0x1fbfu) {
        k251_write(b, addr - 0x1fb0u, data);
        return;
    }
    if (addr == 0x1fc0u) {
        /* coin_counter_w */
        b->k109_rmrd = (data & 0x08u) ? 1u : 0u;
        b->k246_objcha = (data & 0x20u) ? 0u : 1u; /* BIT(~data, 5) */
        return;
    }
    if (addr == 0x1fc2u) {
        /* eeprom_w */
        if (data == 0xffu) return;
        er5911_pins(&b->eeprom, (data >> 3) & 1, (data >> 4) & 1, (data >> 7) & 1);
        b->palette_sel = data & 1u;
        b->video_sel   = (data >> 1) & 1u;
        b->firq_enabled = (data >> 2) & 1u;
        if (!b->firq_enabled) konami_set_firq(&b->maincpu, 0);
        return;
    }
    if (addr == 0x1fc6u || addr == 0x1fc7u) {
        k053260_main_write(&b->k260, (uint8_t)(addr - 0x1fc6u), data);
        return;
    }
    if (addr < 0x2000u) {
        k109_write(b, addr, data);
        return;
    }
    if (addr < 0x4000u) {
        if (!b->video_sel) {
            k109_write(b, addr, data);
            return;
        }
        if (addr < 0x3000u) {
            uint16_t off = (addr - 0x2000u) >> 1;
            if (addr & 1u) b->spriteram[off] = (uint16_t)((b->spriteram[off] & 0xff00u) | data);
            else           b->spriteram[off] = (uint16_t)((b->spriteram[off] & 0x00ffu) | ((uint16_t)data << 8));
            return;
        }
        b->extra_ram[addr - 0x3000u] = data;
        return;
    }
    if (addr < 0x6000u) {
        b->main_ram[addr - 0x4000u] = data;
        return;
    }
}

static void main_set_lines(void *ctx, uint8_t data) {
    simpsons_t *b = (simpsons_t *)ctx;
    b->main_bank = data & 0x3fu;
}

/* ---- Rendering: K052109 Tilemaps ---- */
static void draw_tilemap_layer(simpsons_t *b, int layer, uint8_t pri_bit) {
    /* Screen visible area in MAME: x = 16..303 (288px), y = 0..223 (224px).
       MAME k052109 offsets: dx = -96, dy = -16.
       FIX (layer 0): scrolldx = -96, scrolldy = -16, scrollx = 0, scrolly = 0.
       A/B (layer 1/2): scrolldx = -90, scrolldy = -16. */
    const uint8_t *cram  = &b->k109_ram[layer * 0x800];
    const uint8_t *vram1 = &b->k109_ram[0x2000 + layer * 0x800];
    int dx = (layer == 0) ? -96 : -90;
    int dy = -16;
    int flipscreen = b->k109_flipscreen;

    /* Compute per-row X scroll and per-col Y scroll */
    int scroll_x_rows[256];
    int scroll_y_cols[64];
    int mode_row = 0; /* 0=single, 1=32-row, 2=256-row */
    int mode_col = 0; /* 0=single, 1=64-col */
    int base_sx = 0, base_sy = 0;

    if (layer == 1) {
        uint8_t sc = b->k109_scrollctrl;
        const uint8_t *sram = &b->k109_ram[0x1a00];
        if ((sc & 0x03u) == 0x02u) {
            mode_row = 1;
            base_sy = b->k109_ram[0x180c];
            int ytile = base_sy / 8;
            for (int r = 0; r < 32; r++)
                scroll_x_rows[(r + ytile) & 31] = sram[16 * r] + 256 * sram[16 * r + 1];
        } else if ((sc & 0x03u) == 0x03u) {
            mode_row = 2;
            base_sy = b->k109_ram[0x180c];
            for (int r = 0; r < 256; r++)
                scroll_x_rows[(r + base_sy) & 255] = sram[2 * r] + 256 * sram[2 * r + 1];
        } else if (sc & 0x04u) {
            mode_col = 1;
            base_sx = sram[0] + 256 * sram[1];
            int xtile = base_sx / 8;
            for (int c = 0; c < 64; c++)
                scroll_y_cols[(c + xtile) & 63] = b->k109_ram[0x1800 + c];
        } else {
            base_sx = sram[0] + 256 * sram[1];
            base_sy = b->k109_ram[0x180c];
        }
    } else if (layer == 2) {
        uint8_t sc = b->k109_scrollctrl;
        const uint8_t *sram = &b->k109_ram[0x3a00];
        if ((sc & 0x18u) == 0x10u) {
            mode_row = 1;
            base_sy = b->k109_ram[0x380c];
            int ytile = base_sy / 8;
            for (int r = 0; r < 32; r++)
                scroll_x_rows[(r + ytile) & 31] = sram[16 * r] + 256 * sram[16 * r + 1];
        } else if ((sc & 0x18u) == 0x18u) {
            mode_row = 2;
            base_sy = b->k109_ram[0x380c];
            for (int r = 0; r < 256; r++)
                scroll_x_rows[(r + base_sy) & 255] = sram[2 * r] + 256 * sram[2 * r + 1];
        } else if (sc & 0x20u) {
            mode_col = 1;
            base_sx = sram[0] + 256 * sram[1];
            int xtile = base_sx / 8;
            for (int c = 0; c < 64; c++)
                scroll_y_cols[(c + xtile) & 63] = b->k109_ram[0x3800 + c];
        } else {
            base_sx = sram[0] + 256 * sram[1];
            base_sy = b->k109_ram[0x380c];
        }
    }

    int colorbase = b->layer_colorbase[layer];
    int addrmap6 = (b->k109_addrmap & 0x40u) != 0;
    int flipy_en = (b->k109_tileflip_enable & 2u) != 0;

    for (int py = 0; py < SIMPSONS_H; py++) {
        int scr_y = flipscreen ? (SIMPSONS_H - 1 - py) : py;
        uint32_t *dst_row = &b->pixels[py * SIMPSONS_W];
        uint8_t  *pri_row = &b->pribuf[py * SIMPSONS_W];

        int sy_base = (scr_y + base_sy - dy) & 255;
        int sx_row = base_sx;
        if (mode_row == 1)      sx_row = scroll_x_rows[(sy_base >> 3) & 31];
        else if (mode_row == 2) sx_row = scroll_x_rows[sy_base & 255];

        for (int px = 0; px < SIMPSONS_W; px++) {
            int scr_x = flipscreen ? (303 - px) : (px + 16);
            int mx = (scr_x + sx_row - dx) & 511;
            int my = sy_base;
            if (mode_col) {
                int col_sy = scroll_y_cols[(mx >> 3) & 63];
                my = (scr_y + col_sy - dy) & 255;
            }
            int tile_idx = ((my >> 3) << 6) | (mx >> 3);
            int code = vram1[tile_idx];
            int color = cram[tile_idx];
            int bank = b->k109_charrombank[(color & 0x0c) >> 2];
            if (!addrmap6) color = (color & 0xf3) | ((bank & 0x03) << 2);
            bank >>= 2;
            int fy = (flipy_en && (color & 0x02)) ? 1 : 0;
            /* simpsons tile_callback */
            code |= ((color & 0x3f) << 8) | (bank << 14);
            color = colorbase + ((color & 0xc0) >> 6);

            int tx = mx & 7;
            int ty = fy ? (7 - (my & 7)) : (my & 7);
            uint8_t pen = b->tile_dec[((uint32_t)(code & 0x7fff) << 6) | (uint32_t)((ty << 3) | tx)];
            if (pen != 0) {
                dst_row[px] = b->pal_rgb[((color << 4) + pen) & 2047];
                pri_row[px] |= pri_bit;
            }
        }
    }
}

/* ---- Rendering: K053246 / K053247 Sprites ---- */
static void draw_sprite_tile(simpsons_t *b, int code, int color, int fx, int fy,
                             int sx, int sy, int zw, int zh, int nozoom,
                             uint8_t primask, int has_shadow) {
    if (nozoom) { zw = 16; zh = 16; }
    if (zw <= 0 || zh <= 0) return;

    /* Screen visible area is x=16..303, y=0..223 -> shift sx by -16 */
    int dx0 = sx - 16;
    int dy0 = sy;
    if (dx0 >= SIMPSONS_W || dy0 >= SIMPSONS_H || dx0 + zw <= 0 || dy0 + zh <= 0)
        return;

    const uint8_t *tile = b->spr_dec + ((uint32_t)(code & 0x7fff) << 8);
    int pal_base = (color << 4) & 2047;

    int x0 = dx0 < 0 ? 0 : dx0;
    int x1 = dx0 + zw > SIMPSONS_W ? SIMPSONS_W : dx0 + zw;
    int y0 = dy0 < 0 ? 0 : dy0;
    int y1 = dy0 + zh > SIMPSONS_H ? SIMPSONS_H : dy0 + zh;

    /* Match MAME prio_zoom_transtable stepping: scalex = (zw << 16) >> 4 -> step = 16/zw */
    int inc_x = nozoom ? 0x10000 : ((16 << 16) / zw);
    int inc_y = nozoom ? 0x10000 : ((16 << 16) / zh);

    for (int py = y0; py < y1; py++) {
        int ty = ((py - dy0) * inc_y) >> 16;
        if (ty < 0) ty = 0; else if (ty > 15) ty = 15;
        if (fy) ty = 15 - ty;
        const uint8_t *trow = tile + (ty << 4);
        uint32_t *dst_row = &b->pixels[py * SIMPSONS_W];
        uint8_t  *pri_row = &b->pribuf[py * SIMPSONS_W];

        for (int px = x0; px < x1; px++) {
            int tx = ((px - dx0) * inc_x) >> 16;
            if (tx < 0) tx = 0; else if (tx > 15) tx = 15;
            if (fx) tx = 15 - tx;
            uint8_t pen = trow[tx];
            if (pen == 0) continue;

            uint8_t p = pri_row[px];
            /* MAME pdrawgfx: check if (1 << p) & primask != 0 -> behind tilemap or already drawn sprite */
            if (!(((1u << (p & 7u)) & primask) || (p & 0x80u))) {
                if (has_shadow && pen == 15) {
                    /* Darken existing pixel by 0.6 */
                    uint32_t cur = dst_row[px];
                    uint8_t r = (uint8_t)((((cur >> 16) & 0xffu) * 154u) >> 8);
                    uint8_t g = (uint8_t)((((cur >>  8) & 0xffu) * 154u) >> 8);
                    uint8_t bl = (uint8_t)(((cur & 0xffu) * 154u) >> 8);
                    dst_row[px] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
                } else {
                    dst_row[px] = b->pal_rgb[(pal_base + pen) & 2047];
                }
            }
            /* Mark sprite priority bit (bit 7 = 0x80) so later (further) sprites don't overwrite */
            pri_row[px] |= 0x80u;
        }
    }
}

static void draw_sprites(simpsons_t *b) {
    static const int xoffset[8] = { 0, 1, 4, 5, 16, 17, 20, 21 };
    static const int yoffset[8] = { 0, 2, 8, 10, 32, 34, 40, 42 };
    int sorted[256];
    int count = 0;

    for (int offs = 0; offs < 0x800; offs += 8) {
        if (b->k247_ram[offs] & 0x8000u)
            sorted[count++] = offs;
    }

    /* Sort descending (smaller zcode closer, drawn first/last in reverse loop) */
    for (int y = 0; y < count - 1; y++) {
        int offs = sorted[y];
        int zc = b->k247_ram[offs] & 0xff;
        for (int x = y + 1; x < count; x++) {
            int tmp = sorted[x];
            int z2 = b->k247_ram[tmp] & 0xff;
            if (zc <= z2) {
                zc = z2;
                sorted[x] = offs;
                sorted[y] = offs = tmp;
            }
        }
    }

    int flipscreenx = b->k246_regs[5] & 0x01;
    int flipscreeny = b->k246_regs[5] & 0x02;
    int offx = (int16_t)(((uint16_t)b->k246_regs[0] << 8) | b->k246_regs[1]);
    int offy = (int16_t)(((uint16_t)b->k246_regs[2] << 8) | b->k246_regs[3]);
    const int mdx = -43, mdy = 39;

    /* Draw front-to-back (count-1 down to 0) matching MAME pribuf 0x80 occlusion */
    for (int idx = count - 1; idx >= 0; idx--) {
        int offs = sorted[idx];
        uint16_t temp4 = b->k247_ram[offs];
        int code = b->k247_ram[offs + 1];
        int raw_color = b->k247_ram[offs + 6];
        int shadow = (raw_color >> 10) & 3;

        /* simpsons sprite_callback */
        int pri = (raw_color & 0x0f80) >> 6;
        uint8_t primask;
        if (pri <= b->layerpri[2])
            primask = 0;
        else if (pri <= b->layerpri[1])
            primask = 0xf0u;
        else if (pri <= b->layerpri[0])
            primask = 0xf0u | 0xccu;
        else
            primask = 0xf0u | 0xccu | 0xaau;
        int color = b->sprite_colorbase + (raw_color & 0x001f);

        int xa = 0, ya = 0;
        if (code & 0x01) xa += 1;
        if (code & 0x02) ya += 1;
        if (code & 0x04) xa += 2;
        if (code & 0x08) ya += 2;
        if (code & 0x10) xa += 4;
        if (code & 0x20) ya += 4;
        code &= ~0x3f;

        int oy = b->k247_ram[offs + 2] & 0x3ff;
        int ox = b->k247_ram[offs + 3] & 0x3ff;
        int scaley = b->k247_ram[offs + 4] & 0x3ff;
        int zoomy = scaley ? ((0x400000 + (scaley >> 1)) / scaley) : 0x800000;
        int scalex, zoomx;
        if (!(temp4 & 0x4000u)) {
            scalex = b->k247_ram[offs + 5] & 0x3ff;
            zoomx = scalex ? ((0x400000 + (scalex >> 1)) / scalex) : 0x800000;
        } else {
            zoomx = zoomy;
            scalex = scaley;
        }
        int nozoom = (scalex == 0x40 && scaley == 0x40);
        int flipx = (temp4 & 0x1000u) != 0;
        int flipy = (temp4 & 0x2000u) != 0;
        int mirrorx = (raw_color & 0x4000) != 0;
        if (mirrorx) flipx = 0;
        int mirrory = (raw_color & 0x8000) != 0;

        if (flipscreenx) { ox = -ox; if (!mirrorx) flipx = !flipx; }
        if (flipscreeny) { oy = -oy; if (!mirrory) flipy = !flipy; }

        ox = (ox - offx) & 1023;
        oy = (-oy - offy) & 1023;
        if (ox >= 1024 - 384) ox -= 1024;
        if (oy >= 1024 - 512) oy -= 1024;

        int sz = (temp4 >> 8) & 0x0f;
        int width  = 1 << (sz & 3);
        int height = 1 << ((sz >> 2) & 3);

        ox += mdx;
        oy -= mdy;
        ox -= (zoomx * width) >> 13;
        oy -= (zoomy * height) >> 13;

        for (int y = 0; y < height; y++) {
            int sy = oy + ((zoomy * y + (1 << 11)) >> 12);
            int zh = (oy + ((zoomy * (y + 1) + (1 << 11)) >> 12)) - sy;
            for (int x = 0; x < width; x++) {
                int sx = ox + ((zoomx * x + (1 << 11)) >> 12);
                int zw = (ox + ((zoomx * (x + 1) + (1 << 11)) >> 12)) - sx;
                int tc = code;
                int fx, fy;

                if (mirrorx) {
                    if ((!flipx) ^ ((x << 1) < width)) { tc += xoffset[(width - 1 - x + xa) & 7]; fx = 1; }
                    else                               { tc += xoffset[(x + xa) & 7]; fx = 0; }
                } else {
                    tc += flipx ? xoffset[(width - 1 - x + xa) & 7] : xoffset[(x + xa) & 7];
                    fx = flipx;
                }

                if (mirrory) {
                    if ((!flipy) ^ ((y << 1) >= height)) { tc += yoffset[(height - 1 - y + ya) & 7]; fy = 1; }
                    else                                 { tc += yoffset[(y + ya) & 7]; fy = 0; }
                } else {
                    tc += flipy ? yoffset[(height - 1 - y + ya) & 7] : yoffset[(y + ya) & 7];
                    fy = flipy;
                }

                draw_sprite_tile(b, tc, color, fx, fy, sx, sy, zw, zh, nozoom, primask, shadow != 0);
                if (mirrory && height == 1) {
                    draw_sprite_tile(b, tc, color, fx, !fy, sx, sy, zw, zh, nozoom, primask, shadow != 0);
                }
            }
        }
    }
}

/* ---- Screen update ---- */
static void render_frame(simpsons_t *b) {
    int bg_cb = b->k251_pal_idx[0];
    b->sprite_colorbase = b->k251_pal_idx[1];
    b->layer_colorbase[0] = b->k251_pal_idx[2];
    b->layer_colorbase[1] = b->k251_pal_idx[3];
    b->layer_colorbase[2] = b->k251_pal_idx[4];

    int layer[3] = { 0, 1, 2 };
    b->layerpri[0] = b->k251_ram[2];
    b->layerpri[1] = b->k251_ram[3];
    b->layerpri[2] = b->k251_ram[4];

    /* konami_sortlayers3 (descending priority value: higher value = drawn first = further back) */
    if (b->layerpri[0] < b->layerpri[1]) { int t=b->layerpri[0]; b->layerpri[0]=b->layerpri[1]; b->layerpri[1]=t; t=layer[0]; layer[0]=layer[1]; layer[1]=t; }
    if (b->layerpri[0] < b->layerpri[2]) { int t=b->layerpri[0]; b->layerpri[0]=b->layerpri[2]; b->layerpri[2]=t; t=layer[0]; layer[0]=layer[2]; layer[2]=t; }
    if (b->layerpri[1] < b->layerpri[2]) { int t=b->layerpri[1]; b->layerpri[1]=b->layerpri[2]; b->layerpri[2]=t; t=layer[1]; layer[1]=layer[2]; layer[2]=t; }

    uint32_t bg = b->pal_rgb[(16 * bg_cb) & 2047];
    for (int i = 0; i < SIMPSONS_W * SIMPSONS_H; i++) {
        b->pixels[i] = bg;
        b->pribuf[i] = 0;
    }

    draw_tilemap_layer(b, layer[0], 1);
    draw_tilemap_layer(b, layer[1], 2);
    draw_tilemap_layer(b, layer[2], 4);
    draw_sprites(b);
}

/* ---- Frame execution ---- */
void simpsons_frame(simpsons_t *b) {
    /* 3,000,000 Hz E-clock, 384 dots/line = 192 E-clocks/line, 264 lines/frame.
       Z80 @ 3,579,545 Hz -> 229.09088 Z80 clocks per scanline. */
    const double z_per_line = 3579545.0 / (SIMPSONS_FPS * 264.0);
    for (int line = 0; line < 224; line++) {
        konami_run(&b->maincpu, 192);
        run_sound(b, z_per_line);
    }

    /* VBLANK start (line 224) */
    if (b->k109_irq_enabled)
        konami_set_irq(&b->maincpu, 1);

    int vb_left = 40 * 192;
    if (b->k246_regs[5] & 0x10u) {
        object_dma(b);
        konami_run(&b->maincpu, 128);
        run_sound(b, z_per_line * (128.0 / 192.0));
        vb_left -= 128;
        if (b->firq_enabled)
            konami_set_firq(&b->maincpu, 1);
        konami_run(&b->maincpu, 1024);
        run_sound(b, z_per_line * (1024.0 / 192.0));
        vb_left -= 1024;
        konami_set_firq(&b->maincpu, 0);
    }
    while (vb_left >= 192) {
        konami_run(&b->maincpu, 192);
        run_sound(b, z_per_line);
        vb_left -= 192;
    }
    if (vb_left > 0) {
        konami_run(&b->maincpu, vb_left);
        run_sound(b, z_per_line * ((double)vb_left / 192.0));
    }

    render_frame(b);
    b->frames++;
}

/* ---- Minimal ZIP reader (same pattern as midtunit.c) ---- */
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

static int s_find_rom(const s_zip_ent *ents, int nents, const simpsons_rom_entry_t *r) {
    uint32_t expected = r->length + r->cont_length;
    /* Match by exact CRC + size first */
    for (int i = 0; i < nents; i++) {
        if (ents[i].crc == r->crc && ents[i].uncomp_size == expected)
            return i;
    }
    return -1;
}

/* ---- Set metadata API ---- */
int simpsons_set_count(void) { return (int)simpsons_nsets; }
int simpsons_is_machine(int id) { return id >= SIMPSONS_FIRST && id < SIMPSONS_FIRST + (int)simpsons_nsets; }
const char *simpsons_set_name(simpsons_machine m) {
    return simpsons_is_machine(m) ? simpsons_sets[m - SIMPSONS_FIRST].name : "";
}
const char *simpsons_parent_name(simpsons_machine m) {
    if (!simpsons_is_machine(m)) return "";
    return simpsons_sets[m - SIMPSONS_FIRST].parent ? simpsons_sets[m - SIMPSONS_FIRST].parent : simpsons_sets[m - SIMPSONS_FIRST].name;
}
const char *simpsons_title(simpsons_machine m) {
    return simpsons_is_machine(m) ? simpsons_sets[m - SIMPSONS_FIRST].desc : "";
}
int simpsons_machine_by_set(const char *set) {
    if (!set) return 0;
    for (size_t i = 0; i < simpsons_nsets; i++) {
        if (strcmp(simpsons_sets[i].name, set) == 0)
            return SIMPSONS_FIRST + (int)i;
    }
    return 0;
}
int simpsons_num_players(simpsons_machine m) {
    return (simpsons_is_machine(m) && simpsons_sets[m - SIMPSONS_FIRST].is_4p) ? 4 : 2;
}

int simpsons_zip_set_ok(simpsons_machine id, const uint8_t *zip, size_t zip_size) {
    if (!simpsons_is_machine(id)) return 0;
    s_zip_ent ents[128];
    int n = s_parse_zip(zip, zip_size, ents, 128);
    const simpsons_set_def_t *s = &simpsons_sets[id - SIMPSONS_FIRST];
    for (size_t i = 0; i < s->nroms; i++) {
        if (s_find_rom(ents, n, &s->roms[i]) < 0) return 0;
    }
    return 1;
}

int simpsons_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max) {
    int out = 0;
    /* Phase 20: 2-player character-select sets first, simpsons2p leading. */
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < simpsons_nsets && out < max; i++) {
            int id = SIMPSONS_FIRST + (int)i;
            int two = strncmp(simpsons_sets[i].name, "simpsons2p", 10) == 0;
            if ((pass == 0) != two) continue;
            if (simpsons_zip_set_ok(id, zip, zip_size)) ids[out++] = id;
        }
    return out;
}

/* ---- Lifecycle ---- */
simpsons_t *simpsons_create(simpsons_machine m) {
    if (!simpsons_is_machine(m)) return NULL;
    simpsons_t *b = (simpsons_t *)calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->machine = m;
    b->set_idx = m - SIMPSONS_FIRST;
    b->audio_rate = 48000;
    b->main_rom  = (uint8_t *)calloc(1, MAIN_ROM_SIZE);
    b->audio_rom = (uint8_t *)calloc(1, AUDIO_ROM_SIZE);
    b->tile_rom  = (uint8_t *)calloc(1, TILE_ROM_SIZE);
    b->spr_rom   = (uint8_t *)calloc(1, SPR_ROM_SIZE);
    b->snd_rom   = (uint8_t *)calloc(1, SND_ROM_SIZE);
    b->tile_dec  = (uint8_t *)calloc(1, (TILE_ROM_SIZE / 32u) * 64u);
    b->spr_dec   = (uint8_t *)calloc(1, (SPR_ROM_SIZE / 128u) * 256u);
    if (!b->main_rom || !b->audio_rom || !b->tile_rom || !b->spr_rom || !b->snd_rom || !b->tile_dec || !b->spr_dec) {
        simpsons_destroy(b);
        return NULL;
    }
    memset(b->default_ee, 0xff, sizeof(b->default_ee));
    er5911_init(&b->eeprom);
    konami_init(&b->maincpu, b, main_read, main_write, main_set_lines);
    b->zbus.read  = z80_mem_read;
    b->zbus.write = z80_mem_write;
    b->zbus.in    = z80_io_in;
    b->zbus.out   = z80_io_out;
    b->zbus.ctx   = b;
    b->z80.bus    = &b->zbus;
    ym2151_init(&b->ym, 3579545.0);
    k053260_init(&b->k260, b->snd_rom, SND_ROM_SIZE);
    return b;
}

void simpsons_destroy(simpsons_t *b) {
    if (!b) return;
    free(b->main_rom);
    free(b->audio_rom);
    free(b->tile_rom);
    free(b->spr_rom);
    free(b->snd_rom);
    free(b->tile_dec);
    free(b->spr_dec);
    free(b);
}

void simpsons_reset(simpsons_t *b) {
    memset(b->main_ram, 0, sizeof(b->main_ram));
    memset(b->extra_ram, 0, sizeof(b->extra_ram));
    memset(b->k109_ram, 0, sizeof(b->k109_ram));
    memset(b->k109_charrombank, 0, sizeof(b->k109_charrombank));
    b->k109_scrollctrl = 0;
    b->k109_addrmap = 0;
    b->k109_romsubbank = 0;
    b->k109_tileflip_enable = 0;
    b->k109_flipscreen = 0;
    b->k109_irq_enabled = 0;
    b->k109_rmrd = 0;

    memset(b->spriteram, 0, sizeof(b->spriteram));
    memset(b->k247_ram, 0, sizeof(b->k247_ram));
    memset(b->k246_regs, 0, sizeof(b->k246_regs));
    b->k246_objcha = 0;

    memset(b->k251_ram, 0, sizeof(b->k251_ram));
    k251_reset_indexes(b);

    memset(b->pal_ram, 0, sizeof(b->pal_ram));
    for (int i = 0; i < 2048; i++) update_palette_entry(b, i);

    b->main_bank = 0;
    b->palette_sel = 0;
    b->video_sel = 0;
    b->firq_enabled = 0;
    b->frames = 0;
    b->audio_r = b->audio_w = b->audio_count = 0;

    konami_set_irq(&b->maincpu, 0);
    konami_set_firq(&b->maincpu, 0);
    konami_set_nmi(&b->maincpu, 0);
    konami_reset(&b->maincpu);
    memset(b->z80_ram, 0, sizeof(b->z80_ram));
    b->audio_bank = 0;
    b->nmi_blocked = 0;
    b->sh1_accum = 0;
    b->z80_credit = 0.0;
    b->snd_phase = 0.0;
    ym2151_reset(&b->ym);
    k053260_reset(&b->k260);
    z80_reset(&b->z80);
    b->z80.nmi = 1; /* MAME: Z80 _NMI goes low at same time as reset */
}

simpsons_machine simpsons_machine_id(const simpsons_t *b) { return b->machine; }

int simpsons_load_zip_mem(simpsons_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    s_zip_ent ents[128];
    int nents = s_parse_zip(zip, zip_size, ents, 128);
    const simpsons_set_def_t *s = &simpsons_sets[b->set_idx];
    for (size_t i = 0; i < s->nroms; i++) {
        const simpsons_rom_entry_t *r = &s->roms[i];
        int ei = s_find_rom(ents, nents, r);
        if (ei < 0) {
            if (err && errlen) snprintf(err, errlen, "Missing ROM %s (crc %08x)", r->name, r->crc);
            return -1;
        }
        uint32_t total = r->length + r->cont_length;
        uint8_t *tmp = (uint8_t *)malloc(total);
        if (!tmp) return -1;
        if (s_extract_zip(zip, zip_size, &ents[ei], tmp) != 0) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "Failed to extract %s", r->name);
            return -1;
        }
        uint32_t got = (uint32_t)crc32(0, tmp, total);
        if (got != r->crc) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "CRC mismatch on %s", r->name);
            return -1;
        }

        uint8_t *dst = NULL;
        uint32_t cap = 0;
        switch (r->region) {
            case SIMP_REG_MAIN:  dst = b->main_rom;  cap = MAIN_ROM_SIZE; break;
            case SIMP_REG_AUDIO: dst = b->audio_rom; cap = AUDIO_ROM_SIZE; break;
            case SIMP_REG_TILES: dst = b->tile_rom;  cap = TILE_ROM_SIZE; break;
            case SIMP_REG_SPR:   dst = b->spr_rom;   cap = SPR_ROM_SIZE; break;
            case SIMP_REG_SND:   dst = b->snd_rom;   cap = SND_ROM_SIZE; break;
            case SIMP_REG_EEPR:  dst = b->default_ee; cap = 128u; break;
        }
        if (r->stride == 1) {
            if (r->offset + r->length <= cap)
                memcpy(dst + r->offset, tmp, r->length);
            if (r->cont_length && r->cont_offset + r->cont_length <= cap)
                memcpy(dst + r->cont_offset, tmp + r->length, r->cont_length);
        } else {
            /* ROM_LOAD32_WORD (stride=4) or ROM_LOAD64_WORD (stride=8): 2 bytes per stride */
            uint32_t words = r->length / 2u;
            for (uint32_t w = 0; w < words; w++) {
                uint32_t doff = r->offset + w * r->stride;
                if (doff + 1 < cap) {
                    dst[doff + 0] = tmp[w * 2 + 0];
                    dst[doff + 1] = tmp[w * 2 + 1];
                }
            }
        }
        free(tmp);
    }

    memcpy(b->eeprom.mem, b->default_ee, 128);
    decode_tiles(b);
    decode_sprites(b);
    snprintf(b->load_log, sizeof(b->load_log), "Loaded %s (%zu ROMs verified)", s->name, s->nroms);
    simpsons_reset(b);
    return 0;
}

int simpsons_load_zip(simpsons_t *b, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { if (err && errlen) snprintf(err, errlen, "Cannot open %s", path); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return -1; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    int rc = simpsons_load_zip_mem(b, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}

const char *simpsons_load_log(const simpsons_t *b) { return b->load_log; }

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

int simpsons_write_gamebin(const simpsons_t *b, FILE *out) {
    if (!b || !out) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    if (s_wr32le(out, (uint32_t)b->machine) != 0) return -1;
    if (s_write_zblob(out, b->main_rom,  MAIN_ROM_SIZE)  != 0) return -1;
    if (s_write_zblob(out, b->audio_rom, AUDIO_ROM_SIZE) != 0) return -1;
    if (s_write_zblob(out, b->tile_rom,  TILE_ROM_SIZE)  != 0) return -1;
    if (s_write_zblob(out, b->spr_rom,   SPR_ROM_SIZE)   != 0) return -1;
    if (s_write_zblob(out, b->snd_rom,   SND_ROM_SIZE)   != 0) return -1;
    if (fwrite(b->default_ee, 1, 128, out) != 128) return -1;
    return 0;
}

int simpsons_read_gamebin(simpsons_t *b, FILE *in) {
    if (!b || !in) return -1;
    char magic[4];
    uint32_t mid = 0;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (s_rd32le(in, &mid) != 0 || (int)mid != b->machine) return -1;
    if (s_read_zblob(in, b->main_rom,  MAIN_ROM_SIZE)  != 0) return -1;
    if (s_read_zblob(in, b->audio_rom, AUDIO_ROM_SIZE) != 0) return -1;
    if (s_read_zblob(in, b->tile_rom,  TILE_ROM_SIZE)  != 0) return -1;
    if (s_read_zblob(in, b->spr_rom,   SPR_ROM_SIZE)   != 0) return -1;
    if (s_read_zblob(in, b->snd_rom,   SND_ROM_SIZE)   != 0) return -1;
    if (fread(b->default_ee, 1, 128, in) != 128) return -1;
    memcpy(b->eeprom.mem, b->default_ee, 128);
    decode_tiles(b);
    decode_sprites(b);
    simpsons_reset(b);
    return 0;
}

void simpsons_set_controls(simpsons_t *b, const simpsons_controls *c) { b->ctrl = *c; }
const uint32_t *simpsons_pixels(const simpsons_t *b) { return b->pixels; }
const uint8_t *simpsons_nvram(const simpsons_t *b) { return b->eeprom.mem; }
void simpsons_set_nvram(simpsons_t *b, const uint8_t *data, size_t n) {
    if (data && n >= 128) memcpy(b->eeprom.mem, data, 128);
}

void simpsons_set_audio_rate(simpsons_t *b, int rate) { if (rate > 0) b->audio_rate = rate; }
int simpsons_audio_avail(const simpsons_t *b) { return b->audio_count; }
int simpsons_audio_take(simpsons_t *b, int16_t *out, int max) {
    int n = b->audio_count < max ? b->audio_count : max;
    for (int i = 0; i < n; i++) {
        out[i] = b->audio_ring[b->audio_r];
        b->audio_r = (b->audio_r + 1) & (AUDIO_RING_CAP - 1);
    }
    b->audio_count -= n;
    return n;
}
void simpsons_audio_drop(simpsons_t *b, int keep) {
    if (b->audio_count <= keep) return;
    int drop = b->audio_count - keep;
    b->audio_r = (b->audio_r + drop) & (AUDIO_RING_CAP - 1);
    b->audio_count = keep;
}

uint16_t simpsons_pc(const simpsons_t *b) { return b->maincpu.pc; }
uint8_t simpsons_peek_ram(const simpsons_t *b, uint16_t offset) { return b->main_ram[offset & 0x1fffu]; }
unsigned long simpsons_frames_run(const simpsons_t *b) { return b->frames; }

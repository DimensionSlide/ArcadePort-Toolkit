/* Sega Model 2 Original — Daytona USA (Phase 18)
   Derived from MAME 0.276 BSD-3-Clause model2.cpp, model2_v.cpp, segaic24.cpp
   (R. Belmont, Olivier Galibert, ElSemi, Angelo Salese). */

#include "arcadeport/boards/model2.h"
#include "arcadeport/boards/model2_3d.h"
#include "arcadeport/audio/multipcm.h"
#include "m68k_bus.h"
#include "m68k.h"
#include "arcadeport/i960.h"
#include "arcadeport/mb86233.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

enum {
    M2_REG_MAINCPU = 0,
    M2_REG_MAINDATA,
    M2_REG_COPRO_DATA,
    M2_REG_POLYGONS,
    M2_REG_TEXTURES,
    M2_REG_TGP_TABLES,
    M2_REG_SNDCPU,
    M2_REG_MPCM1,
    M2_REG_MPCM2,
    M2_REG_COUNT
};

enum {
    M2_LOAD_PLAIN = 0,
    M2_LOAD_16_SWAP,
    M2_LOAD_32_WORD,
    M2_LOAD_16_BYTE
};

typedef struct m2_rom_entry {
    int         region;
    int         stride;
    const char *name;
    uint32_t    offset;
    uint32_t    size;
    uint32_t    crc;
} m2_rom_entry;

typedef struct m2_set_desc {
    const char         *set;
    const char         *parent;
    const char         *title;
    const m2_rom_entry *roms;
    int                 nroms;
} m2_set_desc;

#include "daytona_sets.inc"

#define M2_NSETS ((int)(sizeof(g_daytona_sets) / sizeof(g_daytona_sets[0])))

static const uint32_t g_reg_sizes[M2_REG_COUNT] = {
    0x00200000u, /* MAINCPU   (2 MB)  */
    0x02000000u, /* MAINDATA  (32 MB) */
    0x00800000u, /* COPRO_DATA (8 MB) */
    0x01000000u, /* POLYGONS  (16 MB) */
    0x01000000u, /* TEXTURES  (16 MB) */
    0x00040000u, /* TGP_TABLES (256 KB) */
    0x000c0000u, /* SNDCPU    (768 KB) */
    0x00400000u, /* MPCM1     (4 MB)  */
    0x00400000u  /* MPCM2     (4 MB)  */
};

/* 16-entry u32 FIFO between i960 and MB86234 TGP */
typedef struct m2_fifo {
    uint32_t data[16];
    int      rpos, wpos, count;
} m2_fifo;

static inline void fifo_clear(m2_fifo *f) { f->rpos = f->wpos = f->count = 0; }
static inline int  fifo_empty(const m2_fifo *f) { return f->count == 0; }
static inline int  fifo_full(const m2_fifo *f)  { return f->count >= 16; }
static inline void fifo_push(m2_fifo *f, uint32_t v) {
    if (f->count < 16) {
        f->data[f->wpos] = v;
        f->wpos = (f->wpos + 1) & 15;
        f->count++;
    }
}
static inline uint32_t fifo_pop(m2_fifo *f) {
    if (f->count == 0) return 0;
    uint32_t v = f->data[f->rpos];
    f->rpos = (f->rpos + 1) & 15;
    f->count--;
    return v;
}

struct model2 {
    model2_machine machine;
    i960_t         maincpu;
    mb86233_t      tgp;

    /* ROM regions */
    uint8_t *rom[M2_REG_COUNT];

    /* Main board RAMs */
    uint8_t  mainram[0x00020000];   /* 0x00200000..0x0021ffff (128 KB) */
    uint8_t  workram[0x00100000];   /* 0x00500000..0x005fffff (1 MB)   */
    uint32_t bufferram[0x00020000 / 4]; /* 0x00900000..0x0091ffff (128 KB) */
    uint8_t  cpuctl[0x40];          /* 0x00e00000..0x00e00037 */
    uint8_t  backup1[MODEL2_NV_SIZE]; /* 0x01d00000..0x01d03fff (16 KB) */

    /* TGP coprocessor RAMs & state */
    uint32_t tgp_prog[0x1000];      /* 4K dwords */
    uint32_t tgp_ram0[0x0100];      /* 0x0000..0x00ff */
    uint32_t tgp_ram1[0x0200];      /* 0x0200..0x03ff */
    m2_fifo  fifo_in;               /* i960 -> TGP */
    m2_fifo  fifo_out;              /* TGP -> i960 */
    int      tgp_halted;
    int      main_halted;
    uint32_t coproctl;
    uint32_t coprocnt;
    uint32_t tgp_bank_reg;
    uint32_t sincos_base;
    uint32_t inv_base;
    uint32_t isqrt_base;
    uint32_t atan_base[4];

    /* Geometrizer state */
    uint32_t geoctl;
    uint32_t geocnt;
    uint32_t geo_write_addr;
    uint32_t geo_read_addr;
    uint32_t render_mode;
    uint32_t render_test_mode;
    uint32_t render_unk;
    uint32_t videocontrol;
    uint32_t zclip;

    /* IRQs & 4x 25 MHz timers */
    uint32_t intreq;
    uint32_t intena;
    uint32_t timervals[4];
    uint32_t timerorig[4];
    int      timerrun[4];

    /* System 24 2D tilemaps & Palette */
    uint16_t tile_ram[0x10000 / 2]; /* 64 KB */
    uint16_t char_ram[0x80000 / 2]; /* 512 KB */
    uint16_t palram[0x4000 / 2];    /* 8192 entries */
    uint32_t pal_rgb[8192];
    uint16_t colorxlat[0xc000 / 2]; /* 48 KB */
    uint16_t lumaram[0x10000 / 2];  /* 64 KB */
    uint16_t *textureram0;          /* 2 MB */
    uint16_t *textureram1;          /* 2 MB */
    uint16_t *fbvramA;              /* 512 KB */
    uint16_t *fbvramB;              /* 512 KB */

    /* I/O DPRAM (2 KB) & M2COMM stub */
    uint8_t  dpram[0x800];
    uint8_t  comm_share[0x4000];
    uint8_t  comm_cn, comm_fg;

    /* 3D Geometry Engine & Rasterizer */
    model2_3d_t *gpu;
    uint32_t last_tris;

    /* Sega Model 1 Sound Board (M68000 @ 10 MHz + 2x MultiPCM + i8251 UART) */
    uint8_t     snd_ram[0x10000];
    multipcm_t *mpcm[2];
    uint8_t     uart_rx[256];
    int         uart_rpos, uart_wpos, uart_count;
    int         audio_rate;
    double      audio_accum;
    int16_t     audio_ring[16384 * 2]; /* interleaved stereo */
    int         audio_rpos, audio_wpos, audio_count;
    int         snd_active;
    uint8_t  ym_addr, ym_ctrl, ym_status;
    uint16_t ym_ta_latch;
    uint8_t  ym_tb_latch;
    int32_t  ym_ta_cnt, ym_tb_cnt;

    /* Controls & output */
    model2_controls ctrl;
    uint32_t pixels[MODEL2_W * MODEL2_H];
    unsigned long frames_run;
};

static inline uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t rd16le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static inline void wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint32_t pal5bit(uint16_t v) {
    uint32_t c = v & 31u;
    return (c << 3) | (c >> 2);
}

/* ---- Set metadata ---- */
int model2_set_count(void) { return M2_NSETS; }
int model2_is_machine(int id) { return id >= MODEL2_FIRST && id < MODEL2_FIRST + M2_NSETS; }
const char *model2_set_name(model2_machine m) {
    int i = m - MODEL2_FIRST;
    return (i >= 0 && i < M2_NSETS) ? g_daytona_sets[i].set : "";
}
const char *model2_parent_name(model2_machine m) {
    int i = m - MODEL2_FIRST;
    return (i >= 0 && i < M2_NSETS) ? g_daytona_sets[i].parent : "";
}
const char *model2_title(model2_machine m) {
    int i = m - MODEL2_FIRST;
    return (i >= 0 && i < M2_NSETS) ? g_daytona_sets[i].title : "";
}
int model2_machine_by_set(const char *set) {
    if (!set) return 0;
    for (int i = 0; i < M2_NSETS; i++)
        if (strcmp(g_daytona_sets[i].set, set) == 0) return MODEL2_FIRST + i;
    return 0;
}

/* ---- TGP MB86234 Bus ---- */
static uint32_t tgp_prog_r(void *ctx, uint16_t a) {
    model2_t *b = (model2_t *)ctx;
    return b->tgp_prog[a & 0x0fffu];
}
static uint32_t tgp_data_r(void *ctx, uint16_t a) {
    model2_t *b = (model2_t *)ctx;
    if (a < 0x0100u) return b->tgp_ram0[a];
    if (a >= 0x0200u && a < 0x0400u) return b->tgp_ram1[a - 0x0200u];
    return 0;
}
static void tgp_data_w(void *ctx, uint16_t a, uint32_t v) {
    model2_t *b = (model2_t *)ctx;
    if (a < 0x0100u) b->tgp_ram0[a] = v;
    else if (a >= 0x0200u && a < 0x0400u) b->tgp_ram1[a - 0x0200u] = v;
}

static uint32_t tgp_table32(const model2_t *b, uint32_t idx) {
    const uint8_t *t = b->rom[M2_REG_TGP_TABLES];
    if (!t) return 0;
    return rd32le(t + ((idx & 0xffffu) << 2));
}

static uint32_t tgp_io_r(void *ctx, uint16_t a) {
    model2_t *b = (model2_t *)ctx;
    if (b->tgp_bank_reg & 0xc00000u) {
        uint32_t adr = (b->tgp_bank_reg & 0xff0000u) | a;
        if (adr & 0x800000u) {
            uint32_t mask = (g_reg_sizes[M2_REG_COPRO_DATA] >> 2) - 1u;
            return rd32le(b->rom[M2_REG_COPRO_DATA] + ((adr & mask) << 2));
        }
        if (adr & 0x400000u)
            return b->bufferram[adr & 0x7fffu];
        return 0;
    }
    if (a >= 0x20u && a <= 0x23u) {
        uint32_t ang = b->sincos_base + (uint32_t)(a - 0x20u) * 0x4000u;
        uint32_t index = ang & 0x3fffu;
        if (ang & 0x4000u) index ^= 0x3fffu;
        uint32_t res = tgp_table32(b, index);
        if (ang & 0x8000u) res ^= 0x80000000u;
        return res;
    }
    if (a >= 0x24u && a <= 0x27u) {
        uint8_t ie = (uint8_t)(0x88u - (b->atan_base[3] >> 23));
        int s0 = (b->atan_base[0] & 0x80000000u) != 0;
        int s1 = (b->atan_base[1] & 0x80000000u) != 0;
        int s2 = (b->atan_base[0] & 0x7fffffffu) <= (b->atan_base[1] & 0x7fffffffu);
        uint32_t im = b->atan_base[3] & 0x7fffffu;
        uint32_t index = (ie <= 0x17u) ? ((im | 0x800000u) >> ie) : 0u;
        if (index == 0x4000u) index = 0x3fffu;
        uint32_t res = tgp_table32(b, index | 0x4000u);
        if (s0 ^ s1 ^ s2) res >>= 16;
        if (s2) res += 0x4000u;
        if ((s0 && !s2) || (s1 && s2)) res += 0x8000u;
        return res & 0xffffu;
    }
    if (a == 0x28u || a == 0x29u) {
        uint32_t index = ((b->inv_base >> 9) & 0x3ffeu) | (a & 1u);
        uint32_t res = tgp_table32(b, index | 0x8000u);
        uint8_t bexp = (uint8_t)((b->inv_base >> 23) & 0xffu);
        uint8_t exp = (uint8_t)((res >> 23) + (0x7fu - bexp));
        res = (res & 0x807fffffu) | ((uint32_t)exp << 23);
        if (b->inv_base & 0x80000000u) res ^= 0x80000000u;
        return res;
    }
    if (a == 0x2au || a == 0x2bu) {
        uint32_t index = 0x2000u ^ (((b->isqrt_base >> 10) & 0x3ffeu) | (a & 1u));
        uint32_t res = tgp_table32(b, index | 0xc000u);
        uint8_t bexp = (uint8_t)((b->isqrt_base >> 24) & 0x7fu);
        uint8_t exp = (uint8_t)((res >> 23) + (0x3fu - bexp));
        res = (res & 0x807fffffu) | ((uint32_t)exp << 23);
        if (!(a & 1u)) res &= 0x7fffffffu;
        return res;
    }
    return 0;
}

static void tgp_io_w(void *ctx, uint16_t a, uint32_t v) {
    model2_t *b = (model2_t *)ctx;
    if (b->tgp_bank_reg & 0xc00000u) {
        uint32_t adr = (b->tgp_bank_reg & 0xff0000u) | a;
        if (adr & 0x400000u)
            b->bufferram[adr & 0x7fffu] = v;
        return;
    }
    if (a >= 0x20u && a <= 0x23u) b->sincos_base = v;
    else if (a >= 0x24u && a <= 0x27u) {
        b->atan_base[a - 0x24u] = v;
        mb86233_gpio0_w(&b->tgp, (b->atan_base[0] & 0x7fffffffu) <= (b->atan_base[1] & 0x7fffffffu));
    }
    else if (a == 0x28u || a == 0x29u) b->inv_base = v;
    else if (a == 0x2au || a == 0x2bu) b->isqrt_base = v;
}

static uint32_t tgp_rf_r(void *ctx, uint8_t a) {
    model2_t *b = (model2_t *)ctx;
    if (a == 1) {
        if (fifo_empty(&b->fifo_in)) {
            mb86233_stall(&b->tgp);
            b->tgp_halted = 1;
            b->tgp.icount = 0;
            return 0;
        }
        uint32_t v = fifo_pop(&b->fifo_in);
        b->main_halted = 0;
        return v;
    }
    return 0;
}

static void tgp_rf_w(void *ctx, uint8_t a, uint32_t v) {
    model2_t *b = (model2_t *)ctx;
    if (a == 2) {
        if (fifo_full(&b->fifo_out)) {
            mb86233_stall(&b->tgp);
            b->tgp_halted = 1;
            b->tgp.icount = 0;
            return;
        }
        fifo_push(&b->fifo_out, v);
        b->main_halted = 0;
    } else if (a == 3) {
        b->tgp_bank_reg = v;
    }
}

/* ---- i960 Bus ---- */
static void m2_irq_ack_w(model2_t *b, uint32_t data) {
    b->intreq &= data;
    uint32_t cleared = data ^ 0xffffffffu;
    static const int irq_type[12] = {
        I960_IRQ0, I960_IRQ1, I960_IRQ2, I960_IRQ2, I960_IRQ2, I960_IRQ2,
        I960_IRQ2, I960_IRQ2, I960_IRQ2, I960_IRQ2, I960_IRQ3, I960_IRQ3
    };
    for (int i = 0; i < 12; i++) {
        if (cleared & (1u << i))
            i960_set_irq(&b->maincpu, irq_type[i], 0);
    }
}


static void model1io_hle_sync(model2_t *b) {
    /* Model 1 I/O board DPRAM HLE (unverified against MAME until model1io.zip is present):
       IN0=dpram[0x08] (active-low), IN1=dpram[0x09], IN2=dpram[0x0a],
       ADC0..3=dpram[0x1a..0x1d] (steer, accel, brake), cmd=0x20, status=0x21. */
    uint8_t in0 = 0xffu;
    if (b->ctrl.coin)    in0 &= ~0x01u;
    if (b->ctrl.test)    in0 &= ~0x04u;
    if (b->ctrl.service) in0 &= ~0x08u;
    if (b->ctrl.start)   in0 &= ~0x10u;
    if (b->ctrl.vr[0])   in0 &= ~0x20u;
    if (b->ctrl.vr[1])   in0 &= ~0x40u;
    if (b->ctrl.vr[2])   in0 &= ~0x80u;

    /* Daytona gearbox encoding (model2.cpp daytona_gearbox_r):
       0(N)=0x70, 1=0x50, 2=0x60, 3=0x10, 4=0x20 */
    static const uint8_t gear_bits[5] = { 0x70u, 0x50u, 0x60u, 0x10u, 0x20u };
    int g = (b->ctrl.gear >= 0 && b->ctrl.gear <= 4) ? b->ctrl.gear : 0;
    uint8_t in1 = (uint8_t)(0x8fu | gear_bits[g]);
    if (b->ctrl.vr[3]) in1 &= ~0x01u;

    /* Verified from Daytona USA 0x21d960:
       dpram[0x08]=IN0, dpram[0x09]=IN1, dpram[0x0a]=IN2, dpram[0x0e]=board SW4..SW7 (all active-low).
       ADC channels steer/accel/brake mirrored in dpram[0x00..0x03] & [0x10..0x13]. */
    b->dpram[0x00] = b->ctrl.steer;
    b->dpram[0x01] = b->ctrl.accel;
    b->dpram[0x02] = b->ctrl.brake;
    b->dpram[0x03] = 0x00u;
    b->dpram[0x08] = in0;
    b->dpram[0x09] = in1;
    b->dpram[0x0a] = 0xffu;
    b->dpram[0x0b] = 0xffu;
    uint8_t sw = 0xffu;
    if (b->ctrl.test)    sw &= ~0x04u;
    if (b->ctrl.service) sw &= ~0x08u;
    b->dpram[0x0e] = sw;
    b->dpram[0x21] = 0x40u;
}


/* ---- Sega Model 1 Sound Board (segam1audio: M68000 + 2x MultiPCM + i8251 UART) ---- */
static void m1snd_uart_push(model2_t *b, uint8_t v) {
    if (b->uart_count < 256) {
        b->uart_rx[b->uart_wpos] = v;
        b->uart_wpos = (b->uart_wpos + 1) & 255;
        b->uart_count++;
    }
}

static uint16_t m1snd_r16(void *ctx, uint32_t addr) {
    model2_t *b = (model2_t *)ctx;
    addr &= 0x00ffffffu;
    if (addr < 0x040000u) {
        const uint8_t *p = b->rom[M2_REG_SNDCPU] + (addr & 0x3fffeu);
        return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    }
    if (addr >= 0x080000u && addr < 0x0a0000u) {
        const uint8_t *p = b->rom[M2_REG_SNDCPU] + 0x20000u + (addr & 0x1fffeu);
        return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    }
    if (addr >= 0xf00000u && addr < 0xf10000u) {
        const uint8_t *p = b->snd_ram + (addr & 0xfffeu);
        return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
    }
    if (addr >= 0xc20000u && addr < 0xc20004u) {
        if ((addr & 2u) == 0) {
            uint8_t v = 0;
            if (b->uart_count > 0) {
                v = b->uart_rx[b->uart_rpos];
                b->uart_rpos = (b->uart_rpos + 1) & 255;
                b->uart_count--;
            }
            if (b->uart_count == 0) m68k_set_irq(0);
            return v;
        }
        return (uint16_t)(0x05u | (b->uart_count > 0 ? 0x02u : 0x00u));
    }
    if (addr >= 0xc40000u && addr < 0xc40008u) return b->mpcm[0] ? multipcm_read(b->mpcm[0]) : 0;
    if (addr >= 0xc60000u && addr < 0xc60008u) return b->mpcm[1] ? multipcm_read(b->mpcm[1]) : 0;
    if (addr >= 0xd00000u && addr < 0xd00008u) return b->ym_status;
    return 0;
}

static void m1snd_w16(void *ctx, uint32_t addr, uint16_t val, uint32_t mask) {
    model2_t *b = (model2_t *)ctx;
    addr &= 0x00ffffffu;
    if (addr >= 0xf00000u && addr < 0xf10000u) {
        uint32_t off = addr & 0xfffeu;
        if (mask & 0xff00u) b->snd_ram[off]     = (uint8_t)(val >> 8);
        if (mask & 0x00ffu) b->snd_ram[off + 1] = (uint8_t)(val & 0xffu);
        return;
    }
    if (addr >= 0xc40000u && addr < 0xc40008u) {
        if ((mask & 0x00ffu) && b->mpcm[0]) multipcm_write(b->mpcm[0], (addr >> 1) & 3u, (uint8_t)(val & 0xffu));
        return;
    }
    if (addr >= 0xc50000u && addr < 0xc50002u) {
        if (b->mpcm[0]) multipcm_set_bank(b->mpcm[0], (uint8_t)(val & 3u));
        return;
    }
    if (addr >= 0xc60000u && addr < 0xc60008u) {
        if ((mask & 0x00ffu) && b->mpcm[1]) multipcm_write(b->mpcm[1], (addr >> 1) & 3u, (uint8_t)(val & 0xffu));
        return;
    }
    if (addr >= 0xc70000u && addr < 0xc70002u) {
        if (b->mpcm[1]) multipcm_set_bank(b->mpcm[1], (uint8_t)(val & 3u));
        return;
    }
    if (addr >= 0xd00000u && addr < 0xd00008u) {
        if (mask & 0x00ffu) {
            uint8_t d = (uint8_t)(val & 0xffu);
            if ((addr & 6u) == 0) {
                b->ym_addr = d;
            } else if ((addr & 6u) == 2u) {
                switch (b->ym_addr) {
                case 0x24: b->ym_ta_latch = (uint16_t)((b->ym_ta_latch & 3u) | ((uint16_t)d << 2)); break;
                case 0x25: b->ym_ta_latch = (uint16_t)((b->ym_ta_latch & 0x3fcu) | (d & 3u)); break;
                case 0x26: b->ym_tb_latch = d; break;
                case 0x27:
                    if (d & 0x10u) b->ym_status &= (uint8_t)~0x01u;
                    if (d & 0x20u) b->ym_status &= (uint8_t)~0x02u;
                    if ((d & 0x01u) && !(b->ym_ctrl & 0x01u))
                        b->ym_ta_cnt = (int32_t)(1024 - b->ym_ta_latch) * 144;
                    if ((d & 0x02u) && !(b->ym_ctrl & 0x02u))
                        b->ym_tb_cnt = (int32_t)(256 - b->ym_tb_latch) * 144 * 16;
                    b->ym_ctrl = d;
                    break;
                }
            }
        }
        return;
    }

}

static const m68k_bus_ops g_m1snd_bus = { m1snd_r16, m1snd_r16, m1snd_w16 };

static void m1snd_step_line(model2_t *b) {
    if (!b->snd_active) return;
    if (b->ym_ctrl & 0x01u) {
        b->ym_ta_cnt -= 328;
        if (b->ym_ta_cnt <= 0) {
            if (b->ym_ctrl & 0x04u) b->ym_status |= 0x01u;
            b->ym_ta_cnt += (int32_t)(1024 - b->ym_ta_latch) * 144;
            if (b->ym_ta_cnt <= 0) b->ym_ta_cnt = 144;
        }
    }
    if (b->ym_ctrl & 0x02u) {
        b->ym_tb_cnt -= 328;
        if (b->ym_tb_cnt <= 0) {
            if (b->ym_ctrl & 0x08u) b->ym_status |= 0x02u;
            b->ym_tb_cnt += (int32_t)(256 - b->ym_tb_latch) * 144 * 16;
            if (b->ym_tb_cnt <= 0) b->ym_tb_cnt = 144 * 16;
        }
    }
    m68k_bus_set(&g_m1snd_bus, b);
    if (b->uart_count > 0) m68k_set_irq(2);
    int rem = 410; /* 10 MHz / (57.524 Hz * 424 lines) ~= 410 cycles/line */
    while (rem > 0) {
        int used = m68k_execute(64);
        rem -= (used > 0 ? used : 8);
    }
}

static void m1snd_render_frame(model2_t *b) {
    if (!b->mpcm[0] || !b->mpcm[1]) return;
    int rate = (b->audio_rate > 0) ? b->audio_rate : 44100;
    b->audio_accum += (double)rate / MODEL2_FPS;
    int nf = (int)b->audio_accum;
    b->audio_accum -= (double)nf;
    if (nf <= 0) return;
    if (nf > 2048) nf = 2048;

    int32_t acc[2048 * 2];
    memset(acc, 0, (size_t)nf * 2u * sizeof(int32_t));
    multipcm_mix_s32(b->mpcm[0], acc, nf);
    multipcm_mix_s32(b->mpcm[1], acc, nf);

    for (int i = 0; i < nf; i++) {
        int32_t l = acc[i * 2 + 0] >> 1;
        int32_t r = acc[i * 2 + 1] >> 1;
        if (l > 32767) l = 32767; else if (l < -32768) l = -32768;
        if (r > 32767) r = 32767; else if (r < -32768) r = -32768;
        if (b->audio_count < 16384) {
            b->audio_ring[b->audio_wpos * 2 + 0] = (int16_t)l;
            b->audio_ring[b->audio_wpos * 2 + 1] = (int16_t)r;
            b->audio_wpos = (b->audio_wpos + 1) & 16383;
            b->audio_count++;
        }
    }
}

void model2_set_audio_rate(model2_t *b, int rate) {
    if (b && rate >= 8000 && rate <= 96000) b->audio_rate = rate;
}
int model2_audio_avail(const model2_t *b) { return b ? b->audio_count : 0; }
int model2_audio_take(model2_t *b, int16_t *out, int max_frames) {
    if (!b || !out || max_frames <= 0) return 0;
    int n = b->audio_count < max_frames ? b->audio_count : max_frames;
    for (int i = 0; i < n; i++) {
        out[i * 2 + 0] = b->audio_ring[b->audio_rpos * 2 + 0];
        out[i * 2 + 1] = b->audio_ring[b->audio_rpos * 2 + 1];
        b->audio_rpos = (b->audio_rpos + 1) & 16383;
    }
    b->audio_count -= n;
    return n;
}
void model2_audio_drop(model2_t *b, int keep_frames) {
    if (!b) return;
    if (keep_frames < 0) keep_frames = 0;
    while (b->audio_count > keep_frames) {
        b->audio_rpos = (b->audio_rpos + 1) & 16383;
        b->audio_count--;
    }
}

static uint32_t m2_r32_internal(model2_t *b, uint32_t addr, uint16_t *flags) {
    if (flags) *flags = 0;
    if (addr < 0x00200000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->rom[M2_REG_MAINCPU] + (addr & 0x001ffffcu));
    }
    if (addr >= 0x00200000u && addr < 0x00220000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->mainram + ((addr - 0x00200000u) & 0x1fffcu));
    }
    if (addr >= 0x00220000u && addr < 0x00240000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->rom[M2_REG_MAINCPU] + (0x20000u + ((addr - 0x00220000u) & 0x1fffcu)));
    }
    if (addr >= 0x00500000u && addr < 0x00600000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->workram + ((addr - 0x00500000u) & 0xffffcu));
    }
    if (addr >= 0x00800000u && addr < 0x00804000u) {
        uint32_t off = addr & 0x3ffcu;
        if (off == 0x2008u) return b->geo_write_addr;
        if (off == 0x3008u) return b->geo_read_addr;
        return 0;
    }
    if (addr >= 0x00884000u && addr < 0x00888000u) {
        if (fifo_empty(&b->fifo_out)) {
            i960_stall(&b->maincpu);
            b->main_halted = 1;
            b->maincpu.icount = 0;
            return 0;
        }
        uint32_t v = fifo_pop(&b->fifo_out);
        if (!(b->coproctl & 0x80000000u)) b->tgp_halted = 0;
        return v;
    }
    if (addr >= 0x00900000u && addr < 0x00980000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return b->bufferram[(addr & 0x1fffcu) >> 2];
    }
    if (addr >= 0x00980000u && addr < 0x00980040u) {
        uint32_t off = addr & 0x3cu;
        if (off == 0x00u) return b->coproctl;
        if (off == 0x04u) return 0xffffffffu; /* fifo_control_2o_r */
        if (off == 0x0cu) {
            uint32_t fn = b->render_mode ? ((b->frames_run & 1u) << 2) : ((b->frames_run & 2u) << 1);
            return fn | (b->videocontrol & 3u);
        }
        if (off >= 0x30u) {
            static const uint8_t id[16] = { 0,'T','A','H',0,'A','K','O',0,'Z','A','K',0,'M','T','K' };
            return rd32le(id + (off - 0x30u));
        }
        return 0;
    }
    if (addr >= 0x009c0000u && addr < 0x009d0000u) {
        return ((addr & 0xfffcu) == 0) ? 0x00050000u : 0xffffffffu;
    }
    if (addr >= 0x00e00000u && addr < 0x00e00038u)
        return rd32le(b->cpuctl + (addr - 0x00e00000u));
    if (addr == 0x00e80000u) return b->intreq;
    if (addr == 0x00e80004u) return b->intena;
    if (addr >= 0x00f00000u && addr < 0x00f00010u)
        return b->timervals[(addr >> 2) & 3u];
    if ((addr & 0xffe00000u) == 0x01000000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t lo = addr & 0x000fffffu;
        if (lo < 0x00020000u) {
            uint32_t idx = (lo & 0xfffcu) >> 1;
            return (uint32_t)b->tile_ram[idx] | ((uint32_t)b->tile_ram[idx + 1] << 16);
        }
        if (lo >= 0x00080000u) {
            uint32_t idx = ((lo - 0x00080000u) & 0x7fffcu) >> 1;
            return (uint32_t)b->char_ram[idx] | ((uint32_t)b->char_ram[idx + 1] << 16);
        }
        return 0;
    }
    if (addr >= 0x01800000u && addr < 0x01804000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = ((addr - 0x01800000u) & 0x3ffcu) >> 1;
        return (uint32_t)b->palram[idx] | ((uint32_t)b->palram[idx + 1] << 16);
    }
    if (addr >= 0x01810000u && addr < 0x0181c000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = ((addr - 0x01810000u) & 0xfffcu) >> 1;
        return (uint32_t)b->colorxlat[idx] | ((uint32_t)b->colorxlat[idx + 1] << 16);
    }
    if (addr >= 0x01a00000u && addr < 0x01a20000u) {
        uint32_t lo = addr & 0xffffu;
        if (lo < 0x4000u) return rd32le(b->comm_share + (lo & 0x3ffcu));
        if (lo == 0x4000u) return (uint32_t)(b->comm_cn | 0xfeu) | ((uint32_t)(b->comm_fg | 0xfeu) << 16);
        return 0;
    }
    if (addr >= 0x01c00000u && addr < 0x01c01000u) {
        uint32_t off = (addr - 0x01c00000u) >> 1;
        return (uint32_t)b->dpram[off & 0x7ffu] | ((uint32_t)b->dpram[(off + 1) & 0x7ffu] << 16);
    }
    if (addr >= 0x01c80000u && addr < 0x01c80004u) return 0x00050000u;
    if (addr >= 0x01d00000u && addr < 0x01d04000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->backup1 + ((addr - 0x01d00000u) & 0x3ffcu));
    }
    if (addr >= 0x02000000u && addr < 0x04000000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->rom[M2_REG_MAINDATA] + ((addr - 0x02000000u) & 0x01fffffcu));
    }
    if (addr >= 0x06000000u && addr < 0x07000000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return rd32le(b->rom[M2_REG_MAINDATA] + (0x01000000u + ((addr - 0x06000000u) & 0x00fffffcu)));
    }
    if (addr >= 0x10000000u && addr < 0x10200000u)
        return (b->render_unk << 14) | (b->render_mode << 2) | (b->render_test_mode << 0);
    if (addr >= 0x10400000u && addr < 0x10600000u) return 0;
    if (addr >= 0x11600000u && addr < 0x11680000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = ((addr - 0x11600000u) & 0x7fffcu) >> 1;
        return (uint32_t)b->fbvramA[idx] | ((uint32_t)b->fbvramA[idx + 1] << 16);
    }
    if (addr >= 0x11680000u && addr < 0x11700000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = ((addr - 0x11680000u) & 0x7fffcu) >> 1;
        return (uint32_t)b->fbvramB[idx] | ((uint32_t)b->fbvramB[idx + 1] << 16);
    }
    if (addr >= 0x12000000u && addr < 0x12400000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = (addr - 0x12000000u) >> 2;
        return (uint32_t)b->textureram0[idx & 0xfffffu];
    }
    if (addr >= 0x12400000u && addr < 0x12800000u) {
        if (flags) *flags = I960_FLAG_BURST;
        uint32_t idx = (addr - 0x12400000u) >> 2;
        return (uint32_t)b->textureram1[idx & 0xfffffu];
    }
    if (addr >= 0x12800000u && addr < 0x12820000u) {
        if (flags) *flags = I960_FLAG_BURST;
        return b->lumaram[((addr - 0x12800000u) >> 2) & 0x7fffu];
    }
    return 0;
}

static uint16_t m2_w32_internal(model2_t *b, uint32_t addr, uint32_t data, uint32_t mask) {
    if (addr < 0x00200000u) return I960_FLAG_BURST;
    if (addr >= 0x00200000u && addr < 0x00220000u) {
        uint32_t off = (addr - 0x00200000u) & 0x1fffcu;
        uint32_t cur = rd32le(b->mainram + off);
        wr32le(b->mainram + off, (cur & ~mask) | (data & mask));
        return I960_FLAG_BURST;
    }
    if (addr >= 0x00500000u && addr < 0x00600000u) {
        uint32_t off = (addr - 0x00500000u) & 0xffffcu;
        uint32_t cur = rd32le(b->workram + off);
        wr32le(b->workram + off, (cur & ~mask) | (data & mask));
        return I960_FLAG_BURST;
    }
    if (addr >= 0x00800000u && addr < 0x00804000u) {
        uint32_t off = addr & 0x3ffcu;
        if (off < 0x1000u) {
            uint32_t fn = (off >> 4) & 0x3fu;
            if (data & 0x80000000u) {
                uint32_t r = (data & 0x800fffffu) | (fn << 23);
                b->bufferram[(b->geo_write_addr & 0x1fffcu) >> 2] = r;
                b->geo_write_addr += 4;
            } else if ((off & 0xfu) == 0) {
                uint32_t r = (data & 0x000fffffu) | (fn << 23);
                if (fn == 1u) {
                    r |= ((off >> 10) & 3u) << 29; /* Eye Mode / center_sel (MAME model2.cpp:895) */
                }
                b->bufferram[(b->geo_write_addr & 0x1fffcu) >> 2] = r;
                b->geo_write_addr += 4;
            }
        } else if (off == 0x1008u) b->geo_write_addr = data & 0xfffffu;
        else if (off == 0x3008u) b->geo_read_addr = data & 0xfffffu;
        return 0;
    }
    if (addr >= 0x00804000u && addr < 0x00808000u) {
        if (b->geoctl & 0x80000000u) b->geocnt++;
        else {
            b->bufferram[(b->geo_write_addr & 0x1fffcu) >> 2] = data;
            b->geo_write_addr += 4;
        }
        return I960_FLAG_BURST;
    }
    if (addr >= 0x00880000u && addr < 0x00884000u) {
        if (fifo_full(&b->fifo_in)) {
            i960_stall(&b->maincpu);
            b->main_halted = 1;
            b->maincpu.icount = 0;
            return I960_FLAG_BURST;
        }
        uint32_t off = (addr - 0x00880000u) >> 2;
        uint32_t d = (data & 0x800fffffu) | (((off >> 2) & 0xffu) << 23);
        fifo_push(&b->fifo_in, d);
        if (!(b->coproctl & 0x80000000u)) b->tgp_halted = 0;
        return I960_FLAG_BURST;
    }
    if (addr >= 0x00884000u && addr < 0x00888000u) {
        if (b->coproctl & 0x80000000u) {
            b->tgp_prog[b->coprocnt & 0x0fffu] = data;
            b->coprocnt++;
        } else {
            if (fifo_full(&b->fifo_in)) {
                i960_stall(&b->maincpu);
                b->main_halted = 1;
                b->maincpu.icount = 0;
                return 0;
            }
            fifo_push(&b->fifo_in, data);
            b->tgp_halted = 0;
        }
        return 0;
    }
    if (addr >= 0x00900000u && addr < 0x00980000u) {
        uint32_t idx = (addr & 0x1fffcu) >> 2;
        b->bufferram[idx] = (b->bufferram[idx] & ~mask) | (data & mask);
        return I960_FLAG_BURST;
    }
    if (addr >= 0x00980000u && addr < 0x00980040u) {
        uint32_t off = addr & 0x3cu;
        if (off == 0x00u) {
            uint32_t nv = (b->coproctl & ~mask) | (data & mask);
            if ((nv ^ b->coproctl) == 0x80000000u) {
                if (nv & 0x80000000u) {
                    b->coprocnt = 0;
                    b->tgp_halted = 1;
                } else {
                    mb86233_reset(&b->tgp);
                    b->tgp_halted = 0;
                }
            }
            b->coproctl = nv;
        } else if (off == 0x08u) {
            if ((data ^ b->geoctl) == 0x80000000u && (data & 0x80000000u)) b->geocnt = 0;
            b->geoctl = data;
        } else if (off == 0x0cu) {
            b->videocontrol = (b->videocontrol & ~mask) | (data & mask);
        }
        return 0;
    }
    if (addr >= 0x00e00000u && addr < 0x00e00038u) {
        uint32_t off = (addr - 0x00e00000u) & 0x3cu;
        uint32_t cur = rd32le(b->cpuctl + off);
        wr32le(b->cpuctl + off, (cur & ~mask) | (data & mask));
        return 0;
    }
    if (addr == 0x00e80000u) { m2_irq_ack_w(b, data); return 0; }
    if (addr == 0x00e80004u) { b->intena = (b->intena & ~mask) | (data & mask); return 0; }
    if (addr >= 0x00f00000u && addr < 0x00f00010u) {
        int tn = (int)((addr >> 2) & 3u);
        b->timervals[tn] = (b->timervals[tn] & ~mask) | (data & mask);
        b->timerorig[tn] = b->timervals[tn];
        b->timerrun[tn] = 1;
        return 0;
    }
    if ((addr & 0xffe00000u) == 0x01000000u) {
        uint32_t lo = addr & 0x000fffffu;
        if (lo < 0x00020000u) {
            uint32_t idx = (lo & 0xfffcu) >> 1;
            if (mask & 0x0000ffffu) b->tile_ram[idx] = (uint16_t)((b->tile_ram[idx] & ~(uint16_t)mask) | (uint16_t)(data & mask));
            if (mask & 0xffff0000u) b->tile_ram[idx + 1] = (uint16_t)((b->tile_ram[idx + 1] & ~(uint16_t)(mask >> 16)) | (uint16_t)((data & mask) >> 16));
        } else if (lo == 0x00040000u && (mask & 0xffffu)) {
            if (b->gpu) model2_3d_set_xoffset(b->gpu, (int16_t)(84 + (int16_t)(data & 0xffffu)));
        } else if (lo == 0x00060000u && (mask & 0xffffu)) {
            if (b->gpu) model2_3d_set_yoffset(b->gpu, (int16_t)(130 + (int16_t)(data & 0xffffu)));
        } else if (lo >= 0x00080000u) {
            uint32_t idx = ((lo - 0x00080000u) & 0x7fffcu) >> 1;
            if (mask & 0x0000ffffu) b->char_ram[idx] = (uint16_t)((b->char_ram[idx] & ~(uint16_t)mask) | (uint16_t)(data & mask));
            if (mask & 0xffff0000u) b->char_ram[idx + 1] = (uint16_t)((b->char_ram[idx + 1] & ~(uint16_t)(mask >> 16)) | (uint16_t)((data & mask) >> 16));
        }
        return I960_FLAG_BURST;
    }
    if (addr >= 0x01800000u && addr < 0x01804000u) {
        uint32_t idx = ((addr - 0x01800000u) & 0x3ffcu) >> 1;
        if (mask & 0x0000ffffu) {
            uint16_t c = (uint16_t)((b->palram[idx] & ~(uint16_t)mask) | (uint16_t)(data & mask));
            b->palram[idx] = c;
            b->pal_rgb[idx] = 0xff000000u | (pal5bit(c) << 16) | (pal5bit(c >> 5) << 8) | pal5bit(c >> 10);
        }
        if (mask & 0xffff0000u) {
            uint16_t c = (uint16_t)((b->palram[idx + 1] & ~(uint16_t)(mask >> 16)) | (uint16_t)((data & mask) >> 16));
            b->palram[idx + 1] = c;
            b->pal_rgb[idx + 1] = 0xff000000u | (pal5bit(c) << 16) | (pal5bit(c >> 5) << 8) | pal5bit(c >> 10);
        }
        return I960_FLAG_BURST;
    }
    if (addr >= 0x01810000u && addr < 0x0181c000u) {
        uint32_t idx = ((addr - 0x01810000u) & 0xfffcu) >> 1;
        if (mask & 0x0000ffffu) b->colorxlat[idx] = (uint16_t)((b->colorxlat[idx] & ~(uint16_t)mask) | (uint16_t)(data & mask));
        if (mask & 0xffff0000u) b->colorxlat[idx + 1] = (uint16_t)((b->colorxlat[idx + 1] & ~(uint16_t)(mask >> 16)) | (uint16_t)((data & mask) >> 16));
        return I960_FLAG_BURST;
    }
    if (addr == 0x0181c000u) { b->zclip = data; if (b->gpu) model2_3d_set_zclip(b->gpu, data); return 0; }
    if (addr >= 0x01a00000u && addr < 0x01a20000u) {
        uint32_t lo = addr & 0xffffu;
        if (lo < 0x4000u) {
            uint32_t off = lo & 0x3ffcu;
            uint32_t cur = rd32le(b->comm_share + off);
            wr32le(b->comm_share + off, (cur & ~mask) | (data & mask));
        } else if (lo == 0x4000u) {
        if (lo == 0x4000u) { if (mask & 0xffu) { b->comm_cn = (uint8_t)(data & 1u); if (b->comm_cn) { memset(b->comm_share, 0, sizeof(b->comm_share)); b->comm_share[0] = 0xffu; } } if (mask & 0xff0000u) b->comm_fg = (uint8_t)((data >> 16) & 1u); }
            if (mask & 0xff0000u) b->comm_fg = (uint8_t)(data >> 16);
        }
        return I960_FLAG_BURST;
    }
    if (addr >= 0x01c00000u && addr < 0x01c01000u) {
        uint32_t off = (addr - 0x01c00000u) >> 1;
        if (mask & 0xffu) {
            uint8_t v = (uint8_t)data;
            b->dpram[off & 0x7ffu] = v;
            /* Minimal model1io DPRAM HLE (unverified against MAME until model1io.zip is present) */
            if ((off & 0x7ffu) == 0x20u) { b->dpram[0x20u] = 0x00u; model1io_hle_sync(b); } /* model1io HLE: cmd done */
        }
        if (mask & 0xff0000u) b->dpram[(off + 1) & 0x7ffu] = (uint8_t)(data >> 16);
        return 0;
    }
    if (addr == 0x01c80000u || addr == 0x009c0000u) {
        if (mask & 0xffu) m1snd_uart_push(b, (uint8_t)(data & 0xffu));
        return 0;
    }
    if (addr >= 0x01d00000u && addr < 0x01d04000u) {
        uint32_t off = (addr - 0x01d00000u) & 0x3ffcu;
        uint32_t cur = rd32le(b->backup1 + off);
        wr32le(b->backup1 + off, (cur & ~mask) | (data & mask));
        return I960_FLAG_BURST;
    }
    if (addr >= 0x10000000u && addr < 0x10200000u) {
        b->render_test_mode = data & 1u;
        b->render_mode = (data >> 2) & 1u;
        b->render_unk = (data >> 14) & 1u;
        return 0;
    }
    if (addr >= 0x11600000u && addr < 0x11680000u) {
        uint32_t idx = ((addr - 0x11600000u) & 0x7fffcu) >> 1;
        if (mask & 0x0000ffffu) b->fbvramA[idx] = (uint16_t)data;
        if (mask & 0xffff0000u) b->fbvramA[idx + 1] = (uint16_t)(data >> 16);
        return I960_FLAG_BURST;
    }
    if (addr >= 0x11680000u && addr < 0x11700000u) {
        uint32_t idx = ((addr - 0x11680000u) & 0x7fffcu) >> 1;
        if (mask & 0x0000ffffu) b->fbvramB[idx] = (uint16_t)data;
        if (mask & 0xffff0000u) b->fbvramB[idx + 1] = (uint16_t)(data >> 16);
        return I960_FLAG_BURST;
    }
    if (addr >= 0x12000000u && addr < 0x12400000u) {
        uint32_t idx = ((addr - 0x12000000u) & 0x1ffffcu) >> 2;
        if (mask & 0xffffu) b->textureram0[idx] = (uint16_t)(data & 0xffffu);
        return I960_FLAG_BURST;
    }
    if (addr >= 0x12400000u && addr < 0x12800000u) {
        uint32_t idx = ((addr - 0x12400000u) & 0x1ffffcu) >> 2;
        if (mask & 0xffffu) b->textureram1[idx] = (uint16_t)(data & 0xffffu);
        return I960_FLAG_BURST;
    }
    if (addr >= 0x12800000u && addr < 0x12820000u) {
        uint32_t idx = ((addr - 0x12800000u) >> 2) & 0x7fffu;
        if (mask & 0xffffu) b->lumaram[idx] = (uint16_t)((b->lumaram[idx] & ~(uint16_t)mask) | (uint16_t)(data & mask));
        return I960_FLAG_BURST;
    }
    return 0;
}

static uint8_t  bus_r8(void *ctx, uint32_t a)  {
    uint32_t v = m2_r32_internal((model2_t *)ctx, a & ~3u, NULL);
    return (uint8_t)(v >> ((a & 3u) * 8u));
}
static uint16_t bus_r16(void *ctx, uint32_t a) {
    uint32_t v = m2_r32_internal((model2_t *)ctx, a & ~3u, NULL);
    return (uint16_t)(v >> ((a & 2u) * 8u));
}
static uint32_t bus_r32(void *ctx, uint32_t a) { return m2_r32_internal((model2_t *)ctx, a & ~3u, NULL); }
static uint32_t bus_r32_flags(void *ctx, uint32_t a, uint16_t *fl) { return m2_r32_internal((model2_t *)ctx, a & ~3u, fl); }
static void bus_w8(void *ctx, uint32_t a, uint8_t v) {
    uint32_t sh = (a & 3u) * 8u;
    m2_w32_internal((model2_t *)ctx, a & ~3u, (uint32_t)v << sh, 0xffu << sh);
}
static void bus_w16(void *ctx, uint32_t a, uint16_t v) {
    uint32_t sh = (a & 2u) * 8u;
    m2_w32_internal((model2_t *)ctx, a & ~3u, (uint32_t)v << sh, 0xffffu << sh);
}
static void bus_w32(void *ctx, uint32_t a, uint32_t v) { m2_w32_internal((model2_t *)ctx, a & ~3u, v, 0xffffffffu); }
static uint16_t bus_w32_flags(void *ctx, uint32_t a, uint32_t v) { return m2_w32_internal((model2_t *)ctx, a & ~3u, v, 0xffffffffu); }

/* ---- System 24 2D Tilemap Renderer (faithful to MAME segaic24.cpp::draw_common) ---- */
static inline void draw_s24_span(model2_t *b, int layer_idx, int tpri,
                                 int y, int x0, int x1, int hs, int vs,
                                 const uint16_t *mrow, int win) {
    if (x0 < 0) x0 = 0;
    if (x1 > MODEL2_W) x1 = MODEL2_W;
    if (x0 >= x1) return;
    int base_off = layer_idx * 0x1000;
    int sy = (y + vs) & 511;
    int ty = sy >> 3;
    int py = sy & 7;
    uint32_t *dst = &b->pixels[y * MODEL2_W];
    for (int x = x0; x < x1; x++) {
        if (mrow) {
            uint16_t mw = mrow[x >> 7];
            if (win) mw = (uint16_t)~mw;
            if (mw & (0x8000u >> ((x & 127) >> 3))) continue;
        }
        int sx = (x - hs) & 511;
        int tx = sx >> 3;
        int px = sx & 7;
        uint16_t tv = b->tile_ram[base_off + ty * 64 + tx];
        int cat = (tv & 0x8000u) ? 1 : 0;
        if (cat != tpri) continue;
        uint32_t code = tv & 0x3fffu;
        uint32_t pal  = (tv >> 7) & 0xffu;
        uint16_t w = b->char_ram[code * 16u + py * 2u + (px >> 2)];
        uint32_t pix = (w >> (12 - (px & 3) * 4)) & 15u;
        if (pix == 0) continue;
        dst[x] = b->pal_rgb[(pal * 16u + pix) & 8191u];
    }
}

static void draw_s24_layer(model2_t *b, int layer_idx, int tpri) {
    uint16_t hscr_r = b->tile_ram[0x5000 + layer_idx];
    uint16_t vscr_r = b->tile_ram[0x5004 + layer_idx];
    uint16_t ctrl   = b->tile_ram[0x5004 + (layer_idx & 2)];
    if (vscr_r & 0x8000u) return; /* bit 15 = layer disable */

    if (ctrl & 0x6000u) {
        /* Special window/scroll modes (MAME segaic24.cpp:365-451) */
        if (layer_idx & 1) return;
        int mode = (ctrl & 0x6000u) >> 13;
        int vs = (int)(vscr_r & 0x1ffu);
        if (hscr_r & 0x8000u) {
            const uint16_t *hscrtb = &b->tile_ram[0x4000 + layer_idx * 0x200];
            if (mode == 1) {
                int v = (int)((uint16_t)(-(int)vscr_r) & 0x1ffu);
                int base_l = layer_idx;
                if (!(((uint16_t)(-(int)vscr_r)) & 0x200u)) base_l ^= 1;
                for (int y = 0; y < MODEL2_H; y++) {
                    int l1 = (y >= v) ? (base_l ^ 1) : base_l;
                    int h = (int)(hscrtb[y] & 0x1ffu);
                    draw_s24_span(b, l1, tpri, y, 0, MODEL2_W, h, vs, NULL, 0);
                }
            } else { /* mode 2 or 3 */
                for (int y = 0; y < MODEL2_H; y++) {
                    uint16_t hr = hscrtb[y];
                    int h = (int)(hr & 0x1ffu);
                    int l1 = layer_idx;
                    if (!(hr & 0x200u)) l1 ^= 1;
                    draw_s24_span(b, l1,     tpri, y, 0, h,        h, vs, NULL, 0);
                    draw_s24_span(b, l1 ^ 1, tpri, y, h, MODEL2_W, h, vs, NULL, 0);
                }
            }
        } else {
            int hs = (int)(hscr_r & 0x1ffu);
            if (mode == 1) {
                int v = (int)((uint16_t)(-(int)vscr_r) & 0x1ffu);
                int base_l = layer_idx;
                if (!(((uint16_t)(-(int)vscr_r)) & 0x200u)) base_l ^= 1;
                for (int y = 0; y < MODEL2_H; y++) {
                    int l1 = (y >= v) ? (base_l ^ 1) : base_l;
                    draw_s24_span(b, l1, tpri, y, 0, MODEL2_W, hs, vs, NULL, 0);
                }
            } else { /* mode 2 or 3 */
                int h = (int)(hscr_r & 0x1ffu);
                int base_l = layer_idx;
                if (!(hscr_r & 0x200u)) base_l ^= 1;
                for (int y = 0; y < MODEL2_H; y++) {
                    draw_s24_span(b, base_l,     tpri, y, 0, h,        hs, vs, NULL, 0);
                    draw_s24_span(b, base_l ^ 1, tpri, y, h, MODEL2_W, hs, vs, NULL, 0);
                }
            }
        }
        return;
    }

    int hscr = (int)(hscr_r & 0x1ffu);
    int vscr = (int)(vscr_r & 0x1ffu);
    const uint16_t *hscrtb = (hscr_r & 0x8000u) ? &b->tile_ram[0x4000 + layer_idx * 0x200] : NULL;
    const uint16_t *mask_base = &b->tile_ram[(layer_idx & 2) ? 0x6800 : 0x6000];
    int win = layer_idx & 1;

    for (int y = 0; y < MODEL2_H; y++) {
        int hs = hscrtb ? (int)(hscrtb[y] & 0x1ffu) : hscr;
        draw_s24_span(b, layer_idx, tpri, y, 0, MODEL2_W, hs, vscr, mask_base + y * 4, win);
    }
}

static void render_frame(model2_t *b) {
    uint32_t bg = b->pal_rgb[0] ? b->pal_rgb[0] : 0xff000000u;
    for (int i = 0; i < MODEL2_W * MODEL2_H; i++) b->pixels[i] = bg;
    for (int l = 3; l >= 0; l--) draw_s24_layer(b, l, 0);
    if (b->gpu) b->last_tris = model2_3d_render_frame(b->gpu, b->geo_read_addr, b->pixels, MODEL2_W, MODEL2_H);
    for (int l = 3; l >= 0; l--) draw_s24_layer(b, l, 1);
}

/* ---- Timers & Frame Stepping ---- */
static void step_timers(model2_t *b, uint32_t cyc) {
    for (int t = 0; t < 4; t++) {
        if (!b->timerrun[t]) continue;
        if (b->timervals[t] <= cyc) {
            b->timervals[t] = 0xfffffu;
            b->timerrun[t] = 0;
            int bit = t + 2;
            b->intreq |= (1u << bit);
            if (b->intena & (1u << bit))
                i960_set_irq(&b->maincpu, I960_IRQ2, 1);
        } else {
            b->timervals[t] -= cyc;
        }
    }
}

static void run_slice(model2_t *b, int i960_cyc) {
    int rem = i960_cyc;
    while (rem > 0) {
        int chunk = rem > 128 ? 128 : rem;
        int ran = 0;
        if (!b->main_halted) {
            ran = i960_run(&b->maincpu, chunk);
            if (ran <= 0) ran = chunk;
        } else {
            ran = chunk;
        }
        step_timers(b, (uint32_t)ran);
        if (!b->tgp_halted) {
            int tcyc = (ran * 16 + 24) / 25;
            if (tcyc < 1) tcyc = 1;
            mb86233_run(&b->tgp, tcyc);
        }
        rem -= ran;
    }
}

void model2_frame(model2_t *b) {
    const int cyc_per_line = 1025;
    for (int line = 0; line < 424; line++) {
        if (line == 0) {
            b->intreq |= (1u << 10);
            if (b->intena & (1u << 10))
                i960_set_irq(&b->maincpu, I960_IRQ3, 1);
        } else if (line == 384) {
            b->intreq |= (1u << 0);
            if (b->intena & (1u << 0))
                i960_set_irq(&b->maincpu, I960_IRQ0, 1);
        }
        run_slice(b, cyc_per_line);
        m1snd_step_line(b);
    }
    m1snd_render_frame(b);
    render_frame(b);
    b->frames_run++;
}

/* ---- Lifecycle ---- */
model2_t *model2_create(model2_machine m) {
    if (!model2_is_machine(m)) return NULL;
    model2_t *b = (model2_t *)calloc(1, sizeof(model2_t));
    if (!b) return NULL;
    b->machine = m;
    for (int i = 0; i < M2_REG_COUNT; i++) {
        b->rom[i] = (uint8_t *)calloc(1, g_reg_sizes[i]);
        if (!b->rom[i]) { model2_destroy(b); return NULL; }
    }
    b->textureram0 = (uint16_t *)calloc(1, 0x200000);
    b->textureram1 = (uint16_t *)calloc(1, 0x200000);
    b->fbvramA     = (uint16_t *)calloc(1, 0x080000);
    b->fbvramB     = (uint16_t *)calloc(1, 0x080000);
    if (!b->textureram0 || !b->textureram1 || !b->fbvramA || !b->fbvramB) {
        model2_destroy(b);
        return NULL;
    }
    memset(b->backup1, 0xff, sizeof(b->backup1));
    {
        /* Pre-seed clean LINK ID: SINGLE cabinet header (primary + backup copy at 0x00 / 0x80)
           so fresh launches boot directly into 3D Attract Mode instead of NETWORK CHECKING.
           Overridden automatically whenever a saved .nv file is loaded via model2_set_nvram(). */
        /* Per-set LINK ID: SINGLE 128-byte headers produced by each set's own Test Menu.
           daytona93 has no LINK ID option and boots cleanly from blank 0xff factory init. */
        static const uint8_t k_nv_daytona[128] = {
            0x53, 0x45, 0x47, 0x41, 0x40, 0x82, 0x02, 0x00, 0xba, 0x7a, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x01, 0x01, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00, 0x00, 0x00,
            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x02, 0x02, 0x14, 0x1c, 0x00, 0x01, 0x00, 0x01, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00
        };
        static const uint8_t k_nv_daytonase[128] = {
            0x53, 0x45, 0x47, 0x41, 0x40, 0x82, 0x03, 0x00, 0xd8, 0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x01, 0x01, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00,
            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x02, 0x02, 0x14, 0x1c, 0x00, 0x01, 0x00, 0x01, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00
        };
        static const uint8_t k_nv_daytonas[128] = {
            0x53, 0x45, 0x47, 0x41, 0x40, 0x82, 0x04, 0x00, 0x6e, 0xa5, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x01, 0x01, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00,
            0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x02, 0x02, 0x14, 0x1c, 0x00, 0x01, 0x00, 0x01, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00
        };
        const char *sname = model2_set_name(m);
        const uint8_t *hdr = NULL;
        if (strcmp(sname, "daytona") == 0)        hdr = k_nv_daytona;
        else if (strcmp(sname, "daytonase") == 0) hdr = k_nv_daytonase;
        else if (strcmp(sname, "daytonas") == 0)  hdr = k_nv_daytonas;
        if (hdr) {
            memcpy(b->backup1 + 0x00, hdr, 128);
            memcpy(b->backup1 + 0x80, hdr, 128);
        }
    }

    i960_bus ibus = { b, bus_r8, bus_r16, bus_r32, bus_r32_flags, bus_r32,
                      bus_w8, bus_w16, bus_w32, bus_w32_flags, NULL };
    i960_init(&b->maincpu, &ibus);

    mb86233_bus tbus = { b, tgp_prog_r, tgp_data_r, tgp_data_w,
                         tgp_io_r, tgp_io_w, tgp_rf_r, tgp_rf_w };
    mb86233_init(&b->tgp, &tbus);
    {
        model2_3d_mem_t mem;
        mem.bufferram      = b->bufferram;
        mem.polygons_rom   = (const uint32_t *)b->rom[M2_REG_POLYGONS];
        mem.polygons_bytes = g_reg_sizes[M2_REG_POLYGONS];
        mem.textures_rom   = (const uint16_t *)b->rom[M2_REG_TEXTURES];
        mem.textures_bytes = g_reg_sizes[M2_REG_TEXTURES];
        mem.textureram0    = (const uint32_t *)b->textureram0;
        mem.textureram1    = (const uint32_t *)b->textureram1;
        mem.palram         = b->palram;
        mem.colorxlat      = b->colorxlat;
        mem.lumaram        = b->lumaram;
        b->gpu = model2_3d_create(&mem);
    }
    b->mpcm[0] = multipcm_create(b->rom[M2_REG_MPCM1], g_reg_sizes[M2_REG_MPCM1], 10000000u);
    b->mpcm[1] = multipcm_create(b->rom[M2_REG_MPCM2], g_reg_sizes[M2_REG_MPCM2], 10000000u);
    b->audio_rate = 44100;
    return b;
}

void model2_destroy(model2_t *b) {
    if (!b) return;
    for (int i = 0; i < M2_REG_COUNT; i++) free(b->rom[i]);
    free(b->textureram0);
    free(b->textureram1);
    free(b->fbvramA);
    if (b->gpu) model2_3d_destroy(b->gpu);
    if (b->mpcm[0]) multipcm_destroy(b->mpcm[0]);
    if (b->mpcm[1]) multipcm_destroy(b->mpcm[1]);
    free(b->fbvramB);
    free(b);
}

void model2_reset(model2_t *b) {
    b->intreq = b->intena = 0;
    b->coproctl = b->coprocnt = 0;
    b->geoctl = b->geocnt = 0;
    b->geo_write_addr = b->geo_read_addr = 0;
    b->render_mode = b->render_test_mode = b->render_unk = 0;
    b->videocontrol = 0;
    for (int i = 0; i < 4; i++) { b->timervals[i] = 0xfffffu; b->timerrun[i] = 0; }
    for (int i = 0; i < (int)(0x20000 / 4); i++) b->bufferram[i] = 0x07800f0fu;
    fifo_clear(&b->fifo_in);
    fifo_clear(&b->fifo_out);
    b->tgp_halted = 1;
    b->main_halted = 0;
    memset(b->dpram, 0, sizeof(b->dpram));
    b->dpram[0x20] = 0x00; /* model1io HLE: idle */
    b->dpram[0x21] = 0x40; /* model1io HLE: ready (bit 6) */
    model1io_hle_sync(b);
    b->frames_run = 0;
    i960_reset(&b->maincpu);
    mb86233_reset(&b->tgp);
    if (b->gpu) model2_3d_reset(b->gpu);
    memset(b->snd_ram, 0, sizeof(b->snd_ram));
    b->uart_rpos = b->uart_wpos = b->uart_count = 0;
    b->ym_addr = b->ym_ctrl = b->ym_status = 0;
    b->ym_ta_latch = 0; b->ym_tb_latch = 0; b->ym_ta_cnt = b->ym_tb_cnt = 0;
    b->audio_rpos = b->audio_wpos = b->audio_count = 0;
    b->audio_accum = 0.0;
    if (b->mpcm[0]) multipcm_reset(b->mpcm[0]);
    if (b->mpcm[1]) multipcm_reset(b->mpcm[1]);
    /* Start M68000 only if a valid sound ROM is loaded (reset SP != 0) */
    b->snd_active = (b->rom[M2_REG_SNDCPU][0] || b->rom[M2_REG_SNDCPU][1] ||
                     b->rom[M2_REG_SNDCPU][2] || b->rom[M2_REG_SNDCPU][3]) ? 1 : 0;
    if (b->snd_active) {
        m68k_bus_set(&g_m1snd_bus, b);
        m68k_init();
        m68k_set_cpu_type(M68K_CPU_TYPE_68000);
        m68k_pulse_reset();
    }
}

model2_machine model2_machine_id(const model2_t *b) { return b->machine; }
void model2_set_controls(model2_t *b, const model2_controls *c) { if (c) b->ctrl = *c; }
const uint32_t *model2_pixels(const model2_t *b) { return b->pixels; }
const uint8_t *model2_nvram(const model2_t *b) { return b->backup1; }
void model2_set_nvram(model2_t *b, const uint8_t *data, size_t n) {
    const char *sname;
    uint8_t expect_ver = 0;
    if (!b || !data) return;
    if (n < 128 || memcmp(data, "SEGA", 4) != 0) return; /* ignore uninitialized/foreign .nv */
    sname = model2_set_name(b->machine);
    if (strcmp(sname, "daytona") == 0)        expect_ver = 0x02;
    else if (strcmp(sname, "daytonase") == 0) expect_ver = 0x03;
    else if (strcmp(sname, "daytonas") == 0)  expect_ver = 0x04;
    if (expect_ver) {
        /* Reject .nv from another Daytona set or non-SINGLE cabinet (would hang at NETWORK CHECKING). */
        if (data[6] != expect_ver || data[0x30] != 0x02) return;
    } else {
        /* daytona93: reject .nv from daytona/daytonase/daytonas */
        if (data[6] == 0x02 || data[6] == 0x03 || data[6] == 0x04) return;
    }
    if (n > sizeof(b->backup1)) n = sizeof(b->backup1);
    memcpy(b->backup1, data, n);
}
uint32_t model2_pc(const model2_t *b) { return b->maincpu.IP; }
uint32_t model2_tgp_pc(const model2_t *b) { return b->tgp.pc; }
uint32_t model2_peek_workram32(const model2_t *b, uint32_t offset) {
    return rd32le(b->workram + (offset & 0xffffcu));
}
unsigned long model2_frames_run(const model2_t *b) { return b->frames_run; }

/* ---- Self-contained ZIP reader (zlib) ---- */
typedef struct {
    char     name[128];
    uint32_t crc, comp_sz, uncomp_sz, lfh_off;
    uint16_t method;
} m2_zip_ent;

static int m2_parse_zip(const uint8_t *z, size_t zn, m2_zip_ent *ents, int max_ents) {
    if (zn < 22) return 0;
    size_t eocd = zn - 22;
    size_t min_off = zn > 65557 ? zn - 65557 : 0;
    while (eocd > min_off && !(z[eocd] == 0x50 && z[eocd+1] == 0x4b && z[eocd+2] == 0x05 && z[eocd+3] == 0x06))
        eocd--;
    if (!(z[eocd] == 0x50 && z[eocd+1] == 0x4b && z[eocd+2] == 0x05 && z[eocd+3] == 0x06)) return 0;
    uint16_t nent = rd16le(z + eocd + 10);
    uint32_t cdoff = rd32le(z + eocd + 16);
    size_t p = cdoff;
    int out = 0;
    for (int i = 0; i < nent && out < max_ents && p + 46 <= zn; i++) {
        if (!(z[p] == 0x50 && z[p+1] == 0x4b && z[p+2] == 0x01 && z[p+3] == 0x02)) break;
        uint16_t method = rd16le(z + p + 10);
        uint32_t crc    = rd32le(z + p + 16);
        uint32_t csz    = rd32le(z + p + 20);
        uint32_t usz    = rd32le(z + p + 24);
        uint16_t nlen   = rd16le(z + p + 28);
        uint16_t elen   = rd16le(z + p + 30);
        uint16_t clen   = rd16le(z + p + 32);
        uint32_t lfh    = rd32le(z + p + 42);
        if (p + 46 + nlen > zn) break;
        const char *fn = (const char *)(z + p + 46);
        const char *base = fn;
        for (uint16_t k = 0; k < nlen; k++) if (fn[k] == '/' || fn[k] == '\\') base = fn + k + 1;
        size_t blen = (size_t)((fn + nlen) - base);
        if (blen > 0 && blen < sizeof(ents[out].name)) {
            memcpy(ents[out].name, base, blen);
            ents[out].name[blen] = 0;
            ents[out].crc = crc; ents[out].comp_sz = csz; ents[out].uncomp_sz = usz;
            ents[out].lfh_off = lfh; ents[out].method = method;
            out++;
        }
        p += 46u + nlen + elen + clen;
    }
    return out;
}

static int m2_extract_zip(const uint8_t *z, size_t zn, const m2_zip_ent *e, uint8_t *dst) {
    if (e->lfh_off + 30 > zn) return -1;
    uint16_t nlen = rd16le(z + e->lfh_off + 26);
    uint16_t elen = rd16le(z + e->lfh_off + 28);
    size_t doff = e->lfh_off + 30u + nlen + elen;
    if (doff + e->comp_sz > zn) return -1;
    if (e->method == 0) {
        if (e->comp_sz != e->uncomp_sz) return -1;
        memcpy(dst, z + doff, e->uncomp_sz);
        return 0;
    }
    if (e->method == 8) {
        z_stream zs;
        memset(&zs, 0, sizeof zs);
        zs.next_in = (Bytef *)(z + doff);
        zs.avail_in = e->comp_sz;
        zs.next_out = dst;
        zs.avail_out = e->uncomp_sz;
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return -1;
        int rc = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        return (rc == Z_STREAM_END && zs.total_out == e->uncomp_sz) ? 0 : -1;
    }
    return -1;
}

static int m2_find_rom(const m2_zip_ent *ents, int nents, const m2_rom_entry *r) {
    for (int i = 0; i < nents; i++)
        if (ents[i].uncomp_sz == r->size && ents[i].crc == r->crc) return i;
    return -1;
}

int model2_zip_set_ok(model2_machine id, const uint8_t *zip, size_t zip_size) {
    if (!model2_is_machine(id) || !zip) return 0;
    m2_zip_ent ents[128];
    int n = m2_parse_zip(zip, zip_size, ents, 128);
    const m2_set_desc *sd = &g_daytona_sets[id - MODEL2_FIRST];
    for (int i = 0; i < sd->nroms; i++)
        if (m2_find_rom(ents, n, &sd->roms[i]) < 0) return 0;
    return 1;
}

int model2_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max) {
    int out = 0;
    for (int i = 0; i < M2_NSETS && out < max; i++)
        if (model2_zip_set_ok(MODEL2_FIRST + i, zip, zip_size)) ids[out++] = MODEL2_FIRST + i;
    return out;
}

int model2_load_zip_mem(model2_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    m2_zip_ent ents[128];
    int nents = m2_parse_zip(zip, zip_size, ents, 128);
    const m2_set_desc *sd = &g_daytona_sets[b->machine - MODEL2_FIRST];
    for (int i = 0; i < sd->nroms; i++) {
        const m2_rom_entry *r = &sd->roms[i];
        int ei = m2_find_rom(ents, nents, r);
        if (ei < 0) {
            if (err && errlen) snprintf(err, errlen, "missing ROM %s (crc %08x, size %u)", r->name, r->crc, r->size);
            return -1;
        }
        uint8_t *tmp = (uint8_t *)malloc(r->size);
        if (!tmp) return -1;
        if (m2_extract_zip(zip, zip_size, &ents[ei], tmp) != 0) {
            free(tmp);
            if (err && errlen) snprintf(err, errlen, "extract failed: %s", r->name);
            return -1;
        }
        uint8_t *dst = b->rom[r->region];
        uint32_t rsz = g_reg_sizes[r->region];
        if (r->stride == M2_LOAD_PLAIN) {
            if (r->offset + r->size <= rsz) memcpy(dst + r->offset, tmp, r->size);
        } else if (r->stride == M2_LOAD_16_SWAP) {
            for (uint32_t k = 0; k + 1 < r->size && r->offset + k + 1 < rsz; k += 2) {
                dst[r->offset + k]     = tmp[k + 1];
                dst[r->offset + k + 1] = tmp[k];
            }
        } else if (r->stride == M2_LOAD_32_WORD) {
            for (uint32_t k = 0; k + 1 < r->size && r->offset + k * 2 + 1 < rsz; k += 2) {
                dst[r->offset + k * 2]     = tmp[k];
                dst[r->offset + k * 2 + 1] = tmp[k + 1];
            }
        } else if (r->stride == M2_LOAD_16_BYTE) {
            for (uint32_t k = 0; k < r->size && r->offset + k * 2 < rsz; k++)
                dst[r->offset + k * 2] = tmp[k];
        }
        free(tmp);
    }
    /* Data ROM mirrors (MAME ROM_COPY of main_data). The later Daytona sets carry a
       512 KB ROM at 0x800000 and mirror that 1 MB block (ROM + 512 KB blank) over
       0x900000..0xffffff. daytona93 carries a full 1 MB ROM at 0x800000 and leaves
       0x900000 blank, mirroring that blank block instead. Only mirror when the upper
       half of the 0x800000 block is empty, which is exactly the 512 KB case. */
    {
        int upper_used = 0;
        for (uint32_t k = 0x880000u; k < 0x900000u; k++)
            if (b->rom[M2_REG_MAINDATA][k]) { upper_used = 1; break; }
        if (!upper_used)
            for (uint32_t off = 0x900000u; off <= 0xf00000u; off += 0x100000u)
                memcpy(b->rom[M2_REG_MAINDATA] + off, b->rom[M2_REG_MAINDATA] + 0x800000u, 0x100000u);
    }
    model2_reset(b);
    return 0;
}

int model2_load_zip(model2_t *b, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { if (err && errlen) snprintf(err, errlen, "cannot open %s", path); return -1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return -1; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return -1; }
    fclose(f);
    int rc = model2_load_zip_mem(b, buf, (size_t)sz, err, errlen);
    free(buf);
    return rc;
}

const char *model2_load_log(const model2_t *b) { (void)b; return ""; }

static int m2_wr32le(FILE *f, uint32_t v) {
    uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    return fwrite(b, 1, 4, f) == 4 ? 0 : -1;
}
static int m2_rd32le(FILE *f, uint32_t *v) {
    uint8_t b[4];
    if (fread(b, 1, 4, f) != 4) return -1;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return 0;
}
static int m2_write_zblob(FILE *f, const uint8_t *src, uint32_t len) {
    uLongf zmax = compressBound(len);
    uint8_t *z = (uint8_t *)malloc((size_t)zmax);
    if (!z) return -1;
    uLongf zlen = zmax;
    int rc = (compress2(z, &zlen, src, len, 6) == Z_OK) ? 0 : -1;
    if (rc == 0 && (m2_wr32le(f, len) != 0 || m2_wr32le(f, (uint32_t)zlen) != 0 ||
                    fwrite(z, 1, (size_t)zlen, f) != (size_t)zlen)) rc = -1;
    free(z);
    return rc;
}
static int m2_read_zblob(FILE *f, uint8_t *dst, uint32_t max_len) {
    uint32_t raw_len = 0, z_len = 0;
    if (m2_rd32le(f, &raw_len) != 0 || m2_rd32le(f, &z_len) != 0 ||
        raw_len > max_len || z_len > max_len + 65536u) return -1;
    uint8_t *z = (uint8_t *)malloc(z_len);
    if (!z) return -1;
    if (fread(z, 1, z_len, f) != z_len) { free(z); return -1; }
    uLongf out_len = raw_len;
    int rc = (uncompress(dst, &out_len, z, z_len) == Z_OK && out_len == raw_len) ? 0 : -1;
    free(z);
    return rc;
}

int model2_write_gamebin(const model2_t *b, FILE *out) {
    if (!b || !out) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    if (m2_wr32le(out, (uint32_t)b->machine) != 0) return -1;
    for (int i = 0; i < M2_REG_COUNT; i++) {
        if (m2_write_zblob(out, b->rom[i], g_reg_sizes[i]) != 0) return -1;
    }
    return 0;
}

int model2_read_gamebin(model2_t *b, FILE *in) {
    if (!b || !in) return -1;
    char magic[4];
    uint32_t mid = 0;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (m2_rd32le(in, &mid) != 0 || (int)mid != b->machine) return -1;
    for (int i = 0; i < M2_REG_COUNT; i++) {
        if (m2_read_zblob(in, b->rom[i], g_reg_sizes[i]) != 0) return -1;
    }
    model2_reset(b);
    return 0;
}

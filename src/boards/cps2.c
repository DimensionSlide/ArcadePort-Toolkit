#include <stdio.h>
/* Capcom CPS-2 board: 68000 (Musashi, MIT), Z80 + QSound HLE, CPS-2
   decryption (key from the user's zip), CPS-A/B video, 93C46 EEPROM.
   Hardware behaviour follows the BSD-3-Clause MAME CPS-2 driver, used as a
   reference. Bring your own files: no ROM or key data lives here. */
#include "arcadeport/boards/cps2.h"
#include "arcadeport/boards/qsound_hle.h"
#include "arcadeport/eeprom93.h"
#include "arcadeport/z80.h"
#include "cps2crypt.h"
#include "m68k.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define ROM_SIZE 0x400000u
#define GFX_SIZE 0xc00000u
#define GFX_SIZE_DDSOM 0x1800000u /* ddsom: 24 MB graphics */
#define QS_SIZE 0x400000u
#define Z80_ROM_SIZE 0x28000u
#define Z80_ROM_MAX 0x50000u  /* ddsom has a second sound ROM (dd2.02) */
#define GFXRAM_WORDS 0x18000
#define OBJ_WORDS 0x1000
#define AUDIO_Q 16384

typedef struct romdef { const char *name; uint8_t region; uint32_t offset, size, crc; uint8_t step; } romdef;
/* region: 0 maincpu (word-interleaved bytes), 1 gfx (64-bit interleave), 2 audiocpu, 3 qsound, 4 key */

#define SP_MAX 160

struct cps2 {
    cps2_machine id;
    int dead;                 /* dead/Phoenix board: object output at fffff0 */
    uint8_t *rom, *opcodes;   /* encrypted program and decrypted opcode image (big-endian bytes) */
    uint32_t rom_loaded;
    uint8_t *gfx;             /* unshuffled graphics */
    uint8_t *gfx_raw;         /* gfx as loaded, before the unshuffle (for gamebin) */
    uint8_t *qsrom;
    uint8_t *zrom;            /* Z80 region */
    uint32_t gfx_size;        /* bytes in the gfx region: 0xc00000, ddsom 0x1800000 */
    uint32_t zrom_size;       /* bytes in the Z80 region: 0x28000, ddsom 0x50000 */
    uint8_t key[20];
    int have_key;

    /* decoded tiles: one byte per pixel (pen 0..15) */
    uint8_t *t8a, *t8b, *t16, *t32;
    uint32_t n8, n16, n32;

    uint16_t ram[0x8000];
    uint16_t extra[0x2000];
    uint16_t output[6];
    uint16_t objram1[OBJ_WORDS], objram2[OBJ_WORDS], objbuf[OBJ_WORDS];
    int objram_bank;
    uint16_t cps_a[0x20], cps_b[0x20];
    uint16_t gfxram[GFXRAM_WORDS];
    uint8_t qram[0x1000];
    uint16_t pri_ctrl;
    int scanline1, scanline2, scancalls;

    z80_t z80;
    z80_bus zbus;
    uint8_t zram2[0x1000];
    int zbank;
    int z80_reset;
    double z80_debt, z80_irq_acc;
    int z80_irq_hold;

    ee93_t ee;
    qsound_hle_t *qs;
    cps2_controls ctl;

    uint32_t pal[0xc00];
    uint32_t pixels[CPS2_W * CPS2_H];
    uint16_t line_col[3][1024];   /* per-pixel colour index of each scroll layer on one line */
    uint8_t line_grp[3][1024];
    uint8_t line_opq[3][1024];
    uint8_t spr_col[1024];
    uint8_t spr_pri[1024];
    uint8_t spr_on[1024];

    /* audio: native 24038 Hz stereo -> 44100 Hz stereo */
    int16_t aq[AUDIO_Q * 2];
    int aq_head, aq_count;
    double rs_pos;
    int16_t rs_prev[2], rs_cur[2];
    int rs_primed;
    double snd_acc;

    char log[8192];
    size_t log_len;
    int loaded;

    /* Phase 9: optional No Spell-Pause (D&D only). sp_site[i] is the byte
       offset in 'opcodes' of the 16-bit immediate of a spell routine's
       "move.b #1,<flag>(a5)" that freezes every object (see below). */
    uint32_t sp_site[SP_MAX];
    int sp_n, sp_on, sp_flag;
};

static cps2_t *g_cur; /* Musashi is a single global CPU */

/* ------------------------------------------------------------ helpers */

static void blog(cps2_t *b, const char *fmt, ...) {
    va_list ap;
    int n;
    if (b->log_len >= sizeof b->log - 1) return;
    va_start(ap, fmt);
    n = vsnprintf(b->log + b->log_len, sizeof b->log - b->log_len, fmt, ap);
    va_end(ap);
    if (n > 0) b->log_len += (size_t)n;
    if (b->log_len >= sizeof b->log) b->log_len = sizeof b->log - 1;
}
const char *cps2_load_log(const cps2_t *b) { return b->log; }

int cps2_is_machine(int id) { return id >= CPS2_AVSP && id <= CPS2_LAST; }
int cps2_is_dd(cps2_machine m) { return (int)m >= CPS2_DDSOM && (int)m <= CPS2_LAST; }


static const char *const set_names[] = { "avsp", "avspu", "avspj", "avspa", "avsph", "avspd" };
static const char *const set_titles[] = {
    "Alien vs. Predator (Europe)", "Alien vs. Predator (USA)", "Alien vs. Predator (Japan)",
    "Alien vs. Predator (Asia)", "Alien vs. Predator (Hispanic)", "Alien vs. Predator (Phoenix Edition)"
};
cps2_machine cps2_machine_id(const cps2_t *b) { return b->id; }

/* ROM tables: CRCs from the MAME definitions (0.276 / 0.289 agree). */
static const romdef common_roms[] = {
    { "avp.05d", 0, 0x100000, 0x80000, 0xfbfb5d7a, 2 },
    { "avp.06",  0, 0x180000, 0x80000, 0x190b817f, 2 },
    { "avp.13m", 1, 0,        0x200000, 0x8f8b5ae4, 8 },
    { "avp.15m", 1, 2,        0x200000, 0xb00280df, 8 },
    { "avp.17m", 1, 4,        0x200000, 0x94403195, 8 },
    { "avp.19m", 1, 6,        0x200000, 0xe1981245, 8 },
    { "avp.14m", 1, 0x800000, 0x100000, 0x39933b1e, 8 },
    { "avp.16m", 1, 0x800002, 0x100000, 0x85412860, 8 },
    { "avp.18m", 1, 0x800004, 0x100000, 0x2e2beb06, 8 },
    { "avp.20m", 1, 0x800006, 0x100000, 0xe4798d1a, 8 },
    { "avp.01",  2, 0,        0x20000,  0x2d3b4220, 1 },
    { "avp.11m", 3, 0,        0x200000, 0x83499817, 1 },
    { "avp.12m", 3, 0x200000, 0x200000, 0xf4110d49, 1 },
};
/* per set: folder ("" = root), program ROM names, key */
typedef struct setdef { const char *dir, *p3, *p4, *p6, *key; uint32_t c3, c4, c6, ck; } setdef;
static const setdef sets[6] = {
    { "",      "avpe.03d",  "avpe.04d",  NULL,     "avsp.key",    0x774334a9, 0x7fa83769, 0, 0xe69fa35b },
    { "avspu", "avpu.03d",  "avpu.04d",  NULL,     "avspu.key",   0x42757950, 0x5abcdee6, 0, 0x4e68e346 },
    { "avspj", "avpj.03d",  "avpj.04d",  NULL,     "avspj.key",   0x49799119, 0x8cd2bba8, 0, 0x3d5ccc08 },
    { "avspa", "avpa.03d",  "avpa.04d",  NULL,     "avspa.key",   0x6c1c1858, 0x94f50b0c, 0, 0x728efc00 },
    { "avsph", "avph.03d",  "avph.04d",  NULL,     "avsph.key",   0x3e440447, 0xaf6fc82f, 0, 0xcae7b680 },
    { "avspd", "avped.03d", "avped.04d", "avpd.06", "phoenix.key", 0x66aa8aad, 0x579306c2, 0x63094539, 0x2cf772b0 },
};

/* Phase 8: D&D sets. Each ROM is found by CRC, because merged zips keep shared
   ROMs under another clone folder, sometimes under another name. Generated from
   the MAME set definitions and the owner's merged zips; no ROM data here. */
typedef struct ddrom { const char *name; uint8_t region; uint32_t offset, size, crc; } ddrom;
typedef struct ddset { const char *name, *title; int first, count, game; } ddset;
static const ddrom dd_roms[] = {
    { "dd2e.03e", 0, 0x000000, 0x080000, 0x449361af }, /* dd2e.03e */
    { "dd2e.04e", 0, 0x080000, 0x080000, 0x5b7052b6 }, /* dd2e.04e */
    { "dd2e.05e", 0, 0x100000, 0x080000, 0x788d5f60 }, /* dd2e.05e */
    { "dd2e.06e", 0, 0x180000, 0x080000, 0xe0807e1e }, /* dd2e.06e */
    { "dd2e.07", 0, 0x200000, 0x080000, 0xbb777a02 }, /* dd2e.07 */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsom.key", 4, 0x000000, 0x000014, 0x541e425d }, /* ddsom.key */
    { "ddsoma/dd2a.03g", 0, 0x000000, 0x080000, 0x0b4fec22 }, /* dd2a.03g */
    { "ddsoma/dd2a.04g", 0, 0x080000, 0x080000, 0x055b7019 }, /* dd2a.04g */
    { "ddsoma/dd2.05g", 0, 0x100000, 0x080000, 0x5eb1991c }, /* dd2.05g */
    { "ddsoma/dd2.06g", 0, 0x180000, 0x080000, 0xc26b5e55 }, /* dd2.06g */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsoma/ddsoma.key", 4, 0x000000, 0x000014, 0x8c3cc560 }, /* ddsoma.key */
    { "ddsomar1/dd2a.03c", 0, 0x000000, 0x080000, 0x17162039 }, /* dd2a.03c */
    { "ddsomar1/dd2a.04c", 0, 0x080000, 0x080000, 0x950bec38 }, /* dd2a.04c */
    { "ddsomar1/dd2a.05c", 0, 0x100000, 0x080000, 0xfa298eba }, /* dd2a.05c */
    { "ddsomar1/dd2a.06c", 0, 0x180000, 0x080000, 0x28f75b35 }, /* dd2a.06c */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsoma/ddsoma.key", 4, 0x000000, 0x000014, 0x8c3cc560 }, /* ddsoma.key */
    { "ddsomb/dd2b.03a", 0, 0x000000, 0x080000, 0xe8ce7fbb }, /* dd2b.03a */
    { "ddsomb/dd2b.04a", 0, 0x080000, 0x080000, 0x6b679664 }, /* dd2b.04a */
    { "ddsomb/dd2b.05a", 0, 0x100000, 0x080000, 0x9b2534eb }, /* dd2b.05a */
    { "ddsomb/dd2b.06a", 0, 0x180000, 0x080000, 0x3b21ba59 }, /* dd2b.06a */
    { "ddsomb/dd2b.07", 0, 0x200000, 0x080000, 0xfce2558d }, /* dd2b.07 */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomb/ddsomb.key", 4, 0x000000, 0x000014, 0x00b4cc49 }, /* ddsomb.key */
    { "ddsomh/dd2h.03a", 0, 0x000000, 0x080000, 0xe472c9f3 }, /* dd2h.03a */
    { "ddsomh/dd2h.04a", 0, 0x080000, 0x080000, 0x315a7706 }, /* dd2h.04a */
    { "ddsomb/dd2b.05a", 0, 0x100000, 0x080000, 0x9b2534eb }, /* dd2h.05a */
    { "ddsomb/dd2b.06a", 0, 0x180000, 0x080000, 0x3b21ba59 }, /* dd2h.06a */
    { "ddsomb/dd2b.07", 0, 0x200000, 0x080000, 0xfce2558d }, /* dd2h.07a */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomh/ddsomh.key", 4, 0x000000, 0x000014, 0xcaf6b540 }, /* ddsomh.key */
    { "ddsomj/dd2j.03g", 0, 0x000000, 0x080000, 0xe6c8c985 }, /* dd2j.03g */
    { "ddsomj/dd2j.04g", 0, 0x080000, 0x080000, 0x8386c0bd }, /* dd2j.04g */
    { "ddsoma/dd2.05g", 0, 0x100000, 0x080000, 0x5eb1991c }, /* dd2.05g */
    { "ddsoma/dd2.06g", 0, 0x180000, 0x080000, 0xc26b5e55 }, /* dd2.06g */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomj/ddsomj.key", 4, 0x000000, 0x000014, 0xd8dadb22 }, /* ddsomj.key */
    { "ddsomjr1/dd2j.03e", 0, 0x000000, 0x080000, 0xb2fd4a24 }, /* dd2j.03e */
    { "ddsomjr1/dd2j.04e", 0, 0x080000, 0x080000, 0x3a68c310 }, /* dd2j.04e */
    { "ddsomjr1/dd2.05e", 0, 0x100000, 0x080000, 0xaa56f42f }, /* dd2.05e */
    { "ddsomjr1/dd2.06e", 0, 0x180000, 0x080000, 0x2f8cd040 }, /* dd2.06e */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomj/ddsomj.key", 4, 0x000000, 0x000014, 0xd8dadb22 }, /* ddsomj.key */
    { "ddsomjr2/dd2j.03b", 0, 0x000000, 0x080000, 0x965d74e5 }, /* dd2j.03b */
    { "ddsomjr2/dd2j.04b", 0, 0x080000, 0x080000, 0x958eb8f3 }, /* dd2j.04b */
    { "ddsomjr2/dd2.05b", 0, 0x100000, 0x080000, 0xd38571ca }, /* dd2.05b */
    { "ddsomjr2/dd2.06b", 0, 0x180000, 0x080000, 0x6d5a3bbb }, /* dd2.06b */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomj/ddsomj.key", 4, 0x000000, 0x000014, 0xd8dadb22 }, /* ddsomj.key */
    { "ddsomr1/dd2e.03d", 0, 0x000000, 0x080000, 0x6c084ab5 }, /* dd2e.03d */
    { "ddsomr1/dd2e.04d", 0, 0x080000, 0x080000, 0x9b94a947 }, /* dd2e.04d */
    { "ddsomr1/dd2e.05d", 0, 0x100000, 0x080000, 0x5d6a63c6 }, /* dd2e.05d */
    { "ddsomr1/dd2e.06d", 0, 0x180000, 0x080000, 0x31bde8ee }, /* dd2e.06d */
    { "dd2e.07", 0, 0x200000, 0x080000, 0xbb777a02 }, /* dd2e.07 */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsom.key", 4, 0x000000, 0x000014, 0x541e425d }, /* ddsom.key */
    { "ddsomr2/dd2e.03b", 0, 0x000000, 0x080000, 0xcd2deb66 }, /* dd2e.03b */
    { "ddsomr2/dd2e.04b", 0, 0x080000, 0x080000, 0xbfee43cc }, /* dd2e.04b */
    { "ddsomr2/dd2e.05b", 0, 0x100000, 0x080000, 0x049ab19d }, /* dd2e.05b */
    { "ddsomr2/dd2e.06b", 0, 0x180000, 0x080000, 0x3994fb8b }, /* dd2e.06b */
    { "dd2e.07", 0, 0x200000, 0x080000, 0xbb777a02 }, /* dd2e.07 */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsom.key", 4, 0x000000, 0x000014, 0x541e425d }, /* ddsom.key */
    { "ddsomr3/dd2e.03a", 0, 0x000000, 0x080000, 0x6de67678 }, /* dd2e.03a */
    { "ddsomr3/dd2e.04a", 0, 0x080000, 0x080000, 0x0e45739a }, /* dd2e.04a */
    { "ddsomr3/dd2e.05a", 0, 0x100000, 0x080000, 0x3dce8025 }, /* dd2e.05a */
    { "ddsomr3/dd2e.06a", 0, 0x180000, 0x080000, 0x51bafbef }, /* dd2e.06a */
    { "dd2e.07", 0, 0x200000, 0x080000, 0xbb777a02 }, /* dd2e.07 */
    { "dd2e.08", 0, 0x280000, 0x080000, 0x30970890 }, /* dd2e.08 */
    { "dd2e.09", 0, 0x300000, 0x080000, 0x99e2194d }, /* dd2e.09 */
    { "dd2e.10", 0, 0x380000, 0x080000, 0xe198805e }, /* dd2e.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsom.key", 4, 0x000000, 0x000014, 0x541e425d }, /* ddsom.key */
    { "ddsomu/dd2u.03g", 0, 0x000000, 0x080000, 0xfb089b39 }, /* dd2u.03g */
    { "ddsomu/dd2u.04g", 0, 0x080000, 0x080000, 0xcd432b73 }, /* dd2u.04g */
    { "ddsoma/dd2.05g", 0, 0x100000, 0x080000, 0x5eb1991c }, /* dd2.05g */
    { "ddsoma/dd2.06g", 0, 0x180000, 0x080000, 0xc26b5e55 }, /* dd2.06g */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomu/ddsomu.key", 4, 0x000000, 0x000014, 0x09ae0f7c }, /* ddsomu.key */
    { "ddsomud/dd2ud.03g", 0, 0x000000, 0x080000, 0x816f695a }, /* dd2ud.03g */
    { "ddsomud/dd2ud.04g", 0, 0x080000, 0x080000, 0x7cc81c6b }, /* dd2ud.04g */
    { "ddsoma/dd2.05g", 0, 0x100000, 0x080000, 0x5eb1991c }, /* dd2.05g */
    { "ddsoma/dd2.06g", 0, 0x180000, 0x080000, 0xc26b5e55 }, /* dd2.06g */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsomud/dd2d.10", 0, 0x380000, 0x080000, 0x0c172f8f }, /* dd2d.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomud/phoenix.key", 4, 0x000000, 0x000014, 0x2cf772b0 }, /* phoenix.key */
    { "ddsomur1/dd2u.03d", 0, 0x000000, 0x080000, 0x0f700d84 }, /* dd2u.03d */
    { "ddsomur1/dd2u.04d", 0, 0x080000, 0x080000, 0xb99eb254 }, /* dd2u.04d */
    { "ddsomur1/dd2.05d", 0, 0x100000, 0x080000, 0xb23061f3 }, /* dd2.05d */
    { "ddsomur1/dd2.06d", 0, 0x180000, 0x080000, 0x8bf1d8ce }, /* dd2.06d */
    { "ddsoma/dd2.07", 0, 0x200000, 0x080000, 0x909a0b8b }, /* dd2.07 */
    { "ddsoma/dd2.08", 0, 0x280000, 0x080000, 0xe53c4d01 }, /* dd2.08 */
    { "ddsoma/dd2.09", 0, 0x300000, 0x080000, 0x5f86279f }, /* dd2.09 */
    { "ddsoma/dd2.10", 0, 0x380000, 0x080000, 0xad954c26 }, /* dd2.10 */
    { "dd2.13m", 1, 0x000000, 0x400000, 0xa46b4e6e }, /* dd2.13m */
    { "dd2.15m", 1, 0x000002, 0x400000, 0xd5fc50fc }, /* dd2.15m */
    { "dd2.17m", 1, 0x000004, 0x400000, 0x837c0867 }, /* dd2.17m */
    { "dd2.19m", 1, 0x000006, 0x400000, 0xbb0ec21c }, /* dd2.19m */
    { "dd2.14m", 1, 0x1000000, 0x200000, 0x6d824ce2 }, /* dd2.14m */
    { "dd2.16m", 1, 0x1000002, 0x200000, 0x79682ae5 }, /* dd2.16m */
    { "dd2.18m", 1, 0x1000004, 0x200000, 0xacddd149 }, /* dd2.18m */
    { "dd2.20m", 1, 0x1000006, 0x200000, 0x117fb0c0 }, /* dd2.20m */
    { "dd2.01", 2, 0x000000, 0x020000, 0x99d657e5 }, /* dd2.01 */
    { "dd2.02", 2, 0x028000, 0x020000, 0x117a3824 }, /* dd2.02 */
    { "dd2.11m", 3, 0x000000, 0x200000, 0x98d0c325 }, /* dd2.11m */
    { "dd2.12m", 3, 0x200000, 0x200000, 0x5ea2e7fa }, /* dd2.12m */
    { "ddsomu/ddsomu.key", 4, 0x000000, 0x000014, 0x09ae0f7c }, /* ddsomu.key */
    { "dade.03c", 0, 0x000000, 0x080000, 0x8e73533d }, /* dade.03c */
    { "dade.04c", 0, 0x080000, 0x080000, 0x00c2e82e }, /* dade.04c */
    { "dade.05c", 0, 0x100000, 0x080000, 0xea996008 }, /* dade.05c */
    { "dad.06a", 0, 0x180000, 0x080000, 0x6225495a }, /* dad.06a */
    { "dad.07a", 0, 0x200000, 0x080000, 0xb3480ec3 }, /* dad.07a */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtod.key", 4, 0x000000, 0x000014, 0x41dfca41 }, /* ddtod.key */
    { "ddtoda/dada.03c", 0, 0x000000, 0x080000, 0xbf243e15 }, /* dada.03c */
    { "ddtoda/dada.04c", 0, 0x080000, 0x080000, 0x76551eec }, /* dada.04c */
    { "ddtoda/dada.05c", 0, 0x100000, 0x080000, 0x0a0ad827 }, /* dada.05c */
    { "dad.06a", 0, 0x180000, 0x080000, 0x6225495a }, /* dad.06a */
    { "dad.07a", 0, 0x200000, 0x080000, 0xb3480ec3 }, /* dad.07a */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtoda/ddtoda.key", 4, 0x000000, 0x000014, 0xe5e8d1b8 }, /* ddtoda.key */
    { "ddtodar1/dada.03a", 0, 0x000000, 0x080000, 0xfc6f2dd7 }, /* dada.03a */
    { "ddtodar1/dada.04a", 0, 0x080000, 0x080000, 0xd4be4009 }, /* dada.04a */
    { "ddtodar1/dada.05a", 0, 0x100000, 0x080000, 0x6712d1cf }, /* dada.05a */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtoda/ddtoda.key", 4, 0x000000, 0x000014, 0xe5e8d1b8 }, /* ddtoda.key */
    { "ddtodd/daded.03c", 0, 0x000000, 0x080000, 0x843330f4 }, /* daded.03c */
    { "ddtodd/daded.04c", 0, 0x080000, 0x080000, 0x306f14fc }, /* daded.04c */
    { "ddtodd/daded.05c", 0, 0x100000, 0x080000, 0x8c6b8328 }, /* daded.05c */
    { "dad.06a", 0, 0x180000, 0x080000, 0x6225495a }, /* dad.06a */
    { "ddtodd/dadd.07a", 0, 0x200000, 0x080000, 0x0f0df6cc }, /* dadd.07a */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodd/phoenix.key", 4, 0x000000, 0x000014, 0x2cf772b0 }, /* phoenix.key */
    { "ddtodh/dadh.03c", 0, 0x000000, 0x080000, 0x5750a861 }, /* dadh.03c */
    { "ddtodh/dadh.04c", 0, 0x080000, 0x080000, 0xcfbf1b56 }, /* dadh.04c */
    { "ddtodh/dadh.05c", 0, 0x100000, 0x080000, 0xa6e562ba }, /* dadh.05c */
    { "dad.06a", 0, 0x180000, 0x080000, 0x6225495a }, /* dad.06a */
    { "dad.07a", 0, 0x200000, 0x080000, 0xb3480ec3 }, /* dad.07a */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodh/ddtodh.key", 4, 0x000000, 0x000014, 0x65f33a1c }, /* ddtodh.key */
    { "ddtodhr1/dadh.03b", 0, 0x000000, 0x080000, 0xae0cb98e }, /* dadh.03b */
    { "ddtodhr1/dadh.04b", 0, 0x080000, 0x080000, 0xb5774363 }, /* dadh.04b */
    { "ddtodhr1/dadh.05b", 0, 0x100000, 0x080000, 0x6ce2a485 }, /* dadh.05b */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodh/ddtodh.key", 4, 0x000000, 0x000014, 0x65f33a1c }, /* ddtodh.key */
    { "ddtodhr2/dadh.03a", 0, 0x000000, 0x080000, 0x43d04aa3 }, /* dadh.03a */
    { "ddtodhr2/dadh.04a", 0, 0x080000, 0x080000, 0x8b8d296c }, /* dadh.04a */
    { "ddtodhr2/dadh.05a", 0, 0x100000, 0x080000, 0xdaae6b14 }, /* dadh.05a */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodh/ddtodh.key", 4, 0x000000, 0x000014, 0x65f33a1c }, /* ddtodh.key */
    { "ddtodj/dadj.03c", 0, 0x000000, 0x080000, 0x0b1b5798 }, /* dadj.03c */
    { "ddtodj/dadj.04c", 0, 0x080000, 0x080000, 0xc6a2fbc8 }, /* dadj.04c */
    { "ddtodj/dadj.05c", 0, 0x100000, 0x080000, 0x189b15fe }, /* dadj.05c */
    { "dad.06a", 0, 0x180000, 0x080000, 0x6225495a }, /* dad.06a */
    { "dad.07a", 0, 0x200000, 0x080000, 0xb3480ec3 }, /* dad.07a */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodj/ddtodj.key", 4, 0x000000, 0x000014, 0x5414dfca }, /* ddtodj.key */
    { "ddtodjr1/dadj.03b", 0, 0x000000, 0x080000, 0x87606b85 }, /* dadj.03b */
    { "ddtodjr1/dadj.04b", 0, 0x080000, 0x080000, 0x24d49575 }, /* dadj.04b */
    { "ddtodjr1/dadj.05b", 0, 0x100000, 0x080000, 0x56ce51f7 }, /* dadj.05b */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodj/ddtodj.key", 4, 0x000000, 0x000014, 0x5414dfca }, /* ddtodj.key */
    { "ddtodjr2/dadj.03a", 0, 0x000000, 0x080000, 0x711638dc }, /* dadj.03a */
    { "ddtodjr2/dadj.04a", 0, 0x080000, 0x080000, 0x4869639c }, /* dadj.04a */
    { "ddtodjr2/dadj.05a", 0, 0x100000, 0x080000, 0x484c0efa }, /* dadj.05a */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodj/ddtodj.key", 4, 0x000000, 0x000014, 0x5414dfca }, /* ddtodj.key */
    { "ddtodr1/dade.03a", 0, 0x000000, 0x080000, 0x665a035e }, /* dade.03a */
    { "ddtodr1/dade.04a", 0, 0x080000, 0x080000, 0x02613207 }, /* dade.04a */
    { "ddtodr1/dade.05a", 0, 0x100000, 0x080000, 0x36845996 }, /* dade.05a */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtod.key", 4, 0x000000, 0x000014, 0x41dfca41 }, /* ddtod.key */
    { "ddtodu/dadu.03b", 0, 0x000000, 0x080000, 0xa519905f }, /* dadu.03b */
    { "ddtodu/dadu.04b", 0, 0x080000, 0x080000, 0x52562d38 }, /* dadu.04b */
    { "ddtodu/dadu.05b", 0, 0x100000, 0x080000, 0xee1cfbfe }, /* dadu.05b */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodu/ddtodu.key", 4, 0x000000, 0x000014, 0x7c03ec9e }, /* ddtodu.key */
    { "ddtodur1/dadu.03a", 0, 0x000000, 0x080000, 0x4413f177 }, /* dadu.03a */
    { "ddtodur1/dadu.04a", 0, 0x080000, 0x080000, 0x168de230 }, /* dadu.04a */
    { "ddtodur1/dadu.05a", 0, 0x100000, 0x080000, 0x03d39e91 }, /* dadu.05a */
    { "ddtodar1/dad.06", 0, 0x180000, 0x080000, 0x13aa3e56 }, /* dad.06 */
    { "ddtodar1/dad.07", 0, 0x200000, 0x080000, 0x431cb6dd }, /* dad.07 */
    { "dad.13m", 1, 0x000000, 0x200000, 0xda3cb7d6 }, /* dad.13m */
    { "dad.15m", 1, 0x000002, 0x200000, 0x92b63172 }, /* dad.15m */
    { "dad.17m", 1, 0x000004, 0x200000, 0xb98757f5 }, /* dad.17m */
    { "dad.19m", 1, 0x000006, 0x200000, 0x8121ce46 }, /* dad.19m */
    { "dad.14m", 1, 0x800000, 0x100000, 0x837e6f3f }, /* dad.14m */
    { "dad.16m", 1, 0x800002, 0x100000, 0xf0916bdb }, /* dad.16m */
    { "dad.18m", 1, 0x800004, 0x100000, 0xcef393ef }, /* dad.18m */
    { "dad.20m", 1, 0x800006, 0x100000, 0x8953fe9e }, /* dad.20m */
    { "dad.01", 2, 0x000000, 0x020000, 0x3f5e2424 }, /* dad.01 */
    { "dad.11m", 3, 0x000000, 0x200000, 0x0c499b67 }, /* dad.11m */
    { "dad.12m", 3, 0x200000, 0x200000, 0x2f0b5a4e }, /* dad.12m */
    { "ddtodu/ddtodu.key", 4, 0x000000, 0x000014, 0x7c03ec9e }, /* ddtodu.key */
};
static const ddset dd_sets[] = {
    { "ddsom", "Shadow over Mystara (Europe 960619)", 0, 21, 1 },
    { "ddsoma", "Shadow over Mystara (Asia 960619)", 21, 21, 1 },
    { "ddsomar1", "Shadow over Mystara (Asia 960208)", 42, 21, 1 },
    { "ddsomb", "Shadow over Mystara (Brazil 960223)", 63, 21, 1 },
    { "ddsomh", "Shadow over Mystara (Hispanic 960223)", 84, 21, 1 },
    { "ddsomj", "Shadow over Mystara (Japan 960619)", 105, 21, 1 },
    { "ddsomjr1", "Shadow over Mystara (Japan 960223)", 126, 21, 1 },
    { "ddsomjr2", "Shadow over Mystara (Japan 960206)", 147, 21, 1 },
    { "ddsomr1", "Shadow over Mystara (Europe 960223)", 168, 21, 1 },
    { "ddsomr2", "Shadow over Mystara (Europe 960209)", 189, 21, 1 },
    { "ddsomr3", "Shadow over Mystara (Europe 960208)", 210, 21, 1 },
    { "ddsomu", "Shadow over Mystara (USA 960619)", 231, 21, 1 },
    { "ddsomud", "Shadow over Mystara (USA 960619 Phoenix Edition) (bootleg)", 252, 21, 1 },
    { "ddsomur1", "Shadow over Mystara (USA 960209)", 273, 21, 1 },
    { "ddtod", "Tower of Doom (Europe 940412)", 294, 17, 0 },
    { "ddtoda", "Tower of Doom (Asia 940412)", 311, 17, 0 },
    { "ddtodar1", "Tower of Doom (Asia 940113)", 328, 17, 0 },
    { "ddtodd", "Tower of Doom (Europe 940412 Phoenix Edition) (bootleg)", 345, 17, 0 },
    { "ddtodh", "Tower of Doom (Hispanic 940412)", 362, 17, 0 },
    { "ddtodhr1", "Tower of Doom (Hispanic 940125)", 379, 17, 0 },
    { "ddtodhr2", "Tower of Doom (Hispanic 940113)", 396, 17, 0 },
    { "ddtodj", "Tower of Doom (Japan 940412)", 413, 17, 0 },
    { "ddtodjr1", "Tower of Doom (Japan 940125)", 430, 17, 0 },
    { "ddtodjr2", "Tower of Doom (Japan 940113)", 447, 17, 0 },
    { "ddtodr1", "Tower of Doom (Europe 940113)", 464, 17, 0 },
    { "ddtodu", "Tower of Doom (USA 940125)", 481, 17, 0 },
    { "ddtodur1", "Tower of Doom (USA 940113)", 498, 17, 0 },
};

#define NDD ((int)(sizeof dd_sets / sizeof dd_sets[0]))

const char *cps2_set_name(cps2_machine m) {
    if (cps2_is_dd(m)) return dd_sets[m - CPS2_DDSOM].name;
    return cps2_is_machine(m) ? set_names[m - 16] : "cps2";
}
const char *cps2_title(cps2_machine m) {
    static char buf[96];
    if (cps2_is_dd(m)) {
        snprintf(buf, sizeof buf, "Dungeons & Dragons: %s", dd_sets[m - CPS2_DDSOM].title);
        return buf;
    }
    return cps2_is_machine(m) ? set_titles[m - 16] : "CPS-2";
}

/* ------------------------------------------------------------ zip */

static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t ru32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static const uint8_t *find_eocd(const uint8_t *b, size_t n) {
    size_t i;
    if (n < 22) return NULL;
    for (i = n - 22 + 1; i-- > 0;) {
        if (ru32(b + i) == 0x06054b50u) return b + i;
        if (n - i > 66000) return NULL;
    }
    return NULL;
}

static int inflate_raw(const uint8_t *src, size_t src_n, uint8_t *dst, size_t dst_n) {
    z_stream z;
    int rc;
    memset(&z, 0, sizeof z);
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return -1;
    z.next_in = (Bytef *)src;
    z.avail_in = (uInt)src_n;
    z.next_out = dst;
    z.avail_out = (uInt)dst_n;
    rc = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    return (rc == Z_STREAM_END && z.total_out == dst_n) ? 0 : -1;
}

typedef int (*zip_cb)(void *ctx, const char *path, const uint8_t *data, uint32_t size);

/* Visit every file in the zip; data is a temporary inflated buffer. */
static int zip_each(const uint8_t *zip, size_t sz, zip_cb cb, void *ctx) {
    const uint8_t *eocd = find_eocd(zip, sz);
    uint32_t cd;
    uint16_t entries, e;
    if (!eocd) return -1;
    entries = ru16(eocd + 10);
    cd = ru32(eocd + 16);
    for (e = 0; e < entries; e++) {
        const uint8_t *h, *lh, *payload;
        uint16_t method, flags, nl, xl, cl, ln, en;
        uint32_t comp, uncomp, local;
        char name[300];
        uint8_t *raw;
        if ((uint64_t)cd + 46 > sz) break;
        h = zip + cd;
        if (ru32(h) != 0x02014b50u) break;
        flags = ru16(h + 8);
        method = ru16(h + 10);
        comp = ru32(h + 20);
        uncomp = ru32(h + 24);
        nl = ru16(h + 28); xl = ru16(h + 30); cl = ru16(h + 32);
        local = ru32(h + 42);
        if (nl >= sizeof name || (uint64_t)cd + 46 + nl > sz) break;
        memcpy(name, h + 46, nl);
        name[nl] = 0;
        cd += 46u + nl + xl + cl;
        if (flags & 1) continue;
        if ((uint64_t)local + 30 > sz) break;
        lh = zip + local;
        if (ru32(lh) != 0x04034b50u) break;
        ln = ru16(lh + 26); en = ru16(lh + 28);
        payload = lh + 30 + ln + en;
        if ((uint64_t)(payload - zip) + comp > sz) break;
        if (uncomp > 16u * 1024 * 1024) continue;
        raw = (uint8_t *)malloc(uncomp ? uncomp : 1);
        if (!raw) return -1;
        if (method == 0 && comp == uncomp) memcpy(raw, payload, uncomp);
        else if (method == 8 && inflate_raw(payload, comp, raw, uncomp) == 0) { }
        else { free(raw); continue; }
        cb(ctx, name, raw, uncomp);
        free(raw);
    }
    return 0;
}

static void norm_path(const char *in, char *out, size_t n) {
    size_t k = 0;
    for (; *in && k + 1 < n; in++) {
        char c = *in == '\\' ? '/' : *in;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        out[k++] = c;
    }
    out[k] = 0;
}

/* Match "<dir>/<name>" allowing any leading folders (e.g. avsp/avspu/x). */
static int path_is(const char *path, const char *dir, const char *name) {
    char p[300], want[300];
    size_t lp, lw;
    norm_path(path, p, sizeof p);
    if (dir[0]) snprintf(want, sizeof want, "%s/%s", dir, name);
    else snprintf(want, sizeof want, "%s", name);
    lp = strlen(p); lw = strlen(want);
    if (lp < lw) return 0;
    if (strcmp(p + lp - lw, want) != 0) return 0;
    if (lp == lw) return 1;
    if (p[lp - lw - 1] != '/') return 0;
    /* root entries must not come from a clone subfolder */
    if (!dir[0]) {
        const char *folder = p + lp - lw - 1;
        /* accept only if the parent folder is the zip's own name (avsp/) */
        {
            const char *s = folder - 1;
            while (s > p && *(s - 1) != '/') s--;
            size_t fl = (size_t)(folder - s);
            return (fl == 4 && strncmp(s, "avsp/", 5) == 0) || (fl == 5 && (strncmp(s, "ddtod/", 6) == 0 || strncmp(s, "ddsom/", 6) == 0));
        }
    }
    return 1;
}

typedef struct loadctx {
    cps2_t *b;
    romdef list[20];
    int n;
    uint8_t got[20];
    int bad;
} loadctx;

static void place(cps2_t *b, const romdef *r, const uint8_t *d, uint32_t n) {
    uint32_t i;
    switch (r->region) {
    case 0:
        for (i = 0; i < n; i++) {
            uint32_t a = r->offset + (i ^ 1); /* ROM_LOAD16_WORD_SWAP */
            b->rom[a] = d[i];
            if (a + 1 > b->rom_loaded) b->rom_loaded = a + 1;
        }
        break;
    case 1:
        for (i = 0; i < n / 2; i++) {
            uint32_t a = r->offset + i * 8;
            b->gfx[a] = d[i * 2];
            b->gfx[a + 1] = d[i * 2 + 1];
        }
        break;
    case 2:
        if (r->offset) { /* ddsom dd2.02: ROM_LOAD at 0x28000 */
            if (r->offset + n <= Z80_ROM_MAX) memcpy(b->zrom + r->offset, d, n);
            break;
        }
        /* ROM_LOAD 0x8000 at 0, ROM_CONTINUE the rest at 0x10000 */
        memcpy(b->zrom, d, n < 0x8000 ? n : 0x8000);
        if (n > 0x8000) memcpy(b->zrom + 0x10000, d + 0x8000, n - 0x8000);
        break;
    case 3:
        for (i = 0; i + 1 < n; i += 2) { /* ROM_LOAD16_WORD_SWAP */
            b->qsrom[r->offset + i] = d[i + 1];
            b->qsrom[r->offset + i + 1] = d[i];
        }
        break;
    default:
        if (n == 20) { memcpy(b->key, d, 20); b->have_key = 1; }
        break;
    }
}

static int load_cb(void *ctx, const char *path, const uint8_t *data, uint32_t size) {
    loadctx *L = (loadctx *)ctx;
    int i;
    for (i = 0; i < L->n; i++) {
        const romdef *r = &L->list[i];
        const char *dir = sets[L->b->id - 16].dir;
        /* shared ROMs may sit in the root of a merged zip */
        int hit = path_is(path, dir, r->name);
        if (!hit && dir[0] && r->region != 4) {
            int own = 0, k;
            for (k = 0; k < 6; k++) if (k != L->b->id - 16 && path_is(path, sets[k].dir[0] ? sets[k].dir : "\x01", r->name)) own = 1;
            if (!own) hit = path_is(path, "", r->name);
        }
        if (!hit) continue;
        if (L->got[i]) return 0;
        if (size != r->size) {
            blog(L->b, "ROM %s is %u bytes, expected %u\n", r->name, size, r->size);
            L->bad++;
            return 0;
        }
        {
            uint32_t sum = (uint32_t)crc32(0, data, size);
            if (sum != r->crc) {
                blog(L->b, "ROM %s %u bytes CRC %08x expected %08x MISMATCH\n", r->name, size, sum, r->crc);
                L->bad++;
            } else {
                blog(L->b, "ROM %s %u bytes CRC %08x ok\n", r->name, size, sum);
            }
        }
        place(L->b, r, data, size);
        L->got[i] = 1;
        return 0;
    }
    return 0;
}


/* ------------------------------------------------------------ graphics */

static void unshuffle(uint64_t *buf, int len) {
    int i;
    uint64_t t;
    if (len == 2) return;
    len /= 2;
    unshuffle(buf, len);
    unshuffle(buf + len, len);
    for (i = 0; i < len / 2; i++) {
        t = buf[len / 2 + i];
        buf[len / 2 + i] = buf[len + i];
        buf[len + i] = t;
    }
}

/* pen of pixel (x,y) inside an 8x8 block starting at byte base; the block
   is 64 bytes, x bit 3 is at bit 32. */
/* pen at a bit position; plane bits {24,16,8,0} added.
   MAME bit numbering is MSB-first inside each byte. */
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
/* Tile of size n (8, 16, 32). Row stride n*4 bits; within a row each
   group of 8 pixels starts 32 bits apart. */
static uint8_t pen_n(const uint8_t *g, uint32_t tile_bits, int n, int x, int y) {
    uint32_t bit = tile_bits + (uint32_t)y * (uint32_t)(4 * n) + (uint32_t)(x & 7) + (uint32_t)(x >> 3) * 32u;
    return pen_at(g, bit);
}

static void decode_gfx(cps2_t *b) {
    uint32_t i, t, code;
    if (!b->gfx_raw) b->gfx_raw = (uint8_t *)malloc(b->gfx_size);
    if (b->gfx_raw) memcpy(b->gfx_raw, b->gfx, b->gfx_size);
    for (i = 0; i < b->gfx_size; i += 0x200000) unshuffle((uint64_t *)(b->gfx + i), 0x200000 / 8);
    int x, y;
    b->n8 = b->gfx_size / 64;
    b->n16 = b->gfx_size / 128;
    b->n32 = b->gfx_size / 512;
    b->t8a = (uint8_t *)malloc((size_t)b->n8 * 64);
    b->t8b = (uint8_t *)malloc((size_t)b->n8 * 64);
    b->t16 = (uint8_t *)malloc((size_t)b->n16 * 256);
    b->t32 = (uint8_t *)malloc((size_t)b->n32 * 1024);
    for (t = 0; t < b->n8; t++) {
        for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++) {
                /* 8x8 tiles: MAME yoffsets STEP8(0, 4*16) = 64 bits per row (same as 16x16) */
                b->t8a[t * 64 + y * 8 + x] = pen_n(b->gfx, t * 512u, 16, x, y);
                b->t8b[t * 64 + y * 8 + x] = pen_n(b->gfx, t * 512u + 32u, 16, x, y);
            }
    }
    for (t = 0; t < b->n16; t++) {
        for (y = 0; y < 16; y++)
            for (x = 0; x < 16; x++) {
                b->t16[t * 256 + y * 16 + x] = pen_n(b->gfx, t * 1024u, 16, x, y);
            }
    }
    for (code = 0; code < b->n32; code++) {
        for (y = 0; y < 32; y++)
            for (x = 0; x < 32; x++) {
                b->t32[code * 1024 + y * 32 + x] = pen_n(b->gfx, code * 4096u, 32, x, y);
            }
    }
}

/* ------------------------------------------------------------ decrypt */

static uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static void wr16be(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }

static void decrypt_rom(cps2_t *b) {
    uint32_t key[2], lo, hi, words = ROM_SIZE / 2, i;
    uint16_t *src = (uint16_t *)malloc(ROM_SIZE), *dst = (uint16_t *)malloc(ROM_SIZE);
    int dead;
    if (!src || !dst) { free(src); free(dst); return; }
    for (i = 0; i < words; i++) src[i] = rd16be(b->rom + i * 2);
    dead = cps2_decode_key(b->key, key, &lo, &hi);
    b->dead = dead;
    if (dead) {
        /* dead board: only FF0000-FFFFFF (RAM) is encrypted */
        memcpy(dst, src, ROM_SIZE);
    } else {
        cps2_decrypt(src, dst, (int)ROM_SIZE, key, lo, hi);
    }
    for (i = 0; i < words; i++) wr16be(b->opcodes + i * 2, dst[i]);
    blog(b, "CPS-2 key decoded: encrypted words %06x-%06x%s\n", lo, hi, dead ? " (dead board)" : "");
    free(src);
    free(dst);
}


/* ---- Phase 9: No Spell-Pause (D&D Tower of Doom / Shadow over Mystara) ----
   While a spell or magic item is cast the 68000 program freezes the whole
   game: every spell routine's first state runs "move.b #1,<flag>(a5)"
   (opcode 1B7C 0001 00xx) and the object update loops skip their work while
   "tst.b <flag>(a5)" (4A2D 00xx) is non-zero; the routine's last state
   clears the flag again. The flag offset differs per game and revision
   (ddsom $3d, ddtod $5b), so it is found by signature: it is the a5-relative
   byte that the program tests most often (hundreds of "tst.b" sites). The
   spell routines are the "move.b #1,<flag>(a5)" sites inside the dense
   cluster (gaps < 0x2000) of such sites; stray single sites elsewhere
   (scripted events) are left alone. The patch only changes the in-memory
   decrypted opcode image: the user's ROM files are never modified, and
   turning the option off restores the original immediates exactly. */
/* Collects the clustered "move.b #1,<flag>(a5)" immediates for one flag. */
static int spell_cluster(const cps2_t *b, uint32_t n, int flag, uint32_t *out, int max) {
    uint32_t all[1024];
    int cnt = 0, k, run_start = 0, got = 0;
    uint32_t i;
    for (i = 0; i + 6 <= n && cnt < 1024; i += 2)
        if (rd16be(b->opcodes + i) == 0x1b7c && rd16be(b->opcodes + i + 2) == 0x0001 && rd16be(b->opcodes + i + 4) == (uint16_t)flag)
            all[cnt++] = i + 2;
    for (k = 0; k <= cnt; k++) {
        if (k == cnt || (k > 0 && all[k] - all[k - 1] > 0x2000)) {
            if (k - run_start >= 8) {
                int j;
                for (j = run_start; j < k && got < max; j++) out[got++] = all[j];
            }
            run_start = k;
        }
    }
    return got;
}

static void spell_find_sites(cps2_t *b) {
    uint32_t i, n = b->rom_loaded ? b->rom_loaded : (uint32_t)ROM_SIZE;
    uint32_t tst[256], tmp[SP_MAX];
    int k;
    memset(tst, 0, sizeof tst);
    b->sp_n = 0; b->sp_on = 0; b->sp_flag = -1;
    if (!cps2_is_dd(b->id) || n > ROM_SIZE) return;
    for (i = 0; i + 4 <= n; i += 2)
        if (rd16be(b->opcodes + i) == 0x4a2d && rd16be(b->opcodes + i + 2) < 0x100) tst[rd16be(b->opcodes + i + 2)]++;
    /* candidates: flags tested in at least 150 places; the global freeze is
       the one whose "set to 1" sites form the biggest cluster */
    for (k = 0; k < 256; k++) {
        int c;
        if (tst[k] < 150) continue;
        c = spell_cluster(b, n, k, tmp, SP_MAX);
        if (c > b->sp_n) { memcpy(b->sp_site, tmp, (size_t)c * sizeof tmp[0]); b->sp_n = c; b->sp_flag = k; }
    }
}

void cps2_set_no_spell_pause(cps2_t *b, int on) {
    int i;
    if (!b) return;
    on = on ? 1 : 0;
    for (i = 0; i < b->sp_n; i++) wr16be(b->opcodes + b->sp_site[i], on ? 0x0000 : 0x0001);
    b->sp_on = b->sp_n ? on : 0;
}
int cps2_no_spell_pause(const cps2_t *b) { return b ? b->sp_on : 0; }
/* Number of patched spell routines (0 = this set cannot use the option). */
int cps2_spell_sites(const cps2_t *b) { return b ? b->sp_n : 0; }
int cps2_spell_flag(const cps2_t *b) { return b ? b->sp_flag : -1; }

/* ------------------------------------------------------------ lifecycle */

cps2_t *cps2_create(cps2_machine m) {
    cps2_t *b;
    if (!cps2_is_machine(m)) return NULL;
    b = (cps2_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->rom = (uint8_t *)calloc(ROM_SIZE, 1);
    b->opcodes = (uint8_t *)calloc(ROM_SIZE, 1);
    b->gfx_size = ((int)m >= CPS2_DDSOM && (int)m < CPS2_DDTOD) ? GFX_SIZE_DDSOM : GFX_SIZE;
    b->zrom_size = ((int)m >= CPS2_DDSOM && (int)m < CPS2_DDTOD) ? Z80_ROM_MAX : Z80_ROM_SIZE;
    b->gfx = (uint8_t *)calloc(b->gfx_size, 1);
    b->qsrom = (uint8_t *)calloc(QS_SIZE, 1);
    b->zrom = (uint8_t *)calloc(b->zrom_size, 1);
    b->qs = qs_create();
    if (!b->rom || !b->opcodes || !b->gfx || !b->qsrom || !b->zrom || !b->qs) { cps2_destroy(b); return NULL; }
    qs_set_samples(b->qs, b->qsrom, QS_SIZE);
    return b;
}

void cps2_destroy(cps2_t *b) {
    if (!b) return;
    free(b->rom); free(b->opcodes); free(b->gfx); free(b->gfx_raw); free(b->qsrom); free(b->zrom);
    free(b->t8a); free(b->t8b); free(b->t16); free(b->t32);
    qs_destroy(b->qs);
    free(b);
}

/* ------------------------------------------------------------ 68000 bus */

static uint16_t in0(const cps2_t *b) {
    uint16_t v = 0xffff;
    const cps2_controls *c = &b->ctl;
    if (c->right[0]) v &= (uint16_t)~0x0001;
    if (c->left[0]) v &= (uint16_t)~0x0002;
    if (c->down[0]) v &= (uint16_t)~0x0004;
    if (c->up[0]) v &= (uint16_t)~0x0008;
    if (c->b1[0]) v &= (uint16_t)~0x0010;
    if (c->b2[0]) v &= (uint16_t)~0x0020;
    if (c->b3[0]) v &= (uint16_t)~0x0040;
    if (c->b4[0]) v &= (uint16_t)~0x0080;
    if (c->right[1]) v &= (uint16_t)~0x0100;
    if (c->left[1]) v &= (uint16_t)~0x0200;
    if (c->down[1]) v &= (uint16_t)~0x0400;
    if (c->up[1]) v &= (uint16_t)~0x0800;
    if (c->b1[1]) v &= (uint16_t)~0x1000;
    if (c->b2[1]) v &= (uint16_t)~0x2000;
    if (c->b3[1]) v &= (uint16_t)~0x4000;
    if (c->b4[1]) v &= (uint16_t)~0x8000;
    return v;
}
/* IN1: player 3 (low byte) and, on 4-player games, player 4 (high byte). */
static uint16_t in1(const cps2_t *b) {
    uint16_t v = 0xffff;
    const cps2_controls *c = &b->ctl;
    if (c->right[2]) v &= (uint16_t)~0x0001;
    if (c->left[2]) v &= (uint16_t)~0x0002;
    if (c->down[2]) v &= (uint16_t)~0x0004;
    if (c->up[2]) v &= (uint16_t)~0x0008;
    if (c->b1[2]) v &= (uint16_t)~0x0010;
    if (c->b2[2]) v &= (uint16_t)~0x0020;
    if (c->b3[2]) v &= (uint16_t)~0x0040;
    if (c->b4[2]) v &= (uint16_t)~0x0080;
    if (c->right[3]) v &= (uint16_t)~0x0100;
    if (c->left[3]) v &= (uint16_t)~0x0200;
    if (c->down[3]) v &= (uint16_t)~0x0400;
    if (c->up[3]) v &= (uint16_t)~0x0800;
    if (c->b1[3]) v &= (uint16_t)~0x1000;
    if (c->b2[3]) v &= (uint16_t)~0x2000;
    if (c->b3[3]) v &= (uint16_t)~0x4000;
    if (c->b4[3]) v &= (uint16_t)~0x8000;
    return v;
}
static uint16_t in2(const cps2_t *b) {
    uint16_t v = 0xffff;
    const cps2_controls *c = &b->ctl;
    if (!ee93_do(&b->ee)) v &= (uint16_t)~0x0001;
    if (c->service) v &= (uint16_t)~0x0002;
    if (c->start[0]) v &= (uint16_t)~0x0100;
    if (c->start[1]) v &= (uint16_t)~0x0200;
    if (c->start[2]) v &= (uint16_t)~0x0400;
    if (c->start[3]) v &= (uint16_t)~0x0800;
    if (c->coin[0]) v &= (uint16_t)~0x1000;
    if (c->coin[1]) v &= (uint16_t)~0x2000;
    if (c->coin[2]) v &= (uint16_t)~0x4000;
    if (c->coin[3]) v &= (uint16_t)~0x8000;
    return v;
}

static uint16_t *objbase(cps2_t *b) { return (b->objram_bank & 1) ? b->objram2 : b->objram1; }

static void eeprom_port_w(cps2_t *b, uint16_t data, uint32_t mask) {
    if (mask & 0xff00) {
        ee93_pins(&b->ee, (data & 0x4000) ? 1 : 0, (data & 0x2000) ? 1 : 0, (data & 0x1000) ? 1 : 0);
    }
    if (mask & 0x00ff) {
        int run = (data & 0x0008) ? 1 : 0;
        if (run && b->z80_reset) z80_reset(&b->z80);
        b->z80_reset = !run;
    }
}

static void build_palette(cps2_t *b);

static uint32_t cps_base_words(const cps2_t *b, int reg, int boundary) {
    uint32_t base = (uint32_t)b->cps_a[reg] * 256u;
    base &= ~(uint32_t)(boundary - 1);
    return (base & 0x3ffff) / 2;
}

/* data read of the 68000 address space */
static uint16_t m68k_read16(cps2_t *b, uint32_t a) {
    a &= 0xffffff;
    if (a < 0x400000) return rd16be(b->rom + (a & ~1u));
    if (a >= 0x400000 && a <= 0x40000b) return b->output[(a - 0x400000) >> 1];
    if (a >= 0x618000 && a <= 0x619fff) return (uint16_t)(b->qram[((a - 0x618000) >> 1) & 0xfff] | 0xff00);
    if (a >= 0x660000 && a <= 0x663fff) return b->extra[(a - 0x660000) >> 1];
    if (a >= 0x708000 && a <= 0x70ffff) {
        uint32_t o = ((a & 0x1fff) >> 1) & (OBJ_WORDS - 1);
        return (b->objram_bank & 1) ? b->objram1[o] : b->objram2[o];
    }
    if (a >= 0x800140 && a <= 0x80017f) a = a - 0x800140 + 0x804140;
    if (a >= 0x804000 && a <= 0x804001) return in0(b);
    if (a >= 0x804010 && a <= 0x804011) return in1(b);
    if (a >= 0x804020 && a <= 0x804021) return in2(b);
    if (a >= 0x804030 && a <= 0x804031) return 0xf010; /* full volume, extra RAM present */
    if (a >= 0x8040b0 && a <= 0x8040b2) return 0xffff;
    if (a >= 0x804140 && a <= 0x80417f) {
        uint32_t o = (a - 0x804140) >> 1;
        if (o == 0x10 / 2 || o == 0x12 / 2) return b->cps_b[o];
        return 0xffff;
    }
    if (a >= 0x900000 && a <= 0x92ffff) return b->gfxram[(a - 0x900000) >> 1];
    if (a >= 0xff0000) {
        if (b->dead && a >= 0xfffff0 && a <= 0xfffffb) return b->output[(a - 0xfffff0) >> 1];
        return b->ram[(a - 0xff0000) >> 1];
    }
    return 0xffff;
}

static void m68k_write16(cps2_t *b, uint32_t a, uint16_t v, uint32_t mask) {
    a &= 0xffffff;
    if (a >= 0x400000 && a <= 0x40000b) {
        uint16_t *p = &b->output[(a - 0x400000) >> 1];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        return;
    }
    if (a >= 0x618000 && a <= 0x619fff) {
        if (mask & 0xff) b->qram[((a - 0x618000) >> 1) & 0xfff] = (uint8_t)v;
        return;
    }
    if (a >= 0x660000 && a <= 0x663fff) {
        uint16_t *p = &b->extra[(a - 0x660000) >> 1];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        return;
    }
    if (a >= 0x700000 && a <= 0x701fff) {
        uint32_t o = (a - 0x700000) >> 1;
        uint16_t *p = (b->objram_bank & 1) ? &b->objram2[o] : &b->objram1[o];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        return;
    }
    if (a >= 0x708000 && a <= 0x70ffff) {
        uint32_t o = ((a & 0x1fff) >> 1) & (OBJ_WORDS - 1);
        uint16_t *p = (b->objram_bank & 1) ? &b->objram1[o] : &b->objram2[o];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        return;
    }
    if ((a >= 0x800100 && a <= 0x80013f) || (a >= 0x804100 && a <= 0x80413f)) {
        uint32_t o = (a & 0x3f) >> 1;
        uint16_t *p = &b->cps_a[o];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        if (o == 0x0a / 2) build_palette(b);
        return;
    }
    if ((a >= 0x800140 && a <= 0x80017f) || (a >= 0x804140 && a <= 0x80417f)) {
        uint32_t o = (a & 0x3f) >> 1;
        uint16_t *p = &b->cps_b[o];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        if (o == 0x10 / 2) b->scanline1 = v & 0x1ff;
        if (o == 0x12 / 2) b->scanline2 = v & 0x1ff;
        return;
    }
    if (a >= 0x804040 && a <= 0x804041) { eeprom_port_w(b, v, mask); return; }
    if (a >= 0x8040e0 && a <= 0x8040e1) { if (mask & 0xff) b->objram_bank = v & 1; return; }
    if (a >= 0x900000 && a <= 0x92ffff) {
        uint16_t *p = &b->gfxram[(a - 0x900000) >> 1];
        *p = (uint16_t)((*p & ~mask) | (v & mask));
        return;
    }
    if (a >= 0xff0000) {
        if (b->dead && a >= 0xfffff0 && a <= 0xfffffb) {
            uint16_t *p = &b->output[(a - 0xfffff0) >> 1];
            *p = (uint16_t)((*p & ~mask) | (v & mask));
            return;
        }
        {
            uint16_t *p = &b->ram[(a - 0xff0000) >> 1];
            *p = (uint16_t)((*p & ~mask) | (v & mask));
        }
        return;
    }
}

/* Opcode stream: decrypted ROM. Dead boards encrypt FF0000-FFFFFF in RAM;
   the encrypted words there are fetched as opcodes too (data reads use the
   plain RAM, matching the board). */
static uint16_t op_read16(cps2_t *b, uint32_t a) {
    a &= 0xffffff;
    if (a < 0x400000) return rd16be(b->opcodes + (a & ~1u));
    return m68k_read16(b, a);
}

unsigned int m68k_read_memory_8(unsigned int a) {
    uint16_t w = m68k_read16(g_cur, a);
    return (a & 1) ? (w & 0xff) : (w >> 8);
}
unsigned int m68k_read_memory_16(unsigned int a) { return m68k_read16(g_cur, a & ~1u); }
unsigned int m68k_read_memory_32(unsigned int a) {
    return (m68k_read16(g_cur, a) << 16) | m68k_read16(g_cur, a + 2);
}
unsigned int m68k_read_immediate_16(unsigned int a) { return op_read16(g_cur, a & ~1u); }
unsigned int m68k_read_immediate_32(unsigned int a) {
    return (op_read16(g_cur, a) << 16) | op_read16(g_cur, a + 2);
}
/* PC-relative operands are instruction-stream reads on the 68000. */
unsigned int m68k_read_pcrelative_8(unsigned int a) {
    uint16_t w = op_read16(g_cur, a);
    return (a & 1) ? (w & 0xff) : (w >> 8);
}
unsigned int m68k_read_pcrelative_16(unsigned int a) { return op_read16(g_cur, a & ~1u); }
unsigned int m68k_read_pcrelative_32(unsigned int a) {
    return (op_read16(g_cur, a) << 16) | op_read16(g_cur, a + 2);
}
unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_pcrelative_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_pcrelative_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_pcrelative_32(a); }

void m68k_write_memory_8(unsigned int a, unsigned int v) {
    if (a & 1) m68k_write16(g_cur, a, v & 0xff, 0x00ff);
    else m68k_write16(g_cur, a, (v & 0xff) << 8, 0xff00);
}
void m68k_write_memory_16(unsigned int a, unsigned int v) {
    m68k_write16(g_cur, a & ~1u, (uint16_t)v, 0xffff);
}
void m68k_write_memory_32(unsigned int a, unsigned int v) {
    m68k_write16(g_cur, a, (uint16_t)(v >> 16), 0xffff);
    m68k_write16(g_cur, a + 2, (uint16_t)v, 0xffff);
}

/* ------------------------------------------------------------ Z80 */

static uint8_t z_read(void *ctx, uint16_t a) {
    cps2_t *b = (cps2_t *)ctx;
    if (a < 0x8000) return b->zrom[a];
    if (a < 0xc000) {
        uint32_t off = 0x10000u + (uint32_t)b->zbank * 0x4000u + (a - 0x8000u);
        return off < b->zrom_size ? b->zrom[off] : 0xff;
    }
    if (a < 0xd000) return b->qram[a - 0xc000];
    if (a == 0xd007) return qs_r(b->qs);
    if (a >= 0xf000) return b->zram2[a - 0xf000];
    return 0xff;
}
static void z_write(void *ctx, uint16_t a, uint8_t v) {
    cps2_t *b = (cps2_t *)ctx;
    if (a >= 0xc000 && a < 0xd000) { b->qram[a - 0xc000] = v; return; }
    if (a >= 0xd000 && a <= 0xd002) { qs_w(b->qs, a - 0xd000, v); return; }
    if (a == 0xd003) {
        int bank = v & 0x0f;
        if (0x10000u + (uint32_t)bank * 0x4000u + 0x4000u <= b->zrom_size) b->zbank = bank;
        return;
    }
    if (a >= 0xf000) { b->zram2[a - 0xf000] = v; return; }
}
static uint8_t z_in(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void z_out(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

/* ------------------------------------------------------------ video */

static void build_palette(cps2_t *b) {
    uint32_t base = cps_base_words(b, 0x0a / 2, 0x0400);
    const uint16_t *src = b->gfxram + base;
    const uint16_t *start = src;
    int ctrl = b->cps_b[0x30 / 2];
    int page, off;
    for (page = 0; page < 6; page++) {
        if ((ctrl >> page) & 1) {
            for (off = 0; off < 0x200; off++) {
                int p = *src++;
                int bright = 0x0f + ((p >> 12) << 1);
                int r = ((p >> 8) & 0x0f) * 0x11 * bright / 0x2d;
                int g = ((p >> 4) & 0x0f) * 0x11 * bright / 0x2d;
                int bl = (p & 0x0f) * 0x11 * bright / 0x2d;
                b->pal[0x200 * page + off] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
            }
        } else if (src != start) {
            src += 0x200;
        }
    }
}

/* CPS-2 bank mapper: scrolls come from the second half (bank 1). Returns
   the tile code in that layer's units, or -1 if out of range. */
static int bank_map(int type_shift, int code) {
    int c = code << type_shift;
    if (c >= 0x00000 && c <= 0x1ffff)
        return (0x20000 + (c & 0x1ffff)) >> type_shift;
    return -1;
}

/* Render one scroll layer's contribution for screen row sy (0..223). */
static void layer_line(cps2_t *b, int layer, int sy, int flip) {
    uint16_t *col = b->line_col[layer];
    uint8_t *grp = b->line_grp[layer];
    uint8_t *opq = b->line_opq[layer];
    int lc = b->cps_b[0x26 / 2];
    int vc = b->cps_a[0x22 / 2];
    int enabled, size, x;
    uint32_t mapbase;
    memset(opq, 0, 1024);
    if (layer == 0) enabled = (lc & 0x02) != 0;
    else if (layer == 1) enabled = (lc & 0x04) && (vc & 4);
    else enabled = (lc & 0x08) && (vc & 8);
    if (!enabled) return;
    size = layer == 0 ? 8 : (layer == 1 ? 16 : 32);
    mapbase = cps_base_words(b, (0x02 + layer * 2) / 2, 0x4000);
    for (x = 0; x < CPS2_W; x++) {
        int scrx = b->cps_a[(0x0c + layer * 4) / 2];
        int scry = b->cps_a[(0x0e + layer * 4) / 2];
        int py = sy + 16, px = x + 64;
        int wx, wy, tx, ty, idx, code, attr, c, fx, fy, pen;
        const uint8_t *tile;
        if (flip) { px = 511 - px; py = 255 - py; }
        if (layer == 1 && (vc & 1)) {
            int otheroffs = b->cps_a[0x20 / 2];
            uint32_t other = cps_base_words(b, 0x08 / 2, 0x0800);
            int row = (py + scry) & 0x3ff;
            scrx += b->gfxram[(other + (uint32_t)((row + otheroffs) & 0x3ff)) % GFXRAM_WORDS /* 0x18000 is not a power of two, so -1 is not a valid mask */];
        }
        wx = (px + scrx) & 0x3ff;
        wy = (py + scry) & 0x3ff;
        tx = wx / size;
        ty = wy / size;
        if (layer == 0) idx = (ty & 0x1f) + ((tx & 0x3f) << 5) + ((ty & 0x20) << 6);
        else if (layer == 1) idx = (ty & 0x0f) + ((tx & 0x3f) << 4) + ((ty & 0x30) << 6);
        else idx = (ty & 0x07) + ((tx & 0x3f) << 3) + ((ty & 0x38) << 6);
        code = b->gfxram[(mapbase + (uint32_t)idx * 2) % GFXRAM_WORDS /* 0x18000 is not a power of two, so -1 is not a valid mask */];
        attr = b->gfxram[(mapbase + (uint32_t)idx * 2 + 1) % GFXRAM_WORDS /* 0x18000 is not a power of two, so -1 is not a valid mask */];
        if (layer == 2) code &= 0x3fff;
        c = bank_map(layer == 0 ? 0 : (layer == 1 ? 1 : 3), code);
        if (c < 0) continue;
        fx = (attr & 0x20) ? 1 : 0;
        fy = (attr & 0x40) ? 1 : 0;
        if (flip) { fx = !fx; fy = !fy; }
        {
            int ix = wx % size, iy = wy % size;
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
        }
        if (pen == 15) continue;
        col[x] = (uint16_t)((attr & 0x1f) * 16 + pen + (layer == 0 ? 0x200 : (layer == 1 ? 0x400 : 0x600)));
        grp[x] = (uint8_t)((attr & 0x0180) >> 7);
        opq[x] = 1;
    }
}

/* Sprite pixels for one screen line. spr_col holds the palette index,
   spr_pri the sprite priority, spr_on whether a sprite pixel is present. */
static uint16_t spr_line_col[CPS2_W];

static void draw_sprite16(cps2_t *b, int code, int colour, int flipx, int flipy, int sx, int sy, int priority, int flip) {
    int x, y;
    const uint8_t *tile;
    if (code < 0 || (uint32_t)code >= b->n16) return;
    tile = b->t16 + (uint32_t)code * 256;
    if (flip) {
        flipx = !flipx;
        flipy = !flipy;
        sx = 512 - 16 - sx;
        sy = 256 - 16 - sy;
    }
    for (y = 0; y < 16; y++) {
        int py = sy + y - 16;
        if (py != b->spr_pri[512]) continue; /* current line stored in spare slot */
        for (x = 0; x < 16; x++) {
            int px = sx + x - 64;
            int pen;
            if (px < 0 || px >= CPS2_W) continue;
            pen = tile[(flipy ? 15 - y : y) * 16 + (flipx ? 15 - x : x)];
            if (pen == 15) continue;
            b->spr_on[px] = 1;
            b->spr_pri[px] = (uint8_t)priority;
            spr_line_col[px] = (uint16_t)((colour & 0x1f) * 16 + pen);
        }
    }
}

static void sprites_line(cps2_t *b, int sy, int flip) {
    const uint16_t *base = b->objbuf;
    int last = -4, offset = 0, q;
    int xoffs = 64 - b->output[0x08 / 2];
    int yoffs = 16 - b->output[0x0a / 2];
    memset(b->spr_on, 0, sizeof b->spr_on);
    while (offset < OBJ_WORDS) {
        if (base[offset + 1] >= 0x8000 || base[offset + 3] >= 0xff00) { last = offset - 4; break; }
        offset += 4;
    }
    if (offset >= OBJ_WORDS) last = OBJ_WORDS - 4;
    b->spr_pri[512] = (uint8_t)sy;
    for (q = 0; q <= last; q += 4) { /* forward order: later sprites overwrite earlier ones, like MAME */
        int x = base[q + 0];
        int y = base[q + 1];
        int priority = (x >> 13) & 0x07;
        int code = base[q + 2] + ((y & 0x6000) << 3);
        int colour = base[q + 3];
        int col = colour & 0x1f;
        if (colour & 0x80) {
            x += b->output[0x08 / 2];
            y += b->output[0x0a / 2];
        }
        if (colour & 0xff00) {
            int nx = ((colour & 0x0f00) >> 8) + 1;
            int ny = ((colour & 0xf000) >> 12) + 1;
            int nxs, nys;
            for (nys = 0; nys < ny; nys++)
                for (nxs = 0; nxs < nx; nxs++) {
                    int spx = (x + nxs * 16 + xoffs) & 0x3ff;
                    int spy = (y + nys * 16 + yoffs) & 0x3ff;
                    int c;
                    if (colour & 0x40) {
                        c = (colour & 0x20) ? code + (nx - 1) - nxs + 0x10 * (ny - 1 - nys)
                                            : code + nxs + 0x10 * (ny - 1 - nys);
                    } else {
                        c = (colour & 0x20) ? code + (nx - 1) - nxs + 0x10 * nys
                                            : (code & ~0xf) + ((code + nxs) & 0xf) + 0x10 * nys;
                    }
                    draw_sprite16(b, c, col, (colour & 0x20) != 0, (colour & 0x40) != 0, spx, spy, priority, flip);
                }
        } else {
            draw_sprite16(b, code, col, (colour & 0x20) != 0, (colour & 0x40) != 0,
                          (x + xoffs) & 0x3ff, (y + yoffs) & 0x3ff, priority, flip);
        }
    }
}

static void render_frame(cps2_t *b) {
    build_palette(b); /* MAME rebuilds the palette from gfxram every frame */
    int flip = (b->cps_a[0x22 / 2] & 0x8000) ? 1 : 0;
    int sy, x, i;
    int lc = b->cps_b[0x26 / 2];
    int order[4], l0, l1, l2, l3;
    int primasks[8];
    int l0pri, l1pri, l2pri;
    l0 = (lc >> 6) & 3; l1 = (lc >> 8) & 3; l2 = (lc >> 10) & 3; l3 = (lc >> 12) & 3;
    l0pri = (b->pri_ctrl >> (4 * l0)) & 0x0f;
    l1pri = (b->pri_ctrl >> (4 * l1)) & 0x0f;
    l2pri = (b->pri_ctrl >> (4 * l2)) & 0x0f;
    if (l0 == 0) { l0 = l1; l1 = 0; l0pri = l1pri; }
    if (l1 == 0) { l1 = l2; l2 = 0; l1pri = l2pri; }
    if (l2 == 0) { l2 = l3; l3 = 0; l2pri = (b->pri_ctrl >> (4 * l2)) & 0x0f; }
    (void)l3;
    order[0] = l0; order[1] = l1; order[2] = l2;
    {
        int mask0 = 0xaa, mask1 = 0xcc;
        if (l0pri > l1pri) mask0 &= ~0x88;
        if (l0pri > l2pri) mask0 &= ~0xa0;
        if (l1pri > l2pri) mask1 &= ~0xc0;
        primasks[0] = 0xff;
        for (i = 1; i < 8; i++) {
            if (i <= l0pri && i <= l1pri && i <= l2pri) { primasks[i] = 0xfe; continue; }
            primasks[i] = 0;
            if (i <= l0pri) primasks[i] |= mask0;
            if (i <= l1pri) primasks[i] |= mask1;
            if (i <= l2pri) primasks[i] |= 0xf0;
        }
    }
    for (sy = 0; sy < CPS2_H; sy++) {
        uint8_t prio[CPS2_W];
        int slot;
        for (slot = 0; slot < 3; slot++)
            if (order[slot] >= 1 && order[slot] <= 3) layer_line(b, order[slot] - 1, sy, flip);
        sprites_line(b, sy, flip);
        /* CPS-2 (MAME cps2_state::render_layers): every opaque layer pixel is
           drawn back-to-front and the priority bitmap is set to that layer's
           primask (1, 2 or 4); sprites are then drawn on top unless
           (1 << priority) is in primasks[sprite priority]. */
        for (x = 0; x < CPS2_W; x++) { b->pixels[sy * CPS2_W + x] = 0xff000000u; prio[x] = 0; }
        for (slot = 0; slot < 3; slot++) {
            int layer = order[slot] - 1;
            int pm = 1 << slot; /* 1, 2, 4 */
            if (layer < 0 || layer > 2) continue;
            for (x = 0; x < CPS2_W; x++) {
                if (!b->line_opq[layer][x]) continue;
                b->pixels[sy * CPS2_W + x] = b->pal[b->line_col[layer][x] & 0xfff];
                prio[x] = (uint8_t)pm;
            }
        }
        for (x = 0; x < CPS2_W; x++) {
            if (!b->spr_on[x]) continue;
            if ((1 << (prio[x] & 0x1f)) & primasks[b->spr_pri[x] & 7]) continue;
            b->pixels[sy * CPS2_W + x] = b->pal[spr_line_col[x] & 0xfff];
        }
    }
}

const uint32_t *cps2_pixels(const cps2_t *b) { return b->pixels; }


/* ------------------------------------------------------------ loading */

static int finish_load(cps2_t *b, char *err, size_t errlen) {
    if (!b->have_key) {
        if (err) snprintf(err, errlen, "the zip has no CPS-2 key file for %s", cps2_set_name(b->id));
        return -1;
    }
    decrypt_rom(b);
    spell_find_sites(b);
    decode_gfx(b);
    b->loaded = 1;
    cps2_reset(b);
    return 0;
}

/* ------------------------------------------------------------ D&D loading */

typedef struct ddctx {
    cps2_t *b;
    const ddset *s;
    uint8_t got[24];
    int bad;
} ddctx;

static int dd_cb(void *ctx, const char *path, const uint8_t *data, uint32_t size) {
    ddctx *D = (ddctx *)ctx;
    uint32_t sum = (uint32_t)crc32(0, data, size);
    int i;
    (void)path;
    for (i = 0; i < D->s->count; i++) {
        const ddrom *r = &dd_roms[D->s->first + i];
        romdef rd;
        if (D->got[i] || r->crc != sum || r->size != size) continue;
        rd.name = r->name; rd.region = r->region; rd.offset = r->offset; rd.size = r->size; rd.crc = r->crc; rd.step = 1;
        place(D->b, &rd, data, size);
        D->got[i] = 1;
        blog(D->b, "ROM %s %u bytes CRC %08x ok\n", r->name, size, sum);
        return 0;
    }
    return 0;
}

static int dd_load_zip_mem(cps2_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    ddctx D;
    int i, missing = 0;
    memset(&D, 0, sizeof D);
    D.b = b;
    D.s = &dd_sets[b->id - CPS2_DDSOM];
    b->have_key = 0;
    if (!zip || zip_size < 22 || zip_each(zip, zip_size, dd_cb, &D) != 0) {
        if (err) snprintf(err, errlen, "not a readable zip");
        return -1;
    }
    for (i = 0; i < D.s->count; i++) {
        if (!D.got[i]) {
            blog(b, "MISSING %s\n", dd_roms[D.s->first + i].name);
            if (err && !err[0]) snprintf(err, errlen, "zip is missing %s", dd_roms[D.s->first + i].name);
            missing++;
        }
    }
    if (missing) return -1;
    blog(b, "CPS-2 set %s: %d files ok\n", cps2_set_name(b->id), D.s->count);
    return finish_load(b, err, errlen);
}

int cps2_load_zip_mem(cps2_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    loadctx L;
    const setdef *s;
    int i, n = 0;
    if (err && errlen) err[0] = 0;
    b->log_len = 0;
    b->log[0] = 0;
    if (cps2_is_dd(b->id)) return dd_load_zip_mem(b, zip, zip_size, err, errlen);
    s = &sets[b->id - 16];
    memset(&L, 0, sizeof L);
    L.b = b;
    L.list[n++] = (romdef){ s->p3, 0, 0x000000, 0x80000, s->c3, 2 };
    L.list[n++] = (romdef){ s->p4, 0, 0x080000, 0x80000, s->c4, 2 };
    for (i = 0; i < (int)(sizeof common_roms / sizeof common_roms[0]); i++) {
        romdef r = common_roms[i];
        if (s->p6 && strcmp(r.name, "avp.06") == 0) { r.name = s->p6; r.crc = s->c6; }
        L.list[n++] = r;
    }
    L.list[n++] = (romdef){ s->key, 4, 0, 20, s->ck, 1 };
    L.n = n;
    b->have_key = 0;
    if (!zip || zip_size < 22 || zip_each(zip, zip_size, load_cb, &L) != 0) {
        if (err) snprintf(err, errlen, "not a readable zip");
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (!L.got[i]) {
            blog(b, "MISSING %s\n", L.list[i].name);
            if (err && !err[0]) snprintf(err, errlen, "zip is missing %s", L.list[i].name);
        }
    }
    if (err && err[0]) return -1;
    if (L.bad) {
        if (err) snprintf(err, errlen, "ROM check failed (size or CRC differs from the MAME set)");
        return -1;
    }
    blog(b, "CPS-2 set %s: %d files ok\n", cps2_set_name(b->id), n);
    return finish_load(b, err, errlen);
}

/* Phase 8b: fast set check from the zip Central Directory (names, stored
   sizes and stored CRC-32s), without inflating any ROM and without the
   opcode decryption / GFX decode that a full load does. The full CRC check
   still happens when the game is actually loaded or packed. */
typedef struct cdent { char path[300]; uint32_t size, crc; } cdent;

static int cd_list(const uint8_t *zip, size_t sz, cdent **out, int *count) {
    const uint8_t *eocd = find_eocd(zip, sz);
    uint32_t cd;
    uint16_t entries, e;
    cdent *list;
    int k = 0;
    if (!eocd) return -1;
    entries = ru16(eocd + 10);
    cd = ru32(eocd + 16);
    list = (cdent *)calloc(entries ? entries : 1, sizeof *list);
    if (!list) return -1;
    for (e = 0; e < entries; e++) {
        uint16_t nl, xl, cl;
        const uint8_t *h;
        if ((uint64_t)cd + 46 > sz) break;
        h = zip + cd;
        if (ru32(h) != 0x02014b50u) break;
        nl = ru16(h + 28); xl = ru16(h + 30); cl = ru16(h + 32);
        if ((uint64_t)cd + 46 + nl > sz) break;
        if (nl < sizeof list[k].path && !(nl && h[46 + nl - 1] == '/')) {
            memcpy(list[k].path, h + 46, nl);
            list[k].path[nl] = 0;
            list[k].crc = ru32(h + 16);
            list[k].size = ru32(h + 24);
            k++;
        }
        cd += 46u + nl + xl + cl;
    }
    *out = list;
    *count = k;
    return 0;
}

static int dd_set_present(cps2_machine id, const cdent *l, int n) {
    const ddset *s = &dd_sets[id - CPS2_DDSOM];
    int i, k;
    for (i = 0; i < s->count; i++) {
        const ddrom *r = &dd_roms[s->first + i];
        int hit = 0;
        for (k = 0; k < n && !hit; k++) hit = l[k].crc == r->crc && l[k].size == r->size;
        if (!hit) return 0;
    }
    return s->count > 0;
}

static int avsp_set_present(cps2_machine id, const cdent *l, int n) {
    const setdef *s = &sets[id - 16];
    romdef list[20];
    int cnt = 0, i, k;
    list[cnt++] = (romdef){ s->p3, 0, 0, 0x80000, s->c3, 2 };
    list[cnt++] = (romdef){ s->p4, 0, 0, 0x80000, s->c4, 2 };
    for (i = 0; i < (int)(sizeof common_roms / sizeof common_roms[0]); i++) {
        romdef r = common_roms[i];
        if (s->p6 && strcmp(r.name, "avp.06") == 0) { r.name = s->p6; r.crc = s->c6; }
        list[cnt++] = r;
    }
    list[cnt++] = (romdef){ s->key, 4, 0, 20, s->ck, 1 };
    for (i = 0; i < cnt; i++) {
        const romdef *r = &list[i];
        int got = 0;
        for (k = 0; k < n && !got; k++) {
            const char *dir = s->dir;
            int hit = path_is(l[k].path, dir, r->name);
            if (!hit && dir[0] && r->region != 4) {
                int own = 0, j;
                for (j = 0; j < 6; j++)
                    if (j != id - 16 && path_is(l[k].path, sets[j].dir[0] ? sets[j].dir : "\x01", r->name)) own = 1;
                if (!own) hit = path_is(l[k].path, "", r->name);
            }
            if (hit && l[k].size == r->size && l[k].crc == r->crc) got = 1;
        }
        if (!got) return 0;
    }
    return 1;
}

static int set_present(cps2_machine id, const cdent *l, int n) {
    if (!cps2_is_machine(id)) return 0;
    return cps2_is_dd(id) ? dd_set_present(id, l, n) : avsp_set_present(id, l, n);
}

int cps2_zip_set_ok(cps2_machine id, const uint8_t *zip, size_t zip_size) {
    cdent *l = NULL;
    int n = 0, ok;
    if (!zip || cd_list(zip, zip_size, &l, &n) != 0) return 0;
    ok = set_present(id, l, n);
    free(l);
    return ok;
}

int cps2_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max) {
    cdent *l = NULL;
    int n = 0, i, k = 0;
    if (!zip || cd_list(zip, zip_size, &l, &n) != 0) return 0;
    for (i = 16; i <= CPS2_LAST && k < max; i++)
        if (set_present((cps2_machine)i, l, n)) ids[k++] = i;
    free(l);
    return k;
}

int cps2_load_zip(cps2_t *b, const char *path, char *err, size_t errlen) {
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
    rc = cps2_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

typedef struct dspctx { cps2_t *b; int ok; } dspctx;
static int dsp_cb(void *ctx, const char *path, const uint8_t *data, uint32_t size) {
    dspctx *D = (dspctx *)ctx;
    char p[300];
    const char *base;
    norm_path(path, p, sizeof p);
    base = strrchr(p, '/');
    base = base ? base + 1 : p;
    if (strcmp(base, "dl-1425.bin") == 0 && size >= 0x2000) D->ok = qs_set_dsp_rom(D->b->qs, data, size);
    return 0;
}
int cps2_load_qsound_zip_mem(cps2_t *b, const uint8_t *zip, size_t n) {
    dspctx D;
    D.b = b; D.ok = 0;
    if (zip && n >= 22) zip_each(zip, n, dsp_cb, &D);
    if (D.ok) blog(b, "QSound DSP tables: dl-1425.bin from qsound.zip\n");
    return D.ok;
}

/* gamebin: "APG1", id, count, then named chunks of the raw regions and key */
static void put32(FILE *f, uint32_t v) { uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) }; fwrite(b, 1, 4, f); }
static int get32(FILE *f, uint32_t *v) { uint8_t b[4]; if (fread(b, 1, 4, f) != 4) return -1; *v = ru32(b); return 0; }
static int put_chunk(FILE *f, const char *name, const uint8_t *d, uint32_t n) {
    char nm[16];
    memset(nm, 0, sizeof nm);
    memcpy(nm, name, strlen(name));
    if (fwrite(nm, 1, 16, f) != 16) return -1;
    put32(f, n);
    return fwrite(d, 1, n, f) == n ? 0 : -1;
}

int cps2_write_gamebin(const cps2_t *b, FILE *out) {
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 5);
    if (put_chunk(out, "maincpu", b->rom, ROM_SIZE)) return -1;
    if (put_chunk(out, "gfx", b->gfx_raw ? b->gfx_raw : b->gfx, b->gfx_size)) return -1;
    if (put_chunk(out, "audiocpu", b->zrom, b->zrom_size)) return -1;
    if (put_chunk(out, "qsound", b->qsrom, QS_SIZE)) return -1;
    if (put_chunk(out, "key", b->key, 20)) return -1;
    return 0;
}

int cps2_read_gamebin(cps2_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, i, size;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if (!cps2_is_machine((int)id) || n != 5) return -1;
    b->id = (cps2_machine)id;
    b->have_key = 0;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "maincpu") == 0) { dst = b->rom; want = ROM_SIZE; }
        else if (strcmp(nm, "gfx") == 0) { dst = b->gfx; want = b->gfx_size; }
        else if (strcmp(nm, "audiocpu") == 0) { dst = b->zrom; want = b->zrom_size; }
        else if (strcmp(nm, "qsound") == 0) { dst = b->qsrom; want = QS_SIZE; }
        else if (strcmp(nm, "key") == 0) { dst = b->key; want = 20; b->have_key = 1; }
        if (!dst || size != want) return -1;
        if (fread(dst, 1, size, in) != size) return -1;
    }
    blog(b, "CPS-2 set %s from embedded game image\n", cps2_set_name(b->id));
    return finish_load(b, NULL, 0);
}

/* ------------------------------------------------------------ run */

void cps2_reset(cps2_t *b) {
    memset(b->ram, 0, sizeof b->ram);
    memset(b->qram, 0, sizeof b->qram);
    memset(b->cps_a, 0, sizeof b->cps_a);
    memset(b->cps_b, 0, sizeof b->cps_b);
    memset(b->output, 0, sizeof b->output);
    memset(b->objbuf, 0, sizeof b->objbuf);
    b->objram_bank = 0;
    b->pri_ctrl = 0;
    b->scanline1 = b->scanline2 = 262;
    b->scancalls = 0;
    b->zbank = 0;
    b->z80_reset = 1;
    b->z80_debt = 0;
    b->z80_irq_acc = 0;
    ee93_init(&b->ee);
    {
        int i;
        for (i = 0; i < 64; i++) b->ee.mem[i] = 0xffff;
    }
    qs_reset(b->qs);
    b->aq_head = b->aq_count = 0;
    b->rs_primed = 0;
    b->rs_pos = 0;
    b->snd_acc = 0;
    b->zbus.read = z_read; b->zbus.write = z_write; b->zbus.in = z_in; b->zbus.out = z_out; b->zbus.ctx = b;
    b->z80.bus = &b->zbus;
    z80_reset(&b->z80);
    g_cur = b;
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
}

static void latch_objram(cps2_t *b) {
    b->pri_ctrl = b->output[0x04 / 2];
    memcpy(b->objbuf, objbase(b), sizeof b->objbuf);
}

static void push_audio(cps2_t *b, int16_t l, int16_t r) {
    /* resample 24038.46 -> 44100 with linear interpolation */
    const double step = (60000000.0 / 2.0 / 1248.0) / 44100.0;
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

static void run_z80(cps2_t *b, double cycles) {
    if (b->z80_reset) return;
    b->z80_debt += cycles;
    while (b->z80_debt > 0) {
        int t;
        /* The IRQ line stays asserted for one instruction, then drops. */
        int drop_irq = b->z80_irq_hold;
        t = z80_step(&b->z80);
        if (drop_irq) { b->z80.irq = 0; b->z80_irq_hold = 0; }
        if (t <= 0) t = 4;
        b->z80_debt -= t;
        b->z80_irq_acc += t;
        if (b->z80_irq_acc >= 8000000.0 / 250.0) {
            b->z80_irq_acc -= 8000000.0 / 250.0;
            b->z80.irq = 1;
            b->z80_irq_hold = 1;
        }
    }
}

void cps2_frame(cps2_t *b) {
    const double m68k_per_line = 16000000.0 * 0.7375 / CPS2_FPS / 262.0;
    const double z80_per_line = 8000000.0 / CPS2_FPS / 262.0;
    const double snd_per_line = (60000000.0 / 2.0 / 1248.0) / CPS2_FPS / 262.0;
    int line;
    g_cur = b;
    for (line = 0; line < 262; line++) {
        double debt = m68k_per_line;
        if (line == 0) b->scancalls = 0;
        if (b->cps_b[0x10 / 2] & 0x8000) b->cps_b[0x10 / 2] &= 0x1ff;
        if (b->cps_b[0x12 / 2] & 0x8000) b->cps_b[0x12 / 2] &= 0x1ff;
        if (b->scanline1 == line || (b->scanline1 < line && !b->scancalls)) {
            b->cps_b[0x10 / 2] = 0;
            m68k_set_irq(4); /* raster IRQ: IPL2 */
            b->scancalls++;
        }
        if (b->scanline2 == line || (b->scanline2 < line && !b->scancalls)) {
            b->cps_b[0x12 / 2] = 0;
            m68k_set_irq(4); /* raster IRQ: IPL2 */
            b->scancalls++;
        }
        if (line == 240) {
            b->cps_b[0x10 / 2] = (uint16_t)b->scanline1;
            b->cps_b[0x12 / 2] = (uint16_t)b->scanline2;
            m68k_set_irq(2); /* vblank IRQ: IPL1 */
            latch_objram(b);
        }
        while (debt > 0) {
            int used = m68k_execute(32);
            debt -= used > 0 ? used : 4;
        }
        m68k_set_irq(0);
        run_z80(b, z80_per_line);
        b->snd_acc += snd_per_line;
        while (b->snd_acc >= 1.0) {
            int16_t l, r;
            qs_sample(b->qs, &l, &r);
            push_audio(b, l, r);
            b->snd_acc -= 1.0;
        }
    }
    render_frame(b);
}

int cps2_audio_avail(const cps2_t *b) { return b->aq_count; }
int cps2_audio_take(cps2_t *b, int16_t *lr, int frames) {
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

void cps2_set_controls(cps2_t *b, const cps2_controls *c) { b->ctl = *c; }

size_t cps2_nvram_size(void) { return 128; }
void cps2_nvram_save(const cps2_t *b, uint8_t *out) {
    int i;
    for (i = 0; i < 64; i++) { out[i * 2] = (uint8_t)(b->ee.mem[i] >> 8); out[i * 2 + 1] = (uint8_t)b->ee.mem[i]; }
}
int cps2_nvram_load(cps2_t *b, const uint8_t *in, size_t n) {
    if (n != 128) return -1;
    ee93_load_be(&b->ee, in, n);
    return 0;
}
uint32_t cps2_pc(const cps2_t *b) { g_cur = (cps2_t *)b; return m68k_get_reg(NULL, M68K_REG_PC); }

uint16_t cps2_ram16(const cps2_t *b, uint32_t addr) {
    if (addr < 0xff0000 || addr > 0xfffffe) return 0;
    return b->ram[((addr & 0xffff) >> 1)];
}

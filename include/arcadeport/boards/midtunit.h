#ifndef ARCADEPORT_BOARDS_MIDTUNIT_H
#define ARCADEPORT_BOARDS_MIDTUNIT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Midway T-Unit (Phase 16): TMS34010 @ 50 MHz, 400x254 @ 54.706840 Hz,
   T-Unit DMA blitter, 32768-colour xRGB555 palette, 512 KB RAM, 16 KB CMOS
   NVRAM, per-game protection, and Williams ADPCM sound board (MC6809E @ 2 MHz,
   YM2151 @ 3.579545 MHz, OKI M6295 @ 1 MHz, AD7524 DAC).
   First supported title: Mortal Kombat (mk rev 5.0, mkr4 rev 4.0).
   Designed to be shared by Mortal Kombat II and NBA Jam in later runs.
   Hardware behaviour follows the BSD-3-Clause MAME midtunit driver. */

enum {
    MIDTUNIT_W = 400,
    MIDTUNIT_H = 254,
    MIDTUNIT_PLAYERS = 4,
    MIDTUNIT_BUTTONS = 6,
    MIDTUNIT_NV_SIZE = 0x4000 /* 16 KB CMOS NVRAM (8192 x 16-bit words) */
};

#define MIDTUNIT_FPS 54.706840

#define MIDTUNIT_FIRST 512
typedef int midtunit_machine;

int midtunit_set_count(void);
int midtunit_is_machine(int id);
const char *midtunit_set_name(midtunit_machine m);
const char *midtunit_parent_name(midtunit_machine m);
const char *midtunit_title(midtunit_machine m);
int midtunit_machine_by_set(const char *set); /* 0 if unknown */
int midtunit_is_nbajam(midtunit_machine m);
int midtunit_is_mk2(midtunit_machine m);
int midtunit_num_players(midtunit_machine m);

typedef struct midtunit midtunit_t;

typedef struct midtunit_controls {
    int up[4], down[4], left[4], right[4];
    /* MK: 0=High Punch, 1=Block, 2=High Kick, 3=Low Punch, 4=Low Kick, 5=Block 2
       NBA Jam: 0=Shoot/Block, 1=Pass/Steal, 2=Turbo */
    int btn[4][6];
    int coin[4], start[4];
    int service;
} midtunit_controls;

midtunit_t *midtunit_create(midtunit_machine m);
void midtunit_destroy(midtunit_t *b);
void midtunit_reset(midtunit_t *b);
midtunit_machine midtunit_machine_id(const midtunit_t *b);

int midtunit_load_zip_mem(midtunit_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int midtunit_load_zip(midtunit_t *b, const char *path, char *err, size_t errlen);
const char *midtunit_load_log(const midtunit_t *b);
int midtunit_zip_set_ok(midtunit_machine id, const uint8_t *zip, size_t zip_size);
int midtunit_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int midtunit_write_gamebin(const midtunit_t *b, FILE *out);
int midtunit_read_gamebin(midtunit_t *b, FILE *in);

void midtunit_set_controls(midtunit_t *b, const midtunit_controls *c);
void midtunit_frame(midtunit_t *b);
const uint32_t *midtunit_pixels(const midtunit_t *b); /* 400x254 ARGB8888 */

/* CMOS NVRAM (16 KB, saved as .nv next to the exe) */
const uint8_t *midtunit_nvram(const midtunit_t *b);
void midtunit_set_nvram(midtunit_t *b, const uint8_t *data, size_t n);

void midtunit_set_audio_rate(midtunit_t *b, int rate);
int midtunit_audio_avail(const midtunit_t *b);
int midtunit_audio_take(midtunit_t *b, int16_t *out, int max);
void midtunit_audio_drop(midtunit_t *b, int keep);

/* Debug / verification helpers */
uint32_t midtunit_pc(const midtunit_t *b);
uint16_t midtunit_peek_ram(const midtunit_t *b, uint32_t word_offset);
unsigned long midtunit_frames_run(const midtunit_t *b);
void midtunit_set_trace(midtunit_t *b, FILE *f, uint64_t max_insns);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_BOARDS_MIDTUNIT_H */

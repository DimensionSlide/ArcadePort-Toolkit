#ifndef ARCADEPORT_BOARDS_CPS1_H
#define ARCADEPORT_BOARDS_CPS1_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Capcom CPS-1 (Phase 14): MC68000 @ 10 MHz, Z80 sound CPU @ 3.579545 MHz with a
   YM2151 FM chip and an OKI MSM6295 ADPCM player, CPS-A / CPS-B video custom
   chips (384 x 224, three scrolling tile layers, 16x16 objects, six 12-bit RGB
   + brightness palette pages, rowscroll and layer-priority masks). The three
   games of this phase are Street Fighter II: The World Warrior, Champion
   Edition and Hyper Fighting (six buttons, CPS-B extra-button input port).
   Behaviour follows the BSD-3-Clause MAME cps1 driver as a hardware reference;
   the code is original. The 68000 is the Musashi core (MIT) shared with CPS-2. */

enum { CPS1_W = 384, CPS1_H = 224, CPS1_PLAYERS = 2 };
#define CPS1_FPS 59.637405
#define CPS1_FIRST 320

typedef int cps1_machine;

int cps1_set_count(void);
int cps1_is_machine(int id);
const char *cps1_set_name(cps1_machine m);    /* MAME set, e.g. "sf2" */
const char *cps1_parent_name(cps1_machine m); /* "" for a parent set */
const char *cps1_title(cps1_machine m);
int cps1_machine_by_set(const char *set);      /* 0 if unknown */

typedef struct cps1 cps1_t;

/* Held inputs, 1 = pressed. btn[p][0..5] = Jab, Strong, Fierce punch, Short, Forward, Roundhouse kick. */
typedef struct cps1_controls {
    int up[2], down[2], left[2], right[2];
    int btn[2][6];
    int start[2], coin[2];
    int service;
} cps1_controls;

cps1_t *cps1_create(cps1_machine m);
void cps1_destroy(cps1_t *b);
void cps1_reset(cps1_t *b);
cps1_machine cps1_machine_id(const cps1_t *b);

/* Loads this set's ROMs from a MAME zip in memory (merged zips keep clones in sub-folders, so
   files are found by size and CRC-32 anywhere in the archive). Every CRC is checked. 0 = ok. */
int cps1_load_zip_mem(cps1_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int cps1_load_zip(cps1_t *b, const char *path, char *err, size_t errlen);
const char *cps1_load_log(const cps1_t *b);

/* Fast checks that read only the zip Central Directory (stored sizes and CRC-32s, no inflate). */
int cps1_zip_set_ok(cps1_machine id, const uint8_t *zip, size_t zip_size);
int cps1_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

/* Standalone game image (APG1, machine id, raw ROM regions). */
int cps1_write_gamebin(const cps1_t *b, FILE *out);
int cps1_read_gamebin(cps1_t *b, FILE *in);

void cps1_set_controls(cps1_t *b, const cps1_controls *c);
/* Runs one frame; draws 384x224 ARGB and queues stereo audio. */
void cps1_frame(cps1_t *b);
void cps1_frame_novideo(cps1_t *b); /* runs CPUs + sound identically, skips framebuffer render */
const uint32_t *cps1_pixels(const cps1_t *b);

/* Stereo 44.1 kHz samples from the last frame(s): interleaved L,R. */
int cps1_audio_avail(const cps1_t *b);
int cps1_audio_take(cps1_t *b, int16_t *lr, int frames);

uint32_t cps1_pc(const cps1_t *b);
uint16_t cps1_ram16(const cps1_t *b, uint32_t addr);
uint16_t cps1_read16(const cps1_t *b, uint32_t addr); /* any 68000 address: ports, CPS-B, RAM */
/* Test hooks: CPS-B register (word index) and the 6 palette pages. */
uint16_t cps1_cpsb(const cps1_t *b, int word);

#ifdef __cplusplus
}
#endif
#endif

#ifndef ARCADEPORT_BOARDS_CPS2_H
#define ARCADEPORT_BOARDS_CPS2_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Capcom CPS-2 (68000 + Z80/QSound). Hardware behaviour follows the
   BSD-3-Clause MAME CPS-2 driver as a reference; see third_party/. */

enum {
    CPS2_W = 384,
    CPS2_H = 224,
    CPS2_PLAYERS = 4
};
#define CPS2_FPS 59.637405

typedef enum cps2_machine {
    CPS2_AVSP = 16,   /* Europe */
    CPS2_AVSPU = 17,  /* USA */
    CPS2_AVSPJ = 18,  /* Japan */
    CPS2_AVSPA = 19,  /* Asia */
    CPS2_AVSPH = 20,  /* Hispanic */
    CPS2_AVSPD = 21,  /* Europe Phoenix Edition (bootleg, dead board) */
    /* Phase 8: Dungeons & Dragons, 4 players / 4 buttons.
       ddsom sets 22..35, ddtod sets 36..48 (order of the set table). */
    CPS2_DDSOM = 22,
    CPS2_DDTOD = 36,
    CPS2_LAST = 48
} cps2_machine;

int cps2_is_machine(int id);

typedef struct cps2 cps2_t;

/* Held inputs, 1 = pressed. [0..3] = players 1..4 (P4 and b4 only used by
   4-player / 4-button games such as ddtod and ddsom). */
typedef struct cps2_controls {
    int up[4], down[4], left[4], right[4];
    int b1[4], b2[4], b3[4], b4[4];
    int start[4], coin[4];
    int service;
} cps2_controls;

cps2_t *cps2_create(cps2_machine m);
void cps2_destroy(cps2_t *b);
void cps2_reset(cps2_t *b);
cps2_machine cps2_machine_id(const cps2_t *b);
const char *cps2_set_name(cps2_machine m);
const char *cps2_title(cps2_machine m);

/* Load one region/variant from a MAME zip in memory (merged zips keep
   clones in subfolders). Checks sizes and CRCs. 0 on success. */
int cps2_load_zip_mem(cps2_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int cps2_load_zip(cps2_t *b, const char *path, char *err, size_t errlen);
/* Optional QSound DSP table ROM (dl-1425.bin, 8 KiB used), from the user's
   own qsound.zip. Without it the HLE uses built-in approximate tables. */
int cps2_load_qsound_zip_mem(cps2_t *b, const uint8_t *zip, size_t n);

/* Standalone game image (APG1, machine id, regions + key). */
int cps2_write_gamebin(const cps2_t *b, FILE *out);
int cps2_read_gamebin(cps2_t *b, FILE *in);

const char *cps2_load_log(const cps2_t *b);

void cps2_set_controls(cps2_t *b, const cps2_controls *c);
/* Run one frame; draws 384x224 ARGB and queues stereo audio. */
void cps2_frame(cps2_t *b);
const uint32_t *cps2_pixels(const cps2_t *b);

/* Stereo 44.1 kHz samples from the last frame(s): interleaved L,R. */
int cps2_audio_avail(const cps2_t *b);  /* stereo frames queued */
int cps2_audio_take(cps2_t *b, int16_t *lr, int frames);

/* 93C46 EEPROM (128 bytes). */
size_t cps2_nvram_size(void);
void cps2_nvram_save(const cps2_t *b, uint8_t *out);
int cps2_nvram_load(cps2_t *b, const uint8_t *in, size_t n);

uint32_t cps2_pc(const cps2_t *b);
uint16_t cps2_ram16(const cps2_t *b, uint32_t addr);
/* 1 for ddtod / ddsom sets (4 players, 4 buttons, spell-pause patch applies). */
int cps2_is_dd(cps2_machine m);
/* Phase 9: opt-in "No Spell-Pause" (default off, arcade behaviour). Only
   meaningful for ddtod / ddsom; cps2_spell_sites() is 0 when the option is
   not available for the loaded set. Reversible at any time; it patches the
   in-memory opcode image only, never the ROM files. */
void cps2_set_no_spell_pause(cps2_t *b, int on);
int cps2_no_spell_pause(const cps2_t *b);
int cps2_spell_sites(const cps2_t *b);
int cps2_spell_flag(const cps2_t *b);

#ifdef __cplusplus
}
#endif
#endif

/* Phase 8b: fast checks that read only the zip Central Directory (stored
   sizes and CRC-32s, no decompression). cps2_zip_variants lists every
   supported CPS-2 set fully present in the zip (machine ids), returns count. */
int cps2_zip_set_ok(cps2_machine id, const uint8_t *zip, size_t zip_size);
int cps2_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

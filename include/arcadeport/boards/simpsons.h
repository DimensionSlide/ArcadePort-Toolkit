#ifndef ARCADEPORT_BOARDS_SIMPSONS_H
#define ARCADEPORT_BOARDS_SIMPSONS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Konami GX072 — The Simpsons (Phase 17):
   Konami 053248 CPU @ 3 MHz (24 MHz / 8), 288x224 @ 59.185606 Hz,
   K052109+K051962 3-layer tilemaps, K053246+K053247 sprites, K053251 priority,
   ER5911 128-byte serial EEPROM, Z80 @ 3.579545 MHz + YM2151 + K053260.
   Hardware behaviour follows the BSD-3-Clause MAME 0.276 simpsons driver
   (Ernesto Corvi) and Konami chip drivers. */

enum {
    SIMPSONS_W       = 288,
    SIMPSONS_H       = 224,
    SIMPSONS_PLAYERS = 4,
    SIMPSONS_BUTTONS = 2, /* 0=Attack, 1=Jump */
    SIMPSONS_NV_SIZE = 128
};

#define SIMPSONS_FPS (6000000.0 / (384.0 * 264.0)) /* 59.185606 Hz */

#define SIMPSONS_FIRST 600
typedef int simpsons_machine;

int simpsons_set_count(void);
int simpsons_is_machine(int id);
const char *simpsons_set_name(simpsons_machine m);
const char *simpsons_parent_name(simpsons_machine m);
const char *simpsons_title(simpsons_machine m);
int simpsons_machine_by_set(const char *set); /* 0 if unknown */
int simpsons_num_players(simpsons_machine m); /* 4 or 2 */

typedef struct simpsons simpsons_t;

typedef struct simpsons_controls {
    int up[4], down[4], left[4], right[4];
    int btn[4][2]; /* 0=Attack, 1=Jump */
    int coin[4], start[4];
    int service;
    int test;
} simpsons_controls;

simpsons_t *simpsons_create(simpsons_machine m);
void simpsons_destroy(simpsons_t *b);
void simpsons_reset(simpsons_t *b);
simpsons_machine simpsons_machine_id(const simpsons_t *b);

int simpsons_load_zip_mem(simpsons_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int simpsons_load_zip(simpsons_t *b, const char *path, char *err, size_t errlen);
const char *simpsons_load_log(const simpsons_t *b);
int simpsons_zip_set_ok(simpsons_machine id, const uint8_t *zip, size_t zip_size);
int simpsons_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int simpsons_write_gamebin(const simpsons_t *b, FILE *out);
int simpsons_read_gamebin(simpsons_t *b, FILE *in);

void simpsons_set_controls(simpsons_t *b, const simpsons_controls *c);
void simpsons_frame(simpsons_t *b);
const uint32_t *simpsons_pixels(const simpsons_t *b); /* 288x224 ARGB8888 */

/* ER5911 EEPROM (128 bytes, saved as .nv next to exe) */
const uint8_t *simpsons_nvram(const simpsons_t *b);
void simpsons_set_nvram(simpsons_t *b, const uint8_t *data, size_t n);

void simpsons_set_audio_rate(simpsons_t *b, int rate);
int simpsons_audio_avail(const simpsons_t *b);
int simpsons_audio_take(simpsons_t *b, int16_t *out, int max);
void simpsons_audio_drop(simpsons_t *b, int keep);

/* Debug / verification helpers */
uint16_t simpsons_pc(const simpsons_t *b);
uint8_t  simpsons_peek_ram(const simpsons_t *b, uint16_t offset); /* 0..0x1fff */
unsigned long simpsons_frames_run(const simpsons_t *b);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_BOARDS_SIMPSONS_H */

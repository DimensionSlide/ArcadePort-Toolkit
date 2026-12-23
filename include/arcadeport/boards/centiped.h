#ifndef ARCADEPORT_BOARDS_CENTIPED_H
#define ARCADEPORT_BOARDS_CENTIPED_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Atari Centipede (Phase 15): 6502 at 1.512 MHz, one POKEY, 1 KB work RAM, 32x30 tile playfield, 16 8x16 sprites,
   colours from a 16-byte palette RAM (no colour PROM), an ER2055 64-byte EAROM for the high scores, a trackball
   (4-bit counter plus direction latch for each axis) and a watchdog. Vertical 240x256 picture.
   Hardware behaviour follows the BSD-3-Clause MAME centiped driver as a reference. */

enum { CENTIPED_W = 240, CENTIPED_H = 256, CENTIPED_NATIVE_W = 256, CENTIPED_NATIVE_H = 240, CENTIPED_PLAYERS = 2, CENTIPED_NV_SIZE = 64 };
#define CENTIPED_FPS 60.0

#define CENTIPED_FIRST 480
typedef int centiped_machine;

int centiped_set_count(void);
int centiped_is_machine(int id);
const char *centiped_set_name(centiped_machine m);
const char *centiped_parent_name(centiped_machine m); /* "" for a parent set */
const char *centiped_title(centiped_machine m);
int centiped_machine_by_set(const char *set);          /* 0 if unknown */

typedef struct centiped centiped_t;

/* Trackball counts added per frame while a direction is held (keyboard / pad); a mouse adds its own counts. */
#define CENTIPED_KEY_STEP 4

typedef struct centiped_controls {
    int up[2], down[2], left[2], right[2]; /* trackball (keys / stick / d-pad), also the joystick bits of test mode */
    int dx[2], dy[2];                      /* extra trackball counts for this frame (mouse), right / down positive */
    int fire[2];
    int coin[2], start[2];
    int service;
} centiped_controls;

centiped_t *centiped_create(centiped_machine m);
void centiped_destroy(centiped_t *b);
void centiped_reset(centiped_t *b);
centiped_machine centiped_machine_id(const centiped_t *b);

int centiped_load_zip_mem(centiped_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int centiped_load_zip(centiped_t *b, const char *path, char *err, size_t errlen);
const char *centiped_load_log(const centiped_t *b);
int centiped_zip_set_ok(centiped_machine id, const uint8_t *zip, size_t zip_size);
int centiped_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int centiped_write_gamebin(const centiped_t *b, FILE *out);
int centiped_read_gamebin(centiped_t *b, FILE *in);

/* Inputs are taken at the start of the next frame, like MAME's frame callback. */
void centiped_set_controls(centiped_t *b, const centiped_controls *c);
void centiped_frame(centiped_t *b);                   /* one 60 Hz frame */
const uint32_t *centiped_pixels(const centiped_t *b); /* 240x256 ARGB at vblank */

/* High-score EAROM (ER2055, 64 bytes, blank = 0xff). */
const uint8_t *centiped_nvram(const centiped_t *b);
void centiped_set_nvram(centiped_t *b, const uint8_t *data, size_t n);

void centiped_set_audio_rate(centiped_t *b, int rate);
int centiped_audio_avail(const centiped_t *b);
int centiped_audio_take(centiped_t *b, int16_t *out, int max);
void centiped_audio_drop(centiped_t *b, int keep);

uint32_t centiped_pc(const centiped_t *b);
uint8_t centiped_peek(centiped_t *b, uint16_t addr);
uint8_t centiped_peek_ram(const centiped_t *b, uint16_t addr); /* work RAM 0000-03ff at the start of the last vertical blank */
unsigned long centiped_frames_run(const centiped_t *b);
unsigned long centiped_watchdog_resets(const centiped_t *b);
void centiped_set_rndlog(FILE *f); /* test hook: logs each value read from POKEY's RANDOM register (one byte per read) */

#ifdef __cplusplus
}
#endif
#endif

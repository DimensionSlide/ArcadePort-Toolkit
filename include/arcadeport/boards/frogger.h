#ifndef ARCADEPORT_BOARDS_FROGGER_H
#define ARCADEPORT_BOARDS_FROGGER_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Konami Frogger (Phase 15): Galaxian-style video board with Frogger's own address map, two Intel 8255
   ports that connect the main Z80 (3.072 MHz) to a second Z80 (1.79 MHz) driving one AY-3-8910.
   Tilemap of 32 columns that scroll vertically on their own (the water and the traffic lanes),
   8 sprites, 32-colour PROM palette, blue background split. Vertical 224x256 picture.
   Hardware behaviour follows the BSD-3-Clause MAME galaxian driver as a reference. */

enum { FROGGER_W = 224, FROGGER_H = 256, FROGGER_NATIVE_W = 256, FROGGER_NATIVE_H = 224, FROGGER_PLAYERS = 2 };
#define FROGGER_FPS 60.606061 /* 18.432 MHz / 1152 / 264 */

#define FROGGER_FIRST 448
typedef int frogger_machine;

int frogger_set_count(void);
int frogger_is_machine(int id);
const char *frogger_set_name(frogger_machine m);
const char *frogger_parent_name(frogger_machine m); /* "" for a parent set */
const char *frogger_title(frogger_machine m);
int frogger_machine_by_set(const char *set);         /* 0 if unknown */

typedef struct frogger frogger_t;

typedef struct frogger_controls {
    int up[2], down[2], left[2], right[2];
    int coin[2], start[2];
    int service;
} frogger_controls;

frogger_t *frogger_create(frogger_machine m);
void frogger_destroy(frogger_t *b);
void frogger_reset(frogger_t *b);
frogger_machine frogger_machine_id(const frogger_t *b);

int frogger_load_zip_mem(frogger_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int frogger_load_zip(frogger_t *b, const char *path, char *err, size_t errlen);
const char *frogger_load_log(const frogger_t *b);
int frogger_zip_set_ok(frogger_machine id, const uint8_t *zip, size_t zip_size);
int frogger_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int frogger_write_gamebin(const frogger_t *b, FILE *out);
int frogger_read_gamebin(frogger_t *b, FILE *in);

void frogger_set_controls(frogger_t *b, const frogger_controls *c); /* read by the game at the start of vertical blank, like MAME's frame callback */
void frogger_frame(frogger_t *b);                 /* one 60.6 Hz frame */
const uint32_t *frogger_pixels(const frogger_t *b); /* 224x256 ARGB at vblank */

void frogger_set_audio_rate(frogger_t *b, int rate);
int frogger_audio_avail(const frogger_t *b);
int frogger_audio_take(frogger_t *b, int16_t *out, int max);
void frogger_audio_drop(frogger_t *b, int keep);

uint32_t frogger_pc(const frogger_t *b);
uint8_t frogger_peek(frogger_t *b, uint16_t addr);
uint8_t frogger_peek_vblank(const frogger_t *b, uint16_t addr); /* main RAM 8000-87ff as it was at the start of vertical blank */
unsigned long frogger_frames_run(const frogger_t *b);

#ifdef __cplusplus
}
#endif
#endif

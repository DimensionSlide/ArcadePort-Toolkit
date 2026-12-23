#ifndef ARCADEPORT_BOARDS_DKONG_H
#define ARCADEPORT_BOARDS_DKONG_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Nintendo Donkey Kong (TKG-04 two-board set, Phase 15): Z80 at 3.072 MHz, 1 KB tile RAM, 128 sprites
   (per-scanline buffer of 16 like the hardware), P8257 DMA for the sprite list, resistor-network
   palette, MB8884 (8035) sound CPU playing the music through an 8-bit DAC plus three discrete sound
   effects (walk, jump, boom) that are approximated here. Vertical 224x256 picture. Hardware
   behaviour follows the BSD-3-Clause MAME dkong driver as a reference. */

enum { DKONG_W = 224, DKONG_H = 256, DKONG_NATIVE_W = 256, DKONG_NATIVE_H = 224, DKONG_PLAYERS = 2 };
#define DKONG_FPS 60.606061 /* 6.144 MHz / 384 / 264 */

#define DKONG_FIRST 384
typedef int dkong_machine;

int dkong_set_count(void);
int dkong_is_machine(int id);
const char *dkong_set_name(dkong_machine m);
const char *dkong_parent_name(dkong_machine m); /* "" for a parent set */
const char *dkong_title(dkong_machine m);
int dkong_machine_by_set(const char *set);       /* 0 if unknown */

typedef struct dkong dkong_t;

typedef struct dkong_controls {
    int up[2], down[2], left[2], right[2], jump[2];
    int coin[2], start[2];
    int service;
} dkong_controls;

dkong_t *dkong_create(dkong_machine m);
void dkong_destroy(dkong_t *b);
void dkong_reset(dkong_t *b);
dkong_machine dkong_machine_id(const dkong_t *b);

int dkong_load_zip_mem(dkong_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int dkong_load_zip(dkong_t *b, const char *path, char *err, size_t errlen);
const char *dkong_load_log(const dkong_t *b);
int dkong_zip_set_ok(dkong_machine id, const uint8_t *zip, size_t zip_size);
int dkong_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int dkong_write_gamebin(const dkong_t *b, FILE *out);
int dkong_read_gamebin(dkong_t *b, FILE *in);

void dkong_set_controls(dkong_t *b, const dkong_controls *c);
void dkong_frame(dkong_t *b);                 /* one 60.6 Hz frame */
const uint32_t *dkong_pixels(const dkong_t *b); /* 224x256 ARGB at vblank */

void dkong_set_audio_rate(dkong_t *b, int rate);
int dkong_audio_avail(const dkong_t *b);
int dkong_audio_take(dkong_t *b, int16_t *out, int max);
void dkong_audio_drop(dkong_t *b, int keep);

uint32_t dkong_pc(const dkong_t *b);
uint8_t dkong_peek(dkong_t *b, uint16_t addr);
unsigned long dkong_frames_run(const dkong_t *b);

#ifdef __cplusplus
}
#endif
#endif

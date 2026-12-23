#ifndef ARCADEPORT_BOARDS_GALAGA_H
#define ARCADEPORT_BOARDS_GALAGA_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Namco Galaga triple-Z80 board (Phase 11): Galaga and Dig Dug.
   Three Z80s at 3.072 MHz (main, sub, sound) share 4 KB of RAM, the Namco 06XX
   bus controller feeds NMIs to the main CPU and talks to the custom I/O chips
   (51XX coin/credit/input, 53XX DIP reader in Dig Dug, 54XX noise generator in
   Galaga), all of them modelled here as behavioural (HLE) chips so the user
   never needs namco51/53/54.zip. Video is a 36x28 character tilemap, 64
   sprites (Galaga adds the 05XX starfield, Dig Dug a playfield tilemap), the
   picture is portrait 224x288. Audio is the shared Namco WSG plus a
   filtered-noise model of the 54XX. Hardware behaviour follows the
   BSD-3-Clause MAME galaga driver as a reference. */

enum {
    GALAGA_W = 224,
    GALAGA_H = 288,
    GALAGA_NATIVE_W = 288,
    GALAGA_NATIVE_H = 224,
    GALAGA_PLAYERS = 2
};
#define GALAGA_FPS 60.606061 /* 18.432 MHz / 3 / 384 / 264 */

/* Machine ids: 128 + index in the set table. */
#define GALAGA_FIRST 128
typedef int galaga_machine;

int galaga_set_count(void);
int galaga_is_machine(int id);
const char *galaga_set_name(galaga_machine m);    /* MAME set: "galaga" */
const char *galaga_parent_name(galaga_machine m); /* "" for a parent set */
const char *galaga_title(galaga_machine m);       /* "Galaga (Namco rev. B)" */
int galaga_is_digdug(galaga_machine m);           /* 1 = Dig Dug, 0 = Galaga */
int galaga_machine_by_set(const char *set);       /* 0 if unknown */

typedef struct galaga galaga_t;

/* Held inputs, 1 = pressed. Index 0 / 1 = player 1 / 2. Galaga uses left,
   right, fire; Dig Dug uses all four directions and fire (pump). */
typedef struct galaga_controls {
    int up[2], down[2], left[2], right[2], fire[2];
    int coin[2], start[2];
    int service;
} galaga_controls;

galaga_t *galaga_create(galaga_machine m);
void galaga_destroy(galaga_t *b);
void galaga_reset(galaga_t *b);
galaga_machine galaga_machine_id(const galaga_t *b);

/* Loads the ROMs of this set from a MAME zip in memory. Merged zips keep
   shared ROM files in whichever clone folder came first, so files are found
   by size and CRC-32 anywhere in the archive. Every CRC is checked. 0 = ok.
   namco51.zip / namco53.zip / namco54.zip (the custom chips' MCU ROMs) are
   never needed. */
int galaga_load_zip_mem(galaga_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int galaga_load_zip(galaga_t *b, const char *path, char *err, size_t errlen);
const char *galaga_load_log(const galaga_t *b);

/* Fast checks that read only the zip Central Directory. */
int galaga_zip_set_ok(galaga_machine id, const uint8_t *zip, size_t zip_size);
int galaga_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

/* Standalone game image (APG1, machine id, raw ROM regions). */
int galaga_write_gamebin(const galaga_t *b, FILE *out);
int galaga_read_gamebin(galaga_t *b, FILE *in);

void galaga_set_controls(galaga_t *b, const galaga_controls *c);
/* Runs one 60.6 Hz frame; the picture is the 224x288 ARGB image at vblank. */
void galaga_frame(galaga_t *b);
const uint32_t *galaga_pixels(const galaga_t *b);

/* Mono 16-bit samples (WSG + 54XX noise) at the rate given to
   galaga_set_audio_rate (default 44100). */
void galaga_set_audio_rate(galaga_t *b, int rate);
int galaga_audio_avail(const galaga_t *b);
int galaga_audio_take(galaga_t *b, int16_t *out, int max);
void galaga_audio_drop(galaga_t *b, int keep);

/* Test / report helpers. */
uint32_t galaga_pc(const galaga_t *b, int cpu); /* cpu 0 main, 1 sub, 2 sound */
uint8_t galaga_peek(galaga_t *b, uint16_t addr); /* main CPU view, no side effects */
unsigned long galaga_frames_run(const galaga_t *b);
int galaga_credits(const galaga_t *b);           /* 51XX credit counter */
int galaga_noise_active(const galaga_t *b);      /* 54XX noise burst playing */

#ifdef __cplusplus
}
#endif
#endif

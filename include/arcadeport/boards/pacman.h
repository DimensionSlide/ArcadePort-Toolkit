#ifndef ARCADEPORT_BOARDS_PACMAN_H
#define ARCADEPORT_BOARDS_PACMAN_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Namco Pac-Man board (Phase 10): one Z80 at 3.072 MHz, 2 KB video RAM
   (tilemap + colour attributes), 8 hardware sprites, colour PROMs, the
   3-voice Namco WSG, vertical 224x288 picture. Ms. Pac-Man runs on the same
   board with the GCC auxiliary daughterboard (decrypted aux ROMs overlaid on
   the Pac-Man ROMs by the address traps). Hardware behaviour follows the
   BSD-3-Clause MAME pacman driver as a reference. */

enum {
    PACMAN_W = 224,  /* portrait output, native 288x224 scanout turned 90 degrees */
    PACMAN_H = 288,
    PACMAN_NATIVE_W = 288,
    PACMAN_NATIVE_H = 224,
    PACMAN_PLAYERS = 2
};
#define PACMAN_FPS 60.606061 /* 18.432 MHz / 3 / 384 / 264 */

/* Machine ids: 64 + index in the set table (see pacman_set_name). */
#define PACMAN_FIRST 64
typedef int pacman_machine;

int pacman_set_count(void);
int pacman_is_machine(int id);
const char *pacman_set_name(pacman_machine m);   /* MAME set: "pacman" */
const char *pacman_parent_name(pacman_machine m); /* "" for a parent set */
const char *pacman_title(pacman_machine m);      /* "Pac-Man (Midway)" */
int pacman_is_mspacman_board(pacman_machine m);  /* Ms. Pac-Man aux board in use */
int pacman_machine_by_set(const char *set);      /* 0 if unknown */

typedef struct pacman pacman_t;

/* Held inputs, 1 = pressed. Index 0 / 1 = player 1 / 2. */
typedef struct pacman_controls {
    int up[2], down[2], left[2], right[2];
    int coin[2], start[2];
    int service;
} pacman_controls;

pacman_t *pacman_create(pacman_machine m);
void pacman_destroy(pacman_t *b);
void pacman_reset(pacman_t *b);
pacman_machine pacman_machine_id(const pacman_t *b);

/* Loads the ROMs of this set from a MAME zip in memory. Merged zips keep
   shared ROM files in whichever clone folder came first, so files are found
   by size and CRC-32 anywhere in the archive. Every CRC is checked. 0 = ok. */
int pacman_load_zip_mem(pacman_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int pacman_load_zip(pacman_t *b, const char *path, char *err, size_t errlen);
const char *pacman_load_log(const pacman_t *b);

/* Fast checks that read only the zip Central Directory (stored sizes and
   CRC-32s, nothing is inflated). */
int pacman_zip_set_ok(pacman_machine id, const uint8_t *zip, size_t zip_size);
int pacman_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

/* Standalone game image (APG1, machine id, raw ROM regions). */
int pacman_write_gamebin(const pacman_t *b, FILE *out);
int pacman_read_gamebin(pacman_t *b, FILE *in);

void pacman_set_controls(pacman_t *b, const pacman_controls *c);
/* Runs one 60.6 Hz frame; the picture is the 224x288 ARGB image at vblank. */
void pacman_frame(pacman_t *b);
const uint32_t *pacman_pixels(const pacman_t *b);

/* Mono 16-bit samples from the Namco WSG at the rate given to
   pacman_set_audio_rate (default 44100). */
void pacman_set_audio_rate(pacman_t *b, int rate);
int pacman_audio_avail(const pacman_t *b);
int pacman_audio_take(pacman_t *b, int16_t *out, int max);
void pacman_audio_drop(pacman_t *b, int keep);

/* Test / report helpers. */
uint32_t pacman_pc(const pacman_t *b);
uint8_t pacman_peek(pacman_t *b, uint16_t addr); /* no side effects */
unsigned long pacman_frames_run(const pacman_t *b);

#ifdef __cplusplus
}
#endif
#endif

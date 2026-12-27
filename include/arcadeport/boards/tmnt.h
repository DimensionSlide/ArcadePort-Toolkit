#ifndef ARCADEPORT_BOARDS_TMNT_H
#define ARCADEPORT_BOARDS_TMNT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Konami TMNT (1989) arcade board (Phase 20 stage 2):
   Motorola 68000 @ 8 MHz (24 MHz / 3), Z80 @ 3.579545 MHz,
   K052109 tilemaps + K051960 sprites, 320x224 @ 60 Hz,
   YM2151 + K007232 PCM + uPD7759 speech + title-music sample ROM.
   Hardware behaviour follows the BSD-3-Clause MAME 0.276 tmnt driver and
   Konami / NEC chip drivers. */

enum {
    TMNT_W       = 320,
    TMNT_H       = 224,
    TMNT_PLAYERS = 4,
    TMNT_BUTTONS = 2 /* 0=Attack, 1=Jump */
};

#define TMNT_FPS 60.0
#define TMNT_FIRST 800
typedef int tmnt_machine;

int tmnt_set_count(void);
int tmnt_is_machine(int id);
const char *tmnt_set_name(tmnt_machine m);
const char *tmnt_parent_name(tmnt_machine m);
const char *tmnt_title(tmnt_machine m);
int tmnt_machine_by_set(const char *set);
int tmnt_num_players(tmnt_machine m);

typedef struct tmnt tmnt_t;

typedef struct tmnt_controls {
    int up[4], down[4], left[4], right[4];
    int btn[4][2]; /* 0=Attack, 1=Jump */
    int coin[4], start[4];
    int service;
    int test;
} tmnt_controls;

tmnt_t *tmnt_create(tmnt_machine m);
void tmnt_destroy(tmnt_t *b);
void tmnt_reset(tmnt_t *b);
tmnt_machine tmnt_machine_id(const tmnt_t *b);

int tmnt_load_zip_mem(tmnt_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int tmnt_load_zip(tmnt_t *b, const char *path, char *err, size_t errlen);
const char *tmnt_load_log(const tmnt_t *b);
int tmnt_zip_set_ok(tmnt_machine id, const uint8_t *zip, size_t zip_size);
int tmnt_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int tmnt_write_gamebin(const tmnt_t *b, FILE *out);
int tmnt_read_gamebin(tmnt_t *b, FILE *in);

void tmnt_set_controls(tmnt_t *b, const tmnt_controls *c);
void tmnt_frame(tmnt_t *b);
const uint32_t *tmnt_pixels(const tmnt_t *b);

void tmnt_set_audio_rate(tmnt_t *b, int rate);
int tmnt_audio_avail(const tmnt_t *b);
int tmnt_audio_take(tmnt_t *b, int16_t *out, int max);
void tmnt_audio_drop(tmnt_t *b, int keep);

uint32_t tmnt_pc(const tmnt_t *b);
unsigned long tmnt_frames_run(const tmnt_t *b);

#ifdef __cplusplus
}
#endif
#endif

#ifndef ARCADEPORT_BOARDS_INVADERS_H
#define ARCADEPORT_BOARDS_INVADERS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Taito / Midway Space Invaders (Midway PCB #739 and the Taito TV / SV boards, Phase 15): Intel 8080 at
   1.9968 MHz, 1 KB-2 KB ROM chips, 7 KB bitmap RAM at 2400-3fff (1 bit per pixel), the MB14241 barrel
   shifter, two interrupts per frame (RST 8 at line 96, RST 10 at vblank). The monitor is rotated; the
   colour overlay of the upright cabinet (red band for the UFO, green band for the shields and the
   player) is applied to the 224x260 picture the way MAME's "Color Overlay" view shows it. Sound is the
   discrete board approximated by synthesis. Hardware behaviour follows the BSD-3-Clause MAME mw8080bw
   driver as a reference. */

enum { INVADERS_W = 224, INVADERS_H = 260, INVADERS_NATIVE_W = 260, INVADERS_NATIVE_H = 224 };
#define INVADERS_FPS 59.541984 /* 1.9968 MHz / (128 cycles x 262 lines) */

#define INVADERS_FIRST 416
typedef int invaders_machine;

int invaders_set_count(void);
int invaders_is_machine(int id);
const char *invaders_set_name(invaders_machine m);
const char *invaders_parent_name(invaders_machine m); /* "" for a parent set */
const char *invaders_title(invaders_machine m);
int invaders_machine_by_set(const char *set);          /* 0 if unknown */

typedef struct invaders invaders_t;

typedef struct invaders_controls {
    int left[2], right[2], fire[2];
    int coin[2], start[2];
    int service;
} invaders_controls;

invaders_t *invaders_create(invaders_machine m);
void invaders_destroy(invaders_t *b);
void invaders_reset(invaders_t *b);
invaders_machine invaders_machine_id(const invaders_t *b);

int invaders_load_zip_mem(invaders_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int invaders_load_zip(invaders_t *b, const char *path, char *err, size_t errlen);
const char *invaders_load_log(const invaders_t *b);
int invaders_zip_set_ok(invaders_machine id, const uint8_t *zip, size_t zip_size);
int invaders_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

int invaders_write_gamebin(const invaders_t *b, FILE *out);
int invaders_read_gamebin(invaders_t *b, FILE *in);

void invaders_set_controls(invaders_t *b, const invaders_controls *c);
void invaders_frame(invaders_t *b);                 /* one 59.54 Hz frame */
const uint32_t *invaders_pixels(const invaders_t *b); /* 224x260 ARGB, overlay applied */

void invaders_set_audio_rate(invaders_t *b, int rate);
int invaders_audio_avail(const invaders_t *b);
int invaders_audio_take(invaders_t *b, int16_t *out, int max);
void invaders_audio_drop(invaders_t *b, int keep);

uint32_t invaders_pc(const invaders_t *b);
uint8_t invaders_peek(invaders_t *b, uint16_t addr);
uint8_t invaders_peek_vblank(const invaders_t *b, uint16_t addr); /* RAM as it was when the last frame was drawn */
unsigned long invaders_frames_run(const invaders_t *b);

#ifdef __cplusplus
}
#endif
#endif

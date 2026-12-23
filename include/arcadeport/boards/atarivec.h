#ifndef ARCADEPORT_BOARDS_ATARIVEC_H
#define ARCADEPORT_BOARDS_ATARIVEC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Atari vector boards (Phase 13): Asteroids (6502, DVG, discrete sound),
   Tempest (6502, AVG, math box, two POKEYs, EAROM, portrait monitor) and
   Star Wars (two MC6809E, AVG, matrix processor, four POKEYs, TMS5220
   speech, X2212 NOVRAM). All run at 1.512 MHz (12.096 MHz / 8) with an
   interrupt every 6144 cycles (246.09 Hz). The picture comes from the shared
   vector renderer (anti-aliased lines, beam intensity, colour, short
   phosphor decay and glow). The behaviour follows the BSD-3-Clause MAME
   asteroid, tempest and starwars drivers as a hardware reference; the code is
   original. */

enum { ATARIVEC_ASTEROIDS = 0, ATARIVEC_TEMPEST = 1, ATARIVEC_STARWARS = 2 };
#define ATARIVEC_FIRST 256
enum { ATARIVEC_W = 1024, ATARIVEC_H = 768 };   /* landscape frame; Tempest is 768 x 1024 */

typedef int atarivec_machine;

int atarivec_set_count(void);
int atarivec_is_machine(int id);
const char *atarivec_set_name(atarivec_machine m);    /* MAME set: "asteroid" */
const char *atarivec_parent_name(atarivec_machine m); /* "" for a parent set */
const char *atarivec_title(atarivec_machine m);       /* "Asteroids (rev 4)" */
int atarivec_kind(atarivec_machine m);                /* ATARIVEC_ASTEROIDS / TEMPEST / STARWARS */
int atarivec_machine_by_set(const char *set);         /* 0 if unknown */

typedef struct atarivec atarivec_t;

/* Held inputs, 1 = pressed.
   Asteroids: left / right = Rotate, btn[0] = Fire, btn[1] = Thrust, btn[2] = Hyperspace,
              start[0] / start[1] = 1P / 2P Start.
   Tempest:   spin = spinner counts added since the last frame (+ = clockwise), btn[0] = Fire,
              btn[1] = Superzapper, start[0] / start[1] = 1P / 2P Start.
   Star Wars: stick_x / stick_y = flight yoke 0..255 (128 = centre; y small = up),
              btn[0..3] = the four fire buttons (any of them fires).
   coin[0..2] = left / centre / right coin slot. */
typedef struct atarivec_controls {
    int left, right;
    int btn[4];
    int coin[3], start[2];
    int spin;
    int stick_x, stick_y;
    int service, advance;
} atarivec_controls;

atarivec_t *atarivec_create(atarivec_machine m);
void atarivec_destroy(atarivec_t *b);
void atarivec_reset(atarivec_t *b);
atarivec_machine atarivec_machine_id(const atarivec_t *b);

/* Loads the ROMs of this set from a MAME zip in memory. Merged zips keep shared ROM files
   in whichever clone folder came first, so files are found by size and CRC-32 anywhere in
   the archive. Every CRC is checked. 0 = ok. */
int atarivec_load_zip_mem(atarivec_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int atarivec_load_zip(atarivec_t *b, const char *path, char *err, size_t errlen);
const char *atarivec_load_log(const atarivec_t *b);

/* Fast checks that read only the zip Central Directory. */
int atarivec_zip_set_ok(atarivec_machine id, const uint8_t *zip, size_t zip_size);
int atarivec_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

/* Standalone game image (APG1, machine id, raw ROM regions). */
int atarivec_write_gamebin(const atarivec_t *b, FILE *out);
int atarivec_read_gamebin(atarivec_t *b, FILE *in);

/* Battery-backed memory: Tempest EAROM (64 bytes), Star Wars X2212 store (256 bytes).
   Asteroids has none (size 0). */
size_t atarivec_nvram_size(const atarivec_t *b);
const uint8_t *atarivec_nvram(const atarivec_t *b);
int atarivec_set_nvram(atarivec_t *b, const uint8_t *data, size_t n); /* 0 = ok */

void atarivec_set_controls(atarivec_t *b, const atarivec_controls *c);
/* Runs one video frame (4 interrupt periods for Asteroids and Tempest, 6 for Star Wars). */
void atarivec_frame(atarivec_t *b);
/* Frame rate of the machine (61.5 Hz, 41.0 Hz for Star Wars). */
double atarivec_fps(const atarivec_t *b);
/* Frame size (ATARIVEC_W x ATARIVEC_H, or the portrait pair for Tempest). */
int atarivec_width(const atarivec_t *b);
int atarivec_height(const atarivec_t *b);
/* Draws the current vector list into the ARGB frame (call once per shown frame). */
const uint32_t *atarivec_render(atarivec_t *b);

/* Mono 16-bit samples at the rate given to atarivec_set_audio_rate (default 44100). */
void atarivec_set_audio_rate(atarivec_t *b, int rate);
int atarivec_audio_avail(const atarivec_t *b);
int atarivec_audio_take(atarivec_t *b, int16_t *out, int max);
void atarivec_audio_drop(atarivec_t *b, int keep);

/* Test / report helpers. */
uint32_t atarivec_pc(const atarivec_t *b, int cpu); /* 0 main CPU, 1 Star Wars sound CPU */
uint8_t atarivec_peek(atarivec_t *b, uint16_t addr);
unsigned long atarivec_frames_run(const atarivec_t *b);
unsigned long atarivec_vector_frames(const atarivec_t *b);
int atarivec_vector_points(const atarivec_t *b);
unsigned long atarivec_coins(const atarivec_t *b);
unsigned long atarivec_sound_writes(const atarivec_t *b);

#ifdef __cplusplus
}
#endif
#endif

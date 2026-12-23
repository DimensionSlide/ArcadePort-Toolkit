#ifndef ARCADEPORT_BOARDS_WILLIAMS_H
#define ARCADEPORT_BOARDS_WILLIAMS_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Williams Gen-1 board (Phase 12): Defender, Joust and Robotron: 2084.
   MC6809E main CPU at 1 MHz, a 304x256 (292x240 visible) 4 bpp bitmap kept
   in RAM in columns of 256 bytes, a 16-entry BBGGGRRR palette, three MC6821
   PIAs (inputs, ROM-board/IRQ/sound command, sound board), 4-bit CMOS RAM
   and the sound board: MC6808 at 894.886 kHz, PIA and an 8-bit DAC. Joust
   and Robotron add the SC1 blitter (width/height XOR 4 quirk); Defender
   draws in software and banks I/O and ROM through $C000-$CFFF. The sound
   hardware is a plain MC6808 running the game's own sound ROM, so no HLE
   is needed. The behaviour follows the BSD-3-Clause MAME williams driver
   as a hardware reference; the code is original. */

enum { WILLIAMS_W = 292, WILLIAMS_H = 240 };
#define WILLIAMS_FPS 60.096154 /* 1 MHz / (260 lines * 64 cycles) */

#define WILLIAMS_FIRST 192
typedef int williams_machine;

enum { WILLIAMS_DEFENDER = 0, WILLIAMS_JOUST = 1, WILLIAMS_ROBOTRON = 2 };

int williams_set_count(void);
int williams_is_machine(int id);
const char *williams_set_name(williams_machine m);    /* MAME set: "defender" */
const char *williams_parent_name(williams_machine m); /* "" for a parent set */
const char *williams_title(williams_machine m);       /* "Defender (Red label)" */
int williams_kind(williams_machine m);                /* WILLIAMS_DEFENDER / JOUST / ROBOTRON */
int williams_machine_by_set(const char *set);         /* 0 if unknown */

typedef struct williams williams_t;

/* Held inputs, 1 = pressed. Index 0 / 1 = player 1 / 2.
   Defender: up[0] down[0], left[0] = Reverse, right[0] = Thrust, btn[0][0] = Fire,
             btn[0][1] = Smart Bomb, btn[0][2] = Hyperspace, start[0] / start[1] = 1P / 2P Start.
   Joust:    left / right and btn[p][0] = Flap for both players.
   Robotron: up/down/left/right[0] = Move, btn[0][0..3] = Fire up/down/left/right,
             start[0] / start[1] = 1P / 2P Start.
   coin[0] / coin[1] = left / right coin slot. */
typedef struct williams_controls {
    int up[2], down[2], left[2], right[2];
    int btn[2][4];
    int coin[2], start[2];
    int advance, auto_up, high_score_reset, coin3;
} williams_controls;

williams_t *williams_create(williams_machine m);
void williams_destroy(williams_t *b);
/* Cold boot: CPUs, PIAs, RAM and the picture are cleared, CMOS is kept. */
void williams_reset(williams_t *b);
williams_machine williams_machine_id(const williams_t *b);

/* Loads the ROMs of this set from a MAME zip in memory. Merged zips keep
   shared ROM files in whichever clone folder came first, so files are found
   by size and CRC-32 anywhere in the archive. Every CRC is checked. 0 = ok.
   After a successful load the board is ready to run (CMOS is not primed). */
int williams_load_zip_mem(williams_t *b, const uint8_t *zip, size_t zip_size, char *err, size_t errlen);
int williams_load_zip(williams_t *b, const char *path, char *err, size_t errlen);
const char *williams_load_log(const williams_t *b);

/* Fast checks that read only the zip Central Directory. */
int williams_zip_set_ok(williams_machine id, const uint8_t *zip, size_t zip_size);
int williams_zip_variants(const uint8_t *zip, size_t zip_size, int *ids, int max);

/* Standalone game image (APG1, machine id, raw ROM regions). */
int williams_write_gamebin(const williams_t *b, FILE *out);
int williams_read_gamebin(williams_t *b, FILE *in);

/* Battery-backed CMOS (4 bits per byte, stored like MAME: value | 0xF0). The
   size is 0x100 for Defender and 0x400 for Joust / Robotron. A board whose
   CMOS was never set or primed shows "FACTORY SETTINGS RESTORED" and waits
   for the Advance switch; williams_prime_cmos() does that once, offscreen,
   then cold boots, so the game starts in attract mode. */
size_t williams_nvram_size(const williams_t *b);
const uint8_t *williams_nvram(const williams_t *b);
int williams_set_nvram(williams_t *b, const uint8_t *data, size_t n); /* 0 = ok */
int williams_nvram_valid(const williams_t *b);
void williams_prime_cmos(williams_t *b);

void williams_set_controls(williams_t *b, const williams_controls *c);
/* Runs one 60.096 Hz frame; the picture is the 292x240 ARGB image. */
void williams_frame(williams_t *b);
const uint32_t *williams_pixels(const williams_t *b);

/* Mono 16-bit samples (DAC of the sound board) at the rate given to
   williams_set_audio_rate (default 44100). */
void williams_set_audio_rate(williams_t *b, int rate);
int williams_audio_avail(const williams_t *b);
int williams_audio_take(williams_t *b, int16_t *out, int max);
void williams_audio_drop(williams_t *b, int keep);

/* Test / report helpers. */
uint32_t williams_pc(const williams_t *b, int cpu); /* 0 main 6809, 1 sound 6808 */
uint8_t williams_peek(williams_t *b, uint16_t addr); /* main CPU view, no side effects */
unsigned long williams_frames_run(const williams_t *b);
int williams_credits(const williams_t *b);           /* count of coin inputs seen by the game (CMOS-free proxy) */
unsigned long williams_dac_writes(const williams_t *b);
unsigned long williams_blits(const williams_t *b);

#ifdef __cplusplus
}
#endif
#endif

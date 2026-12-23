/* Namco WSG (waveform sound generator), the 3-voice 4-bit wavetable chip of
   the Pac-Man board (also used by Galaga / Dig Dug style boards with other
   register maps). Standalone: no board, SDL or file access in here.

   The chip is clocked at 96 kHz (18.432 MHz / 6 / 32) and mixed by MAME at
   an internal 192 kHz; this module does the same and then averages the
   192 kHz stream down to the output rate (44.1 kHz or 48 kHz), so the 4-bit
   waveforms come out clean. Voice registers use the Pac-Man layout:

     0x05 / 0x0a / 0x0f   waveform select of voice 0 / 1 / 2
     0x10..0x14           voice 0 frequency (20 bit, nibbles, 0x10 = lowest)
     0x15                 voice 0 volume
     0x11+5n..0x15+5n     voices 1 and 2 (n = 1, 2): frequency nibbles, volume

   Waveform PROM: 256 bytes (82s126.1m), low nibble of each byte = sample,
   eight waveforms of 32 samples. */
#ifndef ARCADEPORT_NAMCO_WSG_H
#define ARCADEPORT_NAMCO_WSG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NAMCO_WSG_RATE 192000 /* internal mixing rate; run() counts these ticks */

typedef struct namco_wsg namco_wsg;

namco_wsg *namco_wsg_create(int voices, int out_rate);
void namco_wsg_destroy(namco_wsg *w);
void namco_wsg_reset(namco_wsg *w);
/* 256-byte waveform PROM (the sound ROM in region "namco"). */
void namco_wsg_set_waves(namco_wsg *w, const uint8_t *prom256);
void namco_wsg_enable(namco_wsg *w, int on);
/* Pac-Man register write, reg 0x00..0x1f, low nibble used. */
void namco_wsg_write(namco_wsg *w, int reg, uint8_t data);
/* Generates ticks of 1/192000 s. Output is queued at the output rate. */
void namco_wsg_run(namco_wsg *w, int ticks);
int namco_wsg_avail(const namco_wsg *w);
/* Mono 16-bit samples; returns how many were copied. */
int namco_wsg_take(namco_wsg *w, int16_t *out, int max);
void namco_wsg_drop(namco_wsg *w, int keep); /* trims the queue to the newest keep samples */

#ifdef __cplusplus
}
#endif
#endif

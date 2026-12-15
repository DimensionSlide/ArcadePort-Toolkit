#ifndef ARCADEPORT_BOARDS_LELAND_SOUND_H
#define ARCADEPORT_BOARDS_LELAND_SOUND_H

#include "arcadeport/i186_periph.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* WORK IN PROGRESS. Leland sound from the Z80's point of view.
   The master Z80 reaches the 80186 through an 8-bit command latch. On the
   Off Road map that is program I/O 0xF2 (low byte and the response) and
   0xF4 (high byte). The 80186 mixes six AD7524 channels plus one AD7533.
   Nothing here produces samples yet. The on-chip timer, interrupt and DMA
   registers live in `periph`.

   Register roles are summarized from MAME 0.289
   src/devices/cpu/i86/i186.cpp and src/mame/cinematronics/leland.cpp.
   No MAME source is copied. */

enum { LELAND_SOUND_DACS = 6 };

typedef struct leland_sound {
    i186_periph periph;
    uint16_t command;
    uint8_t response;
    uint8_t dac[LELAND_SOUND_DACS];
    uint8_t dac_volume[LELAND_SOUND_DACS];
    uint16_t dac10;
} leland_sound;

void leland_sound_reset(leland_sound *sound);
void leland_sound_z80_command_lo(leland_sound *sound, uint8_t value);
void leland_sound_z80_command_hi(leland_sound *sound, uint8_t value);
uint8_t leland_sound_z80_response(const leland_sound *sound);
void leland_sound_set_response(leland_sound *sound, uint8_t value);
void leland_sound_dac_w(leland_sound *sound, int channel, uint8_t sample);
void leland_sound_dac_volume_w(leland_sound *sound, int channel, uint8_t volume);

#ifdef __cplusplus
}
#endif

#endif

#ifndef ARCADEPORT_AUDIO_MULTIPCM_H
#define ARCADEPORT_AUDIO_MULTIPCM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Yamaha YMW-258-F 'GEW8' / Sega 315-5560 MultiPCM (28 voices).
   Pure C99 port of MAME 0.276 BSD-3-Clause multipcm.cpp + gew.cpp
   (Copyright-holders: Miguel Angel Horna). */

typedef struct multipcm multipcm_t;

/* Create MultiPCM for a 4 MB sample ROM (1 MB fixed at 0x000000..0x0fffff +
   1 MB banked at 0x100000..0x1fffff selected by bank 0..3).
   clock_hz is 10000000 on Sega Model 1/2 (native rate = clock / 224 = 44642.857 Hz). */
multipcm_t *multipcm_create(const uint8_t *rom, size_t rom_bytes, uint32_t clock_hz);
void multipcm_destroy(multipcm_t *m);
void multipcm_reset(multipcm_t *m);

void multipcm_set_bank(multipcm_t *m, uint8_t bank);
void multipcm_write(multipcm_t *m, uint32_t offset, uint8_t data);
uint8_t multipcm_read(const multipcm_t *m);

/* Render n_frames stereo samples at the chip's native rate, adding into
   interleaved int32_t accumulators (or overwriting int16_t stereo buffer). */
void multipcm_mix_s32(multipcm_t *m, int32_t *lr_accum, int n_frames);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_AUDIO_MULTIPCM_H */

/* Capcom QSound high-level emulation (16 PCM voices + 3 ADPCM voices,
   QSound panning, echo). Behaviour follows MAME's BSD-3-Clause qsoundhle
   (copyright superctr, Valley Bell); rewritten in C, no MAME source copied.
   The DSP pan/filter/ADPCM tables live in the QSound DSP internal ROM
   (dl-1425). When the user supplies that ROM (qsound.zip) the exact tables
   are used; otherwise built-in approximations are used, so no BIOS is
   required. */
#ifndef ARCADEPORT_QSOUND_HLE_H
#define ARCADEPORT_QSOUND_HLE_H

#include <stdint.h>

#define QS_RATE 24038 /* 60 MHz / 2 / 1248 = 24038.46 Hz */

typedef struct qsound_hle qsound_hle_t;

qsound_hle_t *qs_create(void);
void qs_destroy(qsound_hle_t *q);
void qs_reset(qsound_hle_t *q);
/* Sample ROM (the board's qsound region), kept by pointer. */
void qs_set_samples(qsound_hle_t *q, const uint8_t *rom, uint32_t size);
/* Optional 8 KiB little-endian DSP table image (first 0x2000 bytes of
   dl-1425.bin). Returns 1 if accepted. */
int qs_set_dsp_rom(qsound_hle_t *q, const uint8_t *rom, uint32_t size);
int qs_has_dsp_rom(const qsound_hle_t *q);

void qs_w(qsound_hle_t *q, int offset, uint8_t data); /* Z80 d000-d002 */
uint8_t qs_r(qsound_hle_t *q);                        /* Z80 d007 */
/* One stereo sample at QS_RATE. */
void qs_sample(qsound_hle_t *q, int16_t *l, int16_t *r);

#endif

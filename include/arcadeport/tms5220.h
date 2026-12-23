#ifndef ARCADEPORT_TMS5220_H
#define ARCADEPORT_TMS5220_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* TI TMS5220 LPC speech synthesizer (Phase 13): 16-byte FIFO, the SPEAK
   EXTERNAL / RESET commands, status flags (TS / BL / BE), frame parsing,
   energy / pitch / K1-K10 interpolation over eight 25-sample periods, the
   chirp and noise excitation and the ten-stage lattice filter with the
   chip's 14-bit arithmetic and 10-bit analogue clipping. Output sample rate
   is clock / 80 (8400 Hz at the Star Wars clock) and is resampled to the
   host rate by linear interpolation. The model follows the published chip
   behaviour (BSD-3-Clause MAME tms5220 as a hardware reference); the code is
   original, the constant LPC tables come from third_party/tms5220/NOTICE.txt. */

typedef struct tms5220 tms5220_t;

tms5220_t *tms5220_create(int clock_hz, int sample_rate);
void tms5220_destroy(tms5220_t *t);
void tms5220_reset(tms5220_t *t);
void tms5220_set_sample_rate(tms5220_t *t, int sample_rate);

void tms5220_data_w(tms5220_t *t, uint8_t data);   /* data bus value (latched) */
void tms5220_wsq_w(tms5220_t *t, int level);       /* /WS: a rising edge writes the latched byte */
void tms5220_rsq_w(tms5220_t *t, int level);       /* /RS */
uint8_t tms5220_status_r(tms5220_t *t);            /* TS (bit 7), BL (bit 6), BE (bit 5) */
int tms5220_readyq_r(const tms5220_t *t);          /* 0 = ready for a write */

void tms5220_run(tms5220_t *t, int clocks);        /* advances by input-clock cycles */
int tms5220_avail(const tms5220_t *t);
int tms5220_take(tms5220_t *t, float *out, int max);
void tms5220_drop(tms5220_t *t);
int tms5220_talking(const tms5220_t *t);

#ifdef __cplusplus
}
#endif
#endif

#ifndef ARCADEPORT_POKEY_H
#define ARCADEPORT_POKEY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Atari POKEY (Phase 13, original code from the public datasheet behaviour:
   four 8-bit / two 16-bit divider channels with the 4 / 5 / 9 / 17-bit poly
   counters and the high-pass filter, the RANDOM register, the pot scan
   (ALLPOT / POT0-7) and the timer interrupts of channels 1, 2 and 4). The
   keyboard and serial port are not modelled (no board here uses them). One
   call to pokey_run() advances the chip by that many POKEY clocks. */

typedef struct pokey pokey_t;

/* Pot input: returns the scan count (0 = immediate, 228 = never reaches). */
typedef int (*pokey_pot_fn)(void *ctx, int pot);

pokey_t *pokey_create(int clock_hz, int sample_rate);
void pokey_destroy(pokey_t *p);
void pokey_reset(pokey_t *p);
void pokey_hold_reset(pokey_t *p); /* opt-in: SKCTL = 0 (poly counters held in reset) until the game writes it, like MAME */
void pokey_set_pot(pokey_t *p, pokey_pot_fn fn, void *ctx);
void pokey_set_sample_rate(pokey_t *p, int sample_rate);

void pokey_write(pokey_t *p, int reg, uint8_t data); /* reg 0-15 */
uint8_t pokey_read(pokey_t *p, int reg);             /* reg 0-15 */
void pokey_run(pokey_t *p, int clocks);
int pokey_irq(const pokey_t *p);                      /* 1 = IRQ line asserted */

/* Mono float samples (-1..1 range, DC removed) produced by pokey_run(). */
int pokey_avail(const pokey_t *p);
int pokey_take(pokey_t *p, float *out, int max);
void pokey_drop(pokey_t *p);

/* Test helpers. */
uint32_t pokey_poly17(const pokey_t *p);
int pokey_channel_period(const pokey_t *p, int ch);

#ifdef __cplusplus
}
#endif
#endif

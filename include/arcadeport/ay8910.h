#ifndef ARCADEPORT_AY8910_H
#define ARCADEPORT_AY8910_H

#include <stdint.h>

/* AY-3-8910 tone, noise and envelope. Port A is the register the Leland
   board uses as the graphics bank. Clock on this board is 10 MHz / 6. */

typedef struct ay8910 {
    uint8_t reg[16];
    uint8_t latch;
    int period[3];
    int count[3];
    int level[3];
    int noise_period;
    int noise_count;
    uint32_t rng;
    int env_period;
    int env_count;
    int env_step;
    int env_hold;
    int noise_prescale; /* 1: the noise shift register is clocked at half rate (real chip; Frogger sets it) */
    int noise_flip;
} ay8910_t;

void ay8910_init(ay8910_t *ay);
void ay8910_address(ay8910_t *ay, uint8_t value);
void ay8910_data(ay8910_t *ay, uint8_t value);
uint8_t ay8910_read(const ay8910_t *ay);
int ay8910_tick(ay8910_t *ay, int clocks);

#endif

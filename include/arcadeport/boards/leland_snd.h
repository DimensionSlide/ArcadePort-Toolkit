#ifndef ARCADEPORT_BOARDS_LELAND_SND_H
#define ARCADEPORT_BOARDS_LELAND_SND_H

#include "arcadeport/i186.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Leland 80186 sound board (the "3rd generation" board used by Super
   Off-Road): an 80186 at 8 MHz with its on-chip interrupt controller,
   timers and two DMA channels, two 8254 PITs clocked at 4 MHz, six 8-bit
   DACs with 8-bit volume and one 10-bit DAC.

   PIT 0 outputs 0 and 1 raise the 80186 DMA requests, so DMA feeds DACs 0
   and 1. PIT 0 output 2 and PIT 1 outputs 0-2 are DAC "ready" lines the
   program polls, and timer 0 of the 80186 paces the 10-bit DAC.

   Behavior follows MAME 0.276 leland_a.cpp and i186.cpp as a hardware
   reference (described in our own words, no code copied). */

enum { LSND_RATE = 44100, LSND_CPU_HZ = 8000000 };

typedef struct lsnd_pit {
    uint32_t reload, next, left;
    uint16_t latch, wlo;
    uint8_t mode, rw, out, armed, pending, wstate, rstate, latched;
} lsnd_pit;

typedef struct lsnd_timer {
    uint16_t count, max_a, max_b, control;
    int active;
    int32_t rem; /* CPU cycles to the next max count */
} lsnd_timer;

typedef struct lsnd_dma {
    uint32_t src, dst;
    uint16_t count, control;
    int drq;
} lsnd_dma;

typedef struct lsnd {
    i186_t cpu;
    i186_bus bus;
    const uint8_t *rom; /* 1 MiB audiocpu region */
    uint8_t ram[0x4000];

    /* interrupt controller */
    uint16_t vec, prio_mask, in_service, request, status, poll, ack_mask;
    uint16_t ctl_timer, ctl_dma[2], ctl_ext[4];
    int pending, ext_state;

    lsnd_timer timer[3];
    lsnd_dma dma[2];
    int last_dma;
    uint16_t reloc, mem_upper, mem_lower, mem_periph, mem_middle, mem_msize;

    uint32_t pcs_base;
    int pcs_mapped, pcs_mem;

    lsnd_pit pit[2][3];
    int pit_frac;

    uint8_t dac[6], dacvol[6];
    uint16_t dac9;
    uint8_t clock_active;
    uint8_t last_control;
    int in_reset;
    uint16_t command;
    uint8_t response;
    int response_new;

    int debt;
    int64_t budget; /* CPU cycles owed, may go negative */
    double level;
    int level_dirty;
    double acc, acc_t; /* box-filter accumulator for the current sample */
    double t_per_sample;
    float out[2048];
    int out_n;
    uint32_t instructions;
} lsnd;

void lsnd_init(lsnd *s, const uint8_t *rom);
void lsnd_reset(lsnd *s);
/* Master port F0: bit 7 /RESET, bit 5 INT0, bit 3 INT1. */
void lsnd_control_w(lsnd *s, uint8_t data);
void lsnd_command_lo(lsnd *s, uint8_t v);
void lsnd_command_hi(lsnd *s, uint8_t v);
/* Master reads the response latch; runs the board briefly first if no new
   response is in yet, as the real master would see a later value. */
uint8_t lsnd_response(lsnd *s);
/* Run for this many 80186 clocks, appending samples at LSND_RATE to out[]. */
void lsnd_run(lsnd *s, int cycles);
/* Take and clear the samples produced so far. Returns the count. */
int lsnd_take(lsnd *s, float *dst, int max);
/* With LSND_DEBUG set in the environment, prints board state to stderr
   once every 60 calls. */
void lsnd_debug(lsnd *s);

#ifdef __cplusplus
}
#endif

#endif

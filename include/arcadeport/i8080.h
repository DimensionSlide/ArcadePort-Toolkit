#ifndef ARCADEPORT_I8080_H
#define ARCADEPORT_I8080_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Original Intel 8080 interpreter (Phase 15), written from the public 8080 instruction set
   description. Flag byte: S Z 0 AC 0 P 1 CY. Step returns the 8080's own state (clock) counts. */

typedef struct i8080 {
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp, pc;
    uint8_t inte;        /* interrupt enable flip-flop */
    uint8_t ei_delay;    /* EI takes effect after the next instruction */
    uint8_t halted;
    uint8_t (*read)(void *ctx, uint16_t addr);
    void (*write)(void *ctx, uint16_t addr, uint8_t v);
    uint8_t (*in)(void *ctx, uint8_t port);
    void (*out)(void *ctx, uint8_t port, uint8_t v);
    void *ctx;
} i8080_t;

void i8080_reset(i8080_t *c);
int i8080_step(i8080_t *c);                         /* executes one instruction (or a halted idle of 4 states) */
int i8080_interrupt(i8080_t *c, uint8_t opcode);    /* returns 0 if interrupts are disabled, else the states used */

#ifdef __cplusplus
}
#endif
#endif

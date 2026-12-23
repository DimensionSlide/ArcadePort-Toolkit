#ifndef ARCADEPORT_I8048_H
#define ARCADEPORT_I8048_H
/* Original Intel MCS-48 interpreter (8035/8039/8048 family) written from the public instruction set
   documentation. External program ROM only (no on-chip ROM), 64 bytes of RAM, 12-bit program space.
   One step runs one instruction and returns its machine cycles (1 or 2). Used by the Donkey Kong sound CPU. */
#include <stdint.h>

typedef struct i8048 i8048_t;
struct i8048 {
    uint8_t a, ram[64];
    uint16_t pc;
    uint8_t cy, ac, f0, f1, bs, sp, mb; /* PSW pieces: carry, aux carry, F0, register bank, stack pointer (0-7), memory bank bit */
    uint8_t p1, p2;                     /* output latches */
    uint8_t timer, tcnt_en, timer_run, counter_mode, timer_flag, tcnti_en, prescale;
    uint8_t en_i, in_irq, irq_line;     /* irq_line: 1 = /INT asserted (low) */
    uint8_t t0_prev, t1_prev;
    const uint8_t *rom; /* 4096 bytes */
    void *ctx;
    uint8_t (*xin)(void *ctx, uint8_t addr);            /* MOVX A,@Ri  and INS A,BUS (addr unused) */
    void (*xout)(void *ctx, uint8_t addr, uint8_t v);   /* MOVX @Ri,A  and OUTL BUS,A */
    uint8_t (*p1_in)(void *ctx);
    uint8_t (*p2_in)(void *ctx);
    void (*p1_out)(void *ctx, uint8_t v);
    void (*p2_out)(void *ctx, uint8_t v);
    int (*t0)(void *ctx);
    int (*t1)(void *ctx);
};

void i8048_reset(i8048_t *c);
int i8048_step(i8048_t *c); /* returns machine cycles used (1 or 2) */
#endif

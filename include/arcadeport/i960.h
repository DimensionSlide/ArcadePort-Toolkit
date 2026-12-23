#ifndef ARCADEPORT_I960_H
#define ARCADEPORT_I960_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure C99 Intel i960KB CPU core.
   Derived from MAME 0.276 src/devices/cpu/i960/i960.{h,cpp}
   (license: BSD-3-Clause; copyright-holders: Farfetch'd, R. Belmont). */

enum {
    I960_PFP = 0,
    I960_SP  = 1,
    I960_RIP = 2,
    I960_FP  = 31,

    I960_IRQ0 = 0,
    I960_IRQ1 = 1,
    I960_IRQ2 = 2,
    I960_IRQ3 = 3,

    I960_RCACHE_SIZE = 4,

    I960_FLAG_BURST = 0x0001
};

typedef struct i960_bus {
    void    *ctx;
    uint8_t  (*r8)(void *ctx, uint32_t addr);
    uint16_t (*r16)(void *ctx, uint32_t addr);
    uint32_t (*r32)(void *ctx, uint32_t addr);
    uint32_t (*r32_flags)(void *ctx, uint32_t addr, uint16_t *flags);
    uint32_t (*fetch32)(void *ctx, uint32_t addr);
    void     (*w8)(void *ctx, uint32_t addr, uint8_t val);
    void     (*w16)(void *ctx, uint32_t addr, uint16_t val);
    void     (*w32)(void *ctx, uint32_t addr, uint32_t val);
    uint16_t (*w32_flags)(void *ctx, uint32_t addr, uint32_t val);
    void     (*irq_ack)(void *ctx, int irqline, uint32_t ip);
} i960_bus;

typedef struct i960_t {
    i960_bus bus;

    uint32_t r[0x20];
    uint32_t rcache[I960_RCACHE_SIZE][0x10];
    uint32_t rcache_frame_addr[I960_RCACHE_SIZE];
    int32_t  rcache_pos;

    double   fp[4];

    uint32_t SAT;
    uint32_t PRCB;
    uint32_t PC;
    uint32_t AC;
    uint32_t IP;
    uint32_t PIP;
    uint32_t ICR;

    int      immediate_irq;
    int      immediate_vector;
    int      immediate_pri;

    struct {
        uint32_t t1, t2;
        int      index, size;
        bool     burst_mode;
        bool     iswriteop;
    } stall_state;
    bool     stalled;

    int      icount;
} i960_t;

void i960_init(i960_t *c, const i960_bus *bus);
void i960_reset(i960_t *c);
int  i960_run(i960_t *c, int cycles);
void i960_set_irq(i960_t *c, int irqline, int state);

static inline void i960_stall(i960_t *c) {
    c->stalled = true;
    c->IP = c->PIP;
}

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_I960_H */

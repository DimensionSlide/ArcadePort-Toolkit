#ifndef ARCADEPORT_MB86233_H
#define ARCADEPORT_MB86233_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Pure C99 Fujitsu MB86233 / MB86234 (TGP) geometry coprocessor core.
   Derived from MAME 0.276 src/devices/cpu/mb86233/mb86233.{h,cpp}
   (license: BSD-3-Clause; copyright-holders: Olivier Galibert). */

typedef struct mb86233_bus {
    void    *ctx;
    uint32_t (*prog_r)(void *ctx, uint16_t addr);
    uint32_t (*data_r)(void *ctx, uint16_t addr);
    void     (*data_w)(void *ctx, uint16_t addr, uint32_t val);
    uint32_t (*io_r)(void *ctx, uint16_t addr);
    void     (*io_w)(void *ctx, uint16_t addr, uint32_t val);
    uint32_t (*rf_r)(void *ctx, uint8_t addr);
    void     (*rf_w)(void *ctx, uint8_t addr, uint32_t val);
} mb86233_bus;

typedef struct mb86233_t {
    mb86233_bus bus;

    int      icount;
    uint32_t st, a, b, d, p;
    uint32_t alu_stmask, alu_stset, alu_r1, alu_r2;
    uint16_t ppc, pc, sp, b0, b1, x0, x1, i0, i1, vsmr, pcs[4], mask, m;
    uint8_t  r, rpc, c0, c1, sft, vsm;
    bool     gpio0, gpio1, gpio2, gpio3;
    bool     stall;
} mb86233_t;

void mb86233_init(mb86233_t *c, const mb86233_bus *bus);
void mb86233_reset(mb86233_t *c);
int  mb86233_run(mb86233_t *c, int cycles);
void mb86233_gpio0_w(mb86233_t *c, int state);
void mb86233_gpio1_w(mb86233_t *c, int state);
void mb86233_gpio2_w(mb86233_t *c, int state);
void mb86233_gpio3_w(mb86233_t *c, int state);

static inline void mb86233_stall(mb86233_t *c) { c->stall = true; }

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_MB86233_H */

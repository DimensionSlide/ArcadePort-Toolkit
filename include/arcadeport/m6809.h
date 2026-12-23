#ifndef ARCADEPORT_M6809_H
#define ARCADEPORT_M6809_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Motorola MC6809 / MC6809E interpreter (Phase 12, original code written
   from the public MC6809E programming manual; no emulator source copied).
   Cycle counts follow the data sheet. The caller owns the bus: read and
   write callbacks take a 16-bit address. */

enum { M6809_CC_C = 0x01, M6809_CC_V = 0x02, M6809_CC_Z = 0x04, M6809_CC_N = 0x08,
       M6809_CC_I = 0x10, M6809_CC_H = 0x20, M6809_CC_F = 0x40, M6809_CC_E = 0x80 };

typedef struct m6809_bus {
    void *ctx;
    uint8_t (*read)(void *ctx, uint16_t addr);
    void (*write)(void *ctx, uint16_t addr, uint8_t data);
} m6809_bus;

typedef struct m6809 {
    uint8_t a, b, dp, cc;
    uint16_t x, y, u, s, pc;
    /* input lines (levels, set by the board): irq / firq are level
       sensitive (taken when the matching mask bit is clear), nmi is edge */
    int irq, firq, nmi;
    int nmi_armed;      /* NMI is ignored until S has been loaded */
    int wait;           /* 0 running, 1 SYNC, 2 CWAI */
    int halted;         /* instruction fetch is stalled by the board */
    uint64_t cycles;    /* total cycles executed */
    m6809_bus bus;
} m6809;

void m6809_init(m6809 *c, const m6809_bus *bus);
void m6809_reset(m6809 *c);
/* Executes one instruction (or takes one pending interrupt, or idles one
   cycle while waiting). Returns the cycles used. */
int m6809_step(m6809 *c);
/* Helpers for tests / traces. */
uint16_t m6809_d(const m6809 *c);

#ifdef __cplusplus
}
#endif
#endif

#ifndef ARCADEPORT_M6800_H
#define ARCADEPORT_M6800_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Motorola MC6800 / MC6808 interpreter (Phase 12, original code written from
   the public M6800 programming manual). The MC6808 is a 6800 with an
   internal clock generator, so one core serves both. Cycle counts follow the
   data sheet. */

enum { M6800_CC_C = 0x01, M6800_CC_V = 0x02, M6800_CC_Z = 0x04, M6800_CC_N = 0x08,
       M6800_CC_I = 0x10, M6800_CC_H = 0x20 };

typedef struct m6800_bus {
    void *ctx;
    uint8_t (*read)(void *ctx, uint16_t addr);
    void (*write)(void *ctx, uint16_t addr, uint8_t data);
} m6800_bus;

typedef struct m6800 {
    uint8_t a, b, cc;       /* cc bits 6 and 7 always read as 1 */
    uint16_t x, sp, pc;
    int irq, nmi;           /* irq level; nmi is an edge flag cleared when taken */
    int wait;               /* WAI executed */
    uint64_t cycles;
    m6800_bus bus;
} m6800;

void m6800_init(m6800 *c, const m6800_bus *bus);
void m6800_reset(m6800 *c);
/* One instruction, or one interrupt entry, or one idle cycle in WAI. Returns the cycles used. */
int m6800_step(m6800 *c);

#ifdef __cplusplus
}
#endif
#endif

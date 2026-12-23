#ifndef ARCADEPORT_M6502_H
#define ARCADEPORT_M6502_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* MOS 6502 interpreter (Phase 13, original code written from the public
   MCS6500 programming manual and the well known NMOS behaviour tables; no
   emulator source copied). NMOS decimal mode (ADC / SBC), NMI (edge), IRQ
   (level), RESET, page-crossing cycle penalties and the dummy write of
   read-modify-write instructions are implemented. Undocumented opcodes act
   as 1-byte 2-cycle NOPs and are counted in `illegal`. */

enum { M6502_C = 0x01, M6502_Z = 0x02, M6502_I = 0x04, M6502_D = 0x08,
       M6502_B = 0x10, M6502_U = 0x20, M6502_V = 0x40, M6502_N = 0x80 };

typedef struct m6502_bus {
    void *ctx;
    uint8_t (*read)(void *ctx, uint16_t addr);
    void (*write)(void *ctx, uint16_t addr, uint8_t data);
} m6502_bus;

typedef struct m6502 {
    uint8_t a, x, y, s, p;
    uint16_t pc;
    int irq;            /* level, taken when the I flag is clear */
    int nmi;            /* level, taken on a rising edge */
    int nmi_prev;
    uint64_t cycles;    /* total cycles executed */
    unsigned long illegal;
    m6502_bus bus;
} m6502;

void m6502_init(m6502 *c, const m6502_bus *bus);
/* RESET sequence: I set, S = 0xFD, PC from $FFFC (7 cycles are counted). */
void m6502_reset(m6502 *c);
/* Executes one instruction (or takes a pending interrupt); returns cycles used. */
int m6502_step(m6502 *c);

#ifdef __cplusplus
}
#endif
#endif

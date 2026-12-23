#ifndef ARCADEPORT_M68K_BUS_H
#define ARCADEPORT_M68K_BUS_H

#include <stdint.h>

/* The Musashi 68000 core talks to one global bus. Every board that uses it
   (CPS-2, CPS-1) registers its handlers here before it runs the CPU. */
typedef struct m68k_bus_ops {
    uint16_t (*read16)(void *ctx, uint32_t addr);               /* data read of the 16-bit word at addr */
    uint16_t (*fetch16)(void *ctx, uint32_t addr);              /* instruction-stream read */
    void (*write16)(void *ctx, uint32_t addr, uint16_t v, uint32_t mask); /* mask 0xff00, 0x00ff or 0xffff */
} m68k_bus_ops;

void m68k_bus_set(const m68k_bus_ops *ops, void *ctx);

#endif

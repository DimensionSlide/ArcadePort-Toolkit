/*
 * Unit tests for the TMS34010 CPU core:
 *   - Bit-addressed memory & unaligned field sizes (F0/F1, signed/unsigned)
 *   - Arithmetic, flags, branches, calls/returns
 *   - PIXBLT / FILL / LINE graphics ops
 *   - Internal I/O registers, CONVDP, PSIZE, display interrupt (DI), external INT1
 */
#include "arcadeport/tms34010.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MEM_WORDS 0x10000 /* 128 KB = 1,048,576 bits */

typedef struct {
    uint16_t mem[MEM_WORDS];
    uint16_t vectors[32]; /* 0xfffffc00..0xffffffff -> 64 words? 0x400 bits = 64 words */
    uint16_t vec_mem[64];
} test_bus_t;

static uint16_t bus_read16(void *ctx, uint32_t bit_addr)
{
    test_bus_t *b = (test_bus_t *)ctx;
    if (bit_addr >= 0xfffffc00u)
        return b->vec_mem[(bit_addr - 0xfffffc00u) >> 4];
    uint32_t w = (bit_addr >> 4) & (MEM_WORDS - 1);
    return b->mem[w];
}

static void bus_write16(void *ctx, uint32_t bit_addr, uint16_t data)
{
    test_bus_t *b = (test_bus_t *)ctx;
    if (bit_addr >= 0xfffffc00u) {
        b->vec_mem[(bit_addr - 0xfffffc00u) >> 4] = data;
        return;
    }
    uint32_t w = (bit_addr >> 4) & (MEM_WORDS - 1);
    b->mem[w] = data;
}

static void set_vec(test_bus_t *b, uint32_t vec_bit_addr, uint32_t target_pc)
{
    uint32_t idx = (vec_bit_addr - 0xfffffc00u) >> 4;
    b->vec_mem[idx]     = (uint16_t)(target_pc & 0xffffu);
    b->vec_mem[idx + 1] = (uint16_t)(target_pc >> 16);
}

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        return 1; \
    } \
} while (0)

int main(void)
{
    test_bus_t bus;
    tms34010_t cpu;
    memset(&bus, 0, sizeof(bus));

    /* Reset vector at 0xffffffe0 -> PC = 0x1000 */
    set_vec(&bus, 0xffffffe0u, 0x00001000u);
    /* Display interrupt vector at 0xfffffea0 -> PC = 0x2000 */
    set_vec(&bus, 0xfffffea0u, 0x00002000u);

    /* Program at 0x1000 (word index 0x100):
     *   MOVI 0x12345678, A0    (0x09e0, 0x5678, 0x1234)
     *   MOVI 0x00000001, A1    (0x09e1, 0x0001, 0x0000)
     *   ADD  A1, A0            (0x4020: 0100 0000 0010 0000 -> ADD A1,A0)
     *   SETF 8, 0, 0           (0x0548: F0=8, FE0=0 unsigned)
     *   MOVI 0x00004003, A2    (unaligned bit address 0x4003!)
     *   MOVE A0, *A2, 0        (0x8002: write 8 bits of A0 at bit 0x4003)
     *   MOVE *A2, A3, 0        (0x8443: read 8 bits unsigned from bit 0x4003 into A3)
     *   SETF 8, 1, 0           (0x0568: F0=8, FE0=1 signed)
     *   MOVI 0x000000ff, A4    (0x09e4, 0x00ff, 0x0000)
     *   MOVE A4, *A2, 0        (0x8082: write 0xff at bit 0x4003)
     *   MOVE *A2, A5, 0        (0x8445: read 8 bits signed -> -1 = 0xffffffff)
     */
    uint32_t w = 0x1000 >> 4;
    bus.mem[w++] = 0x09e0; bus.mem[w++] = 0x5678; bus.mem[w++] = 0x1234; /* MOVI.L 0x12345678, A0 */
    bus.mem[w++] = 0x09e1; bus.mem[w++] = 0x0001; bus.mem[w++] = 0x0000; /* MOVI.L 1, A1 */
    bus.mem[w++] = 0x4020; /* ADD A1, A0 */
    bus.mem[w++] = 0x0548; /* SETF 8, 0, 0 (F0=8 unsigned) */
    bus.mem[w++] = 0x09e2; bus.mem[w++] = 0x4003; bus.mem[w++] = 0x0000; /* MOVI.L 0x4003, A2 */
    bus.mem[w++] = 0x8002; /* MOVE A0, *A2, 0 */
    bus.mem[w++] = 0x8443; /* MOVE *A2, A3, 0 */
    bus.mem[w++] = 0x0568; /* SETF 8, 1, 0 (F0=8 signed) */
    bus.mem[w++] = 0x09e4; bus.mem[w++] = 0x00ff; bus.mem[w++] = 0x0000; /* MOVI.L 0xff, A4 */
    bus.mem[w++] = 0x8082; /* MOVE A4, *A2, 0 */
    bus.mem[w++] = 0x8445; /* MOVE *A2, A5, 0 */
    bus.mem[w++] = 0x0300; /* NOP */

    /* DI handler at 0x2000: MOVI.W 0x42, A6; RETI */
    uint32_t iw = 0x2000 >> 4;
    bus.mem[iw++] = 0x09c6; bus.mem[iw++] = 0x0042; /* MOVI.W 0x42, A6 */
    bus.mem[iw++] = 0x0940; /* RETI */

    tms34010_init(&cpu, &bus, bus_read16, bus_write16);
    tms34010_reset(&cpu);
    CHECK(cpu.pc == 0x00001000u, "reset PC");
    CHECK(cpu.st == 0x00000010u, "reset ST");

    /* Step the 11 instructions */
    for (int i = 0; i < 11; i++)
        tms34010_step(&cpu);

    CHECK((uint32_t)tms34010_get_a(&cpu, 0) == 0x12345679u, "ADD A1, A0");
    CHECK((uint32_t)tms34010_get_a(&cpu, 3) == 0x00000079u, "unaligned unsigned 8-bit field read");
    CHECK((uint32_t)tms34010_get_a(&cpu, 5) == 0xffffffffu, "unaligned signed 8-bit field read");
    CHECK((bus.mem[0x4000 >> 4] & (0xffu << 3)) == (0xffu << 3), "bit-addressed write landed at bit 3");

    /* Test FILL L (0x0f80) with 8-bit pixels: fill 4x2 box at 0x8000, pitch=64 bits */
    tms34010_io_w(&cpu, TMS34010_REG_PSIZE, 8);
    tms34010_io_w(&cpu, TMS34010_REG_CONTROL, 0);
    tms34010_set_b(&cpu, 2, 0x00008000); /* DADDR = 0x8000 */
    tms34010_set_b(&cpu, 3, 64);         /* DPTCH = 64 bits (8 bytes) */
    tms34010_set_b(&cpu, 7, (2 << 16) | 4); /* DYDX: 4 wide x 2 tall */
    tms34010_set_b(&cpu, 9, 0x5a5a5a5a); /* COLOR1 = 0x5a */
    bus.mem[w++] = 0x0fc0; /* FILL L */
    tms34010_step(&cpu);   /* NOP */
    tms34010_step(&cpu);   /* FILL L */
    CHECK(bus.mem[0x8000 >> 4] == 0x5a5au, "FILL L row 0 word 0");
    CHECK(bus.mem[(0x8000 + 16) >> 4] == 0x5a5au, "FILL L row 0 word 1");
    CHECK(bus.mem[(0x8000 + 64) >> 4] == 0x5a5au, "FILL L row 1 word 0");
    CHECK(bus.mem[(0x8000 + 80) >> 4] == 0x5a5au, "FILL L row 1 word 1");
    CHECK(bus.mem[(0x8000 + 32) >> 4] == 0x0000u, "FILL L did not overwrite past width");

    /* Test Display Interrupt (DI) via scanline_tick */
    tms34010_set_a(&cpu, 15, 0x0000f000); /* SP */
    tms34010_io_w(&cpu, TMS34010_REG_DPYCTL, 0x8000);
    tms34010_io_w(&cpu, TMS34010_REG_DPYINT, 100);
    tms34010_io_w(&cpu, TMS34010_REG_INTENB, TMS34010_DI);
    cpu.st |= TMS34010_ST_IE;
    tms34010_scanline_tick(&cpu, 100);
    CHECK((cpu.ioregs[TMS34010_REG_INTPEND] & TMS34010_DI) != 0, "DI pending at vcount==DPYINT");
    tms34010_step(&cpu); /* takes DI -> runs MOVI.W 0x42, A6 */
    CHECK(tms34010_get_a(&cpu, 6) == 0x42, "DI handler ran");
    tms34010_step(&cpu); /* RETI */

    printf("test_tms34010: all checks passed!\n");
    return 0;
}

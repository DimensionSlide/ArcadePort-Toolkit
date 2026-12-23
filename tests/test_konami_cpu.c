#include "arcadeport/konami_cpu.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t mem[65536];
    uint8_t last_line;
} test_bus_t;

static uint8_t t_rd(void *ctx, uint16_t a) { return ((test_bus_t *)ctx)->mem[a]; }
static void t_wr(void *ctx, uint16_t a, uint8_t v) { ((test_bus_t *)ctx)->mem[a] = v; }
static void t_sl(void *ctx, uint8_t v) { ((test_bus_t *)ctx)->last_line = v; }

int main(void) {
    test_bus_t bus;
    memset(&bus, 0, sizeof(bus));
    /* Reset vector -> 0x8000 */
    bus.mem[0xfffe] = 0x80; bus.mem[0xffff] = 0x00;

    /* Program at 0x8000:
       0x38 0x2a          SETLINE #$2A
       0x42 0x12 0x34     LDX #$1234
       0x44 0x00 0x10     LDY #$0010
       0xb4               LMUL  -> X=0x0001, Y=0x2340
       0x11 0x05          LDB #$05
       0x42 0x00 0x2b     LDX #$002b (43)
       0xb5               DIVX  -> X=8, B=3
       0x40 0x01 0x00     LDD #$0100
       0xb8 0x02          LSRD #2 -> D=0x0040
       0x42 0x20 0x00     LDX #$2000
       0x46 0x00 0x04     LDU #$0004
       0x10 0xaa          LDA #$AA
       0xcf               BSET  -> mem[0x2000..2003] = 0xAA
       0x60 0xfe          BRA $
    */
    const uint8_t prog[] = {
        0x38, 0x2a,
        0x42, 0x12, 0x34,
        0x44, 0x00, 0x10,
        0xb4,
        0x11, 0x05,
        0x42, 0x00, 0x2b,
        0xb5,
        0x40, 0x01, 0x00,
        0xb8, 0x02,
        0x42, 0x20, 0x00,
        0x46, 0x00, 0x04,
        0x10, 0xaa,
        0xcf,
        0x60, 0xfe
    };
    memcpy(&bus.mem[0x8000], prog, sizeof(prog));

    konami_cpu_t cpu;
    konami_init(&cpu, &bus, t_rd, t_wr, t_sl);
    konami_reset(&cpu);

    konami_step(&cpu); if (bus.last_line != 0x2a) { fprintf(stderr, "FAIL SETLINE\n"); return 1; }
    konami_step(&cpu); konami_step(&cpu); konami_step(&cpu);
    if (cpu.x != 0x0001 || cpu.y != 0x2340) { fprintf(stderr, "FAIL LMUL x=%04x y=%04x\n", cpu.x, cpu.y); return 1; }
    konami_step(&cpu); konami_step(&cpu); konami_step(&cpu);
    if (cpu.x != 8 || cpu.b != 3) { fprintf(stderr, "FAIL DIVX x=%04x b=%02x\n", cpu.x, cpu.b); return 1; }
    konami_step(&cpu); konami_step(&cpu);
    if (cpu.a != 0x00 || cpu.b != 0x40) { fprintf(stderr, "FAIL LSRD d=%02x%02x\n", cpu.a, cpu.b); return 1; }
    konami_step(&cpu); konami_step(&cpu); konami_step(&cpu); konami_step(&cpu);
    for (int i = 0; i < 4; i++) if (bus.mem[0x2000 + i] != 0xaa) { fprintf(stderr, "FAIL BSET\n"); return 1; }

    printf("konami_cpu_unit: all 5 checks passed\n");
    return 0;
}

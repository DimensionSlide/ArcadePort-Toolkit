#include "arcadeport/z80.h"

#include <stdio.h>
#include <string.h>

static uint8_t mem[65536];
static const uint8_t prog[] = {0x3e, 0x00, 0x3c, 0xfe, 0x0a, 0x20, 0xfb, 0x47, 0x76};

static uint8_t rd(void *ctx, uint16_t a) { (void)ctx; return mem[a]; }
static void wr(void *ctx, uint16_t a, uint8_t v) { (void)ctx; mem[a] = v; }
static uint8_t inb(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void outb(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

void ap_recomp_run(z80_t *cpu, unsigned step_limit);

static void prep(z80_t *cpu, z80_bus *bus) {
    memset(mem, 0, sizeof mem);
    memcpy(mem, prog, sizeof prog);
    memset(cpu, 0, sizeof *cpu);
    z80_reset(cpu);
    cpu->bus = bus;
    cpu->pc = 0;
}

int main(void) {
    z80_bus bus = {rd, wr, inb, outb, NULL};
    z80_t interp, rec;
    prep(&interp, &bus);
    for (int i = 0; i < 10000 && !interp.halted; i++) z80_step(&interp);
    prep(&rec, &bus);
    ap_recomp_run(&rec, 10000);
    if (!rec.halted || rec.a != interp.a || rec.b != interp.b || rec.a != 10 || rec.b != 10) {
        fprintf(stderr, "emit mismatch interp A=%u B=%u recomp A=%u B=%u halted=%u\n",
                interp.a, interp.b, rec.a, rec.b, rec.halted);
        return 1;
    }
    printf("emit test: ok\n");
    return 0;
}

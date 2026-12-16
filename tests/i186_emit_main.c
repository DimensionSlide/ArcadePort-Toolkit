#include "arcadeport/i186.h"

#include <stdio.h>
#include <string.h>

static uint8_t mem[256];
static const uint8_t prog[] = {0xb8, 0x00, 0x00, 0x05, 0x0a, 0x00, 0xf4};

static uint8_t rd(void *ctx, uint32_t addr) { (void)ctx; return mem[addr & 0xff]; }
static void wr(void *ctx, uint32_t addr, uint8_t v) { (void)ctx; mem[addr & 0xff] = v; }
static uint8_t inb(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void outb(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

void ap_i186_run(i186_t *cpu, unsigned limit);

static void prep(i186_t *cpu, i186_bus *bus) {
    memset(mem, 0, sizeof mem);
    memcpy(mem, prog, sizeof prog);
    memset(cpu, 0, sizeof *cpu);
    i186_reset(cpu);
    cpu->bus = bus;
    cpu->cs = 0;
    cpu->ip = 0;
    cpu->flags = I186_FLAG_FIXED;
}

int main(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t interp, rec;
    prep(&interp, &bus);
    while (!interp.halted) i186_step(&interp);
    prep(&rec, &bus);
    ap_i186_run(&rec, 8);
    if (!rec.halted || rec.ax != 10 || interp.ax != 10 || rec.flags != interp.flags) {
        fprintf(stderr, "emit mismatch interp ax=%u flags=%04x recomp ax=%u flags=%04x halted=%u\n",
                interp.ax, interp.flags, rec.ax, rec.flags, rec.halted);
        return 1;
    }
    printf("i186 emit test: ok\n");
    return 0;
}

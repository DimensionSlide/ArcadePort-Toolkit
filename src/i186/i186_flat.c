#include "arcadeport/i186.h"

/* Flat 1 MiB image for the single-step harness. Not used by a board. */

uint8_t i186_flat_mem[1 << 20];

static uint8_t rd(void *ctx, uint32_t addr) {
    (void)ctx;
    return i186_flat_mem[addr & 0xfffffu];
}

static void wr(void *ctx, uint32_t addr, uint8_t value) {
    (void)ctx;
    i186_flat_mem[addr & 0xfffffu] = value;
}

static uint8_t inb(void *ctx, uint16_t port) {
    (void)ctx;
    (void)port;
    return 0xff;
}

static void outb(void *ctx, uint16_t port, uint8_t value) {
    (void)ctx;
    (void)port;
    (void)value;
}

static const i186_bus flat_bus = {rd, wr, inb, outb, NULL, NULL, NULL};

void i186_bind_flat(i186_t *cpu) { cpu->bus = &flat_bus; }

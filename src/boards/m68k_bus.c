/* Musashi bus glue shared by the boards that use the 68000 (CPS-2, CPS-1). */
#include "m68k_bus.h"
#include "m68k.h"

static const m68k_bus_ops *g_ops;
static void *g_ctx;

void m68k_bus_set(const m68k_bus_ops *ops, void *ctx) { g_ops = ops; g_ctx = ctx; }

unsigned int m68k_read_memory_8(unsigned int a) {
    uint16_t w = g_ops->read16(g_ctx, a);
    return (a & 1) ? (w & 0xff) : (w >> 8);
}
unsigned int m68k_read_memory_16(unsigned int a) { return g_ops->read16(g_ctx, a & ~1u); }
unsigned int m68k_read_memory_32(unsigned int a) {
    return ((unsigned int)g_ops->read16(g_ctx, a) << 16) | g_ops->read16(g_ctx, a + 2);
}
unsigned int m68k_read_immediate_16(unsigned int a) { return g_ops->fetch16(g_ctx, a & ~1u); }
unsigned int m68k_read_immediate_32(unsigned int a) {
    return ((unsigned int)g_ops->fetch16(g_ctx, a) << 16) | g_ops->fetch16(g_ctx, a + 2);
}
/* PC-relative operands are instruction-stream reads on the 68000. */
unsigned int m68k_read_pcrelative_8(unsigned int a) {
    uint16_t w = g_ops->fetch16(g_ctx, a);
    return (a & 1) ? (w & 0xff) : (w >> 8);
}
unsigned int m68k_read_pcrelative_16(unsigned int a) { return g_ops->fetch16(g_ctx, a & ~1u); }
unsigned int m68k_read_pcrelative_32(unsigned int a) {
    return ((unsigned int)g_ops->fetch16(g_ctx, a) << 16) | g_ops->fetch16(g_ctx, a + 2);
}
unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_pcrelative_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_pcrelative_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_pcrelative_32(a); }

void m68k_write_memory_8(unsigned int a, unsigned int v) {
    if (a & 1) g_ops->write16(g_ctx, a, (uint16_t)(v & 0xff), 0x00ff);
    else g_ops->write16(g_ctx, a, (uint16_t)((v & 0xff) << 8), 0xff00);
}
void m68k_write_memory_16(unsigned int a, unsigned int v) { g_ops->write16(g_ctx, a & ~1u, (uint16_t)v, 0xffff); }
void m68k_write_memory_32(unsigned int a, unsigned int v) {
    g_ops->write16(g_ctx, a, (uint16_t)(v >> 16), 0xffff);
    g_ops->write16(g_ctx, a + 2, (uint16_t)v, 0xffff);
}

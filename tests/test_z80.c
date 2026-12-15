#include "arcadeport/z80.h"
#include "arcadeport/z80_ops.h"

#include <stdio.h>
#include <string.h>

static uint8_t mem[65536];

static uint8_t rd(void *ctx, uint16_t a) { return ((uint8_t *)ctx)[a]; }
static void wr(void *ctx, uint16_t a, uint8_t v) { ((uint8_t *)ctx)[a] = v; }
static uint8_t inb(void *ctx, uint16_t p) { (void)ctx; (void)p; return 0xff; }
static void outb(void *ctx, uint16_t p, uint8_t v) { (void)ctx; (void)p; (void)v; }

static int g_failures;

static void expect(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
        g_failures++;
    }
}

static void run_image(const uint8_t *code, size_t n, z80_t *cpu) {
    z80_bus bus = {rd, wr, inb, outb, mem};
    memset(mem, 0, sizeof mem);
    memcpy(mem, code, n);
    memset(cpu, 0, sizeof *cpu);
    z80_reset(cpu);
    cpu->bus = &bus;
    cpu->pc = 0;
    for (int i = 0; i < 100000 && !cpu->halted; i++) z80_step(cpu);
}

static void test_loop(void) {
    const uint8_t code[] = {0x3e, 0x00, 0x3c, 0xfe, 0x0a, 0x20, 0xfb, 0x47, 0x76};
    z80_t cpu;
    run_image(code, sizeof code, &cpu);
    expect(cpu.halted, "loop halted");
    expect(cpu.a == 10, "loop A == 10");
    expect(cpu.b == 10, "loop B == 10");
}

static void test_indexed_store_keeps_h(void) {
    /* DD 74 01 = LD (IX+1), H. H is the real H, not IXH. */
    const uint8_t code[] = {0xdd, 0x74, 0x01, 0x76};
    z80_t cpu;
    z80_bus bus = {rd, wr, inb, outb, mem};
    memset(mem, 0, sizeof mem);
    memcpy(mem, code, sizeof code);
    memset(&cpu, 0, sizeof cpu);
    z80_reset(&cpu);
    cpu.bus = &bus;
    cpu.ixh = 0x10;
    cpu.ixl = 0x00;
    cpu.h = 0x5a;
    z80_step(&cpu);
    expect(mem[0x1001] == 0x5a, "LD (IX+1),H stores H");
    expect(cpu.ixh == 0x10 && cpu.ixl == 0x00, "IX unchanged");
}

static void test_inc_ixh(void) {
    z80_t cpu;
    z80_bus bus = {rd, wr, inb, outb, mem};
    const uint8_t code[] = {0xdd, 0x24, 0x76};
    memset(mem, 0, sizeof mem);
    memcpy(mem, code, sizeof code);
    memset(&cpu, 0, sizeof cpu);
    z80_reset(&cpu);
    cpu.bus = &bus;
    cpu.ixh = 0x00;
    cpu.ixl = 0xff;
    z80_step(&cpu);
    expect(cpu.ixh == 1 && cpu.ixl == 0xff, "INC IXH");
    expect((cpu.f & Z80_ZF) == 0, "INC IXH not zero");
}

static void test_sll(void) {
    z80_t cpu;
    memset(&cpu, 0, sizeof cpu);
    uint8_t r = z80_sll(&cpu, 0x80);
    expect(r == 0x01, "SLL 0x80 -> 0x01");
    expect(cpu.f & Z80_CF, "SLL carry out");
}

static void test_scf_or(void) {
    z80_t cpu;
    memset(&cpu, 0, sizeof cpu);
    cpu.a = 0x00;
    cpu.f = Z80_YF | Z80_XF;
    cpu.q = 0; /* previous instruction did not compute flags */
    z80_scf(&cpu);
    expect(cpu.f & Z80_CF, "SCF sets carry");
    expect(cpu.f & Z80_YF, "SCF ORs Y from old F");
    expect(cpu.f & Z80_XF, "SCF ORs X from old F");
    expect((cpu.f & Z80_HF) == 0, "SCF clears H");
}

static void test_decode_lengths(void) {
    z80_insn in;
    const uint8_t nop[] = {0x00};
    const uint8_t ld[] = {0x01, 0x34, 0x12};
    const uint8_t cb[] = {0xcb, 0x07};
    const uint8_t ddcb[] = {0xdd, 0xcb, 0x01, 0x06};
    const uint8_t ed[] = {0xed, 0x44};
    const uint8_t jp[] = {0xc3, 0x00, 0x02};
    expect(z80_decode(nop, 1, &in) == 1 && in.kind == Z80_KIND_NOP, "nop");
    expect(z80_decode(ld, 3, &in) == 3, "ld bc,nn");
    expect(z80_decode(cb, 2, &in) == 2, "rlc a length");
    expect(z80_decode(ddcb, 4, &in) == 4, "dd cb length");
    expect(z80_decode(ed, 2, &in) == 2, "neg length");
    expect(z80_decode(jp, 3, &in) == 3 && in.kind == Z80_KIND_JP, "jp");
    for (int op = 0; op < 256; op++) {
        uint8_t b = (uint8_t)op;
        uint8_t buf[8] = {b, 0, 0, 0, 0xdd, 0, 0, 0};
        if (!z80_decode(buf, 4, &in) || in.len == 0 || in.text[0] == 0) {
            fprintf(stderr, "base opcode %02x did not decode\n", op);
            g_failures++;
            break;
        }
    }
    for (int op = 0; op < 256; op++) {
        uint8_t buf[4] = {0xcb, (uint8_t)op, 0, 0};
        if (z80_decode(buf, 4, &in) != 2 || in.text[0] == 0) {
            fprintf(stderr, "cb %02x did not decode\n", op);
            g_failures++;
            break;
        }
    }
    for (int op = 0; op < 256; op++) {
        uint8_t buf[6] = {0xed, (uint8_t)op, 0, 0, 0, 0};
        if (z80_decode(buf, 6, &in) < 2 || in.text[0] == 0) {
            fprintf(stderr, "ed %02x did not decode\n", op);
            g_failures++;
            break;
        }
    }
}

int main(void) {
    test_loop();
    test_indexed_store_keeps_h();
    test_inc_ixh();
    test_sll();
    test_scf_or();
    test_decode_lengths();
    if (g_failures) {
        fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    printf("z80 unit tests: ok\n");
    return 0;
}

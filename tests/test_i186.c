#include "arcadeport/boards/leland_sound.h"
#include "arcadeport/i186.h"

#include <stdio.h>
#include <string.h>

static uint8_t mem[1 << 16];
static int g_failures;

static uint8_t rd(void *ctx, uint32_t addr) { (void)ctx; return mem[addr & 0xffff]; }
static void wr(void *ctx, uint32_t addr, uint8_t v) { (void)ctx; mem[addr & 0xffff] = v; }
static uint8_t inb(void *ctx, uint16_t port) { (void)ctx; return (uint8_t)(port == 0x10 ? 0x5a : 0xff); }
static void outb(void *ctx, uint16_t port, uint8_t v) { (void)ctx; mem[0x8000 + (port & 0x7f)] = v; }

static void expect(int cond, const char *msg) {
    if (!cond) {
        fprintf(stderr, "FAIL %s\n", msg);
        g_failures++;
    }
}

static void boot(i186_t *cpu, const i186_bus *bus) {
    memset(mem, 0, sizeof mem);
    memset(cpu, 0, sizeof *cpu);
    i186_reset(cpu);
    cpu->bus = bus;
    cpu->cs = 0;
    cpu->ds = 0;
    cpu->es = 0;
    cpu->ss = 0;
    cpu->sp = 0x1000;
    cpu->ip = 0;
    cpu->flags = I186_FLAG_FIXED;
}

static void test_add_and_flags(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0xb8, 0xff, 0x7f, 0x05, 0x01, 0x00, 0xf4};
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    while (!cpu.halted) i186_step(&cpu);
    expect(cpu.ax == 0x8000, "add ax result");
    expect(cpu.flags & I186_OF, "add overflow");
    expect(cpu.flags & I186_SF, "add sign");
    expect(!(cpu.flags & I186_ZF), "add not zero");
}

static void test_push_sp_and_pusha(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0x54, 0x60, 0xf4}; /* push sp; pusha; hlt */
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    cpu.ax = 0x1111;
    cpu.sp = 0x2000;
    i186_step(&cpu);
    /* 80186 pushes the SP from before the push. */
    expect(mem[0x1ffe] == 0x00 && mem[0x1fff] == 0x20, "push sp stores original");
    expect(cpu.sp == 0x1ffe, "push sp adjusts sp");
    i186_step(&cpu);
    expect(cpu.sp == (uint16_t)(0x1ffe - 16), "pusha pushes eight words");
}

static void test_enter_leave(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0xc8, 0x04, 0x00, 0x00, 0xc9, 0xf4};
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    cpu.bp = 0x0100;
    cpu.sp = 0x2000;
    i186_step(&cpu); /* enter 4, 0 */
    expect(cpu.bp == 0x1ffe, "enter sets bp to the frame");
    expect(cpu.sp == (uint16_t)(cpu.bp - 4), "enter allocates");
    i186_step(&cpu); /* leave */
    expect(cpu.sp == 0x2000, "leave restores sp");
    expect(cpu.bp == 0x0100, "leave restores bp");
}

static void test_rep_movsb(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0xf3, 0xa4, 0xf4};
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    mem[0x100] = 0x11;
    mem[0x101] = 0x22;
    cpu.si = 0x100;
    cpu.di = 0x200;
    cpu.cx = 2;
    i186_step(&cpu);
    expect(mem[0x200] == 0x11 && mem[0x201] == 0x22, "rep movsb copies");
    expect(cpu.cx == 0 && cpu.si == 0x102 && cpu.di == 0x202, "rep movsb pointers");
}

static void test_imul_imm_and_push_imm(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0x6b, 0xc0, 0x03, 0x6a, 0xfe, 0xf4}; /* imul ax,ax,3; push -2 */
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    cpu.ax = 5;
    cpu.sp = 0x3000;
    i186_step(&cpu);
    expect(cpu.ax == 15, "imul ax,ax,3");
    expect(!(cpu.flags & I186_OF), "imul no overflow");
    i186_step(&cpu);
    expect(mem[0x2ffe] == 0xfe && mem[0x2fff] == 0xff, "push imm8 sign extends");
}

static void test_ins(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0x6c, 0xf4};
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    cpu.dx = 0x10;
    cpu.di = 0x400;
    i186_step(&cpu);
    expect(mem[0x400] == 0x5a, "insb stores the port byte");
    expect(cpu.di == 0x401, "insb advances di");
}

static void test_segment_override(void) {
    i186_bus bus = {rd, wr, inb, outb, NULL, NULL, NULL};
    i186_t cpu;
    const uint8_t code[] = {0x26, 0x8a, 0x07, 0xf4}; /* mov al, es:[bx] */
    boot(&cpu, &bus);
    memcpy(mem, code, sizeof code);
    cpu.es = 0x0100; /* physical 0x1000 */
    cpu.ds = 0x0200;
    cpu.bx = 0;
    mem[0x1000] = 0xab;
    mem[0x2000] = 0xcd;
    i186_step(&cpu);
    expect((cpu.ax & 0xff) == 0xab, "es override beats ds");
}

static void test_sound_latch(void) {
    leland_sound sound;
    leland_sound_reset(&sound);
    leland_sound_z80_command_lo(&sound, 0x34);
    leland_sound_z80_command_hi(&sound, 0x12);
    expect(sound.command == 0x1234, "z80 command latch");
    leland_sound_dac_w(&sound, 2, 0x80);
    expect(sound.dac[2] == 0x80, "dac channel");
    i186_periph_write(&sound.periph, I186_T0_MAXA, 2);
    i186_periph_write(&sound.periph, I186_T0_CTRL, 0x8000);
    i186_periph_tick(&sound.periph, 0);
    i186_periph_tick(&sound.periph, 0);
    expect(i186_periph_read(&sound.periph, I186_T0_CNT) == 0, "timer wraps at max A");
    expect(i186_periph_read(&sound.periph, I186_INT_STATUS) & 1, "timer sets status");
}

static void test_decode_lengths(void) {
    i186_insn in;
    const uint8_t mov[] = {0xb8, 0x34, 0x12};
    const uint8_t enter[] = {0xc8, 0x10, 0x00, 0x01};
    const uint8_t rep[] = {0xf3, 0xa4};
    expect(i186_decode(mov, 3, &in) == 3 && in.kind == I186_KIND_MOV_R_IMM, "mov ax,imm");
    expect(i186_decode(enter, 4, &in) == 4, "enter length");
    expect(i186_decode(rep, 2, &in) == 2, "rep movsb length");
    expect(strstr(in.text, "a4") != NULL || in.len == 2, "rep text");
}

int main(void) {
    test_add_and_flags();
    test_push_sp_and_pusha();
    test_enter_leave();
    test_rep_movsb();
    test_imul_imm_and_push_imm();
    test_ins();
    test_segment_override();
    test_sound_latch();
    test_decode_lengths();
    if (g_failures) {
        fprintf(stderr, "%d failure(s)\n", g_failures);
        return 1;
    }
    printf("i186 unit tests: ok\n");
    return 0;
}

/* MOS 6502 core: flags, addressing modes, decimal mode, stack, branches,
   interrupts and cycle counts on small hand-assembled programs. No ROMs involved. */
#include "arcadeport/m6502.h"

#include <stdio.h>
#include <string.h>

static int failures, checks;
static uint8_t mem[65536];
static m6502 cpu;

#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static uint8_t rd(void *ctx, uint16_t a) { (void)ctx; return mem[a]; }
static void wr(void *ctx, uint16_t a, uint8_t d) { (void)ctx; mem[a] = d; }

static void boot(const uint8_t *prog, size_t n) {
    m6502_bus bus;
    memset(mem, 0xea, sizeof mem);
    memcpy(mem + 0x0600, prog, n);
    mem[0xfffc] = 0x00; mem[0xfffd] = 0x06;   /* RESET -> $0600 */
    mem[0xfffa] = 0x00; mem[0xfffb] = 0x30;   /* NMI   -> $3000 */
    mem[0xfffe] = 0x00; mem[0xffff] = 0x31;   /* IRQ   -> $3100 */
    mem[0x3000] = 0x40; mem[0x3100] = 0x40;   /* RTI */
    bus.ctx = NULL; bus.read = rd; bus.write = wr;
    m6502_init(&cpu, &bus);
    m6502_reset(&cpu);
}
static int steps(int n) { int t = 0; while (n-- > 0) t += m6502_step(&cpu); return t; }
#define P(...) static const uint8_t prog[] = {__VA_ARGS__}; boot(prog, sizeof prog)

static void test_reset(void) {
    P(0xea);
    EXPECT(cpu.pc == 0x0600, "reset loads PC from $FFFC");
    EXPECT(cpu.s == 0xfd, "reset leaves S = $FD");
    EXPECT(cpu.p & M6502_I, "reset sets I");
}

static void test_loads_flags(void) {
    P(0xa9, 0x00, 0xa2, 0x80, 0xa0, 0x7f);   /* LDA #0, LDX #$80, LDY #$7f */
    steps(1);
    EXPECT(cpu.a == 0 && (cpu.p & M6502_Z) && !(cpu.p & M6502_N), "LDA #0 sets Z");
    steps(1);
    EXPECT(cpu.x == 0x80 && (cpu.p & M6502_N) && !(cpu.p & M6502_Z), "LDX #$80 sets N");
    steps(1);
    EXPECT(cpu.y == 0x7f && !(cpu.p & (M6502_N | M6502_Z)), "LDY #$7f clears N and Z");
}

static void test_adc_sbc(void) {
    int t;
    { P(0x18, 0xa9, 0x50, 0x69, 0x50);       /* CLC LDA #$50 ADC #$50 -> $A0, V, N */
      steps(3);
      EXPECT(cpu.a == 0xa0 && (cpu.p & M6502_V) && (cpu.p & M6502_N) && !(cpu.p & M6502_C), "ADC signed overflow"); }
    { P(0x18, 0xa9, 0xff, 0x69, 0x01);       /* $FF + 1 = 0, C, Z */
      steps(3);
      EXPECT(cpu.a == 0 && (cpu.p & M6502_C) && (cpu.p & M6502_Z) && !(cpu.p & M6502_V), "ADC carry out"); }
    { P(0x38, 0xa9, 0x10, 0xe9, 0x20);       /* SEC LDA #$10 SBC #$20 -> $F0, borrow (C clear), N */
      steps(3);
      EXPECT(cpu.a == 0xf0 && !(cpu.p & M6502_C) && (cpu.p & M6502_N), "SBC borrow"); }
    { P(0xf8, 0x18, 0xa9, 0x19, 0x69, 0x28); /* SED CLC LDA #$19 ADC #$28 -> BCD $47 */
      steps(4);
      EXPECT(cpu.a == 0x47 && !(cpu.p & M6502_C), "decimal ADC 19 + 28 = 47"); }
    { P(0xf8, 0x18, 0xa9, 0x99, 0x69, 0x01); /* 99 + 01 = 00 carry */
      steps(4);
      EXPECT(cpu.a == 0x00 && (cpu.p & M6502_C), "decimal ADC 99 + 01 carries"); }
    { P(0xf8, 0x38, 0xa9, 0x50, 0xe9, 0x01); /* 50 - 01 = 49 */
      steps(4);
      EXPECT(cpu.a == 0x49 && (cpu.p & M6502_C), "decimal SBC 50 - 01 = 49"); }
    { P(0x18, 0xa9, 0x01, 0x69, 0x01);
      t = steps(3);
      EXPECT(t == 2 + 2 + 2, "CLC / LDA # / ADC # take 2 cycles each"); }
}

static void test_addressing(void) {
    { P(0xa2, 0x05, 0xa9, 0x77, 0x95, 0x10, 0xb5, 0x10, 0x85, 0x20, 0xa5, 0x20);   /* zp,X store / load */
      steps(2);
      steps(1); EXPECT(mem[0x15] == 0x77, "STA zp,X");
      cpu.a = 0; steps(1); EXPECT(cpu.a == 0x77, "LDA zp,X");
      cpu.a = 0x33; steps(1); EXPECT(mem[0x20] == 0x33, "STA zp");
      cpu.a = 0; steps(1); EXPECT(cpu.a == 0x33, "LDA zp"); }
    { /* (zp),Y and (zp,X): pointer at $40 -> $0800 */
      P(0xa0, 0x03, 0xb1, 0x40, 0xa2, 0x02, 0xa1, 0x3e);
      mem[0x40] = 0x00; mem[0x41] = 0x08; mem[0x0803] = 0xab; mem[0x0800] = 0xcd;
      steps(2); EXPECT(cpu.a == 0xab, "LDA (zp),Y");
      steps(2); EXPECT(cpu.a == 0xcd, "LDA (zp,X)"); }
    { /* abs,X with and without a page cross: 4 vs 5 cycles */
      P(0xa2, 0x01, 0xbd, 0x00, 0x09, 0xa2, 0xff, 0xbd, 0x01, 0x09);
      int t;
      steps(1);
      t = steps(1); EXPECT(t == 4, "LDA abs,X no page cross = 4 cycles");
      steps(1);
      t = steps(1); EXPECT(t == 5, "LDA abs,X page cross = 5 cycles"); }
    { /* JMP (ind) page wrap bug of the NMOS part */
      P(0x6c, 0xff, 0x10);
      mem[0x10ff] = 0x34; mem[0x1100] = 0x99; mem[0x1000] = 0x12;
      steps(1); EXPECT(cpu.pc == 0x1234, "JMP (ind) wraps within the page"); }
}

static void test_stack_flow(void) {
    { /* JSR / RTS */
      P(0x20, 0x10, 0x06, 0xea);
      mem[0x0610] = 0x60;
      int t = steps(1);
      EXPECT(cpu.pc == 0x0610 && t == 6 && cpu.s == 0xfb, "JSR");
      steps(1);
      EXPECT(cpu.pc == 0x0603 && cpu.s == 0xfd, "RTS returns after the JSR operand"); }
    { /* PHA PLA PHP PLP */
      P(0xa9, 0x42, 0x48, 0xa9, 0x00, 0x68, 0x08, 0xa9, 0xff, 0x28);
      steps(3); steps(1);
      EXPECT(cpu.a == 0x42, "PHA / PLA");
      steps(1); steps(1); steps(1);
      EXPECT((cpu.p & M6502_Z) == 0 && (cpu.p & M6502_N) == 0, "PLP restores the pushed flags"); }
    { /* BNE loop counts X down to 0 */
      P(0xa2, 0x05, 0xca, 0xd0, 0xfd, 0xea);
      steps(1);
      while (cpu.pc != 0x0605) m6502_step(&cpu);
      EXPECT(cpu.x == 0, "DEX / BNE loop"); }
    { /* taken branch costs 3 cycles, 4 across a page */
      P(0xa9, 0x00, 0xf0, 0x02);
      int t;
      steps(1); t = steps(1);
      EXPECT(t == 3, "taken BEQ = 3 cycles"); }
}

static void test_rmw(void) {
    P(0xe6, 0x30, 0x06, 0x30, 0x46, 0x30);   /* INC zp, ASL zp, LSR zp */
    mem[0x30] = 0x7f;
    steps(1); EXPECT(mem[0x30] == 0x80 && (cpu.p & M6502_N), "INC zp");
    steps(1); EXPECT(mem[0x30] == 0x00 && (cpu.p & M6502_C) && (cpu.p & M6502_Z), "ASL zp carries out bit 7");
    mem[0x30] = 0x01; steps(1);
    EXPECT(mem[0x30] == 0x00 && (cpu.p & M6502_C), "LSR zp carries out bit 0");
}

static void test_bit_cmp(void) {
    P(0xa9, 0x0f, 0x24, 0x50, 0xc9, 0x0f, 0xe0, 0x10);
    mem[0x50] = 0xc0;
    steps(1); steps(1);
    EXPECT((cpu.p & M6502_Z) && (cpu.p & M6502_N) && (cpu.p & M6502_V), "BIT copies bits 7 and 6, Z from A & M");
    steps(1); EXPECT((cpu.p & M6502_Z) && (cpu.p & M6502_C), "CMP equal sets Z and C");
    cpu.x = 0x05; steps(1); EXPECT(!(cpu.p & M6502_C) && (cpu.p & M6502_N), "CPX lower clears C");
}

static void test_interrupts(void) {
    { /* IRQ is level-triggered and masked by I */
      P(0x58, 0xea, 0xea, 0xea);       /* CLI NOP NOP NOP */
      steps(1);
      cpu.irq = 1;
      steps(1);
      EXPECT(cpu.pc == 0x3100 && (cpu.p & M6502_I), "IRQ vectors through $FFFE and sets I");
      cpu.irq = 0;
      steps(1);                          /* RTI */
      EXPECT(cpu.pc == 0x0601 && !(cpu.p & M6502_I), "RTI restores PC and flags"); }
    { P(0xea, 0xea, 0xea);             /* I stays set after reset: IRQ ignored */
      cpu.irq = 1;
      steps(1);
      EXPECT(cpu.pc == 0x0601, "IRQ ignored while I is set"); }
    { P(0xea, 0xea, 0xea);             /* NMI is edge-triggered */
      steps(1);
      cpu.nmi = 1;
      steps(1);
      EXPECT(cpu.pc == 0x3000, "NMI vectors through $FFFA");
      steps(1);                          /* RTI */
      EXPECT(cpu.pc == 0x0601, "NMI return address");
      steps(1);
      EXPECT(cpu.pc == 0x0602, "NMI does not retrigger while the line stays high"); }
    { P(0x00, 0x00);                   /* BRK pushes PC + 2 with B set */
      steps(1);
      EXPECT(cpu.pc == 0x3100 && (mem[0x01fd - 2] & M6502_B) && mem[0x01fd] == 0x06 && mem[0x01fc] == 0x02, "BRK stack frame"); }
}

int main(void) {
    test_reset();
    test_loads_flags();
    test_adc_sbc();
    test_addressing();
    test_stack_flow();
    test_rmw();
    test_bit_cmp();
    test_interrupts();
    printf("m6502: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

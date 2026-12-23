/* MC6800 / MC6808 core: instruction, flag, addressing, stack, interrupt and
   cycle checks on small hand-assembled programs. No ROMs involved. */
#include "arcadeport/m6800.h"

#include <stdio.h>
#include <string.h>

static int failures, checks;
static uint8_t mem[65536];
static m6800 cpu;

#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static uint8_t rd(void *ctx, uint16_t a) { (void)ctx; return mem[a]; }
static void wr(void *ctx, uint16_t a, uint8_t d) { (void)ctx; mem[a] = d; }

static void boot(const uint8_t *prog, size_t n) {
    m6800_bus bus;
    memset(mem, 0, sizeof mem);
    memcpy(mem + 0x1000, prog, n);
    mem[0xfffe] = 0x10; mem[0xffff] = 0x00;
    mem[0xfff8] = 0x30; mem[0xfff9] = 0x00; /* IRQ -> $3000 */
    mem[0xfffc] = 0x32; mem[0xfffd] = 0x00; /* NMI -> $3200 */
    mem[0xfffa] = 0x33; mem[0xfffb] = 0x00; /* SWI -> $3300 */
    mem[0x3000] = 0x3b; mem[0x3200] = 0x3b; mem[0x3300] = 0x3b; /* RTI */
    bus.ctx = NULL; bus.read = rd; bus.write = wr;
    m6800_init(&cpu, &bus);
    m6800_reset(&cpu);
}
static int steps(int n) { int t = 0; while (n-- > 0) t += m6800_step(&cpu); return t; }
#define P(...) static const uint8_t prog[] = {__VA_ARGS__}; boot(prog, sizeof prog)

static void test_alu(void) {
    int cy;
    { P(0x86, 0x7f, 0x8b, 0x01); /* LDAA #$7F ; ADDA #1 */
      cy = steps(2);
      EXPECT(cpu.pc == 0x1004 && cpu.a == 0x80 && (cpu.cc & M6800_CC_V) && (cpu.cc & M6800_CC_N) && (cpu.cc & M6800_CC_H) && !(cpu.cc & M6800_CC_C), "ADDA $7F+1");
      EXPECT(cy == 4, "LDAA imm + ADDA imm = 4 cycles"); }
    { P(0x86, 0x80, 0x8b, 0x80);
      steps(2);
      EXPECT(cpu.a == 0 && (cpu.cc & M6800_CC_C) && (cpu.cc & M6800_CC_Z) && (cpu.cc & M6800_CC_V), "ADDA $80+$80"); }
    { P(0x86, 0x10, 0xc6, 0x25, 0x1b); /* ABA */
      steps(3);
      EXPECT(cpu.a == 0x35, "ABA"); }
    { P(0x86, 0x35, 0xc6, 0x10, 0x10); /* SBA */
      steps(3);
      EXPECT(cpu.a == 0x25, "SBA"); }
    { P(0x86, 0x19, 0x8b, 0x28, 0x19); /* DAA */
      steps(3);
      EXPECT(cpu.a == 0x47, "DAA after 19+28"); }
    { P(0x86, 0x05, 0x81, 0x05); /* CMPA equal */
      steps(2);
      EXPECT(cpu.a == 5 && (cpu.cc & M6800_CC_Z), "CMPA equal"); }
    { P(0x86, 0x81, 0x44); /* LSRA: V = N ^ C = 0 ^ 1 */
      steps(2);
      EXPECT(cpu.a == 0x40 && (cpu.cc & M6800_CC_C) && (cpu.cc & M6800_CC_V) && !(cpu.cc & M6800_CC_N), "LSRA $81 sets C and V = N^C"); }
    { P(0x86, 0x81, 0x47); /* ASRA */
      steps(2);
      EXPECT(cpu.a == 0xc0 && (cpu.cc & M6800_CC_C) && (cpu.cc & M6800_CC_N), "ASRA keeps sign"); }
    { P(0x86, 0x40, 0x48); /* ASLA */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6800_CC_V) && (cpu.cc & M6800_CC_N), "ASLA $40 overflows"); }
    { P(0x86, 0x80, 0x40); /* NEGA */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6800_CC_V) && (cpu.cc & M6800_CC_C), "NEGA $80"); }
    { P(0x86, 0x0f, 0x43); /* COMA */
      steps(2);
      EXPECT(cpu.a == 0xf0 && (cpu.cc & M6800_CC_C), "COMA"); }
    { P(0x86, 0x7f, 0x4c); /* INCA */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6800_CC_V), "INCA $7F overflows"); }
    { P(0x86, 0x55, 0x4f); /* CLRA */
      steps(2);
      EXPECT(cpu.a == 0 && (cpu.cc & M6800_CC_Z), "CLRA"); }
    { P(0x86, 0x42, 0x16); /* TAB */
      steps(2);
      EXPECT(cpu.b == 0x42, "TAB"); }
    { P(0x0d, 0x07); /* SEC ; TPA: bits 6 and 7 read as 1 */
      steps(2);
      EXPECT(cpu.a == (0xc0 | M6800_CC_C | M6800_CC_I), "TPA reads CC with bits 6-7 set (I is set at reset)"); }
}

static void test_memory(void) {
    int cy;
    { P(0xce, 0x20, 0x00, 0x86, 0x5a, 0xa7, 0x00, 0x97, 0x40, 0xb7, 0x21, 0x00, 0xa6, 0x00, 0xb6, 0x21, 0x00);
      steps(2);
      cy = steps(1);
      EXPECT(mem[0x2000] == 0x5a && cy == 6, "STAA 0,X (6 cycles)");
      cy = steps(1);
      EXPECT(mem[0x40] == 0x5a && cy == 4, "STAA direct (4 cycles)");
      cy = steps(1);
      EXPECT(mem[0x2100] == 0x5a && cy == 5, "STAA extended (5 cycles)");
      cpu.a = 0;
      cy = steps(1);
      EXPECT(cpu.a == 0x5a && cy == 5, "LDAA 0,X (5 cycles)");
      cpu.a = 0;
      cy = steps(1);
      EXPECT(cpu.a == 0x5a && cy == 4, "LDAA extended (4 cycles)"); }
    { P(0xce, 0x20, 0x00, 0x6c, 0x00, 0x7a, 0x20, 0x00, 0x7f, 0x20, 0x01); /* INC 0,X ; DEC ext ; CLR ext */
      mem[0x2000] = 0x7f; mem[0x2001] = 0x99;
      steps(2);
      EXPECT(mem[0x2000] == 0x80 && (cpu.cc & M6800_CC_V), "INC memory");
      steps(1);
      EXPECT(mem[0x2000] == 0x7f && (cpu.cc & M6800_CC_V), "DEC memory");
      cy = steps(1);
      EXPECT(mem[0x2001] == 0 && cy == 6, "CLR extended (6 cycles)"); }
    { P(0xce, 0x12, 0x34, 0x08, 0x09, 0x8c, 0x12, 0x34); /* LDX ; INX ; DEX ; CPX */
      int c2 = steps(3);
      EXPECT(cpu.x == 0x1234 && c2 == 3 + 4 + 4, "LDX imm 3, INX 4, DEX 4");
      steps(1);
      EXPECT(cpu.cc & M6800_CC_Z, "CPX equal"); }
}

static void test_branches_stack(void) {
    int cy;
    { P(0x20, 0x02, 0x01, 0x01, 0x86, 0x09); /* BRA +2 */
      cy = steps(1);
      EXPECT(cpu.pc == 0x1004 && cy == 4, "BRA is 4 cycles and skips"); }
    { P(0x8e, 0x80, 0x00, 0xbd, 0x20, 0x00, 0x86, 0x01); /* JSR ext */
      mem[0x2000] = 0x39;
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x2000 && cy == 9, "JSR extended is 9 cycles");
      cy = steps(1);
      EXPECT(cpu.pc == 0x1006 && cy == 5, "RTS is 5 cycles"); }
    { P(0x8e, 0x80, 0x00, 0x86, 0xaa, 0x36, 0x4f, 0x32); /* PSHA ; CLRA ; PULA */
      steps(2);
      cy = steps(1);
      EXPECT(cy == 4 && mem[0x8000] == 0xaa, "PSHA is 4 cycles and stores at SP");
      steps(1);
      cy = steps(1);
      EXPECT(cpu.a == 0xaa && cy == 4, "PULA is 4 cycles"); }
    { P(0x86, 0x00, 0x27, 0x02, 0x01, 0x01, 0x86, 0x33); /* BEQ taken */
      steps(2);
      EXPECT(cpu.pc == 0x1006, "BEQ taken"); }
    { P(0x86, 0x01, 0x27, 0x02, 0x01, 0x01, 0x86, 0x33); /* BEQ not taken */
      steps(2);
      EXPECT(cpu.pc == 0x1004, "BEQ not taken"); }
    { P(0x86, 0xff, 0x81, 0x01, 0x22, 0x02, 0x01, 0x01, 0x86, 0x44); /* CMPA: $FF vs $01 unsigned higher */
      steps(3);
      EXPECT(cpu.pc == 0x1008, "BHI uses the unsigned compare"); }
    { P(0x86, 0xff, 0x81, 0x01, 0x2d, 0x02, 0x01, 0x01, 0x86, 0x44); /* BLT: -1 < 1 signed */
      steps(3);
      EXPECT(cpu.pc == 0x1008, "BLT uses the signed compare"); }
}

static void test_interrupts(void) {
    int cy;
    { P(0x8e, 0x80, 0x00, 0x0e, 0x01, 0x01); /* LDS ; CLI ; NOP */
      steps(2);
      cpu.irq = 1;
      cy = steps(1);
      EXPECT(cpu.pc == 0x3000 && cy == 12, "IRQ vectors through $FFF8 in 12 cycles");
      EXPECT(cpu.sp == 0x8000 - 7 && (cpu.cc & M6800_CC_I), "IRQ pushes 7 bytes and sets I");
      cpu.irq = 0;
      cy = steps(1);
      EXPECT(cpu.pc == 0x1004 && cy == 10, "RTI is 10 cycles and returns"); }
    { P(0x8e, 0x80, 0x00, 0x3f, 0x01); /* SWI */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x3300 && cy == 12, "SWI vectors through $FFFA in 12 cycles"); }
    { P(0x8e, 0x80, 0x00, 0x01);
      steps(1);
      cpu.nmi = 1;
      steps(1);
      EXPECT(cpu.pc == 0x3200, "NMI ignores the I mask"); }
    { P(0x8e, 0x80, 0x00, 0x0e, 0x3e, 0x01); /* CLI ; WAI */
      steps(3);
      EXPECT(cpu.wait, "WAI halts");
      steps(2);
      EXPECT(cpu.pc == 0x1005, "stays halted");
      cpu.irq = 1;
      steps(1);
      EXPECT(cpu.pc == 0x3000, "an interrupt ends WAI"); }
}

int main(void) {
    test_alu();
    test_memory();
    test_branches_stack();
    test_interrupts();
    printf("m6800: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

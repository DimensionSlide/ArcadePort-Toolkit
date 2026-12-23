/* MC6809 core: instruction, flag, addressing-mode, stack, interrupt and cycle
   checks on small hand-assembled programs. No ROMs involved. */
#include "arcadeport/m6809.h"

#include <stdio.h>
#include <string.h>

static int failures, checks;
static uint8_t mem[65536];
static m6809 cpu;

#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static uint8_t rd(void *ctx, uint16_t a) { (void)ctx; return mem[a]; }
static void wr(void *ctx, uint16_t a, uint8_t d) { (void)ctx; mem[a] = d; }

/* Loads the program at $1000 and resets the CPU (reset vector -> $1000). */
static void boot(const uint8_t *prog, size_t n) {
    m6809_bus bus;
    memset(mem, 0, sizeof mem);
    memcpy(mem + 0x1000, prog, n);
    mem[0xfffe] = 0x10; mem[0xffff] = 0x00;
    mem[0xfff8] = 0x30; mem[0xfff9] = 0x00; /* IRQ  -> $3000 */
    mem[0xfff6] = 0x31; mem[0xfff7] = 0x00; /* FIRQ -> $3100 */
    mem[0xfffc] = 0x32; mem[0xfffd] = 0x00; /* NMI  -> $3200 */
    mem[0xfffa] = 0x33; mem[0xfffb] = 0x00; /* SWI  -> $3300 */
    mem[0x3000] = 0x3b; mem[0x3100] = 0x3b; mem[0x3200] = 0x3b; mem[0x3300] = 0x3b; /* RTI */
    bus.ctx = NULL; bus.read = rd; bus.write = wr;
    m6809_init(&cpu, &bus);
    m6809_reset(&cpu);
}
static int steps(int n) { int t = 0; while (n-- > 0) t += m6809_step(&cpu); return t; }
#define P(...) static const uint8_t prog[] = {__VA_ARGS__}; boot(prog, sizeof prog)

static void test_reset(void) {
    P(0x12);
    EXPECT(cpu.pc == 0x1000, "reset loads PC from $FFFE");
    EXPECT((cpu.cc & (M6809_CC_I | M6809_CC_F)) == (M6809_CC_I | M6809_CC_F), "reset masks IRQ and FIRQ");
    EXPECT(cpu.dp == 0, "reset clears DP");
}

static void test_alu8(void) {
    int cy;
    { P(0x86, 0x80, 0x8b, 0x80); /* LDA #$80 ; ADDA #$80 */
      cy = steps(2);
      EXPECT(cpu.a == 0x00 && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_V) && (cpu.cc & M6809_CC_Z) && !(cpu.cc & M6809_CC_N), "ADDA $80+$80 flags");
      EXPECT(cy == 4, "LDA imm + ADDA imm = 4 cycles"); }
    { P(0x86, 0x7f, 0x8b, 0x01); /* $7F + 1 */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6809_CC_V) && (cpu.cc & M6809_CC_N) && (cpu.cc & M6809_CC_H) && !(cpu.cc & M6809_CC_C), "ADDA $7F+1 sets V N H"); }
    { P(0x86, 0x00, 0x80, 0x01); /* SUBA #1 from 0 */
      steps(2);
      EXPECT(cpu.a == 0xff && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_N) && !(cpu.cc & M6809_CC_V), "SUBA 0-1 borrows"); }
    { P(0x1a, 0x01, 0x86, 0x10, 0x89, 0x20); /* ORCC #1 ; LDA #$10 ; ADCA #$20 */
      steps(3);
      EXPECT(cpu.a == 0x31, "ADCA adds carry"); }
    { P(0x86, 0x05, 0x81, 0x05, 0x26, 0x02, 0x4c, 0x4c); /* CMPA ; BNE ; INCA INCA */
      steps(5);
      EXPECT(cpu.a == 0x07, "CMPA equal then BNE not taken"); }
    { P(0x86, 0x19, 0x8b, 0x28, 0x19); /* DAA after 19+28 */
      steps(3);
      EXPECT(cpu.a == 0x47, "DAA gives BCD 47"); }
    { P(0x86, 0x99, 0x8b, 0x01, 0x19);
      steps(3);
      EXPECT(cpu.a == 0x00 && (cpu.cc & M6809_CC_C), "DAA 99+1 = 100 sets carry"); }
    { P(0x86, 0x0c, 0xc6, 0x64, 0x3d); /* MUL 12*100 */
      cy = steps(3);
      EXPECT(m6809_d(&cpu) == 1200 && (cpu.cc & M6809_CC_C) == 1 && !(cpu.cc & M6809_CC_Z), "MUL 12*100 = 1200, C = bit 7 of B");
      EXPECT(cy == 2 + 2 + 11, "MUL takes 11 cycles"); }
    { P(0xc6, 0x80, 0x1d); /* SEX */
      steps(2);
      EXPECT(cpu.a == 0xff && (cpu.cc & M6809_CC_N), "SEX of $80"); }
    { P(0xc6, 0x7f, 0x1d);
      steps(2);
      EXPECT(cpu.a == 0x00 && !(cpu.cc & M6809_CC_Z) && !(cpu.cc & M6809_CC_N), "SEX of $7F (Z follows the whole D register)"); }
    { P(0x8e, 0x10, 0x00, 0xc6, 0xff, 0x3a); /* ABX uses B unsigned */
      cy = steps(3);
      EXPECT(cpu.x == 0x10ff, "ABX adds unsigned B");
      EXPECT(cy == 3 + 2 + 3, "ABX takes 3 cycles"); }
    { P(0x86, 0x40, 0x48); /* ASLA $40 */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6809_CC_V) && (cpu.cc & M6809_CC_N) && !(cpu.cc & M6809_CC_C), "ASLA $40"); }
    { P(0x86, 0x01, 0x44); /* LSRA */
      steps(2);
      EXPECT(cpu.a == 0 && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_Z), "LSRA 1"); }
    { P(0x86, 0x81, 0x47); /* ASRA */
      steps(2);
      EXPECT(cpu.a == 0xc0 && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_N), "ASRA keeps sign"); }
    { P(0x1a, 0x01, 0x86, 0x00, 0x46); /* ORCC #1 ; RORA with carry */
      steps(3);
      EXPECT(cpu.a == 0x80 && !(cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_N), "RORA rotates carry in"); }
    { P(0x86, 0x80, 0x40); /* NEGA $80 */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6809_CC_V) && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_N), "NEGA $80 overflows"); }
    { P(0x86, 0x0f, 0x43); /* COMA */
      steps(2);
      EXPECT(cpu.a == 0xf0 && (cpu.cc & M6809_CC_C) && !(cpu.cc & M6809_CC_V), "COMA sets C"); }
    { P(0x86, 0x7f, 0x4c, 0x86, 0x80, 0x4a); /* INCA overflow, DECA overflow */
      steps(2);
      EXPECT(cpu.a == 0x80 && (cpu.cc & M6809_CC_V), "INCA $7F overflows");
      steps(2);
      EXPECT(cpu.a == 0x7f && (cpu.cc & M6809_CC_V), "DECA $80 overflows"); }
    { P(0x86, 0x55, 0x4f); /* CLRA */
      steps(2);
      EXPECT(cpu.a == 0 && (cpu.cc & M6809_CC_Z) && !(cpu.cc & (M6809_CC_N | M6809_CC_V | M6809_CC_C)), "CLRA"); }
    { P(0x86, 0xf0, 0xc6, 0x3c, 0x34, 0x06, 0x35, 0x06); /* sanity: PSHS/PULS A,B */
      steps(2); cpu.s = 0x8000; steps(2);
      EXPECT(cpu.a == 0xf0 && cpu.b == 0x3c, "PSHS/PULS A,B round trip"); }
}

static void test_alu16(void) {
    { P(0xcc, 0x12, 0x34, 0xc3, 0x00, 0xff); /* LDD ; ADDD */
      int cy = steps(2);
      EXPECT(m6809_d(&cpu) == 0x1333, "ADDD #$00FF");
      EXPECT(cy == 3 + 4, "LDD imm 3, ADDD imm 4 cycles"); }
    { P(0xcc, 0x00, 0x01, 0x83, 0x00, 0x02); /* SUBD */
      steps(2);
      EXPECT(m6809_d(&cpu) == 0xffff && (cpu.cc & M6809_CC_C) && (cpu.cc & M6809_CC_N), "SUBD borrows"); }
    { P(0x8e, 0x12, 0x34, 0x8c, 0x12, 0x34); /* LDX ; CMPX equal */
      steps(2);
      EXPECT(cpu.x == 0x1234 && (cpu.cc & M6809_CC_Z), "CMPX equal sets Z"); }
    { P(0x10, 0x8e, 0xbe, 0xef, 0x10, 0xce, 0x80, 0x00, 0xce, 0xca, 0xfe); /* LDY ; LDS ; LDU */
      int cy = steps(3);
      EXPECT(cpu.y == 0xbeef && cpu.s == 0x8000 && cpu.u == 0xcafe, "LDY LDS LDU");
      EXPECT(cy == 4 + 4 + 3, "LDY imm 4, LDS imm 4, LDU imm 3 cycles"); }
    { P(0x8e, 0x20, 0x00, 0x30, 0x02); /* LEAX 2,X */
      steps(2);
      EXPECT(cpu.x == 0x2002 && !(cpu.cc & M6809_CC_Z), "LEAX 2,X"); }
    { P(0x8e, 0x00, 0x00, 0x30, 0x1f, 0x30, 0x01);
      steps(2);
      EXPECT(cpu.x == 0xffff, "LEAX -1,X wraps"); }
    { P(0x8e, 0x00, 0x01, 0x30, 0x1f); /* LEAX -1,X -> 0 sets Z */
      steps(2);
      EXPECT(cpu.x == 0 && (cpu.cc & M6809_CC_Z), "LEAX result zero sets Z"); }
}

static void test_addressing(void) {
    { P(0x8e, 0x20, 0x00, 0xa6, 0x80, 0xe6, 0x81, 0xa6, 0x82); /* LDA ,X+ ; LDB ,X++ ; LDA ,-X */
      mem[0x2000] = 0x11; mem[0x2001] = 0x22; mem[0x2002] = 0x23;
      steps(2);
      EXPECT(cpu.a == 0x11 && cpu.x == 0x2001, "LDA ,X+");
      steps(1);
      EXPECT(cpu.b == 0x22 && cpu.x == 0x2003, "LDB ,X++");
      steps(1);
      EXPECT(cpu.a == 0x23 && cpu.x == 0x2002, "LDA ,-X"); }
    { P(0x8e, 0x20, 0x00, 0xa6, 0x05, 0xa6, 0x1f, 0xa6, 0x88, 0x10, 0xa6, 0x89, 0x01, 0x00); /* 5-bit, -1, 8-bit, 16-bit */
      mem[0x2005] = 0x55; mem[0x1fff] = 0x66; mem[0x2010] = 0x77; mem[0x2100] = 0x88;
      steps(2); EXPECT(cpu.a == 0x55, "LDA 5,X");
      steps(1); EXPECT(cpu.a == 0x66, "LDA -1,X");
      steps(1); EXPECT(cpu.a == 0x77, "LDA $10,X");
      steps(1); EXPECT(cpu.a == 0x88, "LDA $0100,X"); }
    { P(0x8e, 0x20, 0x00, 0xc6, 0x04, 0xa6, 0x85, 0xcc, 0x00, 0x08, 0xa6, 0x8b); /* B,X  D,X */
      mem[0x2004] = 0x41; mem[0x2008] = 0x42;
      steps(3); EXPECT(cpu.a == 0x41, "LDA B,X");
      steps(2); EXPECT(cpu.a == 0x42, "LDA D,X"); }
    { P(0x8e, 0x20, 0x00, 0xa6, 0x94); /* LDA [,X] */
      mem[0x2000] = 0x30; mem[0x2001] = 0x00; mem[0x3000] = 0x99;
      steps(2);
      EXPECT(cpu.a == 0x99, "LDA [,X] indirect"); }
    { P(0xb6, 0x20, 0x00, 0x96, 0x40, 0x1f, 0x8b, 0x96, 0x05); /* LDA ext ; LDA direct ; TFR A,DP */
      mem[0x2000] = 0x12; mem[0x0040] = 0x13;
      steps(1); EXPECT(cpu.a == 0x12, "LDA extended");
      steps(1); EXPECT(cpu.a == 0x13, "LDA direct");
      mem[0x1305] = 0x44;
      steps(2); EXPECT(cpu.dp == 0x13 && cpu.a == 0x44, "TFR A,DP moves the direct page"); }
    { P(0xa6, 0x8c, 0x10); /* LDA 16,PCR (8 bit) */
      mem[0x1003 + 0x10] = 0xab;
      steps(1);
      EXPECT(cpu.a == 0xab, "LDA n,PC is relative to the next instruction"); }
    { P(0x8e, 0x20, 0x00, 0x86, 0x5a, 0xa7, 0x84, 0xb7, 0x21, 0x00); /* STA ,X ; STA ext */
      int cy;
      steps(2);
      cy = steps(2);
      EXPECT(mem[0x2000] == 0x5a && mem[0x2100] == 0x5a, "STA indexed and extended");
      EXPECT(cy == 4 + 5, "STA ,X is 4 and STA ext 5 cycles"); }
    { P(0x8e, 0x20, 0x00, 0x6c, 0x84, 0x6c, 0x84, 0x6a, 0x84, 0x7f, 0x20, 0x00); /* INC,INC,DEC mem ; CLR ext */
      mem[0x2000] = 0x7e;
      steps(5);
      EXPECT(mem[0x2000] == 0, "INC/DEC memory and CLR extended"); }
}

static void test_branches_stack(void) {
    int cy;
    { P(0x8e, 0x80, 0x00, 0x1f, 0x14, 0x20, 0x02, 0x12, 0x12, 0x86, 0x01); /* TFR X,S ; BRA +2 skipping 2 NOPs ; LDA #1 */
      cy = steps(3);
      EXPECT(cpu.pc == 0x1009 && cy == 3 + 6 + 3, "BRA skips and takes 3 cycles");
      steps(1);
      EXPECT(cpu.a == 1, "LDA after BRA"); }
    { P(0x10, 0x26, 0x00, 0x01, 0x12, 0x86, 0x77); /* LBNE not taken (Z clear => taken!) */
      cy = steps(1);
      EXPECT(cpu.pc == 0x1005 && cy == 6, "LBNE taken is 6 cycles"); }
    { P(0x86, 0x00, 0x10, 0x27, 0x00, 0x01, 0x12, 0x86, 0x02); /* TSTA-less: LDA #0 sets Z -> LBEQ taken */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x1007 && cy == 6, "LBEQ taken after LDA #0"); }
    { P(0x86, 0x01, 0x10, 0x27, 0x00, 0x01, 0x12, 0x86, 0x02); /* not taken: 5 cycles */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x1006 && cy == 5, "LBEQ not taken is 5 cycles"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x8d, 0x04, 0x86, 0x11, 0x20, 0xfe, 0xc6, 0x22, 0x39); /* LDS ; BSR sub ; ... sub: LDB #$22 ; RTS */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x100a && cy == 7, "BSR is 7 cycles");
      EXPECT(mem[0x7ffe] == 0x10 && mem[0x7fff] == 0x06, "BSR pushes the return address");
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x1006 && cy == 5, "RTS is 5 cycles");
      steps(1);
      EXPECT(cpu.a == 0x11 && cpu.b == 0x22, "subroutine ran and returned"); }
    { P(0x10, 0xce, 0x80, 0x00, 0xbd, 0x20, 0x00); /* JSR ext */
      mem[0x2000] = 0x39;
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x2000 && cy == 8, "JSR extended is 8 cycles"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x86, 0xaa, 0xc6, 0xbb, 0x8e, 0x12, 0x34, 0x34, 0x16, 0x4f, 0x5f, 0x8e, 0x00, 0x00, 0x35, 0x16); /* PSHS A,B,X  ... PULS */
      steps(5); /* LDS LDA LDB LDX PSHS */
      EXPECT(cpu.s == 0x8000 - 4, "PSHS A,B,X pushes 4 bytes");
      EXPECT(mem[0x7fff] == 0x34 && mem[0x7ffe] == 0x12 && mem[0x7ffd] == 0xbb && mem[0x7ffc] == 0xaa, "PSHS order: X low first, then high, B, A");
      steps(3);
      cy = steps(1);
      EXPECT(cy == 5 + 4 && cpu.a == 0xaa && cpu.b == 0xbb && cpu.x == 0x1234 && cpu.s == 0x8000, "PULS A,B,X restores and costs 5 + 4 cycles"); }
    { P(0x8e, 0x11, 0x11, 0x10, 0x8e, 0x22, 0x22, 0x1e, 0x12); /* EXG X,Y */
      steps(2);
      cy = steps(1);
      EXPECT(cpu.x == 0x2222 && cpu.y == 0x1111 && cy == 8, "EXG X,Y swaps, 8 cycles"); }
    { P(0x86, 0x42, 0x1f, 0x89); /* TFR A,B */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.b == 0x42 && cy == 6, "TFR A,B, 6 cycles"); }
    { P(0x12, 0x12);
      cy = steps(2);
      EXPECT(cy == 4, "NOP is 2 cycles"); }
}

static void test_interrupts(void) {
    int cy;
    { P(0x10, 0xce, 0x80, 0x00, 0x1c, 0xef, 0x12, 0x12); /* LDS ; ANDCC #$EF (enable IRQ) ; NOP */
      steps(2);
      cpu.irq = 1;
      cy = steps(1);
      EXPECT(cpu.pc == 0x3000, "IRQ vectors through $FFF8");
      EXPECT(cy == 19, "IRQ entry is 19 cycles");
      EXPECT(cpu.s == 0x8000 - 12 && (mem[cpu.s] & M6809_CC_E), "IRQ pushes 12 bytes with E set");
      EXPECT(cpu.cc & M6809_CC_I, "IRQ sets I");
      cpu.irq = 0;
      cy = steps(1);
      EXPECT(cy == 15 && cpu.pc == 0x1006 && cpu.s == 0x8000, "RTI after IRQ is 15 cycles and returns to the next instruction"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x1c, 0xaf, 0x12, 0x12); /* ANDCC #$AF clears I and F */
      steps(2);
      cpu.firq = 1;
      cy = steps(1);
      EXPECT(cpu.pc == 0x3100 && cy == 10, "FIRQ vectors through $FFF6 in 10 cycles");
      EXPECT(cpu.s == 0x8000 - 3 && !(mem[cpu.s] & M6809_CC_E), "FIRQ pushes only CC and PC (E clear)");
      EXPECT((cpu.cc & (M6809_CC_I | M6809_CC_F)) == (M6809_CC_I | M6809_CC_F), "FIRQ masks IRQ and FIRQ");
      cpu.firq = 0;
      cy = steps(1);
      EXPECT(cy == 6 && cpu.pc == 0x1006, "RTI after FIRQ is 6 cycles"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x12, 0x12); /* NMI ignores the I mask once S is loaded */
      steps(1);
      cpu.nmi = 1;
      cy = steps(1);
      EXPECT(cpu.pc == 0x3200 && cy == 19, "NMI vectors through $FFFC in 19 cycles"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x3f, 0x86, 0x55); /* SWI */
      steps(1);
      cy = steps(1);
      EXPECT(cpu.pc == 0x3300 && cy == 19, "SWI vectors through $FFFA in 19 cycles");
      EXPECT((cpu.cc & (M6809_CC_I | M6809_CC_F)) == (M6809_CC_I | M6809_CC_F), "SWI masks IRQ and FIRQ");
      steps(1);
      EXPECT(cpu.pc == 0x1005, "RTI returns after SWI"); }
    { P(0x10, 0xce, 0x80, 0x00, 0x1c, 0xef, 0x13, 0x86, 0x66); /* SYNC waits for an interrupt line */
      steps(3);
      EXPECT(cpu.wait == 1, "SYNC halts the CPU");
      steps(3);
      EXPECT(cpu.pc == 0x1007, "still waiting");
      cpu.irq = 1; steps(1);
      EXPECT(cpu.wait != 1 && cpu.pc == 0x3000, "an interrupt releases SYNC and is taken"); }
}

static void test_fetch_loop(void) {
    /* A small counting loop: DECA / BNE ten times. */
    {
        static const uint8_t prog2[] = {
            0x86, 0x00,             /* LDA #0         */
            0xc6, 0x0a,             /* LDB #10        */
            0x1f, 0x98,             /* TFR B,A        (A=10) */
            0x4a,                   /* loop: DECA     */
            0x26, 0xfd,             /* BNE loop       */
            0x12
        };
        int n = 0;
        boot(prog2, sizeof prog2);
        while (cpu.pc != 0x1009 && n < 100) { m6809_step(&cpu); n++; }
        EXPECT(cpu.a == 0 && n == 3 + 20, "DECA/BNE loop runs 10 times");
    }
}

int main(void) {
    test_reset();
    test_alu8();
    test_alu16();
    test_addressing();
    test_branches_stack();
    test_interrupts();
    test_fetch_loop();
    printf("m6809: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

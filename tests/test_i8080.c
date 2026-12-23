/* Original 8080 interpreter: flags, cycle counts, stack, DAA, rotates, I/O and interrupts (no ROM data). */
#include "arcadeport/i8080.h"

#include <stdio.h>
#include <string.h>

static int failures;
static void expect(int ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); failures++; }
}

static uint8_t mem[65536];
static uint8_t last_out_port, last_out_val;
static uint8_t rd(void *c, uint16_t a) { (void)c; return mem[a]; }
static void wr(void *c, uint16_t a, uint8_t v) { (void)c; mem[a] = v; }
static uint8_t in(void *c, uint8_t p) { (void)c; return (uint8_t)(p ^ 0x5a); }
static void out(void *c, uint8_t p, uint8_t v) { (void)c; last_out_port = p; last_out_val = v; }

static void setup(i8080_t *c, const uint8_t *prog, size_t n) {
    memset(mem, 0, sizeof mem);
    memcpy(mem, prog, n);
    memset(c, 0, sizeof *c);
    c->read = rd; c->write = wr; c->in = in; c->out = out;
    i8080_reset(c);
    c->sp = 0xf000;
}

int main(void) {
    i8080_t c;
    {   /* MVI A,0x0f ; ADI 1 : AC set, result 0x10, odd parity */
        static const uint8_t p[] = {0x3e, 0x0f, 0xc6, 0x01};
        setup(&c, p, sizeof p);
        expect(i8080_step(&c) == 7, "MVI 7 states");
        expect(i8080_step(&c) == 7, "ADI 7 states");
        expect(c.a == 0x10 && (c.f & 0x10) && !(c.f & 0x04) && !(c.f & 0x01) && (c.f & 0x02), "ADI flags: AC set, P clear");
    }
    {   /* SUI: borrow */
        static const uint8_t p[] = {0x3e, 0x01, 0xd6, 0x02};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c);
        expect(c.a == 0xff && (c.f & 0x01) && (c.f & 0x80) && (c.f & 0x04), "SUI borrow, sign, even parity");
    }
    {   /* ANI: CY cleared, AC = bit 3 of (a|v) */
        static const uint8_t p[] = {0x37, 0x3e, 0x08, 0xe6, 0x00};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c); i8080_step(&c);
        expect(c.a == 0 && (c.f & 0x40) && (c.f & 0x10) && !(c.f & 0x01), "ANI clears carry, AC from the OR of bit 3, Z");
    }
    {   /* INR/DCR keep carry; INR M = 10 states */
        static const uint8_t p[] = {0x37, 0x06, 0xff, 0x04, 0x05, 0x21, 0x00, 0x20, 0x34};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c); i8080_step(&c);
        expect(c.b == 0 && (c.f & 0x40) && (c.f & 0x10) && (c.f & 0x01), "INR B 0xff -> 0: Z, AC, carry kept");
        i8080_step(&c);
        expect(c.b == 0xff && !(c.f & 0x10) && (c.f & 0x01), "DCR B 0 -> 0xff: AC clear, carry kept");
        i8080_step(&c);
        expect(i8080_step(&c) == 10 && mem[0x2000] == 1, "INR M 10 states");
    }
    {   /* DAA: 0x19 + 0x28 = 0x41 -> 0x47 */
        static const uint8_t p[] = {0x3e, 0x19, 0xc6, 0x28, 0x27};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c); i8080_step(&c);
        expect(c.a == 0x47, "DAA 19+28 = 47");
    }
    {   /* DAA with carry: 0x99 + 1 -> 0x00, CY */
        static const uint8_t p[] = {0x3e, 0x99, 0xc6, 0x01, 0x27};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c); i8080_step(&c);
        expect(c.a == 0x00 && (c.f & 0x01) && (c.f & 0x40), "DAA 99+1 = 100 (CY, Z)");
    }
    {   /* CALL / PUSH PSW / POP PSW / RET and their state counts */
        static const uint8_t p[] = {0xcd, 0x10, 0x00, 0x00};
        setup(&c, p, sizeof p);
        mem[0x10] = 0xf5; mem[0x11] = 0xf1; mem[0x12] = 0xc9;
        expect(i8080_step(&c) == 17 && c.pc == 0x10 && c.sp == 0xeffe, "CALL 17 states");
        expect(i8080_step(&c) == 11, "PUSH PSW 11 states");
        expect(i8080_step(&c) == 10, "POP PSW 10 states");
        expect(i8080_step(&c) == 10 && c.pc == 3, "RET 10 states");
    }
    {   /* conditional return: taken 11, not taken 5 */
        static const uint8_t p[] = {0xaf, 0xc8, 0xc0};
        setup(&c, p, sizeof p);
        c.sp = 0xeffe; mem[0xeffe] = 0x34; mem[0xefff] = 0x12;
        i8080_step(&c);
        expect(i8080_step(&c) == 11 && c.pc == 0x1234, "RZ taken (A xor A sets Z): 11 states");
        setup(&c, p, sizeof p);
        c.pc = 2; c.f = 0x42; /* Z set: RNZ not taken */
        expect(i8080_step(&c) == 5 && c.pc == 3, "RNZ not taken: 5 states");
    }
    {   /* rotates */
        static const uint8_t p[] = {0x3e, 0x81, 0x07, 0x0f, 0x17, 0x1f};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c);
        expect(c.a == 0x03 && (c.f & 1), "RLC 0x81 -> 0x03 CY");
        i8080_step(&c);
        expect(c.a == 0x81 && (c.f & 1), "RRC 0x03 -> 0x81 CY");
        i8080_step(&c);
        expect(c.a == 0x03 && (c.f & 1), "RAL 0x81 with CY -> 0x03 CY");
        i8080_step(&c);
        expect(c.a == 0x81 && (c.f & 1), "RAR 0x03 with CY -> 0x81 CY");
    }
    {   /* I/O, DAD, XCHG */
        static const uint8_t p[] = {0xdb, 0x03, 0xd3, 0x07, 0x21, 0xff, 0xff, 0x11, 0x01, 0x00, 0x19, 0xeb};
        setup(&c, p, sizeof p);
        expect(i8080_step(&c) == 10 && c.a == (0x03 ^ 0x5a), "IN");
        expect(i8080_step(&c) == 10 && last_out_port == 7 && last_out_val == c.a, "OUT");
        i8080_step(&c); i8080_step(&c);
        expect(i8080_step(&c) == 10 && c.h == 0 && c.l == 0 && (c.f & 1), "DAD wraps with carry");
        i8080_step(&c);
        expect(c.d == 0 && c.e == 0 && c.h == 0 && c.l == 1, "XCHG");
    }
    {   /* EI is delayed by one instruction; RST 8 interrupt pushes PC */
        static const uint8_t p[] = {0xfb, 0x00, 0x00};
        setup(&c, p, sizeof p);
        i8080_step(&c);
        expect(!c.inte && c.ei_delay, "EI delayed");
        i8080_step(&c);
        expect(c.inte, "inte set after the next instruction");
        expect(i8080_interrupt(&c, 0xcf) == 11 && c.pc == 8 && c.sp == 0xeffe && mem[0xeffe] == 2 && !c.inte, "RST 8 interrupt");
        expect(i8080_interrupt(&c, 0xcf) == 0, "no interrupt while disabled");
    }
    {   /* HLT idles until an interrupt */
        static const uint8_t p[] = {0xfb, 0x76};
        setup(&c, p, sizeof p);
        i8080_step(&c); i8080_step(&c);
        expect(c.halted && i8080_step(&c) == 4, "HLT idles");
        expect(i8080_interrupt(&c, 0xd7) == 11 && !c.halted && c.pc == 0x10, "interrupt wakes HLT");
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("i8080: ok");
    return 0;
}

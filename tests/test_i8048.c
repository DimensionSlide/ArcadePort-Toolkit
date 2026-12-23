/* Intel MCS-48 interpreter: small hand-assembled programs, no ROM data. */
#include "arcadeport/i8048.h"

#include <stdio.h>
#include <string.h>

static int failures;
static void expect(int ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); failures++; }
}

static i8048_t run(const uint8_t *code, size_t n, int steps) {
    static uint8_t rom[4096];
    i8048_t c;
    int i;
    memset(rom, 0, sizeof rom);
    memcpy(rom, code, n);
    memset(&c, 0, sizeof c);
    c.rom = rom;
    i8048_reset(&c);
    for (i = 0; i < steps; i++) i8048_step(&c);
    return c;
}

int main(void) {
    {   /* MOV A,#0x7F ; ADD A,#1 -> 0x80, no carry; ADD A,#0x80 -> 0x00 carry */
        static const uint8_t p[] = {0x23, 0x7F, 0x03, 0x01, 0x03, 0x80};
        i8048_t c = run(p, sizeof p, 2);
        expect(c.a == 0x80 && !c.cy, "add no carry");
        c = run(p, sizeof p, 3);
        expect(c.a == 0x00 && c.cy, "add carry out");
    }
    {   /* CLR A must not touch carry: CPL C ; CLR A */
        static const uint8_t p[] = {0xA7, 0x27};
        i8048_t c = run(p, sizeof p, 2);
        expect(c.cy == 1 && c.a == 0, "CLR A keeps carry");
    }
    {   /* MOV R0,#0x20 ; MOV @R0,#0x55 ; MOV A,@R0 ; INC A ; DJNZ loop */
        static const uint8_t p[] = {0xB8, 0x20, 0xB0, 0x55, 0xF0, 0x17};
        i8048_t c = run(p, sizeof p, 4);
        expect(c.ram[0x20 & 0x3F] == 0x55 && c.a == 0x56, "indirect RAM");
    }
    {   /* MOV R2,#3 ; loop: INC A ; DJNZ R2,loop  -> A=3 after 1+3*2 steps */
        static const uint8_t p[] = {0xBA, 0x03, 0x17, 0xEA, 0x02};
        i8048_t c = run(p, sizeof p, 1 + 6);
        expect(c.a == 3 && c.ram[2] == 0, "DJNZ loop");
    }
    {   /* CALL 0x010 ; ... ; 0x010: MOV A,#9 ; RET */
        static uint8_t p[32];
        i8048_t c;
        memset(p, 0, sizeof p);
        p[0] = 0x14; p[1] = 0x10; p[2] = 0x23; p[3] = 0x01;
        p[0x10] = 0x23; p[0x11] = 9; p[0x12] = 0x83;
        c = run(p, sizeof p, 3);
        expect(c.a == 9 && c.pc == 2, "CALL/RET");
    }
    {   /* SWAP A ; RL A ; DA A */
        static const uint8_t p[] = {0x23, 0x12, 0x47, 0xE7};
        i8048_t c = run(p, sizeof p, 3);
        expect(c.a == 0x42, "SWAP + RL");
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("i8048: ok");
    return 0;
}

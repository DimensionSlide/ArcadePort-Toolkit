/* MOS 6502 interpreter (Phase 13). See include/arcadeport/m6502.h. */
#include "arcadeport/m6502.h"

#include <string.h>

#define RD(a) (c->bus.read(c->bus.ctx, (uint16_t)(a)))
#define WR(a, v) (c->bus.write(c->bus.ctx, (uint16_t)(a), (uint8_t)(v)))

void m6502_init(m6502 *c, const m6502_bus *bus) {
    memset(c, 0, sizeof *c);
    c->bus = *bus;
    c->p = M6502_U | M6502_I;
    c->s = 0xfd;
}

void m6502_reset(m6502 *c) {
    c->p |= M6502_I | M6502_U;
    c->s = 0xfd;
    c->pc = (uint16_t)(RD(0xfffc) | (RD(0xfffd) << 8));
    c->nmi_prev = c->nmi;
    c->cycles += 7;
}

static inline void setnz(m6502 *c, uint8_t v) {
    c->p = (uint8_t)((c->p & ~(M6502_N | M6502_Z)) | (v & 0x80) | (v == 0 ? M6502_Z : 0));
}
static inline void push(m6502 *c, uint8_t v) { WR(0x100 + c->s, v); c->s--; }
static inline uint8_t pull(m6502 *c) { c->s++; return RD(0x100 + c->s); }
static inline uint8_t fetch(m6502 *c) { return RD(c->pc++); }
static inline uint16_t fetch16(m6502 *c) { uint16_t l = fetch(c); return (uint16_t)(l | (fetch(c) << 8)); }

static int interrupt(m6502 *c, uint16_t vec, int brk) {
    push(c, (uint8_t)(c->pc >> 8));
    push(c, (uint8_t)c->pc);
    push(c, (uint8_t)((c->p | M6502_U) & ~M6502_B) | (brk ? M6502_B : 0));
    c->p |= M6502_I;
    c->pc = (uint16_t)(RD(vec) | (RD(vec + 1) << 8));
    return 7;
}

static void adc(m6502 *c, uint8_t m) {
    unsigned a = c->a, carry = c->p & 1, r;
    if (c->p & M6502_D) {
        unsigned lo = (a & 0x0f) + (m & 0x0f) + carry;
        unsigned hi;
        if (lo > 9) lo += 6;
        hi = (a >> 4) + (m >> 4) + (lo > 0x0f);
        /* NMOS: Z from the binary sum, N and V from the intermediate result */
        r = a + m + carry;
        c->p = (uint8_t)((c->p & ~(M6502_N | M6502_V | M6502_Z | M6502_C)) | ((r & 0xff) == 0 ? M6502_Z : 0));
        c->p |= (uint8_t)((hi << 4) & 0x80);
        if (~(a ^ m) & (a ^ (hi << 4)) & 0x80) c->p |= M6502_V;
        if (hi > 9) hi += 6;
        if (hi > 0x0f) c->p |= M6502_C;
        c->a = (uint8_t)((hi << 4) | (lo & 0x0f));
    } else {
        r = a + m + carry;
        c->p = (uint8_t)(c->p & ~(M6502_C | M6502_V));
        if (r > 0xff) c->p |= M6502_C;
        if (~(a ^ m) & (a ^ r) & 0x80) c->p |= M6502_V;
        c->a = (uint8_t)r;
        setnz(c, c->a);
    }
}

static void sbc(m6502 *c, uint8_t m) {
    unsigned a = c->a, carry = c->p & 1, r = a - m - (1 - carry);
    uint8_t bin;
    c->p = (uint8_t)(c->p & ~(M6502_C | M6502_V));
    if (!(r & 0x100)) c->p |= M6502_C;
    if ((a ^ m) & (a ^ r) & 0x80) c->p |= M6502_V;
    bin = (uint8_t)r;
    if (c->p & M6502_D) {
        int lo = (int)(a & 0x0f) - (int)(m & 0x0f) - (int)(1 - carry);
        int hi = (int)(a >> 4) - (int)(m >> 4);
        if (lo < 0) { lo -= 6; hi--; }
        if (hi < 0) hi -= 6;
        c->a = (uint8_t)(((hi << 4) | (lo & 0x0f)) & 0xff);
        /* NMOS decimal SBC sets N and Z from the binary result */
        setnz(c, bin);
    } else {
        c->a = bin;
        setnz(c, bin);
    }
}

static void cmp(m6502 *c, uint8_t r, uint8_t m) {
    unsigned t = (unsigned)r - m;
    c->p = (uint8_t)((c->p & ~M6502_C) | (r >= m ? M6502_C : 0));
    setnz(c, (uint8_t)t);
}

static uint8_t rmw_op(m6502 *c, int op, uint8_t v) {
    uint8_t cin = c->p & 1;
    switch (op) {
    case 0: c->p = (uint8_t)((c->p & ~1) | (v >> 7)); v = (uint8_t)(v << 1); break;                /* ASL */
    case 1: c->p = (uint8_t)((c->p & ~1) | (v >> 7)); v = (uint8_t)((v << 1) | cin); break;        /* ROL */
    case 2: c->p = (uint8_t)((c->p & ~1) | (v & 1)); v >>= 1; break;                               /* LSR */
    case 3: c->p = (uint8_t)((c->p & ~1) | (v & 1)); v = (uint8_t)((v >> 1) | (cin << 7)); break;  /* ROR */
    case 6: v--; break;                                                                            /* DEC */
    default: v++; break;                                                                           /* INC */
    }
    setnz(c, v);
    return v;
}

static int branch(m6502 *c, int cond) {
    int8_t off = (int8_t)fetch(c);
    if (!cond) return 2;
    {
        uint16_t old = c->pc;
        c->pc = (uint16_t)(c->pc + off);
        return ((old ^ c->pc) & 0xff00) ? 4 : 3;
    }
}

/* Effective address for the addressing modes of the aaabbbcc groups.
   kind: 0 = read, 1 = write, 2 = read-modify-write. Returns the address,
   adds the cycles of the access (without the opcode / operand fetch base). */
enum { M_IMM = 0, M_ZP, M_ZPX, M_ZPY, M_ABS, M_ABSX, M_ABSY, M_INDX, M_INDY };

static uint16_t ea(m6502 *c, int mode, int kind, int *cyc) {
    uint16_t a, b;
    switch (mode) {
    case M_IMM: *cyc = 2; return c->pc++;
    case M_ZP: *cyc = kind == 2 ? 5 : 3; return fetch(c);
    case M_ZPX: *cyc = kind == 2 ? 6 : 4; return (uint8_t)(fetch(c) + c->x);
    case M_ZPY: *cyc = 4; return (uint8_t)(fetch(c) + c->y);
    case M_ABS: *cyc = kind == 2 ? 6 : 4; return fetch16(c);
    case M_ABSX:
        b = fetch16(c); a = (uint16_t)(b + c->x);
        *cyc = kind == 2 ? 7 : (kind == 1 ? 5 : 4 + (((a ^ b) & 0xff00) != 0));
        return a;
    case M_ABSY:
        b = fetch16(c); a = (uint16_t)(b + c->y);
        *cyc = kind == 1 ? 5 : 4 + (kind == 0 && ((a ^ b) & 0xff00) != 0);
        return a;
    case M_INDX: {
        uint8_t z = (uint8_t)(fetch(c) + c->x);
        *cyc = 6;
        return (uint16_t)(RD(z) | (RD((uint8_t)(z + 1)) << 8));
    }
    default: {
        uint8_t z = fetch(c);
        b = (uint16_t)(RD(z) | (RD((uint8_t)(z + 1)) << 8));
        a = (uint16_t)(b + c->y);
        *cyc = kind == 1 ? 6 : 5 + (((a ^ b) & 0xff00) != 0);
        return a;
    }
    }
}

int m6502_step(m6502 *c) {
    int n = 0, cyc = 0;
    uint8_t op, v;
    uint16_t a;
    int aaa, bbb, cc;
    if (c->nmi && !c->nmi_prev) {
        c->nmi_prev = c->nmi;
        n = interrupt(c, 0xfffa, 0);
        c->cycles += (uint64_t)n;
        return n;
    }
    c->nmi_prev = c->nmi;
    if (c->irq && !(c->p & M6502_I)) {
        n = interrupt(c, 0xfffe, 0);
        c->cycles += (uint64_t)n;
        return n;
    }
    op = fetch(c);
    aaa = op >> 5; bbb = (op >> 2) & 7; cc = op & 3;
    if (cc == 1) {
        static const uint8_t md[8] = {M_INDX, M_ZP, M_IMM, M_ABS, M_INDY, M_ZPX, M_ABSY, M_ABSX};
        int mode = md[bbb];
        if (aaa == 4) {                         /* STA */
            if (bbb == 2) { c->illegal++; n = 2; goto done; }  /* $89 NOP #imm */
            a = ea(c, mode, 1, &cyc); WR(a, c->a); n = cyc; goto done;
        }
        a = ea(c, mode, 0, &cyc); v = RD(a); n = cyc;
        switch (aaa) {
        case 0: c->a |= v; setnz(c, c->a); break;
        case 1: c->a &= v; setnz(c, c->a); break;
        case 2: c->a ^= v; setnz(c, c->a); break;
        case 3: adc(c, v); break;
        case 5: c->a = v; setnz(c, c->a); break;
        case 6: cmp(c, c->a, v); break;
        default: sbc(c, v); break;
        }
        goto done;
    }
    if (cc == 2) {
        if (bbb == 4 || bbb == 6) {
            if (op == 0x9a) { c->s = c->x; n = 2; goto done; }
            if (op == 0xba) { c->x = c->s; setnz(c, c->x); n = 2; goto done; }
            c->illegal++; n = 2; goto done;
        }
        if (bbb == 2) {                          /* accumulator / implied */
            switch (aaa) {
            case 0: case 1: case 2: case 3: c->a = rmw_op(c, aaa, c->a); break;
            case 4: c->a = c->x; setnz(c, c->a); break;
            case 5: c->x = c->a; setnz(c, c->x); break;
            case 6: c->x--; setnz(c, c->x); break;
            default: break;                       /* NOP */
            }
            n = 2; goto done;
        }
        if (aaa == 4 || aaa == 5) {              /* STX / LDX */
            int mode;
            if (bbb == 0) { if (aaa == 4) { c->illegal++; n = 2; goto done; } mode = M_IMM; }
            else if (bbb == 1) mode = M_ZP;
            else if (bbb == 3) mode = M_ABS;
            else if (bbb == 5) mode = M_ZPY;
            else mode = M_ABSY;
            if (aaa == 4) { a = ea(c, mode, 1, &cyc); WR(a, c->x); n = cyc; }
            else { a = ea(c, mode, 0, &cyc); c->x = RD(a); setnz(c, c->x); n = cyc; }
            goto done;
        }
        if (bbb == 0) { c->illegal++; n = 2; goto done; }
        {
            int mode = bbb == 1 ? M_ZP : bbb == 3 ? M_ABS : bbb == 5 ? M_ZPX : M_ABSX;
            a = ea(c, mode, 2, &cyc);
            v = RD(a);
            WR(a, v);                              /* dummy write of the old value */
            v = rmw_op(c, aaa, v);
            WR(a, v);
            n = cyc;
        }
        goto done;
    }
    if (cc == 0) {
        if (bbb == 4) {                          /* branches */
            switch (aaa) {
            case 0: n = branch(c, !(c->p & M6502_N)); break;
            case 1: n = branch(c, (c->p & M6502_N) != 0); break;
            case 2: n = branch(c, !(c->p & M6502_V)); break;
            case 3: n = branch(c, (c->p & M6502_V) != 0); break;
            case 4: n = branch(c, !(c->p & M6502_C)); break;
            case 5: n = branch(c, (c->p & M6502_C) != 0); break;
            case 6: n = branch(c, !(c->p & M6502_Z)); break;
            default: n = branch(c, (c->p & M6502_Z) != 0); break;
            }
            goto done;
        }
        if (bbb == 2) {
            switch (aaa) {
            case 0: push(c, (uint8_t)(c->p | M6502_B | M6502_U)); n = 3; break;            /* PHP */
            case 1: c->p = (uint8_t)((pull(c) & ~M6502_B) | M6502_U); n = 4; break;        /* PLP */
            case 2: push(c, c->a); n = 3; break;                                          /* PHA */
            case 3: c->a = pull(c); setnz(c, c->a); n = 4; break;                         /* PLA */
            case 4: c->y--; setnz(c, c->y); n = 2; break;                                 /* DEY */
            case 5: c->y = c->a; setnz(c, c->y); n = 2; break;                            /* TAY */
            case 6: c->y++; setnz(c, c->y); n = 2; break;                                 /* INY */
            default: c->x++; setnz(c, c->x); n = 2; break;                                /* INX */
            }
            goto done;
        }
        if (bbb == 6) {
            switch (aaa) {
            case 0: c->p &= (uint8_t)~M6502_C; break;
            case 1: c->p |= M6502_C; break;
            case 2: c->p &= (uint8_t)~M6502_I; break;
            case 3: c->p |= M6502_I; break;
            case 4: c->a = c->y; setnz(c, c->a); break;
            case 5: c->p &= (uint8_t)~M6502_V; break;
            case 6: c->p &= (uint8_t)~M6502_D; break;
            default: c->p |= M6502_D; break;
            }
            n = 2; goto done;
        }
        if (bbb == 0 && aaa < 4) {
            switch (aaa) {
            case 0: fetch(c); n = interrupt(c, 0xfffe, 1); goto done;                      /* BRK */
            case 1: a = fetch16(c); c->pc--; push(c, (uint8_t)(c->pc >> 8)); push(c, (uint8_t)c->pc);
                    c->pc = a; n = 6; goto done;                                            /* JSR */
            case 2: c->p = (uint8_t)((pull(c) & ~M6502_B) | M6502_U);
                    a = pull(c); c->pc = (uint16_t)(a | (pull(c) << 8)); n = 6; goto done;  /* RTI */
            default: a = pull(c); c->pc = (uint16_t)((a | (pull(c) << 8)) + 1); n = 6; goto done; /* RTS */
            }
        }
        if (bbb == 3 && (aaa == 2 || aaa == 3)) {
            a = fetch16(c);
            if (aaa == 2) { c->pc = a; n = 3; }
            else {
                uint16_t hi = (uint16_t)((a & 0xff00) | ((a + 1) & 0x00ff));        /* page wrap bug */
                c->pc = (uint16_t)(RD(a) | (RD(hi) << 8)); n = 5;
            }
            goto done;
        }
        {
            int mode;
            switch (bbb) {
            case 0: mode = M_IMM; break;
            case 1: mode = M_ZP; break;
            case 3: mode = M_ABS; break;
            case 5: mode = M_ZPX; break;
            default: mode = M_ABSX; break;
            }
            if (aaa == 1) {                       /* BIT */
                if (bbb != 1 && bbb != 3) { c->illegal++; n = 2; goto done; }
                a = ea(c, mode, 0, &cyc); v = RD(a); n = cyc;
                c->p = (uint8_t)((c->p & ~(M6502_N | M6502_V | M6502_Z)) | (v & 0xc0) | ((c->a & v) == 0 ? M6502_Z : 0));
            } else if (aaa == 4) {                /* STY */
                if (bbb == 0 || bbb == 7) { c->illegal++; n = 2; goto done; }
                a = ea(c, mode, 1, &cyc); WR(a, c->y); n = cyc;
            } else if (aaa == 5) {                /* LDY */
                a = ea(c, mode, 0, &cyc); c->y = RD(a); setnz(c, c->y); n = cyc;
            } else if (aaa == 6 || aaa == 7) {    /* CPY / CPX */
                if (bbb == 5 || bbb == 7) { c->illegal++; n = 2; goto done; }
                a = ea(c, mode, 0, &cyc); v = RD(a); n = cyc;
                cmp(c, aaa == 6 ? c->y : c->x, v);
            } else {                              /* NOP variants */
                a = ea(c, mode, 0, &cyc); (void)RD(a); n = cyc; c->illegal++;
            }
        }
    }
done:
    c->cycles += (uint64_t)n;
    return n;
}

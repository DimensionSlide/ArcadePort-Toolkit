/* Original Intel 8080 interpreter (Phase 15). Written from the public instruction set description;
   no code taken from another emulator. */
#include "arcadeport/i8080.h"

#include <string.h>

enum { FS = 0x80, FZ = 0x40, FA = 0x10, FP = 0x04, FC = 0x01 };

static uint8_t parity_even(uint8_t v) {
    v ^= v >> 4; v ^= v >> 2; v ^= v >> 1;
    return (uint8_t)(~v & 1);
}

void i8080_reset(i8080_t *c) {
    c->a = c->b = c->c = c->d = c->e = c->h = c->l = 0;
    c->f = 0x02; c->sp = 0; c->pc = 0;
    c->inte = c->ei_delay = c->halted = 0;
}

static uint8_t rd(i8080_t *c, uint16_t a) { return c->read(c->ctx, a); }
static void wr(i8080_t *c, uint16_t a, uint8_t v) { c->write(c->ctx, a, v); }
static uint8_t fetch(i8080_t *c) { return rd(c, c->pc++); }
static uint16_t fetch16(i8080_t *c) { uint16_t l = fetch(c); return (uint16_t)(l | (fetch(c) << 8)); }
static void push16(i8080_t *c, uint16_t v) { wr(c, --c->sp, (uint8_t)(v >> 8)); wr(c, --c->sp, (uint8_t)v); }
static uint16_t pop16(i8080_t *c) { uint16_t l = rd(c, c->sp++); return (uint16_t)(l | (rd(c, c->sp++) << 8)); }
static uint16_t hl(const i8080_t *c) { return (uint16_t)((c->h << 8) | c->l); }
static void set_hl(i8080_t *c, uint16_t v) { c->h = (uint8_t)(v >> 8); c->l = (uint8_t)v; }

static uint8_t getr(i8080_t *c, int r) {
    switch (r) {
    case 0: return c->b; case 1: return c->c; case 2: return c->d; case 3: return c->e;
    case 4: return c->h; case 5: return c->l; case 6: return rd(c, hl(c)); default: return c->a;
    }
}
static void setr(i8080_t *c, int r, uint8_t v) {
    switch (r) {
    case 0: c->b = v; break; case 1: c->c = v; break; case 2: c->d = v; break; case 3: c->e = v; break;
    case 4: c->h = v; break; case 5: c->l = v; break; case 6: wr(c, hl(c), v); break; default: c->a = v; break;
    }
}
static uint16_t getp(i8080_t *c, int p) {
    switch (p) {
    case 0: return (uint16_t)((c->b << 8) | c->c); case 1: return (uint16_t)((c->d << 8) | c->e);
    case 2: return hl(c); default: return c->sp;
    }
}
static void setp(i8080_t *c, int p, uint16_t v) {
    switch (p) {
    case 0: c->b = (uint8_t)(v >> 8); c->c = (uint8_t)v; break;
    case 1: c->d = (uint8_t)(v >> 8); c->e = (uint8_t)v; break;
    case 2: set_hl(c, v); break; default: c->sp = v; break;
    }
}

static void szp(i8080_t *c, uint8_t r) {
    c->f = (uint8_t)((c->f & (FA | FC)) | 0x02 | (r & FS) | (r ? 0 : FZ) | (parity_even(r) ? FP : 0));
}

/* a + v + carry, all flags */
static uint8_t add8(i8080_t *c, uint8_t v, int carry) {
    unsigned r = (unsigned)c->a + v + (unsigned)carry;
    uint8_t res = (uint8_t)r;
    c->f = (uint8_t)(0x02 | (res & FS) | (res ? 0 : FZ) | (parity_even(res) ? FP : 0) |
                     (((c->a ^ v ^ res) & 0x10) ? FA : 0) | ((r & 0x100) ? FC : 0));
    return res;
}
/* a - v - borrow, all flags (CY = borrow) */
static uint8_t sub8(i8080_t *c, uint8_t v, int borrow) {
    unsigned r = (unsigned)c->a - v - (unsigned)borrow;
    uint8_t res = (uint8_t)r;
    c->f = (uint8_t)(0x02 | (res & FS) | (res ? 0 : FZ) | (parity_even(res) ? FP : 0) |
                     (((c->a ^ v ^ res) & 0x10) ? FA : 0) | ((r & 0x100) ? FC : 0));
    return res;
}
static void alu(i8080_t *c, int op, uint8_t v) {
    uint8_t r;
    switch (op) {
    case 0: c->a = add8(c, v, 0); break;
    case 1: c->a = add8(c, v, c->f & FC); break;
    case 2: c->a = sub8(c, v, 0); break;
    case 3: c->a = sub8(c, v, c->f & FC); break;
    case 4: r = (uint8_t)(c->a & v); { uint8_t ac = (uint8_t)(((c->a | v) & 0x08) ? FA : 0); c->a = r; c->f = 0x02; szp(c, r); c->f = (uint8_t)((c->f & ~(FA | FC)) | ac); } break;
    case 5: r = (uint8_t)(c->a ^ v); c->a = r; c->f = 0x02; szp(c, r); c->f &= (uint8_t)~(FA | FC); break;
    case 6: r = (uint8_t)(c->a | v); c->a = r; c->f = 0x02; szp(c, r); c->f &= (uint8_t)~(FA | FC); break;
    default: (void)sub8(c, v, 0); break; /* CMP */
    }
}
static int cond(const i8080_t *c, int cc) {
    switch (cc) {
    case 0: return !(c->f & FZ); case 1: return (c->f & FZ) != 0;
    case 2: return !(c->f & FC); case 3: return (c->f & FC) != 0;
    case 4: return !(c->f & FP); case 5: return (c->f & FP) != 0;
    case 6: return !(c->f & FS); default: return (c->f & FS) != 0;
    }
}

int i8080_step(i8080_t *c) {
    uint8_t op;
    int ei_pending = c->ei_delay;
    int t;
    if (c->halted) return 4;
    op = fetch(c);
    t = 4;
    switch (op >> 6) {
    case 1: /* MOV d,s / HLT */
        if (op == 0x76) { c->halted = 1; t = 7; break; }
        setr(c, (op >> 3) & 7, getr(c, op & 7));
        t = (((op >> 3) & 7) == 6 || (op & 7) == 6) ? 7 : 5;
        break;
    case 2: /* ALU r */
        alu(c, (op >> 3) & 7, getr(c, op & 7));
        t = (op & 7) == 6 ? 7 : 4;
        break;
    case 0:
        switch (op & 7) {
        case 0: t = 4; break; /* NOP (and the undocumented NOP aliases) */
        case 1:
            if (op & 8) { /* DAD */
                uint32_t r = (uint32_t)hl(c) + getp(c, (op >> 4) & 3);
                set_hl(c, (uint16_t)r);
                c->f = (uint8_t)((c->f & ~FC) | ((r & 0x10000) ? FC : 0));
                t = 10;
            } else { setp(c, (op >> 4) & 3, fetch16(c)); t = 10; } /* LXI */
            break;
        case 2:
            switch ((op >> 3) & 7) {
            case 0: wr(c, getp(c, 0), c->a); t = 7; break;
            case 1: c->a = rd(c, getp(c, 0)); t = 7; break;
            case 2: wr(c, getp(c, 1), c->a); t = 7; break;
            case 3: c->a = rd(c, getp(c, 1)); t = 7; break;
            case 4: { uint16_t a = fetch16(c); wr(c, a, c->l); wr(c, (uint16_t)(a + 1), c->h); t = 16; } break; /* SHLD */
            case 5: { uint16_t a = fetch16(c); c->l = rd(c, a); c->h = rd(c, (uint16_t)(a + 1)); t = 16; } break; /* LHLD */
            case 6: wr(c, fetch16(c), c->a); t = 13; break; /* STA */
            default: c->a = rd(c, fetch16(c)); t = 13; break; /* LDA */
            }
            break;
        case 3: { int p = (op >> 4) & 3; setp(c, p, (uint16_t)(getp(c, p) + ((op & 8) ? -1 : 1))); t = 5; } break;
        case 4: { int r = (op >> 3) & 7; uint8_t v = (uint8_t)(getr(c, r) + 1); setr(c, r, v);
            c->f = (uint8_t)((c->f & FC) | 0x02 | (v & FS) | (v ? 0 : FZ) | (parity_even(v) ? FP : 0) | (((v & 0x0f) == 0) ? FA : 0));
            t = r == 6 ? 10 : 5; } break;
        case 5: { int r = (op >> 3) & 7; uint8_t v = (uint8_t)(getr(c, r) - 1); setr(c, r, v);
            c->f = (uint8_t)((c->f & FC) | 0x02 | (v & FS) | (v ? 0 : FZ) | (parity_even(v) ? FP : 0) | (((v & 0x0f) != 0x0f) ? FA : 0));
            t = r == 6 ? 10 : 5; } break;
        case 6: { int r = (op >> 3) & 7; setr(c, r, fetch(c)); t = r == 6 ? 10 : 7; } break; /* MVI */
        default:
            switch ((op >> 3) & 7) {
            case 0: c->f = (uint8_t)((c->f & ~FC) | (c->a >> 7)); c->a = (uint8_t)((c->a << 1) | (c->a >> 7)); break; /* RLC */
            case 1: c->f = (uint8_t)((c->f & ~FC) | (c->a & 1)); c->a = (uint8_t)((c->a >> 1) | (c->a << 7)); break; /* RRC */
            case 2: { uint8_t cy = (uint8_t)(c->f & FC); c->f = (uint8_t)((c->f & ~FC) | (c->a >> 7)); c->a = (uint8_t)((c->a << 1) | cy); } break; /* RAL */
            case 3: { uint8_t cy = (uint8_t)(c->f & FC); c->f = (uint8_t)((c->f & ~FC) | (c->a & 1)); c->a = (uint8_t)((c->a >> 1) | (cy << 7)); } break; /* RAR */
            case 4: { /* DAA */
                uint8_t add = 0, cy = (uint8_t)(c->f & FC);
                if ((c->a & 0x0f) > 9 || (c->f & FA)) add |= 0x06;
                if ((c->a >> 4) > 9 || cy || ((c->a >> 4) >= 9 && (c->a & 0x0f) > 9)) { add |= 0x60; cy = FC; }
                { uint8_t old = c->a; uint8_t r = add8(c, add, 0); (void)old; c->a = r; c->f = (uint8_t)((c->f & ~FC) | cy); }
                break; }
            case 5: c->a = (uint8_t)~c->a; break; /* CMA */
            case 6: c->f |= FC; break; /* STC */
            default: c->f ^= FC; break; /* CMC */
            }
            break;
        }
        break;
    default: /* 3: 0xC0-0xFF */
        switch (op & 7) {
        case 0: if (cond(c, (op >> 3) & 7)) { c->pc = pop16(c); t = 11; } else t = 5; break;
        case 1:
            switch ((op >> 3) & 7) {
            case 1: c->pc = pop16(c); t = 10; break;                       /* RET */
            case 3: c->pc = pop16(c); t = 10; break;                       /* RET (alias D9) */
            case 5: c->pc = hl(c); t = 5; break;                           /* PCHL */
            case 7: c->sp = hl(c); t = 5; break;                           /* SPHL */
            default: {                                                      /* POP */
                int p = (op >> 4) & 3; uint16_t v = pop16(c);
                if (p == 3) { c->a = (uint8_t)(v >> 8); c->f = (uint8_t)((v & 0xd5) | 0x02); }
                else setp(c, p, v);
                t = 10; }
            }
            break;
        case 2: { uint16_t a = fetch16(c); if (cond(c, (op >> 3) & 7)) c->pc = a; t = 10; } break;
        case 3:
            switch ((op >> 3) & 7) {
            case 0: c->pc = fetch16(c); t = 10; break;                      /* JMP */
            case 1: c->pc = fetch16(c); t = 10; break;                      /* JMP (alias CB) */
            case 2: { uint8_t p = fetch(c); c->out(c->ctx, p, c->a); t = 10; } break;
            case 3: { uint8_t p = fetch(c); c->a = c->in(c->ctx, p); t = 10; } break;
            case 4: { uint16_t v = pop16(c); push16(c, hl(c)); set_hl(c, v); t = 18; } break; /* XTHL */
            case 5: { uint8_t t1 = c->d, t2 = c->e; c->d = c->h; c->e = c->l; c->h = t1; c->l = t2; t = 4; } break; /* XCHG */
            case 6: c->inte = 0; c->ei_delay = 0; break;                    /* DI */
            default: c->ei_delay = 1; break;                                /* EI */
            }
            break;
        case 4: { uint16_t a = fetch16(c); if (cond(c, (op >> 3) & 7)) { push16(c, c->pc); c->pc = a; t = 17; } else t = 11; } break;
        case 5:
            if (op & 8) { uint16_t a = fetch16(c); push16(c, c->pc); c->pc = a; t = 17; } /* CALL (and aliases) */
            else { /* PUSH */
                int p = (op >> 4) & 3;
                push16(c, p == 3 ? (uint16_t)((c->a << 8) | (c->f & 0xd7) | 0x02) : getp(c, p));
                t = 11;
            }
            break;
        case 6: alu(c, (op >> 3) & 7, fetch(c)); t = 7; break;
        default: push16(c, c->pc); c->pc = (uint16_t)(op & 0x38); t = 11; break; /* RST */
        }
        break;
    }
    if (ei_pending) { c->inte = 1; c->ei_delay = 0; }
    return t;
}

int i8080_interrupt(i8080_t *c, uint8_t opcode) {
    if (!c->inte) return 0;
    c->inte = 0;
    c->halted = 0;
    push16(c, c->pc);
    c->pc = (uint16_t)(opcode & 0x38);
    return 11;
}

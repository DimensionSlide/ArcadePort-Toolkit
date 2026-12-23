/* Motorola MC6800 / MC6808 interpreter (Phase 12). Original implementation
   written from the public M6800 programming manual. */
#include "arcadeport/m6800.h"

#include <string.h>

#define RD(a) (c->bus.read(c->bus.ctx, (uint16_t)(a)))
#define WR(a, v) (c->bus.write(c->bus.ctx, (uint16_t)(a), (uint8_t)(v)))
#define CC_C M6800_CC_C
#define CC_V M6800_CC_V
#define CC_Z M6800_CC_Z
#define CC_N M6800_CC_N
#define CC_I M6800_CC_I
#define CC_H M6800_CC_H

static uint16_t rd16(m6800 *c, uint16_t a) { return (uint16_t)((RD(a) << 8) | RD((uint16_t)(a + 1))); }
static uint8_t fetch8(m6800 *c) { return RD(c->pc++); }
static uint16_t fetch16(m6800 *c) { uint16_t h = fetch8(c); return (uint16_t)((h << 8) | fetch8(c)); }

void m6800_init(m6800 *c, const m6800_bus *bus) { memset(c, 0, sizeof *c); c->bus = *bus; c->cc = 0xd0; }
void m6800_reset(m6800 *c) {
    c->cc |= CC_I;
    c->wait = 0; c->irq = 0; c->nmi = 0;
    c->pc = rd16(c, 0xfffe);
}

static void setf(m6800 *c, uint8_t m, int on) { if (on) c->cc |= m; else c->cc &= (uint8_t)~m; }
static void nz8(m6800 *c, unsigned v) {
    c->cc = (uint8_t)((c->cc & ~(CC_N | CC_Z)) | ((v & 0x80) ? CC_N : 0) | ((v & 0xff) ? 0 : CC_Z));
}
static void nz16(m6800 *c, unsigned v) {
    c->cc = (uint8_t)((c->cc & ~(CC_N | CC_Z)) | ((v & 0x8000) ? CC_N : 0) | ((v & 0xffff) ? 0 : CC_Z));
}
static uint8_t add8(m6800 *c, unsigned a, unsigned b, unsigned cy) {
    unsigned r = a + b + cy;
    setf(c, CC_H, (a ^ b ^ r) & 0x10); setf(c, CC_C, r & 0x100);
    setf(c, CC_V, (a ^ r) & (b ^ r) & 0x80); nz8(c, r);
    return (uint8_t)r;
}
static uint8_t sub8(m6800 *c, unsigned a, unsigned b, unsigned cy) {
    unsigned r = a - b - cy;
    setf(c, CC_C, r & 0x100); setf(c, CC_V, (a ^ b) & (a ^ r) & 0x80); nz8(c, r);
    return (uint8_t)r;
}
static void push8(m6800 *c, uint8_t v) { WR(c->sp, v); c->sp = (uint16_t)(c->sp - 1); }
static uint8_t pull8(m6800 *c) { c->sp = (uint16_t)(c->sp + 1); return RD(c->sp); }
static void push_all(m6800 *c) {
    push8(c, (uint8_t)c->pc); push8(c, (uint8_t)(c->pc >> 8));
    push8(c, (uint8_t)c->x); push8(c, (uint8_t)(c->x >> 8));
    push8(c, c->a); push8(c, c->b); push8(c, (uint8_t)(c->cc | 0xc0));
}

static uint8_t rmw(m6800 *c, int op, uint8_t v) {
    unsigned r;
    switch (op) {
    case 0x0: r = (unsigned)(0 - v); setf(c, CC_C, v != 0); setf(c, CC_V, v == 0x80); nz8(c, r); return (uint8_t)r;
    case 0x3: r = (uint8_t)~v; nz8(c, r); setf(c, CC_V, 0); setf(c, CC_C, 1); return (uint8_t)r;
    case 0x4: setf(c, CC_C, v & 1); r = v >> 1; nz8(c, r); setf(c, CC_V, ((c->cc & CC_N) != 0) != ((c->cc & CC_C) != 0)); return (uint8_t)r;
    case 0x6: r = (unsigned)((v >> 1) | ((c->cc & CC_C) ? 0x80 : 0)); setf(c, CC_C, v & 1); nz8(c, r);
              setf(c, CC_V, ((c->cc & CC_N) != 0) != ((c->cc & CC_C) != 0)); return (uint8_t)r;
    case 0x7: r = (unsigned)((v >> 1) | (v & 0x80)); setf(c, CC_C, v & 1); nz8(c, r);
              setf(c, CC_V, ((c->cc & CC_N) != 0) != ((c->cc & CC_C) != 0)); return (uint8_t)r;
    case 0x8: r = (unsigned)v << 1; setf(c, CC_C, r & 0x100); nz8(c, r);
              setf(c, CC_V, ((c->cc & CC_N) != 0) != ((c->cc & CC_C) != 0)); return (uint8_t)r;
    case 0x9: r = ((unsigned)v << 1) | ((c->cc & CC_C) ? 1 : 0); setf(c, CC_C, r & 0x100); nz8(c, r);
              setf(c, CC_V, ((c->cc & CC_N) != 0) != ((c->cc & CC_C) != 0)); return (uint8_t)r;
    case 0xa: r = (unsigned)(v - 1); setf(c, CC_V, v == 0x80); nz8(c, r); return (uint8_t)r;
    case 0xc: r = (unsigned)(v + 1); setf(c, CC_V, v == 0x7f); nz8(c, r); return (uint8_t)r;
    case 0xd: nz8(c, v); setf(c, CC_V, 0); setf(c, CC_C, 0); return v;
    case 0xf: c->cc = (uint8_t)((c->cc & ~(CC_N | CC_V | CC_C)) | CC_Z); return 0;
    default: return v;
    }
}

static int branch_taken(const m6800 *c, int cond) {
    int C = (c->cc & CC_C) != 0, Z = (c->cc & CC_Z) != 0, N = (c->cc & CC_N) != 0, V = (c->cc & CC_V) != 0;
    switch (cond & 0xf) {
    case 0x0: return 1;
    case 0x1: return 0;
    case 0x2: return !(C | Z);
    case 0x3: return C | Z;
    case 0x4: return !C;
    case 0x5: return C;
    case 0x6: return !Z;
    case 0x7: return Z;
    case 0x8: return !V;
    case 0x9: return V;
    case 0xa: return !N;
    case 0xb: return N;
    case 0xc: return !(N ^ V);
    case 0xd: return N ^ V;
    case 0xe: return !(Z | (N ^ V));
    default: return Z | (N ^ V);
    }
}

static int vector(m6800 *c, uint16_t vec) {
    push_all(c);
    c->cc |= CC_I;
    c->pc = rd16(c, vec);
    return 12;
}

int m6800_step(m6800 *c) {
    int op, cyc = 0, mode;
    uint16_t ea = 0;

    if (c->nmi) { c->nmi = 0; c->wait = 0; cyc = vector(c, 0xfffc); c->cycles += (uint64_t)cyc; return cyc; }
    if (c->irq && !(c->cc & CC_I)) {
        if (c->wait) { c->wait = 0; c->cc |= CC_I; c->pc = rd16(c, 0xfff8); c->cycles += 4; return 4; }
        cyc = vector(c, 0xfff8); c->cycles += (uint64_t)cyc; return cyc;
    }
    if (c->wait) { c->cycles += 1; return 1; }

    op = fetch8(c);
    if (op < 0x40) {
        switch (op) {
        case 0x01: cyc = 2; break;
        case 0x06: c->cc = (uint8_t)(c->a | 0xc0); cyc = 2; break;
        case 0x07: c->a = (uint8_t)(c->cc | 0xc0); cyc = 2; break;
        case 0x08: c->x++; setf(c, CC_Z, c->x == 0); cyc = 4; break;
        case 0x09: c->x--; setf(c, CC_Z, c->x == 0); cyc = 4; break;
        case 0x0a: c->cc &= (uint8_t)~CC_V; cyc = 2; break;
        case 0x0b: c->cc |= CC_V; cyc = 2; break;
        case 0x0c: c->cc &= (uint8_t)~CC_C; cyc = 2; break;
        case 0x0d: c->cc |= CC_C; cyc = 2; break;
        case 0x0e: c->cc &= (uint8_t)~CC_I; cyc = 2; break;
        case 0x0f: c->cc |= CC_I; cyc = 2; break;
        case 0x10: c->a = sub8(c, c->a, c->b, 0); cyc = 2; break;
        case 0x11: sub8(c, c->a, c->b, 0); cyc = 2; break;
        case 0x16: c->b = c->a; nz8(c, c->b); setf(c, CC_V, 0); cyc = 2; break;
        case 0x17: c->a = c->b; nz8(c, c->a); setf(c, CC_V, 0); cyc = 2; break;
        case 0x19: { /* DAA */
            unsigned a = c->a, cf = 0, lsn = a & 0x0f, msn = a & 0xf0, r;
            if ((c->cc & CC_H) || lsn > 9) cf |= 0x06;
            if ((c->cc & CC_C) || msn > 0x90 || (msn > 0x80 && lsn > 9)) cf |= 0x60;
            r = a + cf;
            if (r & 0x100) c->cc |= CC_C;
            c->a = (uint8_t)r; nz8(c, r); cyc = 2; break; }
        case 0x1b: c->a = add8(c, c->a, c->b, 0); cyc = 2; break;
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x2f: {
            int8_t o = (int8_t)fetch8(c);
            if (branch_taken(c, op)) c->pc = (uint16_t)(c->pc + o);
            cyc = 4; break; }
        case 0x30: c->x = (uint16_t)(c->sp + 1); cyc = 4; break;
        case 0x31: c->sp++; cyc = 4; break;
        case 0x32: c->a = pull8(c); cyc = 4; break;
        case 0x33: c->b = pull8(c); cyc = 4; break;
        case 0x34: c->sp--; cyc = 4; break;
        case 0x35: c->sp = (uint16_t)(c->x - 1); cyc = 4; break;
        case 0x36: push8(c, c->a); cyc = 4; break;
        case 0x37: push8(c, c->b); cyc = 4; break;
        case 0x39: { uint16_t h = pull8(c); c->pc = (uint16_t)((h << 8) | pull8(c)); cyc = 5; break; }
        case 0x3b: {
            uint16_t h;
            c->cc = (uint8_t)(pull8(c) | 0xc0); c->b = pull8(c); c->a = pull8(c);
            h = pull8(c); c->x = (uint16_t)((h << 8) | pull8(c));
            h = pull8(c); c->pc = (uint16_t)((h << 8) | pull8(c));
            cyc = 10; break; }
        case 0x3e: push_all(c); c->wait = 1; cyc = 9; break;
        case 0x3f: push_all(c); c->cc |= CC_I; c->pc = rd16(c, 0xfffa); cyc = 12; break;
        default: cyc = 2; break;
        }
        c->cycles += (uint64_t)cyc; return cyc;
    }
    if (op < 0x60) {
        uint8_t *r = (op & 0x10) ? &c->b : &c->a;
        switch (op & 0x0f) {
        case 0x0: case 0x3: case 0x4: case 0x6: case 0x7: case 0x8: case 0x9: case 0xa: case 0xc: case 0xd: case 0xf:
            *r = rmw(c, op & 0xf, *r); break;
        default: break;
        }
        c->cycles += 2; return 2;
    }
    if (op < 0x80) {
        int ext = op >= 0x70;
        ea = ext ? fetch16(c) : (uint16_t)(c->x + fetch8(c));
        switch (op & 0x0f) {
        case 0x0e: c->pc = ea; cyc = ext ? 3 : 4; break;
        case 0x0d: rmw(c, 0xd, RD(ea)); cyc = ext ? 6 : 7; break;
        case 0x0f: WR(ea, rmw(c, 0xf, 0)); cyc = ext ? 6 : 7; break;
        case 0x00: case 0x03: case 0x04: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0c:
            WR(ea, rmw(c, op & 0xf, RD(ea))); cyc = ext ? 6 : 7; break;
        default: cyc = 2; break;
        }
        c->cycles += (uint64_t)cyc; return cyc;
    }

    mode = (op >> 4) & 3;     /* 0 imm, 1 direct, 2 indexed, 3 extended */
    {
        int is_b = op >= 0xc0, lo = op & 0x0f;
        uint8_t *r = is_b ? &c->b : &c->a;
        static const int b8[4] = {2, 3, 5, 4}, st8[4] = {0, 4, 6, 5};
        static const int w16[4] = {3, 4, 6, 5}, sw16[4] = {0, 5, 7, 6};
        int wide = (lo == 0xc && !is_b) || lo == 0xe || lo == 0xf;
        if (mode == 0) { ea = c->pc; c->pc = (uint16_t)(c->pc + (wide ? 2 : 1)); }
        else if (mode == 1) ea = fetch8(c);
        else if (mode == 2) ea = (uint16_t)(c->x + fetch8(c));
        else ea = fetch16(c);
        if (op == 0x8d) { int8_t o = (int8_t)RD(ea); uint16_t ret; ret = c->pc; push8(c, (uint8_t)ret); push8(c, (uint8_t)(ret >> 8)); c->pc = (uint16_t)(c->pc + o); cyc = 8; c->cycles += 8; return 8; }
        if (lo == 0xd && !is_b) {                                   /* JSR */
            push8(c, (uint8_t)c->pc); push8(c, (uint8_t)(c->pc >> 8)); c->pc = ea; cyc = mode == 2 ? 8 : 9;
            c->cycles += (uint64_t)cyc; return cyc;
        }
        switch (lo) {
        case 0x0: *r = sub8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0x1: sub8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0x2: *r = sub8(c, *r, RD(ea), (c->cc & CC_C) ? 1 : 0); cyc = b8[mode]; break;
        case 0x4: *r &= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x5: { uint8_t t = (uint8_t)(*r & RD(ea)); nz8(c, t); setf(c, CC_V, 0); cyc = b8[mode]; break; }
        case 0x6: *r = RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x7: if (mode == 0) { cyc = 2; break; } WR(ea, *r); nz8(c, *r); setf(c, CC_V, 0); cyc = st8[mode]; break;
        case 0x8: *r ^= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x9: *r = add8(c, *r, RD(ea), (c->cc & CC_C) ? 1 : 0); cyc = b8[mode]; break;
        case 0xa: *r |= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0xb: *r = add8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0xc:
            if (!is_b) { /* CPX */
                uint16_t m = rd16(c, ea), x = c->x;
                unsigned res = (unsigned)x - m;
                nz16(c, res); setf(c, CC_V, ((x ^ m) & (x ^ res) & 0x8000) != 0);
                cyc = w16[mode] + (mode == 0 ? 0 : 0);
            } else cyc = 2;
            break;
        case 0xe: {
            uint16_t m = rd16(c, ea); nz16(c, m); setf(c, CC_V, 0);
            if (is_b) c->x = m; else c->sp = m;
            cyc = w16[mode]; break; }
        case 0xf:
            if (mode == 0) { cyc = 2; break; }
            { uint16_t m = is_b ? c->x : c->sp; WR(ea, m >> 8); WR((uint16_t)(ea + 1), m & 0xff); nz16(c, m); setf(c, CC_V, 0); }
            cyc = sw16[mode]; break;
        default: cyc = 2; break;
        }
    }
    c->cycles += (uint64_t)cyc;
    return cyc;
}

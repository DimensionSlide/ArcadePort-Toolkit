/* Motorola MC6809 / MC6809E interpreter (Phase 12). Original implementation
   written from the public MC6809E programming manual; no GPL emulator code. */
#include "arcadeport/m6809.h"

#include <string.h>

#define RD(a) (c->bus.read(c->bus.ctx, (uint16_t)(a)))
#define WR(a, v) (c->bus.write(c->bus.ctx, (uint16_t)(a), (uint8_t)(v)))

#define CC_C M6809_CC_C
#define CC_V M6809_CC_V
#define CC_Z M6809_CC_Z
#define CC_N M6809_CC_N
#define CC_I M6809_CC_I
#define CC_H M6809_CC_H
#define CC_F M6809_CC_F
#define CC_E M6809_CC_E

static uint16_t rd16(m6809 *c, uint16_t a) { return (uint16_t)((RD(a) << 8) | RD((uint16_t)(a + 1))); }
static void wr16(m6809 *c, uint16_t a, uint16_t v) { WR(a, v >> 8); WR((uint16_t)(a + 1), v & 0xff); }
static uint8_t fetch8(m6809 *c) { return RD(c->pc++); }
static uint16_t fetch16(m6809 *c) { uint16_t h = fetch8(c); return (uint16_t)((h << 8) | fetch8(c)); }

uint16_t m6809_d(const m6809 *c) { return (uint16_t)((c->a << 8) | c->b); }
static void set_d(m6809 *c, uint16_t v) { c->a = (uint8_t)(v >> 8); c->b = (uint8_t)v; }

void m6809_init(m6809 *c, const m6809_bus *bus) {
    memset(c, 0, sizeof *c);
    c->bus = *bus;
}

void m6809_reset(m6809 *c) {
    c->dp = 0;
    c->cc = CC_I | CC_F;
    c->wait = 0;
    c->irq = c->firq = c->nmi = 0;
    c->nmi_armed = 0;
    c->pc = rd16(c, 0xfffe);
}

/* ---- flag helpers ---- */
static void nz8(m6809 *c, unsigned v) {
    c->cc = (uint8_t)((c->cc & ~(CC_N | CC_Z)) | ((v & 0x80) ? CC_N : 0) | ((v & 0xff) ? 0 : CC_Z));
}
static void nz16(m6809 *c, unsigned v) {
    c->cc = (uint8_t)((c->cc & ~(CC_N | CC_Z)) | ((v & 0x8000) ? CC_N : 0) | ((v & 0xffff) ? 0 : CC_Z));
}
static void setf(m6809 *c, uint8_t mask, int on) { if (on) c->cc |= mask; else c->cc &= (uint8_t)~mask; }

static uint8_t add8(m6809 *c, unsigned a, unsigned b, unsigned cy) {
    unsigned r = a + b + cy;
    setf(c, CC_H, (a ^ b ^ r) & 0x10);
    setf(c, CC_C, r & 0x100);
    setf(c, CC_V, (a ^ r) & (b ^ r) & 0x80);
    nz8(c, r);
    return (uint8_t)r;
}
static uint8_t sub8(m6809 *c, unsigned a, unsigned b, unsigned cy) {
    unsigned r = a - b - cy;
    setf(c, CC_C, r & 0x100);
    setf(c, CC_V, (a ^ b) & (a ^ r) & 0x80);
    nz8(c, r);
    return (uint8_t)r;
}
static uint16_t add16(m6809 *c, unsigned a, unsigned b) {
    unsigned r = a + b;
    setf(c, CC_C, r & 0x10000);
    setf(c, CC_V, (a ^ r) & (b ^ r) & 0x8000);
    nz16(c, r);
    return (uint16_t)r;
}
static uint16_t sub16(m6809 *c, unsigned a, unsigned b) {
    unsigned r = a - b;
    setf(c, CC_C, r & 0x10000);
    setf(c, CC_V, (a ^ b) & (a ^ r) & 0x8000);
    nz16(c, r);
    return (uint16_t)r;
}

/* ---- 8-bit read-modify-write ---- */
static uint8_t rmw(m6809 *c, int op, uint8_t v) {
    unsigned r;
    switch (op) {
    case 0x0: /* NEG */
        r = (unsigned)(0 - v);
        setf(c, CC_C, v != 0); setf(c, CC_V, v == 0x80); nz8(c, r); return (uint8_t)r;
    case 0x3: /* COM */
        r = (uint8_t)~v; nz8(c, r); setf(c, CC_V, 0); setf(c, CC_C, 1); return (uint8_t)r;
    case 0x4: /* LSR */
        setf(c, CC_C, v & 1); r = v >> 1; nz8(c, r); return (uint8_t)r;
    case 0x6: /* ROR */
        r = (unsigned)((v >> 1) | ((c->cc & CC_C) ? 0x80 : 0)); setf(c, CC_C, v & 1); nz8(c, r); return (uint8_t)r;
    case 0x7: /* ASR */
        r = (unsigned)((v >> 1) | (v & 0x80)); setf(c, CC_C, v & 1); nz8(c, r); return (uint8_t)r;
    case 0x8: /* ASL */
        r = (unsigned)v << 1; setf(c, CC_C, r & 0x100); setf(c, CC_V, (v ^ r) & 0x80); nz8(c, r); return (uint8_t)r;
    case 0x9: /* ROL */
        r = ((unsigned)v << 1) | ((c->cc & CC_C) ? 1 : 0); setf(c, CC_C, r & 0x100); setf(c, CC_V, (v ^ r) & 0x80); nz8(c, r); return (uint8_t)r;
    case 0xA: /* DEC */
        r = (unsigned)(v - 1); setf(c, CC_V, v == 0x80); nz8(c, r); return (uint8_t)r;
    case 0xC: /* INC */
        r = (unsigned)(v + 1); setf(c, CC_V, v == 0x7f); nz8(c, r); return (uint8_t)r;
    case 0xD: /* TST */
        nz8(c, v); setf(c, CC_V, 0); return v;
    case 0xF: /* CLR */
        c->cc = (uint8_t)((c->cc & ~(CC_N | CC_V | CC_C)) | CC_Z); return 0;
    default: return v;
    }
}

/* ---- indexed addressing: returns effective address, adds extra cycles */
static uint16_t *idx_reg(m6809 *c, int sel) {
    switch (sel & 3) { case 0: return &c->x; case 1: return &c->y; case 2: return &c->u; default: return &c->s; }
}
static uint16_t indexed(m6809 *c, int *extra) {
    uint8_t pb = fetch8(c);
    uint16_t ea = 0, *r = idx_reg(c, pb >> 5);
    int ind = 0;
    if (!(pb & 0x80)) {
        int off = pb & 0x1f;
        if (off & 0x10) off -= 32;
        *extra += 1;
        return (uint16_t)(*r + off);
    }
    ind = (pb & 0x10) != 0;
    switch (pb & 0x0f) {
    case 0x0: ea = *r; *r = (uint16_t)(*r + 1); *extra += 2; ind = 0; break;
    case 0x1: ea = *r; *r = (uint16_t)(*r + 2); *extra += 3; break;
    case 0x2: *r = (uint16_t)(*r - 1); ea = *r; *extra += 2; ind = 0; break;
    case 0x3: *r = (uint16_t)(*r - 2); ea = *r; *extra += 3; break;
    case 0x4: ea = *r; break;
    case 0x5: ea = (uint16_t)(*r + (int8_t)c->b); *extra += 1; break;
    case 0x6: ea = (uint16_t)(*r + (int8_t)c->a); *extra += 1; break;
    case 0x8: { int8_t o = (int8_t)fetch8(c); ea = (uint16_t)(*r + o); *extra += 1; break; }
    case 0x9: { uint16_t o = fetch16(c); ea = (uint16_t)(*r + o); *extra += 4; break; }
    case 0xb: ea = (uint16_t)(*r + m6809_d(c)); *extra += 4; break;
    case 0xc: { int8_t o = (int8_t)fetch8(c); ea = (uint16_t)(c->pc + o); *extra += 1; break; }
    case 0xd: { uint16_t o = fetch16(c); ea = (uint16_t)(c->pc + o); *extra += 5; break; }
    case 0xf: ea = fetch16(c); *extra += 2; ind = 1; break;
    default: ea = *r; break;
    }
    if (ind) { ea = rd16(c, ea); *extra += 3; }
    return ea;
}

/* ---- stack ---- */
static void push8(m6809 *c, uint16_t *sp, uint8_t v) { *sp = (uint16_t)(*sp - 1); WR(*sp, v); }
static void push16(m6809 *c, uint16_t *sp, uint16_t v) { push8(c, sp, (uint8_t)v); push8(c, sp, (uint8_t)(v >> 8)); }
static uint8_t pull8(m6809 *c, uint16_t *sp) { uint8_t v = RD(*sp); *sp = (uint16_t)(*sp + 1); return v; }
static uint16_t pull16(m6809 *c, uint16_t *sp) { uint16_t h = pull8(c, sp); return (uint16_t)((h << 8) | pull8(c, sp)); }

static void push_all(m6809 *c) {
    push16(c, &c->s, c->pc);
    push16(c, &c->s, c->u);
    push16(c, &c->s, c->y);
    push16(c, &c->s, c->x);
    push8(c, &c->s, c->dp);
    push8(c, &c->s, c->b);
    push8(c, &c->s, c->a);
    push8(c, &c->s, c->cc);
}

static int pshs(m6809 *c, uint16_t *sp, uint16_t *other, uint8_t pb) {
    int n = 0;
    if (pb & 0x80) { push16(c, sp, c->pc); n += 2; }
    if (pb & 0x40) { push16(c, sp, *other); n += 2; }
    if (pb & 0x20) { push16(c, sp, c->y); n += 2; }
    if (pb & 0x10) { push16(c, sp, c->x); n += 2; }
    if (pb & 0x08) { push8(c, sp, c->dp); n += 1; }
    if (pb & 0x04) { push8(c, sp, c->b); n += 1; }
    if (pb & 0x02) { push8(c, sp, c->a); n += 1; }
    if (pb & 0x01) { push8(c, sp, c->cc); n += 1; }
    return n;
}
static int puls(m6809 *c, uint16_t *sp, uint16_t *other, uint8_t pb) {
    int n = 0;
    if (pb & 0x01) { c->cc = pull8(c, sp); n += 1; }
    if (pb & 0x02) { c->a = pull8(c, sp); n += 1; }
    if (pb & 0x04) { c->b = pull8(c, sp); n += 1; }
    if (pb & 0x08) { c->dp = pull8(c, sp); n += 1; }
    if (pb & 0x10) { c->x = pull16(c, sp); n += 2; }
    if (pb & 0x20) { c->y = pull16(c, sp); n += 2; }
    if (pb & 0x40) { *other = pull16(c, sp); n += 2; }
    if (pb & 0x80) { c->pc = pull16(c, sp); n += 2; }
    return n;
}

static uint16_t get_reg(m6809 *c, int r) {
    switch (r) {
    case 0: return m6809_d(c);
    case 1: return c->x;
    case 2: return c->y;
    case 3: return c->u;
    case 4: return c->s;
    case 5: return c->pc;
    case 8: return (uint16_t)(0xff00 | c->a);
    case 9: return (uint16_t)(0xff00 | c->b);
    case 10: return (uint16_t)(0xff00 | c->cc);
    case 11: return (uint16_t)(0xff00 | c->dp);
    default: return 0xffff;
    }
}
static void set_reg(m6809 *c, int r, uint16_t v) {
    switch (r) {
    case 0: set_d(c, v); break;
    case 1: c->x = v; break;
    case 2: c->y = v; break;
    case 3: c->u = v; break;
    case 4: c->s = v; c->nmi_armed = 1; break;
    case 5: c->pc = v; break;
    case 8: c->a = (uint8_t)v; break;
    case 9: c->b = (uint8_t)v; break;
    case 10: c->cc = (uint8_t)v; break;
    case 11: c->dp = (uint8_t)v; break;
    default: break;
    }
}

static int branch_taken(const m6809 *c, int cond) {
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

static int take_irq(m6809 *c, uint16_t vec, int full, int mask_f) {
    if (full) { c->cc |= CC_E; push_all(c); }
    else { c->cc &= (uint8_t)~CC_E; push16(c, &c->s, c->pc); push8(c, &c->s, c->cc); }
    c->cc |= CC_I;
    if (mask_f) c->cc |= CC_F;
    c->pc = rd16(c, vec);
    return full ? 19 : 10;
}

/* Operand fetch for rows 0x80-0xFF. mode: 0 imm, 1 direct, 2 indexed, 3 extended.
   Returns the effective address (imm: address of the operand, PC advanced). */
static uint16_t ea_of(m6809 *c, int mode, int wide, int *extra) {
    uint16_t ea;
    switch (mode) {
    case 0: ea = c->pc; c->pc = (uint16_t)(c->pc + (wide ? 2 : 1)); return ea;
    case 1: return (uint16_t)((c->dp << 8) | fetch8(c));
    case 2: return indexed(c, extra);
    default: return fetch16(c);
    }
}

int m6809_step(m6809 *c) {
    int op, extra = 0, cyc = 0, mode, page = 0;
    uint16_t ea;

    /* interrupts */
    if (c->nmi && c->nmi_armed) {
        c->nmi = 0;
        c->wait = 0;
        c->cycles += 19;
        return take_irq(c, 0xfffc, 1, 1);
    }
    if (c->wait) {
        if (c->firq && !(c->cc & CC_F)) {
            int w = c->wait; c->wait = 0;
            c->cycles += 10;
            return w == 2 ? (c->cc |= CC_I | CC_F, c->pc = rd16(c, 0xfff6), 10) : take_irq(c, 0xfff6, 0, 1);
        }
        if (c->irq && !(c->cc & CC_I)) {
            int w = c->wait; c->wait = 0;
            c->cycles += 19;
            return w == 2 ? (c->cc |= CC_I, c->pc = rd16(c, 0xfff8), 19) : take_irq(c, 0xfff8, 1, 0);
        }
        if (c->wait == 1 && (c->irq || c->firq)) { c->wait = 0; } /* masked interrupt line ends SYNC */
        else { c->cycles += 1; return 1; }
    }
    if (c->firq && !(c->cc & CC_F)) { c->cycles += 10; return take_irq(c, 0xfff6, 0, 1); }
    if (c->irq && !(c->cc & CC_I)) { c->cycles += 19; return take_irq(c, 0xfff8, 1, 0); }

    op = fetch8(c);
    if (op == 0x10 || op == 0x11) { page = op - 0x0f; op = fetch8(c); extra = 1; }

    if (page) {
        /* page 1 / page 2 */
        if (page == 1 && (op & 0xf0) == 0x20) {            /* long branches */
            int16_t off = (int16_t)fetch16(c);
            if (branch_taken(c, op) && op != 0x21) { c->pc = (uint16_t)(c->pc + off); cyc = 6; } else cyc = 5;
            c->cycles += (uint64_t)cyc; return cyc;
        }
        if (op == 0x3f) {                                   /* SWI2 / SWI3 */
            c->cc |= CC_E; push_all(c);
            c->pc = rd16(c, page == 1 ? 0xfff4 : 0xfff2);
            c->cycles += 20; return 20;
        }
        if (op >= 0x80) {
            int wide = 1, base;
            static const int b16[4] = {4, 6, 6, 7};
            mode = (op >> 4) & 3;
            switch (op & 0x0f) {
            case 0x3: /* CMPD / CMPU */
            case 0xc: /* CMPY / CMPS */
                ea = ea_of(c, mode, wide, &extra);
                { uint16_t m = rd16(c, ea), r = page == 1 ? ((op & 0xf) == 3 ? m6809_d(c) : c->y) : ((op & 0xf) == 3 ? c->u : c->s);
                  sub16(c, r, m); }
                base = b16[mode];
                break;
            case 0xe: /* LDY / LDS */
                ea = ea_of(c, mode, wide, &extra);
                { uint16_t m = rd16(c, ea); nz16(c, m); setf(c, CC_V, 0);
                  if (op >= 0xc0) { c->s = m; c->nmi_armed = 1; } else c->y = m; }
                base = b16[mode] - 1;
                break;
            case 0xf: /* STY / STS */
                ea = ea_of(c, mode, wide, &extra);
                { uint16_t m = op >= 0xc0 ? c->s : c->y; wr16(c, ea, m); nz16(c, m); setf(c, CC_V, 0); }
                base = b16[mode] - 1 + (mode == 0 ? 0 : 0);
                break;
            default: base = 2; break;
            }
            cyc = base + extra;
            c->cycles += (uint64_t)cyc;
            return cyc;
        }
        c->cycles += 2; return 2;
    }

    /* --------- page 0 --------- */
    if (op < 0x40) {
        if (op < 0x10) {                                   /* direct RMW */
            switch (op) {
            case 0x0e: c->pc = (uint16_t)((c->dp << 8) | fetch8(c)); cyc = 3; break;
            case 0x00: case 0x03: case 0x04: case 0x06: case 0x07: case 0x08: case 0x09:
            case 0x0a: case 0x0c: case 0x0d: case 0x0f:
                ea = (uint16_t)((c->dp << 8) | fetch8(c));
                if (op == 0x0f) { WR(ea, rmw(c, 0xf, 0)); }
                else if (op == 0x0d) { rmw(c, 0xd, RD(ea)); }
                else { WR(ea, rmw(c, op & 0xf, RD(ea))); }
                cyc = 6; break;
            default: cyc = 2; break;
            }
            c->cycles += (uint64_t)cyc; return cyc;
        }
        switch (op) {
        case 0x12: cyc = 2; break;
        case 0x13: c->wait = 1; cyc = 4; break;                         /* SYNC */
        case 0x16: { int16_t o = (int16_t)fetch16(c); c->pc = (uint16_t)(c->pc + o); cyc = 5; break; }
        case 0x17: { int16_t o = (int16_t)fetch16(c); push16(c, &c->s, c->pc); c->pc = (uint16_t)(c->pc + o); cyc = 9; break; }
        case 0x19: { /* DAA */
            unsigned a = c->a, cf = 0, lsn = a & 0x0f, msn = a & 0xf0, r;
            if ((c->cc & CC_H) || lsn > 9) cf |= 0x06;
            if ((c->cc & CC_C) || msn > 0x90 || (msn > 0x80 && lsn > 9)) cf |= 0x60;
            r = a + cf;
            if (r & 0x100) c->cc |= CC_C;
            c->a = (uint8_t)r; nz8(c, r); cyc = 2; break; }
        case 0x1a: c->cc |= fetch8(c); cyc = 3; break;
        case 0x1c: c->cc &= fetch8(c); cyc = 3; break;
        case 0x1d: c->a = (c->b & 0x80) ? 0xff : 0; nz16(c, m6809_d(c)); cyc = 2; break;
        case 0x1e: { uint8_t pb = fetch8(c); uint16_t t1 = get_reg(c, pb >> 4), t2 = get_reg(c, pb & 15);
                     set_reg(c, pb >> 4, t2); set_reg(c, pb & 15, t1); cyc = 8; break; }
        case 0x1f: { uint8_t pb = fetch8(c); set_reg(c, pb & 15, get_reg(c, pb >> 4)); cyc = 6; break; }
        case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: case 0x25: case 0x26: case 0x27:
        case 0x28: case 0x29: case 0x2a: case 0x2b: case 0x2c: case 0x2d: case 0x2e: case 0x2f: {
            int8_t o = (int8_t)fetch8(c);
            if (branch_taken(c, op)) c->pc = (uint16_t)(c->pc + o);
            cyc = 3; break; }
        case 0x30: case 0x31: case 0x32: case 0x33: {
            uint16_t v = indexed(c, &extra);
            switch (op) {
            case 0x30: c->x = v; setf(c, CC_Z, v == 0); break;
            case 0x31: c->y = v; setf(c, CC_Z, v == 0); break;
            case 0x32: c->s = v; c->nmi_armed = 1; break;
            default: c->u = v; break;
            }
            cyc = 4 + extra; break; }
        case 0x34: { uint8_t pb = fetch8(c); cyc = 5 + pshs(c, &c->s, &c->u, pb); break; }
        case 0x35: { uint8_t pb = fetch8(c); cyc = 5 + puls(c, &c->s, &c->u, pb); break; }
        case 0x36: { uint8_t pb = fetch8(c); cyc = 5 + pshs(c, &c->u, &c->s, pb); break; }
        case 0x37: { uint8_t pb = fetch8(c); cyc = 5 + puls(c, &c->u, &c->s, pb); break; }
        case 0x39: c->pc = pull16(c, &c->s); cyc = 5; break;
        case 0x3a: c->x = (uint16_t)(c->x + c->b); cyc = 3; break;
        case 0x3b:
            c->cc = pull8(c, &c->s);
            if (c->cc & CC_E) {
                c->a = pull8(c, &c->s); c->b = pull8(c, &c->s); c->dp = pull8(c, &c->s);
                c->x = pull16(c, &c->s); c->y = pull16(c, &c->s); c->u = pull16(c, &c->s);
                cyc = 15;
            } else cyc = 6;
            c->pc = pull16(c, &c->s);
            break;
        case 0x3c: c->cc &= fetch8(c); c->cc |= CC_E; push_all(c); c->wait = 2; cyc = 20; break;
        case 0x3d: { unsigned r = (unsigned)c->a * c->b; set_d(c, (uint16_t)r); setf(c, CC_Z, r == 0); setf(c, CC_C, r & 0x80); cyc = 11; break; }
        case 0x3f: c->cc |= CC_E; push_all(c); c->cc |= CC_I | CC_F; c->pc = rd16(c, 0xfffa); cyc = 19; break;
        default: cyc = 2; break;
        }
        c->cycles += (uint64_t)cyc; return cyc;
    }
    if (op < 0x60) {                                       /* inherent A / B */
        uint8_t *r = (op & 0x10) ? &c->b : &c->a;
        switch (op & 0x0f) {
        case 0x0: case 0x3: case 0x4: case 0x6: case 0x7: case 0x8: case 0x9: case 0xa: case 0xc: case 0xd: case 0xf:
            *r = rmw(c, op & 0xf, *r); break;
        default: break;
        }
        c->cycles += 2; return 2;
    }
    if (op < 0x80) {                                       /* indexed / extended RMW */
        int ext = op >= 0x70;
        ea = ext ? fetch16(c) : indexed(c, &extra);
        switch (op & 0x0f) {
        case 0x0e: c->pc = ea; cyc = (ext ? 4 : 3) + extra; break;
        case 0x0d: rmw(c, 0xd, RD(ea)); cyc = (ext ? 7 : 6) + extra; break;
        case 0x0f: WR(ea, rmw(c, 0xf, 0)); cyc = (ext ? 7 : 6) + extra; break;
        case 0x00: case 0x03: case 0x04: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0a: case 0x0c:
            WR(ea, rmw(c, op & 0xf, RD(ea))); cyc = (ext ? 7 : 6) + extra; break;
        default: cyc = 2; break;
        }
        c->cycles += (uint64_t)cyc; return cyc;
    }

    /* rows 0x80-0xFF */
    mode = (op >> 4) & 3;
    {
        int is_b = op >= 0xc0;
        uint8_t *r = is_b ? &c->b : &c->a;
        int lo = op & 0x0f;
        static const int b8[4] = {2, 4, 4, 5}, b16[4] = {4, 6, 6, 7}, l16[4] = {3, 5, 5, 6}, s8[4] = {0, 4, 4, 5}, s16[4] = {0, 5, 5, 6};
        switch (lo) {
        case 0x0: ea = ea_of(c, mode, 0, &extra); *r = sub8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0x1: ea = ea_of(c, mode, 0, &extra); sub8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0x2: ea = ea_of(c, mode, 0, &extra); *r = sub8(c, *r, RD(ea), (c->cc & CC_C) ? 1 : 0); cyc = b8[mode]; break;
        case 0x3:
            ea = ea_of(c, mode, 1, &extra);
            if (!is_b) set_d(c, sub16(c, m6809_d(c), rd16(c, ea))); else set_d(c, add16(c, m6809_d(c), rd16(c, ea)));
            cyc = b16[mode]; break;
        case 0x4: ea = ea_of(c, mode, 0, &extra); *r &= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x5: ea = ea_of(c, mode, 0, &extra); { uint8_t t = (uint8_t)(*r & RD(ea)); nz8(c, t); setf(c, CC_V, 0); } cyc = b8[mode]; break;
        case 0x6: ea = ea_of(c, mode, 0, &extra); *r = RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x7:
            if (mode == 0) { cyc = 2; break; }
            ea = ea_of(c, mode, 0, &extra); WR(ea, *r); nz8(c, *r); setf(c, CC_V, 0); cyc = s8[mode]; break;
        case 0x8: ea = ea_of(c, mode, 0, &extra); *r ^= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0x9: ea = ea_of(c, mode, 0, &extra); *r = add8(c, *r, RD(ea), (c->cc & CC_C) ? 1 : 0); cyc = b8[mode]; break;
        case 0xa: ea = ea_of(c, mode, 0, &extra); *r |= RD(ea); nz8(c, *r); setf(c, CC_V, 0); cyc = b8[mode]; break;
        case 0xb: ea = ea_of(c, mode, 0, &extra); *r = add8(c, *r, RD(ea), 0); cyc = b8[mode]; break;
        case 0xc:
            ea = ea_of(c, mode, 1, &extra);
            if (!is_b) sub16(c, c->x, rd16(c, ea));
            else { uint16_t m = rd16(c, ea); set_d(c, m); nz16(c, m); setf(c, CC_V, 0); }
            cyc = is_b ? l16[mode] : b16[mode]; break;
        case 0xd:
            if (!is_b) {
                if (op == 0x8d) { int8_t o = (int8_t)fetch8(c); push16(c, &c->s, c->pc); c->pc = (uint16_t)(c->pc + o); cyc = 7; break; }
                ea = ea_of(c, mode, 0, &extra); push16(c, &c->s, c->pc); c->pc = ea;
                cyc = (mode == 1 ? 7 : mode == 2 ? 7 : 8) + extra; break;
            } else {
                if (mode == 0) { cyc = 2; break; }
                ea = ea_of(c, mode, 1, &extra); { uint16_t m = m6809_d(c); wr16(c, ea, m); nz16(c, m); setf(c, CC_V, 0); }
                cyc = s16[mode]; break;
            }
        case 0xe:
            ea = ea_of(c, mode, 1, &extra);
            { uint16_t m = rd16(c, ea); nz16(c, m); setf(c, CC_V, 0); if (!is_b) c->x = m; else c->u = m; }
            cyc = l16[mode]; break;
        default: /* 0xf */
            if (mode == 0) { cyc = 2; break; }
            ea = ea_of(c, mode, 1, &extra);
            { uint16_t m = !is_b ? c->x : c->u; wr16(c, ea, m); nz16(c, m); setf(c, CC_V, 0); }
            cyc = s16[mode]; break;
        }
        /* BSR above set cyc directly and no extra */
        cyc += extra;
    }
    c->cycles += (uint64_t)cyc;
    return cyc;
}

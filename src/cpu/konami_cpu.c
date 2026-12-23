/*
 * Konami 053248 custom CPU (HD6309/M6809-derived) — pure C99 core.
 * Derived from MAME 0.276 devices/cpu/m6809/{konami.cpp,konami.lst,base6x09.lst,m6809inl.h}
 * (BSD-3-Clause, copyright Nathan Woods).
 */
#include "arcadeport/konami_cpu.h"
#include <string.h>

enum {
    AM_EA  = 0,
    AM_IMM = 1,
    AM_A   = 2,
    AM_B   = 3,
    AM_D   = 4
};

static inline uint16_t get_d(const konami_cpu_t *c) {
    return (uint16_t)(((uint16_t)c->a << 8) | c->b);
}
static inline void set_d(konami_cpu_t *c, uint16_t v) {
    c->a = (uint8_t)(v >> 8);
    c->b = (uint8_t)(v & 0xffu);
}

static inline uint8_t rd8(konami_cpu_t *c, uint16_t addr) {
    c->cycles += 1;
    return c->read(c->ctx, addr);
}
static inline void wr8(konami_cpu_t *c, uint16_t addr, uint8_t v) {
    c->cycles += 1;
    c->write(c->ctx, addr, v);
}
static inline uint8_t fetch8(konami_cpu_t *c) {
    return rd8(c, c->pc++);
}
static inline uint16_t fetch16(konami_cpu_t *c) {
    uint8_t hi = fetch8(c);
    uint8_t lo = fetch8(c);
    return (uint16_t)(((uint16_t)hi << 8) | lo);
}
static inline uint16_t rd16(konami_cpu_t *c, uint16_t addr) {
    uint8_t hi = rd8(c, addr);
    uint8_t lo = rd8(c, (uint16_t)(addr + 1));
    return (uint16_t)(((uint16_t)hi << 8) | lo);
}
static inline void wr16(konami_cpu_t *c, uint16_t addr, uint16_t v) {
    wr8(c, addr, (uint8_t)(v >> 8));
    wr8(c, (uint16_t)(addr + 1), (uint8_t)(v & 0xffu));
}

static inline uint8_t set_flags8(konami_cpu_t *c, uint8_t mask, uint8_t a, uint8_t b, uint32_t r) {
    c->cc &= (uint8_t)~mask;
    if (mask & KONAMI_CC_H) c->cc |= ((a ^ b ^ r) & 0x10u) ? KONAMI_CC_H : 0;
    if (mask & KONAMI_CC_N) c->cc |= (r & 0x80u) ? KONAMI_CC_N : 0;
    if (mask & KONAMI_CC_Z) c->cc |= (((uint8_t)r) == 0) ? KONAMI_CC_Z : 0;
    if (mask & KONAMI_CC_V) c->cc |= ((a ^ b ^ r ^ (r >> 1)) & 0x80u) ? KONAMI_CC_V : 0;
    if (mask & KONAMI_CC_C) c->cc |= (r & 0x100u) ? KONAMI_CC_C : 0;
    return (uint8_t)r;
}

static inline uint16_t set_flags16(konami_cpu_t *c, uint8_t mask, uint16_t a, uint16_t b, uint32_t r) {
    c->cc &= (uint8_t)~mask;
    if (mask & KONAMI_CC_N) c->cc |= (r & 0x8000u) ? KONAMI_CC_N : 0;
    if (mask & KONAMI_CC_Z) c->cc |= (((uint16_t)r) == 0) ? KONAMI_CC_Z : 0;
    if (mask & KONAMI_CC_V) c->cc |= ((a ^ b ^ r ^ (r >> 1)) & 0x8000u) ? KONAMI_CC_V : 0;
    if (mask & KONAMI_CC_C) c->cc |= (r & 0x10000u) ? KONAMI_CC_C : 0;
    return (uint16_t)r;
}

static inline uint8_t set_nz8(konami_cpu_t *c, uint8_t r) {
    return set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z, 0, r, r);
}
static inline uint16_t set_nz16(konami_cpu_t *c, uint16_t r) {
    return set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z, 0, r, r);
}

static inline int cond_hi(const konami_cpu_t *c) { return !((c->cc & KONAMI_CC_C) || (c->cc & KONAMI_CC_Z)); }
static inline int cond_cc(const konami_cpu_t *c) { return !(c->cc & KONAMI_CC_C); }
static inline int cond_ne(const konami_cpu_t *c) { return !(c->cc & KONAMI_CC_Z); }
static inline int cond_vc(const konami_cpu_t *c) { return !(c->cc & KONAMI_CC_V); }
static inline int cond_pl(const konami_cpu_t *c) { return !(c->cc & KONAMI_CC_N); }
static inline int cond_ge(const konami_cpu_t *c) { return !(((c->cc & KONAMI_CC_N) ? 1 : 0) ^ ((c->cc & KONAMI_CC_V) ? 1 : 0)); }
static inline int cond_gt(const konami_cpu_t *c) { return cond_ge(c) && !(c->cc & KONAMI_CC_Z); }

static inline uint16_t *konami_ireg(konami_cpu_t *c, uint8_t post) {
    switch (post & 0x70u) {
        case 0x20u: return &c->x;
        case 0x30u: return &c->y;
        case 0x50u: return &c->u;
        case 0x60u: return &c->s;
        case 0x70u: return &c->pc;
        default:    return &c->x;
    }
}

static uint16_t decode_indexed(konami_cpu_t *c) {
    uint8_t post = fetch8(c);
    uint16_t ea = 0;
    switch (post & 0xf7u) {
        case 0x07u: {
            uint8_t hi = fetch8(c);
            uint8_t lo = fetch8(c);
            ea = (uint16_t)(((uint16_t)hi << 8) | lo);
            c->cycles += 1;
            break;
        }
        case 0x20u: case 0x30u: case 0x50u: case 0x60u: case 0x70u: {
            uint16_t *r = konami_ireg(c, post);
            ea = (*r)++;
            c->cycles += 2;
            break;
        }
        case 0x21u: case 0x31u: case 0x51u: case 0x61u: case 0x71u: {
            uint16_t *r = konami_ireg(c, post);
            ea = *r;
            *r = (uint16_t)(*r + 2);
            c->cycles += 3;
            break;
        }
        case 0x22u: case 0x32u: case 0x52u: case 0x62u: case 0x72u: {
            uint16_t *r = konami_ireg(c, post);
            ea = --(*r);
            c->cycles += 2;
            break;
        }
        case 0x23u: case 0x33u: case 0x53u: case 0x63u: case 0x73u: {
            uint16_t *r = konami_ireg(c, post);
            *r = (uint16_t)(*r - 2);
            ea = *r;
            c->cycles += 3;
            break;
        }
        case 0x24u: case 0x34u: case 0x54u: case 0x64u: case 0x74u: {
            uint16_t base = *konami_ireg(c, post);
            int8_t off = (int8_t)fetch8(c);
            ea = (uint16_t)(base + off);
            c->cycles += 2;
            break;
        }
        case 0x25u: case 0x35u: case 0x55u: case 0x65u: case 0x75u: {
            uint16_t base = *konami_ireg(c, post);
            uint8_t hi = fetch8(c);
            uint8_t lo = fetch8(c);
            int16_t off = (int16_t)(((uint16_t)hi << 8) | lo);
            ea = (uint16_t)(base + off);
            c->cycles += 2;
            break;
        }
        case 0x26u: case 0x36u: case 0x56u: case 0x66u: case 0x76u: {
            ea = *konami_ireg(c, post);
            c->cycles += 1;
            break;
        }
        case 0xc4u: {
            uint8_t lo = fetch8(c);
            ea = (uint16_t)(((uint16_t)c->dp << 8) | lo);
            c->cycles += 1;
            break;
        }
        case 0xa0u: case 0xb0u: case 0xd0u: case 0xe0u: case 0xf0u: {
            ea = (uint16_t)(*konami_ireg(c, post) + (int8_t)c->a);
            c->cycles += 2;
            break;
        }
        case 0xa1u: case 0xb1u: case 0xd1u: case 0xe1u: case 0xf1u: {
            ea = (uint16_t)(*konami_ireg(c, post) + (int8_t)c->b);
            c->cycles += 2;
            break;
        }
        case 0xa7u: case 0xb7u: case 0xd7u: case 0xe7u: case 0xf7u: {
            ea = (uint16_t)(*konami_ireg(c, post) + (int16_t)get_d(c));
            c->cycles += 2;
            break;
        }
        default:
            ea = 0;
            break;
    }
    if (post & 0x08u) {
        ea = rd16(c, ea);
        c->cycles += 1;
    }
    return ea;
}

static inline uint8_t rd_op8(konami_cpu_t *c, int am, uint16_t ea) {
    switch (am) {
        case AM_EA:  return rd8(c, ea);
        case AM_IMM: return fetch8(c);
        case AM_A:   return c->a;
        case AM_B:   return c->b;
        default:     return 0;
    }
}
static inline void wr_op8(konami_cpu_t *c, int am, uint16_t ea, uint8_t v) {
    switch (am) {
        case AM_EA: wr8(c, ea, v); break;
        case AM_A:  c->a = v; break;
        case AM_B:  c->b = v; break;
        default:    break;
    }
}
static inline uint16_t rd_op16(konami_cpu_t *c, int am, uint16_t ea) {
    switch (am) {
        case AM_EA:  return rd16(c, ea);
        case AM_IMM: return fetch16(c);
        case AM_D:   return get_d(c);
        default:     return 0;
    }
}
static inline void wr_op16(konami_cpu_t *c, int am, uint16_t ea, uint16_t v) {
    switch (am) {
        case AM_EA: wr16(c, ea, v); break;
        case AM_D:  set_d(c, v); break;
        default:    break;
    }
}

static void push_regs(konami_cpu_t *c, uint16_t *sp, uint8_t mask) {
    if (mask & 0x80u) { wr8(c, --(*sp), (uint8_t)c->pc); wr8(c, --(*sp), (uint8_t)(c->pc >> 8)); }
    if (mask & 0x40u) {
        uint16_t other = (sp == &c->s) ? c->u : c->s;
        wr8(c, --(*sp), (uint8_t)other); wr8(c, --(*sp), (uint8_t)(other >> 8));
    }
    if (mask & 0x20u) { wr8(c, --(*sp), (uint8_t)c->y); wr8(c, --(*sp), (uint8_t)(c->y >> 8)); }
    if (mask & 0x10u) { wr8(c, --(*sp), (uint8_t)c->x); wr8(c, --(*sp), (uint8_t)(c->x >> 8)); }
    if (mask & 0x08u) { wr8(c, --(*sp), c->dp); }
    if (mask & 0x04u) { wr8(c, --(*sp), c->b); }
    if (mask & 0x02u) { wr8(c, --(*sp), c->a); }
    if (mask & 0x01u) { wr8(c, --(*sp), c->cc); }
    if (sp == &c->s) c->nmi_armed = 1;
}

static void pull_regs(konami_cpu_t *c, uint16_t *sp, uint8_t mask) {
    if (mask & 0x01u) { c->cc = rd8(c, (*sp)++); }
    if (mask & 0x02u) { c->a  = rd8(c, (*sp)++); }
    if (mask & 0x04u) { c->b  = rd8(c, (*sp)++); }
    if (mask & 0x08u) { c->dp = rd8(c, (*sp)++); }
    if (mask & 0x10u) { uint8_t hi = rd8(c, (*sp)++), lo = rd8(c, (*sp)++); c->x = (uint16_t)((hi << 8) | lo); }
    if (mask & 0x20u) { uint8_t hi = rd8(c, (*sp)++), lo = rd8(c, (*sp)++); c->y = (uint16_t)((hi << 8) | lo); }
    if (mask & 0x40u) {
        uint8_t hi = rd8(c, (*sp)++), lo = rd8(c, (*sp)++);
        uint16_t v = (uint16_t)((hi << 8) | lo);
        if (sp == &c->s) c->u = v; else { c->s = v; c->nmi_armed = 1; }
    }
    if (mask & 0x80u) { uint8_t hi = rd8(c, (*sp)++), lo = rd8(c, (*sp)++); c->pc = (uint16_t)((hi << 8) | lo); }
    c->cycles += 1;
}

static uint16_t rd_exgtfr(const konami_cpu_t *c, uint8_t reg) {
    switch (reg & 7u) {
        case 0: return c->a;
        case 1: return c->b;
        case 2: return c->x;
        case 3: return c->y;
        case 4: return c->s;
        case 5: return c->u;
        default: return 0x00ffu;
    }
}
static void wr_exgtfr(konami_cpu_t *c, uint8_t reg, uint16_t v) {
    switch (reg & 7u) {
        case 0: c->a = (uint8_t)v; break;
        case 1: c->b = (uint8_t)v; break;
        case 2: c->x = v; break;
        case 3: c->y = v; break;
        case 4: c->s = v; c->nmi_armed = 1; break;
        case 5: c->u = v; break;
        default: break;
    }
}

static inline uint8_t rot_r8(konami_cpu_t *c, uint8_t v) {
    int nc = v & 1;
    v = (uint8_t)((v >> 1) | ((c->cc & KONAMI_CC_C) ? 0x80u : 0u));
    if (nc) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
    return v;
}
static inline uint32_t rot_l8(konami_cpu_t *c, uint8_t v) {
    int nc = (v & 0x80u) != 0;
    uint32_t nv = ((uint32_t)v << 1) | ((c->cc & KONAMI_CC_C) ? 1u : 0u);
    if (nc) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
    return nv;
}
static inline uint16_t rot_r16(konami_cpu_t *c, uint16_t v) {
    int nc = v & 1;
    v = (uint16_t)((v >> 1) | ((c->cc & KONAMI_CC_C) ? 0x8000u : 0u));
    if (nc) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
    return v;
}
static inline uint32_t rot_l16(konami_cpu_t *c, uint16_t v) {
    int nc = (v & 0x8000u) != 0;
    uint32_t nv = ((uint32_t)v << 1) | ((c->cc & KONAMI_CC_C) ? 1u : 0u);
    if (nc) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
    return nv;
}

void konami_init(konami_cpu_t *c, void *ctx,
                 konami_read_fn rd, konami_write_fn wr, konami_setline_fn sl) {
    memset(c, 0, sizeof(*c));
    c->ctx = ctx;
    c->read = rd;
    c->write = wr;
    c->set_lines = sl;
}

void konami_reset(konami_cpu_t *c) {
    c->a = c->b = c->dp = 0;
    c->x = c->y = c->u = c->s = 0;
    c->cc = KONAMI_CC_I | KONAMI_CC_F;
    c->nmi_armed = 0;
    c->nmi_asserted = 0;
    c->cycles = 0;
    c->pc = rd16(c, 0xfffeu);
}

void konami_set_irq(konami_cpu_t *c, int state)  { c->irq_line  = state ? 1u : 0u; }
void konami_set_firq(konami_cpu_t *c, int state) { c->firq_line = state ? 1u : 0u; }
void konami_set_nmi(konami_cpu_t *c, int state)  {
    uint8_t ns = state ? 1u : 0u;
    if (ns && !c->nmi_line && c->nmi_armed) c->nmi_asserted = 1u;
    c->nmi_line = ns;
}

static int take_interrupt(konami_cpu_t *c) {
    if (c->nmi_asserted) {
        c->nmi_asserted = 0;
        c->cc |= KONAMI_CC_E;
        push_regs(c, &c->s, 0xffu);
        c->cc |= KONAMI_CC_F | KONAMI_CC_I;
        c->pc = rd16(c, 0xfffcu);
        c->cycles += 4;
        return 1;
    }
    if (!(c->cc & KONAMI_CC_F) && c->firq_line) {
        c->cc &= (uint8_t)~KONAMI_CC_E;
        push_regs(c, &c->s, 0x81u);
        c->cc |= KONAMI_CC_F | KONAMI_CC_I;
        c->pc = rd16(c, 0xfff6u);
        c->cycles += 4;
        return 1;
    }
    if (!(c->cc & KONAMI_CC_I) && c->irq_line) {
        c->cc |= KONAMI_CC_E;
        push_regs(c, &c->s, 0xffu);
        c->cc |= KONAMI_CC_I;
        c->pc = rd16(c, 0xfff8u);
        c->cycles += 4;
        return 1;
    }
    return 0;
}

int konami_step(konami_cpu_t *c) {
    int start = c->cycles;
    if (take_interrupt(c))
        return c->cycles - start;

    uint8_t op = fetch8(c);
    uint16_t ea = 0;
    int am = AM_EA;

    /* Helper macros for 8-bit & 16-bit ALU ops */
    switch (op) {
        /* LEA */
        case 0x08: ea = decode_indexed(c); c->x = set_flags16(c, KONAMI_CC_Z, 0, ea, ea); c->cycles += 1; break;
        case 0x09: ea = decode_indexed(c); c->y = set_flags16(c, KONAMI_CC_Z, 0, ea, ea); c->cycles += 1; break;
        case 0x0a: ea = decode_indexed(c); c->u = ea; c->cycles += 1; break;
        case 0x0b: ea = decode_indexed(c); c->s = ea; c->nmi_armed = 1; c->cycles += 1; break;

        /* PSH / PUL */
        case 0x0c: { uint8_t m = fetch8(c); c->cycles += 2; push_regs(c, &c->s, m); break; }
        case 0x0d: { uint8_t m = fetch8(c); c->cycles += 2; push_regs(c, &c->u, m); break; }
        case 0x0e: { uint8_t m = fetch8(c); c->cycles += 2; pull_regs(c, &c->s, m); break; }
        case 0x0f: { uint8_t m = fetch8(c); c->cycles += 2; pull_regs(c, &c->u, m); break; }

        /* 8-bit LD, ADD, ADC, SUB, SBC, AND, BIT, EOR, OR, CMP */
        case 0x10: case 0x11: case 0x12: case 0x13: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            break;
        }
        case 0x14: case 0x15: case 0x16: case 0x17: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_H | KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, *r, v, (uint32_t)*r + v);
            break;
        }
        case 0x18: case 0x19: case 0x1a: case 0x1b: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            uint32_t res = (uint32_t)*r + v + ((c->cc & KONAMI_CC_C) ? 1u : 0u);
            *r = set_flags8(c, KONAMI_CC_H | KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, *r, v, res);
            break;
        }
        case 0x1c: case 0x1d: case 0x1e: case 0x1f: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, *r, v, (uint32_t)*r - v);
            break;
        }
        case 0x20: case 0x21: case 0x22: case 0x23: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            uint32_t res = (uint32_t)*r - v - ((c->cc & KONAMI_CC_C) ? 1u : 0u);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, *r, v, res);
            break;
        }
        case 0x24: case 0x25: case 0x26: case 0x27: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, (uint8_t)(*r & v), (uint8_t)(*r & v));
            break;
        }
        case 0x28: case 0x29: case 0x2a: case 0x2b: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, (uint8_t)(*r & v), (uint8_t)(*r & v));
            break;
        }
        case 0x2c: case 0x2d: case 0x2e: case 0x2f: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, (uint8_t)(*r ^ v), (uint8_t)(*r ^ v));
            break;
        }
        case 0x30: case 0x31: case 0x32: case 0x33: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            *r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, (uint8_t)(*r | v), (uint8_t)(*r | v));
            break;
        }
        case 0x34: case 0x35: case 0x36: case 0x37: {
            uint8_t *r = (op & 1) ? &c->b : &c->a;
            am = (op & 2) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, *r, v, (uint32_t)*r - v);
            break;
        }

        /* SETLINE */
        case 0x38: { uint8_t v = fetch8(c); if (c->set_lines) c->set_lines(c->ctx, v); break; }
        case 0x39: { ea = decode_indexed(c); uint8_t v = rd8(c, ea); if (c->set_lines) c->set_lines(c->ctx, v); break; }

        /* ST8 */
        case 0x3a: ea = decode_indexed(c); wr8(c, ea, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, c->a, c->a)); break;
        case 0x3b: ea = decode_indexed(c); wr8(c, ea, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, c->b, c->b)); break;

        /* ANDCC / ORCC / EXG / TFR */
        case 0x3c: c->cc &= fetch8(c); c->cycles += 1; break;
        case 0x3d: c->cc |= fetch8(c); c->cycles += 1; break;
        case 0x3e: {
            uint8_t p = fetch8(c);
            uint16_t r1 = rd_exgtfr(c, p & 0x0fu);
            uint16_t r2 = rd_exgtfr(c, p >> 4);
            wr_exgtfr(c, p & 0x0fu, r2);
            wr_exgtfr(c, p >> 4, r1);
            c->cycles += 3;
            break;
        }
        case 0x3f: {
            uint8_t p = fetch8(c);
            uint16_t r1 = rd_exgtfr(c, p & 0x0fu);
            wr_exgtfr(c, p >> 4, r1);
            c->cycles += 2;
            break;
        }

        /* 16-bit LD16 */
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45:
        case 0x46: case 0x47: case 0x48: case 0x49: {
            am = (op & 1) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            switch ((op - 0x40) >> 1) {
                case 0: set_d(c, v); break;
                case 1: c->x = v; break;
                case 2: c->y = v; break;
                case 3: c->u = v; break;
                case 4: c->s = v; c->nmi_armed = 1; break;
            }
            break;
        }

        /* 16-bit CMP16 */
        case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
        case 0x50: case 0x51: case 0x52: case 0x53: {
            am = (op & 1) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            uint16_t r = 0;
            switch ((op - 0x4a) >> 1) {
                case 0: r = get_d(c); break;
                case 1: r = c->x; break;
                case 2: r = c->y; break;
                case 3: r = c->u; break;
                case 4: r = c->s; break;
            }
            set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, r, v, (uint32_t)r - v);
            c->cycles += 1;
            break;
        }

        /* 16-bit ADD16 / SUB16 */
        case 0x54: case 0x55: {
            am = (op & 1) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            uint16_t d = get_d(c);
            set_d(c, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, d, v, (uint32_t)d + v));
            c->cycles += 1;
            break;
        }
        case 0x56: case 0x57: {
            am = (op & 1) ? AM_EA : AM_IMM;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            uint16_t d = get_d(c);
            set_d(c, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, d, v, (uint32_t)d - v));
            c->cycles += 1;
            break;
        }

        /* 16-bit ST16 */
        case 0x58: case 0x59: case 0x5a: case 0x5b: case 0x5c: {
            ea = decode_indexed(c);
            uint16_t v = 0;
            switch (op) {
                case 0x58: v = get_d(c); break;
                case 0x59: v = c->x; break;
                case 0x5a: v = c->y; break;
                case 0x5b: v = c->u; break;
                case 0x5c: v = c->s; break;
            }
            set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            wr16(c, ea, v);
            break;
        }

        /* Branches (short 0x60..67, 0x70..77; long 0x68..6f, 0x78..7f) */
        case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67:
        case 0x68: case 0x69: case 0x6a: case 0x6b: case 0x6c: case 0x6d: case 0x6e: case 0x6f:
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7a: case 0x7b: case 0x7c: case 0x7d: case 0x7e: case 0x7f: {
            int cond = 0;
            switch (op & 7u) {
                case 0: cond = 1; break;
                case 1: cond = cond_hi(c); break;
                case 2: cond = cond_cc(c); break;
                case 3: cond = cond_ne(c); break;
                case 4: cond = cond_vc(c); break;
                case 5: cond = cond_pl(c); break;
                case 6: cond = cond_ge(c); break;
                case 7: cond = cond_gt(c); break;
            }
            if (op & 0x10u) cond = !cond;
            if (op & 0x08u) {
                int16_t off = (int16_t)fetch16(c);
                c->cycles += 1;
                if (cond) { c->pc = (uint16_t)(c->pc + off); c->cycles += 1; }
            } else {
                int8_t off = (int8_t)fetch8(c);
                c->cycles += 1;
                if (cond) c->pc = (uint16_t)(c->pc + off);
            }
            break;
        }

        /* 8-bit unary: CLR, COM, NEG, INC, DEC */
        case 0x80: case 0x81: case 0x82:
            am = (op == 0x80) ? AM_A : (op == 0x81) ? AM_B : AM_EA;
            if (am == AM_EA) { ea = decode_indexed(c); (void)rd8(c, ea); }
            c->cycles += 1;
            wr_op8(c, am, ea, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, 0, 0));
            break;
        case 0x83: case 0x84: case 0x85: {
            am = (op == 0x83) ? AM_A : (op == 0x84) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = (uint8_t)~rd_op8(c, am, ea);
            c->cycles += 1;
            set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            c->cc |= KONAMI_CC_C;
            wr_op8(c, am, ea, v);
            break;
        }
        case 0x86: case 0x87: case 0x88: {
            am = (op == 0x86) ? AM_A : (op == 0x87) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            uint8_t r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, v, (uint32_t)0 - v);
            wr_op8(c, am, ea, r);
            break;
        }
        case 0x89: case 0x8a: case 0x8b: {
            am = (op == 0x89) ? AM_A : (op == 0x8a) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            uint8_t r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, 1, (uint32_t)v + 1);
            wr_op8(c, am, ea, r);
            break;
        }
        case 0x8c: case 0x8d: case 0x8e: {
            am = (op == 0x8c) ? AM_A : (op == 0x8d) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            uint8_t r = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, 1, (uint32_t)v - 1);
            wr_op8(c, am, ea, r);
            break;
        }

        /* RTS */
        case 0x8f:
            c->cycles += 1;
            pull_regs(c, &c->s, 0x80u);
            break;

        /* 8-bit TST, LSR, ROR, ASR, ASL, ROL */
        case 0x90: case 0x91: case 0x92: {
            am = (op == 0x90) ? AM_A : (op == 0x91) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            c->cycles += (am == AM_EA) ? 2 : 1;
            break;
        }
        case 0x93: case 0x94: case 0x95: {
            am = (op == 0x93) ? AM_A : (op == 0x94) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            wr_op8(c, am, ea, set_nz8(c, (uint8_t)(v >> 1)));
            break;
        }
        case 0x96: case 0x97: case 0x98: {
            am = (op == 0x96) ? AM_A : (op == 0x97) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            wr_op8(c, am, ea, set_nz8(c, rot_r8(c, v)));
            break;
        }
        case 0x99: case 0x9a: case 0x9b: {
            am = (op == 0x99) ? AM_A : (op == 0x9a) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            wr_op8(c, am, ea, set_nz8(c, (uint8_t)(((int8_t)v) >> 1)));
            break;
        }
        case 0x9c: case 0x9d: case 0x9e: {
            am = (op == 0x9c) ? AM_A : (op == 0x9d) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            wr_op8(c, am, ea, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, v, v, (uint32_t)v << 1));
            break;
        }

        /* RTI */
        case 0x9f:
            pull_regs(c, &c->s, 0x01u);
            pull_regs(c, &c->s, (c->cc & KONAMI_CC_E) ? 0xfeu : 0x80u);
            break;

        case 0xa0: case 0xa1: case 0xa2: {
            am = (op == 0xa0) ? AM_A : (op == 0xa1) ? AM_B : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint8_t v = rd_op8(c, am, ea);
            c->cycles += 1;
            uint32_t r = rot_l8(c, v);
            wr_op8(c, am, ea, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, v, r));
            break;
        }

        /* 16-bit memory shifts: LSR16, ROR16, ASR16, ASL16, ROL16 */
        case 0xa3: {
            ea = decode_indexed(c);
            uint16_t v = rd16(c, ea);
            c->cycles += 1;
            if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            wr16(c, ea, set_nz16(c, (uint16_t)(v >> 1)));
            break;
        }
        case 0xa4: {
            ea = decode_indexed(c);
            uint16_t v = rd16(c, ea);
            c->cycles += 1;
            wr16(c, ea, set_nz16(c, rot_r16(c, v)));
            break;
        }
        case 0xa5: {
            ea = decode_indexed(c);
            uint16_t v = rd16(c, ea);
            c->cycles += 1;
            if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            wr16(c, ea, set_nz16(c, (uint16_t)(((int16_t)v) >> 1)));
            break;
        }
        case 0xa6: {
            ea = decode_indexed(c);
            uint16_t v = rd16(c, ea);
            c->cycles += 1;
            wr16(c, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, v, v, (uint32_t)v << 1));
            break;
        }
        case 0xa7: {
            ea = decode_indexed(c);
            uint16_t v = rd16(c, ea);
            c->cycles += 1;
            uint32_t r = rot_l16(c, v);
            wr16(c, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, v, r));
            break;
        }

        /* JMP / JSR / BSR / LBSR */
        case 0xa8: c->pc = decode_indexed(c); break;
        case 0xa9: ea = decode_indexed(c); c->cycles += 1; push_regs(c, &c->s, 0x80u); c->pc = ea; break;
        case 0xaa: { int8_t off = (int8_t)fetch8(c); c->cycles += 2; push_regs(c, &c->s, 0x80u); c->pc = (uint16_t)(c->pc + off); break; }
        case 0xab: { int16_t off = (int16_t)fetch16(c); c->cycles += 3; push_regs(c, &c->s, 0x80u); c->pc = (uint16_t)(c->pc + off); break; }

        /* DECBJNZ / DECXJNZ / NOP */
        case 0xac: {
            c->b = set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, c->b, 1, (uint32_t)c->b - 1);
            c->cycles += 1;
            int8_t off = (int8_t)fetch8(c);
            c->cycles += 1;
            if (cond_ne(c)) c->pc = (uint16_t)(c->pc + off);
            break;
        }
        case 0xad: {
            c->x = set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, c->x, 1, (uint32_t)c->x - 1);
            c->cycles += 1;
            int8_t off = (int8_t)fetch8(c);
            c->cycles += 1;
            if (cond_ne(c)) c->pc = (uint16_t)(c->pc + off);
            break;
        }
        case 0xae: c->cycles += 1; break;

        /* ABX / DAA / SEX / MUL / LMUL / DIVX */
        case 0xb0: c->x = (uint16_t)(c->x + c->b); c->cycles += 2; break;
        case 0xb1: {
            uint8_t msn = c->a & 0xf0u, lsn = c->a & 0x0fu, cf = 0;
            if (lsn > 0x09u || (c->cc & KONAMI_CC_H)) cf |= 0x06u;
            if (msn > 0x80u && lsn > 0x09u) cf |= 0x60u;
            if (msn > 0x90u || (c->cc & KONAMI_CC_C)) cf |= 0x60u;
            uint16_t t = (uint16_t)c->a + cf;
            c->cc &= (uint8_t)~KONAMI_CC_V;
            if (t & 0x100u) c->cc |= KONAMI_CC_C;
            c->a = set_nz8(c, (uint8_t)t);
            c->cycles += 1;
            break;
        }
        case 0xb2:
            c->a = (c->b & 0x80u) ? 0xffu : 0x00u;
            set_nz16(c, get_d(c));
            c->cycles += 1;
            break;
        case 0xb3: {
            uint16_t r = (uint16_t)((uint16_t)c->a * (uint16_t)c->b);
            set_d(c, set_flags16(c, KONAMI_CC_Z, 0, r, r));
            if (r & 0x0080u) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            c->cycles += 10;
            break;
        }
        case 0xb4: {
            uint32_t r = (uint32_t)c->x * (uint32_t)c->y;
            c->x = (uint16_t)(r >> 16);
            c->y = (uint16_t)(r & 0xffffu);
            if (r == 0) c->cc |= KONAMI_CC_Z; else c->cc &= (uint8_t)~KONAMI_CC_Z;
            if (r & 0x8000u) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            c->cycles += 21;
            break;
        }
        case 0xb5: {
            uint16_t q = 0; uint8_t rem = 0;
            if (c->b != 0) { q = (uint16_t)(c->x / c->b); rem = (uint8_t)(c->x % c->b); }
            c->x = set_flags16(c, KONAMI_CC_Z, 0, q, q);
            c->b = rem;
            if (q & 0x0080u) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
            c->cycles += 10;
            break;
        }

        /* BMOVE / MOVE */
        case 0xb6:
            while (c->u != 0) {
                uint8_t v = rd8(c, c->y++);
                wr8(c, c->x++, v);
                c->u--;
            }
            break;
        case 0xb7: {
            uint8_t v = rd8(c, c->y++);
            wr8(c, c->x++, v);
            c->u--;
            break;
        }

        /* Multi-bit 16-bit shifts: LSRD, RORD, ASRD, ASLD, ROLD */
        case 0xb8: case 0xb9: case 0xba: case 0xbb: case 0xbc: case 0xbd:
        case 0xbe: case 0xbf: case 0xc0: case 0xc1: {
            uint8_t cnt;
            if ((op & 1) == 0) { cnt = fetch8(c); am = AM_D; }
            else               { ea = decode_indexed(c); am = AM_EA; cnt = c->a; }
            uint16_t v = rd_op16(c, am, ea);
            int kind = (op - 0xb8) >> 1;
            do {
                c->cycles += 1;
                switch (kind) {
                    case 0: /* LSRD */
                        if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
                        v = set_nz16(c, (uint16_t)(v >> 1));
                        break;
                    case 1: /* RORD */
                        v = set_nz16(c, rot_r16(c, v));
                        break;
                    case 2: /* ASRD */
                        if (v & 1) c->cc |= KONAMI_CC_C; else c->cc &= (uint8_t)~KONAMI_CC_C;
                        v = set_nz16(c, (uint16_t)(((int16_t)v) >> 1));
                        break;
                    case 3: /* ASLD */
                        v = set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, v, v, (uint32_t)v << 1);
                        break;
                    case 4: /* ROLD */ {
                        uint32_t r = rot_l16(c, v);
                        v = set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, v, r);
                        break;
                    }
                }
            } while (--cnt);
            wr_op16(c, am, ea, v);
            break;
        }

        /* 16-bit unary: CLR16, NEG16, INC16, DEC16, TST16 */
        case 0xc2: case 0xc3:
            am = (op == 0xc2) ? AM_D : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            c->cycles += 1;
            wr_op16(c, am, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, 0, 0));
            break;
        case 0xc4: case 0xc5: {
            am = (op == 0xc4) ? AM_D : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            c->cycles += 1;
            wr_op16(c, am, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, v, (uint32_t)0 - v));
            break;
        }
        case 0xc6: case 0xc7: {
            am = (op == 0xc6) ? AM_D : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            c->cycles += 1;
            wr_op16(c, am, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, 1, (uint32_t)v + 1));
            break;
        }
        case 0xc8: case 0xc9: {
            am = (op == 0xc8) ? AM_D : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            c->cycles += 1;
            wr_op16(c, am, ea, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, v, 1, (uint32_t)v - 1));
            break;
        }
        case 0xca: case 0xcb: {
            am = (op == 0xca) ? AM_D : AM_EA;
            if (am == AM_EA) ea = decode_indexed(c);
            uint16_t v = rd_op16(c, am, ea);
            set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V, 0, v, v);
            c->cycles += (am == AM_EA) ? 2 : 1;
            break;
        }

        /* ABS8 / ABS16 */
        case 0xcc: case 0xcd: {
            am = (op == 0xcc) ? AM_A : AM_B;
            uint8_t v = rd_op8(c, am, 0);
            uint32_t r = ((int8_t)v >= 0) ? (uint32_t)v : (uint32_t)(0 - v);
            wr_op8(c, am, 0, set_flags8(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, v, r));
            break;
        }
        case 0xce: {
            uint16_t v = get_d(c);
            uint32_t r = ((int16_t)v >= 0) ? (uint32_t)v : (uint32_t)(0 - v);
            set_d(c, set_flags16(c, KONAMI_CC_N | KONAMI_CC_Z | KONAMI_CC_V | KONAMI_CC_C, 0, v, r));
            break;
        }

        /* BSET / BSET2 */
        case 0xcf:
            while (c->u != 0) {
                c->cycles += 1;
                wr8(c, c->x++, c->a);
                c->u--;
            }
            break;
        case 0xd0:
            while (c->u != 0) {
                c->cycles += 1;
                wr8(c, c->x++, c->a);
                wr8(c, c->x++, c->b);
                c->u--;
            }
            break;

        default:
            /* Illegal opcode */
            c->cycles += 1;
            break;
    }

    return c->cycles - start;
}

int konami_run(konami_cpu_t *c, int budget) {
    int ran = 0;
    while (ran < budget) ran += konami_step(c);
    return ran;
}

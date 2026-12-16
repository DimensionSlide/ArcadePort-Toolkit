#include "arcadeport/i186.h"

#include <string.h>

/* Flag results for the shared ISA follow the 8086 silicon behavior recorded
   by the MIT-licensed SingleStepTests 8086 suite (8086_UNDEFINED_FLAGS.md),
   including the flags Intel left "undefined". 80186-only opcodes follow the
   Intel 80186 programmer's reference. No emulator source is copied. */

static uint8_t parity_even(uint8_t v) {
    v = (uint8_t)(v ^ (v >> 4));
    return (uint8_t)((0x9669u >> (v & 0x0f)) & 1u);
}

static void commit_flags(i186_t *c, uint16_t arith) {
    c->flags = (uint16_t)((c->flags & (I186_TF | I186_IF | I186_DF)) |
                          (arith & (I186_CF | I186_PF | I186_AF | I186_ZF | I186_SF | I186_OF)) |
                          I186_FLAG_FIXED);
}

static void flags_result(i186_t *c, uint32_t result, int width, int cf, int af, int of) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint16_t f = 0;
    result &= mask;
    if (cf) f |= I186_CF;
    if (af) f |= I186_AF;
    if (of) f |= I186_OF;
    if (result == 0) f |= I186_ZF;
    if (result & sign) f |= I186_SF;
    if (parity_even((uint8_t)result)) f |= I186_PF;
    commit_flags(c, f);
}

uint8_t i186_read(i186_t *c, uint32_t addr) {
    return c->bus->read(c->bus->ctx, addr & 0xfffffu);
}

void i186_write(i186_t *c, uint32_t addr, uint8_t value) {
    c->bus->write(c->bus->ctx, addr & 0xfffffu, value);
}

uint8_t i186_in(i186_t *c, uint16_t port) { return c->bus->in(c->bus->ctx, port); }
void i186_out(i186_t *c, uint16_t port, uint8_t value) { c->bus->out(c->bus->ctx, port, value); }

static uint8_t rd8(i186_t *c, uint16_t seg, uint16_t off) {
    return i186_read(c, ((uint32_t)seg << 4) + off);
}

static void wr8(i186_t *c, uint16_t seg, uint16_t off, uint8_t v) {
    i186_write(c, ((uint32_t)seg << 4) + off, v);
}

static uint16_t rd16(i186_t *c, uint16_t seg, uint16_t off) {
    uint8_t lo = rd8(c, seg, off);
    uint8_t hi = rd8(c, seg, (uint16_t)(off + 1));
    return (uint16_t)(lo | (hi << 8));
}

static void wr16(i186_t *c, uint16_t seg, uint16_t off, uint16_t v) {
    if (c->bus->write16 && off != 0xffff) {
        c->bus->write16(c->bus->ctx, (((uint32_t)seg << 4) + off) & 0xfffffu, v);
        return;
    }
    wr8(c, seg, off, (uint8_t)v);
    wr8(c, seg, (uint16_t)(off + 1), (uint8_t)(v >> 8));
}

static uint8_t fetch8(i186_t *c) {
    uint8_t v = rd8(c, c->cs, c->ip);
    c->ip = (uint16_t)(c->ip + 1);
    return v;
}

static uint16_t fetch16(i186_t *c) {
    uint8_t lo = fetch8(c);
    uint8_t hi = fetch8(c);
    return (uint16_t)(lo | (hi << 8));
}

static uint16_t *r16p(i186_t *c, int r) {
    switch (r & 7) {
    case 0: return &c->ax;
    case 1: return &c->cx;
    case 2: return &c->dx;
    case 3: return &c->bx;
    case 4: return &c->sp;
    case 5: return &c->bp;
    case 6: return &c->si;
    default: return &c->di;
    }
}

static uint16_t get16(i186_t *c, int r) { return *r16p(c, r); }
static void set16(i186_t *c, int r, uint16_t v) { *r16p(c, r) = v; }

static uint8_t get8(i186_t *c, int r) {
    uint16_t v = get16(c, r & 3);
    return (r & 4) ? (uint8_t)(v >> 8) : (uint8_t)v;
}

static void set8(i186_t *c, int r, uint8_t v) {
    uint16_t *p = r16p(c, r & 3);
    if (r & 4) *p = (uint16_t)((*p & 0x00ff) | (v << 8));
    else *p = (uint16_t)((*p & 0xff00) | v);
}

static uint16_t *segp(i186_t *c, int s) {
    switch (s & 3) {
    case 0: return &c->es;
    case 1: return &c->cs;
    case 2: return &c->ss;
    default: return &c->ds;
    }
}

static void push16(i186_t *c, uint16_t v) {
    c->sp = (uint16_t)(c->sp - 2);
    wr16(c, c->ss, c->sp, v);
}

static uint16_t pop16(i186_t *c) {
    uint16_t v = rd16(c, c->ss, c->sp);
    c->sp = (uint16_t)(c->sp + 2);
    return v;
}

static void interrupt(i186_t *c, int n) {
    uint16_t off = rd16(c, 0, (uint16_t)(n * 4));
    uint16_t seg = rd16(c, 0, (uint16_t)(n * 4 + 2));
    push16(c, c->flags);
    push16(c, c->cs);
    push16(c, c->ip);
    c->flags = (uint16_t)(c->flags & ~(I186_IF | I186_TF));
    c->flags = (uint16_t)((c->flags & ~0xF002u) | I186_FLAG_FIXED);
    c->cs = seg;
    c->ip = off;
}

void i186_reset(i186_t *c) {
    const i186_bus *bus = c->bus;
    memset(c, 0, sizeof(*c));
    c->bus = bus;
    c->cs = 0xffff;
    c->flags = I186_FLAG_FIXED;
}

typedef struct ea {
    int is_reg;
    int reg;
    int rm;
    uint16_t seg;
    uint16_t off;
} ea_t;

static int load_ea(i186_t *c, ea_t *ea, int ovr) {
    uint8_t b = fetch8(c);
    int mod = b >> 6;
    int reg = (b >> 3) & 7;
    int rm = b & 7;
    ea->reg = reg;
    ea->rm = rm;
    if (mod == 3) {
        ea->is_reg = 1;
        return reg;
    }
    ea->is_reg = 0;
    uint16_t base = 0;
    int seg = 3; /* DS */
    switch (rm) {
    case 0: base = (uint16_t)(c->bx + c->si); break;
    case 1: base = (uint16_t)(c->bx + c->di); break;
    case 2: base = (uint16_t)(c->bp + c->si); seg = 2; break;
    case 3: base = (uint16_t)(c->bp + c->di); seg = 2; break;
    case 4: base = c->si; break;
    case 5: base = c->di; break;
    case 6:
        if (mod == 0) base = fetch16(c);
        else { base = c->bp; seg = 2; }
        break;
    default: base = c->bx; break;
    }
    if (mod == 1) base = (uint16_t)(base + (int8_t)fetch8(c));
    else if (mod == 2) base = (uint16_t)(base + fetch16(c));
    if (ovr >= 0) seg = ovr;
    ea->seg = *segp(c, seg);
    ea->off = base;
    return reg;
}

static uint16_t ea_r16(i186_t *c, const ea_t *ea) {
    return ea->is_reg ? get16(c, ea->rm) : rd16(c, ea->seg, ea->off);
}
static uint8_t ea_r8(i186_t *c, const ea_t *ea) {
    return ea->is_reg ? get8(c, ea->rm) : rd8(c, ea->seg, ea->off);
}
static void ea_w16(i186_t *c, const ea_t *ea, uint16_t v) {
    if (ea->is_reg) set16(c, ea->rm, v);
    else wr16(c, ea->seg, ea->off, v);
}
static void ea_w8(i186_t *c, const ea_t *ea, uint8_t v) {
    if (ea->is_reg) set8(c, ea->rm, v);
    else wr8(c, ea->seg, ea->off, v);
}

static void logic_flags(i186_t *c, uint32_t result, int width) {
    flags_result(c, result, width, 0, 0, 0);
}

static void add_flags(i186_t *c, uint32_t a, uint32_t b, int carry, int width, int store, int is8, void *dst) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t sum = a + b + (unsigned)carry;
    uint32_t res = sum & mask;
    int cf = sum > mask;
    int af = ((a & 0x0f) + (b & 0x0f) + (unsigned)carry) > 0x0f;
    int of = ((~(a ^ b) & (a ^ res)) & sign) != 0;
    if (store) {
        if (is8) ea_w8(c, dst, (uint8_t)res);
        else ea_w16(c, dst, (uint16_t)res);
    }
    flags_result(c, res, width, cf, af, of);
}

static void sub_flags(i186_t *c, uint32_t a, uint32_t b, int borrow, int width, int store, int is8, void *dst) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t res = (a - b - (unsigned)borrow) & mask;
    int cf = a < b + (unsigned)borrow;
    int af = ((a ^ b ^ res) & 0x10) != 0;
    int of = ((a ^ b) & (a ^ res) & sign) != 0;
    if (store) {
        if (is8) ea_w8(c, dst, (uint8_t)res);
        else ea_w16(c, dst, (uint16_t)res);
    }
    flags_result(c, res, width, cf, af, of);
}

static uint16_t sub_flags_raw(uint32_t a, uint32_t b, int width) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t res = (a - b) & mask;
    uint16_t f = 0;
    if (a < b) f |= I186_CF;
    if ((a ^ b ^ res) & 0x10) f |= I186_AF;
    if (res == 0) f |= I186_ZF;
    if (res & sign) f |= I186_SF;
    if (((a ^ b) & (a ^ res) & sign) != 0) f |= I186_OF;
    if (parity_even((uint8_t)res)) f |= I186_PF;
    return f;
}

/* Successful DIV/IDIV flag behavior from the 8086 microcode, as recorded
   with the SingleStepTests 8086 suite. */
static int do_div(i186_t *c, int width, int is_signed, int rep, uint32_t divisor) {
    uint32_t radix = 1u << width;
    uint32_t sign = radix >> 1;
    uint32_t dividend = width == 8 ? c->ax : ((uint32_t)c->dx << 16) | c->ax;
    int dividend_neg = 0, divisor_neg = 0;
    uint32_t remainder, quotient, flag_lhs;
    uint16_t flags;
    int bit;
    if (is_signed) {
        dividend_neg = (dividend & (1u << (2 * width - 1))) != 0;
        divisor_neg = (divisor & sign) != 0;
        if (dividend_neg) dividend = (radix * radix - dividend) & (radix * radix - 1);
        if (divisor_neg) divisor = (radix - divisor) & (radix - 1);
    }
    remainder = dividend >> width;
    flag_lhs = remainder;
    if (remainder >= divisor) {
        commit_flags(c, sub_flags_raw(flag_lhs, divisor, width));
        interrupt(c, 0);
        return 1;
    }
    quotient = 0;
    for (bit = width - 1; bit >= 0; bit--) {
        uint32_t trial = 2u * remainder + ((dividend >> bit) & 1u);
        if (trial < radix) flag_lhs = trial;
        quotient <<= 1;
        if (trial >= divisor) {
            remainder = trial - divisor;
            quotient |= 1u;
        } else {
            remainder = trial;
        }
    }
    flags = (uint16_t)(sub_flags_raw(flag_lhs, divisor, width) & ~I186_CF);
    if (quotient < sign) flags |= I186_CF;
    if (is_signed) {
        if (quotient >= sign) {
            commit_flags(c, flags);
            interrupt(c, 0);
            return 1;
        }
        flags = (uint16_t)(flags & ~(I186_CF | I186_OF));
        if (dividend_neg ^ divisor_neg ^ (rep != 0)) quotient = (uint32_t)((~quotient + 1) & (radix - 1));
        if (dividend_neg) remainder = (uint32_t)((~remainder + 1) & (radix - 1));
    }
    if (!(quotient & 1u) || remainder != 0) flags = (uint16_t)(flags & ~I186_ZF);
    else flags |= I186_ZF;
    commit_flags(c, flags);
    if (width == 8) c->ax = (uint16_t)((remainder << 8) | (quotient & 0xff));
    else {
        c->ax = (uint16_t)quotient;
        c->dx = (uint16_t)remainder;
    }
    return 0;
}

static void do_mul(i186_t *c, int width, int is_signed, uint32_t src) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t acc = width == 8 ? (c->ax & 0xff) : c->ax;
    uint32_t prod;
    uint32_t lo, hi, t;
    int cf;
    if (is_signed) {
        int32_t as = width == 8 ? (int8_t)acc : (int16_t)acc;
        int32_t bs = width == 8 ? (int8_t)src : (int16_t)src;
        prod = (uint32_t)(as * bs);
    } else {
        prod = acc * src;
    }
    lo = prod & mask;
    hi = (prod >> width) & mask;
    if (width == 8) c->ax = (uint16_t)((hi << 8) | lo);
    else { c->ax = (uint16_t)lo; c->dx = (uint16_t)hi; }
    if (!is_signed) {
        cf = hi != 0;
        {
            uint16_t f = 0;
            if (hi == 0) f |= I186_ZF;
            if (hi & sign) f |= I186_SF;
            if (parity_even((uint8_t)hi)) f |= I186_PF;
            if (cf) f |= I186_CF | I186_OF;
            commit_flags(c, f);
        }
        return;
    }
    cf = hi != ((lo & sign) ? mask : 0);
    t = (hi + ((lo & sign) ? 1u : 0u)) & mask;
    {
        uint16_t f = 0;
        if (t == 0) f |= I186_ZF;
        if (t & sign) f |= I186_SF;
        if (parity_even((uint8_t)t)) f |= I186_PF;
        if ((lo & sign) && (hi & 0x0f) == 0x0f) f |= I186_AF;
        if (cf) f |= I186_CF | I186_OF;
        commit_flags(c, f);
    }
}

static void do_imul_imm(i186_t *c, int dst, uint32_t src, int32_t imm) {
    int32_t prod = (int16_t)src * imm;
    uint16_t lo = (uint16_t)prod;
    int of = prod != (int16_t)lo;
    set16(c, dst, lo);
    flags_result(c, lo, 16, of, 0, of);
}

static int rep_step(int rep, uint16_t cx, int zf, int checking) {
    if (!rep) return 0;
    if (cx == 0) return 0;
    if (checking) {
        if (rep == 1 && !zf) return 0;
        if (rep == 2 && zf) return 0;
    }
    return 1;
}

static void string_delta(i186_t *c, uint16_t *reg, int word) {
    int step = word ? 2 : 1;
    if (c->flags & I186_DF) *reg = (uint16_t)(*reg - step);
    else *reg = (uint16_t)(*reg + step);
}

static uint16_t data_seg(i186_t *c, int ovr) {
    if (ovr >= 0) return *segp(c, ovr);
    return c->ds;
}

static void movs(i186_t *c, int word, int rep, int ovr) {
    uint16_t seg = data_seg(c, ovr);
    if (rep && c->cx == 0) return;
    do {
        if (word) wr16(c, c->es, c->di, rd16(c, seg, c->si));
        else wr8(c, c->es, c->di, rd8(c, seg, c->si));
        string_delta(c, &c->si, word);
        string_delta(c, &c->di, word);
        if (rep) c->cx--;
    } while (rep && c->cx != 0);
}

static void cmps(i186_t *c, int word, int rep, int ovr) {
    uint16_t seg = data_seg(c, ovr);
    if (rep && c->cx == 0) return;
    do {
        uint32_t a, b;
        if (word) { a = rd16(c, seg, c->si); b = rd16(c, c->es, c->di); }
        else { a = rd8(c, seg, c->si); b = rd8(c, c->es, c->di); }
        sub_flags(c, a, b, 0, word ? 16 : 8, 0, 0, NULL);
        string_delta(c, &c->si, word);
        string_delta(c, &c->di, word);
        if (rep) c->cx--;
    } while (rep_step(rep, c->cx, (c->flags & I186_ZF) != 0, 1));
}

static void scas(i186_t *c, int word, int rep) {
    if (rep && c->cx == 0) return;
    do {
        uint32_t a = word ? c->ax : (c->ax & 0xff);
        uint32_t b = word ? rd16(c, c->es, c->di) : rd8(c, c->es, c->di);
        sub_flags(c, a, b, 0, word ? 16 : 8, 0, 0, NULL);
        string_delta(c, &c->di, word);
        if (rep) c->cx--;
    } while (rep_step(rep, c->cx, (c->flags & I186_ZF) != 0, 1));
}

static void stos(i186_t *c, int word, int rep) {
    if (rep && c->cx == 0) return;
    do {
        if (word) wr16(c, c->es, c->di, c->ax);
        else wr8(c, c->es, c->di, (uint8_t)c->ax);
        string_delta(c, &c->di, word);
        if (rep) c->cx--;
    } while (rep && c->cx != 0);
}

static void lods(i186_t *c, int word, int rep, int ovr) {
    uint16_t seg = data_seg(c, ovr);
    if (rep && c->cx == 0) return;
    do {
        if (word) c->ax = rd16(c, seg, c->si);
        else c->ax = (uint16_t)((c->ax & 0xff00) | rd8(c, seg, c->si));
        string_delta(c, &c->si, word);
        if (rep) c->cx--;
    } while (rep && c->cx != 0);
}

static void ins(i186_t *c, int word, int rep) {
    if (rep && c->cx == 0) return;
    do {
        if (word) {
            uint8_t lo = i186_in(c, c->dx);
            uint8_t hi = i186_in(c, (uint16_t)(c->dx + 1));
            wr16(c, c->es, c->di, (uint16_t)(lo | (hi << 8)));
        } else {
            wr8(c, c->es, c->di, i186_in(c, c->dx));
        }
        string_delta(c, &c->di, word);
        if (rep) c->cx--;
    } while (rep && c->cx != 0);
}

static void out_word(i186_t *c, uint16_t port, uint16_t v) {
    if (c->bus->out16) { c->bus->out16(c->bus->ctx, port, v, 2); return; }
    i186_out(c, port, (uint8_t)v);
    i186_out(c, (uint16_t)(port + 1), (uint8_t)(v >> 8));
}

static void out_byte_ax(i186_t *c, uint16_t port) {
    if (c->bus->out16) { c->bus->out16(c->bus->ctx, port, c->ax, 1); return; }
    i186_out(c, port, (uint8_t)c->ax);
}

static void outs(i186_t *c, int word, int rep, int ovr) {
    uint16_t seg = data_seg(c, ovr);
    if (rep && c->cx == 0) return;
    do {
        if (word) {
            uint16_t v = rd16(c, seg, c->si);
            out_word(c, c->dx, v);
        } else {
            i186_out(c, c->dx, rd8(c, seg, c->si));
        }
        string_delta(c, &c->si, word);
        if (rep) c->cx--;
    } while (rep && c->cx != 0);
}

static void shift_once(uint32_t *v, uint16_t *cf, int op, int width) {
    uint32_t mask = width == 16 ? 0xffffu : 0xffu;
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t old = *v & mask;
    uint32_t bit;
    switch (op) {
    case 0: /* ROL */
        bit = (old & sign) ? 1u : 0u;
        *v = ((old << 1) | bit) & mask;
        *cf = bit;
        break;
    case 1: /* ROR */
        bit = old & 1u;
        *v = ((old >> 1) | (bit ? sign : 0)) & mask;
        *cf = bit;
        break;
    case 2: { /* RCL */
        bit = (old & sign) ? 1u : 0u;
        *v = ((old << 1) | (*cf ? 1u : 0u)) & mask;
        *cf = bit;
        break;
    }
    case 3: { /* RCR */
        bit = old & 1u;
        *v = ((old >> 1) | (*cf ? sign : 0)) & mask;
        *cf = bit;
        break;
    }
    case 4: /* SHL */
    case 6: /* SETMO handled elsewhere */
        *cf = (old & sign) ? 1u : 0u;
        *v = (old << 1) & mask;
        break;
    case 5: /* SHR */
        *cf = old & 1u;
        *v = old >> 1;
        break;
    default: /* SAR */
        *cf = old & 1u;
        *v = (old >> 1) | (old & sign);
        break;
    }
}

/* Rotate path that preserves SZP and AF. */
static void do_rotate(i186_t *c, ea_t *ea, int op, int width, unsigned count) {
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t v = width == 16 ? ea_r16(c, ea) : ea_r8(c, ea);
    uint16_t cf = (c->flags & I186_CF) ? 1u : 0u;
    uint16_t keep = (uint16_t)(c->flags & (I186_SF | I186_ZF | I186_PF | I186_AF));
    int of = (c->flags & I186_OF) != 0;
    unsigned n;
    if (count == 0) return;
    for (n = 0; n < count; n++) {
        shift_once(&v, &cf, op, width);
        if (op == 0 || op == 2) of = ((v & sign) != 0) ^ (cf != 0);
        else of = ((v & sign) != 0) ^ ((v & (sign >> 1)) != 0);
    }
    if (width == 16) ea_w16(c, ea, (uint16_t)v);
    else ea_w8(c, ea, (uint8_t)v);
    commit_flags(c, (uint16_t)(keep | (cf ? I186_CF : 0) | (of ? I186_OF : 0)));
}

static void do_shl(i186_t *c, ea_t *ea, int width, unsigned count) {
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t v = width == 16 ? ea_r16(c, ea) : ea_r8(c, ea);
    uint16_t cf = (c->flags & I186_CF) ? 1u : 0u;
    int of = (c->flags & I186_OF) != 0;
    int af = (c->flags & I186_AF) != 0;
    unsigned n;
    if (count == 0) return;
    for (n = 0; n < count; n++) {
        uint32_t before = v;
        cf = (before & sign) ? 1u : 0u;
        v = width == 16 ? ((before << 1) & 0xffffu) : ((before << 1) & 0xffu);
        of = ((before & sign) != 0) ^ ((v & sign) != 0);
        af = ((before & 0x0f) << 1) > 0x0f;
    }
    if (width == 16) ea_w16(c, ea, (uint16_t)v);
    else ea_w8(c, ea, (uint8_t)v);
    flags_result(c, v, width, cf, af, of);
}

static void do_shr(i186_t *c, ea_t *ea, int width, unsigned count) {
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t v = width == 16 ? ea_r16(c, ea) : ea_r8(c, ea);
    uint16_t cf = (c->flags & I186_CF) ? 1u : 0u;
    int of = 0;
    unsigned n;
    if (count == 0) return;
    of = (v & sign) != 0;
    for (n = 0; n < count; n++) {
        cf = v & 1u;
        v >>= 1;
        if (n > 0) of = 0;
    }
    if (width == 16) ea_w16(c, ea, (uint16_t)v);
    else ea_w8(c, ea, (uint8_t)v);
    flags_result(c, v, width, cf, 0, of);
}

static void do_sar(i186_t *c, ea_t *ea, int width, unsigned count) {
    uint32_t sign = width == 16 ? 0x8000u : 0x80u;
    uint32_t v = width == 16 ? ea_r16(c, ea) : ea_r8(c, ea);
    uint16_t cf = (c->flags & I186_CF) ? 1u : 0u;
    unsigned n;
    if (count == 0) return;
    for (n = 0; n < count; n++) {
        cf = v & 1u;
        v = (v >> 1) | (v & sign);
    }
    if (width == 16) ea_w16(c, ea, (uint16_t)v);
    else ea_w8(c, ea, (uint8_t)v);
    flags_result(c, v, width, cf, 0, 0);
}

static void do_setmo(i186_t *c, ea_t *ea, int width) {
    uint32_t v = width == 16 ? 0xffffu : 0xffu;
    if (width == 16) ea_w16(c, ea, (uint16_t)v);
    else ea_w8(c, ea, (uint8_t)v);
    flags_result(c, v, width, 0, 0, 0);
}

static void grp_shift(i186_t *c, int width, unsigned count, int ovr, int from_imm) {
    ea_t ea;
    int reg = load_ea(c, &ea, ovr);
    if (from_imm) count = (unsigned)fetch8(c) & 31u;
    else count &= 255u;
    if (count == 0) return;
    if (reg == 6) {
        do_setmo(c, &ea, width);
        return;
    }
    if (reg <= 3) do_rotate(c, &ea, reg, width, count);
    else if (reg == 4) do_shl(c, &ea, width, count);
    else if (reg == 5) do_shr(c, &ea, width, count);
    else do_sar(c, &ea, width, count);
}

static void alu_op(i186_t *c, int op, uint32_t dst, uint32_t src, int width, int store, int is8, ea_t *ea) {
    int carry = (c->flags & I186_CF) ? 1 : 0;
    switch (op & 7) {
    case 0: add_flags(c, dst, src, 0, width, store, is8, ea); break;
    case 1: /* OR */
        if (store) { if (is8) ea_w8(c, ea, (uint8_t)(dst | src)); else ea_w16(c, ea, (uint16_t)(dst | src)); }
        logic_flags(c, dst | src, width);
        break;
    case 2: add_flags(c, dst, src, carry, width, store, is8, ea); break;
    case 3: sub_flags(c, dst, src, carry, width, store, is8, ea); break;
    case 4: /* AND */
        if (store) { if (is8) ea_w8(c, ea, (uint8_t)(dst & src)); else ea_w16(c, ea, (uint16_t)(dst & src)); }
        logic_flags(c, dst & src, width);
        break;
    case 5: sub_flags(c, dst, src, 0, width, store, is8, ea); break;
    case 6: /* XOR */
        if (store) { if (is8) ea_w8(c, ea, (uint8_t)(dst ^ src)); else ea_w16(c, ea, (uint16_t)(dst ^ src)); }
        logic_flags(c, dst ^ src, width);
        break;
    default: /* CMP */
        sub_flags(c, dst, src, 0, width, 0, is8, ea);
        break;
    }
}

static void daa(i186_t *c) {
    uint8_t old = (uint8_t)c->ax;
    uint8_t al = old;
    int cf = (c->flags & I186_CF) != 0;
    int af = 0;
    if ((c->flags & I186_AF) || (al & 0x0f) > 9) {
        al = (uint8_t)(al + 6);
        af = 1;
        if (old > 0xf9) cf = 1;
    }
    if ((c->flags & I186_CF) || old > 0x99) {
        al = (uint8_t)(al + 0x60);
        cf = 1;
    }
    c->ax = (uint16_t)((c->ax & 0xff00) | al);
    flags_result(c, al, 8, cf, af, ((~old) & al & 0x80) != 0);
}

static void das(i186_t *c) {
    uint8_t old = (uint8_t)c->ax;
    uint8_t al = old;
    int cf = (c->flags & I186_CF) != 0;
    int af = 0;
    if ((c->flags & I186_AF) || (al & 0x0f) > 9) {
        al = (uint8_t)(al - 6);
        af = 1;
    }
    if ((c->flags & I186_CF) || old > 0x99) {
        al = (uint8_t)(al - 0x60);
        cf = 1;
    }
    c->ax = (uint16_t)((c->ax & 0xff00) | al);
    flags_result(c, al, 8, cf, af, (old & ~al & 0x80) != 0);
}

static void aaa(i186_t *c) {
    uint8_t old = (uint8_t)c->ax;
    uint8_t al = old;
    int adj = (al & 0x0f) > 9 || (c->flags & I186_AF);
    if (adj) al = (uint8_t)(al + 6);
    flags_result(c, al, 8, adj, adj, ((~old) & al & 0x80) != 0);
    if (adj) c->ax = (uint16_t)(c->ax + 0x100);
    c->ax = (uint16_t)((c->ax & 0xff00) | (al & 0x0f));
}

static void aas(i186_t *c) {
    uint8_t old = (uint8_t)c->ax;
    uint8_t al = old;
    int adj = (al & 0x0f) > 9 || (c->flags & I186_AF);
    if (adj) al = (uint8_t)(al - 6);
    flags_result(c, al, 8, adj, adj, (old & ~al & 0x80) != 0);
    if (adj) c->ax = (uint16_t)(c->ax - 0x100);
    c->ax = (uint16_t)((c->ax & 0xff00) | (al & 0x0f));
}

static void aam(i186_t *c, uint8_t base) {
    if (base == 0) {
        commit_flags(c, 0);
        interrupt(c, 0);
        return;
    }
    uint8_t al = (uint8_t)c->ax;
    uint8_t ah = (uint8_t)(al / base);
    uint8_t nl = (uint8_t)(al % base);
    c->ax = (uint16_t)((ah << 8) | nl);
    flags_result(c, nl, 8, 0, 0, 0);
}

static void aad(i186_t *c, uint8_t base) {
    uint8_t al = (uint8_t)c->ax;
    uint8_t ah = (uint8_t)(c->ax >> 8);
    uint8_t prod = (uint8_t)(ah * base);
    uint16_t sum = (uint16_t)(al + prod);
    c->ax = (uint16_t)(sum & 0xff);
    flags_result(c, sum & 0xff, 8, sum > 0xff, ((al & 0x0f) + (prod & 0x0f)) > 0x0f,
                 ((~(al ^ prod) & (al ^ (sum & 0xff)) & 0x80) != 0));
}

static void pusha(i186_t *c) {
    uint16_t sp = c->sp;
    push16(c, c->ax);
    push16(c, c->cx);
    push16(c, c->dx);
    push16(c, c->bx);
    push16(c, sp);
    push16(c, c->bp);
    push16(c, c->si);
    push16(c, c->di);
}

static void popa(i186_t *c) {
    c->di = pop16(c);
    c->si = pop16(c);
    c->bp = pop16(c);
    pop16(c);
    c->bx = pop16(c);
    c->dx = pop16(c);
    c->cx = pop16(c);
    c->ax = pop16(c);
}

static void enter(i186_t *c, uint16_t alloc, uint8_t level) {
    uint16_t frame;
    int i;
    level = (uint8_t)(level & 0x1f);
    push16(c, c->bp);
    frame = c->sp;
    if (level > 0) {
        for (i = 1; i < level; i++) {
            c->bp = (uint16_t)(c->bp - 2);
            push16(c, rd16(c, c->ss, c->bp));
        }
        push16(c, frame);
    }
    c->bp = frame;
    c->sp = (uint16_t)(c->sp - alloc);
}

static void leave(i186_t *c) {
    c->sp = c->bp;
    c->bp = pop16(c);
}

static void bound(i186_t *c, int reg, const ea_t *ea) {
    int16_t v = (int16_t)get16(c, reg);
    int16_t lo = (int16_t)rd16(c, ea->seg, ea->off);
    int16_t hi = (int16_t)rd16(c, ea->seg, (uint16_t)(ea->off + 2));
    if (v < lo || v > hi) interrupt(c, 5);
}

static void rel_jump(i186_t *c, int taken, int8_t disp) {
    if (taken) c->ip = (uint16_t)(c->ip + disp);
}

static int cond(const i186_t *c, int cc) {
    int z = (c->flags & I186_ZF) != 0;
    int cy = (c->flags & I186_CF) != 0;
    int s = (c->flags & I186_SF) != 0;
    int o = (c->flags & I186_OF) != 0;
    int p = (c->flags & I186_PF) != 0;
    switch (cc & 0xf) {
    case 0: return o;
    case 1: return !o;
    case 2: return cy;
    case 3: return !cy;
    case 4: return z;
    case 5: return !z;
    case 6: return cy || z;
    case 7: return !cy && !z;
    case 8: return s;
    case 9: return !s;
    case 0xa: return p;
    case 0xb: return !p;
    case 0xc: return s != o;
    case 0xd: return s == o;
    case 0xe: return z || (s != o);
    default: return !z && (s == o);
    }
}

static void grp_ff(i186_t *c, int ovr) {
    ea_t ea;
    int reg = load_ea(c, &ea, ovr);
    uint16_t v;
    if (reg == 0 || reg == 1) {
        v = ea_r16(c, &ea);
        if (reg == 0) {
            uint16_t r = (uint16_t)(v + 1);
            ea_w16(c, &ea, r);
            flags_result(c, r, 16, (c->flags & I186_CF) != 0,
                         (v & 0x0f) == 0x0f, v == 0x7fff);
        } else {
            uint16_t r = (uint16_t)(v - 1);
            ea_w16(c, &ea, r);
            flags_result(c, r, 16, (c->flags & I186_CF) != 0,
                         (v & 0x0f) == 0, v == 0x8000);
        }
        return;
    }
    if (reg == 2) {
        v = ea_r16(c, &ea);
        push16(c, c->ip);
        c->ip = v;
        return;
    }
    if (reg == 3) {
        uint16_t off = rd16(c, ea.seg, ea.off);
        uint16_t seg = rd16(c, ea.seg, (uint16_t)(ea.off + 2));
        push16(c, c->cs);
        push16(c, c->ip);
        c->ip = off;
        c->cs = seg;
        return;
    }
    if (reg == 4) { c->ip = ea_r16(c, &ea); return; }
    if (reg == 5) {
        uint16_t off = rd16(c, ea.seg, ea.off);
        uint16_t seg = rd16(c, ea.seg, (uint16_t)(ea.off + 2));
        c->ip = off;
        c->cs = seg;
        return;
    }
    if (reg >= 6) push16(c, ea_r16(c, &ea));
}

static void grp_fe(i186_t *c, int ovr) {
    ea_t ea;
    int reg = load_ea(c, &ea, ovr);
    uint8_t v = ea_r8(c, &ea);
    if (reg == 0) {
        uint8_t r = (uint8_t)(v + 1);
        ea_w8(c, &ea, r);
        flags_result(c, r, 8, (c->flags & I186_CF) != 0, (v & 0x0f) == 0x0f, v == 0x7f);
    } else if (reg == 1) {
        uint8_t r = (uint8_t)(v - 1);
        ea_w8(c, &ea, r);
        flags_result(c, r, 8, (c->flags & I186_CF) != 0, (v & 0x0f) == 0, v == 0x80);
    }
}

static void grp_f6(i186_t *c, int word, int ovr, int rep) {
    ea_t ea;
    int reg = load_ea(c, &ea, ovr);
    if (reg <= 1) {
        uint32_t imm = word ? fetch16(c) : fetch8(c);
        uint32_t dst = word ? ea_r16(c, &ea) : ea_r8(c, &ea);
        logic_flags(c, dst & imm, word ? 16 : 8);
        return;
    }
    if (reg == 2) {
        if (word) ea_w16(c, &ea, (uint16_t)~ea_r16(c, &ea));
        else ea_w8(c, &ea, (uint8_t)~ea_r8(c, &ea));
        return;
    }
    if (reg == 3) {
        if (word) {
            uint16_t v = ea_r16(c, &ea);
            sub_flags(c, 0, v, 0, 16, 1, 0, &ea);
        } else {
            uint8_t v = ea_r8(c, &ea);
            sub_flags(c, 0, v, 0, 8, 1, 1, &ea);
        }
        return;
    }
    if (reg == 4 || reg == 5) {
        uint32_t src = word ? ea_r16(c, &ea) : ea_r8(c, &ea);
        do_mul(c, word ? 16 : 8, reg == 5, src);
        return;
    }
    {
        uint32_t src = word ? ea_r16(c, &ea) : ea_r8(c, &ea);
        do_div(c, word ? 16 : 8, reg == 7, rep, src);
    }
}

static void alu_rm(i186_t *c, int op, int dir, int word, int ovr) {
    ea_t ea;
    load_ea(c, &ea, ovr);
    if (word) {
        uint16_t rm = ea_r16(c, &ea);
        uint16_t reg = get16(c, ea.reg);
        if (dir) {
            ea_t dst = {1, ea.reg, ea.reg, 0, 0};
            alu_op(c, op, reg, rm, 16, op != 7, 0, &dst);
        } else {
            alu_op(c, op, rm, reg, 16, op != 7, 0, &ea);
        }
    } else {
        uint8_t rm = ea_r8(c, &ea);
        uint8_t reg = get8(c, ea.reg);
        if (dir) {
            ea_t dst = {1, ea.reg, ea.reg, 0, 0};
            alu_op(c, op, reg, rm, 8, op != 7, 1, &dst);
        } else {
            alu_op(c, op, rm, reg, 8, op != 7, 1, &ea);
        }
    }
}

void i186_request(i186_t *c, int vector) {
    c->intr_pending = 1;
    c->intr_vector = (uint8_t)vector;
}

int i186_step(i186_t *c) {
    int ovr = -1;
    int rep = 0;
    int prefs = 0;
    uint8_t op;
    if (c->intr_pending && (c->flags & I186_IF)) {
        int vector = c->intr_vector;
        c->intr_pending = 0;
        c->halted = 0;
        interrupt(c, vector);
        return 1;
    }
    if (c->halted) return 1;
    for (;;) {
        op = fetch8(c);
        if (op == 0x26) ovr = 0;
        else if (op == 0x2e) ovr = 1;
        else if (op == 0x36) ovr = 2;
        else if (op == 0x3e) ovr = 3;
        else if (op == 0xf0) { /* LOCK */ }
        else if (op == 0xf2) rep = 2;
        else if (op == 0xf3) rep = 1;
        else break;
        if (++prefs > 15) break;
    }
    if (op < 0x40 && (op & 7) < 4) {
        int which = op >> 3;
        int word = op & 1;
        int dir = (op >> 1) & 1;
        alu_rm(c, which, dir, word, ovr);
        return 1;
    }
    if ((op & 0xe6) == 0x06) {
        int seg = (op >> 3) & 3;
        if (op & 1) *segp(c, seg) = pop16(c);
        else push16(c, *segp(c, seg));
        return 1;
    }
    switch (op) {
    case 0x04: alu_op(c, 0, c->ax & 0xff, fetch8(c), 8, 1, 1, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x05: alu_op(c, 0, c->ax, fetch16(c), 16, 1, 0, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x0c: { uint8_t s = fetch8(c); c->ax = (uint16_t)((c->ax & 0xff00) | ((c->ax | s) & 0xff)); logic_flags(c, c->ax & 0xff, 8); break; }
    case 0x0d: c->ax = (uint16_t)(c->ax | fetch16(c)); logic_flags(c, c->ax, 16); break;
    case 0x14: alu_op(c, 2, c->ax & 0xff, fetch8(c), 8, 1, 1, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x15: alu_op(c, 2, c->ax, fetch16(c), 16, 1, 0, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x1c: alu_op(c, 3, c->ax & 0xff, fetch8(c), 8, 1, 1, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x1d: alu_op(c, 3, c->ax, fetch16(c), 16, 1, 0, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x24: { uint8_t s = fetch8(c); c->ax = (uint16_t)((c->ax & 0xff00) | ((c->ax & s) & 0xff)); logic_flags(c, c->ax & 0xff, 8); break; }
    case 0x25: c->ax = (uint16_t)(c->ax & fetch16(c)); logic_flags(c, c->ax, 16); break;
    case 0x27: daa(c); break;
    case 0x2c: alu_op(c, 5, c->ax & 0xff, fetch8(c), 8, 1, 1, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x2d: alu_op(c, 5, c->ax, fetch16(c), 16, 1, 0, &(ea_t){1, 0, 0, 0, 0}); break;
    case 0x2f: das(c); break;
    case 0x34: { uint8_t s = fetch8(c); c->ax = (uint16_t)((c->ax & 0xff00) | ((c->ax ^ s) & 0xff)); logic_flags(c, c->ax & 0xff, 8); break; }
    case 0x35: c->ax = (uint16_t)(c->ax ^ fetch16(c)); logic_flags(c, c->ax, 16); break;
    case 0x37: aaa(c); break;
    case 0x3c: alu_op(c, 7, c->ax & 0xff, fetch8(c), 8, 0, 1, NULL); break;
    case 0x3d: alu_op(c, 7, c->ax, fetch16(c), 16, 0, 0, NULL); break;
    case 0x3f: aas(c); break;
    case 0x60: pusha(c); break;
    case 0x61: popa(c); break;
    case 0x62: {
        ea_t ea;
        int reg = load_ea(c, &ea, ovr);
        if (!ea.is_reg) bound(c, reg, &ea);
        break;
    }
    case 0x68: push16(c, fetch16(c)); break;
    case 0x69: {
        ea_t ea;
        int reg = load_ea(c, &ea, ovr);
        uint16_t src = ea_r16(c, &ea);
        int16_t imm = (int16_t)fetch16(c);
        do_imul_imm(c, reg, src, imm);
        break;
    }
    case 0x6a: push16(c, (uint16_t)(int16_t)(int8_t)fetch8(c)); break;
    case 0x6b: {
        ea_t ea;
        int reg = load_ea(c, &ea, ovr);
        uint16_t src = ea_r16(c, &ea);
        int16_t imm = (int8_t)fetch8(c);
        do_imul_imm(c, reg, src, imm);
        break;
    }
    case 0x6c: ins(c, 0, rep); break;
    case 0x6d: ins(c, 1, rep); break;
    case 0x6e: outs(c, 0, rep, ovr); break;
    case 0x6f: outs(c, 1, rep, ovr); break;
    case 0x90: break;
    case 0x98: c->ax = (uint16_t)(int16_t)(int8_t)c->ax; break;
    case 0x99: c->dx = (c->ax & 0x8000) ? 0xffff : 0; break;
    case 0x9a: {
        uint16_t off = fetch16(c);
        uint16_t seg = fetch16(c);
        push16(c, c->cs);
        push16(c, c->ip);
        c->ip = off;
        c->cs = seg;
        break;
    }
    case 0x9b: break; /* WAIT */
    case 0x9c: push16(c, c->flags); break;
    case 0x9d: {
        uint16_t f = pop16(c);
        c->flags = (uint16_t)((f & 0x0fd5) | I186_FLAG_FIXED);
        break;
    }
    case 0x9e: {
        uint16_t ah = c->ax >> 8;
        c->flags = (uint16_t)((c->flags & 0xff00) | (ah & 0xd5) | 0x0002 | 0xf000);
        break;
    }
    case 0x9f: c->ax = (uint16_t)((c->ax & 0x00ff) | ((c->flags & 0xff) << 8) | 0x0200); break;
    case 0xa0: c->ax = (uint16_t)((c->ax & 0xff00) | rd8(c, data_seg(c, ovr), fetch16(c))); break;
    case 0xa1: c->ax = rd16(c, data_seg(c, ovr), fetch16(c)); break;
    case 0xa2: wr8(c, data_seg(c, ovr), fetch16(c), (uint8_t)c->ax); break;
    case 0xa3: wr16(c, data_seg(c, ovr), fetch16(c), c->ax); break;
    case 0xa4: movs(c, 0, rep, ovr); break;
    case 0xa5: movs(c, 1, rep, ovr); break;
    case 0xa6: cmps(c, 0, rep, ovr); break;
    case 0xa7: cmps(c, 1, rep, ovr); break;
    case 0xa8: logic_flags(c, (c->ax & 0xff) & fetch8(c), 8); break;
    case 0xa9: logic_flags(c, c->ax & fetch16(c), 16); break;
    case 0xaa: stos(c, 0, rep); break;
    case 0xab: stos(c, 1, rep); break;
    case 0xac: lods(c, 0, rep, ovr); break;
    case 0xad: lods(c, 1, rep, ovr); break;
    case 0xae: scas(c, 0, rep); break;
    case 0xaf: scas(c, 1, rep); break;
    case 0xc0: grp_shift(c, 8, 0, ovr, 1); break;
    case 0xc2: { uint16_t n = fetch16(c); c->ip = pop16(c); c->sp = (uint16_t)(c->sp + n); break; }
    case 0xc3: c->ip = pop16(c); break;
    case 0xc4:
    case 0xc5: {
        ea_t ea;
        int reg = load_ea(c, &ea, ovr);
        if (!ea.is_reg) {
            set16(c, reg, rd16(c, ea.seg, ea.off));
            *segp(c, op == 0xc4 ? 0 : 3) = rd16(c, ea.seg, (uint16_t)(ea.off + 2));
        }
        break;
    }
    case 0xc6: {
        ea_t ea;
        load_ea(c, &ea, ovr);
        ea_w8(c, &ea, fetch8(c));
        break;
    }
    case 0xc7: {
        ea_t ea;
        load_ea(c, &ea, ovr);
        ea_w16(c, &ea, fetch16(c));
        break;
    }
    case 0xc8: { uint16_t n = fetch16(c); enter(c, n, fetch8(c)); break; }
    case 0xc9: leave(c); break;
    case 0xca: { uint16_t n = fetch16(c); c->ip = pop16(c); c->cs = pop16(c); c->sp = (uint16_t)(c->sp + n); break; }
    case 0xcb: c->ip = pop16(c); c->cs = pop16(c); break;
    case 0xcc: interrupt(c, 3); break;
    case 0xcd: interrupt(c, fetch8(c)); break;
    case 0xce: if (c->flags & I186_OF) interrupt(c, 4); break;
    case 0xcf: {
        c->ip = pop16(c);
        c->cs = pop16(c);
        c->flags = (uint16_t)((pop16(c) & 0x0fd5) | I186_FLAG_FIXED);
        break;
    }
    case 0xd0: grp_shift(c, 8, 1, ovr, 0); break;
    case 0xd1: grp_shift(c, 16, 1, ovr, 0); break;
    case 0xd2: grp_shift(c, 8, c->cx & 0xff, ovr, 0); break;
    case 0xd3: grp_shift(c, 16, c->cx & 0xff, ovr, 0); break;
    case 0xd4: aam(c, fetch8(c)); break;
    case 0xd5: aad(c, fetch8(c)); break;
    case 0xd6: c->ax = (uint16_t)((c->ax & 0xff00) | ((c->flags & I186_CF) ? 0xff : 0x00)); break;
    case 0xd7: c->ax = (uint16_t)((c->ax & 0xff00) | rd8(c, data_seg(c, ovr), (uint16_t)(c->bx + (c->ax & 0xff)))); break;
    case 0xe0: { int8_t d = (int8_t)fetch8(c); c->cx--; rel_jump(c, c->cx != 0 && !(c->flags & I186_ZF), d); break; }
    case 0xe1: { int8_t d = (int8_t)fetch8(c); c->cx--; rel_jump(c, c->cx != 0 && (c->flags & I186_ZF), d); break; }
    case 0xe2: { int8_t d = (int8_t)fetch8(c); c->cx--; rel_jump(c, c->cx != 0, d); break; }
    case 0xe3: { int8_t d = (int8_t)fetch8(c); rel_jump(c, c->cx == 0, d); break; }
    case 0xe4: c->ax = (uint16_t)((c->ax & 0xff00) | i186_in(c, fetch8(c))); break;
    case 0xe5: {
        uint16_t p = fetch8(c);
        c->ax = (uint16_t)(i186_in(c, p) | (i186_in(c, (uint16_t)(p + 1)) << 8));
        break;
    }
    case 0xe6: out_byte_ax(c, fetch8(c)); break;
    case 0xe7: out_word(c, fetch8(c), c->ax); break;
    case 0xe8: { int16_t d = (int16_t)fetch16(c); push16(c, c->ip); c->ip = (uint16_t)(c->ip + d); break; }
    case 0xe9: { int16_t d = (int16_t)fetch16(c); c->ip = (uint16_t)(c->ip + d); break; }
    case 0xea: { uint16_t off = fetch16(c); uint16_t seg = fetch16(c); c->ip = off; c->cs = seg; break; }
    case 0xeb: {
        int8_t d = (int8_t)fetch8(c);
        c->ip = (uint16_t)(c->ip + d);
        break;
    }
    case 0xec: c->ax = (uint16_t)((c->ax & 0xff00) | i186_in(c, c->dx)); break;
    case 0xed: c->ax = (uint16_t)(i186_in(c, c->dx) | (i186_in(c, (uint16_t)(c->dx + 1)) << 8)); break;
    case 0xee: out_byte_ax(c, c->dx); break;
    case 0xef: out_word(c, c->dx, c->ax); break;
    case 0xf4: c->halted = 1; break;
    case 0xf5: c->flags = (uint16_t)(c->flags ^ I186_CF); c->flags = (uint16_t)((c->flags & ~0xF002u) | I186_FLAG_FIXED); break;
    case 0xf6: grp_f6(c, 0, ovr, rep); break;
    case 0xf7: grp_f6(c, 1, ovr, rep); break;
    case 0xf8: c->flags = (uint16_t)((c->flags & ~I186_CF) | I186_FLAG_FIXED); break;
    case 0xf9: c->flags = (uint16_t)(c->flags | I186_CF | I186_FLAG_FIXED); break;
    case 0xfa: c->flags = (uint16_t)(c->flags & ~I186_IF); break;
    case 0xfb: c->flags = (uint16_t)(c->flags | I186_IF); break;
    case 0xfc: c->flags = (uint16_t)(c->flags & ~I186_DF); break;
    case 0xfd: c->flags = (uint16_t)(c->flags | I186_DF); break;
    case 0xfe: grp_fe(c, ovr); break;
    case 0xff: grp_ff(c, ovr); break;
    default:
        if (op >= 0x40 && op < 0x48) {
            uint16_t v = get16(c, op & 7);
            uint16_t r = (uint16_t)(v + 1);
            set16(c, op & 7, r);
            flags_result(c, r, 16, (c->flags & I186_CF) != 0, (v & 0x0f) == 0x0f, v == 0x7fff);
        } else if (op >= 0x48 && op < 0x50) {
            uint16_t v = get16(c, op & 7);
            uint16_t r = (uint16_t)(v - 1);
            set16(c, op & 7, r);
            flags_result(c, r, 16, (c->flags & I186_CF) != 0, (v & 0x0f) == 0, v == 0x8000);
        } else if (op >= 0x50 && op < 0x58) {
            int r = op & 7;
            uint16_t v = get16(c, r);
            push16(c, v);
        } else if (op >= 0x58 && op < 0x60) {
            set16(c, op & 7, pop16(c));
        } else if (op >= 0x70 && op < 0x80) {
            int8_t d = (int8_t)fetch8(c);
            rel_jump(c, cond(c, op & 0xf), d);
        } else if (op >= 0x80 && op <= 0x83) {
            ea_t ea;
            int reg = load_ea(c, &ea, ovr);
            int word = (op == 0x81 || op == 0x83);
            uint32_t imm;
            if (op == 0x81) imm = fetch16(c);
            else {
                imm = fetch8(c);
                if (op == 0x83) imm = (uint16_t)(int16_t)(int8_t)imm;
            }
            if (word) alu_op(c, reg, ea_r16(c, &ea), imm, 16, reg != 7, 0, &ea);
            else alu_op(c, reg, ea_r8(c, &ea), imm & 0xff, 8, reg != 7, 1, &ea);
        } else if (op == 0x84 || op == 0x85) {
            ea_t ea;
            load_ea(c, &ea, ovr);
            if (op == 0x85) logic_flags(c, ea_r16(c, &ea) & get16(c, ea.reg), 16);
            else logic_flags(c, ea_r8(c, &ea) & get8(c, ea.reg), 8);
        } else if (op == 0x86 || op == 0x87) {
            ea_t ea;
            load_ea(c, &ea, ovr);
            if (op == 0x87) {
                uint16_t t = get16(c, ea.reg);
                set16(c, ea.reg, ea_r16(c, &ea));
                ea_w16(c, &ea, t);
            } else {
                uint8_t t = get8(c, ea.reg);
                set8(c, ea.reg, ea_r8(c, &ea));
                ea_w8(c, &ea, t);
            }
        } else if (op >= 0x88 && op <= 0x8b) {
            ea_t ea;
            int word = op & 1;
            int dir = op & 2;
            load_ea(c, &ea, ovr);
            if (word) {
                if (dir) set16(c, ea.reg, ea_r16(c, &ea));
                else ea_w16(c, &ea, get16(c, ea.reg));
            } else if (dir) set8(c, ea.reg, ea_r8(c, &ea));
            else ea_w8(c, &ea, get8(c, ea.reg));
        } else if (op == 0x8c) {
            ea_t ea;
            int reg = load_ea(c, &ea, ovr);
            ea_w16(c, &ea, *segp(c, reg));
        } else if (op == 0x8d) {
            ea_t ea;
            int reg = load_ea(c, &ea, ovr);
            if (!ea.is_reg) set16(c, reg, ea.off);
        } else if (op == 0x8e) {
            ea_t ea;
            int reg = load_ea(c, &ea, ovr);
            *segp(c, reg) = ea_r16(c, &ea);
        } else if (op == 0x8f) {
            ea_t ea;
            load_ea(c, &ea, ovr);
            ea_w16(c, &ea, pop16(c));
        } else if (op >= 0x91 && op <= 0x97) {
            int r = op & 7;
            uint16_t t = c->ax;
            c->ax = get16(c, r);
            set16(c, r, t);
        } else if (op >= 0xb0 && op <= 0xb7) {
            set8(c, op & 7, fetch8(c));
        } else if (op >= 0xb8 && op <= 0xbf) {
            set16(c, op & 7, fetch16(c));
        } else if (op == 0xc1) {
            grp_shift(c, 16, 0, ovr, 1);
        } else if ((op & 0xf8) == 0xd8) {
            ea_t ea;
            load_ea(c, &ea, ovr);
            if (!ea.is_reg) (void)ea_r16(c, &ea);
        }
        break;
    }
    return 1;
}

void i186_add_ax_imm(i186_t *c, uint16_t imm) {
    ea_t ea = {1, 0, 0, 0, 0};
    alu_op(c, 0, c->ax, imm, 16, 1, 0, &ea);
}

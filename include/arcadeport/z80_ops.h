#ifndef ARCADEPORT_Z80_OPS_H
#define ARCADEPORT_Z80_OPS_H

#include "arcadeport/z80.h"

/* Shared flag and ALU helpers.
   The interpreter and the C emitted by z80_emit_c both call these, so there
   is one implementation of each result.

   Flag rules follow the public descriptions, not another emulator's source:
   - Sean Young, "Z80 Flag Affection" (z80.info/z80sflag.htm)
   - Patrik Rak, 2012: SCF/CCF copy bits 5 and 3 from A when the previous
     instruction computed flags, and OR them in otherwise. POP AF and
     EX AF,AF' are not flag computations. Implemented as
     XY = ((Q ^ F) | A) & (Y|X), with Q = F after a computation and Q = 0
     otherwise.
   - Block-instruction flag notes on the public Z80 opcode reference
     (CPCWiki Z80 page, summarizing hardware traces).
*/

static inline uint8_t z80_parity_flag(uint8_t v) {
    v = (uint8_t)(v ^ (v >> 4));
    return (uint8_t)(((0x9669u >> (v & 0x0f)) & 1u) ? Z80_PF : 0);
}

static inline uint8_t z80_sz53(uint8_t v) {
    return (uint8_t)((v & (Z80_SF | Z80_YF | Z80_XF)) | (v == 0 ? Z80_ZF : 0));
}

static inline uint8_t z80_sz53p(uint8_t v) {
    return (uint8_t)(z80_sz53(v) | z80_parity_flag(v));
}

static inline int z80_cc_met(const z80_t *c, int cc) {
    switch (cc & 7) {
    case 0: return (c->f & Z80_ZF) == 0;
    case 1: return (c->f & Z80_ZF) != 0;
    case 2: return (c->f & Z80_CF) == 0;
    case 3: return (c->f & Z80_CF) != 0;
    case 4: return (c->f & Z80_PF) == 0;
    case 5: return (c->f & Z80_PF) != 0;
    case 6: return (c->f & Z80_SF) == 0;
    default: return (c->f & Z80_SF) != 0;
    }
}

static inline void z80_clear_q(z80_t *c) { c->q = 0; }

static inline void z80_ld_r(z80_t *c, uint8_t *reg, uint8_t value) {
    *reg = value;
    c->q = 0;
}

static inline void z80_add8(z80_t *c, uint8_t value, int with_carry) {
    uint8_t a = c->a;
    int carry = with_carry ? (c->f & Z80_CF) : 0;
    unsigned sum = (unsigned)a + value + (unsigned)carry;
    uint8_t res = (uint8_t)sum;
    uint8_t f = z80_sz53(res);
    if (((a & 0x0f) + (value & 0x0f) + carry) > 0x0f) f |= Z80_HF;
    if (sum > 0xffu) f |= Z80_CF;
    if ((~(a ^ value) & (a ^ res) & 0x80) != 0) f |= Z80_PF;
    c->a = res;
    c->f = f;
    c->q = f;
}

static inline void z80_sub8(z80_t *c, uint8_t value, int with_carry, int is_cp) {
    uint8_t a = c->a;
    int carry = with_carry ? (c->f & Z80_CF) : 0;
    int diff = (int)a - (int)value - carry;
    uint8_t res = (uint8_t)diff;
    uint8_t xy = is_cp ? value : res;
    uint8_t f = (uint8_t)((res & Z80_SF) | (res == 0 ? Z80_ZF : 0) | (xy & (Z80_YF | Z80_XF)) | Z80_NF);
    if (((int)(a & 0x0f) - (int)(value & 0x0f) - carry) < 0) f |= Z80_HF;
    if (diff < 0) f |= Z80_CF;
    if (((a ^ value) & (a ^ res) & 0x80) != 0) f |= Z80_PF;
    if (!is_cp) c->a = res;
    c->f = f;
    c->q = f;
}

static inline void z80_and8(z80_t *c, uint8_t value) {
    c->a = (uint8_t)(c->a & value);
    c->f = (uint8_t)(z80_sz53p(c->a) | Z80_HF);
    c->q = c->f;
}

static inline void z80_xor8(z80_t *c, uint8_t value) {
    c->a = (uint8_t)(c->a ^ value);
    c->f = z80_sz53p(c->a);
    c->q = c->f;
}

static inline void z80_or8(z80_t *c, uint8_t value) {
    c->a = (uint8_t)(c->a | value);
    c->f = z80_sz53p(c->a);
    c->q = c->f;
}

static inline void z80_alu(z80_t *c, int op, uint8_t value) {
    switch (op & 7) {
    case 0: z80_add8(c, value, 0); break;
    case 1: z80_add8(c, value, 1); break;
    case 2: z80_sub8(c, value, 0, 0); break;
    case 3: z80_sub8(c, value, 1, 0); break;
    case 4: z80_and8(c, value); break;
    case 5: z80_xor8(c, value); break;
    case 6: z80_or8(c, value); break;
    default: z80_sub8(c, value, 0, 1); break;
    }
}

static inline void z80_inc_flags(z80_t *c, uint8_t old, uint8_t res) {
    uint8_t f = (uint8_t)(c->f & Z80_CF);
    f = (uint8_t)(f | z80_sz53(res));
    if ((old & 0x0f) == 0x0f) f |= Z80_HF;
    if (old == 0x7f) f |= Z80_PF;
    c->f = f;
    c->q = f;
}

static inline void z80_dec_flags(z80_t *c, uint8_t old, uint8_t res) {
    uint8_t f = (uint8_t)((c->f & Z80_CF) | Z80_NF | z80_sz53(res));
    if ((old & 0x0f) == 0) f |= Z80_HF;
    if (old == 0x80) f |= Z80_PF;
    c->f = f;
    c->q = f;
}

static inline uint8_t z80_inc8(z80_t *c, uint8_t old) {
    uint8_t res = (uint8_t)(old + 1);
    z80_inc_flags(c, old, res);
    return res;
}

static inline uint8_t z80_dec8(z80_t *c, uint8_t old) {
    uint8_t res = (uint8_t)(old - 1);
    z80_dec_flags(c, old, res);
    return res;
}

static inline void z80_daa(z80_t *c) {
    uint8_t old = c->a;
    uint8_t f = c->f;
    uint8_t add = 0;
    uint8_t cf = (uint8_t)(f & Z80_CF);
    uint8_t hf;
    uint8_t res;
    if ((f & Z80_HF) || (old & 0x0f) > 9) add = 0x06;
    if ((f & Z80_CF) || old > 0x99) {
        add = (uint8_t)(add | 0x60);
        cf = Z80_CF;
    }
    if (f & Z80_NF) {
        hf = ((old & 0x0f) < (add & 0x0f)) ? Z80_HF : 0;
        res = (uint8_t)(old - add);
    } else {
        hf = (((old & 0x0f) + (add & 0x0f)) > 0x0f) ? Z80_HF : 0;
        res = (uint8_t)(old + add);
    }
    c->a = res;
    c->f = (uint8_t)(z80_sz53p(res) | (f & Z80_NF) | hf | cf);
    c->q = c->f;
}

static inline void z80_cpl(z80_t *c) {
    c->a = (uint8_t)~c->a;
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF | Z80_CF)) | Z80_HF | Z80_NF | (c->a & (Z80_YF | Z80_XF)));
    c->q = c->f;
}

static inline void z80_scf(z80_t *c) {
    uint8_t xy = (uint8_t)(((c->q ^ c->f) | c->a) & (Z80_YF | Z80_XF));
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF | Z80_CF)) | Z80_CF | xy);
    c->q = c->f;
}

static inline void z80_ccf(z80_t *c) {
    uint8_t old = c->f;
    uint8_t xy = (uint8_t)(((c->q ^ c->f) | c->a) & (Z80_YF | Z80_XF));
    c->f = (uint8_t)((old & (Z80_SF | Z80_ZF | Z80_PF)) | ((old & Z80_CF) ? Z80_HF : Z80_CF) | xy);
    c->q = c->f;
}

static inline void z80_neg(z80_t *c) {
    uint8_t a = c->a;
    c->a = 0;
    z80_sub8(c, a, 0, 0);
}

static inline uint8_t z80_rlc(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)((v >> 7) & 1);
    uint8_t res = (uint8_t)((v << 1) | cf);
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_rrc(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)(v & 1);
    uint8_t res = (uint8_t)((v >> 1) | (cf << 7));
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_rl(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)((v >> 7) & 1);
    uint8_t res = (uint8_t)((v << 1) | (c->f & Z80_CF));
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_rr(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)(v & 1);
    uint8_t res = (uint8_t)((v >> 1) | ((c->f & Z80_CF) ? 0x80 : 0));
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_sla(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)((v >> 7) & 1);
    uint8_t res = (uint8_t)(v << 1);
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_sra(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)(v & 1);
    uint8_t res = (uint8_t)((v >> 1) | (v & 0x80));
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_sll(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)((v >> 7) & 1);
    uint8_t res = (uint8_t)((v << 1) | 0x01);
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline uint8_t z80_srl(z80_t *c, uint8_t v) {
    uint8_t cf = (uint8_t)(v & 1);
    uint8_t res = (uint8_t)(v >> 1);
    c->f = (uint8_t)(z80_sz53p(res) | cf);
    c->q = c->f;
    return res;
}

static inline void z80_rlca(z80_t *c) {
    uint8_t cf = (uint8_t)((c->a >> 7) & 1);
    c->a = (uint8_t)((c->a << 1) | cf);
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF)) | (c->a & (Z80_YF | Z80_XF)) | cf);
    c->q = c->f;
}

static inline void z80_rrca(z80_t *c) {
    uint8_t cf = (uint8_t)(c->a & 1);
    c->a = (uint8_t)((c->a >> 1) | (cf << 7));
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF)) | (c->a & (Z80_YF | Z80_XF)) | cf);
    c->q = c->f;
}

static inline void z80_rla(z80_t *c) {
    uint8_t cf = (uint8_t)((c->a >> 7) & 1);
    c->a = (uint8_t)((c->a << 1) | (c->f & Z80_CF));
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF)) | (c->a & (Z80_YF | Z80_XF)) | cf);
    c->q = c->f;
}

static inline void z80_rra(z80_t *c) {
    uint8_t cf = (uint8_t)(c->a & 1);
    c->a = (uint8_t)((c->a >> 1) | ((c->f & Z80_CF) ? 0x80 : 0));
    c->f = (uint8_t)((c->f & (Z80_SF | Z80_ZF | Z80_PF)) | (c->a & (Z80_YF | Z80_XF)) | cf);
    c->q = c->f;
}

static inline void z80_bit_reg(z80_t *c, int bit, uint8_t v) {
    uint8_t res = (uint8_t)(v & (1u << bit));
    uint8_t f = (uint8_t)((c->f & Z80_CF) | Z80_HF | (v & (Z80_YF | Z80_XF)));
    if (res == 0) f = (uint8_t)(f | Z80_ZF | Z80_PF);
    if (res & 0x80) f |= Z80_SF;
    c->f = f;
    c->q = f;
}

static inline void z80_bit_mem(z80_t *c, int bit, uint8_t v, uint16_t xy_source) {
    uint8_t res = (uint8_t)(v & (1u << bit));
    uint8_t f = (uint8_t)((c->f & Z80_CF) | Z80_HF | ((xy_source >> 8) & (Z80_YF | Z80_XF)));
    if (res == 0) f = (uint8_t)(f | Z80_ZF | Z80_PF);
    if (res & 0x80) f |= Z80_SF;
    c->f = f;
    c->q = f;
}

static inline uint8_t z80_shift(z80_t *c, int op, uint8_t v) {
    switch (op & 7) {
    case 0: return z80_rlc(c, v);
    case 1: return z80_rrc(c, v);
    case 2: return z80_rl(c, v);
    case 3: return z80_rr(c, v);
    case 4: return z80_sla(c, v);
    case 5: return z80_sra(c, v);
    case 6: return z80_sll(c, v);
    default: return z80_srl(c, v);
    }
}

#endif

#include "arcadeport/z80_ops.h"

#include <string.h>

#ifdef Z80_DIRECT_MEM
extern uint8_t z80_direct_mem[65536];
extern uint8_t z80_direct_in(uint16_t port);
extern void z80_direct_out(uint16_t port, uint8_t value);
#endif

static uint8_t rd(z80_t *c, uint16_t a) {
#ifdef Z80_DIRECT_MEM
    (void)c;
    return z80_direct_mem[a];
#else
    return c->bus->read(c->bus->ctx, a);
#endif
}

static void wr(z80_t *c, uint16_t a, uint8_t v) {
#ifdef Z80_DIRECT_MEM
    (void)c;
    z80_direct_mem[a] = v;
#else
    c->bus->write(c->bus->ctx, a, v);
#endif
}

static uint8_t inp(z80_t *c, uint16_t p) {
#ifdef Z80_DIRECT_MEM
    (void)c;
    return z80_direct_in(p);
#else
    return c->bus->in(c->bus->ctx, p);
#endif
}

static void outp(z80_t *c, uint16_t p, uint8_t v) {
#ifdef Z80_DIRECT_MEM
    (void)c;
    z80_direct_out(p, v);
#else
    c->bus->out(c->bus->ctx, p, v);
#endif
}

uint8_t z80_read(z80_t *c, uint16_t a) { return rd(c, a); }
void z80_write(z80_t *c, uint16_t a, uint8_t v) { wr(c, a, v); }
uint8_t z80_in(z80_t *c, uint16_t p) { return inp(c, p); }
void z80_out(z80_t *c, uint16_t p, uint8_t v) { outp(c, p, v); }

void z80_reset(z80_t *c) {
    const z80_bus *bus = c->bus;
    memset(c, 0, sizeof(*c));
    c->bus = bus;
}

static uint8_t fetch_m1(z80_t *c) {
    uint8_t op = rd(c, c->pc++);
    c->r = (uint8_t)((c->r & 0x80) | ((c->r + 1) & 0x7f));
    return op;
}

static uint8_t fetch8(z80_t *c) { return rd(c, c->pc++); }

static uint16_t fetch16(z80_t *c) {
    uint8_t lo = fetch8(c);
    uint8_t hi = fetch8(c);
    return (uint16_t)(lo | (hi << 8));
}

static uint16_t read16(z80_t *c, uint16_t a) {
    return (uint16_t)(rd(c, a) | (rd(c, (uint16_t)(a + 1)) << 8));
}

static void write16(z80_t *c, uint16_t a, uint16_t v) {
    wr(c, a, (uint8_t)v);
    wr(c, (uint16_t)(a + 1), (uint8_t)(v >> 8));
}

static void push16(z80_t *c, uint16_t v) {
    c->sp = (uint16_t)(c->sp - 2);
    write16(c, c->sp, v);
}

static uint16_t pop16(z80_t *c) {
    uint16_t v = read16(c, c->sp);
    c->sp = (uint16_t)(c->sp + 2);
    return v;
}

#define BC(c) ((uint16_t)(((c)->b << 8) | (c)->c))
#define DE(c) ((uint16_t)(((c)->d << 8) | (c)->e))
#define HL(c) ((uint16_t)(((c)->h << 8) | (c)->l))
#define IX(c) ((uint16_t)(((c)->ixh << 8) | (c)->ixl))
#define IY(c) ((uint16_t)(((c)->iyh << 8) | (c)->iyl))
#define SET_BC(c, v) do { (c)->b = (uint8_t)((v) >> 8); (c)->c = (uint8_t)(v); } while (0)
#define SET_DE(c, v) do { (c)->d = (uint8_t)((v) >> 8); (c)->e = (uint8_t)(v); } while (0)
#define SET_HL(c, v) do { (c)->h = (uint8_t)((v) >> 8); (c)->l = (uint8_t)(v); } while (0)
#define SET_IX(c, v) do { (c)->ixh = (uint8_t)((v) >> 8); (c)->ixl = (uint8_t)(v); } while (0)
#define SET_IY(c, v) do { (c)->iyh = (uint8_t)((v) >> 8); (c)->iyl = (uint8_t)(v); } while (0)

static uint16_t pair_hl(const z80_t *c, int idx) {
    if (idx == 1) return IX(c);
    if (idx == 2) return IY(c);
    return HL(c);
}

static void set_pair_hl(z80_t *c, int idx, uint16_t v) {
    if (idx == 1) SET_IX(c, v);
    else if (idx == 2) SET_IY(c, v);
    else SET_HL(c, v);
}

static uint16_t get_rp(const z80_t *c, int idx, int p) {
    switch (p & 3) {
    case 0: return BC(c);
    case 1: return DE(c);
    case 2: return pair_hl(c, idx);
    default: return c->sp;
    }
}

static void set_rp(z80_t *c, int idx, int p, uint16_t v) {
    switch (p & 3) {
    case 0: SET_BC(c, v); break;
    case 1: SET_DE(c, v); break;
    case 2: set_pair_hl(c, idx, v); break;
    default: c->sp = v; break;
    }
}

static uint8_t get_r8(const z80_t *c, int idx, int r) {
    switch (r & 7) {
    case 0: return c->b;
    case 1: return c->c;
    case 2: return c->d;
    case 3: return c->e;
    case 4: return idx == 1 ? c->ixh : idx == 2 ? c->iyh : c->h;
    case 5: return idx == 1 ? c->ixl : idx == 2 ? c->iyl : c->l;
    case 6: return 0;
    default: return c->a;
    }
}

static void set_r8(z80_t *c, int idx, int r, uint8_t v) {
    switch (r & 7) {
    case 0: c->b = v; break;
    case 1: c->c = v; break;
    case 2: c->d = v; break;
    case 3: c->e = v; break;
    case 4: if (idx == 1) c->ixh = v; else if (idx == 2) c->iyh = v; else c->h = v; break;
    case 5: if (idx == 1) c->ixl = v; else if (idx == 2) c->iyl = v; else c->l = v; break;
    case 6: break;
    default: c->a = v; break;
    }
}

static int has_side_idx(uint8_t op, int idx);

static int opcode_has_hl_mem(uint8_t op) {
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    if (op == 0x76) return 0;
    if (x == 0 && (z == 4 || z == 5 || z == 6) && y == 6) return 1;
    if (x == 1 && (y == 6 || z == 6)) return 1;
    if (x == 2 && z == 6) return 1;
    return 0;
}

static void add16(z80_t *c, int idx, int p) {
    uint16_t old = pair_hl(c, idx);
    uint16_t ss = get_rp(c, idx, p);
    uint32_t sum = (uint32_t)old + ss;
    uint16_t res = (uint16_t)sum;
    uint8_t f = (uint8_t)(c->f & (Z80_SF | Z80_ZF | Z80_PF));
    f = (uint8_t)(f | ((res >> 8) & (Z80_YF | Z80_XF)));
    if (((old ^ ss ^ res) & 0x1000) != 0) f |= Z80_HF;
    if (sum > 0xffffu) f |= Z80_CF;
    set_pair_hl(c, idx, res);
    c->wz = (uint16_t)(old + 1);
    c->f = f;
    c->q = f;
}

static void adc16(z80_t *c, int p) {
    uint16_t old = HL(c);
    uint16_t ss = get_rp(c, 0, p);
    int carry = (c->f & Z80_CF) ? 1 : 0;
    uint32_t sum = (uint32_t)old + ss + (unsigned)carry;
    uint16_t res = (uint16_t)sum;
    uint8_t f = (uint8_t)(((res >> 8) & (Z80_SF | Z80_YF | Z80_XF)) | (res == 0 ? Z80_ZF : 0));
    if (((old ^ ss ^ res) & 0x1000) != 0) f |= Z80_HF;
    if (sum > 0xffffu) f |= Z80_CF;
    if (((~(old ^ ss)) & (old ^ res) & 0x8000) != 0) f |= Z80_PF;
    SET_HL(c, res);
    c->wz = (uint16_t)(old + 1);
    c->f = f;
    c->q = f;
}

static void sbc16(z80_t *c, int p) {
    uint16_t old = HL(c);
    uint16_t ss = get_rp(c, 0, p);
    int carry = (c->f & Z80_CF) ? 1 : 0;
    int diff = (int)old - (int)ss - carry;
    uint16_t res = (uint16_t)diff;
    uint8_t f = (uint8_t)(((res >> 8) & (Z80_SF | Z80_YF | Z80_XF)) | (res == 0 ? Z80_ZF : 0) | Z80_NF);
    if (((old ^ ss ^ res) & 0x1000) != 0) f |= Z80_HF;
    if (diff < 0) f |= Z80_CF;
    if (((old ^ ss) & (old ^ res) & 0x8000) != 0) f |= Z80_PF;
    SET_HL(c, res);
    c->wz = (uint16_t)(old + 1);
    c->f = f;
    c->q = f;
}

static void ex_af(z80_t *c) {
    uint8_t ta = c->a, tf = c->f;
    c->a = c->a2;
    c->f = c->f2;
    c->a2 = ta;
    c->f2 = tf;
    c->q = 0;
}

static void exx(z80_t *c) {
    uint8_t t;
    t = c->b; c->b = c->b2; c->b2 = t;
    t = c->c; c->c = c->c2; c->c2 = t;
    t = c->d; c->d = c->d2; c->d2 = t;
    t = c->e; c->e = c->e2; c->e2 = t;
    t = c->h; c->h = c->h2; c->h2 = t;
    t = c->l; c->l = c->l2; c->l2 = t;
    c->q = 0;
}

static int exec_cb(z80_t *c, int idx) {
    uint16_t addr = HL(c);
    uint8_t op;
    int copy = -1;
    if (idx) {
        int8_t d = (int8_t)fetch8(c);
        addr = (uint16_t)(pair_hl(c, idx) + d);
        c->wz = addr;
        op = fetch_m1(c);
        if ((op & 7) != 6 && (op < 0x40 || op >= 0x80)) copy = op & 7;
    } else {
        op = fetch_m1(c);
    }
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    int mem = idx || z == 6;
    uint8_t val = mem ? rd(c, addr) : get_r8(c, 0, z);
    if (x == 0) {
        val = z80_shift(c, y, val);
        if (mem) wr(c, addr, val);
        if (!idx && z != 6) set_r8(c, 0, z, val);
        if (copy >= 0) set_r8(c, 0, copy, val);
        if (mem && !idx) c->wz = (uint16_t)(addr + 1);
        return idx ? 23 : (mem ? 15 : 8);
    }
    if (x == 1) {
        if (idx) z80_bit_mem(c, y, val, addr);
        else if (z == 6) z80_bit_mem(c, y, val, c->wz);
        else z80_bit_reg(c, y, val);
        return idx ? 20 : (z == 6 ? 12 : 8);
    }
    if (x == 2) val = (uint8_t)(val & ~(1u << y));
    else val = (uint8_t)(val | (1u << y));
    c->q = 0;
    if (mem) wr(c, addr, val);
    if (!idx && z != 6) set_r8(c, 0, z, val);
    if (copy >= 0) set_r8(c, 0, copy, val);
    if (mem && !idx) c->wz = (uint16_t)(addr + 1);
    return idx ? 23 : (mem ? 15 : 8);
}

static int block_ld(z80_t *c, int dec, int rep) {
    {
        uint8_t val = rd(c, HL(c));
        wr(c, DE(c), val);
        if (dec) {
            SET_HL(c, (uint16_t)(HL(c) - 1));
            SET_DE(c, (uint16_t)(DE(c) - 1));
        } else {
            SET_HL(c, (uint16_t)(HL(c) + 1));
            SET_DE(c, (uint16_t)(DE(c) + 1));
        }
        SET_BC(c, (uint16_t)(BC(c) - 1));
        uint8_t n = (uint8_t)(val + c->a);
        uint8_t f = (uint8_t)(c->f & (Z80_SF | Z80_ZF | Z80_CF));
        if (BC(c) != 0) f |= Z80_PF;
        if (n & 0x02) f |= Z80_YF;
        f = (uint8_t)(f | (n & Z80_XF));
        c->f = f;
        c->q = f;
        return rep && BC(c) != 0;
    }
}

static int block_cp(z80_t *c, int dec, int rep) {
    {
        uint8_t val = rd(c, HL(c));
        uint8_t res = (uint8_t)(c->a - val);
        int hf = ((int)(c->a & 0x0f) - (int)(val & 0x0f)) < 0;
        if (dec) SET_HL(c, (uint16_t)(HL(c) - 1));
        else SET_HL(c, (uint16_t)(HL(c) + 1));
        SET_BC(c, (uint16_t)(BC(c) - 1));
        c->wz = dec ? (uint16_t)(c->wz - 1) : (uint16_t)(c->wz + 1);
        uint8_t n = (uint8_t)(res - (hf ? 1 : 0));
        uint8_t f = (uint8_t)((res & Z80_SF) | (res == 0 ? Z80_ZF : 0) | Z80_NF | (c->f & Z80_CF));
        if (hf) f |= Z80_HF;
        if (BC(c) != 0) f |= Z80_PF;
        if (n & 0x02) f |= Z80_YF;
        f = (uint8_t)(f | (n & Z80_XF));
        c->f = f;
        c->q = f;
        return rep && BC(c) != 0 && res != 0;
    }
}

static int block_in(z80_t *c, int dec, int rep) {
    {
        uint8_t val = inp(c, BC(c));
        wr(c, HL(c), val);
        if (dec) SET_HL(c, (uint16_t)(HL(c) - 1));
        else SET_HL(c, (uint16_t)(HL(c) + 1));
        c->b = (uint8_t)(c->b - 1);
        uint8_t adj = (uint8_t)(c->c + (dec ? -1 : 1));
        unsigned t = (unsigned)val + adj;
        uint8_t f = (uint8_t)(z80_sz53(c->b) | Z80_NF);
        if (t > 0xffu) f = (uint8_t)(f | Z80_HF | Z80_CF);
        f = (uint8_t)(f | z80_parity_flag((uint8_t)((t & 7) ^ c->b)));
        c->f = f;
        c->q = f;
        c->wz = (uint16_t)((c->b << 8) | adj);
        return rep && c->b != 0;
    }
}

static int block_out(z80_t *c, int dec, int rep) {
    {
        uint8_t val = rd(c, HL(c));
        outp(c, BC(c), val);
        if (dec) SET_HL(c, (uint16_t)(HL(c) - 1));
        else SET_HL(c, (uint16_t)(HL(c) + 1));
        c->b = (uint8_t)(c->b - 1);
        unsigned t = (unsigned)val + c->l;
        uint8_t f = (uint8_t)(z80_sz53(c->b) | Z80_NF);
        if (t > 0xffu) f = (uint8_t)(f | Z80_HF | Z80_CF);
        f = (uint8_t)(f | z80_parity_flag((uint8_t)((t & 7) ^ c->b)));
        c->f = f;
        c->q = f;
        c->wz = (uint16_t)((c->b << 8) | c->c);
        return rep && c->b != 0;
    }
}

static int exec_ed(z80_t *c) {
    uint8_t op = fetch_m1(c);
    int y = (op >> 3) & 7;
    int z = op & 7;
    int p = y >> 1;
    int q = y & 1;
    if (op >= 0x40 && op <= 0x7f) {
        if (z == 0) {
            uint8_t val = inp(c, BC(c));
            c->wz = (uint16_t)(BC(c) + 1);
            c->f = z80_sz53p(val);
            c->q = c->f;
            if (y != 6) set_r8(c, 0, y, val);
            return 12;
        }
        if (z == 1) {
            uint8_t val = (y == 6) ? 0 : get_r8(c, 0, y);
            outp(c, BC(c), val);
            c->wz = (uint16_t)(BC(c) + 1);
            c->q = 0;
            return 12;
        }
        if (z == 2) {
            if (q == 0) sbc16(c, p);
            else adc16(c, p);
            return 15;
        }
        if (z == 3) {
            uint16_t nn = fetch16(c);
            c->wz = (uint16_t)(nn + 1);
            if (q == 0) write16(c, nn, get_rp(c, 0, p));
            else set_rp(c, 0, p, read16(c, nn));
            c->q = 0;
            return 20;
        }
        if (z == 4) {
            z80_neg(c);
            return 8;
        }
        if (z == 5) {
            uint16_t dest = pop16(c);
            c->pc = dest;
            c->wz = dest;
            c->iff1 = c->iff2;
            c->q = 0;
            return 14;
        }
        if (z == 6) {
            static const uint8_t modes[8] = {0, 0, 1, 2, 0, 0, 1, 2};
            c->im = modes[y];
            c->q = 0;
            return 8;
        }
        if (y == 0) { c->i = c->a; c->q = 0; return 9; }
        if (y == 1) { c->r = c->a; c->q = 0; return 9; }
        if (y == 2 || y == 3) {
            c->a = (y == 2) ? c->i : c->r;
            c->f = (uint8_t)(z80_sz53(c->a) | (c->f & Z80_CF) | (c->iff2 ? Z80_PF : 0));
            c->q = c->f;
            return 9;
        }
        if (y == 4 || y == 5) {
            uint8_t mem = rd(c, HL(c));
            uint8_t a = c->a;
            uint8_t new_hl, new_a;
            if (y == 5) {
                new_hl = (uint8_t)((mem << 4) | (a & 0x0f));
                new_a = (uint8_t)((a & 0xf0) | (mem >> 4));
            } else {
                new_hl = (uint8_t)(((a & 0x0f) << 4) | (mem >> 4));
                new_a = (uint8_t)((a & 0xf0) | (mem & 0x0f));
            }
            wr(c, HL(c), new_hl);
            c->a = new_a;
            c->wz = (uint16_t)(HL(c) + 1);
            c->f = (uint8_t)(z80_sz53p(c->a) | (c->f & Z80_CF));
            c->q = c->f;
            return 18;
        }
        c->q = 0;
        return 8;
    }
    if (op == 0xa0 || op == 0xa8 || op == 0xb0 || op == 0xb8) {
        /* One iteration per step, like the real chip: a repeat rewinds the PC
           so the other CPU and the board's latched video port see every byte. */
        if (block_ld(c, op == 0xa8 || op == 0xb8, op == 0xb0 || op == 0xb8)) {
            c->pc = (uint16_t)(c->pc - 2);
            c->wz = (uint16_t)(c->pc + 1);
            return 21;
        }
        return 16;
    }
    if (op == 0xa1 || op == 0xa9 || op == 0xb1 || op == 0xb9) {
        /* One iteration per step, like the real chip: a repeat rewinds the PC
           so the other CPU and the board's latched video port see every byte. */
        if (block_cp(c, op == 0xa9 || op == 0xb9, op == 0xb1 || op == 0xb9)) {
            c->pc = (uint16_t)(c->pc - 2);
            c->wz = (uint16_t)(c->pc + 1);
            return 21;
        }
        return 16;
    }
    if (op == 0xa2 || op == 0xaa || op == 0xb2 || op == 0xba) {
        /* One iteration per step, like the real chip: a repeat rewinds the PC
           so the other CPU and the board's latched video port see every byte. */
        if (block_in(c, op == 0xaa || op == 0xba, op == 0xb2 || op == 0xba)) {
            c->pc = (uint16_t)(c->pc - 2);
            c->wz = (uint16_t)(c->pc + 1);
            return 21;
        }
        return 16;
    }
    if (op == 0xa3 || op == 0xab || op == 0xb3 || op == 0xbb) {
        /* One iteration per step, like the real chip: a repeat rewinds the PC
           so the other CPU and the board's latched video port see every byte. */
        if (block_out(c, op == 0xab || op == 0xbb, op == 0xb3 || op == 0xbb)) {
            c->pc = (uint16_t)(c->pc - 2);
            c->wz = (uint16_t)(c->pc + 1);
            return 21;
        }
        return 16;
    }
    c->q = 0;
    return 8;
}

static int exec_base(z80_t *c, uint8_t op, int idx) {
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    int p = y >> 1;
    int q = y & 1;
    int has_mem = opcode_has_hl_mem(op);
    int reg_idx = (idx && !has_mem) ? idx : 0;
    uint16_t addr = 0;
    if (has_mem) {
        if (idx) {
            int8_t d = (int8_t)fetch8(c);
            addr = (uint16_t)(pair_hl(c, idx) + d);
            c->wz = addr;
        } else {
            addr = HL(c);
        }
    }

    if (op == 0xeb) {
        uint16_t de = DE(c);
        SET_DE(c, HL(c));
        SET_HL(c, de);
        c->q = 0;
        return 4;
    }

    if (x == 0 && z == 0) {
        if (y == 0) { c->q = 0; return 4; }
        if (y == 1) { ex_af(c); return 4; }
        int8_t d = (int8_t)fetch8(c);
        uint16_t next = c->pc;
        uint16_t target = (uint16_t)(next + d);
        if (y == 2) {
            c->b = (uint8_t)(c->b - 1);
            c->q = 0;
            if (c->b != 0) { c->pc = target; c->wz = target; return 13; }
            return 8;
        }
        c->q = 0;
        if (y == 3 || z80_cc_met(c, y - 4)) {
            c->pc = target;
            c->wz = target;
            return y == 3 ? 12 : 12;
        }
        return 7;
    }
    if (x == 0 && z == 1) {
        if (q == 0) {
            set_rp(c, reg_idx, p, fetch16(c));
            c->q = 0;
            return 10;
        }
        add16(c, reg_idx, p);
        return 11;
    }
    if (x == 0 && z == 2) {
        int cyc = 7;
        if (p == 0 && q == 0) {
            wr(c, BC(c), c->a);
            c->wz = (uint16_t)((c->a << 8) | ((BC(c) + 1) & 0xff));
        } else if (p == 0 && q == 1) {
            c->a = rd(c, BC(c));
            c->wz = (uint16_t)(BC(c) + 1);
        } else if (p == 1 && q == 0) {
            wr(c, DE(c), c->a);
            c->wz = (uint16_t)((c->a << 8) | ((DE(c) + 1) & 0xff));
        } else if (p == 1 && q == 1) {
            c->a = rd(c, DE(c));
            c->wz = (uint16_t)(DE(c) + 1);
        } else if (p == 2 && q == 0) {
            cyc = 16;
            uint16_t nn = fetch16(c);
            write16(c, nn, pair_hl(c, reg_idx));
            c->wz = (uint16_t)(nn + 1);
        } else if (p == 2 && q == 1) {
            cyc = 16;
            uint16_t nn = fetch16(c);
            set_pair_hl(c, reg_idx, read16(c, nn));
            c->wz = (uint16_t)(nn + 1);
        } else if (q == 0) {
            cyc = 13;
            uint16_t nn = fetch16(c);
            wr(c, nn, c->a);
            c->wz = (uint16_t)((c->a << 8) | ((nn + 1) & 0xff));
        } else {
            cyc = 13;
            uint16_t nn = fetch16(c);
            c->a = rd(c, nn);
            c->wz = (uint16_t)(nn + 1);
        }
        c->q = 0;
        return cyc;
    }
    if (x == 0 && z == 3) {
        uint16_t v = get_rp(c, reg_idx, p);
        v = q ? (uint16_t)(v - 1) : (uint16_t)(v + 1);
        set_rp(c, reg_idx, p, v);
        c->q = 0;
        return 6;
    }
    if (x == 0 && z == 4) {
        if (y == 6) {
            uint8_t old = rd(c, addr);
            uint8_t res = z80_inc8(c, old);
            wr(c, addr, res);
            c->wz = (uint16_t)(addr + 1);
            return idx ? 23 : 11;
        }
        set_r8(c, reg_idx, y, z80_inc8(c, get_r8(c, reg_idx, y)));
        return 4;
    }
    if (x == 0 && z == 5) {
        if (y == 6) {
            uint8_t old = rd(c, addr);
            uint8_t res = z80_dec8(c, old);
            wr(c, addr, res);
            c->wz = (uint16_t)(addr + 1);
            return idx ? 23 : 11;
        }
        set_r8(c, reg_idx, y, z80_dec8(c, get_r8(c, reg_idx, y)));
        return 4;
    }
    if (x == 0 && z == 6) {
        uint8_t n = fetch8(c);
        if (y == 6) {
            wr(c, addr, n);
            c->wz = (uint16_t)(addr + 1);
            c->q = 0;
            return idx ? 19 : 10;
        }
        set_r8(c, reg_idx, y, n);
        c->q = 0;
        return 7;
    }
    if (x == 0 && z == 7) {
        switch (y) {
        case 0: z80_rlca(c); break;
        case 1: z80_rrca(c); break;
        case 2: z80_rla(c); break;
        case 3: z80_rra(c); break;
        case 4: z80_daa(c); break;
        case 5: z80_cpl(c); break;
        case 6: z80_scf(c); break;
        default: z80_ccf(c); break;
        }
        return 4;
    }
    if (x == 1) {
        if (op == 0x76) { c->halted = 1; c->q = 0; return 4; }
        uint8_t val = (z == 6) ? rd(c, addr) : get_r8(c, reg_idx, z);
        if (y == 6) {
            wr(c, addr, val);
            c->wz = (uint16_t)(addr + 1);
        } else {
            set_r8(c, reg_idx, y, val);
            if (z == 6) c->wz = (uint16_t)(addr + 1);
        }
        c->q = 0;
        if (y == 6 || z == 6) return idx ? 19 : 7;
        return 4;
    }
    if (x == 2) {
        uint8_t val = (z == 6) ? rd(c, addr) : get_r8(c, reg_idx, z);
        z80_alu(c, y, val);
        if (z == 6) c->wz = (uint16_t)(addr + 1);
        return (z == 6) ? (idx ? 19 : 7) : 4;
    }
    if (z == 0) {
        c->q = 0;
        if (z80_cc_met(c, y)) {
            uint16_t dest = pop16(c);
            c->pc = dest;
            c->wz = dest;
            return 11;
        }
        return 5;
    }
    if (z == 1 && q == 0) {
        uint16_t v = pop16(c);
        if (p == 3) {
            c->a = (uint8_t)(v >> 8);
            c->f = (uint8_t)v;
        } else {
            set_rp(c, reg_idx, p, v);
        }
        c->q = 0;
        return 10;
    }
    if (z == 1 && q == 1) {
        if (p == 0) {
            uint16_t dest = pop16(c);
            c->pc = dest;
            c->wz = dest;
            c->q = 0;
            return 10;
        }
        if (p == 1) { exx(c); return 4; }
        if (p == 2) {
            c->pc = pair_hl(c, reg_idx);
            c->q = 0;
            return 4;
        }
        c->sp = pair_hl(c, reg_idx);
        c->q = 0;
        return 6;
    }
    if (z == 2) {
        uint16_t nn = fetch16(c);
        c->wz = nn;
        c->q = 0;
        if (z80_cc_met(c, y)) c->pc = nn;
        return z80_cc_met(c, y) ? 10 : 10;
    }
    if (z == 3) {
        if (y == 0) {
            uint16_t nn = fetch16(c);
            c->pc = nn;
            c->wz = nn;
            c->q = 0;
            return 10;
        }
        if (y == 2) {
            uint8_t n = fetch8(c);
            outp(c, (uint16_t)((c->a << 8) | n), c->a);
            c->wz = (uint16_t)((c->a << 8) | ((n + 1) & 0xff));
            c->q = 0;
            return 11;
        }
        if (y == 3) {
            uint8_t n = fetch8(c);
            uint16_t port = (uint16_t)((c->a << 8) | n);
            c->a = inp(c, port);
            c->wz = (uint16_t)(port + 1);
            c->q = 0;
            return 11;
        }
        if (y == 4) {
            uint16_t v = read16(c, c->sp);
            write16(c, c->sp, pair_hl(c, reg_idx));
            set_pair_hl(c, reg_idx, v);
            c->wz = v;
            c->q = 0;
            return 19;
        }
        if (y == 6) { c->iff1 = c->iff2 = 0; c->ei_delay = 0; c->q = 0; return 4; }
        if (y == 7) { c->ei_delay = 1; c->q = 0; return 4; }
    }
    if (z == 4) {
        uint16_t nn = fetch16(c);
        c->wz = nn;
        c->q = 0;
        if (z80_cc_met(c, y)) {
            push16(c, c->pc);
            c->pc = nn;
            return 17;
        }
        return 10;
    }
    if (z == 5 && q == 0) {
        uint16_t v = (p == 3) ? (uint16_t)((c->a << 8) | c->f) : get_rp(c, reg_idx, p);
        push16(c, v);
        c->q = 0;
        return 11;
    }
    if (z == 5 && q == 1 && p == 0) {
        uint16_t nn = fetch16(c);
        c->wz = nn;
        push16(c, c->pc);
        c->pc = nn;
        c->q = 0;
        return 17;
    }
    if (z == 6) {
        uint8_t n = fetch8(c);
        z80_alu(c, y, n);
        return 7;
    }
    if (z == 7) {
        uint16_t dest = (uint16_t)(y * 8);
        c->wz = dest;
        push16(c, c->pc);
        c->pc = dest;
        c->q = 0;
        return 11;
    }
    c->q = 0;
    return 4;
}

static void service_interrupts(z80_t *c) {
    if (c->nmi) {
        c->nmi = 0;
        c->halted = 0;
        c->iff1 = 0;
        c->q = 0;
        push16(c, c->pc);
        c->pc = 0x0066;
        c->wz = 0x0066;
        return;
    }
    if (c->irq && c->iff1 && !c->ei_delay) {
        c->halted = 0;
        c->iff1 = 0;
        c->iff2 = 0;
        c->q = 0;
        push16(c, c->pc);
        if (c->im == 2) {
            uint16_t vec = (uint16_t)((c->i << 8) | (c->irq_vec_set ? c->irq_vec : 0xff));
            uint16_t dest = read16(c, vec);
            c->pc = dest;
            c->wz = dest;
        } else {
            c->pc = 0x0038;
            c->wz = 0x0038;
        }
    }
}

int z80_step(z80_t *c) {
    service_interrupts(c);
    int pending_ei = c->ei_delay;
    c->ei_delay = 0;
    if (c->halted) {
        if (pending_ei) c->iff1 = c->iff2 = 1;
        return 4;
    }
    int idx = 0;
    int prefixes = 0;
    uint8_t op;
    for (;;) {
        op = fetch_m1(c);
        if (op == 0xdd || op == 0xfd) {
            idx = (op == 0xdd) ? 1 : 2;
            prefixes++;
            if (prefixes > 8) {
                c->q = 0;
                return 4 * prefixes;
            }
            continue;
        }
        break;
    }
    int cycles;
    int used = 0;
    if (op == 0xcb) {
        cycles = exec_cb(c, idx);
        used = idx != 0;
    } else if (op == 0xed) {
        cycles = exec_ed(c);
        used = 0;
    } else {
        int before = has_side_idx(op, idx);
        cycles = exec_base(c, op, idx);
        used = before;
    }
    /* exact_idx_timing: the 4 T-states of a DD/FD prefix are also counted when the opcode touches IX/IY itself and not (IX+d) (INC IX, PUSH IX, LD IX,nn ...) */
    if (prefixes && !(used && (!c->exact_idx_timing || op == 0xcb || (op != 0xed && opcode_has_hl_mem(op))))) cycles += 4 * prefixes;
    else if (prefixes > 1 && used) cycles += 4 * (prefixes - 1);
    /* DI clears iff. A pending EI must not turn it back on. */
    if (op == 0xf3) {
        c->iff1 = c->iff2 = 0;
        c->ei_delay = 0;
    } else if (c->ei_delay) {
        /* EI just armed the one-instruction delay. */
    } else if (pending_ei) {
        c->iff1 = c->iff2 = 1;
    }
    return cycles;
}

static int has_side_idx(uint8_t op, int idx) {
    if (!idx || op == 0xed) return 0;
    if (op == 0xcb) return 1;
    if (op == 0xeb) return 0;
    if (opcode_has_hl_mem(op)) return 1;
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    int p = y >> 1;
    int q = y & 1;
    if (x == 0 && (z == 1 || z == 3) && p == 2) return 1;
    if (x == 0 && z == 2 && p == 2) return 1;
    if (x == 0 && (z == 4 || z == 5 || z == 6) && (y == 4 || y == 5)) return 1;
    if (x == 1 && op != 0x76 && (y == 4 || y == 5 || z == 4 || z == 5)) return 1;
    if (x == 2 && (z == 4 || z == 5)) return 1;
    if (x == 3 && z == 1 && q == 0 && p == 2) return 1;
    if (x == 3 && z == 1 && q == 1 && (p == 2 || p == 3)) return 1;
    if (x == 3 && z == 3 && y == 4) return 1;
    if (x == 3 && z == 5 && q == 0 && p == 2) return 1;
    return 0;
}

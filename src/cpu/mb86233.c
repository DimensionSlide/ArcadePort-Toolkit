/* Pure C99 Fujitsu MB86233 / MB86234 (TGP) geometry coprocessor core.
   Derived from MAME 0.276 src/devices/cpu/mb86233/mb86233.{h,cpp}
   (license: BSD-3-Clause; copyright-holders: Olivier Galibert). */

#include "arcadeport/mb86233.h"
#include <math.h>
#include <string.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

enum {
    F_ZRC  = 0x00000001u, F_ZRD  = 0x00000002u, F_SGC  = 0x00000004u, F_SGD  = 0x00000008u,
    F_CPC  = 0x00000010u, F_CPD  = 0x00000020u, F_OVC  = 0x00000040u, F_OVD  = 0x00000080u,
    F_UNC  = 0x00000100u, F_UND  = 0x00000200u, F_DVZC = 0x00000400u, F_DVZD = 0x00000800u,
    F_CA   = 0x00001000u, F_CPP  = 0x00002000u, F_OVM  = 0x00004000u, F_UNM  = 0x00008000u,
    F_SIF0 = 0x00010000u, F_SIF1 = 0x00020000u, F_SOF0 = 0x00040000u,
    F_PIF  = 0x00100000u, F_POF  = 0x00200000u, F_PAIF = 0x00400000u, F_PAOF = 0x00800000u,
    F_F0S  = 0x01000000u, F_F1S  = 0x02000000u, F_IT   = 0x04000000u,
    F_ZX0  = 0x08000000u, F_ZX1  = 0x10000000u, F_ZX2  = 0x20000000u,
    F_ZC0  = 0x40000000u, F_ZC1  = 0x80000000u
};

#define MB_BIT(v, n) (((v) >> (n)) & 1u)

static inline u32 prog_r(mb86233_t *c, u16 a) { return c->bus.prog_r ? c->bus.prog_r(c->bus.ctx, a) : 0; }
static inline u32 data_r(mb86233_t *c, u16 a) { return c->bus.data_r ? c->bus.data_r(c->bus.ctx, a) : 0; }
static inline void data_w(mb86233_t *c, u16 a, u32 v) { if (c->bus.data_w) c->bus.data_w(c->bus.ctx, a, v); }
static inline u32 io_r(mb86233_t *c, u16 a) { return c->bus.io_r ? c->bus.io_r(c->bus.ctx, a) : 0; }
static inline void io_w(mb86233_t *c, u16 a, u32 v) { if (c->bus.io_w) c->bus.io_w(c->bus.ctx, a, v); }
static inline u32 rf_r(mb86233_t *c, u8 a) { return c->bus.rf_r ? c->bus.rf_r(c->bus.ctx, a) : 0; }
static inline void rf_w(mb86233_t *c, u8 a, u32 v) { if (c->bus.rf_w) c->bus.rf_w(c->bus.ctx, a, v); }

static inline float mb_u2f(u32 u) { float f; memcpy(&f, &u, 4); return f; }
static inline u32   mb_f2u(float f) { u32 u; memcpy(&u, &f, 4); return u; }
static inline s32   mb_sext(u32 v, int bits) {
    u32 m = 1u << (bits - 1);
    return (s32)((v & ((1u << bits) - 1u)) ^ m) - (s32)m;
}

static void gpio0_w(mb86233_t *c, int state);
static void gpio1_w(mb86233_t *c, int state);
static void gpio2_w(mb86233_t *c, int state);
static void gpio3_w(mb86233_t *c, int state);
static void device_reset(mb86233_t *c);
static u32 set_exp(u32 val, u32 exp);
static u32 set_mant(u32 val, u32 mant);
static u32 get_exp(u32 val);
static u32 get_mant(u32 val);
static void pcs_push(mb86233_t *c);
static void pcs_pop(mb86233_t *c);
static void stset_set_sz_int(mb86233_t *c, u32 val);
static void stset_set_sz_fp(mb86233_t *c, u32 val);
static void alu_pre(mb86233_t *c, u32 alu);
static void alu_update_st(mb86233_t *c);
static void alu_post(mb86233_t *c, u32 alu);
static u16 ea_pre_0(mb86233_t *c, u32 r);
static void ea_post_0(mb86233_t *c, u32 r);
static u16 ea_pre_1(mb86233_t *c, u32 r);
static void ea_post_1(mb86233_t *c, u32 r);
static u32 read_reg(mb86233_t *c, u32 r);
static void write_reg(mb86233_t *c, u32 r, u32 v);
static void write_mem_internal_1(mb86233_t *c, u32 r, u32 v, bool bank);
static void write_mem_io_1(mb86233_t *c, u32 r, u32 v);
static void execute_run(mb86233_t *c);

static void gpio0_w(mb86233_t *c, int state)
{
	c->gpio0 = state;
}

static void gpio1_w(mb86233_t *c, int state)
{
	c->gpio1 = state;
}

static void gpio2_w(mb86233_t *c, int state)
{
	c->gpio2 = state;
}

static void gpio3_w(mb86233_t *c, int state)
{
	c->gpio3 = state;
}

static void device_reset(mb86233_t *c)
{
	c->pc = 0;
	c->ppc = 0;
	c->st = F_ZRC|F_ZRD|F_ZX0|F_ZX1|F_ZX2|F_ZC0|F_ZC1;
	c->sp = 0;

	c->a = 0;
	c->b = 0;
	c->d = 0;
	c->p = 0;
	c->r = 1;
	c->rpc = 1;
	c->c0 = 1;
	c->c1 = 1;
	c->b0 = 0;
	c->b1 = 0;
	c->x0 = 0;
	c->x1 = 0;
	c->i0 = 0;
	c->i1 = 0;
	c->sft = 0;
	c->vsm = 0;
	c->vsmr = 7;
	c->mask = 0;
	c->m = 1;

	c->alu_stmask = 0;
	c->alu_stset = 0;
	c->alu_r1 = 0;
	c->alu_r2 = 0;

	memset(c->pcs, 0, sizeof(c->pcs));

	c->stall = false;
}

static u32 set_exp(u32 val, u32 exp)
{
	return (val & 0x807fffff) | ((exp & 0xff) << 23);
}

static u32 set_mant(u32 val, u32 mant)
{
	return (val & 0x07f800000) | ((mant & 0x00800000) << 8) | (mant & 0x007fffff);
}

static u32 get_exp(u32 val)
{
	return (val >> 23) & 0xff;
}

static u32 get_mant(u32 val)
{
	return val & 0x80000000 ? val | 0x7f800000 : val & 0x807fffff;
}

static void pcs_push(mb86233_t *c)
{
	for(unsigned int i=3; i; i--)
		c->pcs[i] = c->pcs[i-1];
	c->pcs[0] = c->pc;
}

static void pcs_pop(mb86233_t *c)
{
	c->pc = c->pcs[0];
	for(unsigned int i=0; i != 3; i++)
		c->pcs[i] = c->pcs[i+1];
}

static void stset_set_sz_int(mb86233_t *c, u32 val)
{
	c->alu_stset = val ? (val & 0x80000000 ? F_SGD : 0) : F_ZRD;
}

static void stset_set_sz_fp(mb86233_t *c, u32 val)
{
	c->alu_stset = (val & 0x7fffffff) ? (val & 0x80000000 ? F_SGD : 0) : F_ZRD;
}

static void alu_pre(mb86233_t *c, u32 alu)
{
	switch(alu) {
	case 0x00: break; // no alu

	case 0x01: {
		// andd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d & c->a;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x02: {
		// orad
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d | c->a;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x03: {
		// eord
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d ^ c->a;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x04: {
		// notd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = ~c->d;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x05: {
		// fcpd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		u32 r = mb_f2u(mb_u2f(c->d) - mb_u2f(c->a));
		stset_set_sz_fp(c, r);
		break;
	}

	case 0x06: {
		// fadd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) + mb_u2f(c->a));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x07: {
		// fsbd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) - mb_u2f(c->a));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x08: {
		// fml
		c->alu_stmask = 0;
		c->alu_r1 = mb_f2u(mb_u2f(c->a) * mb_u2f(c->b));
		c->alu_stset = 0;
		break;
	}

	case 0x09: {
		// fmsd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) + mb_u2f(c->p));
		c->alu_r2 = mb_f2u(mb_u2f(c->a) * mb_u2f(c->b));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x0a: {
		// fmrd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) - mb_u2f(c->p));
		c->alu_r2 = mb_f2u(mb_u2f(c->a) * mb_u2f(c->b));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x0b: {
		// fabd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d & 0x7fffffff;
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x0c: {
		// fsmd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) + mb_u2f(c->p));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x0d: {
		// fspd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->p;
		c->alu_r2 = mb_f2u(mb_u2f(c->a) * mb_u2f(c->b));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x0e: {
		// cxfd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u((int32_t)(c->d));
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x0f: {
		// cfxd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		switch((c->m >> 1) & 3) {
		case 0: c->alu_r1 = (int32_t)(roundf(mb_u2f(c->d))); break;
		case 1: c->alu_r1 = (int32_t)(ceilf(mb_u2f(c->d))); break;
		case 2: c->alu_r1 = (int32_t)(floorf(mb_u2f(c->d))); break;
		case 3: c->alu_r1 = (int32_t)(mb_u2f(c->d)); break;
		}
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x10: {
		// fdvd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->d) / mb_u2f(c->a));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x11: {
		// fned
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d ? c->d ^ 0x80000000 : 0;
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x13: {
		// d = b + a
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->b) + mb_u2f(c->a));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x14: {
		// d = b - a
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = mb_f2u(mb_u2f(c->b) - mb_u2f(c->a));
		stset_set_sz_fp(c, c->alu_r1);
		break;
	}

	case 0x16: {
		// lsrd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d >> c->sft;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x17: {
		// lsld
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d << c->sft;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x18: {
		// asrd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = (int32_t)(c->d) >> c->sft;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x19: {
		// asld
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = (int32_t)(c->d) << c->sft;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x1a: {
		// addd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d + c->a;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	case 0x1b: {
		// subd
		c->alu_stmask = F_ZRD|F_SGD|F_CPD|F_OVD|F_DVZD;
		c->alu_r1 = c->d - c->a;
		stset_set_sz_int(c, c->alu_r1);
		break;
	}

	default:
		(void)0;
		break;
	}
}

static void alu_update_st(mb86233_t *c)
{
	c->st = (c->st & ~c->alu_stmask) | c->alu_stset;
}

static void alu_post(mb86233_t *c, u32 alu)
{
	switch(alu) {
	case 0x00: break; // no alu

	case 0x05:
		// flags only
		alu_update_st(c);
		break;

	case 0x01: case 0x02: case 0x03: case 0x04:
	case 0x06: case 0x07: case 0x0b: case 0x0c:
	case 0x0e: case 0x0f: case 0x10: case 0x11:
	case 0x13: case 0x14: case 0x16: case 0x17:
	case 0x18: case 0x19: case 0x1a: case 0x1b:
		// d update
		c->d = c->alu_r1;
		alu_update_st(c);
		break;

	case 0x08:
		// p update
		c->p = c->alu_r1;
		break;

	case 0x09: case 0x0a: case 0xd:
		// d, p update
		c->d = c->alu_r1;
		c->p = c->alu_r2;
		alu_update_st(c);
		break;

	default:
		(void)0;
		break;
	}
}

static u16 ea_pre_0(mb86233_t *c, u32 r)
{
	switch(r & 0x180) {
	case 0x000: return r & 0x7f;
	case 0x080: case 0x100: return (r & 0x7f) + c->b0 + c->x0;
	case 0x180: {
		switch(r & 0x60) {
		case 0x00: return c->b0 + c->x0;
		case 0x20: return c->x0;
		case 0x40: return c->b0 + (c->x0 & c->vsmr);
		case 0x60: return c->x0 & c->vsmr;
		}
	}
	}
	return 0;
}

static void ea_post_0(mb86233_t *c, u32 r)
{
	if(!(r & 0x100))
		return;
	if(!(r & 0x080))
		c->x0 += c->i0;
	else
		c->x0 += mb_sext(r, 5);
}

static u16 ea_pre_1(mb86233_t *c, u32 r)
{
	switch(r & 0x180) {
	case 0x000: return r & 0x7f;
	case 0x080: case 0x100: return (r & 0x7f) + c->b1 + c->x1;
	case 0x180: {
		switch(r & 0x60) {
		case 0x00: return c->b1 + c->x1;
		case 0x20: return c->x1;
		case 0x40: return c->b1 + (c->x1 & c->vsmr);
		case 0x60: return c->x1 & c->vsmr;
		}
	}
	}
	return 0;
}

static void ea_post_1(mb86233_t *c, u32 r)
{
	if(!(r & 0x100))
		return;
	if(!(r & 0x080))
		c->x1 += c->i1;
	else
		c->x1 += mb_sext(r, 5);
}

static u32 read_reg(mb86233_t *c, u32 r)
{
	r &= 0x3f;
	if(r >= 0x20 && r < 0x30)
		return rf_r(c, r & 0x1f);
	switch(r) {
	case 0x00: return c->b0;
	case 0x01: return c->b1;
	case 0x02: return c->x0;
	case 0x03: return c->x1;

	case 0x0c: return c->c0;
	case 0x0d: return c->c1;

	case 0x10: return c->a;
	case 0x11: return get_exp(c->a);
	case 0x12: return get_mant(c->a);
	case 0x13: return c->b;
	case 0x14: return get_exp(c->b);
	case 0x15: return get_mant(c->b);
	case 0x19: return c->d;
		/* c */
	case 0x1a: return get_exp(c->d);
	case 0x1b: return get_mant(c->d);
	case 0x1c: return c->p;
	case 0x1d: return get_exp(c->p);
	case 0x1e: return get_mant(c->p);
	case 0x1f: return c->sft;

	case 0x34: return c->rpc;

	default:
		(void)0;
		return 0;
	}
}

static void write_reg(mb86233_t *c, u32 r, u32 v)
{
	r &= 0x3f;
	if(r >= 0x20 && r < 0x30) {
		rf_w(c, r & 0x1f, v);
		return;
	}
	switch(r) {
	case 0x00: c->b0 = v; break;
	case 0x01: c->b1 = v; break;
	case 0x02: c->x0 = v; break;
	case 0x03: c->x1 = v; break;

	case 0x05: c->i0 = v; break;
	case 0x06: c->i1 = v; break;

	case 0x08: c->sp = v; break;

	case 0x0a: c->vsm = v & 7; c->vsmr = (8 << c->vsm) - 1; break;

	case 0x0c:
		c->c0 = v;
		if(c->c0 == 1)
			c->st |= F_ZC0;
		else
			c->st &= ~F_ZC0;
		break;

	case 0x0d:
		c->c1 = v;
		if(c->c1 == 1)
			c->st |= F_ZC1;
		else
			c->st &= ~F_ZC1;
		break;

	case 0x0f: break;

	case 0x10: c->a = v; break;
	case 0x11: c->a = set_exp(c->a, v); break;
	case 0x12: c->a = set_mant(c->a, v); break;
	case 0x13: c->b = v; break;
	case 0x14: c->b = set_exp(c->b, v); break;
	case 0x15: c->b = set_mant(c->b, v); break;
		/* c */
	case 0x19: c->d = v; break;
	case 0x1a: c->d = set_exp(c->d, v); break;
	case 0x1b: c->d = set_mant(c->d, v); break;
	case 0x1c: c->p = v; break;
	case 0x1d: c->p = set_exp(c->p, v); break;
	case 0x1e: c->p = set_mant(c->p, v); break;
	case 0x1f: c->sft = v; break;

	case 0x34: c->rpc = v; break;
	case 0x3c: c->mask = v; break;

	default:
		(void)0;
		break;
	}
}

static void write_mem_internal_1(mb86233_t *c, u32 r, u32 v, bool bank)
{
	u16 ea = ea_pre_1(c, r);
	if(bank)
		ea += 0x200;
	data_w(c, ea, v);
	ea_post_1(c, r);
}

static void write_mem_io_1(mb86233_t *c, u32 r, u32 v)
{
	u16 ea = ea_pre_1(c, r);
	io_w(c, ea, v);
	ea_post_1(c, r);
}

static void execute_run(mb86233_t *c)
{
	while(c->icount > 0) {
		c->ppc = c->pc;
		(void)0;
		u32 opcode = prog_r(c, c->pc++);

		switch((opcode >> 26) & 0x3f) {
		case 0x00: {
			// lab
			u32 r1 = opcode & 0x1ff;
			u32 r2 = (opcode >> 9) & 0x1ff;
			u32 alu = (opcode >> 21) & 0x1f;
			u32 op = (opcode >> 18) & 0x7;

			alu_pre(c, alu);

			switch(op) {
			case 0: case 1: {
				// lab mem, mem (e)

				u32 ea1 = ea_pre_0(c, r1);
				u32 v1 = data_r(c, ea1);
				if(c->stall) goto do_stall;

				u32 ea2 = ea_pre_1(c, r2);
				u32 v2 = io_r(c, ea2);
				if(c->stall) goto do_stall;

				ea_post_0(c, r1);
				ea_post_1(c, r2);

				c->a = v1;
				c->b = v2;
				break;
			}

			case 3: {
				// lab mem, mem + 0x200

				u32 ea1 = ea_pre_0(c, r1);
				u32 v1 = data_r(c, ea1);
				if(c->stall) goto do_stall;

				u32 ea2 = ea_pre_1(c, r2) + 0x200;
				u32 v2 = data_r(c, ea2);
				if(c->stall) goto do_stall;

				ea_post_0(c, r1);
				ea_post_1(c, r2);

				c->a = v1;
				c->b = v2;
				break;
			}

			case 4: {
				// lab mem + 0x200, mem

				u32 ea1 = ea_pre_0(c, r1) + 0x200;
				u32 v1 = data_r(c, ea1);
				if(c->stall) goto do_stall;

				u32 ea2 = ea_pre_1(c, r2);
				u32 v2 = data_r(c, ea2);
				if(c->stall) goto do_stall;

				ea_post_0(c, r1);
				ea_post_1(c, r2);

				c->a = v1;
				c->b = v2;
				break;
			}

			default:
				(void)0;
				(void)0;
				break;

			}

			alu_post(c, alu);
			break;
		}


		case 0x07: {
			// ld / mov
			u32 r1 = opcode & 0x1ff;
			u32 r2 = (opcode >> 9) & 0x1ff;
			u32 alu = (opcode >> 21) & 0x1f;
			u32 op = (opcode >> 18) & 0x7;

			alu_pre(c, alu);

			switch(op) {
			case 0: {
				// mov mem, mem (e)
				u32 ea = ea_pre_0(c, r1);
				u32 v = data_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_io_1(c, r2, v);
				break;
			}

			case 1: {
				// mov mem, mem (e)
				u32 ea = ea_pre_0(c, r1);
				u32 v = data_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_io_1(c, r2, v);
				break;
			}

			case 2: {
				// mov mem (e), mem
				u32 ea = ea_pre_0(c, r1);
				u32 v = io_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_internal_1(c, r2, v, false);
				break;
			}

			case 3: {
				// mov mem, mem + 0x200
				u32 ea = ea_pre_0(c, r1);
				u32 v = data_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_internal_1(c, r2, v, true);
				break;
			}

			case 4: {
				// mov mem + 0x200, mem
				u32 ea = ea_pre_0(c, r1) + 0x200;
				u32 v = data_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_internal_1(c, r2, v, false);
				break;
			}

			case 5: {
				// mov mem (o), mem
				u32 ea = ea_pre_0(c, r1);
				u32 v = prog_r(c, ea);
				if(c->stall) goto do_stall;
				ea_post_0(c, r1);
				alu_post(c, alu);
				write_mem_internal_1(c, r2, v, false);
				break;
			}

			case 7: {
				switch(r2 >> 6) {
				case 0: {
					// mov reg, mem
					u32 v = read_reg(c, r2);
					if(c->stall) goto do_stall;
					alu_post(c, alu);
					write_mem_internal_1(c, r1, v, false);
					break;
				}

				case 1: {
					// mov reg, mem (e)
					u32 v = read_reg(c, r2);
					if(c->stall) goto do_stall;
					alu_post(c, alu);
					write_mem_io_1(c, r1, v);
					break;
				}

				case 2: {
					// mov mem + 0x200, reg
					u32 ea = ea_pre_1(c, r1) + 0x200;
					u32 v = data_r(c, ea);
					if(c->stall) goto do_stall;
					ea_post_1(c, r1);
					alu_post(c, alu);
					write_reg(c, r2, v);
					break;
				}

				case 3: {
					// mov mem, reg
					u32 ea = ea_pre_1(c, r1);
					u32 v = data_r(c, ea);
					if(c->stall) goto do_stall;
					ea_post_1(c, r1);
					alu_post(c, alu);
					write_reg(c, r2, v);
					break;
				}

				case 4: {
					// mov mem (e), reg
					u32 ea = ea_pre_1(c, r1);
					u32 v = io_r(c, ea);
					if(c->stall) goto do_stall;
					ea_post_1(c, r1);
					alu_post(c, alu);
					write_reg(c, r2, v);
					break;
				}

				case 5: {
					// mov mem (o), reg
					u32 ea = ea_pre_0(c, r1);
					u32 v = prog_r(c, ea);
					if(c->stall) goto do_stall;
					ea_post_0(c, r1);
					alu_post(c, alu);
					write_reg(c, r2, v);
					break;
				}

				case 6: {
					// mov reg, reg
					u32 v = read_reg(c, r1);
					if(c->stall) goto do_stall;
					alu_post(c, alu);
					write_reg(c, r2, v);
					break;
				}

				default:
					alu_post(c, alu);
					(void)0;
					break;
				}
				break;
			}

			default:
				alu_post(c, alu);
				(void)0;
				break;
			}

			break;
		}

		case 0x0d: {
			// stm/clm
			u32 sub2 = (opcode >> 17) & 7;

			// Theorically has restricted alu too

			switch(sub2) {
			case 5:
				// stmh
				// bit 0 = floating point
				// bit 1-2 = rounding mode
				c->m = opcode;
				break;

			default:
				(void)0;
				break;
			}
			break;
		}

		case 0x0e: {
			// lipl / lia / lib / lid
			switch((opcode >> 24) & 0x3) {
			case 0:
				c->p = (c->p & 0xffffff000000) | (opcode & 0xffffff);
				break;
			case 1:
				c->a = mb_sext(opcode, 24);
				break;
			case 2:
				c->b = mb_sext(opcode, 24);
				break;
			case 3:
				c->d = mb_sext(opcode, 24);
				break;
			}
			break;
		}

		case 0x0f: {
			// rep/clr0/clr1/set
			u32 alu = (opcode >> 20) & 0x1f;
			u32 sub2 = (opcode >> 17) & 7;

			alu_pre(c, alu);

			switch(sub2) {
			case 0:
				// clr0
				if(opcode & 0x0004) c->a = 0;
				if(opcode & 0x0008) c->b = 0;
				if(opcode & 0x0010) c->d = 0;
				break;

			case 1:
				// clr1 - flags mapping unknown
				break;

			case 2: {
				// rep
				u8 r = opcode & 0x8000 ? read_reg(c, opcode) : opcode;
				if(c->stall) goto do_stall;
				c->r = r;
				goto rep_start;
			}

			case 3:
				// set - flags mapping unknown
				// 0800 = enable interrupt flag
				break;

			default:
				(void)0;
				break;
			}

			alu_post(c, alu);
			break;
		}

		case 0x10: case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
		case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1d: case 0x1e: case 0x1f: {
			// ldi
			write_reg(c, opcode >> 24, mb_sext(opcode, 24));
			break;
		}

		case 0x2f: case 0x3f: {
			// Conditional branch of every kind
			u32 cond = ( opcode >> 20 ) & 0x1f;
			u32 subtype = ( opcode >> 17 ) & 7;
			u32 data = opcode & 0xffff;
			bool invert = opcode & 0x40000000;

			bool cond_passed = false;

			switch(cond) {
			case 0x00: // zrd - d zero
				cond_passed = c->st & F_ZRD;
				break;

			case 0x01: // ged - d >= 0
				cond_passed = !(c->st & F_SGD);
				break;

			case 0x02: // led - d <= 0
				cond_passed = c->st & (F_ZRD | F_SGD);
				break;

			case 0x0a: // gpio0
				cond_passed = c->gpio0;
				break;

			case 0x0b: // gpio1
				cond_passed = c->gpio1;
				break;

			case 0x0c: // gpio2
				cond_passed = c->gpio2;
				break;

			case 0x10: // zc0 - c0 == 1
				cond_passed = !(c->st & F_ZC0);
				break;

			case 0x11: // zc1 - c1 == 1
				cond_passed = !(c->st & F_ZC1);
				break;

			case 0x12: // gpio3
				cond_passed = c->gpio3;
				break;

			case 0x16: // alw - always
				cond_passed = true;
				break;

			default:
				(void)0;
				break;
			}
			if(invert)
				cond_passed = !cond_passed;

			if(cond_passed) {
				switch(subtype) {
				case 0: // brif #adr
					c->pc = data;
					break;

				case 1: // brul
					if(opcode & 0x4000) {
						// brul reg
						u32 v = read_reg(c, opcode);
						if(c->stall) goto do_stall;
						c->pc = v;
					} else {
						// brul adr
						u32 ea = ea_pre_0(c, opcode);
						u32 v = data_r(c, ea);
						if(c->stall) goto do_stall;
						ea_post_0(c, opcode);
						c->pc = v;
					}
					break;

				case 2: // bsif #adr
					pcs_push(c);
					c->pc = data;
					break;

				case 3: // bsul
					if(opcode & 0x4000) {
						// bsul reg
						u32 v = read_reg(c, opcode);
						if(c->stall) goto do_stall;
						pcs_push(c);
						c->pc = v;
					} else {
						// bsul adr
						u32 ea = ea_pre_0(c, opcode);
						u32 v = data_r(c, ea);
						if(c->stall) goto do_stall;
						ea_post_0(c, opcode);
						pcs_push(c);
						c->pc = v;
					}
					break;

				case 5: // rtif #adr
					pcs_pop(c);
					break;

				case 6: { // ldif adr, rn
					u32 ea = ea_pre_0(c, opcode);
					u32 v = data_r(c, ea);
					if(c->stall) goto do_stall;
					ea_post_0(c, opcode);
					write_reg(c, opcode >> 9, v);
					break;
				}

				default:
					(void)0;
					break;
				}
			}

			if(subtype < 2)
				switch(cond) {
				case 0x10:
					if(c->c0 != 1) {
						c->c0 --;
						if(c->c0 == 1)
							c->st |= F_ZC0;
					}
					break;

				case 0x11:
					if(c->c1 != 1) {
						c->c1 --;
						if(c->c1 == 1)
							c->st |= F_ZC1;
					}
				break;
				}

			break;
		}

		default:
			(void)0;
			break;
		}

		if(c->r != 1) {
			c->pc = c->ppc;
			c->r --;
		}

	rep_start:
		if(0) {
		do_stall:
			c->pc = c->ppc;
			c->stall = false;
		}
		c->icount--;
	}
}


void mb86233_init(mb86233_t *c, const mb86233_bus *bus)
{
    memset(c, 0, sizeof(*c));
    if (bus) c->bus = *bus;
}

void mb86233_reset(mb86233_t *c)
{
    device_reset(c);
}

int mb86233_run(mb86233_t *c, int cycles)
{
    c->icount = cycles;
    execute_run(c);
    return cycles - c->icount;
}

void mb86233_gpio0_w(mb86233_t *c, int state) { gpio0_w(c, state); }
void mb86233_gpio1_w(mb86233_t *c, int state) { gpio1_w(c, state); }
void mb86233_gpio2_w(mb86233_t *c, int state) { gpio2_w(c, state); }
void mb86233_gpio3_w(mb86233_t *c, int state) { gpio3_w(c, state); }

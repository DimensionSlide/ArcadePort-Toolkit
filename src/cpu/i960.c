/* Pure C99 Intel i960KB CPU core.
   Derived from MAME 0.276 src/devices/cpu/i960/i960.{h,cpp}
   (license: BSD-3-Clause; copyright-holders: Farfetch'd, R. Belmont). */

#include "arcadeport/i960.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define DWORD_ALIGNED(a) (((a) & 3u) == 0)
#define WORD_ALIGNED(a)  (((a) & 1u) == 0)

static inline uint8_t  r8(i960_t *c, uint32_t a) { return c->bus.r8(c->bus.ctx, a); }
static inline uint16_t r16(i960_t *c, uint32_t a) { return c->bus.r16(c->bus.ctx, a); }
static inline uint32_t r32(i960_t *c, uint32_t a) { return c->bus.r32(c->bus.ctx, a); }
static inline uint32_t fetch32(i960_t *c, uint32_t a) {
    return c->bus.fetch32 ? c->bus.fetch32(c->bus.ctx, a) : c->bus.r32(c->bus.ctx, a);
}
static inline uint32_t r32_flags(i960_t *c, uint32_t a, uint16_t *fl) {
    if (c->bus.r32_flags) return c->bus.r32_flags(c->bus.ctx, a, fl);
    *fl = 0;
    return c->bus.r32(c->bus.ctx, a);
}
static inline void w8(i960_t *c, uint32_t a, uint8_t v) { c->bus.w8(c->bus.ctx, a, v); }
static inline void w16(i960_t *c, uint32_t a, uint16_t v) { c->bus.w16(c->bus.ctx, a, v); }
static inline void w32(i960_t *c, uint32_t a, uint32_t v) { c->bus.w32(c->bus.ctx, a, v); }
static inline uint16_t w32_flags(i960_t *c, uint32_t a, uint32_t v) {
    if (c->bus.w32_flags) return c->bus.w32_flags(c->bus.ctx, a, v);
    c->bus.w32(c->bus.ctx, a, v);
    return 0;
}
static inline uint16_t w8_flags(i960_t *c, uint32_t a, uint8_t v) {
    c->bus.w8(c->bus.ctx, a, v);
    return 0;
}

static inline float i960_u2f(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static inline uint32_t i960_f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static inline double i960_u2d(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }
static inline uint64_t i960_d2u(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
static inline uint32_t rotl_32(uint32_t v, uint32_t n) { n &= 31u; return n ? ((v << n) | (v >> (32u - n))) : v; }
static inline uint64_t mulu_32x32(uint32_t a, uint32_t b) { return (uint64_t)a * (uint64_t)b; }
static inline int32_t i960_sext(uint32_t v, int bits) {
    uint32_t m = 1u << (bits - 1);
    return (int32_t)((v & ((1u << bits) - 1u)) ^ m) - (int32_t)m;
}

static uint32_t i960_read_dword_unaligned(i960_t *c, uint32_t address);
static uint32_t i960_read_dword_unaligned_flags(i960_t *c, uint32_t address, uint16_t *flags);
static uint16_t i960_read_word_unaligned(i960_t *c, uint32_t address);
static void i960_write_dword_unaligned(i960_t *c, uint32_t address, uint32_t data);
static uint16_t i960_write_dword_unaligned_flags(i960_t *c, uint32_t address, uint32_t data);
static void i960_write_word_unaligned(i960_t *c, uint32_t address, uint16_t data);
static void send_iac(i960_t *c, uint32_t adr);
static uint32_t get_ea(i960_t *c, uint32_t opcode);
static uint32_t get_1_ri(i960_t *c, uint32_t opcode);
static uint32_t get_2_ri(i960_t *c, uint32_t opcode);
static uint64_t get_2_ri64(i960_t *c, uint32_t opcode);
static void set_ri(i960_t *c, uint32_t opcode, uint32_t val);
static void set_ri2(i960_t *c, uint32_t opcode, uint32_t val, uint32_t val2);
static void set_ri64(i960_t *c, uint32_t opcode, uint64_t val);
static double get_1_rif(i960_t *c, uint32_t opcode);
static double get_2_rif(i960_t *c, uint32_t opcode);
static void set_rif(i960_t *c, uint32_t opcode, double val);
static double get_1_rifl(i960_t *c, uint32_t opcode);
static double get_2_rifl(i960_t *c, uint32_t opcode);
static void set_rifl(i960_t *c, uint32_t opcode, double val);
static uint32_t get_1_ci(i960_t *c, uint32_t opcode);
static uint32_t get_2_ci(i960_t *c, uint32_t opcode);
static uint32_t get_disp(i960_t *c, uint32_t opcode);
static uint32_t get_disp_s(i960_t *c, uint32_t opcode);
static void cmp_s(i960_t *c, int32_t v1, int32_t v2);
static void cmp_u(i960_t *c, uint32_t v1, uint32_t v2);
static void concmp_s(i960_t *c, int32_t v1, int32_t v2);
static void concmp_u(i960_t *c, uint32_t v1, uint32_t v2);
static void cmp_d(i960_t *c, double v1, double v2);
static void bxx(i960_t *c, uint32_t opcode, int mask);
static void fxx(i960_t *c, uint32_t opcode, int mask);
static void bxx_s(i960_t *c, uint32_t opcode, int mask);
static void test(i960_t *c, uint32_t opcode, int mask);
static void take_interrupt(i960_t *c, int vector, int lvl);
static void check_irqs(i960_t *c);
static void do_call(i960_t *c, uint32_t adr, int type, uint32_t stack);
static void do_ret_0(i960_t *c);
static void do_ret(i960_t *c);
static void burst_stall_save(i960_t *c, uint32_t t1, uint32_t t2, int index, int size, bool iswriteop);
static void execute_burst_stall_op(i960_t *c, uint32_t opcode);
static void execute_op(i960_t *c, uint32_t opcode);
static void execute_run(i960_t *c);
static void execute_set_input(i960_t *c, int irqline, int state);

static uint32_t i960_read_dword_unaligned(i960_t *c, uint32_t address)
{
	if (!DWORD_ALIGNED(address))
		return r8(c, address) | r8(c, address+1)<<8 | r8(c, address+2)<<16 | r8(c, address+3)<<24;
	else
		return r32(c, address);
}

static uint32_t i960_read_dword_unaligned_flags(i960_t *c, uint32_t address, uint16_t *flags)
{
	*flags = 0;
	if (!DWORD_ALIGNED(address)) {
		uint32_t v = r8(c, address) | ((uint32_t)r8(c, address+1)<<8) | ((uint32_t)r8(c, address+2)<<16) | ((uint32_t)r8(c, address+3)<<24);
		return v;
	} else
		return r32_flags(c, address, flags);
}

static uint16_t i960_read_word_unaligned(i960_t *c, uint32_t address)
{
	if (!WORD_ALIGNED(address))
		return r8(c, address) | r8(c, address+1)<<8;
	else
		return r16(c, address);
}

static void i960_write_dword_unaligned(i960_t *c, uint32_t address, uint32_t data)
{
	if (!DWORD_ALIGNED(address))
	{
		w8(c, address, data & 0xff);
		w8(c, address+1, (data>>8)&0xff);
		w8(c, address+2, (data>>16)&0xff);
		w8(c, address+3, (data>>24)&0xff);
	}
	else
	{
		w32(c, address, data);
	}
}

static uint16_t i960_write_dword_unaligned_flags(i960_t *c, uint32_t address, uint32_t data)
{
	if (!DWORD_ALIGNED(address))
	{
		uint16_t flags = w8_flags(c, address, data & 0xff);
		w8(c, address+1, (data>>8)&0xff);
		w8(c, address+2, (data>>16)&0xff);
		w8(c, address+3, (data>>24)&0xff);
		return flags;
	}
	else
	{
		return w32_flags(c, address, data);
	}
}

static void i960_write_word_unaligned(i960_t *c, uint32_t address, uint16_t data)
{
	if (!WORD_ALIGNED(address))
	{
		w8(c, address, data & 0xff);
		w8(c, address+1, (data>>8)&0xff);
	}
	else
	{
		w16(c, address, data);
	}
}

static void send_iac(i960_t *c, uint32_t adr)
{
	uint32_t iac[4];
	iac[0] = r32(c, adr);
	iac[1] = r32(c, adr+4);
	iac[2] = r32(c, adr+8);
	iac[3] = r32(c, adr+12);

	switch(iac[0]>>24) {
	case 0x40:  // generate irq
		(void)0;
		break;
	case 0x41:  // test for pending interrupts
		(void)0;
		// check_irqs(c) seems to take care of this though it may not be entirely accurate
		check_irqs(c);
		break;
	case 0x80:  // store SAT & PRCB in memory
		w32(c, iac[1], c->SAT);
		w32(c, iac[1]+4, c->PRCB);
		break;
	case 0x89:  // invalidate internal instruction cache
		(void)0;
		// we do not emulate the instruction cache, so this is safe to ignore
		break;
	case 0x8f:  // enable/disable breakpoints
		(void)0;
		// processor breakpoints are not emulated, safe to ignore
		break;
	case 0x91:  // stop processor
		(void)0;
		break;
	case 0x92:  // continue initialization
		(void)0;
		break;
	case 0x93: // reinit
		c->SAT  = iac[1];
		c->PRCB = iac[2];
		c->IP   = iac[3];
		break;
	default:
		(void)0;
	}
}

static uint32_t get_ea(i960_t *c, uint32_t opcode)
{
	int abase = (opcode >> 14) & 0x1f;
	if(!(opcode & 0x00001000)) { // MEMA
		uint32_t offset = opcode & 0x1fff;
		if(!(opcode & 0x2000))
			return offset;
		else
			return c->r[abase]+offset;
	} else {                     // MEMB
		int index = opcode & 0x1f;
		int scale = (opcode >> 7) & 0x7;
		int mode  = (opcode >> 10) & 0xf;
		uint32_t ret;

		switch(mode) {
		case 0x4:
			return c->r[abase];

		case 0x5:   // address of this instruction + the offset dword + 8
			// which in reality is "address of next instruction + the offset dword"
			ret = fetch32(c, c->IP);
			c->IP += 4;
			ret += c->IP;
			return ret;

		case 0x7:
			return c->r[abase] + (c->r[index] << scale);

		case 0xc:
			ret = fetch32(c, c->IP);
			c->IP += 4;
			return ret;

		case 0xd:
			ret = fetch32(c, c->IP) + c->r[abase];
			c->IP += 4;
			return ret;

		case 0xe:
			ret = fetch32(c, c->IP) + (c->r[index] << scale);
			c->IP += 4;
			return ret;

		case 0xf:
			ret = fetch32(c, c->IP) + c->r[abase] + (c->r[index] << scale);
			c->IP += 4;
			return ret;

		default:
			(void)0;
		}
	}
}

static uint32_t get_1_ri(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00000800))
		return c->r[opcode & 0x1f];
	else
		return opcode & 0x1f;
}

static uint32_t get_2_ri(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00001000))
		return c->r[(opcode>>14) & 0x1f];
	else
		return (opcode>>14) & 0x1f;
}

static uint64_t get_2_ri64(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00001000))
		return c->r[(opcode>>14) & 0x1f] | ((uint64_t)c->r[((opcode>>14) & 0x1f)+1]<<32);
	else
		return (opcode>>14) & 0x1f;
}

static void set_ri(i960_t *c, uint32_t opcode, uint32_t val)
{
	if(!(opcode & 0x00002000))
		c->r[(opcode>>19) & 0x1f] = val;
	else {
		(void)0;
	}
}

static void set_ri2(i960_t *c, uint32_t opcode, uint32_t val, uint32_t val2)
{
	if(!(opcode & 0x00002000))
	{
		c->r[(opcode>>19) & 0x1f] = val;
		c->r[((opcode>>19) & 0x1f)+1] = val2;
	}
	else {
		(void)0;
	}
}

static void set_ri64(i960_t *c, uint32_t opcode, uint64_t val)
{
	if(!(opcode & 0x00002000)) {
		c->r[(opcode>>19) & 0x1f] = val;
		c->r[((opcode>>19) & 0x1f)+1] = val >> 32;
	} else
		(void)0;
}

static double get_1_rif(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00000800))
		return i960_u2f(c->r[opcode & 0x1f]);
	else {
		int idx = opcode & 0x1f;
		if(idx < 4)
			return c->fp[idx];
		if(idx == 0x16)
			return 1.0;
		return 0.0;
	}
}

static double get_2_rif(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00001000))
		return i960_u2f(c->r[(opcode>>14) & 0x1f]);
	else {
		int idx = (opcode>>14) & 0x1f;
		if(idx < 4)
			return c->fp[idx];
		if(idx == 0x16)
			return 1.0;
		return 0.0;
	}
}

static void set_rif(i960_t *c, uint32_t opcode, double val)
{
	if(!(opcode & 0x00002000))
		c->r[(opcode>>19) & 0x1f] = i960_f2u(val);
	else if(!(opcode & 0x00e00000))
		c->fp[(opcode>>19) & 3] = val;
	else
		(void)0;
}

static double get_1_rifl(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00000800)) {
		uint64_t v = c->r[opcode & 0x1e];
		v |= ((uint64_t)(c->r[(opcode & 0x1e)+1]))<<32;
		return i960_u2d(v);
	} else {
		int idx = opcode & 0x1f;
		if(idx < 4)
			return c->fp[idx];
		if(idx == 0x16)
			return 1.0;
		return 0.0;
	}
}

static double get_2_rifl(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00001000)) {
		uint64_t v = c->r[(opcode >> 14) & 0x1e];
		v |= ((uint64_t)(c->r[((opcode>>14) & 0x1e)+1]))<<32;
		return i960_u2d(v);
	} else {
		int idx = (opcode>>14) & 0x1f;
		if(idx < 4)
			return c->fp[idx];
		if(idx == 0x16)
			return 1.0;
		return 0.0;
	}
}

static void set_rifl(i960_t *c, uint32_t opcode, double val)
{
	if(!(opcode & 0x00002000)) {
		uint64_t v = i960_d2u(val);
		c->r[(opcode>>19) & 0x1e] = v;
		c->r[((opcode>>19) & 0x1e)+1] = v>>32;
	} else if(!(opcode & 0x00e00000))
		c->fp[(opcode>>19) & 3] = val;
	else
		(void)0;
}

static uint32_t get_1_ci(i960_t *c, uint32_t opcode)
{
	if(!(opcode & 0x00002000))
		return c->r[(opcode >> 19) & 0x1f];
	else
		return (opcode >> 19) & 0x1f;
}

static uint32_t get_2_ci(i960_t *c, uint32_t opcode)
{
	return c->r[(opcode >> 14) & 0x1f];
}

static uint32_t get_disp(i960_t *c, uint32_t opcode)
{
	return i960_sext(opcode, 24) - 4;
}

static uint32_t get_disp_s(i960_t *c, uint32_t opcode)
{
	return i960_sext(opcode, 13) - 4;
}

static void cmp_s(i960_t *c, int32_t v1, int32_t v2)
{
	c->AC &= ~7;
	if(v1<v2)
		c->AC |= 4;
	else if(v1 == v2)
		c->AC |= 2;
	else
		c->AC |= 1;
}

static void cmp_u(i960_t *c, uint32_t v1, uint32_t v2)
{
	c->AC &= ~7;
	if(v1<v2)
		c->AC |= 4;
	else if(v1 == v2)
		c->AC |= 2;
	else
		c->AC |= 1;
}

static void concmp_s(i960_t *c, int32_t v1, int32_t v2)
{
	c->AC &= ~7;
	if(v1 <= v2)
		c->AC |= 2;
	else
		c->AC |= 1;
}

static void concmp_u(i960_t *c, uint32_t v1, uint32_t v2)
{
	c->AC &= ~7;
	if(v1 <= v2)
		c->AC |= 2;
	else
		c->AC |= 1;
}

static void cmp_d(i960_t *c, double v1, double v2)
{
	c->AC &= ~7;
	if(v1<v2)
		c->AC |= 4;
	else if(v1 == v2)
		c->AC |= 2;
	else if(v1 > v2)
		c->AC |= 1;
}

static void bxx(i960_t *c, uint32_t opcode, int mask)
{
	if(c->AC & mask) {
		c->IP += get_disp(c, opcode);
		c->IP &= ~3;
	}
}

static void fxx(i960_t *c, uint32_t opcode, int mask)
{
	if(c->AC & mask) {
		(void)0;
	}
}

static void bxx_s(i960_t *c, uint32_t opcode, int mask)
{
	if(c->AC & mask) {
		c->IP += get_disp_s(c, opcode);
		c->IP &= ~3;
	}
}

static void test(i960_t *c, uint32_t opcode, int mask)
{
	if(c->AC & mask)
		c->r[(opcode>>19) & 0x1f] = 1;
	else
		c->r[(opcode>>19) & 0x1f] = 0;
}


// interrupt dispatch
static void take_interrupt(i960_t *c, int vector, int lvl)
{
	int int_tab =  r32(c, c->PRCB+20);    // interrupt table
	int int_SP  =  r32(c, c->PRCB+24);    // interrupt stack
	int SP;
	uint32_t IRQV;

	IRQV = r32(c, int_tab + 36 + (vector-8)*4);

	// start the process
	if(!(c->PC & 0x2000))    // if this is a nested interrupt, don't re-get int_SP
	{
		SP = int_SP;
	}
	else
	{
		SP = c->r[I960_SP];
	}

	SP = (SP + 63) & ~63;
	SP += 128;  // emulate ElSemi's core, this fixes the crash in sonic the fighters

	do_call(c, IRQV, 7, SP);

	// save the processor state
	w32(c, c->r[I960_FP]-16, c->PC);
	w32(c, c->r[I960_FP]-12, c->AC);
	// store the vector
	w32(c, c->r[I960_FP]-8, vector-8);

	c->PC &= ~0x1f00;    // clear priority, state, trace-fault pending, and trace enable
	c->PC |= (lvl<<16);  // set CPU level to current IRQ level
	c->PC |= 0x2002; // set supervisor mode & interrupt flag
}

static void check_irqs(i960_t *c)
{
	int int_tab =  r32(c, c->PRCB+20);    // interrupt table
	int cpu_pri = (c->PC>>16)&0x1f;
	int pending_pri;
	int lvl, irq, take = -1;
	int vword;
	static const uint32_t lvlmask[4] = { 0x000000ff, 0x0000ff00, 0x00ff0000, 0xff000000 };

	pending_pri = r32(c, int_tab);       // read pending priorities

	if ((c->immediate_irq) && ((cpu_pri < c->immediate_pri) || (c->immediate_pri == 31)))
	{
		take_interrupt(c, c->immediate_vector, c->immediate_pri);
		c->immediate_irq = 0;
	}
	else
	{
		for(lvl = 31; lvl >= 0; lvl--) {
			if((pending_pri & (1 << lvl)) && ((cpu_pri < lvl) || (lvl == 31))) {
				int word, wordl, wordh;

				// figure out which word contains this level's priorities
				word = ((lvl / 4) * 4) + 4; // (lvl/4) = word address, *4 for byte address, +4 to skip pending priorities
				wordl = (lvl % 4) * 8;
				wordh = (wordl + 8) - 1;

				vword = r32(c, int_tab + word);

				// take the first vector we find for this level
				for (irq = wordh; irq >= wordl; irq--) {
					if(vword & (1 << irq)) {
						// clear pending bit
						vword &= ~(1 << irq);
						w32(c, int_tab + word, vword);
						take = irq;
						break;
					}
				}

				// if no vectors were found at our level, it's an error
				if(take == -1) {
					(void)0;

					// try to recover...
					pending_pri &= ~(1 << lvl);
					w32(c, int_tab, pending_pri);
					return;
				}

				// if no vectors are waiting for this level, clear the level bit
				if(!(vword & lvlmask[lvl % 4])) {
					pending_pri &= ~(1 << lvl);
					w32(c, int_tab, pending_pri);
				}

				take += ((lvl/4) * 32);

				take_interrupt(c, take, lvl);
				return;
			}
		}
	}
}

static void do_call(i960_t *c, uint32_t adr, int type, uint32_t stack)
{
	int i;
	uint32_t FP;

	// call and callx take 9 cycles base
	c->icount -= 9;

	// set the new RIP
	c->r[I960_RIP] = c->IP;
//  osd_printf_debug("CALL (type %d): FP %x, %x => %x, stack %x, rcache_pos %d\n", type, c->r[I960_FP], c->r[I960_RIP], adr, stack, c->rcache_pos);

	// are we out of cache entries?
	if (c->rcache_pos >= I960_RCACHE_SIZE) {
		// flush the current register set to the current frame
		FP = c->r[I960_FP] & ~0x3f;
		for (i = 0; i < 16; i++) {
			w32(c, FP + (i*4), c->r[i]);
		}
	}
	else    // a cache entry is available, use it
	{
		memcpy(&c->rcache[c->rcache_pos][0], c->r, 0x10 * sizeof(uint32_t));
		c->rcache_frame_addr[c->rcache_pos] = c->r[I960_FP] & ~0x3f;
	}
	c->rcache_pos++;

	c->IP = adr;
	c->r[I960_PFP] = c->r[I960_FP] & ~7;
	c->r[I960_PFP] |= type;

	if(type == 7) { // interrupts need special handling
		// set the stack to the passed-in value to properly handle nested interrupts
		// (can't set it externally or the original program's SP will be lost)
		c->r[I960_SP] = stack;
	}

	c->r[I960_FP]  = (c->r[I960_SP] + 63) & ~63;
	c->r[I960_SP]  = c->r[I960_FP] + 64;
}

static void do_ret_0(i960_t *c)
{
//  int type = c->r[I960_PFP] & 7;

	c->r[I960_FP] = c->r[I960_PFP] & ~0x3f;

	c->rcache_pos--;

	// normal situation: if we're still above rcache size, we're not in cache.
	// abnormal situation (after the app does a FLUSHREG): rcache_pos will be 0
	// coming in, but we must still treat it as a not-in-cache situation.
	if ((c->rcache_pos >= I960_RCACHE_SIZE) || (c->rcache_pos < 0))
	{
		int i;
		for(i=0; i<0x10; i++)
			c->r[i] = r32(c, c->r[I960_FP]+4*i);

		if (c->rcache_pos < 0)
		{
			c->rcache_pos = 0;
		}
	}
	else
	{
		memcpy(c->r, c->rcache[c->rcache_pos], 0x10*sizeof(uint32_t));
	}

//  osd_printf_debug("RET (type %d): FP %x, %x => %x, rcache_pos %d\n", type, c->r[I960_FP], c->IP, c->r[I960_RIP], c->rcache_pos);
	c->IP = c->r[I960_RIP];
}

static void do_ret(i960_t *c)
{
	uint32_t x, y;
	c->icount -= 7;
	switch(c->r[I960_PFP] & 7) {
	case 0:
		do_ret_0(c);
		break;

	case 7:
		x = r32(c, c->r[I960_FP]-16);
		y = r32(c, c->r[I960_FP]-12);
		do_ret_0(c);
		c->AC = y;
		// #### test supervisor
		c->PC = x;

		// check for another IRQ now that we're back
		check_irqs(c);
		break;

	default:
		(void)0;
	}
}

// if last opcode was a multi dword burst read opcode save the data here
// i.e. Model 2 FIFO reads with ldl, ldt, ldq
static void burst_stall_save(i960_t *c, uint32_t t1, uint32_t t2, int index, int size, bool iswriteop)
{
	c->stall_state.t1 = t1;
	c->stall_state.t2 = t2;
	c->stall_state.index = index;
	c->stall_state.size = size;
	c->stall_state.iswriteop = iswriteop;
	c->stall_state.burst_mode = true;
}

// resume from a burst stall opcode
static void execute_burst_stall_op(i960_t *c, uint32_t opcode)
{
	int i;
	// in case opcode uses an operand call effective address function to fix IP register
	(void)get_ea(c, opcode);

	// check if our data is ready
	for(i=c->stall_state.index ; i<c->stall_state.size ;i++)
	{
		// count down 1 icount for every op
		c->icount--;
		if(c->stall_state.iswriteop == true)
			i960_write_dword_unaligned(c, c->stall_state.t1, c->r[c->stall_state.t2+i]);
		else
			c->r[c->stall_state.t2+i] = i960_read_dword_unaligned(c, c->stall_state.t1);

		// if the host returned stall just save the index and try again on a later moment
		if(c->stalled == true)
		{
			c->stall_state.index = i;
			return;
		}
	}

	// clear stall burst mode
	c->stall_state.burst_mode = false;
	// now that we are done we might as well check if there's a pending irq too
	check_irqs(c);
}

static void execute_op(i960_t *c, uint32_t opcode)
{
	uint32_t t1, t2;
	double t1f, t2f;

	switch(opcode >> 24) {
		case 0x08: // b
			c->icount--;
			c->IP += get_disp(c, opcode);
			break;

		case 0x09: // call
			do_call(c, c->IP+get_disp(c, opcode), 0, c->r[I960_SP]);
			break;

		case 0x0a: // ret
			do_ret(c);
			break;

		case 0x0b: // bal
			c->icount -= 5;
			c->r[0x1e] = c->IP;
			c->IP += get_disp(c, opcode);
			break;

		case 0x10: // bno
			c->icount--;
			if(!(c->AC & 7)) {
				c->IP += get_disp(c, opcode);
			}
			break;

		case 0x11: // bg
			c->icount--;
			bxx(c, opcode, 1);
			break;

		case 0x12: // be
			c->icount--;
			bxx(c, opcode, 2);
			break;

		case 0x13: // bge
			c->icount--;
			bxx(c, opcode, 3);
			break;

		case 0x14: // bl
			c->icount--;
			bxx(c, opcode, 4);
			break;

		case 0x15: // bne
			c->icount--;
			bxx(c, opcode, 5);
			break;

		case 0x16: // ble
			c->icount--;
			bxx(c, opcode, 6);
			break;

		case 0x17: // bo
			c->icount--;
			bxx(c, opcode, 7);
			break;

		case 0x18: // faultno
			c->icount--;
			if(!(c->AC & 7)) {
				c->IP += get_disp(c, opcode);
			}
			break;

		case 0x19: // faultg
			c->icount--;
			fxx(c, opcode, 1);
			break;

		case 0x1a: // faulte
			c->icount--;
			fxx(c, opcode, 2);
			break;

		case 0x1b: // faultge
			c->icount--;
			fxx(c, opcode, 3);
			break;

		case 0x1c: // faultl
			c->icount--;
			fxx(c, opcode, 4);
			break;

		case 0x1d: // faultne
			c->icount--;
			fxx(c, opcode, 5);
			break;

		case 0x1e: // faultle
			c->icount--;
			fxx(c, opcode, 6);
			break;

		case 0x1f: // faulto
			c->icount--;
			fxx(c, opcode, 7);
			break;

		case 0x20: // testno
			c->icount--;
			if(!(c->AC & 7))
				c->r[(opcode>>19) & 0x1f] = 1;
			else
				c->r[(opcode>>19) & 0x1f] = 0;
			break;

		case 0x21: // testg
			c->icount--;
			test(c, opcode, 1);
			break;

		case 0x22: // teste
			c->icount--;
			test(c, opcode, 2);
			break;

		case 0x23: // testge
			c->icount--;
			test(c, opcode, 3);
			break;

		case 0x24: // testl
			c->icount--;
			test(c, opcode, 4);
			break;

		case 0x25: // testne
			c->icount--;
			test(c, opcode, 5);
			break;

		case 0x26: // testle
			c->icount--;
			test(c, opcode, 6);
			break;

		case 0x27: // testo
			c->icount--;
			test(c, opcode, 7);
			break;

		case 0x30: // bbc
			c->icount -= 4;
			t1 = get_1_ci(c, opcode) & 0x1f;
			t2 = get_2_ci(c, opcode);
			if(!(t2 & (1<<t1))) {
				c->AC = (c->AC & ~7) | 2;
				c->IP += get_disp_s(c, opcode);
			} else
				c->AC &= ~7;
			break;

		case 0x31: // cmp0bg
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 1);
			break;

		case 0x32: // cmpobe
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 2);
			break;

		case 0x33: // cmpobge
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 3);
			break;

		case 0x34: // cmpobl
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 4);
			break;

		case 0x35: // cmpobne
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 5);
			break;

		case 0x36: // cmpoble
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_u(c, t1, t2);
			bxx_s(c, opcode, 6);
			break;

		case 0x37: // bbs
			c->icount -= 4;
			t1 = get_1_ci(c, opcode) & 0x1f;
			t2 = get_2_ci(c, opcode);
			if(t2 & (1<<t1)) {
				c->AC = (c->AC & ~7) | 2;
				c->IP += get_disp_s(c, opcode);
			} else
				c->AC &= ~7;
			break;

		case 0x39: // cmpibg
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 1);
			break;

		case 0x3a: // cmpibe
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 2);
			break;

		case 0x3b: // cmpibge
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 3);
			break;

		case 0x3c: // cmpibl
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 4);
			break;

		case 0x3d: // cmpibne
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 5);
			break;

		case 0x3e: // cmpible
			c->icount -= 4;
			t1 = get_1_ci(c, opcode);
			t2 = get_2_ci(c, opcode);
			cmp_s(c, t1, t2);
			bxx_s(c, opcode, 6);
			break;

		case 0x58:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // notbit
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 ^ (1<<(t1 & 31)));
				break;

			case 0x1: // and
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 & t1);
				break;

			case 0x2: // andnot
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 & ~t1);
				break;

			case 0x3: // setbit
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 | (1<<(t1 & 31)));
				break;

			case 0x4: // notand
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, (~t2) & t1);
				break;

			case 0x6: // xor
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 ^ t1);
				break;

			case 0x7: // or
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 | t1);
				break;

			case 0x8: // nor
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ((~t2) & (~t1)));
				break;

			case 0x9: // xnor
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ~(t2 ^ t1));
				break;

			case 0xa: // not
				c->icount--;
				t1 = get_1_ri(c, opcode);
				set_ri(c, opcode, ~t1);
				break;

			case 0xb: // ornot
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 | ~t1);
				break;

			case 0xc: // clrbit
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2 & ~(1<<(t1 & 31)));
				break;

			case 0xd: // notor
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, (~t2) | t1);
				break;

			case 0xe: // nand
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ~t2 | ~t1);
				break;

			case 0xf: // alterbit
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if(c->AC & 2)
					set_ri(c, opcode, t2 | (1<<(t1 & 31)));
				else
					set_ri(c, opcode, t2 & ~(1<<(t1 & 31)));
				break;

			default:
				(void)0;
			}
			break;

		case 0x59:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // addo
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2+t1);
				break;

			case 0x1: // addi
				// #### overflow
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2+t1);
				break;

			case 0x2: // subo
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2-t1);
				break;

			case 0x3: // subi
				// #### overflow
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2-t1);
				break;

			case 0x8: // shro
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t1 >= 32 ? 0 : t2>>t1);
				break;

			case 0xa: // shrdi
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if(t1 >= 32)
					set_ri(c, opcode, 0);
				else if(((int32_t)t2) < 0) {
					if(t2 & ((1<<t1)-1))
						set_ri(c, opcode, (((int32_t)t2)>>t1)+1);
					else
						set_ri(c, opcode, ((int32_t)t2)>>t1);
				} else
					set_ri(c, opcode, t2>>t1);
				break;

			case 0xb: // shri
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if(t1 >= 32)
					set_ri(c, opcode, (int32_t)t2 < 0 ? -1 : 0);
				else
					set_ri(c, opcode, ((int32_t)t2)>>t1);
				break;

			case 0xc: // shlo
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t1 >= 32 ? 0 : t2<<t1);
				break;

			case 0xd: // rotate
				c->icount--;
				t1 = get_1_ri(c, opcode) & 0x1f;
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, rotl_32(t2, t1));
				break;

			case 0xe: // shli
				// missing overflow
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, (t2 & 0x80000000) | (t1 >= 32 ? 0 : (t2<<t1) & 0x7fffffff)); // sign is preserved
				break;

			default:
				(void)0;
			}
			break;

		case 0x5a:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // cmpo
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_u(c, t1, t2);
				break;

			case 0x1: // cmpi
				c->icount--;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_s(c, t1, t2);
				break;

			case 0x2: // concmpo
				c->icount--;
				if(!(c->AC & 0x4)) {
					t1 = get_1_ri(c, opcode);
					t2 = get_2_ri(c, opcode);
					concmp_u(c, t1, t2);
				}
				break;

			case 0x3: // concmpi
				c->icount--;
				if(!(c->AC & 0x4)) {
					t1 = get_1_ri(c, opcode);
					t2 = get_2_ri(c, opcode);
					concmp_s(c, t1, t2);
				}
				break;

			case 0x4: // cmpinco
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_u(c, t1, t2);
				set_ri(c, opcode, t2+1);
				break;

			case 0x5: // cmpinci
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_s(c, t1, t2);
				set_ri(c, opcode, t2+1);
				break;

			case 0x6: // cmpdeco
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_u(c, t1, t2);
				set_ri(c, opcode, t2-1);
				break;

			case 0x7: // cmpdeci
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				cmp_s(c, t1, t2);
				set_ri(c, opcode, t2-1);
				break;

			case 0xc: // scanbyte
				c->icount -= 2;
				c->AC &= ~7;     // clear CC
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if ((t1 & 0xff000000) == (t2 & 0xff000000) ||
					(t1 & 0x00ff0000) == (t2 & 0x00ff0000) ||
					(t1 & 0x0000ff00) == (t2 & 0x0000ff00) ||
					(t1 & 0x000000ff) == (t2 & 0x000000ff))
				{
					c->AC |= 2;
				}
				break;

			case 0xe: // chkbit
				c->icount -= 2;
				t1 = get_1_ri(c, opcode) & 0x1f;
				t2 = get_2_ri(c, opcode);
				if(t2 & (1<<t1))
					c->AC = (c->AC & ~7) | 2;
				else
					c->AC &= ~7;
				break;

			default:
				(void)0;
			}
			break;

		case 0x5b:
			switch((opcode >> 7) & 0xf) {
			case 0x0:   // addc
				{
					uint64_t res;

					c->icount -= 2;
					t1 = get_1_ri(c, opcode);
					t2 = get_2_ri(c, opcode);
					res = t2+(t1+((c->AC>>1)&1));
					set_ri(c, opcode, res&0xffffffff);

					c->AC &= ~0x3;   // clear C and V
					// set carry
					c->AC |= ((res) & (((uint64_t)1) << 32)) ? 0x2 : 0;
					// set overflow
					c->AC |= (((res) ^ (t1)) & ((res) ^ (t2)) & 0x80000000) ? 1: 0;
				}
				break;

			case 0x2:   // subc
				{
					uint64_t res;

					c->icount -= 2;
					t1 = get_1_ri(c, opcode);
					t2 = get_2_ri(c, opcode);
					res = t2-(t1+((c->AC>>1)&1));
					set_ri(c, opcode, res&0xffffffff);

					c->AC &= ~0x3;   // clear C and V
					// set carry
					c->AC |= ((res) & (((uint64_t)1) << 32)) ? 0x2 : 0;
					// set overflow
					c->AC |= (((t2) ^ (t1)) & ((t2) ^ (res)) & 0x80000000) ? 1 : 0;
				}
				break;

			default:
				(void)0;
			}
			break;

		case 0x5c:
			switch((opcode >> 7) & 0xf) {
			case 0xc: // mov
				c->icount -= 2;
				t1 = get_1_ri(c, opcode);
				set_ri(c, opcode, t1);
				break;

			default:
				(void)0;
			}
			break;

		case 0x5d:
			switch((opcode >> 7) & 0xf) {
			case 0xc: // movl
				c->icount -= 2;
				t2 = (opcode>>19) & 0x1e;
				if(opcode & 0x00000800) { // litteral
					t1 = opcode & 0x1f;
					c->r[t2] = c->r[t2+1] = t1;
				} else
					memcpy(c->r+t2, c->r+(opcode & 0x1f), 2*sizeof(uint32_t));
				break;

			default:
				(void)0;
			}
			break;

		case 0x5e:
			switch((opcode >> 7) & 0xf) {
			case 0xc: // movt
				c->icount -= 3;
				t2 = (opcode>>19) & 0x1c;
				if(opcode & 0x00000800) { // litteral
					t1 = opcode & 0x1f;
					c->r[t2] = c->r[t2+1] = c->r[t2+2]= t1;
				} else
					memcpy(c->r+t2, c->r+(opcode & 0x1f), 3*sizeof(uint32_t));
				break;

			default:
				(void)0;
			}
			break;

		case 0x5f:
			switch((opcode >> 7) & 0xf) {
			case 0xc: // movq
				c->icount -= 4;
				t2 = (opcode>>19) & 0x1c;
				if(opcode & 0x00000800) { // litteral
					t1 = opcode & 0x1f;
					c->r[t2] = c->r[t2+1] = c->r[t2+2] = c->r[t2+3] = t1;
				} else
					memcpy(c->r+t2, c->r+(opcode & 0x1f), 4*sizeof(uint32_t));
				break;

			default:
				(void)0;
			}
			break;

		case 0x60:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // synmov
				c->icount -= 6;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				// interrupt control register
				if(t1 == 0xff000004)
					c->ICR = r32(c, t2);
				else
					w32(c, t1,    r32(c, t2));
				c->AC = (c->AC & ~7) | 2;
				break;

			case 0x2: // synmovq
				c->icount -= 12;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if(t1 == 0xff000010)
					send_iac(c, t2);
				else {
					w32(c, t1,    r32(c, t2));
					w32(c, t1+4,  r32(c, t2+4));
					w32(c, t1+8,  r32(c, t2+8));
					w32(c, t1+12, r32(c, t2+12));
				}
				c->AC = (c->AC & ~7) | 2;
				break;

			default:
				(void)0;
			}
			break;

		case 0x64:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // spanbit
				{
					uint32_t res = 0xffffffff;
					int i;

					c->icount -= 10;

					t1 = get_1_ri(c, opcode);
					c->AC &= ~7;

					for (i = 31; i >= 0; i--)
					{
						if (!(t1 & (1<<i)))
						{
							c->AC |= 2;
							res = i;
							break;
						}
					}

					set_ri(c, opcode, res);
				}
				break;

			case 0x1: // scanbit
				{
					uint32_t res = 0xffffffff;
					int i;

					c->icount -= 10;

					t1 = get_1_ri(c, opcode);
					c->AC &= ~7;

					for (i = 31; i >= 0; i--)
					{
						if (t1 & (1<<i))
						{
							c->AC |= 2;
							res = i;
							break;
						}
					}

					set_ri(c, opcode, res);
				}
				break;

			case 0x4: // dmovt
				/*
				    The dmovt instruction moves a 32-bit word from one register to another
				    and tests the least-significant byte of the operand to determine if it is a
				    valid ASCII-coded decimal digit (001100002 through 001110012,
				    corresponding to the decimal digits 0 through 9). For valid digits, the
				    condition code (CC) is set to 000; otherwise the condition code is set to
				    010.
				*/
				c->icount -= 7;
				t1 = get_1_ri(c, opcode);
				set_ri(c, opcode, t1);
				c->AC &= 0xfff8;
				if ((t1 & 0xff) < 0x30 || (t1 & 0xff) > 0x39)
					c->AC |= 2;
				break;

			case 0x5: // modac
				c->icount -= 10;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, c->AC);
				c->AC = (c->AC & ~t1) | (t2 & t1);
				break;

			default:
				(void)0;
			}
			break;

		case 0x65:
			switch((opcode >> 7) & 0xf) {
			case 0x5: // modpc
				c->icount -= 10;
				t1 = c->PC;
				t2 = get_2_ri(c, opcode);
				c->PC = (c->PC & ~t2) | (c->r[(opcode>>19) & 0x1f] & t2);
				set_ri(c, opcode, t1);
				break;

			default:
				(void)0;
			}
			break;

		case 0x66:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // calls
				t1 = get_1_ri(c, opcode);
				t2 = r32(c, c->SAT + 152);    // get pointer to system procedure table
				t2 = r32(c, t2 + 48 + (t1 * 4));
				if ((t2 & 3) != 0)
				{
					(void)0;
				}
				do_call(c, t2, 0, c->r[I960_SP]);
				break;

			case 0xd: // flushreg
				if (c->rcache_pos > 4)
				{
					c->rcache_pos = 4;
				}
				for(t1=0; (int32_t)t1 < c->rcache_pos; t1++)
				{
					int i;

					for (i = 0; i < 0x10; i++)
					{
						w32(c, c->rcache_frame_addr[t1] + (i * sizeof(uint32_t)), c->rcache[t1][i]);
					}
				}
				c->rcache_pos = 0;
				break;

			default:
				(void)0;
			}
			break;

		case 0x67:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // emul
				c->icount -= 37;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);

				set_ri64(c, opcode, mulu_32x32(t1, t2));
				break;

			case 0x1: // ediv
				c->icount -= 37;
				{
					uint64_t src1, src2;

					src1 = get_1_ri(c, opcode);
					src2 = get_2_ri64(c, opcode);

					set_ri2(c, opcode, src2 % src1, src2 / src1);
				}
				break;

			case 0x4: // cvtir
				c->icount -= 30;
				t1 = get_1_ri(c, opcode);
				set_rif(c, opcode, (double)(int32_t)t1);
				break;

			case 0x5: // cvtilr
				c->icount -= 30;
				t1 = get_1_ri(c, opcode);
				set_rifl(c, opcode, (double)(int32_t)t1);
				break;

			case 0x6: // scalerl
				c->icount -= 30;
				t1 = get_1_ri(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, t2f * pow(2.0, (double)(int32_t)t1));
				break;

			case 0x7: // scaler
				c->icount -= 30;
				t1 = get_1_ri(c, opcode);
				t2f = get_2_rif(c, opcode);
			set_rif(c, opcode, t2f * pow(2.0, (double)(int32_t)t1));
				break;

			default:
				(void)0;
			}
			break;

		case 0x68:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // atanr
				c->icount -= 267;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, atan2(t2f, t1f));
				break;

			case 0x1: // logepr
				c->icount -= 400;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, t2f*log(t1f+1.0)/log(2.0));
				break;

			case 0x2: // logr
				c->icount -= 400; // checkme
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, log(t1f));
				break;

			case 0x3: // remr
				c->icount -= 67; // (67 to 75878 depending on opcodes!!!)
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, fmod(t2f, t1f));
				break;

			case 0x5: // cmpr
				c->icount -= 10;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				cmp_d(c, t1f, t2f);
				break;

			case 0x8: // sqrtr
				c->icount -= 104;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, sqrt(t1f));
				break;

			case 0x9: // expr
				c->icount -= 334; // checkme
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, pow(2.0, t1f) - 1.0);
				break;

			case 0xa: // logbnr
				c->icount -= 37;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, logb(t1f));
				break;

			case 0xb: // roundr
				{
					int32_t st1 = get_1_rif(c, opcode);
					c->icount -= 69;
					set_rif(c, opcode, (double)st1);
				}
				break;

			case 0xc: // sinr
				c->icount -= 406;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, sin(t1f));
				break;

			case 0xd: // cosr
				c->icount -= 406;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, cos(t1f));
				break;

			case 0xe: // tanr
				c->icount -= 293;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, tan(t1f));
				break;

			default:
				(void)0;
			}
			break;

		case 0x69:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // atanrl
				c->icount -= 350;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, atan2(t2f, t1f));
				break;

			case 0x2: // logrl
				c->icount -= 438;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, log(t1f));
				break;

			case 0x5: // cmprl
				c->icount -= 12;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				cmp_d(c, t1f, t2f);
				break;

			case 0x8: // sqrtrl
				c->icount -= 104;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, sqrt(t1f));
				break;

			case 0x9: // exprl
				c->icount -= 334;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, pow(2.0, t1f)-1.0);
				break;

			case 0xa: // logbnrl
				c->icount -= 37;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, logb(t1f));
				break;

			case 0xb: // roundrl
				{
					int32_t st1 = get_1_rifl(c, opcode);
					c->icount -= 70;
					set_rifl(c, opcode, (double)st1);
				}
				break;

			case 0xc: // sinrl
				c->icount -= 441;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, sin(t1f));
				break;

			case 0xd: // cosrl
				c->icount -= 441;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, cos(t1f));
				break;

			case 0xe: // tanrl
				c->icount -= 323;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, tan(t1f));
				break;

			default:
				(void)0;
			}
			break;

		case 0x6c:
			switch((opcode >> 7) & 0xf) {
			case 0x0: // cvtri
				c->icount -= 33;
				t1f = get_1_rif(c, opcode);
				// apply rounding mode
				// we do this a little indirectly to avoid some odd GCC warnings
				t2f = 0.0;
				switch((c->AC>>30)&3)
				{
					case 0: t2f = floor(t1f+0.5); break;
					case 1: t2f = floor(t1f); break;
					case 2: t2f = ceil(t1f); break;
					case 3: t2f = t1f; break;
				}
				set_ri(c, opcode, (int32_t)t2f);
				break;

			case 0x2: // cvtzri
				c->icount -= 43;
				t1f = get_1_rif(c, opcode);
				set_ri(c, opcode, (int32_t)t1f);
				break;

			case 0x3: // cvtzril
				c->icount -= 44;
				t1f = get_1_rif(c, opcode);
				set_ri64(c, opcode, (int64_t)t1f);
				break;

			case 0x9: // movr
				c->icount -= 5;
				t1f = get_1_rif(c, opcode);
				set_rif(c, opcode, t1f);
				break;

			default:
				(void)0;
			}
			break;

		case 0x6d:
			switch((opcode >> 7) & 0xf) {
			case 0x9: // movrl
				c->icount -= 6;
				t1f = get_1_rifl(c, opcode);
				set_rifl(c, opcode, t1f);
				break;

			default:
				(void)0;
			}
			break;

		case 0x6e:
			switch((opcode >> 7) & 0xf) {
			case 0x1: // movre
				{
					uint32_t *src=NULL, *dst=NULL;

					c->icount -= 8;

					if(!(opcode & 0x00000800)) {
						src = (uint32_t *)&c->r[opcode & 0x1e];
					} else {
						int idx = opcode & 0x1f;
						if(idx < 4)
							src = (uint32_t *)&c->fp[idx];
					}

					if(!(opcode & 0x00002000)) {
						dst = (uint32_t *)&c->r[(opcode>>19) & 0x1e];
					} else if(!(opcode & 0x00e00000))
						dst = (uint32_t *)&c->fp[(opcode>>19) & 3];

					dst[0] = src[0];
					dst[1] = src[1];
					dst[2] = src[2]&0xffff;
				}
				break;
			case 0x2: // cpysre
				c->icount -= 8;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);

				if (t2f >= 0.0)
					set_rifl(c, opcode, fabs(t1f));
				else
					set_rifl(c, opcode, -fabs(t1f));
				break;
			default:
				(void)0;
			}
			break;

		case 0x70:
			switch((opcode >> 7) & 0xf) {
			case 0x1: // mulo
				c->icount -= 18;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2*t1);
				break;

			case 0x8: // remo
				c->icount -= 37;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, t2%t1);
				break;

			case 0xb: // divo
				c->icount -= 37;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				if (t1 == 0)    // HACK!
					set_ri(c, opcode, 0);
				else
					set_ri(c, opcode, t2/t1);
				break;

			default:
				(void)0;
			}
			break;

		case 0x74:
			switch((opcode >> 7) & 0xf) {
			case 0x1: // muli
				c->icount -= 18;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ((int32_t)t2)*((int32_t)t1));
				break;

			case 0x8: // remi
				c->icount -= 37;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ((int32_t)t2)%((int32_t)t1));
				break;

			case 0x9:{// modi
				int32_t src1, src2, dst;
				c->icount -= 37;
				src1 = (int32_t)get_1_ri(c, opcode);
				src2 = (int32_t)get_2_ri(c, opcode);
				dst = src2 - ((src2/src1)*src1);
				if(((src2*src1) < 0) && (dst != 0))
					dst += src1;
				set_ri(c, opcode, dst);
				break;
			}

			case 0xb: // divi
				c->icount -= 37;
				t1 = get_1_ri(c, opcode);
				t2 = get_2_ri(c, opcode);
				set_ri(c, opcode, ((int32_t)t2)/((int32_t)t1));
				break;

			default:
				(void)0;
			}
			break;

		case 0x78:
			switch((opcode >> 7) & 0xf) {
			case 0xb: // divr
				c->icount -= 35;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, t2f/t1f);
				break;

			case 0xc: // mulr
				c->icount -= 18;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, t2f*t1f);
				break;

			case 0xd: // subr
				c->icount -= 10;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, t2f-t1f);
				break;

			case 0xf: // addr
				c->icount -= 10;
				t1f = get_1_rif(c, opcode);
				t2f = get_2_rif(c, opcode);
				set_rif(c, opcode, t2f+t1f);
				break;

			default:
				(void)0;
			}
			break;

		case 0x79:
			switch((opcode >> 7) & 0xf) {
			case 0xb: // divrl
				c->icount -= 77;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, t2f/t1f);
				break;

			case 0xc: // mulrl
				c->icount -= 36;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, t2f*t1f);
				break;

			case 0xd: // subrl
				c->icount -= 13;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, t2f-t1f);
				break;

			case 0xf: // addrl
				c->icount -= 13;
				t1f = get_1_rifl(c, opcode);
				t2f = get_2_rifl(c, opcode);
				set_rifl(c, opcode, t2f+t1f);
				break;

			default:
				(void)0;
			}
			break;

		case 0x80: { // ldob
			c->icount -= 4;
			u8 v = r8(c, get_ea(c, opcode));
			if(!c->stalled)
				c->r[(opcode>>19)&0x1f] = v;
			break;
		}

		case 0x82: // stob
			c->icount -= 2;
			w8(c, get_ea(c, opcode), c->r[(opcode>>19)&0x1f]);
			break;

		case 0x84: // bx
			c->icount -= 3;
			c->IP = get_ea(c, opcode);
			break;

		case 0x85: // balx
			c->icount -= 5;
			t1 = get_ea(c, opcode);
			c->r[(opcode>>19)&0x1f] = c->IP;
			c->IP = t1;
			break;

		case 0x86: // callx
			t1 = get_ea(c, opcode);
			do_call(c, t1, 0, c->r[I960_SP]);
			break;

		case 0x88: { // ldos
			c->icount -= 4;
			u16 v = i960_read_word_unaligned(c, get_ea(c, opcode));
			if(!c->stalled)
				c->r[(opcode>>19)&0x1f] = v;
			break;
		}

		case 0x8a: // stos
			c->icount -= 2;
			i960_write_word_unaligned(c, get_ea(c, opcode), c->r[(opcode>>19)&0x1f]);
			break;

		case 0x8c: // lda
			c->icount--;
			c->r[(opcode>>19)&0x1f] = get_ea(c, opcode);
			break;

		case 0x90: { // ld
			c->icount -= 4;
			u32 v = i960_read_dword_unaligned(c, get_ea(c, opcode));
			if(!c->stalled)
				c->r[(opcode>>19)&0x1f] = v;
			break;
		}

		case 0x92: // st
			c->icount -= 2;
			i960_write_dword_unaligned(c, get_ea(c, opcode), c->r[(opcode>>19)&0x1f]);
			break;

		case 0x98:{// ldl
			int i;
			c->icount -= 5;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1e;
			for(i=0; i<2; i++) {
				uint16_t pack_second = 0; uint32_t pack_first = i960_read_dword_unaligned_flags(c, t1, &pack_second);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,2,false);
					return;
				}
				c->r[t2+i] = pack_first;
				if(pack_second & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0x9a:{// stl
			int i;
			c->icount -= 3;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1e;
			for(i=0; i<2; i++) {
				uint16_t flags = i960_write_dword_unaligned_flags(c, t1, c->r[t2+i]);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,2,true);
					return;
				}
				if(flags & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0xa0:{// ldt
			int i;
			c->icount -= 6;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1c;
			for(i=0; i<3; i++) {
				uint16_t pack_second = 0; uint32_t pack_first = i960_read_dword_unaligned_flags(c, t1, &pack_second);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,3,false);
					return;
				}
				c->r[t2+i] = pack_first;
				if(pack_second & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0xa2:{// stt
			int i;
			c->icount -= 4;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1c;
			for(i=0; i<3; i++) {
				uint16_t flags = i960_write_dword_unaligned_flags(c, t1, c->r[t2+i]);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,3,true);
					return;
				}
				if(flags & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0xb0:{// ldq
			int i;
			c->icount -= 7;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1c;
			for(i=0; i<4; i++) {
				uint16_t pack_second = 0; uint32_t pack_first = i960_read_dword_unaligned_flags(c, t1, &pack_second);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,4,false);
					return;
				}
				c->r[t2+i] = pack_first;
				if(pack_second & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0xb2:{// stq
			int i;
			c->icount -= 5;
			t1 = get_ea(c, opcode);
			t2 = (opcode>>19)&0x1c;
			for(i=0; i<4; i++) {
				uint16_t flags = i960_write_dword_unaligned_flags(c, t1, c->r[t2+i]);
				if(c->stalled)
				{
					burst_stall_save(c, t1,t2,i,4,true);
					return;
				}
				if(flags & I960_FLAG_BURST)
					t1 += 4;
			}
			break;
		}

		case 0xc0: { // ldib
			c->icount -= 4;
			s8 v = r8(c, get_ea(c, opcode));
			if(!c->stalled)
				c->r[(opcode>>19)&0x1f] = v;
			break;
		}

		case 0xc2: // stib
			c->icount -= 2;
			w8(c, get_ea(c, opcode), c->r[(opcode>>19)&0x1f]);
			break;

		case 0xc8: { // ldis
			c->icount -= 4;
			s16 v = i960_read_word_unaligned(c, get_ea(c, opcode));
			if(!c->stalled)
				c->r[(opcode>>19)&0x1f] = v;
			break;
		}

		case 0xca: // stis
			c->icount -= 2;
			i960_write_word_unaligned(c, get_ea(c, opcode), c->r[(opcode>>19)&0x1f]);
			break;

		default:
			(void)0;
	}

}

static void execute_run(i960_t *c)
{
	uint32_t opcode;

	// delay checking irqs if we are in burst stall mode
	if(c->stall_state.burst_mode == false)
		check_irqs(c);

	while(c->icount > 0) {
		c->PIP = c->IP;
		(void)0;

		opcode = fetch32(c, c->IP);
		c->IP += 4;

		c->stalled = false;

		if(c->stall_state.burst_mode == true)
			execute_burst_stall_op(c, opcode);
		else
			execute_op(c, opcode);
	}
}

static void execute_set_input(i960_t *c, int irqline, int state)
{
	int int_tab =  r32(c, c->PRCB+20);    // interrupt table
	int cpu_pri = (c->PC>>16)&0x1f;
	int vector =0;
	int priority;
	uint32_t pend, word, wordofs;

	// We support the 4 external IRQ lines in "normal" mode only.
	// The i960's interrupt support is a bit more complete than that,
	// but Namco and Sega both went for the cheapest solution.

	switch (irqline)
	{
		case I960_IRQ0:
			vector = c->ICR & 0xff;
			break;

		case I960_IRQ1:
			vector = (c->ICR>>8)&0xff;
			break;

		case I960_IRQ2:
			vector = (c->ICR>>16)&0xff;
			break;

		case I960_IRQ3:
			vector = (c->ICR>>24)&0xff;
			break;
	}

	if(!vector)
	{
		(void)0;
		return;
	}


	priority = vector / 8;

	if(state) {
		// check if we can take this "right now"
		if (((cpu_pri < priority) || (priority == 31)) && (c->immediate_irq == 0))
		{
			c->immediate_irq = 1;
			c->immediate_vector = vector;
			c->immediate_pri = priority;
		}
		else
		{
			// store the interrupt in the "pending" table
			pend = r32(c, int_tab);
			pend |= (1 << priority);
			w32(c, int_tab, pend);

			// now bitfield-ize the vector
			word = ((vector / 32) * 4) + 4;
			wordofs = vector % 32;
			pend = r32(c, int_tab + word);
			pend |= (1 << wordofs);
			w32(c, int_tab + word, pend);
		}

		// and ack it to the core now that it's queued
		if (c->bus.irq_ack) c->bus.irq_ack(c->bus.ctx, irqline, c->IP);
	}
}




void i960_init(i960_t *c, const i960_bus *bus)
{
    memset(c, 0, sizeof(*c));
    if (bus) c->bus = *bus;
}

void i960_reset(i960_t *c)
{
    c->SAT  = r32(c, 0);
    c->PRCB = r32(c, 4);
    c->IP   = r32(c, 12);
    c->PIP  = c->IP;
    c->PC   = 0x001f2002u;
    c->AC   = 0;
    c->ICR  = 0xff000000u;
    c->immediate_irq = 0;
    c->immediate_vector = 0;
    c->immediate_pri = 0;
    c->stalled = false;
    memset(&c->stall_state, 0, sizeof(c->stall_state));
    memset(c->r, 0, sizeof(c->r));
    memset(c->rcache, 0, sizeof(c->rcache));
    memset(c->rcache_frame_addr, 0, sizeof(c->rcache_frame_addr));
    memset(c->fp, 0, sizeof(c->fp));

    c->r[I960_FP] = r32(c, c->PRCB + 24);
    c->r[I960_SP] = c->r[I960_FP] + 64;
    c->rcache_pos = 0;
}

int i960_run(i960_t *c, int cycles)
{
    c->icount = cycles;
    execute_run(c);
    return cycles - c->icount;
}

void i960_set_irq(i960_t *c, int irqline, int state)
{
    execute_set_input(c, irqline, state);
}

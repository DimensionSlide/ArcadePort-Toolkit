/*
 * Analog Devices ADSP-2105 DSP core (pure C99).
 * Ported from MAME 0.276 BSD-3-Clause adsp2100 core
 * (Copyright Aaron Giles, BSD-3-Clause license).
 */
#include "arcadeport/adsp2105.h"
#include <string.h>

#define ZFLAG   0x01
#define NFLAG   0x02
#define VFLAG   0x04
#define CFLAG   0x08
#define SFLAG   0x10
#define QFLAG   0x20
#define MVFLAG  0x40
#define SSFLAG  0x80

#define CLEAR_LINE  0
#define ASSERT_LINE 1

#define ADSP_BIT2(v, s)    ((uint32_t)(((uint64_t)(v) >> (s)) & 1ull))
#define ADSP_BIT3(v, s, w) ((uint32_t)(((uint64_t)(v) >> (s)) & ((1ull << (w)) - 1ull)))
#define ADSP_GET_BIT(_1, _2, _3, NAME, ...) NAME
#define BIT(...) ADSP_GET_BIT(__VA_ARGS__, ADSP_BIT3, ADSP_BIT2)(__VA_ARGS__)

static inline int32_t adsp_sext(uint32_t v, int bits)
{
    uint32_t m = 1u << (bits - 1);
    return (int32_t)(((v & ((1u << bits) - 1u)) ^ m) - m);
}

static inline uint32_t count_leading_zeros_32(uint32_t val) {
    if (!val) return 32;
    uint32_t n = 0;
    while (!(val & 0x80000000u)) { val <<= 1; n++; }
    return n;
}
static inline uint32_t count_leading_ones_32(uint32_t val) { return count_leading_zeros_32(~val); }

static int s_tables_ready = 0;
static uint16_t s_reverse_table[0x4000];
static uint16_t s_mask_table[0x4000];
static uint8_t  s_condition_table[0x1000];

static void create_tables(void)
{
    if (s_tables_ready) return;
    s_tables_ready = 1;
    for (int i = 0; i < 0x4000; i++) {
        uint16_t d = 0;
        d |= (uint16_t)((i >> 13) & 0x0001);
        d |= (uint16_t)((i >> 11) & 0x0002);
        d |= (uint16_t)((i >> 9)  & 0x0004);
        d |= (uint16_t)((i >> 7)  & 0x0008);
        d |= (uint16_t)((i >> 5)  & 0x0010);
        d |= (uint16_t)((i >> 3)  & 0x0020);
        d |= (uint16_t)((i >> 1)  & 0x0040);
        d |= (uint16_t)((i << 1)  & 0x0080);
        d |= (uint16_t)((i << 3)  & 0x0100);
        d |= (uint16_t)((i << 5)  & 0x0200);
        d |= (uint16_t)((i << 7)  & 0x0400);
        d |= (uint16_t)((i << 9)  & 0x0800);
        d |= (uint16_t)((i << 11) & 0x1000);
        d |= (uint16_t)((i << 13) & 0x2000);
        s_reverse_table[i] = d;
    }
    for (int i = 0; i < 0x4000; i++) {
        if (i > 0x2000)      s_mask_table[i] = 0x0000;
        else if (i > 0x1000) s_mask_table[i] = 0x2000;
        else if (i > 0x0800) s_mask_table[i] = 0x3000;
        else if (i > 0x0400) s_mask_table[i] = 0x3800;
        else if (i > 0x0200) s_mask_table[i] = 0x3c00;
        else if (i > 0x0100) s_mask_table[i] = 0x3e00;
        else if (i > 0x0080) s_mask_table[i] = 0x3f00;
        else if (i > 0x0040) s_mask_table[i] = 0x3f80;
        else if (i > 0x0020) s_mask_table[i] = 0x3fc0;
        else if (i > 0x0010) s_mask_table[i] = 0x3fe0;
        else if (i > 0x0008) s_mask_table[i] = 0x3ff0;
        else if (i > 0x0004) s_mask_table[i] = 0x3ff8;
        else if (i > 0x0002) s_mask_table[i] = 0x3ffc;
        else if (i > 0x0001) s_mask_table[i] = 0x3ffe;
        else                 s_mask_table[i] = 0x3fff;
    }
    for (int i = 0; i < 0x100; i++) {
        int az = ((i & 0x01) != 0);
        int an = ((i & 0x02) != 0);
        int av = ((i & 0x04) != 0);
        int ac = ((i & 0x08) != 0);
        int mv = ((i & 0x40) != 0);
        int as = ((i & 0x10) != 0);
        s_condition_table[i | 0x000] = (uint8_t)az;
        s_condition_table[i | 0x100] = (uint8_t)!az;
        s_condition_table[i | 0x200] = (uint8_t)!((an ^ av) | az);
        s_condition_table[i | 0x300] = (uint8_t)((an ^ av) | az);
        s_condition_table[i | 0x400] = (uint8_t)(an ^ av);
        s_condition_table[i | 0x500] = (uint8_t)!(an ^ av);
        s_condition_table[i | 0x600] = (uint8_t)av;
        s_condition_table[i | 0x700] = (uint8_t)!av;
        s_condition_table[i | 0x800] = (uint8_t)ac;
        s_condition_table[i | 0x900] = (uint8_t)!ac;
        s_condition_table[i | 0xa00] = (uint8_t)as;
        s_condition_table[i | 0xb00] = (uint8_t)!as;
        s_condition_table[i | 0xc00] = (uint8_t)mv;
        s_condition_table[i | 0xd00] = (uint8_t)!mv;
        s_condition_table[i | 0xf00] = 1;
    }
}

static inline uint16_t data_read(adsp2105_t *cpu, uint32_t addr) {
    return cpu->bus.dm_read ? cpu->bus.dm_read(cpu->bus.ctx, addr & 0x3fffu) : 0;
}
static inline void data_write(adsp2105_t *cpu, uint32_t addr, uint16_t data) {
    if (cpu->bus.dm_write) cpu->bus.dm_write(cpu->bus.ctx, addr & 0x3fffu, data);
}
static inline uint16_t io_read(adsp2105_t *cpu, uint32_t addr) { (void)cpu; (void)addr; return 0; }
static inline void io_write(adsp2105_t *cpu, uint32_t addr, uint16_t data) { (void)cpu; (void)addr; (void)data; }
static inline uint32_t program_read(adsp2105_t *cpu, uint32_t addr) {
    return cpu->bus.pm_read ? (cpu->bus.pm_read(cpu->bus.ctx, addr & 0x3fffu) & 0xffffffu) : 0;
}
static inline void program_write(adsp2105_t *cpu, uint32_t addr, uint32_t data) {
    if (cpu->bus.pm_write) cpu->bus.pm_write(cpu->bus.ctx, addr & 0x3fffu, data & 0xffffffu);
}
static inline uint32_t opcode_read(adsp2105_t *cpu) {
    return program_read(cpu, cpu->pc);
}

static void check_irqs(adsp2105_t *cpu);


// license:BSD-3-Clause
// copyright-holders:Aaron Giles
/*===========================================================================
    ASTAT -- ALU/MAC status register
===========================================================================*/

// extracts flags
#define GET_SS          (cpu->astat & SSFLAG)
#define GET_MV          (cpu->astat & MVFLAG)
#define GET_Q           (cpu->astat &  QFLAG)
#define GET_S           (cpu->astat &  SFLAG)
#define GET_C           (cpu->astat &  CFLAG)
#define GET_V           (cpu->astat &  VFLAG)
#define GET_N           (cpu->astat &  NFLAG)
#define GET_Z           (cpu->astat &  ZFLAG)

// clears flags
#define CLR_SS          (cpu->astat &= ~SSFLAG)
#define CLR_MV          (cpu->astat &= ~MVFLAG)
#define CLR_Q           (cpu->astat &=  ~QFLAG)
#define CLR_S           (cpu->astat &=  ~SFLAG)
#define CLR_C           (cpu->astat &=  ~CFLAG)
#define CLR_V           (cpu->astat &=  ~VFLAG)
#define CLR_N           (cpu->astat &=  ~NFLAG)
#define CLR_Z           (cpu->astat &=  ~ZFLAG)

// sets flags
#define SET_SS          (cpu->astat |= SSFLAG)
#define SET_MV          (cpu->astat |= MVFLAG)
#define SET_Q           (cpu->astat |=  QFLAG)
#define SET_S           (cpu->astat |=  SFLAG)
#define SET_C           (cpu->astat |=  CFLAG)
#define SET_V           (cpu->astat |=  VFLAG)
#define SET_Z           (cpu->astat |=  ZFLAG)
#define SET_N           (cpu->astat |=  NFLAG)

// flag clearing; must be done before setting
#define CLR_FLAGS       (cpu->astat &= cpu->astat_clear)

// compute flags
#define CALC_Z(r)       (cpu->astat |= ((r & 0xffff) == 0))
#define CALC_N(r)       (cpu->astat |= (r >> 14) & 0x02)
#define CALC_V(s,d,r)   (cpu->astat |= ((s ^ d ^ r ^ (r >> 1)) >> 13) & 0x04)
#define CALC_C(r)       (cpu->astat |= (r >> 13) & 0x08)
#define CALC_C_SUB(r)   (cpu->astat |= (~r >> 13) & 0x08)
#define CALC_NZ(r)      CLR_FLAGS; CALC_N(r); CALC_Z(r)
#define CALC_NZV(s,d,r) CLR_FLAGS; CALC_N(r); CALC_Z(r); CALC_V(s,d,r)
#define CALC_NZVC(s,d,r) CLR_FLAGS; CALC_N(r); CALC_Z(r); CALC_V(s,d,r); CALC_C(r)
#define CALC_NZVC_SUB(s,d,r) CLR_FLAGS; CALC_N(r); CALC_Z(r); CALC_V(s,d,r); CALC_C_SUB(r)

// ADSP-218x constants
static const int32_t constants[] =
{
	0x0001, 0xfffe, 0x0002, 0xfffd, 0x0004, 0xfffb, 0x0008, 0xfff7,
	0x0010, 0xffef, 0x0020, 0xffdf, 0x0040, 0xffbf, 0x0080, 0xff7f,
	0x0100, 0xfeff, 0x0200, 0xfdff, 0x0400, 0xfbff, 0x0800, 0xf7ff,
	0x1000, 0xefff, 0x2000, 0xdfff, 0x4000, 0xbfff, 0x8000, 0x7fff
};



/*===========================================================================
    MSTAT -- ALU/MAC control register
===========================================================================*/

// flag definitions
enum : uint32_t
{
	MSTAT_BANK      = 0x01,             // register bank select
	MSTAT_REVERSE   = 0x02,             // bit-reverse addressing enable (DAG1)
	MSTAT_STICKYV   = 0x04,             // sticky ALU overflow enable
	MSTAT_SATURATE  = 0x08,             // AR saturation mode enable
	MSTAT_INTEGER   = 0x10,             // MAC result placement; 0=fractional, 1=integer
	MSTAT_TIMER     = 0x20,             // timer enable
	MSTAT_GOMODE    = 0x40              // go mode enable
};

// you must call this in order to change MSTAT
static inline void update_mstat(adsp2105_t *cpu)
{
	if ((cpu->mstat ^ cpu->mstat_prev) & MSTAT_BANK)
	{
		adsp2105_core temp = cpu->core;
		cpu->core = cpu->alt;
		cpu->alt = temp;
	}
	if ((cpu->mstat ^ cpu->mstat_prev) & MSTAT_TIMER)
		if (cpu->bus.timer_enable) cpu->bus.timer_enable(cpu->bus.ctx, ((cpu->mstat & MSTAT_TIMER) ? 1 : 0) != 0);
	if (cpu->mstat & MSTAT_STICKYV)
		cpu->astat_clear = ~(CFLAG | NFLAG | ZFLAG);
	else
		cpu->astat_clear = ~(CFLAG | VFLAG | NFLAG | ZFLAG);
	cpu->mstat_prev = cpu->mstat;
}


/*===========================================================================
    SSTAT -- stack status register
===========================================================================*/

// flag definitions
enum : uint32_t
{
	PC_EMPTY        = 0x01,            // PC stack empty
	PC_OVER         = 0x02,            // PC stack overflow
	COUNT_EMPTY     = 0x04,            // count stack empty
	COUNT_OVER      = 0x08,            // count stack overflow
	STATUS_EMPTY    = 0x10,            // status stack empty
	STATUS_OVER     = 0x20,            // status stack overflow
	LOOP_EMPTY      = 0x40,            // loop stack empty
	LOOP_OVER       = 0x80             // loop stack overflow
};


/*===========================================================================
    PC stack handlers
===========================================================================*/

static inline uint32_t pc_stack_top(adsp2105_t *cpu)
{
	if (cpu->pc_sp > 0)
		return cpu->pc_stack[cpu->pc_sp - 1];
	else
		return cpu->pc_stack[0];
}

static inline void set_pc_stack_top(adsp2105_t *cpu, uint32_t top)
{
	if (cpu->pc_sp > 0)
		cpu->pc_stack[cpu->pc_sp - 1] = top;
	else
		cpu->pc_stack[0] = top;
}

static inline void pc_stack_push(adsp2105_t *cpu)
{
	if (cpu->pc_sp < ADSP2105_PC_STACK_DEPTH)
	{
		cpu->pc_stack[cpu->pc_sp] = cpu->pc;
		cpu->pc_sp++;
		cpu->sstat &= ~PC_EMPTY;
	}
	else
		cpu->sstat |= PC_OVER;
}

static inline void pc_stack_push_val(adsp2105_t *cpu, uint32_t val)
{
	if (cpu->pc_sp < ADSP2105_PC_STACK_DEPTH)
	{
		cpu->pc_stack[cpu->pc_sp] = val;
		cpu->pc_sp++;
		cpu->sstat &= ~PC_EMPTY;
	}
	else
		cpu->sstat |= PC_OVER;
}

static inline void pc_stack_pop(adsp2105_t *cpu)
{
	if (cpu->pc_sp > 0)
	{
		cpu->pc_sp--;
		if (cpu->pc_sp == 0)
			cpu->sstat |= PC_EMPTY;
	}
	cpu->pc = cpu->pc_stack[cpu->pc_sp];
}

static inline uint32_t pc_stack_pop_val(adsp2105_t *cpu)
{
	if (cpu->pc_sp > 0)
	{
		cpu->pc_sp--;
		if (cpu->pc_sp == 0)
			cpu->sstat |= PC_EMPTY;
	}
	return cpu->pc_stack[cpu->pc_sp];
}


/*===========================================================================
    CNTR stack handlers
===========================================================================*/

static inline uint32_t cntr_stack_top(adsp2105_t *cpu)
{
	if (cpu->cntr_sp > 0)
		return cpu->cntr_stack[cpu->cntr_sp - 1];
	else
		return cpu->cntr_stack[0];
}

static inline void cntr_stack_push(adsp2105_t *cpu)
{
	if (cpu->cntr_sp < ADSP2105_CNTR_STACK_DEPTH)
	{
		cpu->cntr_stack[cpu->cntr_sp] = cpu->cntr;
		cpu->cntr_sp++;
		cpu->sstat &= ~COUNT_EMPTY;
	}
	else
		cpu->sstat |= COUNT_OVER;
}

static inline void cntr_stack_pop(adsp2105_t *cpu)
{
	if (cpu->cntr_sp > 0)
	{
		cpu->cntr_sp--;
		if (cpu->cntr_sp == 0)
			cpu->sstat |= COUNT_EMPTY;
	}
	cpu->cntr = cpu->cntr_stack[cpu->cntr_sp];
}


/*===========================================================================
    LOOP stack handlers
===========================================================================*/

static inline uint32_t loop_stack_top(adsp2105_t *cpu)
{
	if (cpu->loop_sp > 0)
		return cpu->loop_stack[cpu->loop_sp - 1];
	else
		return cpu->loop_stack[0];
}

static inline void loop_stack_push(adsp2105_t *cpu, uint32_t value)
{
	if (cpu->loop_sp < ADSP2105_LOOP_STACK_DEPTH)
	{
		cpu->loop_stack[cpu->loop_sp] = value;
		cpu->loop_sp++;
		cpu->loop = value >> 4;
		cpu->loop_condition = value & 15;
		cpu->sstat &= ~LOOP_EMPTY;
	}
	else
		cpu->sstat |= LOOP_OVER;
}

static inline void loop_stack_pop(adsp2105_t *cpu)
{
	if (cpu->loop_sp > 0)
	{
		cpu->loop_sp--;
		if (cpu->loop_sp == 0)
		{
			cpu->loop = 0xffff;
			cpu->loop_condition = 0;
			cpu->sstat |= LOOP_EMPTY;
		}
		else
		{
			cpu->loop = cpu->loop_stack[cpu->loop_sp - 1] >> 4;
			cpu->loop_condition = cpu->loop_stack[cpu->loop_sp - 1] & 15;
		}
	}
}


/*===========================================================================
    STAT stack handlers
===========================================================================*/

static inline void stat_stack_push(adsp2105_t *cpu)
{
	if (cpu->stat_sp < ADSP2105_STAT_STACK_DEPTH)
	{
		cpu->stat_stack[cpu->stat_sp][0] = cpu->mstat;
		cpu->stat_stack[cpu->stat_sp][1] = cpu->imask;
		cpu->stat_stack[cpu->stat_sp][2] = cpu->astat;
		cpu->stat_sp++;
		cpu->sstat &= ~STATUS_EMPTY;
	}
	else
		cpu->sstat |= STATUS_OVER;
}

static inline void stat_stack_pop(adsp2105_t *cpu)
{
	if (cpu->stat_sp > 0)
	{
		cpu->stat_sp--;
		if (cpu->stat_sp == 0)
			cpu->sstat |= STATUS_EMPTY;
	}
	cpu->mstat = cpu->stat_stack[cpu->stat_sp][0];
	update_mstat(cpu);
	cpu->imask = cpu->stat_stack[cpu->stat_sp][1];
	cpu->astat = cpu->stat_stack[cpu->stat_sp][2];
	check_irqs(cpu);
}



/*===========================================================================
    condition code checking
===========================================================================*/

// gcc doesn't want to inline this, so we use a macro
#define condition(cpu, c) (((c) != 14) ? (s_condition_table[((c) << 8) | cpu->astat]) : slow_condition(cpu))

/*
static inline int condition(adsp2105_t *cpu, int c)
{
    if (c != 14)
        return s_condition_table[((c) << 8) | cpu->astat];
    else
        return slow_condition(cpu);
}
*/

static int slow_condition(adsp2105_t *cpu)
{
	if ((int32_t)--cpu->cntr > 0)
		return 1;
	else
	{
		cntr_stack_pop(cpu);
		return 0;
	}
}



/*===========================================================================
    register writing
===========================================================================*/

static inline void update_i(adsp2105_t *cpu, int which)
{
	cpu->base[which] = cpu->i[which] & cpu->lmask[which];
}

static inline void update_l(adsp2105_t *cpu, int which)
{
	cpu->lmask[which] = s_mask_table[cpu->l[which] & 0x3fff];
	cpu->base[which] = cpu->i[which] & cpu->lmask[which];
}

static inline void update_dmovlay(adsp2105_t *cpu)
{
	(void)(0);
}

static void write_reg0(adsp2105_t *cpu, int regnum, int32_t val)
{
	switch (regnum)
	{
		case 0x00:  cpu->core.ax0.s = val;                 break;
		case 0x01:  cpu->core.ax1.s = val;                 break;
		case 0x02:  cpu->core.mx0.s = val;                 break;
		case 0x03:  cpu->core.mx1.s = val;                 break;
		case 0x04:  cpu->core.ay0.s = val;                 break;
		case 0x05:  cpu->core.ay1.s = val;                 break;
		case 0x06:  cpu->core.my0.s = val;                 break;
		case 0x07:  cpu->core.my1.s = val;                 break;
		case 0x08:  cpu->core.si.s = val;                  break;
		case 0x09:  cpu->core.se.s = (int8_t)val;            break;
		case 0x0a:  cpu->core.ar.s = val;                  break;
		case 0x0b:  cpu->core.mr.mrx.mr0.s = val;          break;
		case 0x0c:  cpu->core.mr.mrx.mr1.s = val; cpu->core.mr.mrx.mr2.s = (int16_t)val >> 15;  break;
		case 0x0d:  cpu->core.mr.mrx.mr2.s = (int8_t)val;    break;
		case 0x0e:  cpu->core.sr.srx.sr0.s = val;          break;
		case 0x0f:  cpu->core.sr.srx.sr1.s = val;          break;
	}
}

static void write_reg1(adsp2105_t *cpu, int regnum, int32_t val)
{
	int index = regnum & 3;
	switch (regnum >> 2)
	{
		case 0:
			cpu->i[index] = val & 0x3fff;
			update_i(cpu, index);
			break;

		case 1:
			cpu->m[index] = adsp_sext(val, 14);
			break;

		case 2:
			cpu->l[index] = val & 0x3fff;
			update_l(cpu, index);
			break;

		case 3:
			if (0) // ADSP2181 Overlay register
			{
				switch (index)
				{
					case 2:
						(void)val;
						//update_pmovlay();
						break;
					case 3:
						(void)val;
						(void)0;
						break;
					default:
						(void)0;
						break;
				}
			}
			else
				(void)0;
			break;
	}
}

static void write_reg2(adsp2105_t *cpu, int regnum, int32_t val)
{
	int index = 4 + (regnum & 3);
	switch (regnum >> 2)
	{
		case 0:
			cpu->i[index] = val & 0x3fff;
			update_i(cpu, index);
			break;

		case 1:
			cpu->m[index] = adsp_sext(val, 14);
			break;

		case 2:
			cpu->l[index] = val & 0x3fff;
			update_l(cpu, index);
			break;

		case 3:
			(void)0;
			break;
	}
}

static void write_reg3(adsp2105_t *cpu, int regnum, int32_t val)
{
	switch (regnum)
	{
		case 0x00:  cpu->astat = val & 0x00ff;                         break;
		case 0x01:  cpu->mstat = val & 0x7f; update_mstat(cpu);   break;
		case 0x03:  cpu->imask = val & 0x3f; check_irqs(cpu);     break;
		case 0x04:  cpu->icntl = val & 0x001f; check_irqs(cpu);           break;
		case 0x05:  cntr_stack_push(cpu); cpu->cntr = val & 0x3fff;       break;
		case 0x06:  cpu->core.sb.s = adsp_sext(val, 5);               break;
		case 0x07:  cpu->px = val;                                     break;
		case 0x09:  if (cpu->bus.sport_tx) cpu->bus.sport_tx(cpu->bus.ctx, 0, (uint16_t)(val));                  break;
		case 0x0b:  if (cpu->bus.sport_tx) cpu->bus.sport_tx(cpu->bus.ctx, 1, (uint16_t)(val));                  break;
		case 0x0c:
			cpu->ifc = val;
			if (0)
			{
				// clear timer
				if (BIT(val, 1)) cpu->irq_latch[ADSP2105_IRQ_IRQ0] = 0;
				if (BIT(val, 2)) cpu->irq_latch[ADSP2105_IRQ_IRQ1] = 0;
				if (BIT(val, 3)) cpu->irq_latch[ADSP2105_IRQ_BDMA] = 0;
				if (BIT(val, 4)) cpu->irq_latch[ADSP2105_IRQ_IRQE] = 0;
				if (BIT(val, 5)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_RX] = 0;
				if (BIT(val, 6)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_TX] = 0;
				if (BIT(val, 7)) cpu->irq_latch[ADSP2105_IRQ_IRQ2] = 0;
				// force timer
				if (BIT(val, 9)) cpu->irq_latch[ADSP2105_IRQ_IRQ0] = 1;
				if (BIT(val, 10)) cpu->irq_latch[ADSP2105_IRQ_IRQ1] = 1;
				if (BIT(val, 11)) cpu->irq_latch[ADSP2105_IRQ_BDMA] = 1;
				if (BIT(val, 12)) cpu->irq_latch[ADSP2105_IRQ_IRQE] = 1;
				if (BIT(val, 13)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_RX] = 1;
				if (BIT(val, 14)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_TX] = 1;
				if (BIT(val, 15)) cpu->irq_latch[ADSP2105_IRQ_IRQ2] = 1;
			}
			else
			{
				// clear timer
				if (BIT(val, 1)) cpu->irq_latch[ADSP2105_IRQ_IRQ0] = 0;
				if (BIT(val, 2)) cpu->irq_latch[ADSP2105_IRQ_IRQ1] = 0;
				if (BIT(val, 3)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_RX] = 0;
				if (BIT(val, 4)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_TX] = 0;
				if (BIT(val, 5)) cpu->irq_latch[ADSP2105_IRQ_IRQ2] = 0;
				// set timer
				if (BIT(val, 7)) cpu->irq_latch[ADSP2105_IRQ_IRQ0] = 1;
				if (BIT(val, 8)) cpu->irq_latch[ADSP2105_IRQ_IRQ1] = 1;
				if (BIT(val, 9)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_RX] = 1;
				if (BIT(val, 10)) cpu->irq_latch[ADSP2105_IRQ_SPORT0_TX] = 1;
				if (BIT(val, 11)) cpu->irq_latch[ADSP2105_IRQ_IRQ2] = 1;
			}
			check_irqs(cpu);
			break;
		case 0x0d:  cpu->cntr = val & 0x3fff;              break;
		case 0x0f:  pc_stack_push_val(cpu, val & 0x3fff);    break;
		default:    (void)0; break;
	}
}

#define WRITE_REG(adsp,grp,reg,val) ((this->*wr_reg[grp][reg])(val))



/*===========================================================================
    register reading
===========================================================================*/

static int32_t read_reg0(adsp2105_t *cpu, int regnum)
{
	return *cpu->read0_ptr[regnum];
}

static int32_t read_reg1(adsp2105_t *cpu, int regnum)
{
	int32_t ret = *cpu->read1_ptr[regnum];
	// ADSP2181 Overlay register
	if ((0) && (regnum >= 0xe))
	{
		switch (regnum)
		{
			case 0xe: ret = 0; break;
			case 0xf: ret = 0; break;
			default:                   break;
		}
	}

	return ret;
}

static int32_t read_reg2(adsp2105_t *cpu, int regnum)
{
	return *cpu->read2_ptr[regnum];
}

static int32_t read_reg3(adsp2105_t *cpu, int regnum)
{
	switch (regnum)
	{
		case 0x00:  return cpu->astat;
		case 0x01:  return cpu->mstat;
		case 0x02:  return cpu->sstat;
		case 0x03:  return cpu->imask;
		case 0x04:  return cpu->icntl;
		case 0x05:  return cpu->cntr;
		case 0x06:  return cpu->core.sb.s;
		case 0x07:  return cpu->px;
		case 0x08:  return (cpu->bus.sport_rx ? cpu->bus.sport_rx(cpu->bus.ctx, 0) : 0);
		case 0x0a:  return (cpu->bus.sport_rx ? cpu->bus.sport_rx(cpu->bus.ctx, 1) : 0);
		case 0x0f:  return pc_stack_pop_val(cpu);
		default:    (void)0; return 0;
	}
}



/*===========================================================================
    Modulus addressing logic
===========================================================================*/

static inline void modify_address(adsp2105_t *cpu, uint32_t ireg, uint32_t mreg)
{
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;
}



/*===========================================================================
    Data memory accessors
===========================================================================*/

static inline void data_write_dag1(adsp2105_t *cpu, uint32_t op, int32_t val)
{
	uint32_t ireg = BIT(op, 2, 2);
	uint32_t mreg = BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];

	if ( cpu->mstat & MSTAT_REVERSE )
	{
		uint32_t ir = s_reverse_table[ i & 0x3fff ];
		data_write(cpu, ir, val);
	}
	else
		data_write(cpu, i, val);

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;

	cpu->i[ireg] = i;
}


static inline uint32_t data_read_dag1(adsp2105_t *cpu, uint32_t op)
{
	uint32_t ireg = BIT(op, 2, 2);
	uint32_t mreg = BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];
	uint32_t res;

	if (cpu->mstat & MSTAT_REVERSE)
	{
		uint32_t ir = s_reverse_table[i & 0x3fff];
		res = data_read(cpu, ir);
	}
	else
		res = data_read(cpu, i);

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;

	return res;
}

static inline void data_write_dag2(adsp2105_t *cpu, uint32_t op, int32_t val)
{
	uint32_t ireg = 4 + BIT(op, 2, 2);
	uint32_t mreg = 4 + BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];

	data_write(cpu, i, val);

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;
}


static inline uint32_t data_read_dag2(adsp2105_t *cpu, uint32_t op)
{
	uint32_t ireg = 4 + BIT(op, 2, 2);
	uint32_t mreg = 4 + BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];

	uint32_t res = data_read(cpu, i);

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;

	return res;
}

/*===========================================================================
    Program memory accessors
===========================================================================*/

static inline void pgm_write_dag2(adsp2105_t *cpu, uint32_t op, int32_t val)
{
	uint32_t ireg = 4 + BIT(op, 2, 2);
	uint32_t mreg = 4 + BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];

	program_write(cpu, i, (val << 8) | cpu->px);

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;
}


static inline uint32_t pgm_read_dag2(adsp2105_t *cpu, uint32_t op)
{
	uint32_t ireg = 4 + BIT(op, 2, 2);
	uint32_t mreg = 4 + BIT(op, 0, 2);
	uint32_t base = cpu->base[ireg];
	uint32_t i = cpu->i[ireg];
	uint32_t l = cpu->l[ireg];
	uint32_t res;

	res = program_read(cpu, i);
	cpu->px = res;
	res >>= 8;

	i = (i + cpu->m[mreg]) & 0x3fff;
	if (i < base) i += l;
	else if (i >= base + l) i -= l;
	cpu->i[ireg] = i;

	return res;
}



/*===========================================================================
    register reading
===========================================================================*/

#define ALU_GETXREG_UNSIGNED(x) (*(uint16_t *)cpu->alu_xregs[x])
#define ALU_GETYREG_UNSIGNED(y) (*(uint16_t *)cpu->alu_yregs[y])

#define MAC_GETXREG_UNSIGNED(x) (*(uint16_t *)cpu->mac_xregs[x])
#define MAC_GETXREG_SIGNED(x)   (*( int16_t *)cpu->mac_xregs[x])
#define MAC_GETYREG_UNSIGNED(y) (*(uint16_t *)cpu->mac_yregs[y])
#define MAC_GETYREG_SIGNED(y)   (*( int16_t *)cpu->mac_yregs[y])

#define SHIFT_GETXREG_UNSIGNED(x) (*(uint16_t *)cpu->shift_xregs[x])
#define SHIFT_GETXREG_SIGNED(x)   (*( int16_t *)cpu->shift_xregs[x])



/*===========================================================================
    ALU operations (result in AR)
===========================================================================*/

static void alu_op_ar(adsp2105_t *cpu, uint32_t op)
{
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = BIT(op, 11, 2);
	int32_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// Y                Clear when y = 0
			res = ALU_GETYREG_UNSIGNED(yop);
			CALC_NZ(res);
			break;
		case 0x01:
			// Y + 1            PASS 1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop + 1;
			CALC_NZ(res);
			if (yop == 0x7fff) SET_V;
			else if (yop == 0xffff) SET_C;
			break;
		case 0x02:
			// X + Y + C
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			yop += GET_C >> 3;
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x03:
			// X + Y            X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x04:
			// NOT Y
			res = ALU_GETYREG_UNSIGNED(yop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x05:
			// -Y
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = -yop;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			if (yop == 0x0000) SET_C;
			break;
		case 0x06:
			// X - Y + C - 1    X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x07:
			// X - Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x08:
			// Y - 1            PASS -1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - 1;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			else if (yop == 0x0000) SET_C;
			break;
		case 0x09:
			// Y - X            -X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0a:
			// Y - X + C - 1    -X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0b:
			// NOT X
			res = ALU_GETXREG_UNSIGNED(xop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x0c:
			// X AND Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop & yop;
			CALC_NZ(res);
			break;
		case 0x0d:
			// X OR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop | yop;
			CALC_NZ(res);
			break;
		case 0x0e:
			// X XOR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop ^ yop;
			CALC_NZ(res);
			break;
		case 0x0f:
			// ABS X
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = (xop & 0x8000) ? -xop : xop;
			CLR_FLAGS;
			CLR_S;
			if (xop == 0) SET_Z;
			if (xop == 0x8000) SET_N, SET_V;
			if (xop & 0x8000) SET_S;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// saturate
	if ((cpu->mstat & MSTAT_SATURATE) && GET_V) res = GET_C ? -32768 : 32767;

	// set the final value
	cpu->core.ar.u = res;
}



/*===========================================================================
    ALU operations (result in AR, constant yop)
===========================================================================*/

static void alu_op_ar_const(adsp2105_t *cpu, uint32_t op)
{
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = constants[BIT(op, 5, 3) | BIT(op, 11, 2) << 3];
	int32_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// Y                Clear when y = 0
			res = yop;
			CALC_NZ(res);
			break;
		case 0x01:
			// Y + 1            PASS 1 when y = 0
			res = yop + 1;
			CALC_NZ(res);
			if (yop == 0x7fff) SET_V;
			else if (yop == 0xffff) SET_C;
			break;
		case 0x02:
			// X + Y + C
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop += GET_C >> 3;
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x03:
			// X + Y            X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x04:
			// NOT Y
			res = yop ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x05:
			// -Y
			res = -yop;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			if (yop == 0x0000) SET_C;
			break;
		case 0x06:
			// X - Y + C - 1    X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop - yop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x07:
			// X - Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop - yop;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x08:
			// Y - 1            PASS -1 when y = 0
			res = yop - 1;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			else if (yop == 0x0000) SET_C;
			break;
		case 0x09:
			// Y - X            -X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = yop - xop;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0a:
			// Y - X + C - 1    -X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = yop - xop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0b:
			// NOT X
			res = ALU_GETXREG_UNSIGNED(xop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x0c:
			// X AND Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop & yop;
			CALC_NZ(res);
			break;
		case 0x0d:
			// X OR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop | yop;
			CALC_NZ(res);
			break;
		case 0x0e:
			// X XOR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop ^ yop;
			CALC_NZ(res);
			break;
		case 0x0f:
			// ABS X
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = (xop & 0x8000) ? -xop : xop;
			CLR_FLAGS;
			CLR_S;
			if (xop == 0) SET_Z;
			if (xop == 0x8000) SET_N, SET_V;
			if (xop & 0x8000) SET_S;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// saturate
	if ((cpu->mstat & MSTAT_SATURATE) && GET_V) res = GET_C ? -32768 : 32767;

	// set the final value
	cpu->core.ar.u = res;
}



/*===========================================================================
    ALU operations (result in AF)
===========================================================================*/

static void alu_op_af(adsp2105_t *cpu, uint32_t op)
{
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = BIT(op, 11, 2);
	int32_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// Y                Clear when y = 0
			res = ALU_GETYREG_UNSIGNED(yop);
			CALC_NZ(res);
			break;
		case 0x01:
			// Y + 1            PASS 1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop + 1;
			CALC_NZ(res);
			if (yop == 0x7fff) SET_V;
			else if (yop == 0xffff) SET_C;
			break;
		case 0x02:
			// X + Y + C
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			yop += GET_C >> 3;
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x03:
			// X + Y            X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x04:
			// NOT Y
			res = ALU_GETYREG_UNSIGNED(yop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x05:
			// -Y
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = -yop;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			if (yop == 0x0000) SET_C;
			break;
		case 0x06:
			// X - Y + C - 1    X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x07:
			// X - Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x08:
			// Y - 1            PASS -1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - 1;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			else if (yop == 0x0000) SET_C;
			break;
		case 0x09:
			// Y - X            -X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0a:
			// Y - X + C - 1    -X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0b:
			// NOT X
			res = ALU_GETXREG_UNSIGNED(xop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x0c:
			// X AND Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop & yop;
			CALC_NZ(res);
			break;
		case 0x0d:
			// X OR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop | yop;
			CALC_NZ(res);
			break;
		case 0x0e:
			// X XOR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop ^ yop;
			CALC_NZ(res);
			break;
		case 0x0f:
			// ABS X
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = (xop & 0x8000) ? -xop : xop;
			CLR_FLAGS;
			CLR_S;
			if (xop == 0) SET_Z;
			if (xop == 0x8000) SET_N, SET_V;
			if (xop & 0x8000) SET_S;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	cpu->core.af.u = res;
}



/*===========================================================================
    ALU operations (result in AF, constant yop)
===========================================================================*/

static void alu_op_af_const(adsp2105_t *cpu, uint32_t op)
{
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = constants[BIT(op, 5, 3) | BIT(op, 11, 2) << 3];
	int32_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// Y                Clear when y = 0
			res = yop;
			CALC_NZ(res);
			break;
		case 0x01:
			// Y + 1            PASS 1 when y = 0
			res = yop + 1;
			CALC_NZ(res);
			if (yop == 0x7fff) SET_V;
			else if (yop == 0xffff) SET_C;
			break;
		case 0x02:
			// X + Y + C
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop += GET_C >> 3;
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x03:
			// X + Y            X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x04:
			// NOT Y
			res = yop ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x05:
			// -Y
			res = -yop;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			if (yop == 0x0000) SET_C;
			break;
		case 0x06:
			// X - Y + C - 1    X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop - yop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x07:
			// X - Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop - yop;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x08:
			// Y - 1            PASS -1 when y = 0
			res = yop - 1;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			else if (yop == 0x0000) SET_C;
			break;
		case 0x09:
			// Y - X            -X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = yop - xop;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0a:
			// Y - X + C - 1    -X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = yop - xop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0b:
			// NOT X
			res = ALU_GETXREG_UNSIGNED(xop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x0c:
			// X AND Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop & yop;
			CALC_NZ(res);
			break;
		case 0x0d:
			// X OR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop | yop;
			CALC_NZ(res);
			break;
		case 0x0e:
			// X XOR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = xop ^ yop;
			CALC_NZ(res);
			break;
		case 0x0f:
			// ABS X
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = (xop & 0x8000) ? -xop : xop;
			CLR_FLAGS;
			CLR_S;
			if (xop == 0) SET_Z;
			if (xop == 0x8000) SET_N, SET_V;
			if (xop & 0x8000) SET_S;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	cpu->core.af.u = res;
}



/*===========================================================================
    ALU operations (no result)
===========================================================================*/

static void alu_op_none(adsp2105_t *cpu, uint32_t op)
{
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = BIT(op, 11, 2);
	int32_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// Y                Clear when y = 0
			res = ALU_GETYREG_UNSIGNED(yop);
			CALC_NZ(res);
			break;
		case 0x01:
			// Y + 1            PASS 1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop + 1;
			CALC_NZ(res);
			if (yop == 0x7fff) SET_V;
			else if (yop == 0xffff) SET_C;
			break;
		case 0x02:
			// X + Y + C
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			yop += GET_C >> 3;
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x03:
			// X + Y            X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop + yop;
			CALC_NZVC(xop, yop, res);
			break;
		case 0x04:
			// NOT Y
			res = ALU_GETYREG_UNSIGNED(yop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x05:
			// -Y
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = -yop;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			if (yop == 0x0000) SET_C;
			break;
		case 0x06:
			// X - Y + C - 1    X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x07:
			// X - Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop - yop;
			CALC_NZVC_SUB(xop, yop, res);
			break;
		case 0x08:
			// Y - 1            PASS -1 when y = 0
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - 1;
			CALC_NZ(res);
			if (yop == 0x8000) SET_V;
			else if (yop == 0x0000) SET_C;
			break;
		case 0x09:
			// Y - X            -X when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0a:
			// Y - X + C - 1    -X + C - 1 when y = 0
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = yop - xop + (GET_C >> 3) - 1;
			CALC_NZVC_SUB(yop, xop, res);
			break;
		case 0x0b:
			// NOT X
			res = ALU_GETXREG_UNSIGNED(xop) ^ 0xffff;
			CALC_NZ(res);
			break;
		case 0x0c:
			// X AND Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop & yop;
			CALC_NZ(res);
			break;
		case 0x0d:
			// X OR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop | yop;
			CALC_NZ(res);
			break;
		case 0x0e:
			// X XOR Y
			xop = ALU_GETXREG_UNSIGNED(xop);
			yop = ALU_GETYREG_UNSIGNED(yop);
			res = xop ^ yop;
			CALC_NZ(res);
			break;
		case 0x0f:
			// ABS X
			xop = ALU_GETXREG_UNSIGNED(xop);
			res = (xop & 0x8000) ? -xop : xop;
			CLR_FLAGS;
			CLR_S;
			if (xop == 0) SET_Z;
			if (xop == 0x8000) SET_N, SET_V;
			if (xop & 0x8000) SET_S;
			break;
	}
}



/*===========================================================================
    MAC operations (result in MR)
===========================================================================*/

static void mac_op_mr(adsp2105_t *cpu, uint32_t op)
{
	int8_t shift = (cpu->mstat & MSTAT_INTEGER) ? 0 : 1;
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = BIT(op, 11, 2);
	int32_t temp;
	int64_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// no-op
			return;
		case 0x01:
			// X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x02:
			// MR + X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x03:
			// MR - X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x04:
			// X * Y (SS)       Clear when y = 0
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x05:
			// X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x06:
			// X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x07:
			// X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x08:
			// MR + X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x09:
			// MR + X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0a:
			// MR + X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0b:
			// MR + X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0c:
			// MR - X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0d:
			// MR - X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0e:
			// MR - X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0f:
			// MR - X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	temp = BIT(res, 31, 9);
	CLR_MV;
	if (temp != 0x000 && temp != 0x1ff) SET_MV;
	cpu->core.mr.mr = res;
}



/*===========================================================================
    MAC operations (result in MR, yop == xop)
===========================================================================*/

static void mac_op_mr_xop(adsp2105_t *cpu, uint32_t op)
{
	int8_t shift = (cpu->mstat & MSTAT_INTEGER) ? 0 : 1;
	int32_t xop = BIT(op, 8, 3);
	int32_t temp;
	int64_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// no-op
			return;
		case 0x01:
			// X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x02:
			// MR + X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x03:
			// MR - X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x04:
			// X * Y (SS)       Clear when y = 0
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x05:
			// X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x06:
			// X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x07:
			// X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x08:
			// MR + X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x09:
			// MR + X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0a:
			// MR + X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0b:
			// MR + X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0c:
			// MR - X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0d:
			// MR - X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0e:
			// MR - X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0f:
			// MR - X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	temp = BIT(res, 31, 9);
	CLR_MV;
	if (temp != 0x000 && temp != 0x1ff) SET_MV;
	cpu->core.mr.mr = res;
}



/*===========================================================================
    MAC operations (result in MF)
===========================================================================*/

static void mac_op_mf(adsp2105_t *cpu, uint32_t op)
{
	int8_t shift = (cpu->mstat & MSTAT_INTEGER) ? 0 : 1;
	int32_t xop = BIT(op, 8, 3);
	int32_t yop = BIT(op, 11, 2);
	int32_t temp;
	int64_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// no-op
			return;
		case 0x01:
			// X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x02:
			// MR + X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x03:
			// MR - X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x04:
			// X * Y (SS)       Clear when y = 0
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x05:
			// X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x06:
			// X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x07:
			// X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = (int64_t)temp;
			break;
		case 0x08:
			// MR + X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x09:
			// MR + X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0a:
			// MR + X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0b:
			// MR + X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0c:
			// MR - X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0d:
			// MR - X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0e:
			// MR - X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_SIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0f:
			// MR - X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			yop = MAC_GETYREG_UNSIGNED(yop);
			temp = (xop * yop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	cpu->core.mf.u = (uint32_t)res >> 16;
}



/*===========================================================================
    MAC operations (result in MF, yop == xop)
===========================================================================*/

static void mac_op_mf_xop(adsp2105_t *cpu, uint32_t op)
{
	int8_t shift = (cpu->mstat & MSTAT_INTEGER) ? 0 : 1;
	int32_t xop = BIT(op, 8, 3);
	int32_t temp;
	int64_t res;

	switch (BIT(op, 13, 4))  //JB
	{
		case 0x00:
			// no-op
			return;
		case 0x01:
			// X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x02:
			// MR + X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x03:
			// MR - X * Y (RND)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
#if 0
			if ((res & 0xffff) == 0x8000) res &= ~((uint64_t)0x10000);
			else res += (res & 0x8000) << 1;
#else
			temp &= 0xffff;
			res += 0x8000;
			if ( temp == 0x8000 )
				res &= ~((uint64_t)0x10000);
#endif
			break;
		case 0x04:
			// X * Y (SS)       Clear when y = 0
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x05:
			// X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x06:
			// X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x07:
			// X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = (int64_t)temp;
			break;
		case 0x08:
			// MR + X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x09:
			// MR + X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0a:
			// MR + X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0b:
			// MR + X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr + (int64_t)temp;
			break;
		case 0x0c:
			// MR - X * Y (SS)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0d:
			// MR - X * Y (SU)
			xop = MAC_GETXREG_SIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0e:
			// MR - X * Y (US)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		case 0x0f:
			// MR - X * Y (UU)
			xop = MAC_GETXREG_UNSIGNED(xop);
			temp = (xop * xop) << shift;
			res = cpu->core.mr.mr - (int64_t)temp;
			break;
		default:
			res = 0;    // just to keep the compiler happy
			break;
	}

	// set the final value
	cpu->core.mf.u = (uint32_t)res >> 16;
}



/*===========================================================================
    SHIFT operations (result in SR/SE/SB)
===========================================================================*/

static void shift_op(adsp2105_t *cpu, uint32_t op)
{
	int8_t sc = cpu->core.se.s;
	int32_t xop = BIT(op, 8, 3);
	uint32_t res;

	switch (BIT(op, 11, 4))  //JB
	{
		case 0x00:
			// LSHIFT (HI)
			xop = SHIFT_GETXREG_UNSIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? ((uint32_t)xop >> -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x01:
			// LSHIFT (HI, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? ((uint32_t)xop >> -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x02:
			// LSHIFT (LO)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x03:
			// LSHIFT (LO, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x04:
			// ASHIFT (HI)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr = res;
			break;
		case 0x05:
			// ASHIFT (HI, OR)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr |= res;
			break;
		case 0x06:
			// ASHIFT (LO)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr = res;
			break;
		case 0x07:
			// ASHIFT (LO, OR)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr |= res;
			break;
		case 0x08:
			// NORM (HI)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0)
			{
				xop = ((uint32_t)xop >> 1) | ((cpu->astat & CFLAG) << 28);
				res = xop >> (sc - 1);
			}
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x09:
			// NORM (HI, OR)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0)
			{
				xop = ((uint32_t)xop >> 1) | ((cpu->astat & CFLAG) << 28);
				res = xop >> (sc - 1);
			}
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x0a:
			// NORM (LO)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop >> sc) : 0;
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x0b:
			// NORM (LO, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop >> sc) : 0;
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x0c:
			// EXP (HI)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (xop < 0)
			{
				SET_SS;
				res = count_leading_ones_32(xop) - 16 - 1;
			}
			else
			{
				CLR_SS;
				res = count_leading_zeros_32(xop) - 16 - 1;
			}
			cpu->core.se.s = -res;
			break;
		case 0x0d:
			// EXP (HIX)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (GET_V)
			{
				cpu->core.se.s = 1;
				if (xop < 0) CLR_SS;
				else SET_SS;
			}
			else
			{
				if (xop < 0)
				{
					SET_SS;
					res = count_leading_ones_32(xop) - 16 - 1;
				}
				else
				{
					CLR_SS;
					res = count_leading_zeros_32(xop) - 16 - 1;
				}
				cpu->core.se.s = -res;
			}
			break;
		case 0x0e:
			// EXP (LO)
			if (cpu->core.se.s == -15)
			{
				xop = SHIFT_GETXREG_SIGNED(xop);
				res = count_leading_zeros_32((GET_SS ? ~xop : xop) & 0xffff) - 1;
				cpu->core.se.s = -res;
			}
			break;
		case 0x0f:
			// EXPADJ
			xop = SHIFT_GETXREG_SIGNED(xop);
			res = count_leading_zeros_32((xop < 0) ? ~xop : xop) - 16 - 1;
			if (res < -cpu->core.sb.s)
				cpu->core.sb.s = -res;
			break;
	}
}



/*===========================================================================
    Immediate SHIFT operations (result in SR/SE/SB)
===========================================================================*/

static void shift_op_imm(adsp2105_t *cpu, uint32_t op)
{
	int8_t sc = (int8_t)op;
	int32_t xop = BIT(op, 8, 3);
	uint32_t res;

	switch (BIT(op, 11, 4))  //JB
	{
		case 0x00:
			// LSHIFT (HI)
			xop = SHIFT_GETXREG_UNSIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? ((uint32_t)xop >> -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x01:
			// LSHIFT (HI, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? ((uint32_t)xop >> -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x02:
			// LSHIFT (LO)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x03:
			// LSHIFT (LO, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x04:
			// ASHIFT (HI)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr = res;
			break;
		case 0x05:
			// ASHIFT (HI, OR)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr |= res;
			break;
		case 0x06:
			// ASHIFT (LO)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr = res;
			break;
		case 0x07:
			// ASHIFT (LO, OR)
			xop = SHIFT_GETXREG_SIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop << sc) : 0;
			else res = (sc > -32) ? (xop >> -sc) : (xop >> 31);
			cpu->core.sr.sr |= res;
			break;
		case 0x08:
			// NORM (HI)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0)
			{
				xop = ((uint32_t)xop >> 1) | ((cpu->astat & CFLAG) << 28);
				res = xop >> (sc - 1);
			}
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x09:
			// NORM (HI, OR)
			xop = SHIFT_GETXREG_SIGNED(xop) << 16;
			if (sc > 0)
			{
				xop = ((uint32_t)xop >> 1) | ((cpu->astat & CFLAG) << 28);
				res = xop >> (sc - 1);
			}
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
		case 0x0a:
			// NORM (LO)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop >> sc) : 0;
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr = res;
			break;
		case 0x0b:
			// NORM (LO, OR)
			xop = SHIFT_GETXREG_UNSIGNED(xop);
			if (sc > 0) res = (sc < 32) ? (xop >> sc) : 0;
			else res = (sc > -32) ? (xop << -sc) : 0;
			cpu->core.sr.sr |= res;
			break;
	}
}

int adsp2105_run(adsp2105_t *cpu, int cycles)
{
	// Return if CPU is halted
	if (cpu->halted) return cycles;

	
	if (cpu->halted) return cycles;
    cpu->icount = cycles;
    check_irqs(cpu);

	do
	{
		// debugging
		cpu->ppc = cpu->pc;   // copy PC to previous PC
		

#if ADSP_TRACK_HOTSPOTS
		cpu->pcbucket[cpu->pc & 0x3fff]++;
#endif

		// instruction fetch
		uint32_t op = opcode_read(cpu);

		// advance to the next instruction
		if (cpu->pc != cpu->loop)
			cpu->pc++;

		// handle looping
		else
		{
			// condition not met, keep looping
			if (condition(cpu, cpu->loop_condition))
				cpu->pc = pc_stack_top(cpu);

			// condition met; pop the PC and loop stacks and fall through
			else
			{
				loop_stack_pop(cpu);
				pc_stack_pop_val(cpu);
				cpu->pc++;
			}
		}

		// parse the instruction
		uint32_t temp;
		switch (BIT(op, 16, 8))
		{
			case 0x00:
				// 00000000 00000000 00000000  NOP
				break;
			case 0x01:
				// 00000001 0xxxxxxx xxxxxxxx  dst = IO(x)
				// 00000001 1xxxxxxx xxxxxxxx  IO(x) = dst
				// ADSP-218x only
				if (0)
				{
					if (!BIT(op, 15))
						write_reg0(cpu, BIT(op, 0, 4), io_read(cpu, BIT(op, 4, 11)));
					else
						io_write(cpu, BIT(op, 4, 11), read_reg0(cpu, BIT(op, 0, 4)));
				}
				break;
			case 0x02:
				// 00000010 0000xxxx xxxxxxxx  modify flag out
				// 00000010 10000000 00000000  idle
				// 00000010 10000000 0000xxxx  idle (n)
				if (BIT(op, 15))
				{
					cpu->idle = 1;
					cpu->icount = 0;
				}
				else
				{
					if (condition(cpu, BIT(op, 0, 4)))
					{
						if (BIT(op, 5)) cpu->flagout = 0;
						if (BIT(op, 4)) cpu->flagout ^= 1;
						if (1)
						{
							if (BIT(op, 7)) cpu->fl0 = 0;
							if (BIT(op, 6)) cpu->fl0 ^= 1;
							if (BIT(op, 9)) cpu->fl1 = 0;
							if (BIT(op, 8)) cpu->fl1 ^= 1;
							if (BIT(op, 11)) cpu->fl2 = 0;
							if (BIT(op, 10)) cpu->fl2 ^= 1;
						}
					}
				}
				break;
			case 0x03:
				// 00000011 xxxxxxxx xxxxxxxx  call or jump on flag in
				if (BIT(op, 1) ? cpu->flagin : !cpu->flagin)
				{
					if (BIT(op, 0))
						pc_stack_push(cpu);
					cpu->pc = BIT(op, 4, 12) | BIT(op, 2, 2) << 12;
				}
				break;
			case 0x04:
				// 00000100 00000000 000xxxxx  stack control
				if (BIT(op, 4)) pc_stack_pop_val(cpu);
				if (BIT(op, 3)) loop_stack_pop(cpu);
				if (BIT(op, 2)) cntr_stack_pop(cpu);
				if (BIT(op, 1))
				{
					if (BIT(op, 0)) stat_stack_pop(cpu);
					else stat_stack_push(cpu);
				}
				break;
			case 0x05:
				// 00000101 00000000 00000000  saturate MR
				if (GET_MV)
				{
					if (cpu->core.mr.mrx.mr2.u & 0x80)
						cpu->core.mr.mrx.mr2.u = 0xffff, cpu->core.mr.mrx.mr1.u = 0x8000, cpu->core.mr.mrx.mr0.u = 0x0000;
					else
						cpu->core.mr.mrx.mr2.u = 0x0000, cpu->core.mr.mrx.mr1.u = 0x7fff, cpu->core.mr.mrx.mr0.u = 0xffff;
				}
				break;
			case 0x06:
				// 00000110 000xxxxx 00000000  DIVS
				{
					int xop = BIT(op, 8, 3);
					int yop = BIT(op, 11, 2);

					xop = ALU_GETXREG_UNSIGNED(xop);
					yop = ALU_GETYREG_UNSIGNED(yop);

					temp = xop ^ yop;
					cpu->astat = (cpu->astat & ~QFLAG) | ((temp >> 10) & QFLAG);
					cpu->core.af.u = (yop << 1) | (cpu->core.ay0.u >> 15);
					cpu->core.ay0.u = (cpu->core.ay0.u << 1) | (temp >> 15);
				}
				break;
			case 0x07:
				// 00000111 00010xxx 00000000  DIVQ
				{
					int xop = BIT(op, 8, 3);
					int res;

					xop = ALU_GETXREG_UNSIGNED(xop);

					if (GET_Q)
						res = cpu->core.af.u + xop;
					else
						res = cpu->core.af.u - xop;

					temp = res ^ xop;
					cpu->astat = (cpu->astat & ~QFLAG) | ((temp >> 10) & QFLAG);
					cpu->core.af.u = (res << 1) | (cpu->core.ay0.u >> 15);
					cpu->core.ay0.u = (cpu->core.ay0.u << 1) | ((~temp >> 15) & 0x0001);
				}
				break;
			case 0x08:
				// 00001000 00000000 0000xxxx  reserved
				break;
			case 0x09:
				// 00001001 00000000 000xxxxx  modify address register
				temp = BIT(op, 2, 3);
				modify_address(cpu, temp, (temp & 4) | (op & 3));
				break;
			case 0x0a:
				// 00001010 00000000 000xxxxx  conditional return
				if (condition(cpu, BIT(op, 0, 4)))
				{
					pc_stack_pop(cpu);

					// RTI case
					if (BIT(op, 4))
						stat_stack_pop(cpu);
				}
				break;
			case 0x0b:
				// 00001011 00000000 xxxxxxxx  conditional jump (indirect address)
				if (condition(cpu, BIT(op, 0, 4)))
				{
					if (BIT(op, 4))
						pc_stack_push(cpu);
					cpu->pc = cpu->i[4 + BIT(op, 6, 2)] & 0x3fff;
				}
				break;
			case 0x0c:
				// 00001100 xxxxxxxx xxxxxxxx  mode control
				if (1)
				{
					if (BIT(op, 3)) cpu->mstat = BIT(op, 2) ? (cpu->mstat | MSTAT_GOMODE) : (cpu->mstat & ~MSTAT_GOMODE);
					if (BIT(op, 13)) cpu->mstat = BIT(op, 12) ? (cpu->mstat | MSTAT_INTEGER) : (cpu->mstat & ~MSTAT_INTEGER);
					if (BIT(op, 15)) cpu->mstat = BIT(op, 14) ? (cpu->mstat | MSTAT_TIMER) : (cpu->mstat & ~MSTAT_TIMER);
				}
				if (BIT(op, 5)) cpu->mstat = BIT(op, 4) ? (cpu->mstat | MSTAT_BANK) : (cpu->mstat & ~MSTAT_BANK);
				if (BIT(op, 7)) cpu->mstat = BIT(op, 6) ? (cpu->mstat | MSTAT_REVERSE) : (cpu->mstat & ~MSTAT_REVERSE);
				if (BIT(op, 9)) cpu->mstat = BIT(op, 8) ? (cpu->mstat | MSTAT_STICKYV) : (cpu->mstat & ~MSTAT_STICKYV);
				if (BIT(op, 11)) cpu->mstat = BIT(op, 10) ? (cpu->mstat | MSTAT_SATURATE) : (cpu->mstat & ~MSTAT_SATURATE);
				update_mstat(cpu);
				break;
			case 0x0d:
				// 00001101 0000xxxx xxxxxxxx  internal data move
				switch (BIT(op, 8, 4))
				{
					case 0x00:  write_reg0(cpu, BIT(op, 4, 4), read_reg0(cpu, BIT(op, 0, 4))); break;
					case 0x01:  write_reg0(cpu, BIT(op, 4, 4), read_reg1(cpu, BIT(op, 0, 4))); break;
					case 0x02:  write_reg0(cpu, BIT(op, 4, 4), read_reg2(cpu, BIT(op, 0, 4))); break;
					case 0x03:  write_reg0(cpu, BIT(op, 4, 4), read_reg3(cpu, BIT(op, 0, 4))); break;
					case 0x04:  write_reg1(cpu, BIT(op, 4, 4), read_reg0(cpu, BIT(op, 0, 4))); break;
					case 0x05:  write_reg1(cpu, BIT(op, 4, 4), read_reg1(cpu, BIT(op, 0, 4))); break;
					case 0x06:  write_reg1(cpu, BIT(op, 4, 4), read_reg2(cpu, BIT(op, 0, 4))); break;
					case 0x07:  write_reg1(cpu, BIT(op, 4, 4), read_reg3(cpu, BIT(op, 0, 4))); break;
					case 0x08:  write_reg2(cpu, BIT(op, 4, 4), read_reg0(cpu, BIT(op, 0, 4))); break;
					case 0x09:  write_reg2(cpu, BIT(op, 4, 4), read_reg1(cpu, BIT(op, 0, 4))); break;
					case 0x0a:  write_reg2(cpu, BIT(op, 4, 4), read_reg2(cpu, BIT(op, 0, 4))); break;
					case 0x0b:  write_reg2(cpu, BIT(op, 4, 4), read_reg3(cpu, BIT(op, 0, 4))); break;
					case 0x0c:  write_reg3(cpu, BIT(op, 4, 4), read_reg0(cpu, BIT(op, 0, 4))); break;
					case 0x0d:  write_reg3(cpu, BIT(op, 4, 4), read_reg1(cpu, BIT(op, 0, 4))); break;
					case 0x0e:  write_reg3(cpu, BIT(op, 4, 4), read_reg2(cpu, BIT(op, 0, 4))); break;
					case 0x0f:  write_reg3(cpu, BIT(op, 4, 4), read_reg3(cpu, BIT(op, 0, 4))); break;
				}
				break;
			case 0x0e:
				// 00001110 0xxxxxxx xxxxxxxx  conditional shift
				if (condition(cpu, BIT(op, 0, 4))) shift_op(cpu, op);
				break;
			case 0x0f:
				// 00001111 0xxxxxxx xxxxxxxx  shift immediate
				shift_op_imm(cpu, op);
				break;
			case 0x10:
				// 00010000 0xxxxxxx xxxxxxxx  shift with internal data register move
				shift_op(cpu, op);
				temp = read_reg0(cpu, BIT(op, 0, 4));
				write_reg0(cpu, BIT(op, 4, 4), temp);
				break;
			case 0x11:
				// 00010001 xxxxxxxx xxxxxxxx  shift with pgm memory read/write
				if (BIT(op, 15))
				{
					pgm_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
					shift_op(cpu, op);
				}
				else
				{
					shift_op(cpu, op);
					write_reg0(cpu, BIT(op, 4, 4), pgm_read_dag2(cpu, op));
				}
				break;
			case 0x12:
				// 00010010 xxxxxxxx xxxxxxxx  shift with data memory read/write DAG1
				if (BIT(op, 15))
				{
					data_write_dag1(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
					shift_op(cpu, op);
				}
				else
				{
					shift_op(cpu, op);
					write_reg0(cpu, BIT(op, 4, 4), data_read_dag1(cpu, op));
				}
				break;
			case 0x13:
				// 00010011 xxxxxxxx xxxxxxxx  shift with data memory read/write DAG2
				if (BIT(op, 15))
				{
					data_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
					shift_op(cpu, op);
				}
				else
				{
					shift_op(cpu, op);
					write_reg0(cpu, BIT(op, 4, 4), data_read_dag2(cpu, op));
				}
				break;
			case 0x14: case 0x15: case 0x16: case 0x17:
				// 000101xx xxxxxxxx xxxxxxxx  do until
				loop_stack_push(cpu, op & 0x3ffff);
				pc_stack_push(cpu);
				break;
			case 0x18: case 0x19: case 0x1a: case 0x1b:
				// 000110xx xxxxxxxx xxxxxxxx  conditional jump (immediate addr)
				if (condition(cpu, BIT(op, 0, 4)))
				{
					cpu->pc = BIT(op, 4, 14);
					// check for a busy loop
					if (cpu->pc == cpu->ppc)
						cpu->icount = 0;
				}
				break;
			case 0x1c: case 0x1d: case 0x1e: case 0x1f:
				// 000111xx xxxxxxxx xxxxxxxx  conditional call (immediate addr)
				if (condition(cpu, BIT(op, 0, 4)))
				{
					pc_stack_push(cpu);
					cpu->pc = BIT(op, 4, 14);
				}
				break;
			case 0x20: case 0x21:
				// 0010000x xxxxxxxx xxxxxxxx  conditional MAC to MR
				if (condition(cpu, BIT(op, 0, 4)))
				{
					if (0 && (op & 0x0018f0) == 0x000010)
						mac_op_mr_xop(cpu, op);
					else
						mac_op_mr(cpu, op);
				}
				break;
			case 0x22: case 0x23:
				// 0010001x xxxxxxxx xxxxxxxx  conditional ALU to AR
				if (condition(cpu, BIT(op, 0, 4)))
				{
					if (0 && BIT(op, 4))
						alu_op_ar_const(cpu, op);
					else
						alu_op_ar(cpu, op);
				}
				break;
			case 0x24: case 0x25:
				// 0010010x xxxxxxxx xxxxxxxx  conditional MAC to MF
				if (condition(cpu, BIT(op, 0, 4)))
				{
					if (0 && (op & 0x0018f0) == 0x000010)
						mac_op_mf_xop(cpu, op);
					else
						mac_op_mf(cpu, op);
				}
				break;
			case 0x26: case 0x27:
				// 0010011x xxxxxxxx xxxxxxxx  conditional ALU to AF
				if (condition(cpu, BIT(op, 0, 4)))
				{
					if (0 && BIT(op, 4))
						alu_op_af_const(cpu, op);
					else
						alu_op_af(cpu, op);
				}
				break;
			case 0x28: case 0x29:
				// 0010100x xxxxxxxx xxxxxxxx  MAC to MR with internal data register move
				temp = read_reg0(cpu, BIT(op, 0, 4));
				mac_op_mr(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), temp);
				break;
			case 0x2a: case 0x2b:
				// 0010101x xxxxxxxx xxxxxxxx  ALU to AR with internal data register move
				if (0 && BIT(op, 0, 8) == 0xaa)
					alu_op_none(cpu, op);
				else
				{
					temp = read_reg0(cpu, BIT(op, 0, 4));
					alu_op_ar(cpu, op);
					write_reg0(cpu, BIT(op, 4, 4), temp);
				}
				break;
			case 0x2c: case 0x2d:
				// 0010110x xxxxxxxx xxxxxxxx  MAC to MF with internal data register move
				temp = read_reg0(cpu, BIT(op, 0, 4));
				mac_op_mf(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), temp);
				break;
			case 0x2e: case 0x2f:
				// 0010111x xxxxxxxx xxxxxxxx  ALU to AF with internal data register move
				temp = read_reg0(cpu, BIT(op, 0, 4));
				alu_op_af(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), temp);
				break;
			case 0x30: case 0x31: case 0x32: case 0x33:
				// 001100xx xxxxxxxx xxxxxxxx  load non-data register immediate (group 0)
				write_reg0(cpu, BIT(op, 0, 4), adsp_sext(op >> 4, 14));
				break;
			case 0x34: case 0x35: case 0x36: case 0x37:
				// 001101xx xxxxxxxx xxxxxxxx  load non-data register immediate (group 1)
				write_reg1(cpu, BIT(op, 0, 4), adsp_sext(op >> 4, 14));
				break;
			case 0x38: case 0x39: case 0x3a: case 0x3b:
				// 001110xx xxxxxxxx xxxxxxxx  load non-data register immediate (group 2)
				write_reg2(cpu, BIT(op, 0, 4), adsp_sext(op >> 4, 14));
				break;
			case 0x3c: case 0x3d: case 0x3e: case 0x3f:
				// 001111xx xxxxxxxx xxxxxxxx  load non-data register immediate (group 3)
				write_reg3(cpu, BIT(op, 0, 4), adsp_sext(op >> 4, 14));
				break;
			case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
			case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: case 0x4d: case 0x4e: case 0x4f:
				// 0100xxxx xxxxxxxx xxxxxxxx  load data register immediate
				write_reg0(cpu, BIT(op, 0, 4), BIT(op, 4, 16));
				break;
			case 0x50: case 0x51:
				// 0101000x xxxxxxxx xxxxxxxx  MAC to MR with pgm memory read
				mac_op_mr(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), pgm_read_dag2(cpu, op));
				break;
			case 0x52: case 0x53:
				// 0101001x xxxxxxxx xxxxxxxx  ALU to AR with pgm memory read
				alu_op_ar(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), pgm_read_dag2(cpu, op));
				break;
			case 0x54: case 0x55:
				// 0101010x xxxxxxxx xxxxxxxx  MAC to MF with pgm memory read
				mac_op_mf(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), pgm_read_dag2(cpu, op));
				break;
			case 0x56: case 0x57:
				// 0101011x xxxxxxxx xxxxxxxx  ALU to AF with pgm memory read
				alu_op_af(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), pgm_read_dag2(cpu, op));
				break;
			case 0x58: case 0x59:
				// 0101100x xxxxxxxx xxxxxxxx  MAC to MR with pgm memory write
				pgm_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mr(cpu, op);
				break;
			case 0x5a: case 0x5b:
				// 0101101x xxxxxxxx xxxxxxxx  ALU to AR with pgm memory write
				pgm_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_ar(cpu, op);
				break;
			case 0x5c: case 0x5d:
				// 0101110x xxxxxxxx xxxxxxxx  ALU to MR with pgm memory write
				pgm_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mf(cpu, op);
				break;
			case 0x5e: case 0x5f:
				// 0101111x xxxxxxxx xxxxxxxx  ALU to MF with pgm memory write
				pgm_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_af(cpu, op);
				break;
			case 0x60: case 0x61:
				// 0110000x xxxxxxxx xxxxxxxx  MAC to MR with data memory read DAG1
				mac_op_mr(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag1(cpu, op));
				break;
			case 0x62: case 0x63:
				// 0110001x xxxxxxxx xxxxxxxx  ALU to AR with data memory read DAG1
				alu_op_ar(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag1(cpu, op));
				break;
			case 0x64: case 0x65:
				// 0110010x xxxxxxxx xxxxxxxx  MAC to MF with data memory read DAG1
				mac_op_mf(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag1(cpu, op));
				break;
			case 0x66: case 0x67:
				// 0110011x xxxxxxxx xxxxxxxx  ALU to AF with data memory read DAG1
				alu_op_af(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag1(cpu, op));
				break;
			case 0x68: case 0x69:
				// 0110100x xxxxxxxx xxxxxxxx  MAC to MR with data memory write DAG1
				data_write_dag1(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mr(cpu, op);
				break;
			case 0x6a: case 0x6b:
				// 0110101x xxxxxxxx xxxxxxxx  ALU to AR with data memory write DAG1
				data_write_dag1(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_ar(cpu, op);
				break;
			case 0x6c: case 0x6d:
				// 0111110x xxxxxxxx xxxxxxxx  MAC to MF with data memory write DAG1
				data_write_dag1(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mf(cpu, op);
				break;
			case 0x6e: case 0x6f:
				// 0111111x xxxxxxxx xxxxxxxx  ALU to AF with data memory write DAG1
				data_write_dag1(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_af(cpu, op);
				break;
			case 0x70: case 0x71:
				// 0111000x xxxxxxxx xxxxxxxx  MAC to MR with data memory read DAG2
				mac_op_mr(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag2(cpu, op));
				break;
			case 0x72: case 0x73:
				// 0111001x xxxxxxxx xxxxxxxx  ALU to AR with data memory read DAG2
				alu_op_ar(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag2(cpu, op));
				break;
			case 0x74: case 0x75:
				// 0111010x xxxxxxxx xxxxxxxx  MAC to MF with data memory read DAG2
				mac_op_mf(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag2(cpu, op));
				break;
			case 0x76: case 0x77:
				// 0111011x xxxxxxxx xxxxxxxx  ALU to AF with data memory read DAG2
				alu_op_af(cpu, op);
				write_reg0(cpu, BIT(op, 4, 4), data_read_dag2(cpu, op));
				break;
			case 0x78: case 0x79:
				// 0111100x xxxxxxxx xxxxxxxx  MAC to MR with data memory write DAG2
				data_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mr(cpu, op);
				break;
			case 0x7a: case 0x7b:
				// 0111101x xxxxxxxx xxxxxxxx  ALU to AR with data memory write DAG2
				data_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_ar(cpu, op);
				break;
			case 0x7c: case 0x7d:
				// 0111110x xxxxxxxx xxxxxxxx  MAC to MF with data memory write DAG2
				data_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				mac_op_mf(cpu, op);
				break;
			case 0x7e: case 0x7f:
				// 0111111x xxxxxxxx xxxxxxxx  ALU to AF with data memory write DAG2
				data_write_dag2(cpu, op, read_reg0(cpu, BIT(op, 4, 4)));
				alu_op_af(cpu, op);
				break;
			case 0x80: case 0x81: case 0x82: case 0x83:
				// 100000xx xxxxxxxx xxxxxxxx  read data memory (immediate addr) to reg group 0
				write_reg0(cpu, BIT(op, 0, 4), data_read(cpu, BIT(op, 4, 14)));
				break;
			case 0x84: case 0x85: case 0x86: case 0x87:
				// 100001xx xxxxxxxx xxxxxxxx  read data memory (immediate addr) to reg group 1
				write_reg1(cpu, BIT(op, 0, 4), data_read(cpu, BIT(op, 4, 14)));
				break;
			case 0x88: case 0x89: case 0x8a: case 0x8b:
				// 100010xx xxxxxxxx xxxxxxxx  read data memory (immediate addr) to reg group 2
				write_reg2(cpu, BIT(op, 0, 4), data_read(cpu, BIT(op, 4, 14)));
				break;
			case 0x8c: case 0x8d: case 0x8e: case 0x8f:
				// 100011xx xxxxxxxx xxxxxxxx  read data memory (immediate addr) to reg group 3
				write_reg3(cpu, BIT(op, 0, 4), data_read(cpu, BIT(op, 4, 14)));
				break;
			case 0x90: case 0x91: case 0x92: case 0x93:
				// 1001xxxx xxxxxxxx xxxxxxxx  write data memory (immediate addr) from reg group 0
				data_write(cpu, BIT(op, 4, 14), read_reg0(cpu, BIT(op, 0, 4)));
				break;
			case 0x94: case 0x95: case 0x96: case 0x97:
				// 1001xxxx xxxxxxxx xxxxxxxx  write data memory (immediate addr) from reg group 1
				data_write(cpu, BIT(op, 4, 14), read_reg1(cpu, BIT(op, 0, 4)));
				break;
			case 0x98: case 0x99: case 0x9a: case 0x9b:
				// 1001xxxx xxxxxxxx xxxxxxxx  write data memory (immediate addr) from reg group 2
				data_write(cpu, BIT(op, 4, 14), read_reg2(cpu, BIT(op, 0, 4)));
				break;
			case 0x9c: case 0x9d: case 0x9e: case 0x9f:
				// 1001xxxx xxxxxxxx xxxxxxxx  write data memory (immediate addr) from reg group 3
				data_write(cpu, BIT(op, 4, 14), read_reg3(cpu, BIT(op, 0, 4)));
				break;
			case 0xa0: case 0xa1: case 0xa2: case 0xa3: case 0xa4: case 0xa5: case 0xa6: case 0xa7:
			case 0xa8: case 0xa9: case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf:
				// 1010xxxx xxxxxxxx xxxxxxxx  data memory write (immediate) DAG1
				data_write_dag1(cpu, op, BIT(op, 4, 16));
				break;
			case 0xb0: case 0xb1: case 0xb2: case 0xb3: case 0xb4: case 0xb5: case 0xb6: case 0xb7:
			case 0xb8: case 0xb9: case 0xba: case 0xbb: case 0xbc: case 0xbd: case 0xbe: case 0xbf:
				// 1011xxxx xxxxxxxx xxxxxxxx  data memory write (immediate) DAG2
				data_write_dag2(cpu, op, BIT(op, 4, 16));
				break;
			case 0xc0: case 0xc1:
				// 1100000x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX0 & pgm read to AY0
				mac_op_mr(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xc2: case 0xc3:
				// 1100001x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX0 & pgm read to AY0
				alu_op_ar(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xc4: case 0xc5:
				// 1100010x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX1 & pgm read to AY0
				mac_op_mr(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xc6: case 0xc7:
				// 1100011x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX1 & pgm read to AY0
				alu_op_ar(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xc8: case 0xc9:
				// 1100100x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX0 & pgm read to AY0
				mac_op_mr(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xca: case 0xcb:
				// 1100101x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX0 & pgm read to AY0
				alu_op_ar(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xcc: case 0xcd:
				// 1100110x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX1 & pgm read to AY0
				mac_op_mr(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xce: case 0xcf:
				// 1100111x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX1 & pgm read to AY0
				alu_op_ar(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.ay0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xd0: case 0xd1:
				// 1101000x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX0 & pgm read to AY1
				mac_op_mr(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xd2: case 0xd3:
				// 1101001x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX0 & pgm read to AY1
				alu_op_ar(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xd4: case 0xd5:
				// 1101010x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX1 & pgm read to AY1
				mac_op_mr(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xd6: case 0xd7:
				// 1101011x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX1 & pgm read to AY1
				alu_op_ar(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xd8: case 0xd9:
				// 1101100x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX0 & pgm read to AY1
				mac_op_mr(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xda: case 0xdb:
				// 1101101x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX0 & pgm read to AY1
				alu_op_ar(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xdc: case 0xdd:
				// 1101110x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX1 & pgm read to AY1
				mac_op_mr(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xde: case 0xdf:
				// 1101111x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX1 & pgm read to AY1
				alu_op_ar(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.ay1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xe0: case 0xe1:
				// 1110000x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX0 & pgm read to MY0
				mac_op_mr(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xe2: case 0xe3:
				// 1110001x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX0 & pgm read to MY0
				alu_op_ar(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xe4: case 0xe5:
				// 1110010x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX1 & pgm read to MY0
				mac_op_mr(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xe6: case 0xe7:
				// 1110011x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX1 & pgm read to MY0
				alu_op_ar(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xe8: case 0xe9:
				// 1110100x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX0 & pgm read to MY0
				mac_op_mr(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xea: case 0xeb:
				// 1110101x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX0 & pgm read to MY0
				alu_op_ar(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xec: case 0xed:
				// 1110110x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX1 & pgm read to MY0
				mac_op_mr(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xee: case 0xef:
				// 1110111x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX1 & pgm read to MY0
				alu_op_ar(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.my0.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xf0: case 0xf1:
				// 1111000x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX0 & pgm read to MY1
				mac_op_mr(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xf2: case 0xf3:
				// 1111001x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX0 & pgm read to MY1
				alu_op_ar(cpu, op);
				cpu->core.ax0.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xf4: case 0xf5:
				// 1111010x xxxxxxxx xxxxxxxx  MAC to MR with data read to AX1 & pgm read to MY1
				mac_op_mr(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xf6: case 0xf7:
				// 1111011x xxxxxxxx xxxxxxxx  ALU to AR with data read to AX1 & pgm read to MY1
				alu_op_ar(cpu, op);
				cpu->core.ax1.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xf8: case 0xf9:
				// 1111100x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX0 & pgm read to MY1
				mac_op_mr(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xfa: case 0xfb:
				// 1111101x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX0 & pgm read to MY1
				alu_op_ar(cpu, op);
				cpu->core.mx0.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xfc: case 0xfd:
				// 1111110x xxxxxxxx xxxxxxxx  MAC to MR with data read to MX1 & pgm read to MY1
				mac_op_mr(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
			case 0xfe: case 0xff:
				// 1111111x xxxxxxxx xxxxxxxx  ALU to AR with data read to MX1 & pgm read to MY1
				alu_op_ar(cpu, op);
				cpu->core.mx1.u = data_read_dag1(cpu, op);
				cpu->core.my1.u = pgm_read_dag2(cpu, op >> 4);
				break;
		}

		cpu->icount--;
	} while (cpu->icount > 0);
    return cycles - cpu->icount;
}


static int generate_irq(adsp2105_t *cpu, int which, int indx)
{
    if (!(cpu->imask & (0x20 >> indx)))
        return 0;
    cpu->irq_latch[which] = 0;
    pc_stack_push(cpu);
    stat_stack_push(cpu);
    cpu->pc = 0x04 + indx * 4;
    cpu->idle = 0;
    if (cpu->icntl & 0x10) cpu->imask &= (uint16_t)~(0x3f >> indx);
    else cpu->imask &= (uint16_t)~0x3f;
    return 1;
}

static void check_irqs(adsp2105_t *cpu)
{
    uint8_t check;
    check = (cpu->icntl & 4) ? cpu->irq_latch[ADSP2105_IRQ_IRQ2] : cpu->irq_state[ADSP2105_IRQ_IRQ2];
    if (check && generate_irq(cpu, ADSP2105_IRQ_IRQ2, 0)) return;
    check = cpu->irq_latch[ADSP2105_IRQ_SPORT0_TX];
    if (check && generate_irq(cpu, ADSP2105_IRQ_SPORT0_TX, 1)) return;
    check = cpu->irq_latch[ADSP2105_IRQ_SPORT0_RX];
    if (check && generate_irq(cpu, ADSP2105_IRQ_SPORT0_RX, 2)) return;
    check = (cpu->icntl & 2) ? cpu->irq_latch[ADSP2105_IRQ_IRQ1] : cpu->irq_state[ADSP2105_IRQ_IRQ1];
    if (check && generate_irq(cpu, ADSP2105_IRQ_IRQ1, 3)) return;
    check = (cpu->icntl & 1) ? cpu->irq_latch[ADSP2105_IRQ_IRQ0] : cpu->irq_state[ADSP2105_IRQ_IRQ0];
    if (check && generate_irq(cpu, ADSP2105_IRQ_IRQ0, 4)) return;
    check = cpu->irq_latch[ADSP2105_IRQ_TIMER];
    if (check && generate_irq(cpu, ADSP2105_IRQ_TIMER, 5)) return;
}

void adsp2105_init(adsp2105_t *cpu, const adsp2105_bus *bus)
{
    create_tables();
    memset(cpu, 0, sizeof(*cpu));
    if (bus) cpu->bus = *bus;

    cpu->read0_ptr[0x00] = &cpu->core.ax0.s;
    cpu->read0_ptr[0x01] = &cpu->core.ax1.s;
    cpu->read0_ptr[0x02] = &cpu->core.mx0.s;
    cpu->read0_ptr[0x03] = &cpu->core.mx1.s;
    cpu->read0_ptr[0x04] = &cpu->core.ay0.s;
    cpu->read0_ptr[0x05] = &cpu->core.ay1.s;
    cpu->read0_ptr[0x06] = &cpu->core.my0.s;
    cpu->read0_ptr[0x07] = &cpu->core.my1.s;
    cpu->read0_ptr[0x08] = &cpu->core.si.s;
    cpu->read0_ptr[0x09] = &cpu->core.se.s;
    cpu->read0_ptr[0x0a] = &cpu->core.ar.s;
    cpu->read0_ptr[0x0b] = &cpu->core.mr.mrx.mr0.s;
    cpu->read0_ptr[0x0c] = &cpu->core.mr.mrx.mr1.s;
    cpu->read0_ptr[0x0d] = &cpu->core.mr.mrx.mr2.s;
    cpu->read0_ptr[0x0e] = &cpu->core.sr.srx.sr0.s;
    cpu->read0_ptr[0x0f] = &cpu->core.sr.srx.sr1.s;

    cpu->read1_ptr[0x00] = &cpu->i[0];
    cpu->read1_ptr[0x01] = &cpu->i[1];
    cpu->read1_ptr[0x02] = &cpu->i[2];
    cpu->read1_ptr[0x03] = &cpu->i[3];
    cpu->read1_ptr[0x04] = (uint32_t *)&cpu->m[0];
    cpu->read1_ptr[0x05] = (uint32_t *)&cpu->m[1];
    cpu->read1_ptr[0x06] = (uint32_t *)&cpu->m[2];
    cpu->read1_ptr[0x07] = (uint32_t *)&cpu->m[3];
    cpu->read1_ptr[0x08] = &cpu->l[0];
    cpu->read1_ptr[0x09] = &cpu->l[1];
    cpu->read1_ptr[0x0a] = &cpu->l[2];
    cpu->read1_ptr[0x0b] = &cpu->l[3];
    cpu->read1_ptr[0x0c] = (uint32_t *)&cpu->core.zero.s;
    cpu->read1_ptr[0x0d] = (uint32_t *)&cpu->core.zero.s;
    cpu->read1_ptr[0x0e] = (uint32_t *)&cpu->core.zero.s;
    cpu->read1_ptr[0x0f] = (uint32_t *)&cpu->core.zero.s;

    cpu->read2_ptr[0x00] = &cpu->i[4];
    cpu->read2_ptr[0x01] = &cpu->i[5];
    cpu->read2_ptr[0x02] = &cpu->i[6];
    cpu->read2_ptr[0x03] = &cpu->i[7];
    cpu->read2_ptr[0x04] = (uint32_t *)&cpu->m[4];
    cpu->read2_ptr[0x05] = (uint32_t *)&cpu->m[5];
    cpu->read2_ptr[0x06] = (uint32_t *)&cpu->m[6];
    cpu->read2_ptr[0x07] = (uint32_t *)&cpu->m[7];
    cpu->read2_ptr[0x08] = &cpu->l[4];
    cpu->read2_ptr[0x09] = &cpu->l[5];
    cpu->read2_ptr[0x0a] = &cpu->l[6];
    cpu->read2_ptr[0x0b] = &cpu->l[7];
    cpu->read2_ptr[0x0c] = (uint32_t *)&cpu->core.zero.s;
    cpu->read2_ptr[0x0d] = (uint32_t *)&cpu->core.zero.s;
    cpu->read2_ptr[0x0e] = (uint32_t *)&cpu->core.zero.s;
    cpu->read2_ptr[0x0f] = (uint32_t *)&cpu->core.zero.s;

    cpu->alu_xregs[0] = &cpu->core.ax0;
    cpu->alu_xregs[1] = &cpu->core.ax1;
    cpu->alu_xregs[2] = &cpu->core.ar;
    cpu->alu_xregs[3] = &cpu->core.mr.mrx.mr0;
    cpu->alu_xregs[4] = &cpu->core.mr.mrx.mr1;
    cpu->alu_xregs[5] = &cpu->core.mr.mrx.mr2;
    cpu->alu_xregs[6] = &cpu->core.sr.srx.sr0;
    cpu->alu_xregs[7] = &cpu->core.sr.srx.sr1;

    cpu->alu_yregs[0] = &cpu->core.ay0;
    cpu->alu_yregs[1] = &cpu->core.ay1;
    cpu->alu_yregs[2] = &cpu->core.af;
    cpu->alu_yregs[3] = &cpu->core.zero;

    cpu->mac_xregs[0] = &cpu->core.mx0;
    cpu->mac_xregs[1] = &cpu->core.mx1;
    cpu->mac_xregs[2] = &cpu->core.ar;
    cpu->mac_xregs[3] = &cpu->core.mr.mrx.mr0;
    cpu->mac_xregs[4] = &cpu->core.mr.mrx.mr1;
    cpu->mac_xregs[5] = &cpu->core.mr.mrx.mr2;
    cpu->mac_xregs[6] = &cpu->core.sr.srx.sr0;
    cpu->mac_xregs[7] = &cpu->core.sr.srx.sr1;

    cpu->mac_yregs[0] = &cpu->core.my0;
    cpu->mac_yregs[1] = &cpu->core.my1;
    cpu->mac_yregs[2] = &cpu->core.mf;
    cpu->mac_yregs[3] = &cpu->core.zero;

    cpu->shift_xregs[0] = &cpu->core.si;
    cpu->shift_xregs[1] = &cpu->core.si;
    cpu->shift_xregs[2] = &cpu->core.ar;
    cpu->shift_xregs[3] = &cpu->core.mr.mrx.mr0;
    cpu->shift_xregs[4] = &cpu->core.mr.mrx.mr1;
    cpu->shift_xregs[5] = &cpu->core.mr.mrx.mr2;
    cpu->shift_xregs[6] = &cpu->core.sr.srx.sr0;
    cpu->shift_xregs[7] = &cpu->core.sr.srx.sr1;

    adsp2105_reset(cpu);
}

void adsp2105_reset(adsp2105_t *cpu)
{
    cpu->pc = 0;
    cpu->ppc = 0;
    cpu->loop = 0xffff;
    cpu->loop_condition = 0;
    cpu->cntr = 0;
    cpu->astat = 0;
    cpu->sstat = PC_EMPTY | COUNT_EMPTY | STATUS_EMPTY | LOOP_EMPTY;
    cpu->mstat = 0;
    cpu->mstat_prev = 0;
    cpu->astat_clear = ~(CFLAG | VFLAG | NFLAG | ZFLAG);
    cpu->idle = 0;
    cpu->pc_sp = cpu->cntr_sp = cpu->stat_sp = cpu->loop_sp = 0;
    cpu->imask = 0;
    cpu->icntl = 0;
    cpu->ifc = 0;
    memset(cpu->irq_state, 0, sizeof(cpu->irq_state));
    memset(cpu->irq_latch, 0, sizeof(cpu->irq_latch));
    for (int i = 0; i < 8; i++) {
        cpu->i[i] = 0;
        cpu->m[i] = 0;
        cpu->l[i] = 0;
        cpu->lmask[i] = 0x3fff;
        cpu->base[i] = 0;
    }
    memset(&cpu->core, 0, sizeof(cpu->core));
    memset(&cpu->alt, 0, sizeof(cpu->alt));
}

void adsp2105_load_boot_data(const uint8_t *srcdata, uint32_t *dstdata)
{
    int pagelen = (srcdata[3] + 1) * 8;
    for (int i = 0; i < pagelen; i++) {
        dstdata[i] = ((uint32_t)srcdata[i*4+0] << 16) |
                     ((uint32_t)srcdata[i*4+1] << 8) |
                     (uint32_t)srcdata[i*4+2];
    }
}

void adsp2105_set_irq_line(adsp2105_t *cpu, int irq, int state)
{
    if (irq < 0 || irq >= 10) return;
    if (state) {
        if (!cpu->irq_state[irq])
            cpu->irq_latch[irq] = 1;
        cpu->irq_state[irq] = 1;
        check_irqs(cpu);
    } else {
        cpu->irq_state[irq] = 0;
    }
}

void adsp2105_pulse_irq(adsp2105_t *cpu, int irq)
{
    if (irq < 0 || irq >= 10) return;
    cpu->irq_latch[irq] = 1;
    check_irqs(cpu);
}

void adsp2105_set_i(adsp2105_t *cpu, int idx, uint32_t val)
{
    if (idx < 0 || idx >= 8) return;
    cpu->i[idx] = val & 0x3fffu;
    update_i(cpu, idx);
}

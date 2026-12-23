/*
 * Analog Devices ADSP-2105 DSP core (pure C99).
 * Ported from MAME 0.276 BSD-3-Clause adsp2100 core
 * (Copyright Aaron Giles, BSD-3-Clause license).
 */
#ifndef ARCADEPORT_ADSP2105_H
#define ARCADEPORT_ADSP2105_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ADSP2105_IRQ_IRQ0      = 0,
    ADSP2105_IRQ_SPORT1_RX = 0,
    ADSP2105_IRQ_IRQ1      = 1,
    ADSP2105_IRQ_SPORT1_TX = 1,
    ADSP2105_IRQ_IRQ2      = 2,
    ADSP2105_IRQ_SPORT0_RX = 3,
    ADSP2105_IRQ_SPORT0_TX = 4,
    ADSP2105_IRQ_TIMER     = 5,
    ADSP2105_IRQ_BDMA      = 6,
    ADSP2105_IRQ_IRQE      = 7
};

enum {
    ADSP2105_PC_STACK_DEPTH   = 16,
    ADSP2105_CNTR_STACK_DEPTH = 4,
    ADSP2105_STAT_STACK_DEPTH = 4,
    ADSP2105_LOOP_STACK_DEPTH = 4
};

typedef union { uint16_t u; int16_t s; } adsp2105_reg16;

typedef union {
    struct { adsp2105_reg16 sr0, sr1; } srx;
    uint32_t sr;
} adsp2105_shift;

typedef union {
    struct { adsp2105_reg16 mr0, mr1, mr2, mrzero; } mrx;
    struct { uint32_t mr0, mr1; } mry;
    uint64_t mr;
} adsp2105_mac;

typedef struct {
    adsp2105_reg16 ax0, ax1, ay0, ay1, ar, af;
    adsp2105_reg16 mx0, mx1, my0, my1;
    adsp2105_mac   mr;
    adsp2105_reg16 mf;
    adsp2105_reg16 si, se, sb;
    adsp2105_shift sr;
    adsp2105_reg16 zero;
} adsp2105_core;

typedef struct adsp2105_bus {
    void     *ctx;
    uint32_t (*pm_read)(void *ctx, uint32_t addr);
    void     (*pm_write)(void *ctx, uint32_t addr, uint32_t data);
    uint16_t (*dm_read)(void *ctx, uint32_t addr);
    void     (*dm_write)(void *ctx, uint32_t addr, uint16_t data);
    void     (*sport_tx)(void *ctx, int sport, uint16_t data);
    uint16_t (*sport_rx)(void *ctx, int sport);
    void     (*timer_enable)(void *ctx, int enabled);
} adsp2105_bus;

typedef struct adsp2105 {
    adsp2105_bus bus;

    uint32_t pc, ppc, loop, loop_condition, cntr;
    uint32_t astat, sstat, mstat, mstat_prev, astat_clear, idle;

    adsp2105_core core;
    adsp2105_core alt;

    uint32_t i[8];
    int32_t  m[8];
    uint32_t l[8];
    uint32_t lmask[8];
    uint32_t base[8];
    uint8_t  px;
    uint32_t pmovlay, dmovlay;

    uint32_t loop_stack[ADSP2105_LOOP_STACK_DEPTH];
    uint32_t cntr_stack[ADSP2105_CNTR_STACK_DEPTH];
    uint32_t pc_stack[ADSP2105_PC_STACK_DEPTH];
    uint16_t stat_stack[ADSP2105_STAT_STACK_DEPTH][3];
    int32_t  pc_sp, cntr_sp, stat_sp, loop_sp;

    uint8_t  flagout, flagin, fl0, fl1, fl2;
    uint16_t imask;
    uint8_t  icntl;
    uint16_t ifc;
    uint8_t  irq_state[10];
    uint8_t  irq_latch[10];

    int icount;
    int halted;

    int16_t  *read0_ptr[16];
    uint32_t *read1_ptr[16];
    uint32_t *read2_ptr[16];
    void     *alu_xregs[8];
    void     *alu_yregs[4];
    void     *mac_xregs[8];
    void     *mac_yregs[4];
    void     *shift_xregs[8];
} adsp2105_t;

void adsp2105_init(adsp2105_t *cpu, const adsp2105_bus *bus);
void adsp2105_reset(adsp2105_t *cpu);
void adsp2105_load_boot_data(const uint8_t *srcdata, uint32_t *dstdata);
void adsp2105_set_irq_line(adsp2105_t *cpu, int irq, int state);
void adsp2105_pulse_irq(adsp2105_t *cpu, int irq);
void adsp2105_set_i(adsp2105_t *cpu, int idx, uint32_t val);
int  adsp2105_run(adsp2105_t *cpu, int cycles);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_ADSP2105_H */

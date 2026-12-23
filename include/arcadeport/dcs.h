/*
 * Midway DCS Audio 2K sound board (ADSP-2105 @ 10 MHz, 2K SRAM, mono DAC).
 * Used by Mortal Kombat II on Midway T-Unit.
 * Hardware reference: MAME 0.276 BSD-3-Clause dcs.cpp (Copyright Aaron Giles).
 */
#ifndef ARCADEPORT_DCS_H
#define ARCADEPORT_DCS_H

#include "arcadeport/adsp2105.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    DCS_ROM_SLOTS    = 6,
    DCS_SLOT_SIZE    = 0x80000,  /* 512 KB per ROM (u2..u7) */
    DCS_ROM_TOTAL    = DCS_ROM_SLOTS * DCS_SLOT_SIZE, /* 3 MB compact */
    DCS_TOTAL_BANKS  = 1536,     /* 6 slots x 256 banks (128 + 128 mirror) */
    DCS_DAC_FIFO_SZ  = 8192
};

typedef struct dcs_audio {
    adsp2105_t cpu;

    const uint8_t *rom;          /* points to 3 MB compact DCS ROM buffer */
    uint32_t internal_pm[0x400]; /* 0x0000..0x03ff (24-bit words) */
    uint32_t external_pm[0x800]; /* 0x0800..0x0fff mirrored at 0x1000/0x1800 */
    uint16_t internal_dm[0x200]; /* 0x3800..0x39ff (16-bit words) */

    uint16_t sounddata_bank;
    uint16_t control_regs[32];   /* 0x3fe0..0x3fff */

    /* Host latch interface */
    uint16_t input_data;
    uint16_t output_data;
    uint16_t latch_control;      /* 0x400 = output empty, 0x800 = input empty */
    int      in_reset;

    /* SPORT1 autobuffer DMA & DAC */
    int      dac_enabled;
    int      ireg;
    int      incs;
    int      size;
    uint32_t ireg_base;
    double   dac_rate;
    double   dma_timer_cycles;   /* ADSP cycles per half-buffer IRQ */
    double   dma_timer_acc;

    /* Internal ADSP timer */
    int      timer_enabled;
    uint32_t timer_scale;
    uint32_t timer_period;
    uint32_t timer_count;
    uint32_t timer_scale_acc;

    /* DAC sample FIFO (at dac_rate) */
    int16_t  dac_fifo[DCS_DAC_FIFO_SZ];
    uint32_t dac_rd, dac_wr, dac_cnt;
    int16_t  dac_last;
    double   dac_step_acc;
    double   out_step_acc;
    double   cpu_cyc_acc;
} dcs_audio_t;

void     dcs_init(dcs_audio_t *d, const uint8_t *rom3mb);
void     dcs_reset(dcs_audio_t *d);
void     dcs_reset_w(dcs_audio_t *d, int state);
void     dcs_data_w(dcs_audio_t *d, uint16_t data);
uint16_t dcs_data_r(dcs_audio_t *d);
uint16_t dcs_control_r(const dcs_audio_t *d);

/* Advance DCS by one T-Unit scanline (10 MHz / (54.70684 * 289) cycles)
   and push resampled mono samples into out_ring callback. */
void     dcs_step_scanline(dcs_audio_t *d, int out_rate,
                           void (*push_sample)(void *ctx, int16_t s), void *ctx);

#ifdef __cplusplus
}
#endif
#endif /* ARCADEPORT_DCS_H */

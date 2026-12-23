/*
 * Midway DCS Audio 2K sound board (ADSP-2105 @ 10 MHz, 2K SRAM, mono DAC).
 * Hardware reference: MAME 0.276 BSD-3-Clause dcs.cpp (Copyright Aaron Giles).
 */
#include "arcadeport/dcs.h"
#include <string.h>

#define DCS_CPU_CLOCK   10000000.0
#define MIDTUNIT_FPS_D  54.706840
#define VTOTAL_LINES_D  289.0

#define LCTRL_OUTPUT_EMPTY 0x0400u
#define LCTRL_INPUT_EMPTY  0x0800u

enum {
    S1_AUTOBUF_REG   = 15, /* 0x3fef */
    S1_RFSDIV_REG    = 16, /* 0x3ff0 */
    S1_SCLKDIV_REG   = 17, /* 0x3ff1 */
    S1_CONTROL_REG   = 18, /* 0x3ff2 */
    TIMER_SCALE_REG  = 27, /* 0x3ffb */
    TIMER_COUNT_REG  = 28, /* 0x3ffc */
    TIMER_PERIOD_REG = 29, /* 0x3ffd */
    WAITSTATES_REG   = 30, /* 0x3ffe */
    SYSCONTROL_REG   = 31  /* 0x3fff */
};

static const uint8_t *dcs_bank_ptr(const dcs_audio_t *d, uint16_t bank)
{
    if (!d->rom) return NULL;
    uint32_t b = (uint32_t)bank % DCS_TOTAL_BANKS;
    uint32_t slot = b >> 8; /* 0..5 */
    uint32_t page = b & 0x7fu; /* 0..127 (each 512 KB ROM mirrored twice) */
    return d->rom + slot * DCS_SLOT_SIZE + (page << 12);
}

static void dcs_boot(dcs_audio_t *d)
{
    const uint8_t *base = dcs_bank_ptr(d, d->sounddata_bank);
    if (!base) return;
    adsp2105_load_boot_data(base, d->internal_pm);
}

static void dcs_dac_push(dcs_audio_t *d, int16_t s)
{
    if (d->dac_cnt >= DCS_DAC_FIFO_SZ) {
        d->dac_rd = (d->dac_rd + 1) & (DCS_DAC_FIFO_SZ - 1);
        d->dac_cnt--;
    }
    d->dac_fifo[d->dac_wr] = s;
    d->dac_wr = (d->dac_wr + 1) & (DCS_DAC_FIFO_SZ - 1);
    d->dac_cnt++;
}

static void dcs_recompute_sample_rate(dcs_audio_t *d)
{
    double rate;
    if (d->control_regs[S1_CONTROL_REG] & 0x4000u) {
        double div = 2.0 * (double)(d->control_regs[S1_SCLKDIV_REG] + 1) * 16.0;
        rate = DCS_CPU_CLOCK / div;
    } else {
        rate = 31250.0;
    }
    if (rate < 4000.0) rate = 4000.0;
    if (rate > 96000.0) rate = 96000.0;
    d->dac_rate = rate;
    d->dac_enabled = 1;

    if (d->incs > 0 && d->size > 0) {
        double samples_per_half = (double)d->size / (2.0 * (double)d->incs);
        if (samples_per_half < 1.0) samples_per_half = 1.0;
        d->dma_timer_cycles = (DCS_CPU_CLOCK / rate) * samples_per_half;
        d->dma_timer_acc = 0.0;
    } else {
        d->dma_timer_cycles = 0.0;
    }
}

/* ---- ADSP-2105 Memory Bus ---- */

static uint32_t dcs_pm_read(void *ctx, uint32_t addr)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    addr &= 0x3fffu;
    if (addr < 0x0400u)
        return d->internal_pm[addr];
    if (addr >= 0x0800u && addr <= 0x1fffu)
        return d->external_pm[addr & 0x07ffu];
    return 0;
}

static void dcs_pm_write(void *ctx, uint32_t addr, uint32_t data)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    addr &= 0x3fffu;
    data &= 0xffffffu;
    if (addr < 0x0400u)
        d->internal_pm[addr] = data;
    else if (addr >= 0x0800u && addr <= 0x1fffu)
        d->external_pm[addr & 0x07ffu] = data;
}

static uint16_t dcs_dm_read(void *ctx, uint32_t addr)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    addr &= 0x3fffu;
    if (addr < 0x2000u) {
        /* Mirrored 2K data RAM: top 16 bits of external_pm */
        return (uint16_t)(d->external_pm[addr & 0x07ffu] >> 8);
    }
    if (addr < 0x3000u) {
        /* Banked DCS ROM: even bytes = ROM byte, odd bytes = 0xFF */
        const uint8_t *base = dcs_bank_ptr(d, d->sounddata_bank);
        if (!base) return 0xffffu;
        return (uint16_t)(0xff00u | base[addr & 0x0fffu]);
    }
    if (addr >= 0x3400u && addr < 0x3800u) {
        /* input_latch_r */
        d->latch_control |= LCTRL_INPUT_EMPTY;
        adsp2105_set_irq_line(&d->cpu, ADSP2105_IRQ_IRQ2, 0);
        return d->input_data;
    }
    if (addr >= 0x3800u && addr < 0x3a00u) {
        return d->internal_dm[addr - 0x3800u];
    }
    if (addr >= 0x3fe0u) {
        uint32_t reg = addr - 0x3fe0u;
        if (reg == TIMER_COUNT_REG)
            return (uint16_t)d->timer_count;
        return d->control_regs[reg];
    }
    return 0;
}

static void dcs_dm_write(void *ctx, uint32_t addr, uint16_t data)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    addr &= 0x3fffu;
    if (addr < 0x2000u) {
        uint32_t off = addr & 0x07ffu;
        d->external_pm[off] = ((uint32_t)data << 8) | (d->external_pm[off] & 0xffu);
        return;
    }
    if (addr >= 0x3000u && addr < 0x3400u) {
        d->sounddata_bank = data & 0x07ffu;
        return;
    }
    if (addr >= 0x3400u && addr < 0x3800u) {
        /* output_latch_w */
        d->output_data = data;
        d->latch_control &= (uint16_t)~LCTRL_OUTPUT_EMPTY;
        return;
    }
    if (addr >= 0x3800u && addr < 0x3a00u) {
        d->internal_dm[addr - 0x3800u] = data;
        return;
    }
    if (addr >= 0x3fe0u) {
        uint32_t reg = addr - 0x3fe0u;
        d->control_regs[reg] = data;
        switch (reg) {
            case SYSCONTROL_REG:
                if (data & 0x0200u) {
                    adsp2105_reset(&d->cpu);
                    dcs_boot(d);
                    d->control_regs[SYSCONTROL_REG] = 0;
                }
                if ((data & 0x0800u) == 0) {
                    d->dac_enabled = 0;
                    d->dma_timer_cycles = 0.0;
                }
                break;
            case S1_AUTOBUF_REG:
                if ((data & 0x0002u) == 0) {
                    d->dac_enabled = 0;
                    d->dma_timer_cycles = 0.0;
                }
                break;
            case TIMER_SCALE_REG:
                d->timer_scale = (uint32_t)(data & 0xffu) + 1u;
                d->timer_scale_acc = 0;
                break;
            case TIMER_COUNT_REG:
                d->timer_count = data;
                d->timer_scale_acc = 0;
                break;
            case TIMER_PERIOD_REG:
                d->timer_period = data;
                break;
            default:
                break;
        }
    }
}

static void dcs_sport_tx(void *ctx, int sport, uint16_t data)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    (void)data;
    if (sport != 1) return;
    if ((d->control_regs[SYSCONTROL_REG] & 0x0800u) &&
        (d->control_regs[S1_AUTOBUF_REG] & 0x0002u)) {
        d->ireg = (d->control_regs[S1_AUTOBUF_REG] >> 9) & 7;
        int mreg = ((d->control_regs[S1_AUTOBUF_REG] >> 7) & 3) | (d->ireg & 4);
        uint32_t source = d->cpu.i[d->ireg] & ~0xfu;
        d->incs = d->cpu.m[mreg];
        d->size = (int)d->cpu.l[d->ireg];
        adsp2105_set_i(&d->cpu, d->ireg, source);
        d->ireg_base = d->cpu.base[d->ireg];
        dcs_recompute_sample_rate(d);
    }
}

static void dcs_timer_enable(void *ctx, int enabled)
{
    dcs_audio_t *d = (dcs_audio_t *)ctx;
    d->timer_enabled = enabled ? 1 : 0;
    d->timer_scale_acc = 0;
}

static void dcs_dma_halfbuf_irq(dcs_audio_t *d)
{
    uint32_t reg = d->cpu.i[d->ireg];
    int incs = d->incs ? d->incs : 1;
    int count = d->size / (2 * incs);
    if (count > 0x800) count = 0x800;

    for (int i = 0; i < count; i++) {
        int16_t s = (int16_t)dcs_dm_read(d, reg);
        dcs_dac_push(d, s);
        reg = (reg + (uint32_t)d->incs) & 0x3fffu;
    }

    d->ireg_base = d->cpu.base[d->ireg];
    if (reg >= d->ireg_base + (uint32_t)d->size) {
        reg = d->ireg_base;
        adsp2105_pulse_irq(&d->cpu, ADSP2105_IRQ_IRQ1);
    }
    adsp2105_set_i(&d->cpu, d->ireg, reg);
}

/* ---- Public API ---- */

void dcs_init(dcs_audio_t *d, const uint8_t *rom3mb)
{
    memset(d, 0, sizeof(*d));
    d->rom = rom3mb;
    adsp2105_bus bus;
    memset(&bus, 0, sizeof(bus));
    bus.ctx = d;
    bus.pm_read = dcs_pm_read;
    bus.pm_write = dcs_pm_write;
    bus.dm_read = dcs_dm_read;
    bus.dm_write = dcs_dm_write;
    bus.sport_tx = dcs_sport_tx;
    bus.timer_enable = dcs_timer_enable;
    adsp2105_init(&d->cpu, &bus);
    dcs_reset(d);
}

void dcs_reset(dcs_audio_t *d)
{
    memset(d->internal_pm, 0, sizeof(d->internal_pm));
    memset(d->external_pm, 0, sizeof(d->external_pm));
    memset(d->internal_dm, 0, sizeof(d->internal_dm));
    memset(d->control_regs, 0, sizeof(d->control_regs));
    d->sounddata_bank = 0;
    d->input_data = 0;
    d->output_data = 0;
    d->latch_control = LCTRL_INPUT_EMPTY | LCTRL_OUTPUT_EMPTY;
    d->dac_enabled = 0;
    d->dac_rate = 31250.0;
    d->dma_timer_cycles = 0.0;
    d->dma_timer_acc = 0.0;
    d->timer_enabled = 0;
    d->timer_scale = 1;
    d->timer_period = 0;
    d->timer_count = 0;
    d->timer_scale_acc = 0;
    d->dac_rd = d->dac_wr = d->dac_cnt = 0;
    d->dac_last = 0;
    d->dac_step_acc = 0.0;
    d->out_step_acc = 0.0;
    d->cpu_cyc_acc = 0.0;
    adsp2105_reset(&d->cpu);
    dcs_boot(d);
}

void dcs_reset_w(dcs_audio_t *d, int state)
{
    if (!state) {
        if (!d->in_reset) {
            d->in_reset = 1;
            dcs_reset(d);
        }
        d->cpu.halted = 1;
    } else {
        d->in_reset = 0;
        d->cpu.halted = 0;
    }
}

void dcs_data_w(dcs_audio_t *d, uint16_t data)
{
    d->input_data = data;
    d->latch_control &= (uint16_t)~LCTRL_INPUT_EMPTY;
    if (!d->in_reset)
        adsp2105_set_irq_line(&d->cpu, ADSP2105_IRQ_IRQ2, 1);
}

uint16_t dcs_data_r(dcs_audio_t *d)
{
    /* DCS 2K uses auto_ack = 1 */
    d->latch_control |= LCTRL_OUTPUT_EMPTY;
    return d->output_data;
}

uint16_t dcs_control_r(const dcs_audio_t *d)
{
    return d->latch_control;
}

void dcs_step_scanline(dcs_audio_t *d, int out_rate,
                       void (*push_sample)(void *ctx, int16_t s), void *ctx)
{
    const double line_sec = 1.0 / (MIDTUNIT_FPS_D * VTOTAL_LINES_D);
    d->cpu_cyc_acc += DCS_CPU_CLOCK * line_sec;
    int cyc = (int)d->cpu_cyc_acc;
    d->cpu_cyc_acc -= cyc;

    /* Run ADSP-2105 in small chunks so DMA IRQs fire on time */
    int rem = cyc;
    while (rem > 0) {
        int chunk = rem;
        if (d->dac_enabled && d->dma_timer_cycles > 0.0) {
            int till_dma = (int)(d->dma_timer_cycles - d->dma_timer_acc) + 1;
            if (till_dma < 1) till_dma = 1;
            if (till_dma < chunk) chunk = till_dma;
        }
        int ran = adsp2105_run(&d->cpu, chunk);
        if (ran < 1) ran = chunk;
        rem -= ran;

        /* Internal timer */
        if (d->timer_enabled && d->timer_scale > 0) {
            d->timer_scale_acc += (uint32_t)ran;
            while (d->timer_scale_acc >= d->timer_scale) {
                d->timer_scale_acc -= d->timer_scale;
                if (d->timer_count == 0) {
                    d->timer_count = d->timer_period;
                    adsp2105_pulse_irq(&d->cpu, ADSP2105_IRQ_TIMER);
                } else {
                    d->timer_count--;
                }
            }
        }

        /* SPORT1 half-buffer autobuffer DMA */
        if (d->dac_enabled && d->dma_timer_cycles > 0.0) {
            d->dma_timer_acc += (double)ran;
            if (d->dma_timer_acc >= d->dma_timer_cycles) {
                d->dma_timer_acc -= d->dma_timer_cycles;
                dcs_dma_halfbuf_irq(d);
            }
        }
    }

    /* Resample DAC FIFO at dac_rate -> out_rate */
    d->out_step_acc += (double)out_rate * line_sec;
    while (d->out_step_acc >= 1.0) {
        d->out_step_acc -= 1.0;
        if (d->dac_enabled) {
            d->dac_step_acc += d->dac_rate / (double)out_rate;
            while (d->dac_step_acc >= 1.0) {
                d->dac_step_acc -= 1.0;
                if (d->dac_cnt > 0) {
                    d->dac_last = d->dac_fifo[d->dac_rd];
                    d->dac_rd = (d->dac_rd + 1) & (DCS_DAC_FIFO_SZ - 1);
                    d->dac_cnt--;
                }
            }
            if (push_sample) push_sample(ctx, d->dac_last);
        } else {
            d->dac_last = 0;
            if (push_sample) push_sample(ctx, 0);
        }
    }
}

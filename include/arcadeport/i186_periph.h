#ifndef ARCADEPORT_I186_PERIPH_H
#define ARCADEPORT_I186_PERIPH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 80186 on-chip peripheral control block.
   Register indexes are word offsets inside the 256-byte block, the same
   numbering MAME's i80186 uses (port >> 1). Summarized from that file as a
   hardware reference; the behavior here is storage plus the timer and DMA
   fields a board can poll. It is not a cycle-accurate model.

   Relocation: the block sits in I/O space at (reloc & 0xFF) << 8 unless
   bit 12 of the relocation register selects a memory mapping. Reset value
   used here is 0x20FF, which places the block at I/O FF00h. */

enum {
    I186_INT_VEC = 0x10,
    I186_INT_EOI = 0x11,
    I186_INT_POLL = 0x12,
    I186_INT_MASK = 0x14,
    I186_INT_PRIMSK = 0x15,
    I186_INT_INSVC = 0x16,
    I186_INT_REQ = 0x17,
    I186_INT_STATUS = 0x18,
    I186_INT_TIMER = 0x19,
    I186_INT_DMA0 = 0x1a,
    I186_INT_DMA1 = 0x1b,
    I186_INT0_CTRL = 0x1c,
    I186_INT1_CTRL = 0x1d,
    I186_INT2_CTRL = 0x1e,
    I186_INT3_CTRL = 0x1f,
    I186_T0_CNT = 0x28,
    I186_T0_MAXA = 0x29,
    I186_T0_MAXB = 0x2a,
    I186_T0_CTRL = 0x2b,
    I186_T1_CNT = 0x2c,
    I186_T2_CNT = 0x30,
    I186_T2_CTRL = 0x33,
    I186_CS_UPPER = 0x50,
    I186_CS_LOWER = 0x51,
    I186_CS_PERIPH = 0x52,
    I186_CS_MIDDLE = 0x53,
    I186_CS_MIDDLE_P = 0x54,
    I186_DMA0_SRC_LO = 0x60,
    I186_DMA0_SRC_HI = 0x61,
    I186_DMA0_DST_LO = 0x62,
    I186_DMA0_DST_HI = 0x63,
    I186_DMA0_COUNT = 0x64,
    I186_DMA0_CTRL = 0x65,
    I186_DMA1_SRC_LO = 0x68,
    I186_DMA1_CTRL = 0x6d,
    I186_RELOC = 0x7f
};

typedef struct i186_periph {
    uint16_t reg[128];
} i186_periph;

void i186_periph_reset(i186_periph *p);
uint16_t i186_periph_read(i186_periph *p, unsigned index);
void i186_periph_write(i186_periph *p, unsigned index, uint16_t value);

/* Advance one timer tick on timer `which` (0..2). Sets the max-count bit
   in the control word when the count reaches max A. WIP: no prescaler. */
void i186_periph_tick(i186_periph *p, int which);

#ifdef __cplusplus
}
#endif

#endif

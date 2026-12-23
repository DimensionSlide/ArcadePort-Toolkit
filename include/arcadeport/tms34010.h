/*
 * TMS34010 CPU core public API for ArcadePort.
 *
 * Adapted from MAME's TMS34010 emulator (BSD-3-Clause):
 *   Copyright Alex Pasadyn, Zsolt Vasvari
 *   Parts based on code by Aaron Giles
 */
#ifndef ARCADEPORT_TMS34010_H
#define ARCADEPORT_TMS34010_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Internal I/O register indices (mapped at bit addresses 0xC0000000..0xC00001FF) */
enum {
    TMS34010_REG_HESYNC = 0,
    TMS34010_REG_HEBLNK,
    TMS34010_REG_HSBLNK,
    TMS34010_REG_HTOTAL,
    TMS34010_REG_VESYNC,
    TMS34010_REG_VEBLNK,
    TMS34010_REG_VSBLNK,
    TMS34010_REG_VTOTAL,
    TMS34010_REG_DPYCTL,
    TMS34010_REG_DPYSTRT,
    TMS34010_REG_DPYINT,
    TMS34010_REG_CONTROL,
    TMS34010_REG_HSTDATA,
    TMS34010_REG_HSTADRL,
    TMS34010_REG_HSTADRH,
    TMS34010_REG_HSTCTLL,
    TMS34010_REG_HSTCTLH,
    TMS34010_REG_INTENB,
    TMS34010_REG_INTPEND,
    TMS34010_REG_CONVSP,
    TMS34010_REG_CONVDP,
    TMS34010_REG_PSIZE,
    TMS34010_REG_PMASK,
    TMS34010_REG_UNK23,
    TMS34010_REG_UNK24,
    TMS34010_REG_UNK25,
    TMS34010_REG_UNK26,
    TMS34010_REG_DPYTAP,
    TMS34010_REG_HCOUNT,
    TMS34010_REG_VCOUNT,
    TMS34010_REG_DPYADR,
    TMS34010_REG_REFCNT
};

/* Interrupt bits in INTENB / INTPEND */
#define TMS34010_INT1  0x0002
#define TMS34010_INT2  0x0004
#define TMS34010_HI    0x0200
#define TMS34010_DI    0x0400
#define TMS34010_WV    0x0800

/* Status register bits */
#define TMS34010_ST_N   (1u << 31)
#define TMS34010_ST_C   (1u << 30)
#define TMS34010_ST_Z   (1u << 29)
#define TMS34010_ST_V   (1u << 28)
#define TMS34010_ST_P   (1u << 25)
#define TMS34010_ST_IE  (1u << 21)
#define TMS34010_ST_FE1 (1u << 11)
#define TMS34010_ST_FE0 (1u << 5)

typedef struct {
    int16_t x;
    int16_t y;
} tms34010_xy_t;

typedef union {
    int32_t reg;
    tms34010_xy_t xy;
} tms34010_reg_t;

typedef struct {
    int      vcount;
    int      veblnk;
    int      vsblnk;
    int      heblnk;
    int      hsblnk;
    uint16_t rowaddr;
    uint16_t coladdr;
    uint8_t  yoffset;
    uint8_t  enabled;
} tms34010_display_params_t;

typedef struct tms34010_t tms34010_t;

typedef uint16_t (*tms34010_read16_fn)(void *ctx, uint32_t bit_addr);
typedef void     (*tms34010_write16_fn)(void *ctx, uint32_t bit_addr, uint16_t data);
typedef void     (*tms34010_shiftreg_fn)(void *ctx, uint32_t bit_addr, uint16_t *shiftreg);
typedef void     (*tms34010_trace_fn)(void *ctx, uint32_t pc, uint16_t op);

typedef void     (*tms34010_pixel_write_fn)(tms34010_t *cpu, uint32_t offset, uint32_t data);
typedef uint32_t (*tms34010_pixel_read_fn)(tms34010_t *cpu, uint32_t offset);
typedef uint32_t (*tms34010_raster_op_fn)(tms34010_t *cpu, uint32_t newpix, uint32_t oldpix);
typedef uint32_t (*tms34010_pixel_op_fn)(tms34010_t *cpu, uint32_t dstpix, uint32_t mask, uint32_t srcpix);

struct tms34010_t {
    uint32_t pc;
    uint32_t ppc;
    uint32_t st;
    tms34010_reg_t regs[31]; /* A0..A14 = 0..14, SP = 15, B0..B14 = 30..16 */
    uint16_t ioregs[32];
    uint16_t shiftreg[2048]; /* 4096 bytes = 2048 words */

    int32_t  convsp;
    int32_t  convdp;
    int32_t  convmp;
    int32_t  gfxcycles;
    uint8_t  pixelshift;
    uint8_t  hblank_stable;
    uint8_t  external_host_access;
    uint8_t  executing;
    uint8_t  halt_on_reset;
    uint8_t  reset_deferred;

    int32_t  icount;
    int32_t  aborted_cycles;
    uint64_t total_cycles;

    /* Screen geometry for HCOUNT / display params */
    int      pixperclock;
    int      screen_width;
    int      hpos_cycles;     /* cycles elapsed in current scanline */
    int      cycles_per_line; /* CPU cycles per scanline */

    /* Cached function pointers */
    tms34010_pixel_write_fn pixel_write;
    tms34010_pixel_read_fn  pixel_read;
    tms34010_raster_op_fn   raster_op;
    tms34010_pixel_op_fn    pixel_op;
    uint8_t                 pixel_op_timing;

    /* Bus and board callbacks */
    void *ctx;
    tms34010_read16_fn   read16;
    tms34010_write16_fn  write16;
    tms34010_shiftreg_fn to_shiftreg;
    tms34010_shiftreg_fn from_shiftreg;
    tms34010_trace_fn    trace_cb;
};

void tms34010_init(tms34010_t *cpu, void *ctx,
                   tms34010_read16_fn read16, tms34010_write16_fn write16);
void tms34010_reset(tms34010_t *cpu);

/* Run for at least 'cycles' CPU cycles; returns actual cycles executed. */
int  tms34010_run(tms34010_t *cpu, int cycles);

/* Step a single instruction; returns cycles executed. */
int  tms34010_step(tms34010_t *cpu);

/* External IRQ lines: line 0 = INT1 (0x0002), line 1 = INT2 (0x0004). */
void tms34010_set_irq_line(tms34010_t *cpu, int line, int asserted);

/* Internal interrupt trigger (e.g. TMS34010_DI, TMS34010_HI, TMS34010_WV). */
void tms34010_trigger_internal_int(tms34010_t *cpu, uint16_t mask);

/* Scanline tick: updates VCOUNT, fires DI if VCOUNT == DPYINT, updates DPYADR.
 * Call once per scanline vcount (0..VTOTAL) before running that scanline's cycles. */
void tms34010_scanline_begin(tms34010_t *cpu, int vcount);
void tms34010_scanline_end(tms34010_t *cpu, int vcount);
void tms34010_scanline_tick(tms34010_t *cpu, int vcount);

/* Fill display parameters for the current scanline (matches MAME get_display_params). */
void tms34010_get_display_params(const tms34010_t *cpu, tms34010_display_params_t *params);

/* Direct I/O register access (offset 0..31). */
uint16_t tms34010_io_r(tms34010_t *cpu, uint32_t offset);
void     tms34010_io_w(tms34010_t *cpu, uint32_t offset, uint16_t data);

/* Register accessors */
static inline int32_t tms34010_get_a(const tms34010_t *cpu, int i) { return cpu->regs[i].reg; }
static inline int32_t tms34010_get_b(const tms34010_t *cpu, int i) { return cpu->regs[30 - i].reg; }
static inline void    tms34010_set_a(tms34010_t *cpu, int i, int32_t v) { cpu->regs[i].reg = v; }
static inline void    tms34010_set_b(tms34010_t *cpu, int i, int32_t v) { cpu->regs[30 - i].reg = v; }

void tms34010_abort_timeslice(tms34010_t *cpu);
#ifdef __cplusplus
}
#endif

#endif /* ARCADEPORT_TMS34010_H */

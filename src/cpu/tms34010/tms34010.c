/*
 * TMS34010: Portable Texas Instruments TMS34010 emulator (C99 port).
 *
 * Adapted from MAME's TMS34010 emulator (license: BSD-3-Clause):
 *   Copyright Alex Pasadyn, Zsolt Vasvari
 *   Parts based on code by Aaron Giles
 */
#include "arcadeport/tms34010.h"
#include "tms34010_ops.h"

#include <stdlib.h>
#include <string.h>

typedef void     (*tms34010_wfield_fn)(tms34010_t *cpu, uint32_t offset, uint32_t data);
typedef uint32_t (*tms34010_rfield_fn)(tms34010_t *cpu, uint32_t offset);
typedef void     (*tms34010_opcode_fn)(tms34010_t *cpu, uint16_t op);
typedef void     (*tms34010_pixblt_op_fn)(tms34010_t *cpu, int src_is_linear, int dst_is_linear);
typedef void     (*tms34010_pixblt_b_op_fn)(tms34010_t *cpu, int dst_is_linear);
typedef void     (*word_write_func)(tms34010_t *cpu, uint32_t offset, uint16_t data);
typedef uint16_t (*word_read_func)(tms34010_t *cpu, uint32_t offset);

/* Status register definitions */
#define STBIT_N     TMS34010_ST_N
#define STBIT_C     TMS34010_ST_C
#define STBIT_Z     TMS34010_ST_Z
#define STBIT_V     TMS34010_ST_V
#define STBIT_P     TMS34010_ST_P
#define STBIT_IE    TMS34010_ST_IE
#define STBIT_FE1   TMS34010_ST_FE1
#define STBITS_F1   (0x1fu << 6)
#define STBIT_FE0   TMS34010_ST_FE0
#define STBITS_F0   (0x1fu << 0)

#define N_FLAG()    (cpu->st & STBIT_N)
#define Z_FLAG()    (cpu->st & STBIT_Z)
#define C_FLAG()    (cpu->st & STBIT_C)
#define V_FLAG()    (cpu->st & STBIT_V)
#define P_FLAG()    (cpu->st & STBIT_P)
#define IE_FLAG()   (cpu->st & STBIT_IE)
#define FE0_FLAG()  (cpu->st & STBIT_FE0)
#define FE1_FLAG()  (cpu->st & STBIT_FE1)

#define AREG(i)     (cpu->regs[i].reg)
#define AREG_XY(i)  (cpu->regs[i].xy)
#define AREG_X(i)   (cpu->regs[i].xy.x)
#define AREG_Y(i)   (cpu->regs[i].xy.y)
#define BREG(i)     (cpu->regs[30 - (i)].reg)
#define BREG_XY(i)  (cpu->regs[30 - (i)].xy)
#define BREG_X(i)   (cpu->regs[30 - (i)].xy.x)
#define BREG_Y(i)   (cpu->regs[30 - (i)].xy.y)
#define SP()        AREG(15)
#define FW(i)       ((cpu->st >> ((i) ? 6 : 0)) & 0x1fu)
#define FWEX(i)     ((cpu->st >> ((i) ? 6 : 0)) & 0x3fu)

#define SRCREG(O)     (((O) >> 5) & 0x0f)
#define DSTREG(O)     ((O) & 0x0f)
#define SKIP_WORD()   (cpu->pc += (2u << 3))
#define SKIP_LONG()   (cpu->pc += (4u << 3))
#define PARAM_K(O)    (((O) >> 5) & 0x1f)
#define PARAM_N(O)    ((O) & 0x1f)
#define PARAM_REL8(O) ((int8_t)(O))

/* Implied Operands */
#define SADDR()        BREG(0)
#define SADDR_X()      BREG_X(0)
#define SADDR_Y()      BREG_Y(0)
#define SADDR_XY()     BREG_XY(0)
#define SPTCH()        BREG(1)
#define DADDR()        BREG(2)
#define DADDR_X()      BREG_X(2)
#define DADDR_Y()      BREG_Y(2)
#define DADDR_XY()     BREG_XY(2)
#define DPTCH()        BREG(3)
#define OFFSET()       BREG(4)
#define WSTART_X()     BREG_X(5)
#define WSTART_Y()     BREG_Y(5)
#define WSTART_XY()    BREG_XY(5)
#define WEND_X()       BREG_X(6)
#define WEND_Y()       BREG_Y(6)
#define WEND_XY()      BREG_XY(6)
#define DYDX_X()       BREG_X(7)
#define DYDX_Y()       BREG_Y(7)
#define DYDX_XY()      BREG_XY(7)
#define COLOR0()       BREG(8)
#define COLOR1()       BREG(9)
#define COUNT()        BREG(10)
#define INC1_X()       BREG_X(11)
#define INC1_Y()       BREG_Y(11)
#define INC2_X()       BREG_X(12)
#define INC2_Y()       BREG_Y(12)
#define PATTRN()       BREG(13)
#define TEMP()         BREG(14)

/* Control register helpers */
#define WINDOW_CHECKING()  ((IOREG(REG_CONTROL) >> 6) & 0x03)

static void tms_check_interrupt(tms34010_t *cpu);
#define check_interrupt() tms_check_interrupt(cpu)
static void set_pixel_function(tms34010_t *cpu);
static void set_raster_op(tms34010_t *cpu);

static inline void tms_set_st(tms34010_t *cpu, uint32_t st)
{
    cpu->st = st;
    tms_check_interrupt(cpu);
}

static inline void tms_reset_st(tms34010_t *cpu)
{
    tms_set_st(cpu, 0x00000010u);
}

static inline uint32_t tms_rdmem_word(tms34010_t *cpu, uint32_t A)
{
    A &= ~0x0fu;
    if ((A & 0xfffffe00u) == 0xc0000000u)
        return tms34010_io_r(cpu, (A >> 4) & 0x1fu);
    return cpu->read16(cpu->ctx, A);
}

static inline void tms_wrmem_word(tms34010_t *cpu, uint32_t A, uint32_t V)
{
    A &= ~0x0fu;
    if ((A & 0xfffffe00u) == 0xc0000000u) {
        tms34010_io_w(cpu, (A >> 4) & 0x1fu, (uint16_t)V);
        return;
    }
    cpu->write16(cpu->ctx, A, (uint16_t)V);
}

static inline uint32_t tms_rdmem_dword(tms34010_t *cpu, uint32_t A)
{
    uint32_t lo = tms_rdmem_word(cpu, A);
    uint32_t hi = tms_rdmem_word(cpu, A + 16u);
    return lo | (hi << 16);
}

static inline void tms_wrmem_dword(tms34010_t *cpu, uint32_t A, uint32_t V)
{
    tms_wrmem_word(cpu, A, V & 0xffffu);
    tms_wrmem_word(cpu, A + 16u, (V >> 16) & 0xffffu);
}


#define SET_ST(v)                 tms_set_st(cpu, (v))
#define RESET_ST()                tms_reset_st(cpu)
#define TMS34010_RDMEM_WORD(a)    tms_rdmem_word(cpu, (a))
#define TMS34010_WRMEM_WORD(a,v)  tms_wrmem_word(cpu, (a), (v))
#define TMS34010_RDMEM_DWORD(a)   tms_rdmem_dword(cpu, (a))
#define TMS34010_WRMEM_DWORD(a,v) tms_wrmem_dword(cpu, (a), (v))

static inline uint16_t tms_ropcode(tms34010_t *cpu)
{
    uint32_t pc = cpu->pc;
    cpu->pc += 16u;
    return (uint16_t)tms_rdmem_word(cpu, pc);
}

static inline int16_t tms_param_word(tms34010_t *cpu)
{
    uint32_t pc = cpu->pc;
    cpu->pc += 16u;
    return (int16_t)tms_rdmem_word(cpu, pc);
}

static inline int32_t tms_param_long(tms34010_t *cpu)
{
    uint32_t pc = cpu->pc;
    cpu->pc += 32u;
    return (int32_t)(tms_rdmem_word(cpu, pc) | (tms_rdmem_word(cpu, pc + 16u) << 16));
}

static inline int16_t tms_param_word_no_inc(tms34010_t *cpu)
{
    return (int16_t)tms_rdmem_word(cpu, cpu->pc);
}

static inline int32_t tms_param_long_no_inc(tms34010_t *cpu)
{
    uint32_t pc = cpu->pc;
    return (int32_t)(tms_rdmem_word(cpu, pc) | (tms_rdmem_word(cpu, pc + 16u) << 16));
}

static inline uint32_t tms_rbyte(tms34010_t *cpu, uint32_t offset)
{
    uint32_t ret;
    RFIELDMAC_8();
    return ret;
}

static inline void tms_wbyte(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
    WFIELDMAC_8();
}

static inline uint32_t tms_rlong(tms34010_t *cpu, uint32_t offset)
{
    RFIELDMAC_32();
}

static inline void tms_wlong(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
    WFIELDMAC_32();
}

static inline void tms_push(tms34010_t *cpu, uint32_t data)
{
    SP() -= 0x20;
    tms_wlong(cpu, (uint32_t)SP(), data);
}

static inline int32_t tms_pop(tms34010_t *cpu)
{
    int32_t ret = (int32_t)tms_rlong(cpu, (uint32_t)SP());
    SP() += 0x20;
    return ret;
}



#define ROPCODE()                 tms_ropcode(cpu)
#define PARAM_WORD()              tms_param_word(cpu)
#define PARAM_LONG()              tms_param_long(cpu)
#define PARAM_WORD_NO_INC()       tms_param_word_no_inc(cpu)
#define PARAM_LONG_NO_INC()       tms_param_long_no_inc(cpu)
#define RBYTE(a)                  tms_rbyte(cpu, (a))
#define WBYTE(a,v)                tms_wbyte(cpu, (a), (v))
#define RLONG(a)                  tms_rlong(cpu, (a))
#define WLONG(a,v)                tms_wlong(cpu, (a), (v))
#define PUSH(v)                   tms_push(cpu, (v))
#define POP()                     tms_pop(cpu)

/* Pixel reads */
#define RP(m1,m2) return (tms_rdmem_word(cpu, offset & 0xfffffff0u) >> (offset & (m1))) & (m2);

static uint32_t read_pixel_1(tms34010_t *cpu, uint32_t offset)  { RP(0x0f, 0x01) }
static uint32_t read_pixel_2(tms34010_t *cpu, uint32_t offset)  { RP(0x0e, 0x03) }
static uint32_t read_pixel_4(tms34010_t *cpu, uint32_t offset)  { RP(0x0c, 0x0f) }
static uint32_t read_pixel_8(tms34010_t *cpu, uint32_t offset)  { RP(0x08, 0xff) }
static uint32_t read_pixel_16(tms34010_t *cpu, uint32_t offset) { return tms_rdmem_word(cpu, offset & 0xfffffff0u); }
static uint32_t read_pixel_32(tms34010_t *cpu, uint32_t offset) { return tms_rdmem_dword(cpu, offset & 0xffffffe0u); }
static uint32_t read_pixel_shiftreg(tms34010_t *cpu, uint32_t offset)
{
    if (cpu->to_shiftreg)
        cpu->to_shiftreg(cpu->ctx, offset, cpu->shiftreg);
    return cpu->shiftreg[0];
}

/* Pixel writes */
#define WP(m1,m2) \
    uint32_t a = offset & 0xfffffff0u; \
    uint32_t pix = tms_rdmem_word(cpu, a); \
    uint32_t shiftcount = offset & (m1); \
    data &= (m2); \
    pix = (pix & ~((uint32_t)(m2) << shiftcount)) | (data << shiftcount); \
    tms_wrmem_word(cpu, a, pix);

#define WP_T(m1,m2) \
    data &= (m2); \
    if (data) { \
        uint32_t a = offset & 0xfffffff0u; \
        uint32_t pix = tms_rdmem_word(cpu, a); \
        uint32_t shiftcount = offset & (m1); \
        pix = (pix & ~((uint32_t)(m2) << shiftcount)) | (data << shiftcount); \
        tms_wrmem_word(cpu, a, pix); \
    }

#define WP_R(m1,m2) \
    uint32_t a = offset & 0xfffffff0u; \
    uint32_t pix = tms_rdmem_word(cpu, a); \
    uint32_t shiftcount = offset & (m1); \
    data = cpu->raster_op(cpu, data & (m2), (pix >> shiftcount) & (m2)) & (m2); \
    pix = (pix & ~((uint32_t)(m2) << shiftcount)) | (data << shiftcount); \
    tms_wrmem_word(cpu, a, pix);

#define WP_R_T(m1,m2) \
    uint32_t a = offset & 0xfffffff0u; \
    uint32_t pix = tms_rdmem_word(cpu, a); \
    uint32_t shiftcount = offset & (m1); \
    data = cpu->raster_op(cpu, data & (m2), (pix >> shiftcount) & (m2)) & (m2); \
    if (data) { \
        pix = (pix & ~((uint32_t)(m2) << shiftcount)) | (data << shiftcount); \
        tms_wrmem_word(cpu, a, pix); \
    }

static void write_pixel_1(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP(0x0f, 0x01) }
static void write_pixel_2(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP(0x0e, 0x03) }
static void write_pixel_4(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP(0x0c, 0x0f) }
static void write_pixel_8(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP(0x08, 0xff) }
static void write_pixel_16(tms34010_t *cpu, uint32_t offset, uint32_t data) { tms_wrmem_word(cpu, offset & 0xfffffff0u, data); }
static void write_pixel_32(tms34010_t *cpu, uint32_t offset, uint32_t data) { tms_wrmem_word(cpu, offset & 0xffffffe0u, data); }

static void write_pixel_t_1(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_T(0x0f, 0x01) }
static void write_pixel_t_2(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_T(0x0e, 0x03) }
static void write_pixel_t_4(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_T(0x0c, 0x0f) }
static void write_pixel_t_8(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_T(0x08, 0xff) }
static void write_pixel_t_16(tms34010_t *cpu, uint32_t offset, uint32_t data) { if (data) tms_wrmem_word(cpu, offset & 0xfffffff0u, data); }
static void write_pixel_t_32(tms34010_t *cpu, uint32_t offset, uint32_t data) { if (data) tms_wrmem_dword(cpu, offset & 0xffffffe0u, data); }

static void write_pixel_r_1(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R(0x0f, 0x01) }
static void write_pixel_r_2(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R(0x0e, 0x03) }
static void write_pixel_r_4(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R(0x0c, 0x0f) }
static void write_pixel_r_8(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R(0x08, 0xff) }
static void write_pixel_r_16(tms34010_t *cpu, uint32_t offset, uint32_t data) {
    uint32_t a = offset & 0xfffffff0u;
    tms_wrmem_word(cpu, a, cpu->raster_op(cpu, data, tms_rdmem_word(cpu, a)));
}
static void write_pixel_r_32(tms34010_t *cpu, uint32_t offset, uint32_t data) {
    uint32_t a = offset & 0xffffffe0u;
    tms_wrmem_dword(cpu, a, cpu->raster_op(cpu, data, tms_rdmem_dword(cpu, a)));
}

static void write_pixel_r_t_1(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R_T(0x0f, 0x01) }
static void write_pixel_r_t_2(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R_T(0x0e, 0x03) }
static void write_pixel_r_t_4(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R_T(0x0c, 0x0f) }
static void write_pixel_r_t_8(tms34010_t *cpu, uint32_t offset, uint32_t data)  { WP_R_T(0x08, 0xff) }
static void write_pixel_r_t_16(tms34010_t *cpu, uint32_t offset, uint32_t data) {
    uint32_t a = offset & 0xfffffff0u;
    data = cpu->raster_op(cpu, data, tms_rdmem_word(cpu, a));
    if (data) tms_wrmem_word(cpu, a, data);
}
static void write_pixel_r_t_32(tms34010_t *cpu, uint32_t offset, uint32_t data) {
    uint32_t a = offset & 0xffffffe0u;
    data = cpu->raster_op(cpu, data, tms_rdmem_dword(cpu, a));
    if (data) tms_wrmem_dword(cpu, a, data);
}
static void write_pixel_shiftreg(tms34010_t *cpu, uint32_t offset, uint32_t data)
{
    (void)data;
    if (cpu->from_shiftreg)
        cpu->from_shiftreg(cpu->ctx, offset, cpu->shiftreg);
}

/* Raster operations */
static uint32_t raster_op_1(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return n & o; }
static uint32_t raster_op_2(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return n & ~o; }
static uint32_t raster_op_3(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; (void)n; (void)o; return 0; }
static uint32_t raster_op_4(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return n | ~o; }
static uint32_t raster_op_5(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return ~(n ^ o); }
static uint32_t raster_op_6(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; (void)n; return ~o; }
static uint32_t raster_op_7(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return ~(n | o); }
static uint32_t raster_op_8(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; return n | o; }
static uint32_t raster_op_9(tms34010_t *cpu, uint32_t n, uint32_t o)  { (void)cpu; (void)n; return o; }
static uint32_t raster_op_10(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return n ^ o; }
static uint32_t raster_op_11(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return ~n & o; }
static uint32_t raster_op_12(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; (void)n; (void)o; return 0xffffu; }
static uint32_t raster_op_13(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return ~n | o; }
static uint32_t raster_op_14(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return ~(n & o); }
static uint32_t raster_op_15(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; (void)o; return ~n; }
static uint32_t raster_op_16(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return n + o; }
static uint32_t raster_op_17(tms34010_t *cpu, uint32_t n, uint32_t o) {
    uint32_t max = 0xffffffffu >> (32 - IOREG(REG_PSIZE));
    uint32_t res = n + o;
    return (res > max) ? max : res;
}
static uint32_t raster_op_18(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return o - n; }
static uint32_t raster_op_19(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return (o > n) ? o - n : 0; }
static uint32_t raster_op_20(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return (o > n) ? o : n; }
static uint32_t raster_op_21(tms34010_t *cpu, uint32_t n, uint32_t o) { (void)cpu; return (o > n) ? n : o; }

static const tms34010_pixel_write_fn s_pixel_write_ops[4][6] = {
    { write_pixel_1,     write_pixel_2,     write_pixel_4,     write_pixel_8,     write_pixel_16,     write_pixel_32     },
    { write_pixel_r_1,   write_pixel_r_2,   write_pixel_r_4,   write_pixel_r_8,   write_pixel_r_16,   write_pixel_r_32   },
    { write_pixel_t_1,   write_pixel_t_2,   write_pixel_t_4,   write_pixel_t_8,   write_pixel_t_16,   write_pixel_t_32   },
    { write_pixel_r_t_1, write_pixel_r_t_2, write_pixel_r_t_4, write_pixel_r_t_8, write_pixel_r_t_16, write_pixel_r_t_32 }
};

static const tms34010_pixel_read_fn s_pixel_read_ops[6] = {
    read_pixel_1, read_pixel_2, read_pixel_4, read_pixel_8, read_pixel_16, read_pixel_32
};

static const tms34010_raster_op_fn s_raster_ops[32] = {
    NULL,         raster_op_1,  raster_op_2,  raster_op_3,
    raster_op_4,  raster_op_5,  raster_op_6,  raster_op_7,
    raster_op_8,  raster_op_9,  raster_op_10, raster_op_11,
    raster_op_12, raster_op_13, raster_op_14, raster_op_15,
    raster_op_16, raster_op_17, raster_op_18, raster_op_19,
    raster_op_20, raster_op_21, NULL,         NULL,
    NULL,         NULL,         NULL,         NULL,
    NULL,         NULL,         NULL,         NULL
};

static void set_pixel_function(tms34010_t *cpu)
{
    uint32_t i1, i2;
    if (IOREG(REG_DPYCTL) & 0x0800) {
        cpu->pixel_write = write_pixel_shiftreg;
        cpu->pixel_read  = read_pixel_shiftreg;
        return;
    }
    switch (IOREG(REG_PSIZE)) {
        default:
        case 0x01: i2 = 0; break;
        case 0x02: i2 = 1; break;
        case 0x04: i2 = 2; break;
        case 0x08: i2 = 3; break;
        case 0x10: i2 = 4; break;
        case 0x20: i2 = 5; break;
    }
    if (IOREG(REG_CONTROL) & 0x20)
        i1 = cpu->raster_op ? 3 : 2;
    else
        i1 = cpu->raster_op ? 1 : 0;
    cpu->pixel_write = s_pixel_write_ops[i1][i2];
    cpu->pixel_read  = s_pixel_read_ops[i2];
}

static void set_raster_op(tms34010_t *cpu)
{
    cpu->raster_op = s_raster_ops[(IOREG(REG_CONTROL) >> 10) & 0x1f];
}

/* Field read/write functions (defines s_wfield_functions and s_rfield_functions) */
#include "tms34010_fld.inc"

#define WFIELD0(a,b)    s_wfield_functions[FW(0)](cpu, (a), (b))
#define WFIELD1(a,b)    s_wfield_functions[FW(1)](cpu, (a), (b))
#define RFIELD0(a)      s_rfield_functions[FWEX(0)](cpu, (a))
#define RFIELD1(a)      s_rfield_functions[FWEX(1)](cpu, (a))
#define WPIXEL(a,b)     cpu->pixel_write(cpu, (a), (b))
#define RPIXEL(a)       cpu->pixel_read(cpu, (a))

/* Opcode implementations */
#include "tms34010_ops.inc"
#include "tms34010_gfx.inc"

/* Master opcode table (must come after opcode implementations) */
#include "tms34010_tbl.inc"

static void tms_check_interrupt(tms34010_t *cpu)
{
    int vector = 0;
    int irq;

    if (!cpu->executing)
        return;

    /* NMI */
    if (IOREG(REG_HSTCTLH) & 0x0100) {
        IOREG(REG_HSTCTLH) &= ~0x0100u;
        if (!(IOREG(REG_HSTCTLH) & 0x0200)) {
            tms_push(cpu, cpu->pc);
            tms_push(cpu, cpu->st);
        }
        tms_reset_st(cpu);
        cpu->pc = tms_rlong(cpu, 0xfffffee0u);
        COUNT_CYCLES(16);
        return;
    }

    irq = IOREG(REG_INTPEND) & IOREG(REG_INTENB);
    if (!IE_FLAG() || !irq)
        return;

    if (irq & TMS34010_HI)        vector = (int)0xfffffec0u;
    else if (irq & TMS34010_DI)   vector = (int)0xfffffea0u;
    else if (irq & TMS34010_WV)   vector = (int)0xfffffe80u;
    else if (irq & TMS34010_INT1) vector = (int)0xffffffc0u;
    else if (irq & TMS34010_INT2) vector = (int)0xffffffa0u;

    if (vector) {
        tms_push(cpu, cpu->pc);
        tms_push(cpu, cpu->st);
        tms_reset_st(cpu);
        cpu->pc = tms_rlong(cpu, (uint32_t)vector);
        COUNT_CYCLES(16);
    }
}

void tms34010_init(tms34010_t *cpu, void *ctx,
                   tms34010_read16_fn read16, tms34010_write16_fn write16)
{
    memset(cpu, 0, sizeof(*cpu));
    cpu->ctx = ctx;
    cpu->read16 = read16;
    cpu->write16 = write16;
    cpu->pixperclock = 2;
    cpu->screen_width = 400;
    cpu->cycles_per_line = 3163;
}

void tms34010_reset(tms34010_t *cpu)
{
    cpu->ppc = 0;
    cpu->st = 0;
    cpu->pixel_write = write_pixel_8;
    cpu->pixel_read = read_pixel_8;
    cpu->raster_op = NULL;
    cpu->convsp = 0;
    cpu->convdp = 0;
    cpu->convmp = 0;
    cpu->gfxcycles = 0;
    cpu->pixelshift = 0;
    cpu->hblank_stable = 0;
    cpu->external_host_access = 0;
    cpu->executing = 0;
    cpu->icount = 0;
    cpu->total_cycles = 0;
    cpu->hpos_cycles = 0;
    memset(cpu->regs, 0, sizeof(cpu->regs));
    memset(cpu->ioregs, 0, sizeof(cpu->ioregs));
    memset(cpu->shiftreg, 0, sizeof(cpu->shiftreg));

    cpu->pc = tms_rlong(cpu, 0xffffffe0u) & 0xfffffff0u;
    tms_reset_st(cpu);
    cpu->reset_deferred = cpu->halt_on_reset;
    if (cpu->reset_deferred) {
        tms34010_io_w(cpu, REG_HSTCTLH, 0x8000);
    }
}

void tms34010_set_irq_line(tms34010_t *cpu, int line, int asserted)
{
    uint16_t bit = (line == 0) ? TMS34010_INT1 : (line == 1 ? TMS34010_INT2 : 0);
    if (!bit) return;
    if (asserted)
        IOREG(REG_INTPEND) |= bit;
    else
        IOREG(REG_INTPEND) &= (uint16_t)~bit;
}

void tms34010_trigger_internal_int(tms34010_t *cpu, uint16_t mask)
{
    IOREG(REG_INTPEND) |= mask;
}

int tms34010_step(tms34010_t *cpu)
{
    if (IOREG(REG_HSTCTLH) & 0x8000)
        return 1;
    if (cpu->reset_deferred) {
        cpu->reset_deferred = 0;
        cpu->pc = tms_rlong(cpu, 0xffffffe0u) & 0xfffffff0u;
    }
    cpu->icount = 1;
    cpu->executing = 1;
    tms_check_interrupt(cpu);
    cpu->ppc = cpu->pc;
    uint16_t op = tms_ropcode(cpu);
    if (cpu->trace_cb)
        cpu->trace_cb(cpu->ctx, cpu->ppc, op);
    s_opcode_table[op >> 4](cpu, op);
    cpu->executing = 0;
    int ran = 1 - cpu->icount;
    if (ran < 1) ran = 1;
    cpu->total_cycles += (uint64_t)ran;
    cpu->hpos_cycles += ran;
    return ran;
}

void tms34010_abort_timeslice(tms34010_t *cpu)
{
    if (cpu->executing && cpu->icount > 0) {
        cpu->aborted_cycles += cpu->icount;
        cpu->icount = 0;
    }
}

int tms34010_run(tms34010_t *cpu, int cycles)
{
    if (cycles <= 0) return 0;
    if (IOREG(REG_HSTCTLH) & 0x8000) {
        cpu->total_cycles += (uint64_t)cycles;
        return cycles;
    }
    if (cpu->reset_deferred) {
        cpu->reset_deferred = 0;
        cpu->pc = tms_rlong(cpu, 0xffffffe0u) & 0xfffffff0u;
    }
    cpu->icount = cycles;
    cpu->aborted_cycles = 0;
    cpu->executing = 1;
    tms_check_interrupt(cpu);
    if (!cpu->trace_cb) {
        do {
            uint16_t op;
            cpu->ppc = cpu->pc;
            op = tms_ropcode(cpu);
            s_opcode_table[op >> 4](cpu, op);
        } while (cpu->icount > 0);
    } else {
        do {
            uint16_t op;
            cpu->ppc = cpu->pc;
            op = tms_ropcode(cpu);
            if (cpu->trace_cb) cpu->trace_cb(cpu->ctx, cpu->ppc, op);
            s_opcode_table[op >> 4](cpu, op);
        } while (cpu->icount > 0);
    }
    cpu->executing = 0;
    int ran = cycles - cpu->icount - cpu->aborted_cycles;
    if (ran < 1) ran = 1;
    cpu->aborted_cycles = 0;
    cpu->total_cycles += (uint64_t)ran;
    cpu->hpos_cycles += ran;
    return ran;
}

void tms34010_scanline_begin(tms34010_t *cpu, int vcount)
{
    int enabled = IOREG(REG_DPYCTL) & 0x8000;
    int vsblnk = IOREG(REG_VSBLNK);

    cpu->hpos_cycles = 0;
    IOREG(REG_VCOUNT) = (uint16_t)vcount;

    if (enabled && vcount == IOREG(REG_DPYINT)) {
        IOREG(REG_INTPEND) |= TMS34010_DI;
    }

    if (vcount == vsblnk) {
        IOREG(REG_DPYADR) = IOREG(REG_DPYSTRT);
    }
}

void tms34010_scanline_end(tms34010_t *cpu, int vcount)
{
    int vsblnk = IOREG(REG_VSBLNK);
    int veblnk = IOREG(REG_VEBLNK);

    if (vcount >= veblnk && vcount < vsblnk) {
        uint16_t dpyadr = IOREG(REG_DPYADR);
        if ((dpyadr & 3) == 0)
            dpyadr = (uint16_t)(((dpyadr & 0xfffc) - (IOREG(REG_DPYCTL) & 0x03fc)) | (IOREG(REG_DPYSTRT) & 0x0003));
        else
            dpyadr = (uint16_t)((dpyadr & 0xfffc) | ((dpyadr - 1) & 3));
        IOREG(REG_DPYADR) = dpyadr;
    }
}

void tms34010_scanline_tick(tms34010_t *cpu, int vcount)
{
    tms34010_scanline_begin(cpu, vcount);
    tms34010_scanline_end(cpu, vcount);
}

void tms34010_get_display_params(const tms34010_t *cpu, tms34010_display_params_t *params)
{
    params->enabled = (IOREG(REG_DPYCTL) & 0x8000) ? 1 : 0;
    params->vcount  = IOREG(REG_VCOUNT);
    params->veblnk  = IOREG(REG_VEBLNK);
    params->vsblnk  = IOREG(REG_VSBLNK);
    params->heblnk  = IOREG(REG_HEBLNK) * cpu->pixperclock;
    params->hsblnk  = IOREG(REG_HSBLNK) * cpu->pixperclock;

    uint16_t dpyadr = IOREG(REG_DPYADR);
    if (!(IOREG(REG_DPYCTL) & 0x0400))
        dpyadr ^= 0xfffcu;
    params->rowaddr = dpyadr >> 4;
    params->coladdr = (uint16_t)(((dpyadr & 0x007c) << 4) | (IOREG(REG_DPYTAP) & 0x3fff));
    params->yoffset = (uint8_t)((IOREG(REG_DPYSTRT) - IOREG(REG_DPYADR)) & 3);
}

uint16_t tms34010_io_r(tms34010_t *cpu, uint32_t offset)
{
    offset &= 0x1fu;
    switch (offset) {
        case REG_HCOUNT: {
            int total = IOREG(REG_HTOTAL) + 1;
            int cpl = cpu->cycles_per_line > 0 ? cpu->cycles_per_line : 3163;
            int hpos = cpu->hpos_cycles;
            if (hpos < 0) hpos = 0;
            if (hpos >= cpl) hpos = cpl - 1;
            int result = (hpos * total) / cpl + IOREG(REG_HEBLNK);
            if (result > total) result -= total;
            return (uint16_t)result;
        }
        case REG_REFCNT:
            return (uint16_t)((cpu->total_cycles / 16u) & 0xfffcu);
        case REG_INTPEND:
            return IOREG(REG_INTPEND);
        default:
            return IOREG(offset);
    }
}

void tms34010_io_w(tms34010_t *cpu, uint32_t offset, uint16_t data)
{
    offset &= 0x1fu;
    uint16_t oldreg = IOREG(offset);
    IOREG(offset) = data;

    switch (offset) {
        case REG_CONTROL:
            set_raster_op(cpu);
            set_pixel_function(cpu);
            break;

        case REG_PSIZE:
            set_pixel_function(cpu);
            switch (data) {
                default:
                case 0x01: cpu->pixelshift = 0; break;
                case 0x02: cpu->pixelshift = 1; break;
                case 0x04: cpu->pixelshift = 2; break;
                case 0x08: cpu->pixelshift = 3; break;
                case 0x10: cpu->pixelshift = 4; break;
                case 0x20: cpu->pixelshift = 5; break;
            }
            break;

        case REG_DPYCTL:
            set_pixel_function(cpu);
            break;

        case REG_HSTCTLH:
            if ((data & 0x8000) && !cpu->external_host_access)
                cpu->icount = 0;
            if (data & 0x0100)
                tms_check_interrupt(cpu);
            break;

        case REG_HSTCTLL: {
            uint16_t newreg;
            if (!cpu->external_host_access) {
                newreg = (uint16_t)((oldreg & 0xff8f) | (data & 0x0070));
                newreg |= data & 0x0080;
                newreg &= data | ~0x0008u;
            } else {
                newreg = (uint16_t)((oldreg & 0xfff8) | (data & 0x0007));
                newreg &= data | ~0x0080u;
                newreg |= data & 0x0008;
            }
            IOREG(offset) = newreg;
            if (!(oldreg & 0x0008) && (newreg & 0x0008))
                IOREG(REG_INTPEND) |= TMS34010_HI;
            else if ((oldreg & 0x0008) && !(newreg & 0x0008))
                IOREG(REG_INTPEND) &= (uint16_t)~TMS34010_HI;
            break;
        }

        case REG_CONVSP:
            cpu->convsp = 1 << (~data & 0x1f);
            break;

        case REG_CONVDP:
            cpu->convdp = 1 << (~data & 0x1f);
            break;

        case REG_INTENB:
            tms_check_interrupt(cpu);
            break;

        case REG_INTPEND:
            IOREG(REG_INTPEND) = oldreg;
            if (!(data & TMS34010_WV))
                IOREG(REG_INTPEND) &= (uint16_t)~TMS34010_WV;
            if (!(data & TMS34010_DI))
                IOREG(REG_INTPEND) &= (uint16_t)~TMS34010_DI;
            break;

        case REG_HEBLNK:
        case REG_HSBLNK:
            if (oldreg != data)
                cpu->hblank_stable = 0;
            break;
    }
}

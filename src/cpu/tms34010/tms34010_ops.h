/*
 * TMS34010 field & memory I/O macros (C99 port).
 *
 * Adapted from MAME's 34010ops.h (BSD-3-Clause):
 *   Copyright Alex Pasadyn, Zsolt Vasvari
 *   Parts based on code by Aaron Giles
 */
#ifndef ARCADEPORT_TMS34010_OPS_H
#define ARCADEPORT_TMS34010_OPS_H

static inline uint32_t tms_sext(uint32_t v, int bits)
{
    return (uint32_t)((int32_t)(v << (32 - bits)) >> (32 - bits));
}

static inline int64_t mul_32x32(int32_t a, int32_t b)
{
    return (int64_t)a * (int64_t)b;
}

static inline uint64_t mulu_32x32(uint32_t a, uint32_t b)
{
    return (uint64_t)a * (uint64_t)b;
}

#define IOREG(reg)        (cpu->ioregs[reg])
#define SMART_IOREG(reg)  (cpu->ioregs[TMS34010_REG_##reg])
#define PBH()             (IOREG(TMS34010_REG_CONTROL) & 0x0100)
#define PBV()             (IOREG(TMS34010_REG_CONTROL) & 0x0200)

#define REG_HESYNC   TMS34010_REG_HESYNC
#define REG_HEBLNK   TMS34010_REG_HEBLNK
#define REG_HSBLNK   TMS34010_REG_HSBLNK
#define REG_HTOTAL   TMS34010_REG_HTOTAL
#define REG_VESYNC   TMS34010_REG_VESYNC
#define REG_VEBLNK   TMS34010_REG_VEBLNK
#define REG_VSBLNK   TMS34010_REG_VSBLNK
#define REG_VTOTAL   TMS34010_REG_VTOTAL
#define REG_DPYCTL   TMS34010_REG_DPYCTL
#define REG_DPYSTRT  TMS34010_REG_DPYSTRT
#define REG_DPYINT   TMS34010_REG_DPYINT
#define REG_CONTROL  TMS34010_REG_CONTROL
#define REG_HSTDATA  TMS34010_REG_HSTDATA
#define REG_HSTADRL  TMS34010_REG_HSTADRL
#define REG_HSTADRH  TMS34010_REG_HSTADRH
#define REG_HSTCTLL  TMS34010_REG_HSTCTLL
#define REG_HSTCTLH  TMS34010_REG_HSTCTLH
#define REG_INTENB   TMS34010_REG_INTENB
#define REG_INTPEND  TMS34010_REG_INTPEND
#define REG_CONVSP   TMS34010_REG_CONVSP
#define REG_CONVDP   TMS34010_REG_CONVDP
#define REG_PSIZE    TMS34010_REG_PSIZE
#define REG_PMASK    TMS34010_REG_PMASK
#define REG_DPYTAP   TMS34010_REG_DPYTAP
#define REG_HCOUNT   TMS34010_REG_HCOUNT
#define REG_VCOUNT   TMS34010_REG_VCOUNT
#define REG_DPYADR   TMS34010_REG_DPYADR
#define REG_REFCNT   TMS34010_REG_REFCNT

#define WFIELDMAC(MASK,MAX)                                                         \
    uint32_t shift = offset & 0x0f;                                                 \
    uint32_t masked_data = data & (MASK);                                           \
    uint32_t old;                                                                   \
    offset = offset & 0xfffffff0u;                                                  \
    if (shift >= (MAX))                                                             \
    {                                                                               \
        old = (uint32_t)TMS34010_RDMEM_DWORD(offset) & ~((uint32_t)(MASK) << shift);\
        TMS34010_WRMEM_DWORD(offset, (masked_data << shift) | old);                 \
    }                                                                               \
    else                                                                            \
    {                                                                               \
        old = (uint32_t)TMS34010_RDMEM_WORD(offset) & ~((uint32_t)(MASK) << shift); \
        TMS34010_WRMEM_WORD(offset, ((masked_data & (MASK)) << shift) | old);       \
    }

#define WFIELDMAC_BIG(MASK,MAX)                                                     \
    uint32_t shift = offset & 0x0f;                                                 \
    uint32_t masked_data = data & (MASK);                                           \
    uint32_t old;                                                                   \
    offset = offset & 0xfffffff0u;                                                  \
    old = (uint32_t)TMS34010_RDMEM_DWORD(offset) & ~(uint32_t)((uint32_t)(MASK) << shift); \
    TMS34010_WRMEM_DWORD(offset, (uint32_t)(masked_data << shift) | old);           \
    if (shift >= (MAX))                                                             \
    {                                                                               \
        shift = 32 - shift;                                                         \
        old = (uint32_t)TMS34010_RDMEM_WORD(offset + 0x20) & ~((uint32_t)(MASK) >> shift); \
        TMS34010_WRMEM_WORD(offset, (masked_data >> shift) | old);                  \
    }

#define WFIELDMAC_8()  do { WFIELDMAC(0xffu, 9); } while (0)
#define RFIELDMAC_8()  do { RFIELDMAC(0xffu, 9); } while (0)

#define WFIELDMAC_32()                                                              \
    if (offset & 0x0f)                                                              \
    {                                                                               \
        uint32_t shift = offset & 0x0f;                                             \
        uint32_t old;                                                               \
        uint32_t hiword;                                                            \
        offset &= 0xfffffff0u;                                                      \
        old =    ((uint32_t)TMS34010_RDMEM_DWORD(offset)      & (0xffffffffu >> (0x20 - shift))); \
        hiword = ((uint32_t)TMS34010_RDMEM_DWORD(offset+0x20) & (0xffffffffu << shift));          \
        TMS34010_WRMEM_DWORD(offset,      (data << shift) | old);                   \
        TMS34010_WRMEM_DWORD(offset+0x20, (data >> (0x20 - shift)) | hiword);       \
    }                                                                               \
    else                                                                            \
        TMS34010_WRMEM_DWORD(offset, data);

#define RFIELDMAC(MASK,MAX)                                                         \
    uint32_t shift = offset & 0x0f;                                                 \
    offset = offset & 0xfffffff0u;                                                  \
    if (shift >= (MAX))                                                             \
        ret = (TMS34010_RDMEM_DWORD(offset) >> shift) & (MASK);                     \
    else                                                                            \
        ret = (TMS34010_RDMEM_WORD(offset) >> shift) & (MASK);

#define RFIELDMAC_BIG(MASK,MAX)                                                     \
    uint32_t shift = offset & 0x0f;                                                 \
    offset = offset & 0xfffffff0u;                                                  \
    ret = (uint32_t)TMS34010_RDMEM_DWORD(offset) >> shift;                          \
    if (shift >= (MAX))                                                             \
        ret |= (TMS34010_RDMEM_WORD(offset + 0x20) << (32 - shift));                \
    ret &= (MASK);

#define RFIELDMAC_32()                                                              \
    if (offset & 0x0f)                                                              \
    {                                                                               \
        uint32_t shift = offset & 0x0f;                                             \
        offset &= 0xfffffff0u;                                                      \
        return (((uint32_t)TMS34010_RDMEM_DWORD(offset) >> shift) |                 \
                (TMS34010_RDMEM_DWORD(offset + 0x20) << (0x20 - shift)));           \
    }                                                                               \
    else                                                                            \
        return TMS34010_RDMEM_DWORD(offset);

#endif /* ARCADEPORT_TMS34010_OPS_H */

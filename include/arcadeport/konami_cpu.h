/*
 * Konami 053248 custom CPU (HD6309/M6809-derived) — pure C99 core.
 * Derived from MAME 0.276 devices/cpu/m6809/{konami.cpp,konami.lst,base6x09.lst,m6809inl.h}
 * (BSD-3-Clause, copyright Nathan Woods).
 */
#ifndef ARCADEPORT_KONAMI_CPU_H
#define ARCADEPORT_KONAMI_CPU_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KONAMI_CC_C 0x01u
#define KONAMI_CC_V 0x02u
#define KONAMI_CC_Z 0x04u
#define KONAMI_CC_N 0x08u
#define KONAMI_CC_I 0x10u
#define KONAMI_CC_H 0x20u
#define KONAMI_CC_F 0x40u
#define KONAMI_CC_E 0x80u

typedef uint8_t (*konami_read_fn)(void *ctx, uint16_t addr);
typedef void    (*konami_write_fn)(void *ctx, uint16_t addr, uint8_t val);
typedef void    (*konami_setline_fn)(void *ctx, uint8_t val);

typedef struct konami_cpu {
    uint8_t  a, b, dp, cc;
    uint16_t x, y, u, s, pc;
    uint8_t  irq_line;
    uint8_t  firq_line;
    uint8_t  nmi_line;
    uint8_t  nmi_armed;
    uint8_t  nmi_asserted;
    uint8_t  lic;
    int      cycles;

    void             *ctx;
    konami_read_fn    read;
    konami_write_fn   write;
    konami_setline_fn set_lines;
} konami_cpu_t;

void konami_init(konami_cpu_t *c, void *ctx,
                 konami_read_fn rd, konami_write_fn wr, konami_setline_fn sl);
void konami_reset(konami_cpu_t *c);
void konami_set_irq(konami_cpu_t *c, int state);
void konami_set_firq(konami_cpu_t *c, int state);
void konami_set_nmi(konami_cpu_t *c, int state);
int  konami_step(konami_cpu_t *c);          /* execute 1 instruction; returns cycles */
int  konami_run(konami_cpu_t *c, int budget); /* run >= budget cycles; returns actual */

#ifdef __cplusplus
}
#endif
#endif

#ifndef ARCADEPORT_I186_H
#define ARCADEPORT_I186_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 80186 real mode. Physical addresses are 20-bit: (segment << 4) + offset,
   wrapped at 1 MiB. The bus is byte-wide so a board can sit behind it. */

enum {
    I186_CF = 0x0001,
    I186_PF = 0x0004,
    I186_AF = 0x0010,
    I186_ZF = 0x0040,
    I186_SF = 0x0080,
    I186_TF = 0x0100,
    I186_IF = 0x0200,
    I186_DF = 0x0400,
    I186_OF = 0x0800
};

/* Bits 15-12 and bit 1 read as 1. Bits 3 and 5 read as 0. */
#define I186_FLAG_FIXED 0xF002u

typedef struct i186_bus {
    uint8_t (*read)(void *ctx, uint32_t addr);
    void (*write)(void *ctx, uint32_t addr, uint8_t value);
    uint8_t (*in)(void *ctx, uint16_t port);
    void (*out)(void *ctx, uint16_t port, uint8_t value);
    void *ctx;
    /* Optional. When set, OUT and word memory writes go through these so a
       board sees whole 16-bit accesses (the 80186 control block needs them).
       out16 width 1 is a byte OUT and passes all of AX, as the chip drives
       both bytes onto its internal bus; width 2 is a word OUT. */
    void (*out16)(void *ctx, uint16_t port, uint16_t value, int width);
    void (*write16)(void *ctx, uint32_t addr, uint16_t value);
} i186_bus;

typedef struct i186 {
    uint16_t ax, cx, dx, bx;
    uint16_t sp, bp, si, di;
    uint16_t es, cs, ss, ds;
    uint16_t ip;
    uint16_t flags;
    uint8_t halted;
    uint8_t intr_pending;
    uint8_t intr_vector;
    const i186_bus *bus;
} i186_t;

void i186_reset(i186_t *cpu);
int i186_step(i186_t *cpu);
/* Latch one interrupt. Taken on the next step if IF is set. */
void i186_request(i186_t *cpu, int vector);

uint8_t i186_read(i186_t *cpu, uint32_t addr);
void i186_write(i186_t *cpu, uint32_t addr, uint8_t value);
uint8_t i186_in(i186_t *cpu, uint16_t port);
void i186_out(i186_t *cpu, uint16_t port, uint8_t value);

typedef enum i186_kind {
    I186_KIND_UNKNOWN = 0,
    I186_KIND_NOP,
    I186_KIND_HLT,
    I186_KIND_MOV_R_IMM,
    I186_KIND_ADD_AX_IMM,
    I186_KIND_JMP_REL
} i186_kind;

typedef struct i186_insn {
    uint8_t len;
    uint8_t bytes[16];
    i186_kind kind;
    uint8_t reg;
    uint16_t imm;
    int rel;
    char text[80];
} i186_insn;

int i186_decode(const uint8_t *mem, size_t avail, i186_insn *out);
int i186_emit_c(const uint8_t *image, size_t length, uint16_t origin, FILE *out);

/* Used by emitted C. Same flag path as the interpreter. */
void i186_add_ax_imm(i186_t *c, uint16_t imm);
void i186_mov_r16_imm(i186_t *c, int reg, uint16_t imm);

#ifdef __cplusplus
}
#endif

#endif

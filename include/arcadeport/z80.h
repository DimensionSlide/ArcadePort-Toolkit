#ifndef ARCADEPORT_Z80_H
#define ARCADEPORT_Z80_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    Z80_CF = 0x01,
    Z80_NF = 0x02,
    Z80_PF = 0x04,
    Z80_XF = 0x08,
    Z80_HF = 0x10,
    Z80_YF = 0x20,
    Z80_ZF = 0x40,
    Z80_SF = 0x80
};

/* Pluggable memory and I/O. The recompiled program and the interpreter both
   talk to the board through this. No OS calls live behind it. */
typedef struct z80_bus {
    uint8_t (*read)(void *ctx, uint16_t addr);
    void (*write)(void *ctx, uint16_t addr, uint8_t value);
    uint8_t (*in)(void *ctx, uint16_t port);
    void (*out)(void *ctx, uint16_t port, uint8_t value);
    void *ctx;
} z80_bus;

typedef struct z80 {
    uint8_t b, c, d, e, h, l, a, f;
    uint8_t b2, c2, d2, e2, h2, l2, a2, f2;
    uint8_t ixh, ixl, iyh, iyl;
    uint16_t sp, pc, wz;
    uint8_t i, r;
    uint8_t iff1, iff2, im;
    uint8_t halted;
    uint8_t ei_delay;
    uint8_t q; /* 0, or F, after the previous instruction. See z80_ops.h. */
    uint8_t irq;
    uint8_t nmi;
    uint8_t irq_vec;     /* IM 2 vector low byte supplied by the device (Phase 10) */
    uint8_t irq_vec_set; /* 0: the historic 0xff low byte is used */
    uint8_t exact_idx_timing; /* 1: count the DD/FD prefix T-states of IX/IY register forms; the board sets it after z80_reset (Frogger) */
    const z80_bus *bus;
} z80_t;

void z80_reset(z80_t *cpu);

/* Execute one instruction. Returns an approximate T-state count.
   Flag results are the tested contract. Indexed and repeated timings are
   approximate until the frame harness locks them to a board profile. */
int z80_step(z80_t *cpu);

uint8_t z80_read(z80_t *cpu, uint16_t addr);
void z80_write(z80_t *cpu, uint16_t addr, uint8_t value);
uint8_t z80_in(z80_t *cpu, uint16_t port);
void z80_out(z80_t *cpu, uint16_t port, uint8_t value);

typedef enum z80_kind {
    Z80_KIND_UNKNOWN = 0,
    Z80_KIND_NOP,
    Z80_KIND_HALT,
    Z80_KIND_LD_R_N,
    Z80_KIND_LD_R_R,
    Z80_KIND_INC_R,
    Z80_KIND_DEC_R,
    Z80_KIND_ALU_N,
    Z80_KIND_ALU_R,
    Z80_KIND_JR,
    Z80_KIND_JP,
    Z80_KIND_RET
} z80_kind;

typedef struct z80_insn {
    uint8_t len;
    uint8_t bytes[8];
    z80_kind kind;
    uint8_t reg;
    uint8_t reg2;
    uint8_t alu;
    uint8_t cc; /* 0..7, or 8 for an unconditional JR/JP/RET */
    uint8_t imm;
    uint16_t imm16;
    int rel;
    int undocumented;
    char text[96];
} z80_insn;

/* Decode one instruction at mem[0]. Returns 0 if fewer than one byte is
   available. `avail` is the number of bytes that may be read. */
int z80_decode(const uint8_t *mem, size_t avail, z80_insn *out);

/* Emit a C translation unit for a flat image loaded at `origin`.
   Indirect jumps, self-modified bytes, and opcodes the emitter does not
   lower yet become calls to z80_step. Returns 0 on success. */
int z80_emit_c(const uint8_t *image, size_t length, uint16_t origin, FILE *out);

#ifdef __cplusplus
}
#endif

#endif

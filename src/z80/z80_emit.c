#include "arcadeport/z80.h"
#include "arcadeport/z80_ops.h"

#include <stdlib.h>
#include <string.h>

/* Instruction-granularity C emission.
   Every decoded PC becomes a function. Lowered opcodes call the same helpers
   as the interpreter. Anything else is one z80_step, which covers indirect
   jumps and opcodes that are not lowered yet (prefixes, CB, ED). */

static int in_image(uint16_t origin, size_t length, uint16_t addr) {
    return (unsigned)(addr - origin) < length;
}

static void emit_lowered(FILE *out, const z80_insn *in, uint16_t pc) {
    uint16_t next = (uint16_t)(pc + in->len);
    switch (in->kind) {
    case Z80_KIND_NOP:
        fprintf(out, "    cpu->q = 0;\n");
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_HALT:
        fprintf(out, "    cpu->q = 0;\n");
        fprintf(out, "    cpu->halted = 1;\n");
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_LD_R_N:
        fprintf(out, "    z80_emit_ld_n(cpu, %u, 0x%02x);\n", in->reg, in->imm);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_LD_R_R:
        fprintf(out, "    z80_emit_ld_r(cpu, %u, %u);\n", in->reg, in->reg2);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_INC_R:
        fprintf(out, "    z80_emit_inc(cpu, %u);\n", in->reg);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_DEC_R:
        fprintf(out, "    z80_emit_dec(cpu, %u);\n", in->reg);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_ALU_N:
        fprintf(out, "    z80_alu(cpu, %u, 0x%02x);\n", in->alu, in->imm);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_ALU_R:
        fprintf(out, "    z80_emit_alu_r(cpu, %u, %u);\n", in->alu, in->reg);
        fprintf(out, "    cpu->pc = 0x%04x;\n", next);
        break;
    case Z80_KIND_JR: {
        uint16_t target = (uint16_t)(next + in->rel);
        if (in->cc == 8) {
            fprintf(out, "    cpu->q = 0;\n");
            fprintf(out, "    cpu->wz = 0x%04x;\n", target);
            fprintf(out, "    cpu->pc = 0x%04x;\n", target);
        } else {
            fprintf(out, "    cpu->q = 0;\n");
            fprintf(out, "    cpu->pc = 0x%04x;\n", next);
            fprintf(out, "    if (z80_cc_met(cpu, %u)) {\n", in->cc);
            fprintf(out, "        cpu->wz = 0x%04x;\n", target);
            fprintf(out, "        cpu->pc = 0x%04x;\n", target);
            fprintf(out, "    }\n");
        }
        break;
    }
    case Z80_KIND_JP:
        fprintf(out, "    cpu->q = 0;\n");
        fprintf(out, "    cpu->wz = 0x%04x;\n", in->imm16);
        if (in->cc == 8) {
            fprintf(out, "    cpu->pc = 0x%04x;\n", in->imm16);
        } else {
            fprintf(out, "    cpu->pc = 0x%04x;\n", next);
            fprintf(out, "    if (z80_cc_met(cpu, %u)) cpu->pc = 0x%04x;\n", in->cc, in->imm16);
        }
        break;
    case Z80_KIND_RET:
        fprintf(out, "    z80_emit_ret(cpu);\n");
        break;
    default:
        fprintf(out, "    z80_step(cpu);\n");
        break;
    }
}

static void add_leader(uint8_t *queued, uint16_t *leaders, size_t *nlead,
                       uint16_t origin, size_t length, uint16_t addr) {
    size_t off;
    if (!in_image(origin, length, addr)) return;
    off = (size_t)(addr - origin);
    if (queued[off]) return;
    queued[off] = 1;
    leaders[(*nlead)++] = addr;
}

int z80_emit_c(const uint8_t *image, size_t length, uint16_t origin, FILE *out) {
    uint8_t *queued;
    uint16_t *leaders;
    size_t nlead = 0;
    size_t cap = length + 1;
    size_t i;
    if (!image || !out) return -1;
    queued = (uint8_t *)calloc(length ? length : 1, 1);
    leaders = (uint16_t *)calloc(cap, sizeof(uint16_t));
    if (!queued || !leaders) {
        free(queued);
        free(leaders);
        return -1;
    }
    add_leader(queued, leaders, &nlead, origin, length, origin);
    for (i = 0; i < nlead; i++) {
        uint16_t pc = leaders[i];
        while (in_image(origin, length, pc)) {
            z80_insn in;
            size_t off = (size_t)(pc - origin);
            uint16_t next;
            if (pc != leaders[i] && queued[off]) break;
            if (!z80_decode(image + off, length - off, &in) || in.len == 0) break;
            next = (uint16_t)(pc + in.len);
            if (in.kind == Z80_KIND_JR) {
                add_leader(queued, leaders, &nlead, origin, length, (uint16_t)(next + in.rel));
                if (in.cc != 8) add_leader(queued, leaders, &nlead, origin, length, next);
                break;
            }
            if (in.kind == Z80_KIND_JP) {
                add_leader(queued, leaders, &nlead, origin, length, in.imm16);
                if (in.cc != 8) add_leader(queued, leaders, &nlead, origin, length, next);
                break;
            }
            if (in.kind == Z80_KIND_HALT || in.kind == Z80_KIND_RET) break;
            if (in.kind == Z80_KIND_UNKNOWN) {
                add_leader(queued, leaders, &nlead, origin, length, next);
                break;
            }
            pc = next;
        }
    }

    fprintf(out, "/* Generated by ArcadePort z80_emit_c. Do not edit. */\n");
    fprintf(out, "#include \"arcadeport/z80.h\"\n");
    fprintf(out, "#include \"arcadeport/z80_ops.h\"\n\n");
    fprintf(out, "static uint8_t *z80_emit_reg(z80_t *cpu, unsigned r) {\n");
    fprintf(out, "    switch (r & 7) {\n");
    fprintf(out, "    case 0: return &cpu->b;\n");
    fprintf(out, "    case 1: return &cpu->c;\n");
    fprintf(out, "    case 2: return &cpu->d;\n");
    fprintf(out, "    case 3: return &cpu->e;\n");
    fprintf(out, "    case 4: return &cpu->h;\n");
    fprintf(out, "    case 5: return &cpu->l;\n");
    fprintf(out, "    default: return &cpu->a;\n");
    fprintf(out, "    }\n}\n\n");
    fprintf(out, "static void z80_emit_ld_n(z80_t *cpu, unsigned r, uint8_t n) {\n");
    fprintf(out, "    *z80_emit_reg(cpu, r) = n;\n    cpu->q = 0;\n}\n\n");
    fprintf(out, "static void z80_emit_ld_r(z80_t *cpu, unsigned dst, unsigned src) {\n");
    fprintf(out, "    *z80_emit_reg(cpu, dst) = *z80_emit_reg(cpu, src);\n    cpu->q = 0;\n}\n\n");
    fprintf(out, "static void z80_emit_inc(z80_t *cpu, unsigned r) {\n");
    fprintf(out, "    uint8_t *p = z80_emit_reg(cpu, r);\n");
    fprintf(out, "    *p = z80_inc8(cpu, *p);\n}\n\n");
    fprintf(out, "static void z80_emit_dec(z80_t *cpu, unsigned r) {\n");
    fprintf(out, "    uint8_t *p = z80_emit_reg(cpu, r);\n");
    fprintf(out, "    *p = z80_dec8(cpu, *p);\n}\n\n");
    fprintf(out, "static void z80_emit_alu_r(z80_t *cpu, unsigned op, unsigned r) {\n");
    fprintf(out, "    z80_alu(cpu, (int)op, *z80_emit_reg(cpu, r));\n}\n\n");
    fprintf(out, "static void z80_emit_ret(z80_t *cpu) {\n");
    fprintf(out, "    uint8_t lo = z80_read(cpu, cpu->sp);\n");
    fprintf(out, "    uint8_t hi = z80_read(cpu, (uint16_t)(cpu->sp + 1));\n");
    fprintf(out, "    cpu->sp = (uint16_t)(cpu->sp + 2);\n");
    fprintf(out, "    cpu->pc = (uint16_t)(lo | (hi << 8));\n");
    fprintf(out, "    cpu->wz = cpu->pc;\n");
    fprintf(out, "    cpu->q = 0;\n}\n\n");

    for (i = 0; i < nlead; i++) {
        uint16_t pc = leaders[i];
        fprintf(out, "static void ap_bb_%04x(z80_t *cpu) {\n", pc);
        while (in_image(origin, length, pc)) {
            z80_insn in;
            size_t off = (size_t)(pc - origin);
            if (!z80_decode(image + off, length - off, &in) || in.len == 0) break;
            fprintf(out, "    /* %04x: %s */\n", pc, in.text);
            emit_lowered(out, &in, pc);
            if (in.kind == Z80_KIND_JR || in.kind == Z80_KIND_JP || in.kind == Z80_KIND_HALT ||
                in.kind == Z80_KIND_RET || in.kind == Z80_KIND_UNKNOWN) break;
            pc = (uint16_t)(pc + in.len);
            if (in_image(origin, length, pc) && queued[pc - origin] && pc != leaders[i]) break;
        }
        fprintf(out, "}\n\n");
    }

    fprintf(out, "void ap_recomp_keep(void) {\n");
    fprintf(out, "    (void)z80_emit_ld_n; (void)z80_emit_ld_r; (void)z80_emit_inc;\n");
    fprintf(out, "    (void)z80_emit_dec; (void)z80_emit_alu_r; (void)z80_emit_ret;\n");
    fprintf(out, "}\n\n");
    fprintf(out, "void ap_recomp_run(z80_t *cpu, unsigned step_limit) {\n");
    fprintf(out, "    unsigned n;\n");
    fprintf(out, "    for (n = 0; n < step_limit && !cpu->halted; n++) {\n");
    fprintf(out, "        switch (cpu->pc) {\n");
    for (i = 0; i < nlead; i++) {
        fprintf(out, "        case 0x%04x: ap_bb_%04x(cpu); break;\n", leaders[i], leaders[i]);
    }
    fprintf(out, "        default: z80_step(cpu); break;\n");
    fprintf(out, "        }\n");
    fprintf(out, "    }\n}\n");
    free(queued);
    free(leaders);
    return 0;
}

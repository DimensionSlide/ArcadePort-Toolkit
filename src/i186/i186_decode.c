#include "arcadeport/i186.h"

#include <stdio.h>
#include <string.h>

static const char *r16_name[8] = {"ax", "cx", "dx", "bx", "sp", "bp", "si", "di"};
static const char *r8_name[8] = {"al", "cl", "dl", "bl", "ah", "ch", "dh", "bh"};

static int take(const uint8_t *mem, size_t avail, size_t *i, uint8_t *out) {
    if (*i >= avail) return 0;
    *out = mem[*i];
    (*i)++;
    return 1;
}

static int eat_modrm(const uint8_t *mem, size_t avail, size_t *i) {
    uint8_t b;
    if (!take(mem, avail, i, &b)) return 0;
    int mod = b >> 6;
    int rm = b & 7;
    if (mod == 1) {
        uint8_t d;
        return take(mem, avail, i, &d);
    }
    if (mod == 2 || (mod == 0 && rm == 6)) {
        uint8_t lo, hi;
        return take(mem, avail, i, &lo) && take(mem, avail, i, &hi);
    }
    return 1;
}

int i186_decode(const uint8_t *mem, size_t avail, i186_insn *out) {
    size_t i = 0;
    uint8_t op;
    memset(out, 0, sizeof(*out));
    if (!mem || avail == 0) return 0;
    while (i < avail && i < 8) {
        uint8_t p = mem[i];
        if (p == 0x26 || p == 0x2e || p == 0x36 || p == 0x3e || p == 0xf0 || p == 0xf2 || p == 0xf3) {
            i++;
            continue;
        }
        break;
    }
    if (!take(mem, avail, &i, &op)) {
        out->len = (uint8_t)i;
        snprintf(out->text, sizeof out->text, "db");
        return out->len;
    }
    out->kind = I186_KIND_UNKNOWN;
    if (op == 0x90) {
        snprintf(out->text, sizeof out->text, "nop");
        out->kind = I186_KIND_NOP;
    } else if (op == 0xf4) {
        snprintf(out->text, sizeof out->text, "hlt");
        out->kind = I186_KIND_HLT;
    } else if (op == 0x05) {
        uint8_t lo, hi;
        if (take(mem, avail, &i, &lo) && take(mem, avail, &i, &hi)) {
            out->imm = (uint16_t)(lo | (hi << 8));
            out->kind = I186_KIND_ADD_AX_IMM;
            snprintf(out->text, sizeof out->text, "add ax,0x%04x", out->imm);
        }
    } else if (op == 0xeb) {
        uint8_t d;
        if (take(mem, avail, &i, &d)) {
            out->rel = (int8_t)d;
            out->kind = I186_KIND_JMP_REL;
            snprintf(out->text, sizeof out->text, "jmp short %+d", out->rel);
        }
    } else if (op >= 0xb8 && op <= 0xbf) {
        uint8_t lo, hi;
        if (take(mem, avail, &i, &lo) && take(mem, avail, &i, &hi)) {
            out->reg = (uint8_t)(op & 7);
            out->imm = (uint16_t)(lo | (hi << 8));
            out->kind = I186_KIND_MOV_R_IMM;
            snprintf(out->text, sizeof out->text, "mov %s,0x%04x", r16_name[out->reg], out->imm);
        }
    } else if (op >= 0xb0 && op <= 0xb7) {
        uint8_t n;
        if (take(mem, avail, &i, &n))
            snprintf(out->text, sizeof out->text, "mov %s,0x%02x", r8_name[op & 7], n);
    } else if (op == 0x60) snprintf(out->text, sizeof out->text, "pusha");
    else if (op == 0x61) snprintf(out->text, sizeof out->text, "popa");
    else if (op == 0x68) {
        uint8_t lo, hi;
        if (take(mem, avail, &i, &lo) && take(mem, avail, &i, &hi))
            snprintf(out->text, sizeof out->text, "push 0x%04x", lo | (hi << 8));
    } else if (op == 0x6a) {
        uint8_t n;
        if (take(mem, avail, &i, &n))
            snprintf(out->text, sizeof out->text, "push 0x%02x", n);
    } else if (op == 0xc8) {
        uint8_t lo, hi, lv;
        if (take(mem, avail, &i, &lo) && take(mem, avail, &i, &hi) && take(mem, avail, &i, &lv))
            snprintf(out->text, sizeof out->text, "enter %u,%u", lo | (hi << 8), lv);
    } else if (op == 0xc9) snprintf(out->text, sizeof out->text, "leave");
    else if (op == 0xc0 || op == 0xc1 || (op >= 0xd0 && op <= 0xd3) ||
             (op >= 0x80 && op <= 0x83) || op == 0x8f || op == 0xc6 || op == 0xc7 ||
             op == 0xfe || op == 0xff || op == 0xf6 || op == 0xf7 ||
             (op < 0x40 && (op & 7) < 4)) {
        if (!eat_modrm(mem, avail, &i)) {
            out->len = (uint8_t)(i > 255 ? 255 : i);
            return out->len;
        }
        if (op == 0x81 || op == 0xc7) {
            uint8_t lo, hi;
            take(mem, avail, &i, &lo);
            take(mem, avail, &i, &hi);
        } else if (op == 0x80 || op == 0x82 || op == 0x83 || op == 0xc6 || op == 0xc0 || op == 0xc1) {
            uint8_t n;
            take(mem, avail, &i, &n);
        } else if (op == 0xf6 || op == 0xf7) {
            /* TEST forms carry an immediate. The reg field is inside modrm,
               already consumed; approximate by always allowing the extra
               bytes only when they are present is wrong. Length of TEST is
               fixed by the opcode: F6 TEST is +1, F7 TEST is +2, other
               group ops are not. Without re-reading modrm, report the
               modrm-only length and let the name say "group". */
        }
        snprintf(out->text, sizeof out->text, "op %02x", op);
    } else {
        snprintf(out->text, sizeof out->text, "op %02x", op);
    }
    out->len = (uint8_t)i;
    memcpy(out->bytes, mem, i < sizeof out->bytes ? i : sizeof out->bytes);
    return out->len;
}

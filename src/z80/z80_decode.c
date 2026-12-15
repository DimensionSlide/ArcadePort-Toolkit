#include "arcadeport/z80.h"

#include <stdio.h>
#include <string.h>

static const char *r8_name[8] = {"b", "c", "d", "e", "h", "l", "(hl)", "a"};
static const char *rp_name[4] = {"bc", "de", "hl", "sp"};
static const char *rp2_name[4] = {"bc", "de", "hl", "af"};
static const char *cc_name[8] = {"nz", "z", "nc", "c", "po", "pe", "p", "m"};
static const char *alu_name[8] = {"add", "adc", "sub", "sbc", "and", "xor", "or", "cp"};
static const char *rot_name[8] = {"rlc", "rrc", "rl", "rr", "sla", "sra", "sll", "srl"};

static int take(const uint8_t *mem, size_t avail, size_t *i, uint8_t *out) {
    if (*i >= avail) return 0;
    *out = mem[*i];
    (*i)++;
    return 1;
}

static int has_hl_mem(uint8_t op) {
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    if (op == 0x76) return 0;
    if (x == 0 && (z == 4 || z == 5 || z == 6) && y == 6) return 1;
    if (x == 1 && (y == 6 || z == 6)) return 1;
    if (x == 2 && z == 6) return 1;
    return 0;
}

static const char *r8ix(int idx, int r) {
    if (idx && r == 4) return idx == 1 ? "ixh" : "iyh";
    if (idx && r == 5) return idx == 1 ? "ixl" : "iyl";
    return r8_name[r & 7];
}

static const char *hl_name(int idx) {
    if (idx == 1) return "ix";
    if (idx == 2) return "iy";
    return "hl";
}

static void set_unknown(z80_insn *out, size_t n) {
    out->len = (uint8_t)n;
    out->kind = Z80_KIND_UNKNOWN;
    snprintf(out->text, sizeof out->text, "db");
}

int z80_decode(const uint8_t *mem, size_t avail, z80_insn *out) {
    size_t i = 0;
    int idx = 0;
    uint8_t b;
    memset(out, 0, sizeof(*out));
    if (!mem || avail == 0) return 0;
    while (i < avail && i < 6 && (mem[i] == 0xdd || mem[i] == 0xfd)) {
        idx = mem[i] == 0xdd ? 1 : 2;
        i++;
        if (i >= avail || !(mem[i] == 0xdd || mem[i] == 0xfd)) break;
    }
    size_t op_at = i;
    if (!take(mem, avail, &i, &b)) {
        set_unknown(out, i ? i : 1);
        memcpy(out->bytes, mem, out->len < 8 ? out->len : 8);
        return out->len;
    }
    uint8_t op = b;
    if (op == 0xcb) {
        uint8_t disp = 0, cb = 0;
        if (idx) {
            if (!take(mem, avail, &i, &disp) || !take(mem, avail, &i, &cb)) {
                set_unknown(out, i);
                memcpy(out->bytes, mem, i < 8 ? i : 8);
                return out->len;
            }
        } else if (!take(mem, avail, &i, &cb)) {
            set_unknown(out, i);
            memcpy(out->bytes, mem, i < 8 ? i : 8);
            return out->len;
        }
        int x = cb >> 6;
        int y = (cb >> 3) & 7;
        int z = cb & 7;
        const char *reg = r8_name[z];
        if (idx) {
            snprintf(out->text, sizeof out->text, "%s (%s%+d)%s",
                     x == 0 ? rot_name[y] : x == 1 ? "bit" : x == 2 ? "res" : "set",
                     hl_name(idx), (int8_t)disp,
                     (z != 6 && x != 1) ? "" : "");
            if (x == 0) {
                snprintf(out->text, sizeof out->text, "%s (%s%+d)", rot_name[y], hl_name(idx), (int8_t)disp);
            } else if (x == 1) {
                snprintf(out->text, sizeof out->text, "bit %d,(%s%+d)", y, hl_name(idx), (int8_t)disp);
            } else if (z == 6) {
                snprintf(out->text, sizeof out->text, "%s %d,(%s%+d)", x == 2 ? "res" : "set", y, hl_name(idx), (int8_t)disp);
            } else {
                snprintf(out->text, sizeof out->text, "%s %d,(%s%+d),%s", x == 2 ? "res" : "set", y, hl_name(idx), (int8_t)disp, reg);
                if (x == 0) {
                    /* unreachable */
                }
            }
            if (x == 0 && z != 6) {
                snprintf(out->text, sizeof out->text, "%s (%s%+d),%s", rot_name[y], hl_name(idx), (int8_t)disp, r8_name[z]);
            }
            out->undocumented = (x == 0 && y == 6) || (z != 6);
        } else if (x == 0) {
            snprintf(out->text, sizeof out->text, "%s %s", rot_name[y], reg);
            out->undocumented = y == 6;
        } else if (x == 1) {
            snprintf(out->text, sizeof out->text, "bit %d,%s", y, reg);
        } else {
            snprintf(out->text, sizeof out->text, "%s %d,%s", x == 2 ? "res" : "set", y, reg);
        }
        out->len = (uint8_t)i;
        memcpy(out->bytes, mem, i < 8 ? i : 8);
        return out->len;
    }
    if (op == 0xed) {
        uint8_t ed;
        if (!take(mem, avail, &i, &ed)) {
            set_unknown(out, i);
            memcpy(out->bytes, mem, i < 8 ? i : 8);
            return out->len;
        }
        int y = (ed >> 3) & 7;
        int z = ed & 7;
        int p = y >> 1;
        int q = y & 1;
        out->undocumented = 1;
        if (ed >= 0x40 && ed <= 0x7f && z == 0) {
            snprintf(out->text, sizeof out->text, y == 6 ? "in (c)" : "in %s,(c)", r8_name[y]);
            out->undocumented = y == 6;
        } else if (ed >= 0x40 && ed <= 0x7f && z == 1) {
            snprintf(out->text, sizeof out->text, y == 6 ? "out (c),0" : "out (c),%s", r8_name[y]);
            out->undocumented = y == 6;
        } else if (ed >= 0x40 && ed <= 0x7f && z == 2) {
            snprintf(out->text, sizeof out->text, "%s hl,%s", q ? "adc" : "sbc", rp_name[p]);
            out->undocumented = 0;
        } else if (ed >= 0x40 && ed <= 0x7f && z == 3) {
            uint8_t lo, hi;
            if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) {
                set_unknown(out, i);
                memcpy(out->bytes, mem, i < 8 ? i : 8);
                return out->len;
            }
            unsigned nn = lo | (hi << 8);
            if (q) snprintf(out->text, sizeof out->text, "ld %s,($%04x)", rp_name[p], nn);
            else snprintf(out->text, sizeof out->text, "ld ($%04x),%s", nn, rp_name[p]);
            out->undocumented = (p == 2);
        } else if (ed >= 0x40 && ed <= 0x7f && z == 4) {
            snprintf(out->text, sizeof out->text, "neg");
            out->undocumented = ed != 0x44;
        } else if (ed >= 0x40 && ed <= 0x7f && z == 5) {
            snprintf(out->text, sizeof out->text, ed == 0x4d ? "reti" : "retn");
            out->undocumented = ed != 0x45 && ed != 0x4d;
        } else if (ed >= 0x40 && ed <= 0x7f && z == 6) {
            static const int imtab[8] = {0, 0, 1, 2, 0, 0, 1, 2};
            snprintf(out->text, sizeof out->text, "im %d", imtab[y]);
            out->undocumented = !(ed == 0x46 || ed == 0x56 || ed == 0x5e);
        } else if (ed == 0x47) { snprintf(out->text, sizeof out->text, "ld i,a"); out->undocumented = 0; }
        else if (ed == 0x4f) { snprintf(out->text, sizeof out->text, "ld r,a"); out->undocumented = 0; }
        else if (ed == 0x57) { snprintf(out->text, sizeof out->text, "ld a,i"); out->undocumented = 0; }
        else if (ed == 0x5f) { snprintf(out->text, sizeof out->text, "ld a,r"); out->undocumented = 0; }
        else if (ed == 0x67) { snprintf(out->text, sizeof out->text, "rrd"); out->undocumented = 0; }
        else if (ed == 0x6f) { snprintf(out->text, sizeof out->text, "rld"); out->undocumented = 0; }
        else if (ed == 0xa0) { snprintf(out->text, sizeof out->text, "ldi"); out->undocumented = 0; }
        else if (ed == 0xa1) { snprintf(out->text, sizeof out->text, "cpi"); out->undocumented = 0; }
        else if (ed == 0xa2) { snprintf(out->text, sizeof out->text, "ini"); out->undocumented = 0; }
        else if (ed == 0xa3) { snprintf(out->text, sizeof out->text, "outi"); out->undocumented = 0; }
        else if (ed == 0xa8) { snprintf(out->text, sizeof out->text, "ldd"); out->undocumented = 0; }
        else if (ed == 0xa9) { snprintf(out->text, sizeof out->text, "cpd"); out->undocumented = 0; }
        else if (ed == 0xaa) { snprintf(out->text, sizeof out->text, "ind"); out->undocumented = 0; }
        else if (ed == 0xab) { snprintf(out->text, sizeof out->text, "outd"); out->undocumented = 0; }
        else if (ed == 0xb0) { snprintf(out->text, sizeof out->text, "ldir"); out->undocumented = 0; }
        else if (ed == 0xb1) { snprintf(out->text, sizeof out->text, "cpir"); out->undocumented = 0; }
        else if (ed == 0xb2) { snprintf(out->text, sizeof out->text, "inir"); out->undocumented = 0; }
        else if (ed == 0xb3) { snprintf(out->text, sizeof out->text, "otir"); out->undocumented = 0; }
        else if (ed == 0xb8) { snprintf(out->text, sizeof out->text, "lddr"); out->undocumented = 0; }
        else if (ed == 0xb9) { snprintf(out->text, sizeof out->text, "cpdr"); out->undocumented = 0; }
        else if (ed == 0xba) { snprintf(out->text, sizeof out->text, "indr"); out->undocumented = 0; }
        else if (ed == 0xbb) { snprintf(out->text, sizeof out->text, "otdr"); out->undocumented = 0; }
        else snprintf(out->text, sizeof out->text, "nop ; ed $%02x", ed);
        (void)op_at;
        out->len = (uint8_t)i;
        memcpy(out->bytes, mem, i < 8 ? i : 8);
        return out->len;
    }

    int8_t disp = 0;
    int has_disp = 0;
    if (idx && has_hl_mem(op)) {
        uint8_t d;
        if (!take(mem, avail, &i, &d)) {
            set_unknown(out, i);
            memcpy(out->bytes, mem, i < 8 ? i : 8);
            return out->len;
        }
        disp = (int8_t)d;
        has_disp = 1;
    }
    int x = op >> 6;
    int y = (op >> 3) & 7;
    int z = op & 7;
    int p = y >> 1;
    int q = y & 1;
    int reg_idx = (idx && !has_hl_mem(op)) ? idx : 0;
    const char *hl = hl_name(reg_idx);
    out->kind = Z80_KIND_UNKNOWN;
    if (!idx && op == 0x00) { snprintf(out->text, sizeof out->text, "nop"); out->kind = Z80_KIND_NOP; }
    else if (op == 0x76) { snprintf(out->text, sizeof out->text, "halt"); out->kind = Z80_KIND_HALT; }
    else if (op == 0xeb) snprintf(out->text, sizeof out->text, "ex de,hl");
    else if (x == 0 && z == 0 && y == 1) snprintf(out->text, sizeof out->text, "ex af,af'");
    else if (x == 0 && z == 0 && y >= 2) {
        uint8_t d;
        if (!take(mem, avail, &i, &d)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        out->rel = (int8_t)d;
        if (y == 2) snprintf(out->text, sizeof out->text, "djnz $%+d", out->rel);
        else if (y == 3) { snprintf(out->text, sizeof out->text, "jr $%+d", out->rel); if (!idx) { out->kind = Z80_KIND_JR; out->cc = 8; } }
        else { snprintf(out->text, sizeof out->text, "jr %s,$%+d", cc_name[y - 4], out->rel); if (!idx) { out->kind = Z80_KIND_JR; out->cc = (uint8_t)(y - 4); } }
    } else if (x == 0 && z == 1 && q == 0) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        const char *name = (p == 2) ? hl : rp_name[p];
        snprintf(out->text, sizeof out->text, "ld %s,$%04x", name, lo | (hi << 8));
    } else if (x == 0 && z == 1) {
        const char *src = (p == 2) ? hl : rp_name[p];
        snprintf(out->text, sizeof out->text, "add %s,%s", hl, src);
    } else if (x == 0 && z == 2 && p < 2 && q == 0) snprintf(out->text, sizeof out->text, "ld (%s),a", p ? "de" : "bc");
    else if (x == 0 && z == 2 && p < 2) snprintf(out->text, sizeof out->text, "ld a,(%s)", p ? "de" : "bc");
    else if (x == 0 && z == 2 && p == 2) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        unsigned nn = lo | (hi << 8);
        if (q) snprintf(out->text, sizeof out->text, "ld %s,($%04x)", hl, nn);
        else snprintf(out->text, sizeof out->text, "ld ($%04x),%s", nn, hl);
    } else if (x == 0 && z == 2) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        unsigned nn = lo | (hi << 8);
        if (q) snprintf(out->text, sizeof out->text, "ld a,($%04x)", nn);
        else snprintf(out->text, sizeof out->text, "ld ($%04x),a", nn);
    } else if (x == 0 && z == 3) {
        const char *name = (p == 2) ? hl : rp_name[p];
        snprintf(out->text, sizeof out->text, "%s %s", q ? "dec" : "inc", name);
    } else if (x == 0 && (z == 4 || z == 5 || z == 6)) {
        const char *rn = (y == 6 && has_disp) ? NULL : r8ix(reg_idx, y);
        if (z == 6) {
            uint8_t n;
            if (!take(mem, avail, &i, &n)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
            if (y == 6 && has_disp) snprintf(out->text, sizeof out->text, "ld (%s%+d),$%02x", hl_name(idx), disp, n);
            else if (y == 6) snprintf(out->text, sizeof out->text, "ld (hl),$%02x", n);
            else { snprintf(out->text, sizeof out->text, "ld %s,$%02x", rn, n); if (!idx) { out->kind = Z80_KIND_LD_R_N; out->reg = (uint8_t)y; out->imm = n; } }
        } else if (y == 6 && has_disp) {
            snprintf(out->text, sizeof out->text, "%s (%s%+d)", z == 4 ? "inc" : "dec", hl_name(idx), disp);
        } else if (y == 6) {
            snprintf(out->text, sizeof out->text, "%s (hl)", z == 4 ? "inc" : "dec");
        } else {
            snprintf(out->text, sizeof out->text, "%s %s", z == 4 ? "inc" : "dec", rn);
            if (!idx) { out->kind = z == 4 ? Z80_KIND_INC_R : Z80_KIND_DEC_R; out->reg = (uint8_t)y; }
        }
    } else if (x == 0 && z == 7) {
        static const char *nm[8] = {"rlca", "rrca", "rla", "rra", "daa", "cpl", "scf", "ccf"};
        snprintf(out->text, sizeof out->text, "%s", nm[y]);
    } else if (x == 1) {
        if (has_disp && (y == 6 || z == 6)) {
            if (y == 6) snprintf(out->text, sizeof out->text, "ld (%s%+d),%s", hl_name(idx), disp, r8_name[z]);
            else snprintf(out->text, sizeof out->text, "ld %s,(%s%+d)", r8_name[y], hl_name(idx), disp);
        } else if (y == 6) snprintf(out->text, sizeof out->text, "ld (hl),%s", r8_name[z]);
        else if (z == 6) snprintf(out->text, sizeof out->text, "ld %s,(hl)", r8_name[y]);
        else {
            snprintf(out->text, sizeof out->text, "ld %s,%s", r8ix(reg_idx, y), r8ix(reg_idx, z));
            if (!idx) { out->kind = Z80_KIND_LD_R_R; out->reg = (uint8_t)y; out->reg2 = (uint8_t)z; }
        }
    } else if (x == 2) {
        if (z == 6 && has_disp) snprintf(out->text, sizeof out->text, "%s a,(%s%+d)", alu_name[y], hl_name(idx), disp);
        else if (z == 6) snprintf(out->text, sizeof out->text, "%s a,(hl)", alu_name[y]);
        else {
            snprintf(out->text, sizeof out->text, "%s a,%s", alu_name[y], r8ix(reg_idx, z));
            if (!idx) { out->kind = Z80_KIND_ALU_R; out->alu = (uint8_t)y; out->reg = (uint8_t)z; }
        }
    } else if (x == 3 && z == 0) snprintf(out->text, sizeof out->text, "ret %s", cc_name[y]);
    else if (x == 3 && z == 1 && q == 0) snprintf(out->text, sizeof out->text, "pop %s", (p == 2) ? hl : rp2_name[p]);
    else if (x == 3 && z == 1 && p == 0) { snprintf(out->text, sizeof out->text, "ret"); if (!idx) { out->kind = Z80_KIND_RET; out->cc = 8; } }
    else if (x == 3 && z == 1 && p == 1) snprintf(out->text, sizeof out->text, "exx");
    else if (x == 3 && z == 1 && p == 2) snprintf(out->text, sizeof out->text, "jp (%s)", hl);
    else if (x == 3 && z == 1) snprintf(out->text, sizeof out->text, "ld sp,%s", hl);
    else if (x == 3 && z == 2) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "jp %s,$%04x", cc_name[y], lo | (hi << 8));
        if (!idx) { out->kind = Z80_KIND_JP; out->cc = (uint8_t)y; out->imm16 = (uint16_t)(lo | (hi << 8)); }
    } else if (x == 3 && z == 3 && y == 0) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "jp $%04x", lo | (hi << 8));
        if (!idx) { out->kind = Z80_KIND_JP; out->cc = 8; out->imm16 = (uint16_t)(lo | (hi << 8)); }
    } else if (x == 3 && z == 3 && y == 2) {
        uint8_t n; if (!take(mem, avail, &i, &n)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "out ($%02x),a", n);
    } else if (x == 3 && z == 3 && y == 3) {
        uint8_t n; if (!take(mem, avail, &i, &n)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "in a,($%02x)", n);
    } else if (x == 3 && z == 3 && y == 4) snprintf(out->text, sizeof out->text, "ex (sp),%s", hl);
    else if (x == 3 && z == 3 && y == 6) snprintf(out->text, sizeof out->text, "di");
    else if (x == 3 && z == 3 && y == 7) snprintf(out->text, sizeof out->text, "ei");
    else if (x == 3 && z == 4) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "call %s,$%04x", cc_name[y], lo | (hi << 8));
    } else if (x == 3 && z == 5 && q == 0) snprintf(out->text, sizeof out->text, "push %s", (p == 2) ? hl : rp2_name[p]);
    else if (x == 3 && z == 5 && p == 0) {
        uint8_t lo, hi;
        if (!take(mem, avail, &i, &lo) || !take(mem, avail, &i, &hi)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        snprintf(out->text, sizeof out->text, "call $%04x", lo | (hi << 8));
    } else if (x == 3 && z == 6) {
        uint8_t n;
        if (!take(mem, avail, &i, &n)) { set_unknown(out, i); memcpy(out->bytes, mem, i < 8 ? i : 8); return out->len; }
        if (y == 2 || y >= 4) snprintf(out->text, sizeof out->text, "%s $%02x", alu_name[y], n);
        else snprintf(out->text, sizeof out->text, "%s a,$%02x", alu_name[y], n);
        if (!idx) { out->kind = Z80_KIND_ALU_N; out->alu = (uint8_t)y; out->imm = n; }
    } else if (x == 3 && z == 7) snprintf(out->text, sizeof out->text, "rst $%02x", y * 8);
    else snprintf(out->text, sizeof out->text, "db $%02x", op);

    if (idx && out->undocumented == 0 && (strchr(out->text, 'x') || strchr(out->text, 'y'))) {
        /* indexed forms of H/L are the undocumented half-register ops when not memory */
    }
    if (idx && !has_disp && reg_idx && (strstr(out->text, "ixh") || strstr(out->text, "ixl") || strstr(out->text, "iyh") || strstr(out->text, "iyl")))
        out->undocumented = 1;
    out->len = (uint8_t)i;
    memcpy(out->bytes, mem, i < 8 ? i : 8);
    (void)op_at;
    return out->len;
}

/* Original MCS-48 interpreter, see include/arcadeport/i8048.h. */
#include "arcadeport/i8048.h"

#include <string.h>

static uint8_t fetch(i8048_t *c) { uint8_t v = c->rom[c->pc & 0xfff]; c->pc = (uint16_t)((c->pc & 0xf000) | ((c->pc + 1) & 0xfff)); return v; }
static uint8_t *reg(i8048_t *c, int n) { return &c->ram[(c->bs ? 24 : 0) + (n & 7)]; }
static uint8_t *ind(i8048_t *c, int n) { return &c->ram[*reg(c, n & 1) & 63]; }
static uint8_t psw(const i8048_t *c) { return (uint8_t)((c->cy << 7) | (c->ac << 6) | (c->f0 << 5) | (c->bs << 4) | 8 | c->sp); }
static void set_psw(i8048_t *c, uint8_t v) { c->cy = v >> 7; c->ac = (v >> 6) & 1; c->f0 = (v >> 5) & 1; c->bs = (v >> 4) & 1; c->sp = v & 7; }
static void push(i8048_t *c) {
    uint8_t *s = &c->ram[8 + 2 * c->sp];
    s[0] = (uint8_t)c->pc;
    s[1] = (uint8_t)((c->pc >> 8) & 0x0f) | (uint8_t)(psw(c) & 0xf0);
    c->sp = (c->sp + 1) & 7;
}
static void pop_pc(i8048_t *c, int restore_psw) {
    uint8_t *s;
    c->sp = (c->sp - 1) & 7;
    s = &c->ram[8 + 2 * c->sp];
    c->pc = (uint16_t)(((s[1] & 0x0f) << 8) | s[0]);
    if (restore_psw) { uint8_t sp = c->sp; set_psw(c, (uint8_t)((s[1] & 0xf0) | 8 | sp)); c->sp = sp; }
}
static void add(i8048_t *c, uint8_t v, int carry) {
    unsigned s = c->a + v + carry;
    c->ac = (uint8_t)(((c->a & 15) + (v & 15) + carry) > 15);
    c->cy = (uint8_t)(s > 255);
    c->a = (uint8_t)s;
}
static void jump_cond(i8048_t *c, int cond) { uint8_t t = fetch(c); if (cond) c->pc = (uint16_t)((c->pc & 0xff00) | t); }

void i8048_reset(i8048_t *c) {
    uint8_t keep_ram[64];
    const uint8_t *rom = c->rom; void *ctx = c->ctx;
    uint8_t (*xin)(void *, uint8_t) = c->xin; void (*xout)(void *, uint8_t, uint8_t) = c->xout;
    uint8_t (*p1i)(void *) = c->p1_in, (*p2i)(void *) = c->p2_in;
    void (*p1o)(void *, uint8_t) = c->p1_out, (*p2o)(void *, uint8_t) = c->p2_out;
    int (*t0)(void *) = c->t0, (*t1)(void *) = c->t1;
    memcpy(keep_ram, c->ram, 64);
    memset(c, 0, sizeof *c);
    c->rom = rom; c->ctx = ctx; c->xin = xin; c->xout = xout; c->p1_in = p1i; c->p2_in = p2i;
    c->p1_out = p1o; c->p2_out = p2o; c->t0 = t0; c->t1 = t1;
    c->p1 = c->p2 = 0xff;
}

static void timer_tick(i8048_t *c, int n) {
    if (c->timer_run && !c->counter_mode) {
        c->prescale = (uint8_t)(c->prescale + n);
        while (c->prescale >= 32) {
            c->prescale = (uint8_t)(c->prescale - 32);
            if (++c->timer == 0) c->timer_flag = 1;
        }
    }
}

int i8048_step(i8048_t *c) {
    uint8_t op = fetch(c), t;
    int cyc = 1;
    /* counter mode: count falling edges of T1 */
    if (c->timer_run && c->counter_mode && c->t1) {
        int v = c->t1(c->ctx);
        if (c->t1_prev && !v && ++c->timer == 0) c->timer_flag = 1;
        c->t1_prev = (uint8_t)v;
    }
    switch (op) {
    case 0x00: break;
    case 0x02: if (c->xout) c->xout(c->ctx, 0, c->a); cyc = 2; break;
    case 0x03: add(c, fetch(c), 0); cyc = 2; break;
    case 0x04: case 0x24: case 0x44: case 0x64: case 0x84: case 0xa4: case 0xc4: case 0xe4:
        t = fetch(c); c->pc = (uint16_t)((((op >> 5) & 7) << 8) | t | (c->mb << 11)); cyc = 2; break;
    case 0x05: c->en_i = 1; break;
    case 0x07: c->a--; break;
    case 0x08: c->a = c->xin ? c->xin(c->ctx, 0) : 0xff; cyc = 2; break;
    case 0x09: c->a = c->p1_in ? (uint8_t)(c->p1_in(c->ctx) & c->p1) : c->p1; cyc = 2; break;
    case 0x0a: c->a = c->p2_in ? (uint8_t)(c->p2_in(c->ctx) & c->p2) : c->p2; cyc = 2; break;
    case 0x0c: case 0x0d: case 0x0e: case 0x0f: c->a = 0x0f; cyc = 2; break;
    case 0x10: case 0x11: (*ind(c, op))++; break;
    case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xb2: case 0xd2: case 0xf2:
        jump_cond(c, (c->a >> ((op >> 5) & 7)) & 1); cyc = 2; break;
    case 0x13: add(c, fetch(c), c->cy); cyc = 2; break;
    case 0x14: case 0x34: case 0x54: case 0x74: case 0x94: case 0xb4: case 0xd4: case 0xf4:
        t = fetch(c); push(c); c->pc = (uint16_t)((((op >> 5) & 7) << 8) | t | (c->mb << 11)); cyc = 2; break;
    case 0x15: c->en_i = 0; break;
    case 0x16: jump_cond(c, c->timer_flag); c->timer_flag = 0; cyc = 2; break;
    case 0x17: c->a++; break;
    case 0x20: case 0x21: { uint8_t *p = ind(c, op); t = *p; *p = c->a; c->a = t; } break;
    case 0x23: c->a = fetch(c); cyc = 2; break;
    case 0x25: c->tcnti_en = 1; break;
    case 0x26: jump_cond(c, c->t0 ? !c->t0(c->ctx) : 1); cyc = 2; break;
    case 0x27: c->a = 0; break;
    case 0x30: case 0x31: { uint8_t *p = ind(c, op); t = *p; *p = (uint8_t)((*p & 0xf0) | (c->a & 0x0f)); c->a = (uint8_t)((c->a & 0xf0) | (t & 0x0f)); } break;
    case 0x35: c->tcnti_en = 0; break;
    case 0x36: jump_cond(c, c->t0 ? c->t0(c->ctx) : 0); cyc = 2; break;
    case 0x37: c->a = (uint8_t)~c->a; break;
    case 0x39: c->p1 = c->a; if (c->p1_out) c->p1_out(c->ctx, c->p1); cyc = 2; break;
    case 0x3a: c->p2 = c->a; if (c->p2_out) c->p2_out(c->ctx, c->p2); cyc = 2; break;
    case 0x3c: case 0x3d: case 0x3e: case 0x3f: cyc = 2; break;
    case 0x40: case 0x41: c->a |= *ind(c, op); break;
    case 0x42: c->a = c->timer; break;
    case 0x43: c->a |= fetch(c); cyc = 2; break;
    case 0x45: c->counter_mode = 1; c->timer_run = 1; c->t1_prev = c->t1 ? (uint8_t)c->t1(c->ctx) : 1; break;
    case 0x46: jump_cond(c, c->t1 ? !c->t1(c->ctx) : 1); cyc = 2; break;
    case 0x47: c->a = (uint8_t)((c->a << 4) | (c->a >> 4)); break;
    case 0x50: case 0x51: c->a &= *ind(c, op); break;
    case 0x53: c->a &= fetch(c); cyc = 2; break;
    case 0x55: c->counter_mode = 0; c->timer_run = 1; c->prescale = 0; break;
    case 0x56: jump_cond(c, c->t1 ? c->t1(c->ctx) : 0); cyc = 2; break;
    case 0x57: { unsigned a = c->a; if ((a & 15) > 9 || c->ac) a += 6; if (a > 0x9f || c->cy) { a += 0x60; c->cy = 1; } c->a = (uint8_t)a; } break;
    case 0x60: case 0x61: add(c, *ind(c, op), 0); break;
    case 0x62: c->timer = c->a; break;
    case 0x65: c->timer_run = 0; break;
    case 0x67: { uint8_t n = (uint8_t)((c->a >> 1) | (c->cy << 7)); c->cy = c->a & 1; c->a = n; } break;
    case 0x70: case 0x71: add(c, *ind(c, op), c->cy); break;
    case 0x75: break;
    case 0x76: jump_cond(c, c->f1); cyc = 2; break;
    case 0x77: c->a = (uint8_t)((c->a >> 1) | (c->a << 7)); break;
    case 0x80: case 0x81: c->a = c->xin ? c->xin(c->ctx, *reg(c, op & 1)) : 0xff; cyc = 2; break;
    case 0x83: pop_pc(c, 0); cyc = 2; break;
    case 0x85: c->f0 = 0; break;
    case 0x86: jump_cond(c, 0); cyc = 2; break; /* JNI: /INT is not wired to a pin test here */
    case 0x88: cyc = 2; break;
    case 0x89: c->p1 |= fetch(c); if (c->p1_out) c->p1_out(c->ctx, c->p1); cyc = 2; break;
    case 0x8a: c->p2 |= fetch(c); if (c->p2_out) c->p2_out(c->ctx, c->p2); cyc = 2; break;
    case 0x8c: case 0x8d: case 0x8e: case 0x8f: cyc = 2; break;
    case 0x90: case 0x91: if (c->xout) c->xout(c->ctx, *reg(c, op & 1), c->a); cyc = 2; break;
    case 0x93: pop_pc(c, 1); c->in_irq = 0; cyc = 2; break;
    case 0x95: c->f0 ^= 1; break;
    case 0x96: jump_cond(c, c->a != 0); cyc = 2; break;
    case 0x97: c->cy = 0; break;
    case 0x98: cyc = 2; break;
    case 0x99: c->p1 &= fetch(c); if (c->p1_out) c->p1_out(c->ctx, c->p1); cyc = 2; break;
    case 0x9a: c->p2 &= fetch(c); if (c->p2_out) c->p2_out(c->ctx, c->p2); cyc = 2; break;
    case 0x9c: case 0x9d: case 0x9e: case 0x9f: cyc = 2; break;
    case 0xa0: case 0xa1: *ind(c, op) = c->a; break;
    case 0xa3: c->a = c->rom[(c->pc & 0xf00) | c->a]; cyc = 2; break;
    case 0xa5: c->f1 = 0; break;
    case 0xa7: c->cy ^= 1; break;
    case 0xb0: case 0xb1: *ind(c, op) = fetch(c); cyc = 2; break;
    case 0xb3: c->pc = (uint16_t)((c->pc & 0xf00) | c->rom[(c->pc & 0xf00) | c->a]); cyc = 2; break;
    case 0xb5: c->f1 ^= 1; break;
    case 0xb6: jump_cond(c, c->f0); cyc = 2; break;
    case 0xc5: c->bs = 0; break;
    case 0xc6: jump_cond(c, c->a == 0); cyc = 2; break;
    case 0xc7: c->a = psw(c); break;
    case 0xd0: case 0xd1: c->a ^= *ind(c, op); break;
    case 0xd3: c->a ^= fetch(c); cyc = 2; break;
    case 0xd5: c->bs = 1; break;
    case 0xd7: set_psw(c, c->a); break;
    case 0xe3: c->a = c->rom[0x300 | c->a]; cyc = 2; break;
    case 0xe5: c->mb = 0; break;
    case 0xe6: jump_cond(c, !c->cy); cyc = 2; break;
    case 0xe7: c->a = (uint8_t)((c->a << 1) | (c->a >> 7)); break;
    case 0xf0: case 0xf1: c->a = *ind(c, op); break;
    case 0xf5: c->mb = 1; break;
    case 0xf6: jump_cond(c, c->cy); cyc = 2; break;
    case 0xf7: { uint8_t n = (uint8_t)((c->a << 1) | c->cy); c->cy = c->a >> 7; c->a = n; } break;
    default:
        if ((op & 0xf8) == 0x18) (*reg(c, op))++;
        else if ((op & 0xf8) == 0x28) { t = *reg(c, op); *reg(c, op) = c->a; c->a = t; }
        else if ((op & 0xf8) == 0x48) c->a |= *reg(c, op);
        else if ((op & 0xf8) == 0x58) c->a &= *reg(c, op);
        else if ((op & 0xf8) == 0x68) add(c, *reg(c, op), 0);
        else if ((op & 0xf8) == 0x78) add(c, *reg(c, op), c->cy);
        else if ((op & 0xf8) == 0xa8) *reg(c, op) = c->a;
        else if ((op & 0xf8) == 0xb8) { *reg(c, op) = fetch(c); cyc = 2; }
        else if ((op & 0xf8) == 0xc8) (*reg(c, op))--;
        else if ((op & 0xf8) == 0xd8) c->a ^= *reg(c, op);
        else if ((op & 0xf8) == 0xe8) { uint8_t *r = reg(c, op); t = fetch(c); if (--*r) c->pc = (uint16_t)((c->pc & 0xff00) | t); cyc = 2; }
        else if ((op & 0xf8) == 0xf8) c->a = *reg(c, op);
        break;
    }
    timer_tick(c, cyc);
    /* interrupts are taken after the instruction */
    if (!c->in_irq) {
        if (c->en_i && c->irq_line) { push(c); c->pc = 3; c->in_irq = 1; timer_tick(c, 2); return cyc + 2; }
        if (c->tcnti_en && c->timer_flag) { push(c); c->pc = 7; c->in_irq = 1; c->timer_flag = 0; timer_tick(c, 2); return cyc + 2; }
    }
    return cyc;
}

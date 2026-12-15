#include "arcadeport/eeprom93.h"

#include <string.h>

enum { EE_IDLE = 0, EE_CMD, EE_READ, EE_WRITE };

void ee93_init(ee93_t *e) {
    memset(e, 0, sizeof *e);
    e->dout = 1;
}

void ee93_default_offroad(ee93_t *e) {
    /* Same transform the Leland driver documents for offroad:
       default 0xff, serial at offset 0, ENCRYPT_XOR, serial 0x12345678. */
    uint32_t serial = 0x12345678u;
    int l = (int)((serial >> 24) & 0xff);
    int h = (int)((serial >> 16) & 0xff);
    int ev = (int)((serial >> 8) & 0xff);
    int d = (int)(serial & 0xff);
    int i;
    ee93_init(e);
    for (i = 0; i < 64; i++) e->mem[i] = 0xffff;
    h = ((h ^ 0x2a ^ l) ^ 0xff) + 5;
    d = ((d + 0x2a) ^ ev) ^ 0xff;
    l ^= ev;
    ev ^= 0x2a;
    h &= 0xff;
    d &= 0xff;
    l &= 0xff;
    ev &= 0xff;
    e->mem[0] = (uint16_t)(((h ^ 0xff) << 8) | (l ^ 0xff));
    e->mem[1] = (uint16_t)(((d ^ 0xff) << 8) | (ev ^ 0xff));
}

void ee93_load_be(ee93_t *e, const uint8_t *bytes, size_t n) {
    size_t i;
    ee93_init(e);
    for (i = 0; i + 1 < n && i / 2 < 64; i += 2)
        e->mem[i / 2] = (uint16_t)((bytes[i] << 8) | bytes[i + 1]);
}

void ee93_pins(ee93_t *e, int cs, int clk, int di) {
    int rise = cs && clk && !e->clk;
    if (!cs) {
        e->cs = 0;
        e->clk = 0;
        e->state = EE_IDLE;
        e->bits = 0;
        e->dout = 1;
        return;
    }
    e->cs = 1;
    e->di = di ? 1 : 0;
    e->clk = clk ? 1 : 0;
    if (!rise) return;
    if (e->state == EE_IDLE || e->state == EE_CMD) {
        e->state = EE_CMD;
        e->shift = (uint16_t)((e->shift << 1) | (uint16_t)e->di);
        e->bits++;
        if (e->bits == 9) {
            int op = (e->shift >> 6) & 3;
            int addr = e->shift & 0x3f;
            e->bits = 0;
            if ((e->shift & 0x100) == 0) {
                e->state = EE_IDLE;
                return;
            }
            if (op == 2) {
                e->state = EE_READ;
                e->addr = addr;
                /* The chip drives a 0 on the clock that latches the last
                   address bit; the next clock shifts out bit 15. */
                e->count = 0;
                e->dout = 0;
            } else if (op == 1 && e->ewen) {
                e->state = EE_WRITE;
                e->addr = addr;
                e->count = 0;
                e->shift = 0;
            } else if (op == 0) {
                if ((addr & 0x30) == 0x30) e->ewen = 1;
                else if ((addr & 0x30) == 0) e->ewen = 0;
                e->state = EE_IDLE;
            } else {
                e->state = EE_IDLE;
            }
        }
        return;
    }
    if (e->state == EE_READ) {
        e->dout = (e->mem[e->addr] >> (15 - e->count)) & 1;
        e->count++;
        if (e->count >= 16) {
            /* Sequential read: keep clocking and the next word follows. */
            e->count = 0;
            e->addr = (e->addr + 1) & 0x3f;
        }
        return;
    }
    if (e->state == EE_WRITE) {
        e->shift = (uint16_t)((e->shift << 1) | (uint16_t)e->di);
        e->count++;
        if (e->count == 16) {
            e->mem[e->addr] = e->shift;
            e->state = EE_IDLE;
            e->dout = 1;
        }
    }
}

int ee93_do(const ee93_t *e) { return e->dout ? 1 : 0; }

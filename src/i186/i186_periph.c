#include "arcadeport/i186_periph.h"

#include <string.h>

void i186_periph_reset(i186_periph *p) {
    memset(p, 0, sizeof(*p));
    p->reg[I186_RELOC] = 0x20ff;
}

uint16_t i186_periph_read(i186_periph *p, unsigned index) {
    if (index >= 128) return 0;
    return p->reg[index];
}

void i186_periph_write(i186_periph *p, unsigned index, uint16_t value) {
    if (index >= 128) return;
    if (index == I186_INT_EOI) return;
    if (index == I186_RELOC) value = (uint16_t)(value & 0xf0ff);
    p->reg[index] = value;
}

void i186_periph_tick(i186_periph *p, int which) {
    unsigned base;
    uint16_t count, max_a, ctrl;
    if (which < 0 || which > 2) return;
    base = (unsigned)(I186_T0_CNT + which * 4);
    ctrl = p->reg[base + 3];
    if ((ctrl & 0x8000) == 0) return;
    count = (uint16_t)(p->reg[base] + 1);
    max_a = p->reg[base + 1];
    if (max_a != 0 && count >= max_a) {
        count = 0;
        ctrl = (uint16_t)(ctrl | 0x0020);
        p->reg[I186_INT_STATUS] = (uint16_t)(p->reg[I186_INT_STATUS] | (uint16_t)(1u << which));
    }
    p->reg[base] = count;
    p->reg[base + 3] = ctrl;
}

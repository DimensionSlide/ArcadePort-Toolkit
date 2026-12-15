#ifndef ARCADEPORT_EEPROM93_H
#define ARCADEPORT_EEPROM93_H

#include <stddef.h>
#include <stdint.h>

/* 93C46, 64 x 16. DO is high when the chip is idle, which is what the
   Leland board pulls. Default image is the erased state plus the serial
   bytes the Leland driver describes for Super Off-Road (ENCRYPT_XOR at
   word 0). A zip may replace it with the owner's eeprom file. */

typedef struct ee93 {
    uint16_t mem[64];
    int cs, clk, di;
    int state;
    int bits;
    int addr;
    int count;
    uint16_t shift;
    int ewen;
    int dout;
} ee93_t;

void ee93_init(ee93_t *e);
void ee93_default_offroad(ee93_t *e);
void ee93_load_be(ee93_t *e, const uint8_t *bytes, size_t n);
void ee93_pins(ee93_t *e, int cs, int clk, int di);
int ee93_do(const ee93_t *e);

#endif

/* OKI MSM6295 4-voice ADPCM player. Original implementation from the public
   data sheet. See include/arcadeport/okim6295.h. */
#include "arcadeport/okim6295.h"

#include <string.h>

static const int k_step[49] = {
    16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
    173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552};
static const int k_adj[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
/* Attenuator: 0, -3.2, -6.0, -9.2, -12.0, -14.5, -18.0, -20.5, -24.0 dB (out of 32). */
static const int k_vol[16] = {32, 22, 16, 11, 8, 6, 4, 3, 2, 0, 0, 0, 0, 0, 0, 0};

void okim6295_init(okim6295_t *o, double clock_hz, int pin7) {
    memset(o, 0, sizeof *o);
    o->clock = clock_hz;
    o->pin7 = pin7;
    o->pending = -1;
}
void okim6295_set_rom(okim6295_t *o, const uint8_t *rom, size_t size) { o->rom = rom; o->rom_size = size; }
void okim6295_reset(okim6295_t *o) {
    memset(o->v, 0, sizeof o->v);
    o->pending = -1;
}
void okim6295_set_pin7(okim6295_t *o, int high) { o->pin7 = high ? 1 : 0; }
double okim6295_sample_rate(const okim6295_t *o) { return o->clock / (o->pin7 ? 132.0 : 165.0); }

static uint8_t rom_at(const okim6295_t *o, uint32_t a) {
    if (!o->rom || !o->rom_size) return 0;
    return o->rom[a & (uint32_t)(o->rom_size - 1)];
}

uint8_t okim6295_read(const okim6295_t *o) {
    int i, st = 0;
    for (i = 0; i < 4; i++) if (o->v[i].playing) st |= 1 << i;
    return (uint8_t)(0xf0 | st);
}

void okim6295_write(okim6295_t *o, uint8_t d) {
    int i;
    if (o->pending >= 0) {
        int ph = o->pending, vol = d & 15;
        o->pending = -1;
        for (i = 0; i < 4; i++) {
            if (d & (0x10 << i)) {
                uint32_t a = (uint32_t)ph * 8u, start, stop;
                start = ((uint32_t)(rom_at(o, a) & 3) << 16) | ((uint32_t)rom_at(o, a + 1) << 8) | rom_at(o, a + 2);
                stop = ((uint32_t)(rom_at(o, a + 3) & 3) << 16) | ((uint32_t)rom_at(o, a + 4) << 8) | rom_at(o, a + 5);
                if (stop >= start) {
                    okim6295_voice *v = &o->v[i];
                    v->playing = 1;
                    v->pos = start * 2u;
                    v->stop = stop * 2u + 1u;
                    v->signal = 0;
                    v->step = 0;
                    v->vol = vol;
                } else o->v[i].playing = 0;
            }
        }
        return;
    }
    if (d & 0x80) { o->pending = d & 0x7f; return; }
    for (i = 0; i < 4; i++) if (d & (0x08 << i)) o->v[i].playing = 0;
}

int okim6295_step(okim6295_t *o) {
    int i, sum = 0;
    for (i = 0; i < 4; i++) {
        okim6295_voice *v = &o->v[i];
        int nib, diff, s;
        uint8_t b;
        if (!v->playing) continue;
        if (v->pos > v->stop) { v->playing = 0; continue; }
        b = rom_at(o, v->pos >> 1);
        nib = (v->pos & 1) ? (b & 15) : (b >> 4);
        v->pos++;
        s = k_step[v->step];
        diff = ((nib & 7) * 2 + 1) * s / 8;
        if (nib & 8) diff = -diff;
        v->signal += diff;
        if (v->signal > 2047) v->signal = 2047; else if (v->signal < -2048) v->signal = -2048;
        v->step += k_adj[nib & 7];
        if (v->step < 0) v->step = 0; else if (v->step > 48) v->step = 48;
        sum += v->signal * k_vol[v->vol] / 32 * 4;
    }
    return sum;
}

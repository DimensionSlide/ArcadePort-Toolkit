#include "arcadeport/ay8910.h"

#include <string.h>

static const int vol[16] = {
    0, 8, 11, 16, 23, 32, 45, 64, 90, 128, 181, 256, 362, 512, 724, 1023
};

void ay8910_init(ay8910_t *ay) {
    memset(ay, 0, sizeof *ay);
    ay->rng = 1;
    ay->period[0] = ay->period[1] = ay->period[2] = 1;
    ay->noise_period = 1;
    ay->env_period = 1;
}

void ay8910_address(ay8910_t *ay, uint8_t value) { ay->latch = (uint8_t)(value & 0x0f); }

static void latch_periods(ay8910_t *ay) {
    int c;
    for (c = 0; c < 3; c++) {
        int p = ay->reg[c * 2] | ((ay->reg[c * 2 + 1] & 0x0f) << 8);
        ay->period[c] = p ? p : 1;
    }
    ay->noise_period = (ay->reg[6] & 0x1f) ? (ay->reg[6] & 0x1f) : 1;
    {
        int p = ay->reg[11] | (ay->reg[12] << 8);
        ay->env_period = p ? p : 1;
    }
}

void ay8910_data(ay8910_t *ay, uint8_t value) {
    ay->reg[ay->latch] = value;
    if (ay->latch == 13) {
        ay->env_step = 0;
        ay->env_hold = 0;
    }
    latch_periods(ay);
}

uint8_t ay8910_read(const ay8910_t *ay) { return ay->reg[ay->latch]; }

static int envelope(ay8910_t *ay) {
    int shape = ay->reg[13] & 0x0f;
    int step = ay->env_step & 31;
    int hold = shape & 1;
    int alternate = shape & 2;
    int attack = shape & 4;
    int cont = shape & 8;
    int amp;
    if (!cont && ay->env_step >= 32) return 0;
    if (ay->env_hold) step = 31;
    amp = attack ? step : (31 - step);
    if (alternate && ((ay->env_step / 32) & 1)) amp = 31 - amp;
    if (!cont && ay->env_step >= 32) amp = 0;
    if (cont && hold && ay->env_step >= 32) {
        ay->env_hold = 1;
        if (alternate) amp = attack ? 0 : 31;
        else amp = attack ? 31 : 0;
    }
    return amp >> 1;
}

int ay8910_tick(ay8910_t *ay, int clocks) {
    int sample = 0;
    int n, c;
    for (n = 0; n < clocks; n++) {
        for (c = 0; c < 3; c++) {
            if (--ay->count[c] <= 0) {
                ay->count[c] = ay->period[c];
                ay->level[c] ^= 1;
            }
        }
        if (--ay->noise_count <= 0) {
            ay->noise_count = ay->noise_period;
            ay->noise_flip ^= 1;
            if (!ay->noise_prescale || !ay->noise_flip) {
                if (ay->rng & 1) ay->rng ^= 0x24000;
                ay->rng >>= 1;
            }
        }
        if (--ay->env_count <= 0) {
            ay->env_count = ay->env_period;
            ay->env_step++;
        }
    }
    for (c = 0; c < 3; c++) {
        int tone_off = (ay->reg[7] >> c) & 1;
        int noise_off = (ay->reg[7] >> (c + 3)) & 1;
        int on = 1;
        int v = ay->reg[8 + c];
        int amp;
        if (!tone_off) on &= ay->level[c];
        if (!noise_off) on &= (ay->rng & 1) ? 0 : 1;
        if (v & 0x10) amp = envelope(ay);
        else amp = v & 0x0f;
        if (on) sample += vol[amp & 15];
    }
    if (sample > 32767) sample = 32767;
    return sample / 8;
}

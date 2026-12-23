#ifndef ARCADEPORT_YM2151_H
#define ARCADEPORT_YM2151_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Yamaha YM2151 (OPM) FM synthesizer: 8 channels x 4 operators, 8 algorithms,
   per-channel feedback, LFO (saw / square / triangle / noise) with PM and AM,
   noise on channel 8 operator 4, key scaling, DT1 / DT2 detune, two timers and
   the IRQ line. Original implementation written from the public chip
   documentation (register map, algorithm diagrams, envelope rate tables); no
   GPL emulator code. One output sample is produced every 64 clocks, so a chip
   clocked at 3.579545 MHz renders 55,930 Hz stereo. Reused by the Capcom CPS-1
   board and, later, by The Simpsons (Konami GX). */

typedef struct ym2151_op {
    uint8_t dt1, mul, tl, ks, ar, ams_en, d1r, dt2, d2r, d1l, rr;
    uint32_t phase;
    uint32_t inc;        /* per-sample phase increment (2^32 = one cycle) */
    int eg_state;        /* 0 attack, 1 decay, 2 sustain, 3 release, 4 off */
    int eg_level;        /* attenuation 0 (loud) .. 1023 (silent), 0.09375 dB steps */
    int key;             /* key-on from the KON register */
    int csm_key;
    int rate_ks;         /* key scale code >> (3 - KS) */
    int out;             /* last output (for feedback / modulation) */
} ym2151_op;

typedef struct ym2151 {
    double clock;
    ym2151_op op[8][4];  /* [channel][logical op: 0 M1, 1 C1, 2 M2, 3 C2] */
    uint8_t rl[8], fb[8], con[8], kc[8], kf[8], pms[8], ams[8];
    int fb_prev[8][2];
    uint8_t reg[256];
    uint8_t addr;
    /* timers */
    int ta_val, tb_val, ta_cnt, tb_cnt, ta_run, tb_run;
    int flag_a, flag_b, en_a, en_b, csm;
    int tb_sub;
    /* LFO */
    uint8_t lfrq, pmd, amd, lfo_wave;
    uint32_t lfo_phase;
    uint32_t noise_lfsr_lfo;
    int lfo_noise_val;
    /* noise generator */
    uint8_t ne, nfrq;
    uint32_t noise_lfsr;
    int noise_cnt, noise_out;
    uint32_t eg_cnt;
    int busy;
} ym2151_t;

void ym2151_init(ym2151_t *y, double clock_hz);
void ym2151_reset(ym2151_t *y);
void ym2151_write(ym2151_t *y, int a0, uint8_t data);  /* a0 = 0 address, 1 data */
uint8_t ym2151_read(const ym2151_t *y);                /* status: bit0 timer A, bit1 timer B */
int ym2151_irq(const ym2151_t *y);                     /* 1 = IRQ line asserted */
/* Renders one output sample (every 64 clocks) and advances the timers. */
void ym2151_step(ym2151_t *y, int *left, int *right);
double ym2151_sample_rate(const ym2151_t *y);

#ifdef __cplusplus
}
#endif
#endif

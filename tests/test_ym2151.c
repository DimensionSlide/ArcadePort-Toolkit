/* YM2151 checks: timer A / B and the IRQ line, a played note's pitch and level, key-off decay,
   stereo panning and the busy-free status register. No ROMs involved. */
#include "arcadeport/ym2151.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static void wr(ym2151_t *y, int reg, int v) { ym2151_write(y, 0, (uint8_t)reg); ym2151_write(y, 1, (uint8_t)v); }

static void tone(ym2151_t *y, int ch, int kc, int rl) {
    int op;
    wr(y, 0x20 + ch, rl | 7);            /* RL, FB 0, CON 7: four parallel carriers */
    wr(y, 0x28 + ch, kc);
    wr(y, 0x30 + ch, 0);
    for (op = 0; op < 4; op++) {
        int o = ch + op * 8;
        wr(y, 0x40 + o, 1);              /* DT1 0, MUL 1 */
        wr(y, 0x60 + o, op == 0 ? 0 : 127); /* only operator M1 is audible */
        wr(y, 0x80 + o, 31);             /* KS 0, AR 31 */
        wr(y, 0xa0 + o, 0);              /* D1R 0 */
        wr(y, 0xc0 + o, 0);              /* D2R 0 */
        wr(y, 0xe0 + o, 0x0f);           /* D1L 0, RR 15 */
    }
}

static void test_timers(void) {
    ym2151_t y;
    int i, irq_at = -1;
    ym2151_init(&y, 3579545.0);
    ym2151_reset(&y);
    EXPECT(fabs(ym2151_sample_rate(&y) - 55930.4) < 1.0, "sample rate is clock / 64");
    EXPECT(ym2151_read(&y) == 0 && !ym2151_irq(&y), "status clear after reset");
    wr(&y, 0x10, 0xff);                  /* timer A high 8 bits */
    wr(&y, 0x11, 0x00);                  /* low 2 bits: period (1024 - 1020) * 64 clocks... */
    wr(&y, 0x14, 0x15);                  /* load + enable + IRQ enable A */
    for (i = 0; i < 4000 && irq_at < 0; i++) {
        int l, r;
        ym2151_step(&y, &l, &r);
        if (ym2151_irq(&y)) irq_at = i;
    }
    EXPECT(irq_at >= 0 && irq_at < 40, "timer A overflows quickly with a short period");
    EXPECT((ym2151_read(&y) & 1) == 1, "status bit 0 = timer A");
    wr(&y, 0x14, 0x10);                  /* reset flag A */
    EXPECT(!ym2151_irq(&y) && (ym2151_read(&y) & 1) == 0, "writing 0x10 to reg 0x14 clears the IRQ");

    wr(&y, 0x12, 0xff);                  /* timer B: period (256 - 255) * 1024 clocks */
    wr(&y, 0x14, 0x2a);                  /* load B + enable B + IRQ B */
    irq_at = -1;
    for (i = 0; i < 4000 && irq_at < 0; i++) {
        int l, r;
        ym2151_step(&y, &l, &r);
        if (ym2151_irq(&y)) irq_at = i;
    }
    EXPECT(irq_at >= 0 && irq_at < 40, "timer B overflows");
    EXPECT((ym2151_read(&y) & 2) == 2, "status bit 1 = timer B");
}

static double measure(ym2151_t *y, int n, double *peak_out, int *left_peak, int *right_peak) {
    int i, last = 0, cross = 0, peak = 0, lp = 0, rp = 0;
    int first_cross = -1, last_cross = -1;
    for (i = 0; i < n; i++) {
        int l, r, m;
        ym2151_step(y, &l, &r);
        m = (l + r) / 2;
        if (abs(l) > lp) lp = abs(l);
        if (abs(r) > rp) rp = abs(r);
        if (abs(m) > peak) peak = abs(m);
        if (last < 0 && m >= 0 && i > 2000) { cross++; if (first_cross < 0) first_cross = i; last_cross = i; }
        last = m;
    }
    *peak_out = peak;
    if (left_peak) *left_peak = lp;
    if (right_peak) *right_peak = rp;
    if (cross < 3) return 0;
    return (cross - 1) * ym2151_sample_rate(y) / (double)(last_cross - first_cross);
}

static void test_note(void) {
    ym2151_t y;
    double peak, hz;
    int lp, rp, i, l, r, tail = 0;
    ym2151_init(&y, 3579545.0);
    ym2151_reset(&y);
    tone(&y, 0, 0x4a, 0xc0);
    wr(&y, 0x08, 0x78 | 0);              /* key on, all four operators, channel 0 */
    hz = measure(&y, 30000, &peak, &lp, &rp);
    EXPECT(peak > 500, "a keyed-on note is audible");
    EXPECT(hz > 400.0 && hz < 480.0, "KC 0x4a plays about A4 (440 Hz) at 3.579545 MHz");
    EXPECT(lp > 100 && rp > 100, "RL = both outputs sound in both channels");
    wr(&y, 0x08, 0x00);                  /* key off */
    for (i = 0; i < 6000; i++) ym2151_step(&y, &l, &r);
    for (i = 0; i < 2000; i++) { ym2151_step(&y, &l, &r); if (abs(l) > tail) tail = abs(l); }
    EXPECT(tail < 40, "the note decays to silence after key-off");
}

static void test_pan(void) {
    ym2151_t y;
    double peak;
    int lp, rp;
    ym2151_init(&y, 3579545.0);
    ym2151_reset(&y);
    tone(&y, 1, 0x4a, 0x40);             /* RL = 01: right only (bit 6 = left? check both) */
    wr(&y, 0x08, 0x78 | 1);
    measure(&y, 8000, &peak, &lp, &rp);
    EXPECT((lp == 0) != (rp == 0), "a single RL bit sounds on one side only");
}

static void test_deterministic(void) {
    ym2151_t a, b;
    int i, same = 1;
    ym2151_init(&a, 3579545.0); ym2151_reset(&a);
    ym2151_init(&b, 3579545.0); ym2151_reset(&b);
    tone(&a, 2, 0x35, 0xc0); tone(&b, 2, 0x35, 0xc0);
    wr(&a, 0x08, 0x7a); wr(&b, 0x08, 0x7a);
    for (i = 0; i < 5000; i++) {
        int l1, r1, l2, r2;
        ym2151_step(&a, &l1, &r1); ym2151_step(&b, &l2, &r2);
        if (l1 != l2 || r1 != r2) same = 0;
    }
    EXPECT(same, "two chips with the same writes produce identical samples");
}

static void test_zero_decay_to_sustain(void) {
    ym2151_t y;
    int i, l, r, tail = 0;
    ym2151_init(&y, 3579545.0);
    tone(&y, 0, 0x4a, 0xc0);
    wr(&y, 0xc0, 31);                    /* D1R 0, D1L 0, fast D2R */
    wr(&y, 0x08, 0x78);
    ym2151_step(&y, &l, &r);
    for (i = 0; i < 6000; i++) ym2151_step(&y, &l, &r);
    EXPECT(y.op[0][0].eg_state == 2, "zero first decay proceeds to second decay");
    EXPECT(y.op[0][0].eg_level == 1023, "second decay silences a held note");
    for (i = 0; i < 100; i++) { ym2151_step(&y, &l, &r); if (abs(l) > tail) tail = abs(l); }
    EXPECT(tail == 0, "held note is silent after second decay");

    ym2151_reset(&y);
    tone(&y, 0, 0x4a, 0xc0);
    wr(&y, 0xc0, 31);
    wr(&y, 0xe0, 0x8f);                  /* nonzero sustain level */
    wr(&y, 0x08, 0x78);
    for (i = 0; i < 100; i++) ym2151_step(&y, &l, &r);
    EXPECT(y.op[0][0].eg_state == 1 && y.op[0][0].eg_level == 0,
           "zero first decay holds below a nonzero sustain level");
}

int main(void) {
    test_timers();
    test_note();
    test_pan();
    test_deterministic();
    test_zero_decay_to_sustain();
    printf("test_ym2151: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

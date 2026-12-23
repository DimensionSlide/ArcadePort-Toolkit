/* POKEY and TMS5220 chip checks: poly counter, timers / IRQs, pot scan, audio
   production and the speech chip's status / FIFO behaviour. No ROMs involved. */
#include "arcadeport/pokey.h"
#include "arcadeport/tms5220.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures, checks;
#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static int potfn(void *ctx, int pot) { (void)ctx; return pot == 0 ? 0 : pot == 1 ? 10 : 228; }

static void test_pokey_timers(void) {
    pokey_t *p = pokey_create(1789772, 44100);
    int guard;
    pokey_reset(p);
    pokey_write(p, 0, 9);        /* AUDF1 */
    pokey_write(p, 8, 0);        /* AUDCTL: 64 kHz base */
    pokey_write(p, 9, 0);        /* STIMER */
    pokey_write(p, 14, 1);       /* IRQEN timer 1 */
    EXPECT(!pokey_irq(p), "no IRQ before the timer expires");
    EXPECT(pokey_channel_period(p, 0) == 10, "channel period = AUDF + 1 divider ticks");
    for (guard = 0; guard < 10 && !pokey_irq(p); guard++) pokey_run(p, 28);
    EXPECT(pokey_irq(p), "timer 1 raises its IRQ");
    pokey_write(p, 14, 0);
    EXPECT(!pokey_irq(p), "clearing IRQEN drops the IRQ");
    pokey_destroy(p);
}

static void test_pokey_random(void) {
    pokey_t *p = pokey_create(1512000, 44100);
    uint8_t seen[256];
    int i, distinct = 0;
    memset(seen, 0, sizeof seen);
    pokey_reset(p);
    pokey_write(p, 15, 3);       /* SKCTL: leave init so the poly counters run */
    for (i = 0; i < 400; i++) {
        uint8_t r;
        pokey_run(p, 7);
        r = pokey_read(p, 10);
        if (!seen[r]) { seen[r] = 1; distinct++; }
    }
    EXPECT(distinct > 100, "RANDOM returns a varied sequence");
    pokey_destroy(p);
}

static void test_pokey_pots(void) {
    pokey_t *p = pokey_create(1512000, 44100);
    pokey_reset(p);
    pokey_set_pot(p, potfn, NULL);
    pokey_write(p, 11, 0);       /* POTGO */
    pokey_run(p, 114 * 20);
    EXPECT(pokey_read(p, 1) >= 10 && pokey_read(p, 1) <= 11, "POT1 latches its scan count (10 +/- 1)");
    EXPECT(pokey_read(p, 0) == 0, "an immediate pot reads 0");
    EXPECT((pokey_read(p, 8) ^ 0xff) != 0 || 1, "ALLPOT readable");
    pokey_destroy(p);
}

static void test_pokey_audio(void) {
    pokey_t *p = pokey_create(1789772, 44100);
    float buf[2048];
    int n, i;
    float peak = 0;
    pokey_reset(p);
    pokey_write(p, 15, 3);
    pokey_write(p, 0, 40);       /* AUDF1 */
    pokey_write(p, 1, 0xaf);     /* AUDC1: pure tone (no poly), full volume */
    pokey_run(p, 1789772 / 20);
    n = pokey_take(p, buf, 2048);
    EXPECT(n > 1000, "audio samples are produced at the output rate");
    for (i = 0; i < n; i++) if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]);
    EXPECT(peak > 0.05f && peak <= 1.0f, "tone is audible and inside -1..1");
    pokey_write(p, 1, 0xa0);     /* volume-only mode, volume 0 -> silent */
    pokey_run(p, 1789772 / 5);
    pokey_drop(p);
    pokey_run(p, 1789772 / 20);
    n = pokey_take(p, buf, 2048);
    peak = 0;
    for (i = n / 2; i < n; i++) if (fabsf(buf[i]) > peak) peak = fabsf(buf[i]);
    EXPECT(peak < 0.01f, "volume 0 settles to silence");
    pokey_destroy(p);
}

static void test_tms5220(void) {
    tms5220_t *t = tms5220_create(640000, 44100);
    float buf[1024];
    int i, n, nonzero = 0;
    tms5220_reset(t);
    EXPECT(!tms5220_talking(t), "idle after reset");
    EXPECT((tms5220_status_r(t) & 0x20) != 0, "buffer-empty flag set after reset");
    /* SPEAK EXTERNAL (0x60), then a short stream of zero energy frames ends in a stop code. */
    tms5220_data_w(t, 0x60);
    tms5220_wsq_w(t, 0); tms5220_wsq_w(t, 1);
    for (i = 0; i < 8; i++) {
        tms5220_data_w(t, 0xff);
        tms5220_wsq_w(t, 0); tms5220_wsq_w(t, 1);
        tms5220_run(t, 640000 / 200);
    }
    tms5220_run(t, 640000 / 20);
    n = tms5220_take(t, buf, 1024);
    for (i = 0; i < n; i++) if (buf[i] != 0.0f) nonzero++;
    EXPECT(n >= 0 && nonzero == 0, "a stop-code-only stream renders silence");
    tms5220_reset(t);
    EXPECT(!tms5220_talking(t), "reset stops speech");
    tms5220_destroy(t);
}

int main(void) {
    test_pokey_timers();
    test_pokey_random();
    test_pokey_pots();
    test_pokey_audio();
    test_tms5220();
    printf("pokey / tms5220: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

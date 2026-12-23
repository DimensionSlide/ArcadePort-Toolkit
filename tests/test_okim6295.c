/* OKI MSM6295 checks: phrase start / stop commands, status bits, ADPCM playback length and
   level, voice attenuation, output rate for both pin 7 settings. No ROMs involved. */
#include "arcadeport/okim6295.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static uint8_t rom[0x1000];

static void build_rom(void) {
    int i;
    memset(rom, 0, sizeof rom);
    /* phrase 1: bytes 0x100..0x1ff (512 nibbles); phrase 2: 0x200..0x2ff */
    for (i = 1; i <= 2; i++) {
        uint32_t st = 0x100u * (uint32_t)i, en = st + 0xff;
        rom[i * 8 + 0] = (uint8_t)(st >> 16); rom[i * 8 + 1] = (uint8_t)(st >> 8); rom[i * 8 + 2] = (uint8_t)st;
        rom[i * 8 + 3] = (uint8_t)(en >> 16); rom[i * 8 + 4] = (uint8_t)(en >> 8); rom[i * 8 + 5] = (uint8_t)en;
    }
    for (i = 0x100; i < 0x300; i++) rom[i] = (uint8_t)((i & 1) ? 0x77 : 0x07); /* rising then falling nibbles */
}

static int play_len(okim6295_t *o, int *peak_out) {
    int n = 0, peak = 0;
    while ((okim6295_read(o) & 1) && n < 20000) {
        int s = okim6295_step(o);
        if (abs(s) > peak) peak = abs(s);
        n++;
    }
    *peak_out = peak;
    return n;
}

int main(void) {
    okim6295_t o;
    int len, peak, peak_quiet, i;
    build_rom();
    okim6295_init(&o, 1000000.0, 1);
    okim6295_set_rom(&o, rom, 0x1000);
    okim6295_reset(&o);
    EXPECT(fabs(okim6295_sample_rate(&o) - 1000000.0 / 132.0) < 0.5, "pin 7 high: clock / 132");
    okim6295_set_pin7(&o, 0);
    EXPECT(fabs(okim6295_sample_rate(&o) - 1000000.0 / 165.0) < 0.5, "pin 7 low: clock / 165");
    okim6295_set_pin7(&o, 1);
    EXPECT((okim6295_read(&o) & 0x0f) == 0, "idle chip reports no voices playing");

    okim6295_write(&o, 0x80 | 1);        /* phrase 1 ... */
    okim6295_write(&o, 0x10);            /* ... on voice 1, attenuation 0 */
    EXPECT((okim6295_read(&o) & 1) == 1, "voice 1 plays after a start command");
    len = play_len(&o, &peak);
    EXPECT(len >= 500 && len <= 520, "256 bytes = 512 ADPCM nibbles = 512 output samples");
    EXPECT(peak > 300, "decoded samples are audible");
    EXPECT((okim6295_read(&o) & 1) == 0, "voice stops at the end address");

    okim6295_write(&o, 0x80 | 1);
    okim6295_write(&o, 0x10 | 8);        /* heavy attenuation */
    len = play_len(&o, &peak_quiet);
    EXPECT(len > 0 && peak_quiet < peak, "attenuation lowers the level");

    okim6295_write(&o, 0x80 | 2);
    okim6295_write(&o, 0x20);            /* phrase 2 on voice 2 */
    EXPECT((okim6295_read(&o) & 2) == 2, "voice 2 starts");
    for (i = 0; i < 20; i++) okim6295_step(&o);
    okim6295_write(&o, 0x10);            /* stop voice 2 */
    EXPECT((okim6295_read(&o) & 2) == 0, "stop command silences the voice");

    okim6295_write(&o, 0x80 | 1);
    okim6295_write(&o, 0x10);
    okim6295_write(&o, 0x80 | 2);
    okim6295_write(&o, 0x20);
    EXPECT((okim6295_read(&o) & 3) == 3, "voices 1 and 2 play together");
    printf("test_okim6295: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

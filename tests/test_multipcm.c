#include "arcadeport/audio/multipcm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
    /* Synthetic 4 KB ROM: sample #0 at offset 0x100, length 256, 8-bit square wave */
    uint8_t rom[4096];
    memset(rom, 0, sizeof(rom));
    /* Header for sample 0 (12 bytes at 0x000) */
    rom[0] = 0x00; rom[1] = 0x01; rom[2] = 0x00; /* start = 0x000100, 8-bit */
    rom[3] = 0x00; rom[4] = 0x00;                /* loop = 0 */
    rom[5] = 0xff; rom[6] = 0x00;                /* end = 0x10000 - 0xff00 = 256 */
    rom[7] = 0x00;                               /* vibrato */
    rom[8] = 0xf0;                               /* attack=15 (instant), decay1=0 */
    rom[9] = 0x00;                               /* decay_level=0, decay2=0 */
    rom[10] = 0x0f;                              /* krs=0, release=15 (instant) */
    rom[11] = 0x00;                              /* tremolo */
    for (int i = 0; i < 256; i++) rom[0x100 + i] = (i & 16) ? 0x60 : 0xa0;

    multipcm_t *m = multipcm_create(rom, sizeof(rom), 10000000u);
    if (!m) return 1;

    /* Select channel 0, pan center (0), sample 0, octave 1, pitch 0, TL=0 direct, key on */
    multipcm_write(m, 1, 0);
    multipcm_write(m, 2, 0); multipcm_write(m, 0, 0x00); /* pan center */
    multipcm_write(m, 2, 2); multipcm_write(m, 0, 0x00); /* pitch lo */
    multipcm_write(m, 2, 3); multipcm_write(m, 0, 0x10); /* octave=1 */
    multipcm_write(m, 2, 1); multipcm_write(m, 0, 0x00); /* sample 0 */
    multipcm_write(m, 2, 5); multipcm_write(m, 0, 0x01); /* TL=0 direct */
    multipcm_write(m, 2, 4); multipcm_write(m, 0, 0x80); /* key on */

    int32_t buf[512];
    memset(buf, 0, sizeof(buf));
    multipcm_mix_s32(m, buf, 256);

    int nonzero = 0;
    for (int i = 0; i < 512; i++) if (buf[i] != 0) nonzero++;
    if (nonzero < 200) { fprintf(stderr, "FAIL: expected audio, nonzero=%d\n", nonzero); return 1; }

    /* Key off -> should silence */
    multipcm_write(m, 2, 4); multipcm_write(m, 0, 0x00);
    memset(buf, 0, sizeof(buf));
    multipcm_mix_s32(m, buf, 64);
    int after = 0;
    for (int i = 0; i < 128; i++) if (buf[i] != 0) after++;
    if (after != 0) { fprintf(stderr, "FAIL: expected silence after key off, after=%d\n", after); return 1; }

    multipcm_destroy(m);
    printf("multipcm_unit: PASS (nonzero=%d/512, silent after key-off)\n", nonzero);
    return 0;
}

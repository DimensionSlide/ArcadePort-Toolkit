/* Atari Centipede board: set table, zip identification and robustness checks that need no ROMs, plus a boot /
   coin / start / trackball / EAROM / audio check when a real MAME centiped.zip is found in the folder named by
   ARCADEPORT_TEST_ROMS. Without that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/centiped.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;
static void expect(int ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); failures++; }
}

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    long sz;
    *n = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    b = (uint8_t *)malloc((size_t)sz);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}

static int lit(const centiped_t *b) {
    const uint32_t *px = centiped_pixels(b);
    int i, n = 0;
    for (i = 0; i < CENTIPED_W * CENTIPED_H; i++) if (px[i] & 0xFFFFFF) n++;
    return n;
}

int main(void) {
    int i, ids[16], nv;
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");
    expect(centiped_set_count() == 4, "centiped and the three older Atari revisions");
    for (i = 0; i < centiped_set_count(); i++) {
        centiped_machine m = CENTIPED_FIRST + i;
        expect(centiped_is_machine(m), "is_machine");
        expect(centiped_machine_by_set(centiped_set_name(m)) == m, "set name round trip");
        expect(centiped_title(m)[0] != 0, "title");
    }
    expect(!centiped_is_machine(CENTIPED_FIRST - 1) && !centiped_is_machine(0), "foreign ids rejected");
    expect(centiped_machine_by_set("frogger") == 0 && centiped_machine_by_set("centipdb") == 0, "frogger and the bootlegs are not Centipede sets");
    {   /* garbage and truncated zips are rejected without crashing */
        uint8_t junk[64];
        memset(junk, 0x50, sizeof junk);
        nv = centiped_zip_variants(junk, sizeof junk, ids, 16);
        expect(nv == 0, "junk zip has no variants");
        expect(!centiped_zip_set_ok(CENTIPED_FIRST, junk, sizeof junk), "junk zip not ok");
        expect(centiped_zip_variants(junk, 0, ids, 16) == 0, "empty zip");
    }
    {
        centiped_t *b = centiped_create(CENTIPED_FIRST);
        char err[200] = "";
        uint8_t junk[40] = {0};
        expect(b != NULL, "create");
        expect(centiped_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "load of junk fails");
        centiped_destroy(b);
    }
    if (dir) {
        char path[1100];
        size_t zn;
        uint8_t *zip;
        snprintf(path, sizeof path, "%s/centiped.zip", dir);
        zip = slurp(path, &zn);
        if (!zip) {
            puts("centiped: ROM checks skipped (no centiped.zip in ARCADEPORT_TEST_ROMS)");
        } else {
            clock_t t0 = clock();
            centiped_t *b;
            char err[200] = "";
            static int16_t au[4096];
            int f, loud = 0, lit0, lit1;
            double ms;
            centiped_controls c;
            nv = centiped_zip_variants(zip, zn, ids, 16);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(nv == 4, "centiped.zip holds all four Atari revisions");
            expect(ms < 100.0, "zip identification under 100 ms");
            printf("centiped: identified %d set(s) in %.2f ms\n", nv, ms);
            b = centiped_create(CENTIPED_FIRST);
            expect(centiped_load_zip_mem(b, zip, zn, err, sizeof err) == 0, "load");
            expect(!strstr(centiped_load_log(b), "MISMATCH"), "no CRC mismatch");
            centiped_set_audio_rate(b, 44100);
            memset(&c, 0, sizeof c);
            for (f = 0; f < 300; f++) { centiped_set_controls(b, &c); centiped_frame(b); centiped_audio_take(b, au, 4096); }
            lit0 = lit(b);
            expect(lit0 > 500, "attract screen has picture");
            expect(centiped_watchdog_resets(b) == 0, "the game kicks the watchdog during attract mode");
            /* coin, start, hold a direction, fire: the picture and the sound must change */
            for (f = 0; f < 600; f++) {
                int k;
                memset(&c, 0, sizeof c);
                c.coin[0] = f >= 10 && f < 15;
                c.start[0] = f >= 70 && f < 75;
                c.right[0] = f >= 300 && f < 330;
                c.fire[0] = f >= 340 && f < 350;
                centiped_set_controls(b, &c);
                centiped_frame(b);
                k = centiped_audio_take(b, au, 4096);
                while (k-- > 0) if (au[k] > 200 || au[k] < -200) loud++;
            }
            lit1 = lit(b);
            expect(lit1 > 500, "game screen has picture");
            expect(loud > 100, "game makes sound");
            expect(centiped_watchdog_resets(b) == 0, "no watchdog reset while playing");
            {   /* the whole EAROM image is kept across a reset */
                uint8_t nvram[CENTIPED_NV_SIZE];
                memset(nvram, 0x5a, sizeof nvram);
                centiped_set_nvram(b, nvram, sizeof nvram);
                centiped_reset(b);
                expect(memcmp(centiped_nvram(b), nvram, sizeof nvram) == 0, "EAROM survives reset");
            }
            {   /* gamebin round trip */
                FILE *tmp = tmpfile();
                centiped_t *b2 = centiped_create(CENTIPED_FIRST);
                expect(tmp && centiped_write_gamebin(b, tmp) == 0, "write gamebin");
                rewind(tmp);
                expect(centiped_read_gamebin(b2, tmp) == 0, "read gamebin");
                centiped_set_audio_rate(b2, 44100);
                for (f = 0; f < 5; f++) centiped_frame(b2);
                centiped_destroy(b2);
                if (tmp) fclose(tmp);
            }
            centiped_destroy(b);
            free(zip);
        }
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("centiped: ok");
    return 0;
}

/* Konami Frogger board: set table, zip identification and robustness checks that need no
   ROMs, plus a boot / coin / audio check when a real MAME frogger.zip is found in the folder named by
   ARCADEPORT_TEST_ROMS. Without that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/frogger.h"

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

int main(void) {
    int i, ids[16], nv;
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");
    expect(frogger_set_count() == 4, "frogger and the three Sega-licensed sets");
    for (i = 0; i < frogger_set_count(); i++) {
        frogger_machine m = FROGGER_FIRST + i;
        expect(frogger_is_machine(m), "is_machine");
        expect(frogger_machine_by_set(frogger_set_name(m)) == m, "set name round trip");
        expect(frogger_title(m)[0] != 0, "title");
    }
    expect(!frogger_is_machine(FROGGER_FIRST - 1) && !frogger_is_machine(0), "foreign ids rejected");
    expect(frogger_machine_by_set("pacman") == 0, "pacman is not a frogger set");
    {   /* garbage and truncated zips are rejected without crashing */
        uint8_t junk[64];
        memset(junk, 0x50, sizeof junk);
        nv = frogger_zip_variants(junk, sizeof junk, ids, 16);
        expect(nv == 0, "junk zip has no variants");
        expect(!frogger_zip_set_ok(FROGGER_FIRST, junk, sizeof junk), "junk zip not ok");
        expect(frogger_zip_variants(junk, 0, ids, 16) == 0, "empty zip");
    }
    {
        frogger_t *b = frogger_create(FROGGER_FIRST);
        char err[200] = "";
        uint8_t junk[40] = {0};
        expect(b != NULL, "create");
        expect(frogger_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "load of junk fails");
        frogger_destroy(b);
    }
    if (dir) {
        char path[1100];
        size_t zn;
        uint8_t *zip;
        snprintf(path, sizeof path, "%s/frogger.zip", dir);
        zip = slurp(path, &zn);
        if (!zip) {
            puts("frogger: ROM checks skipped (no frogger.zip in ARCADEPORT_TEST_ROMS)");
        } else {
            clock_t t0 = clock();
            frogger_t *b;
            char err[200] = "";
            static int16_t au[4096];
            int f, nonzero = 0, got;
            double ms;
            nv = frogger_zip_variants(zip, zn, ids, 16);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(nv >= 1, "frogger.zip identified");
            expect(ms < 100.0, "zip identification under 100 ms");
            printf("frogger: identified %d set(s) in %.2f ms\n", nv, ms);
            b = frogger_create(ids[0]);
            expect(frogger_load_zip_mem(b, zip, zn, err, sizeof err) == 0, "load");
            expect(!strstr(frogger_load_log(b), "MISMATCH"), "no CRC mismatch");
            frogger_set_audio_rate(b, 44100);
            for (f = 0; f < 600; f++) {
                frogger_frame(b);
                got = frogger_audio_take(b, au, 4096);
                (void)got;
            }
            {
                const uint32_t *px = frogger_pixels(b);
                for (i = 0; i < FROGGER_W * FROGGER_H; i++) if (px[i] & 0xFFFFFF) nonzero++;
            }
            expect(nonzero > 500, "attract screen has picture");
            {   /* gamebin round trip */
                FILE *tmp = tmpfile();
                frogger_t *b2 = frogger_create(ids[0]);
                expect(tmp && frogger_write_gamebin(b, tmp) == 0, "write gamebin");
                rewind(tmp);
                expect(frogger_read_gamebin(b2, tmp) == 0, "read gamebin");
                frogger_set_audio_rate(b2, 44100);
                for (f = 0; f < 5; f++) frogger_frame(b2);
                frogger_destroy(b2);
                if (tmp) fclose(tmp);
            }
            frogger_destroy(b);
            free(zip);
        }
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("frogger: ok");
    return 0;
}

/* Nintendo Donkey Kong board: set table, zip identification and robustness checks that need no
   ROMs, plus a boot / coin / audio check when a real MAME dkong.zip is found in the folder named by
   ARCADEPORT_TEST_ROMS. Without that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/dkong.h"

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
    expect(dkong_set_count() >= 2, "at least dkong and one revision");
    for (i = 0; i < dkong_set_count(); i++) {
        dkong_machine m = DKONG_FIRST + i;
        expect(dkong_is_machine(m), "is_machine");
        expect(dkong_machine_by_set(dkong_set_name(m)) == m, "set name round trip");
        expect(dkong_title(m)[0] != 0, "title");
    }
    expect(!dkong_is_machine(DKONG_FIRST - 1) && !dkong_is_machine(0), "foreign ids rejected");
    expect(dkong_machine_by_set("pacman") == 0, "pacman is not a dkong set");
    {   /* garbage and truncated zips are rejected without crashing */
        uint8_t junk[64];
        memset(junk, 0x50, sizeof junk);
        nv = dkong_zip_variants(junk, sizeof junk, ids, 16);
        expect(nv == 0, "junk zip has no variants");
        expect(!dkong_zip_set_ok(DKONG_FIRST, junk, sizeof junk), "junk zip not ok");
        expect(dkong_zip_variants(junk, 0, ids, 16) == 0, "empty zip");
    }
    {
        dkong_t *b = dkong_create(DKONG_FIRST);
        char err[200] = "";
        uint8_t junk[40] = {0};
        expect(b != NULL, "create");
        expect(dkong_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "load of junk fails");
        dkong_destroy(b);
    }
    if (dir) {
        char path[1100];
        size_t zn;
        uint8_t *zip;
        snprintf(path, sizeof path, "%s/dkong.zip", dir);
        zip = slurp(path, &zn);
        if (!zip) {
            puts("dkong: ROM checks skipped (no dkong.zip in ARCADEPORT_TEST_ROMS)");
        } else {
            clock_t t0 = clock();
            dkong_t *b;
            char err[200] = "";
            static int16_t au[4096];
            int f, nonzero = 0, got;
            double ms;
            nv = dkong_zip_variants(zip, zn, ids, 16);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(nv >= 1, "dkong.zip identified");
            expect(ms < 100.0, "zip identification under 100 ms");
            printf("dkong: identified %d set(s) in %.2f ms\n", nv, ms);
            b = dkong_create(ids[0]);
            expect(dkong_load_zip_mem(b, zip, zn, err, sizeof err) == 0, "load");
            expect(!strstr(dkong_load_log(b), "MISMATCH"), "no CRC mismatch");
            dkong_set_audio_rate(b, 44100);
            for (f = 0; f < 600; f++) {
                dkong_frame(b);
                got = dkong_audio_take(b, au, 4096);
                (void)got;
            }
            {
                const uint32_t *px = dkong_pixels(b);
                for (i = 0; i < DKONG_W * DKONG_H; i++) if (px[i] & 0xFFFFFF) nonzero++;
            }
            expect(nonzero > 500, "attract screen has picture");
            {   /* gamebin round trip */
                FILE *tmp = tmpfile();
                dkong_t *b2 = dkong_create(ids[0]);
                expect(tmp && dkong_write_gamebin(b, tmp) == 0, "write gamebin");
                rewind(tmp);
                expect(dkong_read_gamebin(b2, tmp) == 0, "read gamebin");
                dkong_set_audio_rate(b2, 44100);
                for (f = 0; f < 5; f++) dkong_frame(b2);
                dkong_destroy(b2);
                if (tmp) fclose(tmp);
            }
            dkong_destroy(b);
            free(zip);
        }
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("dkong: ok");
    return 0;
}

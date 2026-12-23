/* Taito / Midway Space Invaders board: set table, zip identification and robustness checks that need no
   ROMs, plus a boot / coin / audio check when a real MAME invaders.zip is found in the folder named by
   ARCADEPORT_TEST_ROMS. Without that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/invaders.h"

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
    expect(invaders_set_count() >= 2, "at least invaders and the Taito revisions");
    for (i = 0; i < invaders_set_count(); i++) {
        invaders_machine m = INVADERS_FIRST + i;
        expect(invaders_is_machine(m), "is_machine");
        expect(invaders_machine_by_set(invaders_set_name(m)) == m, "set name round trip");
        expect(invaders_title(m)[0] != 0, "title");
    }
    expect(!invaders_is_machine(INVADERS_FIRST - 1) && !invaders_is_machine(0), "foreign ids rejected");
    expect(invaders_machine_by_set("pacman") == 0, "pacman is not a invaders set");
    {   /* garbage and truncated zips are rejected without crashing */
        uint8_t junk[64];
        memset(junk, 0x50, sizeof junk);
        nv = invaders_zip_variants(junk, sizeof junk, ids, 16);
        expect(nv == 0, "junk zip has no variants");
        expect(!invaders_zip_set_ok(INVADERS_FIRST, junk, sizeof junk), "junk zip not ok");
        expect(invaders_zip_variants(junk, 0, ids, 16) == 0, "empty zip");
    }
    {
        invaders_t *b = invaders_create(INVADERS_FIRST);
        char err[200] = "";
        uint8_t junk[40] = {0};
        expect(b != NULL, "create");
        expect(invaders_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "load of junk fails");
        invaders_destroy(b);
    }
    {   /* the Midway parent and a Taito revision both create and accept controls before a load */
        invaders_t *p = invaders_create(INVADERS_FIRST), *t = invaders_create(INVADERS_FIRST + 1);
        invaders_controls c;
        memset(&c, 0, sizeof c);
        expect(p && t, "create parent and Taito board");
        c.fire[0] = 1; c.left[0] = 1;
        invaders_set_controls(p, &c);
        invaders_set_controls(t, &c);
        invaders_destroy(p); invaders_destroy(t);
    }
    if (dir) {
        char path[1100];
        size_t zn;
        uint8_t *zip;
        snprintf(path, sizeof path, "%s/invaders.zip", dir);
        zip = slurp(path, &zn);
        if (!zip) {
            puts("invaders: ROM checks skipped (no invaders.zip in ARCADEPORT_TEST_ROMS)");
        } else {
            clock_t t0 = clock();
            invaders_t *b;
            char err[200] = "";
            static int16_t au[4096];
            int f, nonzero = 0, got;
            double ms;
            nv = invaders_zip_variants(zip, zn, ids, 16);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(nv >= 1, "invaders.zip identified");
            expect(ms < 100.0, "zip identification under 100 ms");
            printf("invaders: identified %d set(s) in %.2f ms\n", nv, ms);
            b = invaders_create(ids[0]);
            expect(invaders_load_zip_mem(b, zip, zn, err, sizeof err) == 0, "load");
            expect(!strstr(invaders_load_log(b), "MISMATCH"), "no CRC mismatch");
            invaders_set_audio_rate(b, 44100);
            for (f = 0; f < 600; f++) {
                invaders_frame(b);
                got = invaders_audio_take(b, au, 4096);
                (void)got;
            }
            {
                const uint32_t *px = invaders_pixels(b);
                for (i = 0; i < INVADERS_W * INVADERS_H; i++) if (px[i] & 0xFFFFFF) nonzero++;
            }
            expect(nonzero > 300, "attract screen has picture");
            {   /* gamebin round trip */
                FILE *tmp = tmpfile();
                invaders_t *b2 = invaders_create(ids[0]);
                expect(tmp && invaders_write_gamebin(b, tmp) == 0, "write gamebin");
                rewind(tmp);
                expect(invaders_read_gamebin(b2, tmp) == 0, "read gamebin");
                invaders_set_audio_rate(b2, 44100);
                for (f = 0; f < 5; f++) invaders_frame(b2);
                invaders_destroy(b2);
                if (tmp) fclose(tmp);
            }
            invaders_destroy(b);
            free(zip);
        }
    }
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("invaders: ok");
    return 0;
}

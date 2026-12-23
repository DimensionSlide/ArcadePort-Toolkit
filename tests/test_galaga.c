/* Namco Galaga / Dig Dug triple-Z80 board: synthetic checks that need no ROMs,
   plus board boot, input and audio checks that run when real MAME zips are
   found in the folder named by ARCADEPORT_TEST_ROMS (galaga.zip, digdug.zip).
   Without that variable the ROM-based checks are skipped; nothing here
   contains ROM data. */
#include "arcadeport/boards/galaga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int failures;
static void expect(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    long s;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    s = ftell(f);
    rewind(f);
    b = (uint8_t *)malloc((size_t)s);
    if (!b || fread(b, 1, (size_t)s, f) != (size_t)s) { fclose(f); free(b); return NULL; }
    fclose(f);
    *n = (size_t)s;
    return b;
}

static int has_set(const int *ids, int n, const char *set) {
    int i;
    for (i = 0; i < n; i++) if (strcmp(galaga_set_name(ids[i]), set) == 0) return 1;
    return 0;
}

static int lit_pixels(const uint32_t *px, int *colours) {
    int i, k, nb = 0, nc = 0;
    unsigned col[32];
    for (i = 0; i < GALAGA_W * GALAGA_H; i++) {
        int seen = 0;
        if (px[i] & 0xffffff) nb++;
        for (k = 0; k < nc; k++) if (col[k] == px[i]) { seen = 1; break; }
        if (!seen && nc < 32) col[nc++] = px[i];
    }
    *colours = nc;
    return nb;
}

static unsigned long hash_pixels(const uint32_t *px) {
    unsigned long h = 1469598103UL;
    int i;
    for (i = 0; i < GALAGA_W * GALAGA_H; i++) h = (h ^ px[i]) * 16777619UL;
    return h;
}

/* Boots a set: coin at coin_f, start at start_f, runs to end_f. */
static void boot_check(const uint8_t *zip, size_t zn, const char *set, int coin_f, int start_f, int end_f) {
    char what[160], err[200] = "";
    int id = galaga_machine_by_set(set), f, nc = 0, nb, pk = 0, clipped = 0, total = 0, cred_after_coin = -1, cred_after_start = -1;
    static int16_t buf[4096];
    galaga_controls c;
    galaga_t *b;
    snprintf(what, sizeof what, "%s: machine id known", set);
    expect(id >= GALAGA_FIRST && galaga_is_machine(id), what);
    if (!id) return;
    b = galaga_create(id);
    snprintf(what, sizeof what, "%s: ROMs load and every CRC-32 matches", set);
    expect(b && galaga_load_zip_mem(b, zip, zn, err, sizeof err) == 0 && !strstr(galaga_load_log(b), "MISMATCH"), what);
    if (!b) return;
    memset(&c, 0, sizeof c);
    for (f = 0; f < end_f; f++) {
        int n, i;
        c.coin[0] = f >= coin_f && f < coin_f + 4;
        c.start[0] = f >= start_f && f < start_f + 4;
        galaga_set_controls(b, &c);
        galaga_frame(b);
        n = galaga_audio_avail(b);
        if (n > 4096) n = 4096;
        n = galaga_audio_take(b, buf, n);
        for (i = 0; i < n; i++) {
            int v = buf[i] < 0 ? -buf[i] : buf[i];
            if (v > pk) pk = v;
            if (v >= 32767) clipped++;
        }
        total += n;
        if (f == start_f - 2) cred_after_coin = galaga_credits(b);
        if (f == start_f + 20) cred_after_start = galaga_credits(b);
    }
    nb = lit_pixels(galaga_pixels(b), &nc);
    snprintf(what, sizeof what, "%s: picture is not blank (%d lit pixels)", set, nb);
    expect(nb >= 500, what);
    snprintf(what, sizeof what, "%s: picture uses at least 6 colours (%d)", set, nc);
    expect(nc >= 6, what);
    snprintf(what, sizeof what, "%s: audio is audible (peak %d)", set, pk);
    expect(pk > 1500 && total > 10000, what);
    snprintf(what, sizeof what, "%s: audio does not clip", set);
    expect(clipped == 0, what);
    snprintf(what, sizeof what, "%s: the coin gives 1 credit (%d) and start uses it (%d)", set, cred_after_coin, cred_after_start);
    expect(cred_after_coin == 1 && cred_after_start == 0, what);
    galaga_destroy(b);
}

/* Two identical runs must give the same picture (the board is deterministic). */
static void determinism_check(const uint8_t *zip, size_t zn, const char *set) {
    char err[200];
    unsigned long h[2];
    int r, f;
    for (r = 0; r < 2; r++) {
        galaga_t *b = galaga_create(galaga_machine_by_set(set));
        galaga_controls c;
        memset(&c, 0, sizeof c);
        galaga_load_zip_mem(b, zip, zn, err, sizeof err);
        for (f = 0; f < 700; f++) {
            c.coin[0] = f == 650;
            galaga_set_controls(b, &c);
            galaga_frame(b);
            galaga_audio_drop(b, 0);
        }
        h[r] = hash_pixels(galaga_pixels(b));
        galaga_destroy(b);
    }
    expect(h[0] == h[1], "two identical runs give the same picture");
}

int main(void) {
    int n, i;
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");

    /* Set table */
    n = galaga_set_count();
    expect(n >= 8 && n <= 32, "set table has 8..32 sets");
    expect(galaga_machine_by_set("galaga") >= GALAGA_FIRST && galaga_machine_by_set("digdug") >= GALAGA_FIRST,
           "galaga and digdug are known sets");
    expect(galaga_machine_by_set("pacman") == 0 && galaga_machine_by_set(NULL) == 0, "unknown set names give 0");
    expect(!galaga_is_digdug(galaga_machine_by_set("galaga")) && galaga_is_digdug(galaga_machine_by_set("digdug")),
           "Dig Dug is told apart from Galaga");
    expect(galaga_is_machine(GALAGA_FIRST) && !galaga_is_machine(64) && !galaga_is_machine(GALAGA_FIRST + n), "machine id range");
    for (i = 0; i < n; i++) {
        if (!galaga_set_name(GALAGA_FIRST + i)[0] || !galaga_title(GALAGA_FIRST + i)[0]) { expect(0, "every set has a name and title"); break; }
    }

    /* Zip identification on junk */
    {
        uint8_t junk[64] = {1, 2, 3};
        int ids[8];
        expect(galaga_zip_variants(junk, sizeof junk, ids, 8) == 0, "junk is not a zip: no variants");
        expect(galaga_zip_variants(NULL, 0, ids, 8) == 0, "NULL zip: no variants");
    }

    /* Loading junk fails cleanly */
    {
        uint8_t junk[64] = {1, 2, 3};
        char err[200] = "";
        galaga_t *b = galaga_create(galaga_machine_by_set("galaga"));
        expect(b && galaga_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0 && err[0], "loading junk fails with a message");
        galaga_destroy(b);
    }

    /* Real-ROM checks */
    if (!dir || !dir[0]) {
        printf("galaga tests: ARCADEPORT_TEST_ROMS not set, ROM-based checks skipped\n");
    } else {
        char path[1100];
        size_t zn = 0;
        uint8_t *zip;
        int ids[32], nv, k;
        clock_t t0;
        double ms;
        snprintf(path, sizeof path, "%s/galaga.zip", dir);
        zip = slurp(path, &zn);
        if (zip) {
            t0 = clock();
            nv = galaga_zip_variants(zip, zn, ids, 32);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(has_set(ids, nv, "galaga") && has_set(ids, nv, "galagao") && has_set(ids, nv, "galagamw") &&
                   has_set(ids, nv, "galagamk") && has_set(ids, nv, "galagamf") && !has_set(ids, nv, "digdug"),
                   "galaga.zip: Galaga family sets found");
            expect(ms < 20.0, "galaga.zip: Central Directory identification under 20 ms");
            for (k = 0; k < nv; k++) boot_check(zip, zn, galaga_set_name(ids[k]), 1000, 1100, 1180);
            determinism_check(zip, zn, "galaga");
            free(zip);
        } else printf("galaga tests: galaga.zip not found, skipped\n");
        snprintf(path, sizeof path, "%s/digdug.zip", dir);
        zip = slurp(path, &zn);
        if (zip) {
            t0 = clock();
            nv = galaga_zip_variants(zip, zn, ids, 32);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(has_set(ids, nv, "digdug") && has_set(ids, nv, "digdug1") && has_set(ids, nv, "digdugat") && !has_set(ids, nv, "galaga"),
                   "digdug.zip: Dig Dug family sets found");
            expect(ms < 20.0, "digdug.zip: Central Directory identification under 20 ms");
            for (k = 0; k < nv; k++) boot_check(zip, zn, galaga_set_name(ids[k]), 730, 800, 880);
            determinism_check(zip, zn, "digdug");
            free(zip);
        } else printf("galaga tests: digdug.zip not found, skipped\n");
    }
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("galaga tests: ok\n");
    return 0;
}

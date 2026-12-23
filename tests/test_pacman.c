/* Namco Pac-Man board and WSG audio: synthetic tests that need no ROMs, plus
   board boot / audio sanity checks that run when real MAME zips are found in
   the folder named by ARCADEPORT_TEST_ROMS (puckman.zip, mspacman.zip). Without
   that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/pacman.h"
#include "arcadeport/namco_wsg.h"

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

static int peak_of(const int16_t *s, int n, int *clipped) {
    int i, pk = 0;
    for (i = 0; i < n; i++) {
        int v = s[i] < 0 ? -s[i] : s[i];
        if (v > pk) pk = v;
        if (v >= 32767 && clipped) (*clipped)++;
    }
    return pk;
}

/* Square wave in waveform 0 of a synthetic PROM, voice 0 at a fixed pitch. */
static int wsg_peak(int volume, int enable) {
    static int16_t buf[20000];
    uint8_t prom[256];
    namco_wsg *w = namco_wsg_create(3, 44100);
    int i, n, pk;
    for (i = 0; i < 256; i++) prom[i] = (uint8_t)((i & 31) < 16 ? 15 : 0);
    namco_wsg_set_waves(w, prom);
    namco_wsg_enable(w, enable);
    namco_wsg_write(w, 0x05, 0);
    namco_wsg_write(w, 0x11, 0x0);
    namco_wsg_write(w, 0x12, 0x0);
    namco_wsg_write(w, 0x13, 0x8);
    namco_wsg_write(w, 0x14, 0x0);
    namco_wsg_write(w, 0x15, (uint8_t)volume);
    namco_wsg_run(w, NAMCO_WSG_RATE / 10);
    n = namco_wsg_avail(w);
    if (n > 20000) n = 20000;
    n = namco_wsg_take(w, buf, n);
    pk = peak_of(buf, n, NULL);
    expect(n > 4000 && n < 4800, "WSG: 0.1 s of ticks gives about 4410 samples at 44.1 kHz");
    namco_wsg_destroy(w);
    return pk;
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
    for (i = 0; i < n; i++) if (strcmp(pacman_set_name(ids[i]), set) == 0) return 1;
    return 0;
}

/* Boots a set, inserts a coin at frame 500, presses start at 600, runs to 800. */
static void boot_check(const uint8_t *zip, size_t zn, const char *set, int min_pixels) {
    char what[160], err[200] = "";
    int id = pacman_machine_by_set(set), f, nb = 0, nc = 0, i, k, total = 0, pk = 0, clipped = 0;
    unsigned col[32];
    static int16_t buf[4096];
    pacman_controls c;
    pacman_t *b;
    const uint32_t *px;
    snprintf(what, sizeof what, "%s: machine id known", set);
    expect(id >= PACMAN_FIRST && pacman_is_machine(id), what);
    if (!id) return;
    b = pacman_create(id);
    snprintf(what, sizeof what, "%s: ROMs load and every CRC-32 matches", set);
    expect(b && pacman_load_zip_mem(b, zip, zn, err, sizeof err) == 0 && !strstr(pacman_load_log(b), "MISMATCH"), what);
    memset(&c, 0, sizeof c);
    for (f = 0; f < 800; f++) {
        int n;
        c.coin[0] = f >= 500 && f < 503;
        c.start[0] = f >= 600 && f < 603;
        pacman_set_controls(b, &c);
        pacman_frame(b);
        n = pacman_audio_avail(b);
        if (n > 4096) n = 4096;
        n = pacman_audio_take(b, buf, n);
        if (f >= 500) { int p = peak_of(buf, n, &clipped); if (p > pk) pk = p; total += n; }
    }
    px = pacman_pixels(b);
    for (i = 0; i < PACMAN_W * PACMAN_H; i++) {
        int seen = 0;
        if (px[i] & 0xffffff) nb++;
        for (k = 0; k < nc; k++) if (col[k] == px[i]) { seen = 1; break; }
        if (!seen && nc < 32) col[nc++] = px[i];
    }
    snprintf(what, sizeof what, "%s: maze/attract picture is not blank (%d lit pixels)", set, nb);
    expect(nb >= min_pixels, what);
    snprintf(what, sizeof what, "%s: picture uses at least 6 colours (%d)", set, nc);
    expect(nc >= 6, what);
    snprintf(what, sizeof what, "%s: coin chime / start jingle is audible (peak %d)", set, pk);
    expect(pk > 1500 && total > 10000, what);
    snprintf(what, sizeof what, "%s: audio does not clip", set);
    expect(clipped == 0, what);
    pacman_destroy(b);
}

int main(void) {
    int n, i;
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");

    /* Set table */
    n = pacman_set_count();
    expect(n >= 40 && n <= 64, "set table has 40..64 sets");
    expect(pacman_machine_by_set("pacman") >= PACMAN_FIRST && pacman_machine_by_set("puckman") >= PACMAN_FIRST &&
           pacman_machine_by_set("mspacman") >= PACMAN_FIRST, "pacman, puckman and mspacman are known sets");
    expect(pacman_machine_by_set("dino") == 0 && pacman_machine_by_set(NULL) == 0, "unknown set names give 0");
    expect(pacman_is_mspacman_board(pacman_machine_by_set("mspacman")) && !pacman_is_mspacman_board(pacman_machine_by_set("pacman")),
           "Ms. Pac-Man aux board only on the Ms. Pac-Man family");
    for (i = 0; i < n; i++) {
        const char *s = pacman_set_name(PACMAN_FIRST + i), *p = pacman_parent_name(PACMAN_FIRST + i);
        if (!s[0] || !pacman_title(PACMAN_FIRST + i)[0]) { expect(0, "every set has a name and title"); break; }
        if (p[0] && !pacman_machine_by_set(p) && strcmp(p, "puckman") && strcmp(p, "mspacman")) {
            /* parents may live outside the table (they are only labels) */
        }
    }

    /* Zip identification on junk and on a zip without our files */
    {
        uint8_t junk[64] = {1, 2, 3};
        int ids[8];
        expect(pacman_zip_variants(junk, sizeof junk, ids, 8) == 0, "junk is not a zip: no variants");
        expect(pacman_zip_variants(NULL, 0, ids, 8) == 0, "NULL zip: no variants");
    }

    /* WSG audio, synthetic waveform */
    {
        int loud = wsg_peak(15, 1), half = wsg_peak(7, 1);
        expect(loud > 2000 && loud < 32000, "WSG: full volume square wave is audible and not clipped");
        expect(half > loud / 3 && half < loud, "WSG: half volume is quieter");
        expect(wsg_peak(0, 1) == 0, "WSG: volume 0 is silent");
        expect(wsg_peak(15, 0) == 0, "WSG: sound disabled is silent");
    }

    /* Real-ROM checks */
    if (!dir || !dir[0]) {
        printf("pacman tests: ARCADEPORT_TEST_ROMS not set, ROM-based checks skipped\n");
    } else {
        char path[1100];
        size_t zn = 0;
        uint8_t *zip;
        int ids[96], nv;
        clock_t t0;
        double ms;
        snprintf(path, sizeof path, "%s/puckman.zip", dir);
        zip = slurp(path, &zn);
        if (zip) {
            t0 = clock();
            nv = pacman_zip_variants(zip, zn, ids, 96);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(has_set(ids, nv, "pacman") && has_set(ids, nv, "puckman") && has_set(ids, nv, "puckmanb") &&
                   has_set(ids, nv, "pacmanf") && !has_set(ids, nv, "mspacman"), "puckman.zip: Pac-Man family sets found");
            expect(ms < 20.0, "puckman.zip: Central Directory identification under 20 ms");
            boot_check(zip, zn, "pacman", 5000);
            boot_check(zip, zn, "puckman", 2000);
            free(zip);
        } else printf("pacman tests: puckman.zip not found, skipped\n");
        snprintf(path, sizeof path, "%s/mspacman.zip", dir);
        zip = slurp(path, &zn);
        if (zip) {
            t0 = clock();
            nv = pacman_zip_variants(zip, zn, ids, 96);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(has_set(ids, nv, "mspacman") && has_set(ids, nv, "mspacmnf") && has_set(ids, nv, "mspacmab"),
                   "mspacman.zip: Ms. Pac-Man family sets found");
            expect(ms < 20.0, "mspacman.zip: Central Directory identification under 20 ms");
            boot_check(zip, zn, "mspacman", 5000);
            free(zip);
        } else printf("pacman tests: mspacman.zip not found, skipped\n");
    }
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("pacman tests: ok\n");
    return 0;
}

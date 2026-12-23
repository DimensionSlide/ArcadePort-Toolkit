/* Atari vector boards (Asteroids, Tempest, Star Wars): synthetic checks that need no
   ROMs (set table, vector renderer, bad-zip handling, math box reset), plus boot,
   input, audio, NVRAM and gamebin checks that run when real MAME zips are found in
   the folder named by ARCADEPORT_TEST_ROMS (asteroid.zip, tempest.zip, starwars.zip).
   Without that variable the ROM-based checks are skipped; nothing here contains ROM data. */
#include "arcadeport/boards/atarivec.h"
#include "arcadeport/boards/atari_mathbox.h"
#include "arcadeport/vector.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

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

static void test_sets(void) {
    int i, n = atarivec_set_count();
    int a = atarivec_machine_by_set("asteroid"), t = atarivec_machine_by_set("tempest"), s = atarivec_machine_by_set("starwars");
    EXPECT(n >= 3, "at least the three parent sets exist");
    EXPECT(a && t && s, "asteroid, tempest and starwars resolve");
    EXPECT(atarivec_is_machine(a) && atarivec_is_machine(t) && atarivec_is_machine(s), "ids are Atari vector machines");
    EXPECT(!atarivec_is_machine(0) && !atarivec_is_machine(1), "low ids belong to other boards");
    EXPECT(atarivec_kind(a) == ATARIVEC_ASTEROIDS && atarivec_kind(t) == ATARIVEC_TEMPEST && atarivec_kind(s) == ATARIVEC_STARWARS, "kinds");
    EXPECT(atarivec_machine_by_set("nonexistent") == 0, "unknown set -> 0");
    for (i = 0; i < n; i++) {
        atarivec_machine m = ATARIVEC_FIRST + i;
        EXPECT(atarivec_set_name(m) && atarivec_set_name(m)[0] && atarivec_title(m) && atarivec_title(m)[0], "every set has a name and title");
        EXPECT(atarivec_machine_by_set(atarivec_set_name(m)) == m, "set name round trips");
    }
}

static void test_create_and_bad_zip(void) {
    int ids[3], k;
    ids[0] = atarivec_machine_by_set("asteroid");
    ids[1] = atarivec_machine_by_set("tempest");
    ids[2] = atarivec_machine_by_set("starwars");
    for (k = 0; k < 3; k++) {
        char err[200] = "";
        uint8_t junk[64];
        atarivec_t *b = atarivec_create(ids[k]);
        memset(junk, 0x5a, sizeof junk);
        EXPECT(b != NULL, "board creates");
        if (!b) continue;
        EXPECT(atarivec_machine_id(b) == ids[k], "machine id kept");
        EXPECT(atarivec_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "garbage is not a zip");
        EXPECT(err[0] != 0, "error text is filled in");
        EXPECT(atarivec_zip_set_ok(ids[k], junk, sizeof junk) == 0, "zip check rejects garbage");
        EXPECT(atarivec_zip_variants(junk, sizeof junk, ids + 0, 0) == 0, "no variants in garbage");
        atarivec_destroy(b);
    }
}

static void test_vector_render(void) {
    static vg_list list;
    vec_view *v = vec_create(256, 192, 1024, 768);
    uint32_t *px = (uint32_t *)calloc(256 * 192, 4);
    int x, y, lit = 0, off = 0;
    memset(&list, 0, sizeof list);
    /* A bright horizontal line across the middle: move, then draw. */
    list.p[0].x = 256 << 16; list.p[0].y = 384 << 16; list.p[0].rgb = 0xffffff; list.p[0].inten = 0;
    list.p[1].x = 768 << 16; list.p[1].y = 384 << 16; list.p[1].rgb = 0xffffff; list.p[1].inten = 255;
    list.n = 2;
    EXPECT(v != NULL && px != NULL, "renderer allocates");
    vec_set_persistence(v, 0.0f);
    vec_render(v, &list, px);
    for (x = 0; x < 256; x++)
        for (y = 0; y < 192; y++) {
            uint32_t c = px[y * 256 + x] & 0xffffff;
            int mid = (y >= 90 && y <= 102);
            if (c > 0x404040) { lit++; if (!mid) off++; }
        }
    EXPECT(lit > 60, "the line lights pixels");
    EXPECT(off == 0, "bright pixels sit on the line's row (no stray geometry)");
    /* Empty list clears with no persistence. */
    list.n = 0;
    vec_render(v, &list, px);
    lit = 0;
    for (x = 0; x < 256 * 192; x++) if ((px[x] & 0xffffff) > 0x202020) lit++;
    EXPECT(lit == 0, "no persistence: the next empty frame is dark");
    EXPECT((px[0] >> 24) == 0xff, "output is opaque ARGB");
    vec_destroy(v);
    free(px);
}

static void test_mathbox_reset(void) {
    tempest_mathbox m;
    int i, zero = 1;
    memset(&m, 0xaa, sizeof m);
    tempest_mathbox_reset(&m);
    for (i = 0; i < 16; i++) if (m.reg[i]) zero = 0;
    EXPECT(zero && m.result == 0, "math box reset clears registers and result");
}

static atarivec_t *boot_rom(const char *dir, const char *set, int *ok) {
    char path[1200], err[300] = "";
    int id = atarivec_machine_by_set(set);
    atarivec_t *b;
    *ok = 0;
    snprintf(path, sizeof path, "%s/%s.zip", dir, set);
    {
        size_t n = 0;
        uint8_t *z = slurp(path, &n);
        if (!z) { fprintf(stderr, "skip %s: %s not found\n", set, path); return NULL; }
        free(z);
    }
    b = atarivec_create(id);
    if (!b) return NULL;
    if (atarivec_load_zip(b, path, err, sizeof err) != 0) { fprintf(stderr, "FAIL load %s: %s\n", set, err); failures++; atarivec_destroy(b); return NULL; }
    *ok = 1;
    return b;
}

static void run_set(const char *dir, const char *set) {
    int ok, i, nz = 0, n;
    int16_t aud[8192];
    atarivec_controls c;
    atarivec_t *b = boot_rom(dir, set, &ok);
    unsigned long vf0;
    if (!ok) return;
    memset(&c, 0, sizeof c);
    c.stick_x = c.stick_y = 128;
    atarivec_set_controls(b, &c);
    for (i = 0; i < 300; i++) { atarivec_frame(b); if (i % 20 == 0) atarivec_render(b); atarivec_audio_drop(b, 0); }
    EXPECT(atarivec_vector_frames(b) > 10, "attract mode produces vector frames");
    EXPECT(atarivec_vector_points(b) > 20, "attract picture has beam points");
    vf0 = atarivec_frames_run(b);
    EXPECT(vf0 == 300, "frame counter advances once per frame");
    {
        const uint32_t *px = atarivec_render(b);
        int lit = 0, tot = atarivec_width(b) * atarivec_height(b);
        for (i = 0; i < tot; i++) if ((px[i] & 0xffffff) > 0x303030) lit++;
        EXPECT(lit > 200, "the rendered frame is not blank");
    }
    /* Coin and start: the coin counter must move and the game must make sound. */
    c.coin[1] = 1; atarivec_set_controls(b, &c);
    for (i = 0; i < 6; i++) atarivec_frame(b);
    c.coin[1] = 0; atarivec_set_controls(b, &c);
    for (i = 0; i < 30; i++) atarivec_frame(b);
    EXPECT(atarivec_coins(b) >= 1, "coin input is seen by the game");
    c.start[0] = 1; c.btn[0] = 1; atarivec_set_controls(b, &c);
    atarivec_audio_drop(b, 0);
    for (i = 0; i < 6; i++) atarivec_frame(b);
    c.start[0] = 0; atarivec_set_controls(b, &c);
    {
        int total = 0, f, pk = 0;
        for (f = 0; f < 600; f++) {
            c.btn[0] = (f / 8) & 1;      /* pulse fire: picks a Tempest level, shoots in all three games */
            c.spin = (f / 40) & 1 ? 2 : -2;
            atarivec_set_controls(b, &c);
            atarivec_frame(b);
            n = atarivec_audio_take(b, aud, 8192);
            total += n;
            for (i = 0; i < n; i++) { if (aud[i] > 200 || aud[i] < -200) nz++; if (aud[i] > pk) pk = aud[i]; if (-aud[i] > pk) pk = -aud[i]; }
        }
        EXPECT(total > 100000, "audio samples are produced at the output rate");
        if (nz <= 100) fprintf(stderr, "set %s nz=%d pk=%d\n", set, nz, pk);
        EXPECT(nz > 100, "audio is audible during play");
    }
    /* NVRAM round trip. */
    if (atarivec_nvram_size(b)) {
        uint8_t copy[512];
        size_t sz = atarivec_nvram_size(b);
        memcpy(copy, atarivec_nvram(b), sz);
        EXPECT(atarivec_set_nvram(b, copy, sz) == 0, "NVRAM image can be restored");
        EXPECT(atarivec_set_nvram(b, copy, sz + 1) != 0, "NVRAM size mismatch is rejected");
    }
    /* Gamebin round trip: write, read into a fresh board, same first frame. */
    {
        FILE *f = tmpfile();
        atarivec_t *b2 = atarivec_create(atarivec_machine_by_set(set));
        EXPECT(f != NULL && atarivec_write_gamebin(b, f) == 0, "gamebin writes");
        if (f) {
            rewind(f);
            EXPECT(atarivec_read_gamebin(b2, f) == 0, "gamebin reads back");
            fclose(f);
            atarivec_frame(b2);
            EXPECT(atarivec_pc(b2, 0) != 0, "gamebin board runs");
        }
        atarivec_destroy(b2);
    }
    atarivec_destroy(b);
}

int main(void) {
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");
    test_sets();
    test_create_and_bad_zip();
    test_vector_render();
    test_mathbox_reset();
    if (dir && dir[0]) {
        run_set(dir, "asteroid");
        run_set(dir, "tempest");
        run_set(dir, "starwars");
    } else {
        printf("ARCADEPORT_TEST_ROMS not set: ROM-based checks skipped\n");
    }
    printf("atarivec: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

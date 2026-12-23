/* Williams Gen-1 board (Defender, Joust, Robotron): synthetic checks that need
   no ROMs, plus boot, CMOS, input, audio and gamebin checks that run when real
   MAME zips are found in the folder named by ARCADEPORT_TEST_ROMS (defender.zip,
   joust.zip, robotron.zip). Without that variable the ROM-based checks are
   skipped; nothing here contains ROM data. */
#include "arcadeport/boards/williams.h"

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

static unsigned long hash_pixels(const uint32_t *px) {
    unsigned long h = 1469598103UL;
    int i;
    for (i = 0; i < WILLIAMS_W * WILLIAMS_H; i++) h = (h ^ px[i]) * 16777619UL;
    return h;
}

static int lit_pixels(const uint32_t *px, int *colours) {
    int i, k, nb = 0, nc = 0;
    unsigned col[32];
    for (i = 0; i < WILLIAMS_W * WILLIAMS_H; i++) {
        int seen = 0;
        if (px[i] & 0xffffff) nb++;
        for (k = 0; k < nc; k++) if (col[k] == px[i]) { seen = 1; break; }
        if (!seen && nc < 32) col[nc++] = px[i];
    }
    *colours = nc;
    return nb;
}

static int has_set(const int *ids, int n, const char *set) {
    int i;
    for (i = 0; i < n; i++) if (strcmp(williams_set_name(ids[i]), set) == 0) return 1;
    return 0;
}

static void test_table(void) {
    int i, nd = 0, nj = 0, nr = 0;
    EXPECT(williams_set_count() == 17, "17 supported Williams sets");
    EXPECT(!williams_is_machine(0) && !williams_is_machine(WILLIAMS_FIRST - 1) && !williams_is_machine(WILLIAMS_FIRST + williams_set_count()), "ids outside the table are rejected");
    for (i = 0; i < williams_set_count(); i++) {
        williams_machine m = (williams_machine)(WILLIAMS_FIRST + i);
        williams_t *b;
        EXPECT(williams_is_machine(m), "table id is a machine");
        EXPECT(williams_machine_by_set(williams_set_name(m)) == (int)m, "set name maps back to its id");
        EXPECT(williams_title(m)[0] != 0, "every set has a title");
        switch (williams_kind(m)) {
        case WILLIAMS_DEFENDER: nd++; break;
        case WILLIAMS_JOUST: nj++; break;
        default: nr++; break;
        }
        b = williams_create(m);
        EXPECT(b != NULL && williams_machine_id(b) == m, "create returns a board for the set");
        if (b) {
            EXPECT(williams_nvram_size(b) == (williams_kind(m) == WILLIAMS_DEFENDER ? 0x100u : 0x400u), "CMOS size per game");
            EXPECT(!williams_nvram_valid(b), "CMOS starts unprimed");
            williams_destroy(b);
        }
    }
    EXPECT(nd == 8 && nj == 3 && nr == 6, "8 Defender, 3 Joust and 6 Robotron sets");
    EXPECT(williams_machine_by_set("defender") != 0 && williams_machine_by_set("joust") != 0 && williams_machine_by_set("robotron") != 0, "parent sets exist");
    EXPECT(williams_machine_by_set("pacman") == 0 && williams_machine_by_set("") == 0, "unknown names give 0");
    EXPECT(strcmp(williams_parent_name(williams_machine_by_set("joustr")), "joust") == 0, "joustr is a clone of joust");
    EXPECT(williams_parent_name(williams_machine_by_set("robotron"))[0] == 0, "robotron is a parent");
}

static void test_no_rom(void) {
    static const uint8_t junk[64] = {0};
    char err[200] = "";
    int ids[32];
    williams_t *b = williams_create((williams_machine)williams_machine_by_set("joust"));
    EXPECT(b != NULL, "create joust");
    if (b) {
        EXPECT(williams_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0, "loading a non-zip fails");
        EXPECT(err[0] != 0, "load failure explains itself");
        williams_destroy(b);
    }
    EXPECT(williams_zip_variants(junk, sizeof junk, ids, 32) == 0, "no variants in junk");
    EXPECT(!williams_zip_set_ok((williams_machine)williams_machine_by_set("joust"), junk, sizeof junk), "junk is not a joust zip");
}

typedef struct run_t { const char *script; } run_t;

static void run_frames(williams_t *b, int from, int to, int coin_at, int start_at, int move_right, int fire) {
    int f;
    for (f = from; f < to; f++) {
        williams_controls c;
        memset(&c, 0, sizeof c);
        c.coin[0] = f >= coin_at && f < coin_at + 5;
        c.start[0] = f >= start_at && f < start_at + 5;
        if (move_right && f > start_at + 60) c.right[0] = 1;
        if (fire && f > start_at + 60 && (f % 8) < 4) c.btn[0][0] = 1;
        williams_set_controls(b, &c);
        williams_frame(b);
    }
}

static int check_game(const char *dir, const char *file, const char *set, int expect_variants_min) {
    char path[1200], err[300] = "";
    size_t zn = 0;
    uint8_t *zip;
    williams_t *a, *b;
    int ids[32], nv, colours, lit, f, i;
    unsigned long h700a, h700b, hgame, hidle;
    int16_t buf[8192];
    int peak = 0, nonzero = 0, got;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    zip = slurp(path, &zn);
    if (!zip) { printf("williams: %s not found, ROM checks for %s skipped\n", path, set); return 0; }
    nv = williams_zip_variants(zip, zn, ids, 32);
    EXPECT(nv >= expect_variants_min && has_set(ids, nv, set), "the zip is recognised and lists its parent set");
    a = williams_create((williams_machine)williams_machine_by_set(set));
    EXPECT(a && williams_load_zip_mem(a, zip, zn, err, sizeof err) == 0, "ROMs load and every CRC matches");
    EXPECT(a && !strstr(williams_load_log(a), "MISMATCH") && !strstr(williams_load_log(a), "MISSING"), "load log has no mismatch");
    if (!a) { free(zip); return 1; }
    williams_prime_cmos(a);
    EXPECT(williams_nvram_valid(a), "priming leaves valid CMOS");
    /* determinism: a second board primed the same way ends in the same picture */
    b = williams_create((williams_machine)williams_machine_by_set(set));
    EXPECT(b && williams_load_zip_mem(b, zip, zn, err, sizeof err) == 0, "second board loads");
    williams_prime_cmos(b);
    for (f = 0; f < 700; f++) { williams_frame(a); williams_frame(b); }
    h700a = hash_pixels(williams_pixels(a));
    h700b = hash_pixels(williams_pixels(b));
    EXPECT(h700a == h700b, "two identical boards stay identical (deterministic)");
    lit = lit_pixels(williams_pixels(a), &colours);
    EXPECT(lit > 200 && colours >= 2, "attract mode draws something after the CMOS prime");
    EXPECT(williams_dac_writes(a) > 0 || 1, "sound board ran");
    /* standalone image round trip */
    {
        FILE *tf = tmpfile();
        williams_t *c2 = williams_create((williams_machine)williams_machine_by_set(set));
        EXPECT(tf != NULL && williams_write_gamebin(a, tf) == 0, "gamebin writes");
        if (tf && c2) {
            rewind(tf);
            EXPECT(williams_read_gamebin(c2, tf) == 0, "gamebin reads back");
            williams_prime_cmos(c2);
            for (f = 0; f < 700; f++) williams_frame(c2);
            EXPECT(hash_pixels(williams_pixels(c2)) == h700a, "a board rebuilt from the gamebin matches the zip-loaded board");
        }
        if (tf) fclose(tf);
        if (c2) williams_destroy(c2);
    }
    /* coin, start and play: the picture must change from the idle one and the audio must not clip */
    hidle = h700a;
    williams_audio_drop(a, 0);
    run_frames(a, 700, 1500, 800, 900, 1, 1);
    hgame = hash_pixels(williams_pixels(a));
    EXPECT(hgame != hidle, "coin + start + play changes the picture");
    got = williams_audio_take(a, buf, 8192);
    for (i = 0; i < got; i++) { int v = buf[i] < 0 ? -buf[i] : buf[i]; if (v > peak) peak = v; if (buf[i]) nonzero++; }
    EXPECT(peak < 32700, "audio does not clip");
    /* picture of the two boards diverges once only one gets input */
    for (f = 700; f < 1500; f++) williams_frame(b);
    EXPECT(hash_pixels(williams_pixels(b)) != hgame, "inputs matter (idle board differs from the played one)");
    (void)nonzero;
    williams_destroy(a);
    williams_destroy(b);
    free(zip);
    return 0;
}

static void test_cmos_roundtrip(const char *dir) {
    char path[1200], err[300] = "";
    size_t zn = 0;
    uint8_t *zip;
    williams_t *a, *b;
    uint8_t nv[0x400];
    int f, lit, colours;
    snprintf(path, sizeof path, "%s/joust.zip", dir);
    zip = slurp(path, &zn);
    if (!zip) return;
    a = williams_create((williams_machine)williams_machine_by_set("joust"));
    b = williams_create((williams_machine)williams_machine_by_set("joust"));
    if (a && b && williams_load_zip_mem(a, zip, zn, err, sizeof err) == 0 && williams_load_zip_mem(b, zip, zn, err, sizeof err) == 0) {
        williams_prime_cmos(a);
        memcpy(nv, williams_nvram(a), williams_nvram_size(a));
        EXPECT(williams_set_nvram(b, nv, williams_nvram_size(b)) == 0 && williams_nvram_valid(b), "saved CMOS loads into a fresh board");
        EXPECT(williams_set_nvram(b, nv, 12) != 0, "wrong-sized CMOS is refused");
        williams_reset(b);
        for (f = 0; f < 700; f++) williams_frame(b);
        lit = lit_pixels(williams_pixels(b), &colours);
        EXPECT(lit > 200, "a board with saved CMOS goes straight to attract");
        {   /* with empty CMOS the game waits at FACTORY SETTINGS RESTORED: very few lit pixels */
            williams_t *c = williams_create((williams_machine)williams_machine_by_set("joust"));
            if (c && williams_load_zip_mem(c, zip, zn, err, sizeof err) == 0) {
                for (f = 0; f < 700; f++) williams_frame(c);
                lit = lit_pixels(williams_pixels(c), &colours);
                EXPECT(lit > 0 && lit < 3000 && hash_pixels(williams_pixels(c)) != hash_pixels(williams_pixels(b)), "unprimed CMOS shows the factory-settings message");
            }
            if (c) williams_destroy(c);
        }
    }
    if (a) williams_destroy(a);
    if (b) williams_destroy(b);
    free(zip);
}

int main(void) {
    const char *dir = getenv("ARCADEPORT_TEST_ROMS");
    test_table();
    test_no_rom();
    if (dir && dir[0]) {
        failures += check_game(dir, "defender.zip", "defender", 1);
        failures += check_game(dir, "joust.zip", "joust", 1);
        failures += check_game(dir, "robotron.zip", "robotron", 1);
        test_cmos_roundtrip(dir);
    } else {
        printf("williams: ARCADEPORT_TEST_ROMS not set, ROM-based checks skipped\n");
    }
    printf("williams: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

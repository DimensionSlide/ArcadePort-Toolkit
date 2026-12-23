/* CPS-1 checks: set table, zip Central-Directory scan, ROM verification failure paths, and (when the
   user's own sf2 / sf2ce / sf2hf zips are available through CPS1_ROMDIR) a headless boot to the
   title screen with game-image round trip. Without ROMs the boot part is skipped. No ROM data is in the repo. */
#include "arcadeport/boards/cps1.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define EXPECT(cond, what) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } } while (0)

static void test_table(void) {
    int i, parents = 0;
    EXPECT(cps1_set_count() == 14, "14 official Street Fighter II sets");
    EXPECT(cps1_machine_by_set("sf2") != 0 && cps1_machine_by_set("sf2ce") != 0 && cps1_machine_by_set("sf2hf") != 0, "sf2 / sf2ce / sf2hf are known");
    EXPECT(cps1_machine_by_set("pacman") == 0 && cps1_machine_by_set(NULL) == 0, "foreign names are not CPS-1 sets");
    for (i = 0; i < cps1_set_count(); i++) {
        int id = CPS1_FIRST + i;
        EXPECT(cps1_is_machine(id), "ids are contiguous from CPS1_FIRST");
        EXPECT(cps1_title(id)[0] && cps1_set_name(id)[0], "every set has a name and title");
        if (!cps1_parent_name(id)[0]) parents++;
        else EXPECT(cps1_machine_by_set(cps1_parent_name(id)) != 0, "a clone's parent is in the table");
    }
    EXPECT(parents == 3, "three parent sets: sf2, sf2ce, sf2hf");
    EXPECT(!cps1_is_machine(0) && !cps1_is_machine(CPS1_FIRST + cps1_set_count()), "ids out of range are rejected");
    EXPECT(strcmp(cps1_title(cps1_machine_by_set("sf2hf")), "Street Fighter II': Hyper Fighting (World 921209)") == 0, "sf2hf title");
}

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    uint8_t *b;
    long sz;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    b = (uint8_t *)malloc((size_t)sz);
    if (b && fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); b = NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}

static void test_bad_zip(void) {
    uint8_t junk[64];
    int ids[32];
    char err[200] = "";
    cps1_t *b = cps1_create(cps1_machine_by_set("sf2"));
    memset(junk, 0, sizeof junk);
    EXPECT(b != NULL, "create sf2");
    EXPECT(!cps1_zip_set_ok(cps1_machine_by_set("sf2"), junk, sizeof junk), "garbage is not a set");
    EXPECT(cps1_zip_variants(junk, sizeof junk, ids, 32) == 0, "garbage holds no variants");
    EXPECT(cps1_load_zip_mem(b, junk, sizeof junk, err, sizeof err) != 0 && err[0], "a bad zip reports an error");
    cps1_destroy(b);
}

static int nonblack(const cps1_t *b) {
    const uint32_t *p = cps1_pixels(b);
    int i, n = 0;
    for (i = 0; i < CPS1_W * CPS1_H; i++) if ((p[i] & 0xffffff) != 0) n++;
    return n;
}

static void test_rom(const char *dir, const char *name) {
    char path[600], err[200] = "";
    size_t n = 0;
    uint8_t *zip;
    int ids[32], nv, id = cps1_machine_by_set(name), f, i, audio = 0;
    cps1_t *b;
    snprintf(path, sizeof path, "%s/%s.zip", dir, name);
    zip = slurp(path, &n);
    if (!zip) { printf("SKIP %s (no %s)\n", name, path); return; }
    EXPECT(cps1_zip_set_ok(id, zip, n), "the zip holds its set");
    nv = cps1_zip_variants(zip, n, ids, 32);
    EXPECT(nv >= 1, "at least one variant is present");
    b = cps1_create(id);
    EXPECT(cps1_load_zip_mem(b, zip, n, err, sizeof err) == 0, "ROMs load and every CRC matches");
    if (err[0]) fprintf(stderr, "%s\n", err);
    for (f = 0; f < 600; f++) {
        int16_t buf[4096];
        cps1_frame(b);
        audio += cps1_audio_take(b, buf, 4096);
    }
    EXPECT(cps1_pc(b) < 0x200000, "the 68000 runs inside the program ROM");
    EXPECT(nonblack(b) > 800, "text is on the screen after 600 frames");
    EXPECT(audio > 600 * 44100 / 60 * 9 / 10, "audio is produced at 44.1 kHz");
    {   /* game image round trip */
        FILE *t = tmpfile();
        cps1_t *c = cps1_create(id);
        EXPECT(t && cps1_write_gamebin(b, t) == 0, "write the game image");
        rewind(t);
        EXPECT(cps1_read_gamebin(c, t) == 0, "read the game image back");
        for (i = 0; i < 300; i++) cps1_frame(c);   /* one 68000 core: boards cannot be interleaved */
        EXPECT(nonblack(c) > 800, "image-loaded board draws");
        EXPECT(cps1_pc(c) < 0x200000, "image-loaded board runs in ROM");
        if (t) fclose(t);
        cps1_destroy(c);
    }
    cps1_destroy(b);
    free(zip);
}

int main(void) {
    const char *dir = getenv("CPS1_ROMDIR");
    test_table();
    test_bad_zip();
    test_rom(dir ? dir : "/nonexistent", "sf2");
    test_rom(dir ? dir : "/nonexistent", "sf2ce");
    test_rom(dir ? dir : "/nonexistent", "sf2hf");
    printf("test_cps1: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

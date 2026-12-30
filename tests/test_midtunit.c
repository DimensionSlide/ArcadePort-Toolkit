/*
 * Board tests for Midway T-Unit (Mortal Kombat).
 * Always tests API/lifecycle/catalog; if mk.zip is found in the folder named by ARCADEPORT_ROMS, it is
 * present, loads it, dismisses first-boot CMOS screen, boots to attract mode,
 * verifies visible picture, audio output, and mkr4 variant detection.
 */
#include "arcadeport/boards/midtunit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__); \
        return 1; \
    } \
} while (0)

int main(void)
{
    CHECK(midtunit_set_count() >= 2, "at least 2 MK T-Unit sets");
    CHECK(midtunit_machine_by_set("mk") == MIDTUNIT_FIRST, "mk id");
    CHECK(midtunit_machine_by_set("mkr4") == MIDTUNIT_FIRST + 1, "mkr4 id");
    CHECK(midtunit_is_machine(MIDTUNIT_FIRST), "is_machine mk");
    CHECK(!midtunit_is_machine(0), "not machine 0");

    midtunit_t *b = midtunit_create(MIDTUNIT_FIRST);
    CHECK(b != NULL, "create mk");

    char zip_path[1024];
    const char *roms = getenv("ARCADEPORT_ROMS");
    FILE *probe = NULL;
    if (roms && *roms) {
        snprintf(zip_path, sizeof zip_path, "%s/mk.zip", roms);
        probe = fopen(zip_path, "rb");
    }
    if (probe) {
        fclose(probe);
        char err[256] = {0};
        CHECK(midtunit_load_zip(b, zip_path, err, sizeof(err)) == 0, "load mk.zip");
        printf("Loaded: %s (reset PC=%08X)\n", midtunit_load_log(b), midtunit_pc(b));
        midtunit_controls c;
        for (int f = 1; f <= 300; f++) {
            memset(&c, 0, sizeof(c));
            if (f >= 100 && f <= 102) c.btn[0][0] = 1; /* dismiss factory CMOS notice */
            midtunit_set_controls(b, &c);
            midtunit_frame(b);
            midtunit_audio_drop(b, 4096);
        }
        const uint32_t *px = midtunit_pixels(b);
        int nonblack = 0;
        for (int i = 0; i < MIDTUNIT_W * MIDTUNIT_H; i++)
            if ((px[i] & 0xffffffu) != 0) nonblack++;
        printf("After 300 frames: PC=%08X nonblack=%d/%d audio_avail=%d\n",
               midtunit_pc(b), nonblack, MIDTUNIT_W * MIDTUNIT_H, midtunit_audio_avail(b));
        CHECK(nonblack > 20000, "mk draws visible attract title screen");
        CHECK(midtunit_audio_avail(b) > 0, "mk generates audio samples");
    } else {
        printf("test_midtunit: mk.zip not present; ran catalog/lifecycle checks only.\n");
    }

    midtunit_destroy(b);
    printf("test_midtunit: PASS\n");
    return 0;
}

#include "arcadeport/boards/tmnt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); long sz; uint8_t *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    b = malloc((size_t)sz);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(b); return NULL; }
    fclose(f); *n = (size_t)sz; return b;
}

int main(void) {
    int fails = 0;
    if (tmnt_set_count() != 14) { fprintf(stderr, "expected 14 sets, got %d\n", tmnt_set_count()); return 1; }
    int m4 = tmnt_machine_by_set("tmnt"), mu = tmnt_machine_by_set("tmntu");
    int m2 = tmnt_machine_by_set("tmnt2po"), mh = tmnt_machine_by_set("tmht2p");
    if (!tmnt_is_machine(m4) || tmnt_num_players(m4) != 4) { fprintf(stderr, "4p check failed\n"); fails++; }
    if (!tmnt_is_machine(mu) || tmnt_num_players(mu) != 4) { fprintf(stderr, "tmntu check failed\n"); fails++; }
    if (!tmnt_is_machine(m2) || tmnt_num_players(m2) != 2) { fprintf(stderr, "tmnt2po check failed\n"); fails++; }
    if (!tmnt_is_machine(mh) || tmnt_num_players(mh) != 2) { fprintf(stderr, "tmht2p check failed\n"); fails++; }
    if (tmnt_machine_by_set("tmntucbl") != 0) { fprintf(stderr, "bootleg should not be listed\n"); fails++; }
    if (!strstr(tmnt_title(m2), "Character Select")) { fprintf(stderr, "tmnt2po label missing Character Select\n"); fails++; }

    size_t zn = 0;
    char zip_path[1024] = "";
    const char *roms = getenv("ARCADEPORT_ROMS");
    uint8_t *zip = NULL;
    if (roms && *roms) {
        snprintf(zip_path, sizeof zip_path, "%s/tmnt.zip", roms);
        zip = slurp(zip_path, &zn);
    }
    if (zip) {
        int ids[32];
        int nv = tmnt_zip_variants(zip, zn, ids, 32);
        if (nv != 14) { fprintf(stderr, "expected 14 variants in tmnt.zip, got %d\n", nv); fails++; }
        for (int v = 0; v < nv; v++) {
            tmnt_t *b = tmnt_create(ids[v]);
            char err[200] = "";
            if (!b || tmnt_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
                fprintf(stderr, "load %s failed: %s\n", tmnt_set_name(ids[v]), err); fails++;
            } else {
                unsigned long colors = 0;
                uint32_t first = 0;
                for (int f = 0; f < 900; f++) tmnt_frame(b);
                const uint32_t *px = tmnt_pixels(b);
                first = px[0];
                for (int i = 0; i < TMNT_W * TMNT_H; i++) if (px[i] != first) colors++;
                if (colors < 1000) { fprintf(stderr, "%s: screen looks blank after 900 frames\n", tmnt_set_name(ids[v])); fails++; }
                if (tmnt_audio_avail(b) <= 0) { fprintf(stderr, "%s: no audio produced\n", tmnt_set_name(ids[v])); fails++; }
                /* gamebin round trip */
                FILE *t = tmpfile();
                if (t && tmnt_write_gamebin(b, t) == 0) {
                    tmnt_t *c = tmnt_create(ids[v]);
                    rewind(t);
                    if (!c || tmnt_read_gamebin(c, t) != 0) { fprintf(stderr, "%s: gamebin round trip failed\n", tmnt_set_name(ids[v])); fails++; }
                    if (c) tmnt_destroy(c);
                }
                if (t) fclose(t);
            }
            if (b) tmnt_destroy(b);
        }
        free(zip);
        printf("tmnt_board: %d sets loaded and ran\n", nv);
    } else {
        printf("tmnt_board: private tmnt.zip not present, metadata checks only\n");
    }
    if (fails) return 1;
    printf("tmnt_board: ok\n");
    return 0;
}

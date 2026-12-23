/* packcore: zip identification and the pack refusal path, with synthetic
   zips only (no ROM data). */
#include "arcadeport/packcore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zlib.h>

static int failures;
static void expect(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

typedef struct buf { uint8_t *p; size_t n, cap; } buf;
static void put(buf *b, const void *d, size_t n) {
    if (b->n + n > b->cap) {
        b->cap = (b->n + n) * 2 + 1024;
        b->p = (uint8_t *)realloc(b->p, b->cap);
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
}
static void p16(buf *b, unsigned v) { uint8_t x[2] = {(uint8_t)v, (uint8_t)(v >> 8)}; put(b, x, 2); }
static void p32(buf *b, unsigned long v) {
    uint8_t x[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    put(b, x, 4);
}

/* Stored (method 0) zip of n entries; entry i is size[i] zero bytes. */
static buf make_zip(const char **names, const uint32_t *sizes, int n) {
    buf z = {0, 0, 0}, cd = {0, 0, 0};
    uint8_t *zero;
    uint32_t maxs = 1;
    int i;
    for (i = 0; i < n; i++) if (sizes[i] > maxs) maxs = sizes[i];
    zero = (uint8_t *)calloc(maxs, 1);
    for (i = 0; i < n; i++) {
        unsigned long off = (unsigned long)z.n;
        unsigned long crc = crc32(0, zero, sizes[i]);
        unsigned nl = (unsigned)strlen(names[i]);
        p32(&z, 0x04034b50ul); p16(&z, 10); p16(&z, 0); p16(&z, 0); p16(&z, 0); p16(&z, 0);
        p32(&z, crc); p32(&z, sizes[i]); p32(&z, sizes[i]); p16(&z, nl); p16(&z, 0);
        put(&z, names[i], nl); put(&z, zero, sizes[i]);
        p32(&cd, 0x02014b50ul); p16(&cd, 20); p16(&cd, 10); p16(&cd, 0); p16(&cd, 0); p16(&cd, 0); p16(&cd, 0);
        p32(&cd, crc); p32(&cd, sizes[i]); p32(&cd, sizes[i]); p16(&cd, nl); p16(&cd, 0); p16(&cd, 0);
        p16(&cd, 0); p16(&cd, 0); p32(&cd, 0); p32(&cd, off); put(&cd, names[i], nl);
    }
    {
        unsigned long cdo = (unsigned long)z.n;
        put(&z, cd.p, cd.n);
        p32(&z, 0x06054b50ul); p16(&z, 0); p16(&z, 0); p16(&z, (unsigned)n); p16(&z, (unsigned)n);
        p32(&z, (unsigned long)cd.n); p32(&z, cdo); p16(&z, 0);
    }
    free(cd.p);
    free(zero);
    return z;
}

/* All ROM names of a set, with the right sizes (prefix entries get a suffix). */
static buf set_zip(leland_machine m, int keep_every, char store[][64], const char **names, uint32_t *sizes, int *count) {
    int n = 0, i, k = 0;
    const leland_rom *roms = leland_roms(m, &n);
    for (i = 0; i < n; i++) {
        if (keep_every > 1 && i % keep_every) continue;
        snprintf(store[k], 64, "%s%s", roms[i].name, roms[i].prefix ? "01.u58t" : "");
        names[k] = store[k];
        sizes[k] = roms[i].size;
        k++;
    }
    *count = k;
    return make_zip(names, sizes, k);
}

int main(void) {
    ap_ident id;
    static char store[128][64];
    const char *names[128];
    uint32_t sizes[128];
    int n, count;
    buf z;

    {
        const uint8_t junk[64] = {1, 2, 3};
        ap_identify_mem(junk, sizeof junk, "notes.zip", &id);
        expect(id.status == AP_ID_NOT_ZIP && id.message[0], "random bytes are not a zip");
    }
    {
        const char *nm[1] = {"readme.txt"};
        uint32_t sz[1] = {100};
        z = make_zip(nm, sz, 1);
        ap_identify_mem(z.p, z.n, "/roms/dino.zip", &id);
        expect(id.status == AP_ID_UNSUPPORTED, "unknown zip is unsupported");
        expect(strstr(id.message, "dino.zip") && strstr(id.message, "Super Off-Road") && strstr(id.message, "Williams Gen-1"),
               "unsupported message names the zip and the supported games");
        free(z.p);
    }
    z = set_zip(LELAND_OFFROAD, 1, store, names, sizes, &count);
    ap_identify_mem(z.p, z.n, "offroad.zip", &id);
    expect(id.status == AP_ID_BAD_ROMS && id.game && id.game->machine == LELAND_OFFROAD,
           "offroad names with zero data: recognised, CRC check fails");
    expect(id.roms_found == id.roms_needed && id.roms_bad_crc > 0, "all found, CRCs counted as bad");
    {
        const char *tmp = "packcore_test_offroad.zip";
        FILE *f = fopen(tmp, "wb");
        ap_pack_opts o;
        uint8_t rt[16] = "MZfake-runtime";
        char outp[600], msg[600];
        fwrite(z.p, 1, z.n, f);
        fclose(f);
        memset(&o, 0, sizeof o);
        o.zip_path = tmp;
        o.machine = LELAND_OFFROAD;
        o.outdir = "packcore_test_out";
        o.file_name = "SuperOffRoad.exe";
        o.runtime = rt;
        o.runtime_size = sizeof rt;
        expect(ap_pack(&o, outp, sizeof outp, msg, sizeof msg) != 0 && strstr(msg, "CRC"),
               "pack refuses a zip whose CRCs do not match");
        f = fopen("packcore_test_out/SuperOffRoad.exe", "rb");
        expect(f == NULL, "no exe written after a refused pack");
        if (f) fclose(f);
        remove(tmp);
    }
    free(z.p);
    z = set_zip(LELAND_OFFROADT, 2, store, names, sizes, &count);
    ap_identify_mem(z.p, z.n, "OFFROADT.ZIP", &id);
    expect(id.status == AP_ID_BAD_ROMS && id.game && id.game->machine == LELAND_OFFROADT &&
           id.roms_found < id.roms_needed, "half a Track-Pak set: recognised, ROMs missing");
    free(z.p);
    {
        uint8_t t[12] = {0, 0, 0, 0, 1, 0, 0, 0, 'A', 'P', 'G', 'X'};
        expect(ap_has_trailer(t, sizeof t) && !ap_has_trailer(t, 8), "trailer check");
    }
    n = 0;
    ap_games(&n);
    expect(n >= 36 + 40 && ap_game_by_set("offroadt") && ap_game_by_set("pacman") && ap_game_by_set("mspacman") &&
           ap_board_label(ap_game_by_set("pacman")) && !strcmp(ap_board_label(ap_game_by_set("pacman")), "Namco Pac-Man") &&
           ap_is_pacman(ap_game_by_set("mspacman")->machine) && !ap_game_by_set("dino"), "game table");
    expect(ap_game_by_set("galaga") && ap_game_by_set("digdug") && ap_is_galaga(ap_game_by_set("digdug")->machine) &&
           !ap_is_galaga(ap_game_by_set("pacman")->machine) &&
           !strcmp(ap_board_label(ap_game_by_set("galaga")), "Namco Galaga") &&
           ap_game_for(ap_game_by_set("galagamk")->machine) == ap_game_by_set("galagamk"), "Galaga / Dig Dug game table");
    expect(ap_game_by_set("defender") && ap_game_by_set("joust") && ap_game_by_set("robotron") && ap_game_by_set("joustr") &&
           ap_is_williams(ap_game_by_set("robotron")->machine) && !ap_is_williams(ap_game_by_set("galaga")->machine) &&
           !ap_is_galaga(ap_game_by_set("joust")->machine) &&
           !strcmp(ap_board_label(ap_game_by_set("defender")), "Williams Gen-1") &&
           !ap_game_by_set("zero") && !ap_game_by_set("tornado2") &&
           ap_game_for(ap_game_by_set("robotron87")->machine) == ap_game_by_set("robotron87"), "Williams game table (17 verified sets)");
    {
        /* Real puckman.zip / mspacman.zip (only when ARCADEPORT_TEST_ROMS is set):
           the default set, the family list and the fast scan. */
        const char *dir = getenv("ARCADEPORT_TEST_ROMS");
        if (dir && dir[0]) {
            char pth[1100];
            ap_ident pid;
            clock_t t0;
            double ms;
            const ap_game *vv[64];
            snprintf(pth, sizeof pth, "%s/puckman.zip", dir);
            t0 = clock();
            ap_identify_file(pth, &pid);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(pid.status == AP_ID_OK && pid.game && !strcmp(pid.game->set, "pacman"), "puckman.zip identifies as Pac-Man (Midway) by default");
            expect(strstr(pid.also, "puckman") != NULL, "puckman.zip lists the other sets");
            expect(ms < 20.0 + 40.0, "puckman.zip identify (file read + scan) is fast");
            expect(ap_variants_file(pth, vv, 64) >= 30, "puckman.zip has 30+ versions");
            snprintf(pth, sizeof pth, "%s/mspacman.zip", dir);
            ap_identify_file(pth, &pid);
            expect(pid.status == AP_ID_OK && pid.game && !strcmp(pid.game->set, "mspacman"), "mspacman.zip identifies as Ms. Pac-Man by default");
            {
                static const char *const wz[3] = {"defender", "joust", "robotron"};
                static const int wmin[3] = {8, 3, 6};
                int wi;
                for (wi = 0; wi < 3; wi++) {
                    snprintf(pth, sizeof pth, "%s/%s.zip", dir, wz[wi]);
                    t0 = clock();
                    ap_identify_file(pth, &pid);
                    ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
                    expect(pid.status == AP_ID_OK && pid.game && !strcmp(pid.game->set, wz[wi]), "Williams zip identifies as its parent set by default");
                    expect(ms < 20.0 + 40.0, "Williams zip identify (file read + scan) is fast");
                    expect(ap_variants_file(pth, vv, 64) >= wmin[wi], "Williams zip lists its supported versions");
                }
            }
            snprintf(pth, sizeof pth, "%s/galaga.zip", dir);
            t0 = clock();
            ap_identify_file(pth, &pid);
            ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
            expect(pid.status == AP_ID_OK && pid.game && !strcmp(pid.game->set, "galaga"), "galaga.zip identifies as Galaga (rev. B) by default");
            expect(strstr(pid.also, "galagamk") != NULL, "galaga.zip lists the other Galaga sets");
            expect(ms < 20.0 + 40.0, "galaga.zip identify (file read + scan) is fast");
            expect(ap_variants_file(pth, vv, 64) >= 5, "galaga.zip has 5 versions");
            snprintf(pth, sizeof pth, "%s/digdug.zip", dir);
            ap_identify_file(pth, &pid);
            expect(pid.status == AP_ID_OK && pid.game && !strcmp(pid.game->set, "digdug"), "digdug.zip identifies as Dig Dug (rev 2) by default");
            expect(ap_variants_file(pth, vv, 64) >= 4, "digdug.zip has 4+ versions");
            {
                /* Packing: a fake runtime + the real zip gives an APGX trailer; no zip, no output. */
                ap_pack_opts po;
                uint8_t rtf[16] = "MZfake-runtime";
                char outp[1100], msg2[400], outdir[1100];
                FILE *chk;
                snprintf(outdir, sizeof outdir, "%s/ap_test_galaga_out", getenv("TMPDIR") && getenv("TMPDIR")[0] ? getenv("TMPDIR") : "/tmp");
                memset(&po, 0, sizeof po);
                po.zip_path = pth;
                po.machine = ap_game_by_set("digdug")->machine;
                po.outdir = outdir;
                po.file_name = "DigDugTest.exe";
                po.runtime = rtf;
                po.runtime_size = sizeof rtf;
                expect(ap_pack(&po, outp, sizeof outp, msg2, sizeof msg2) == 0, "Dig Dug packs into a standalone image");
                chk = fopen(outp, "rb");
                if (chk) {
                    uint8_t tail[8];
                    long sz;
                    fseek(chk, 0, SEEK_END); sz = ftell(chk);
                    fseek(chk, sz - 8, SEEK_SET);
                    expect(fread(tail, 1, 8, chk) == 8 && !memcmp(tail + 4, "APGX", 4) && sz > 60000 && sz < 400000, "standalone image has an APGX trailer and a sane size");
                    fclose(chk);
                    remove(outp);
                } else expect(0, "standalone image exists");
            }
        }
    }
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("packcore tests: ok\n");
    return 0;
}

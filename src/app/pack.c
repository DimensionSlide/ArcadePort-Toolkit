#include "arcadeport/boards/leland.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define mkdir_one(p) _mkdir(p)
#else
#include <sys/stat.h>
#define mkdir_one(p) mkdir(p, 0755)
#endif

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    FILE *out = fopen(dst, "wb");
    char buf[1 << 15];
    size_t n;
    if (!in || !out) {
        if (in) fclose(in);
        if (out) fclose(out);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return -1;
        }
    }
    fclose(in);
    fclose(out);
    return 0;
}

static leland_machine parse_machine(const char *s) {
    if (strcmp(s, "offroadt2p") == 0) return LELAND_OFFROADT2P;
    if (strcmp(s, "offroadt") == 0) return LELAND_OFFROADT;
    return LELAND_OFFROAD;
}

int main(int argc, char **argv) {
    leland_t *board;
    char err[200];
    char exe_path[512];
    char boot_path[512];
    char how_path[512];
    FILE *exe, *boot, *how;
    long game_at, end_at;
    uint32_t size;
    uint8_t tail[8];
    const char *machine, *zip, *outdir, *runtime;
    if (argc != 5) {
        fprintf(stderr, "usage: arcadeport-pack <offroad|offroadt|offroadt2p> <game.zip> <outdir> <arcadeport.exe>\n");
        return 2;
    }
    machine = argv[1];
    zip = argv[2];
    outdir = argv[3];
    runtime = argv[4];
    mkdir_one(outdir);
    board = leland_create(parse_machine(machine));
    if (!board) return 1;
    if (leland_load_zip(board, zip, err, sizeof err) != 0) {
        fprintf(stderr, "%s\n", err);
        leland_destroy(board);
        return 1;
    }
    snprintf(exe_path, sizeof exe_path, "%s/%s.exe", outdir, machine);
    snprintf(boot_path, sizeof boot_path, "%s/boot.c", outdir);
    snprintf(how_path, sizeof how_path, "%s/HOWTO.txt", outdir);
    if (copy_file(runtime, exe_path) != 0) {
        fprintf(stderr, "could not copy %s\n", runtime);
        leland_destroy(board);
        return 1;
    }
    chmod(exe_path, 0755);
    exe = fopen(exe_path, "ab");
    if (!exe) {
        leland_destroy(board);
        return 1;
    }
    game_at = ftell(exe);
    if (leland_write_gamebin(board, exe) != 0) {
        fclose(exe);
        leland_destroy(board);
        return 1;
    }
    end_at = ftell(exe);
    size = (uint32_t)(end_at - game_at);
    tail[0] = (uint8_t)size;
    tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16);
    tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    fwrite(tail, 1, 8, exe);
    fclose(exe);
    boot = fopen(boot_path, "w");
    if (boot) {
        fprintf(boot, "/* Translated master entry. The exe runs the interpreter. */\n");
        leland_emit_master(board, boot, 32);
        fclose(boot);
    }
    how = fopen(how_path, "w");
    if (how) {
        fprintf(how,
                "Private personal copy. Do not commit this folder or share the exe.\n"
                "Run %s.exe. It does not need the zip.\n"
                "Settings are arcadeport.ini next to the exe.\n"
                "The game is not expected to boot yet: EEPROM, AY tones, and\n"
                "80186 interrupts are incomplete. See docs/WINDOWS.md.\n",
                machine);
        fclose(how);
    }
    printf("wrote %s (%u byte embedded image)\n", exe_path, size);
    leland_destroy(board);
    return 0;
}

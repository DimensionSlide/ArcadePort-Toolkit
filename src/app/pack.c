/* arcadeport-pack: build a standalone, portable copy of a game from the
   owner's own MAME zip ("bring your own zip").

   The output exe is the normal ArcadePort runtime with the verified game
   image appended (APG1 block + 8-byte "size, APGX" trailer). At start-up
   the runtime finds the trailer in its own file, loads the image, titles
   the window with the game name and boots straight into it. The CPUs are
   still emulated by the interpreter; this is an embedded payload, not a
   static recompilation. The result contains copyrighted ROM data: it is a
   private personal copy and must never be committed or shared. */
#include "arcadeport/boards/leland.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#define mkdir_one(p) _mkdir(p)
#else
#define mkdir_one(p) mkdir(p, 0755)
#endif

static int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    FILE *out;
    char buf[1 << 15];
    size_t n;
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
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

static int has_trailer(const char *path) {
    FILE *f = fopen(path, "rb");
    char tail[8];
    int yes = 0;
    if (!f) return 0;
    if (fseek(f, -8, SEEK_END) == 0 && fread(tail, 1, 8, f) == 8 && memcmp(tail + 4, "APGX", 4) == 0) yes = 1;
    fclose(f);
    return yes;
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int parse_machine(const char *s, leland_machine *id, const char **name, const char **title) {
    if (strcmp(s, "offroad") == 0) {
        *id = LELAND_OFFROAD; *name = "SuperOffRoad"; *title = "Super Off-Road";
    } else if (strcmp(s, "offroadt") == 0) {
        *id = LELAND_OFFROADT; *name = "SuperOffRoadTrackPak"; *title = "Super Off-Road Track-Pak";
    } else if (strcmp(s, "offroadt2p") == 0) {
        *id = LELAND_OFFROADT2P; *name = "SuperOffRoadTrackPak2P"; *title = "Super Off-Road Track-Pak 2P";
    } else return -1;
    return 0;
}

static void usage(void) {
    fprintf(stderr,
            "usage: arcadeport-pack [--name NAME] [--emit-c] <offroad|offroadt|offroadt2p>\n"
            "                       <your-game.zip> <outdir> <arcadeport runtime exe>\n"
            "  writes <outdir>/NAME(.exe) with the game built in, plus README.txt.\n"
            "  NAME defaults to SuperOffRoad, SuperOffRoadTrackPak or SuperOffRoadTrackPak2P.\n"
            "  If SDL2.dll sits next to the runtime (dynamic build) it is copied too.\n"
            "  --emit-c also writes boot.c, the translated master entry (informational).\n");
}

int main(int argc, char **argv) {
    leland_t *board;
    leland_machine id;
    char err[200];
    char out_path[1024], aux[1024], dll_src[1024];
    const char *name = NULL, *def_name, *title, *ext;
    const char *pos[4];
    int npos = 0, emit_c = 0, i, copied_dll = 0;
    FILE *exe, *f;
    long game_at, end_at;
    uint32_t size;
    uint8_t tail[8];
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
        else if (strcmp(argv[i], "--emit-c") == 0) emit_c = 1;
        else if (argv[i][0] == '-' && argv[i][1]) { usage(); return 2; }
        else if (npos < 4) pos[npos++] = argv[i];
        else { usage(); return 2; }
    }
    if (npos != 4 || parse_machine(pos[0], &id, &def_name, &title) != 0) {
        usage();
        return 2;
    }
    if (!name) name = def_name;
    if (has_trailer(pos[3])) {
        fprintf(stderr, "%s already has a game attached; pass the plain runtime\n", pos[3]);
        return 1;
    }
    board = leland_create(id);
    if (!board) return 1;
    if (leland_load_zip(board, pos[1], err, sizeof err) != 0) {
        fprintf(stderr, "%s\n%s", err, leland_load_log(board));
        leland_destroy(board);
        return 1;
    }
    fputs(leland_load_log(board), stderr);
    mkdir_one(pos[2]);
    ext = strrchr(pos[3], '.');
    if (!ext || (strcmp(ext, ".exe") != 0 && strcmp(ext, ".EXE") != 0)) ext = "";
    snprintf(out_path, sizeof out_path, "%s/%s%s", pos[2], name, ext);
    if (copy_file(pos[3], out_path) != 0) {
        fprintf(stderr, "could not copy %s to %s\n", pos[3], out_path);
        leland_destroy(board);
        return 1;
    }
    chmod(out_path, 0755);
    exe = fopen(out_path, "ab");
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

    /* A dynamically linked runtime needs SDL2.dll beside it. */
    snprintf(dll_src, sizeof dll_src, "%s", pos[3]);
    {
        char *slash = strrchr(dll_src, '/');
        char *bslash = strrchr(dll_src, '\\');
        char *cut = slash > bslash ? slash : bslash;
        if (cut) snprintf(cut + 1, sizeof dll_src - (size_t)(cut + 1 - dll_src), "SDL2.dll");
        else snprintf(dll_src, sizeof dll_src, "SDL2.dll");
    }
    if (*ext && file_exists(dll_src)) {
        snprintf(aux, sizeof aux, "%s/SDL2.dll", pos[2]);
        if (copy_file(dll_src, aux) == 0) copied_dll = 1;
    }

    if (emit_c) {
        snprintf(aux, sizeof aux, "%s/boot.c", pos[2]);
        f = fopen(aux, "w");
        if (f) {
            fprintf(f, "/* Translated master entry, for study only. The exe runs the interpreter. */\n");
            leland_emit_master(board, f, 32);
            fclose(f);
        }
    }

    snprintf(aux, sizeof aux, "%s/README.txt", pos[2]);
    f = fopen(aux, "wb");
    if (f) {
        fprintf(f,
                "%s - private standalone copy built with ArcadePort\r\n"
                "\r\n"
                "This is a personal copy made from your own MAME zip. It contains the\r\n"
                "game's ROM data: do not upload or share it.\r\n"
                "\r\n"
                "Run %s%s. It boots straight into the game; no zip is needed.\r\n"
                "%s"
                "Files it creates next to itself (keep the folder writable):\r\n"
                "  %s.ini   window size, maximized, video/audio/controls settings\r\n"
                "  %s.log   load report and timing lines\r\n"
                "  %s.nv    EEPROM and battery RAM (settings, high scores)\r\n"
                "\r\n"
                "The window can be resized or maximized; the picture keeps 4:3 with\r\n"
                "bars. Video > Integer scale toggles whole-number scaling.\r\n"
                "Keys: arrows steer, Z gas, X nitro, 5 coin, 1/2 start, F11 FPS display.\r\n",
                title, name, ext,
                copied_dll ? "Keep SDL2.dll in the same folder as the exe.\r\n" : "",
                name, name, pos[0]);
        fclose(f);
    }
    printf("wrote %s (%u byte embedded image)%s\n", out_path, size, copied_dll ? " + SDL2.dll" : "");
    leland_destroy(board);
    return 0;
}

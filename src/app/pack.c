/* arcadeport-pack: build a standalone, portable copy of a game from the
   owner's own MAME zip ("bring your own zip"). The identification and
   packing code is shared with the Windows ArcadePort Builder (packcore.c).

   The output exe is the clean ArcadePort runtime with the verified game
   image appended (APG1 block + 8-byte "size, APGX" trailer). It is an
   embedded payload run by the interpreter, not a static recompilation, and
   it contains copyrighted ROM data: a private copy, never to be committed
   or shared. */
#include "arcadeport/packcore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(void) {
    fprintf(stderr,
            "usage: arcadeport-pack [--name FILE] [--emit-c] [offroad|offroadt|offroadt2p|auto]\n"
            "                       <your-game.zip> <outdir> <arcadeport runtime exe>\n"
            "       arcadeport-pack --identify <your-game.zip>\n"
            "  The set may be left out (auto): it is identified from the zip's ROMs.\n"
            "  FILE defaults to SuperOffRoad(.exe), SuperOffRoadTrackPak(.exe), ...\n"
            "  If SDL2.dll sits next to the runtime (dynamic build) it is copied too.\n"
            "  --emit-c also writes boot.c, the translated master entry (informational).\n");
}

static void print_ident(const char *zip, const ap_ident *id) {
    printf("zip:       %s\n", zip);
    if (id->game) {
        printf("game:      %s (%s)\n", id->game->title, id->game->set);
        printf("board:     %s\n", ap_is_cps2(id->game->machine) ? "Capcom CPS-2" : AP_BOARD_FAMILY);
    }
    printf("rom check: %s\n", id->rom_check);
    printf("%s\n", id->message);
}

static int copy_file(const char *src, const char *dst) {
    size_t n = 0;
    uint8_t *buf = ap_read_file(src, &n);
    FILE *out;
    int ok;
    if (!buf) return -1;
    out = ap_fopen(dst, "wb");
    ok = out && fwrite(buf, 1, n, out) == n;
    if (out) fclose(out);
    free(buf);
    return ok ? 0 : -1;
}

int main(int argc, char **argv) {
    const char *pos[4];
    const char *name = NULL;
    int npos = 0, emit_c = 0, identify = 0, i;
    const char *set = NULL, *zip, *outdir, *runtime_path, *ext;
    const ap_game *game;
    ap_ident id;
    ap_pack_opts o;
    uint8_t *runtime;
    size_t rn = 0;
    char file_name[300], out_path[1200], msg[1400], dll_src[1100], dll_dst[1200];
    int has_dll = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
        else if (strcmp(argv[i], "--emit-c") == 0) emit_c = 1;
        else if (strcmp(argv[i], "--identify") == 0) identify = 1;
        else if (argv[i][0] == '-' && argv[i][1]) { usage(); return 2; }
        else if (npos < 4) pos[npos++] = argv[i];
        else { usage(); return 2; }
    }
    if (identify) {
        if (npos != 1) { usage(); return 2; }
        ap_identify_file(pos[0], &id);
        print_ident(pos[0], &id);
        {
            const ap_game *v[16];
            int nv = ap_variants_file(pos[0], v, 16), k;
            if (nv > 1) {
                printf("regions:  ");
                for (k = 0; k < nv; k++) printf(" %s (%s)", v[k]->set, v[k]->title);
                printf("\n  choose one by naming its set: arcadeport-pack <set> <zip> <outdir> <runtime>\n");
            }
        }
        return id.status == AP_ID_OK ? 0 : 1;
    }
    if (npos == 4) {
        set = pos[0];
        zip = pos[1]; outdir = pos[2]; runtime_path = pos[3];
    } else if (npos == 3) {
        zip = pos[0]; outdir = pos[1]; runtime_path = pos[2];
    } else {
        usage();
        return 2;
    }
    if (set && strcmp(set, "auto") != 0) {
        game = ap_game_by_set(set);
        if (!game) { usage(); return 2; }
    } else {
        ap_identify_file(zip, &id);
        print_ident(zip, &id);
        if (id.status != AP_ID_OK) return 1;
        game = id.game;
    }
    runtime = ap_read_file(runtime_path, &rn);
    if (!runtime) {
        fprintf(stderr, "could not read the runtime %s\n", runtime_path);
        return 1;
    }
    ext = strrchr(runtime_path, '.');
    if (!ext || (strcmp(ext, ".exe") != 0 && strcmp(ext, ".EXE") != 0)) ext = "";
    if (name) snprintf(file_name, sizeof file_name, "%s", name);
    else snprintf(file_name, sizeof file_name, "%s%s", game->exe_name, ext);

    /* A dynamically linked runtime needs SDL2.dll beside it. */
    snprintf(dll_src, sizeof dll_src, "%s", runtime_path);
    {
        char *slash = strrchr(dll_src, '/');
        char *bslash = strrchr(dll_src, '\\');
        char *cut = slash > bslash ? slash : bslash;
        if (cut) snprintf(cut + 1, sizeof dll_src - (size_t)(cut + 1 - dll_src), "SDL2.dll");
        else snprintf(dll_src, sizeof dll_src, "SDL2.dll");
    }
    if (*ext) {
        FILE *t = ap_fopen(dll_src, "rb");
        if (t) {
            fclose(t);
            has_dll = 1;
        }
    }

    memset(&o, 0, sizeof o);
    o.zip_path = zip;
    o.machine = game->machine;
    o.outdir = outdir;
    o.file_name = file_name;
    o.runtime = runtime;
    o.runtime_size = rn;
    o.emit_c = emit_c;
    o.needs_sdl_dll = has_dll;
    if (ap_pack(&o, out_path, sizeof out_path, msg, sizeof msg) != 0) {
        fprintf(stderr, "%s\n", msg);
        free(runtime);
        return 1;
    }
    free(runtime);
    if (has_dll) {
        snprintf(dll_dst, sizeof dll_dst, "%s/SDL2.dll", outdir);
        if (copy_file(dll_src, dll_dst) == 0) printf("copied SDL2.dll\n");
    }
    printf("%s\n", msg);
    return 0;
}

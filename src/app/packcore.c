#include "arcadeport/packcore.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#endif

#ifdef _WIN32
#define AP_SEP '\\'
#else
#define AP_SEP '/'
#endif

static const ap_game g_games[] = {
    {LELAND_OFFROAD, "offroad", "Super Off-Road", "SuperOffRoad"},
    {LELAND_OFFROADT, "offroadt", "Super Off-Road Track-Pak", "SuperOffRoadTrackPak"},
    {LELAND_OFFROADT2P, "offroadt2p", "Super Off-Road Track-Pak 2P", "SuperOffRoadTrackPak2P"},
};
#define NGAMES ((int)(sizeof g_games / sizeof g_games[0]))

const ap_game *ap_games(int *count) {
    if (count) *count = NGAMES;
    return g_games;
}

const ap_game *ap_game_for(leland_machine machine) {
    int i;
    for (i = 0; i < NGAMES; i++)
        if (g_games[i].machine == machine) return &g_games[i];
    return NULL;
}

const ap_game *ap_game_by_set(const char *set) {
    int i;
    if (!set) return NULL;
    for (i = 0; i < NGAMES; i++)
        if (strcmp(g_games[i].set, set) == 0) return &g_games[i];
    return NULL;
}

static void fmt(char *dst, size_t n, const char *f, ...) {
    va_list ap;
    if (!dst || !n) return;
    va_start(ap, f);
    vsnprintf(dst, n, f, ap);
    va_end(ap);
}

#ifdef _WIN32
static wchar_t *widen(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w;
    if (n <= 0) return NULL;
    w = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)n);
    if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
    return w;
}
#endif

FILE *ap_fopen(const char *path, const char *mode) {
#ifdef _WIN32
    wchar_t *wp = widen(path), *wm = widen(mode);
    FILE *f = (wp && wm) ? _wfopen(wp, wm) : NULL;
    free(wp);
    free(wm);
    return f;
#else
    return fopen(path, mode);
#endif
}

uint8_t *ap_read_file(const char *path, size_t *size) {
    FILE *f = ap_fopen(path, "rb");
    uint8_t *buf = NULL;
    long n;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) >= 0 && n <= 256L * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
        buf = (uint8_t *)malloc(n ? (size_t)n : 1);
        if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) {
            free(buf);
            buf = NULL;
        }
        if (buf && size) *size = (size_t)n;
    }
    fclose(f);
    return buf;
}

static int mkdir_one(const char *p) {
#ifdef _WIN32
    wchar_t *w = widen(p);
    int r = w ? _wmkdir(w) : -1;
    free(w);
    return r;
#else
    return mkdir(p, 0755);
#endif
}

int ap_mkdirs(const char *path) {
    char buf[1024];
    size_t i, n = strlen(path);
    if (n == 0 || n >= sizeof buf) return -1;
    memcpy(buf, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == 0) {
            char c = buf[i];
            if (i > 0 && buf[i - 1] == ':') continue; /* C: */
            buf[i] = 0;
            mkdir_one(buf);
            buf[i] = c;
        }
    }
    {
        FILE *probe;
        char test[1100];
        fmt(test, sizeof test, "%s/.ap_write_test", path);
        probe = ap_fopen(test, "wb");
        if (!probe) return -1;
        fclose(probe);
        remove(test);
#ifdef _WIN32
        {
            wchar_t *w = widen(test);
            if (w) _wremove(w);
            free(w);
        }
#endif
    }
    return 0;
}

int ap_has_trailer(const uint8_t *exe, size_t size) {
    return size >= 8 && memcmp(exe + size - 4, "APGX", 4) == 0;
}

static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct zent {
    char base[96];
    uint32_t crc, size;
} zent;

static const char *base_of(const char *s) {
    const char *b = s;
    for (; *s; s++)
        if (*s == '/' || *s == '\\') b = s + 1;
    return b;
}

/* Central directory only: names, sizes and stored CRCs, no decompression. */
static int list_zip(const uint8_t *z, size_t n, zent **out, int *count) {
    size_t i, eocd = (size_t)-1;
    uint32_t cd_off;
    uint16_t entries, e;
    zent *list;
    int k = 0;
    if (n < 22) return -1;
    for (i = n - 22 + 1; i-- > 0 && n - i <= 22 + 65535;) {
        if (ru32(z + i) == 0x06054b50u) {
            eocd = i;
            break;
        }
    }
    if (eocd == (size_t)-1) return -1;
    entries = ru16(z + eocd + 10);
    cd_off = ru32(z + eocd + 16);
    list = (zent *)calloc(entries ? entries : 1, sizeof *list);
    if (!list) return -1;
    for (e = 0; e < entries; e++) {
        uint16_t nl, el, cl;
        char name[512];
        if ((uint64_t)cd_off + 46 > n || ru32(z + cd_off) != 0x02014b50u) break;
        nl = ru16(z + cd_off + 28);
        el = ru16(z + cd_off + 30);
        cl = ru16(z + cd_off + 32);
        if ((uint64_t)cd_off + 46 + nl > n) break;
        if (nl < sizeof name) {
            memcpy(name, z + cd_off + 46, nl);
            name[nl] = 0;
            if (nl && name[nl - 1] != '/') {
                fmt(list[k].base, sizeof list[k].base, "%s", base_of(name));
                list[k].crc = ru32(z + cd_off + 16);
                list[k].size = ru32(z + cd_off + 24);
                k++;
            }
        }
        cd_off += 46u + nl + el + cl;
    }
    *out = list;
    *count = k;
    return 0;
}

typedef struct mscore {
    int needed, found, bad_size, bad_crc;
    char first_problem[96];
} mscore;

static void score_game(const ap_game *g, const zent *list, int n, mscore *s) {
    int nroms = 0, r, i;
    const leland_rom *roms = leland_roms(g->machine, &nroms);
    memset(s, 0, sizeof *s);
    s->needed = nroms;
    for (r = 0; r < nroms; r++) {
        const zent *hit = NULL;
        size_t pl = strlen(roms[r].name);
        for (i = 0; i < n && !hit; i++) {
            if (roms[r].prefix ? strncmp(list[i].base, roms[r].name, pl) == 0
                               : strcmp(list[i].base, roms[r].name) == 0)
                hit = &list[i];
        }
        if (!hit) {
            if (!s->first_problem[0]) fmt(s->first_problem, sizeof s->first_problem, "missing %s", roms[r].name);
            continue;
        }
        s->found++;
        if (hit->size != roms[r].size) {
            s->bad_size++;
            if (!s->first_problem[0]) fmt(s->first_problem, sizeof s->first_problem, "%s has the wrong size", hit->base);
        } else {
            uint32_t want = leland_rom_crc(hit->base);
            if (want && want != hit->crc) {
                s->bad_crc++;
                if (!s->first_problem[0]) fmt(s->first_problem, sizeof s->first_problem, "%s has a different CRC", hit->base);
            }
        }
    }
}

static void stem_of(const char *filename, char *stem, size_t n) {
    const char *b = filename ? base_of(filename) : "";
    char *dot;
    size_t i;
    fmt(stem, n, "%s", b);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    for (i = 0; stem[i]; i++)
        if (stem[i] >= 'A' && stem[i] <= 'Z') stem[i] = (char)(stem[i] - 'A' + 'a');
}

static const char *supported_list =
    "ArcadePort can currently port games on the " AP_BOARD_FAMILY " board:\n"
    "  - Super Off-Road (offroad.zip)\n"
    "  - Super Off-Road Track-Pak (offroadt.zip)\n";

void ap_identify_mem(const uint8_t *zip, size_t size, const char *filename, ap_ident *out) {
    zent *list = NULL;
    int n = 0, i, best = -1, complete_best = -1;
    mscore sc[8];
    char stem[96];
    memset(out, 0, sizeof *out);
    stem_of(filename, stem, sizeof stem);
    if (!zip || list_zip(zip, size, &list, &n) != 0) {
        out->status = AP_ID_NOT_ZIP;
        fmt(out->rom_check, sizeof out->rom_check, "Not a zip archive");
        fmt(out->message, sizeof out->message,
            "This file is not a zip archive, or it is damaged.\n"
            "Drop the MAME romset .zip itself (for example offroad.zip), not a folder or a 7z/rar file.");
        return;
    }
    out->zip_entries = n;
    for (i = 0; i < NGAMES; i++) {
        int is_stem = strcmp(stem, g_games[i].set) == 0;
        score_game(&g_games[i], list, n, &sc[i]);
        if (sc[i].found == sc[i].needed && !sc[i].bad_size && !sc[i].bad_crc) {
            if (complete_best < 0 || is_stem) complete_best = i;
        }
        if (best < 0 || sc[i].found * 1000 / sc[i].needed > sc[best].found * 1000 / sc[best].needed ||
            (is_stem && sc[i].found * 2 >= sc[i].needed))
            best = i;
    }
    free(list);
    if (complete_best >= 0) {
        const ap_game *g = &g_games[complete_best];
        out->status = AP_ID_OK;
        out->game = g;
        out->roms_needed = sc[complete_best].needed;
        out->roms_found = sc[complete_best].found;
        for (i = 0; i < NGAMES; i++) {
            if (i == complete_best || sc[i].found != sc[i].needed || sc[i].bad_size || sc[i].bad_crc) continue;
            if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
            strncat(out->also, g_games[i].title, sizeof out->also - strlen(out->also) - 1);
        }
        fmt(out->rom_check, sizeof out->rom_check, "OK - all %d ROMs present, sizes and CRCs match MAME", out->roms_needed);
        fmt(out->message, sizeof out->message, "%s is ready to port.%s%s%s", g->title,
            out->also[0] ? "\nThis zip also contains: " : "", out->also, out->also[0] ? "" : "");
        return;
    }
    if (best >= 0 && sc[best].found * 2 >= sc[best].needed) {
        const ap_game *g = &g_games[best];
        mscore *s = &sc[best];
        out->status = AP_ID_BAD_ROMS;
        out->game = g;
        out->roms_needed = s->needed;
        out->roms_found = s->found;
        out->roms_bad_size = s->bad_size;
        out->roms_bad_crc = s->bad_crc;
        fmt(out->rom_check, sizeof out->rom_check, "Problem - %d of %d ROMs found, %d wrong size, %d bad CRC",
            s->found, s->needed, s->bad_size, s->bad_crc);
        fmt(out->message, sizeof out->message,
            "This looks like %s, but the ROM check failed (%s).\n"
            "The zip must match the current MAME romset. A split or older set may lack files; "
            "use a merged or non-merged set, or rebuild the zip with a ROM manager.",
            g->title, s->first_problem);
        return;
    }
    out->status = AP_ID_UNSUPPORTED;
    fmt(out->rom_check, sizeof out->rom_check, "Not a supported game");
    fmt(out->message, sizeof out->message,
        "\"%s\" is not a game ArcadePort can port yet.\n%s"
        "Every new arcade board needs its CPUs, video and sound emulated and checked against MAME "
        "before games on it can be ported. More boards will follow.",
        filename ? base_of(filename) : "This zip", supported_list);
}

void ap_identify_file(const char *path, ap_ident *out) {
    size_t n = 0;
    uint8_t *buf = ap_read_file(path, &n);
    if (!buf) {
        memset(out, 0, sizeof *out);
        out->status = AP_ID_UNREADABLE;
        fmt(out->rom_check, sizeof out->rom_check, "Could not read the file");
        fmt(out->message, sizeof out->message,
            "The file could not be opened. Check that it still exists and is not in use by another program.");
        return;
    }
    ap_identify_mem(buf, n, path, out);
    free(buf);
}

static int write_readme(const char *outdir, const ap_game *g, const char *file_name, int dll) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    /* One README per game, so two games can share a folder. */
    fmt(path, sizeof path, "%s%c%s README.txt", outdir, AP_SEP, stem);
    f = ap_fopen(path, "wb");
    if (!f) return -1;
    fprintf(f,
            "%s - private standalone copy built with ArcadePort\r\n"
            "\r\n"
            "This is a personal copy made from your own MAME zip. It contains the\r\n"
            "game's ROM data: do not upload or share it.\r\n"
            "\r\n"
            "Run %s. It boots straight into the game; no zip is needed.\r\n"
            "%s"
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, maximized, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "  %s.nv    EEPROM and battery RAM (settings, high scores)\r\n"
            "\r\n"
            "Drag the window border to resize: the picture stays 4:3 and fills the\r\n"
            "window. Maximized or fullscreen, it is centred with bars.\r\n"
            "Video > Integer scale switches to whole-number scaling.\r\n"
            "Keys: arrows steer, Z gas, X nitro, 5 coin, 1/2 start, F11 FPS display.\r\n",
            g->title, file_name, dll ? "Keep SDL2.dll in the same folder as the exe.\r\n" : "",
            stem, stem, g->set);
    fclose(f);
    return 0;
}

int ap_pack(const ap_pack_opts *o, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    const ap_game *g = ap_game_for(o->machine);
    leland_t *board;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    if (out_path && out_n) out_path[0] = 0;
    if (!g || !o->runtime || !o->runtime_size || !o->file_name || !o->file_name[0]) {
        fmt(msg, msg_n, "Nothing to build: missing game, runtime or file name.");
        return -1;
    }
    if (strchr(o->file_name, '/') || strchr(o->file_name, '\\')) {
        fmt(msg, msg_n, "The output file name must not contain a folder.");
        return -1;
    }
    if (ap_has_trailer(o->runtime, o->runtime_size)) {
        fmt(msg, msg_n, "The runtime already has a game attached; use the clean runtime.");
        return -1;
    }
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) {
        fmt(msg, msg_n, "Could not read %s.", o->zip_path);
        return -1;
    }
    board = leland_create(o->machine);
    if (!board) {
        free(zip);
        fmt(msg, msg_n, "Out of memory.");
        return -1;
    }
    if (leland_load_zip_mem(board, zip, zn, err, sizeof err) != 0) {
        free(zip);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        leland_destroy(board);
        return -1;
    }
    free(zip);
    if (strstr(leland_load_log(board), "MISMATCH")) {
        fmt(msg, msg_n, "ROM check failed (a CRC differs from the MAME set); nothing was written.");
        leland_destroy(board);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        leland_destroy(board);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        leland_destroy(board);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto write_fail;
    at0 = ftell(exe);
    if (leland_write_gamebin(board, exe) != 0) goto write_fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size;
    tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16);
    tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto write_fail;
    if (fclose(exe) != 0) {
        exe = NULL;
        goto write_fail;
    }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    if (o->emit_c) {
        char bp[1100];
        FILE *f;
        fmt(bp, sizeof bp, "%s%cboot.c", o->outdir, AP_SEP);
        f = ap_fopen(bp, "w");
        if (f) {
            fprintf(f, "/* Translated master entry, for study only. The exe runs the interpreter. */\n");
            leland_emit_master(board, f, 32);
            fclose(f);
        }
    }
    write_readme(o->outdir, g, o->file_name, o->needs_sdl_dll);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).", g->title, path,
        (unsigned long)(o->runtime_size + size + 8), size);
    leland_destroy(board);
    return 0;
write_fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    leland_destroy(board);
    return -1;
}

/* Shared "bring your own zip" logic: identify a MAME zip and build a
   standalone exe from it. Used by the arcadeport-pack CLI and by the
   Windows ArcadePort Builder GUI, so both behave the same. Paths are UTF-8
   (wide-char file APIs are used on Windows). Nothing here contains ROM data. */
#ifndef ARCADEPORT_PACKCORE_H
#define ARCADEPORT_PACKCORE_H

#include "arcadeport/boards/leland.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct ap_game {
    leland_machine machine;
    const char *set;      /* MAME set name: offroad */
    const char *title;    /* Super Off-Road */
    const char *exe_name; /* SuperOffRoad (no extension) */
} ap_game;

#define AP_BOARD_FAMILY "Leland Super Off-Road"

typedef enum ap_id_status {
    AP_ID_OK = 0,      /* a supported game, every ROM present and matching */
    AP_ID_BAD_ROMS,    /* a supported game, but ROMs missing, wrong size or bad CRC */
    AP_ID_UNSUPPORTED, /* a zip, but not a game we can port yet */
    AP_ID_NOT_ZIP,     /* not a zip archive, or damaged */
    AP_ID_UNREADABLE   /* could not open or read the file */
} ap_id_status;

typedef struct ap_ident {
    ap_id_status status;
    const ap_game *game;  /* set for AP_ID_OK and AP_ID_BAD_ROMS */
    int roms_needed, roms_found, roms_bad_size, roms_bad_crc;
    int zip_entries;
    char also[256];       /* other supported sets fully present in the zip */
    char rom_check[160];  /* one line: "All 23 ROMs present, CRCs match" */
    char message[640];    /* friendly explanation, lines separated by \n */
} ap_ident;

const ap_game *ap_games(int *count);
const ap_game *ap_game_for(leland_machine machine);
const ap_game *ap_game_by_set(const char *set);

FILE *ap_fopen(const char *path_utf8, const char *mode);
/* Whole file into a malloc'd buffer, or NULL. */
uint8_t *ap_read_file(const char *path_utf8, size_t *size);
int ap_mkdirs(const char *path_utf8);
int ap_has_trailer(const uint8_t *exe, size_t size);

/* filename may be NULL; its stem (offroadt.zip -> offroadt) breaks ties. */
void ap_identify_mem(const uint8_t *zip, size_t size, const char *filename, ap_ident *out);
void ap_identify_file(const char *path_utf8, ap_ident *out);

typedef struct ap_pack_opts {
    const char *zip_path;    /* UTF-8 */
    leland_machine machine;
    const char *outdir;      /* UTF-8, created if missing */
    const char *file_name;   /* output file name, e.g. "SuperOffRoad.exe" */
    const uint8_t *runtime;  /* the clean ROM-free runtime exe */
    size_t runtime_size;
    int emit_c;              /* also write boot.c */
    int needs_sdl_dll;       /* README says to keep SDL2.dll beside the exe */
} ap_pack_opts;

/* Returns 0 on success; out_path gets the written exe, msg a summary or the
   error. The zip must pass the CRC check. */
int ap_pack(const ap_pack_opts *o, char *out_path, size_t out_n, char *msg, size_t msg_n);

/* Region/version choices: every supported set whose ROMs are fully present
   and CRC-clean in the zip (a merged avsp.zip lists its six regions).
   Returns the count; out gets up to max pointers into the game table. */
int ap_variants_file(const char *path_utf8, const ap_game **out, int max);
int ap_is_cps2(leland_machine machine);
int ap_is_pacman(leland_machine machine);
int ap_is_galaga(leland_machine machine);
int ap_is_williams(leland_machine machine);
int ap_is_atarivec(leland_machine machine);
int ap_is_cps1(leland_machine machine);
int ap_is_dkong(leland_machine machine);
int ap_is_invaders(leland_machine machine);
int ap_is_frogger(leland_machine machine);
int ap_is_centiped(leland_machine machine);
int ap_is_midtunit(leland_machine machine);
int ap_is_simpsons(leland_machine machine);
/* Board name for the Builder: "Namco Pac-Man", "Namco Galaga", "Williams Gen-1", "Atari Vector", "Capcom CPS-2" or the Leland family. */
const char *ap_board_label(const ap_game *g);

/* Per-system compatibility table (tools/make_compat.py output, deflate). */
typedef struct ap_compat ap_compat;
ap_compat *ap_compat_open(const uint8_t *zz, size_t n);
void ap_compat_close(ap_compat *c);
/* Looks up set (following the clone parent if the set itself is absent).
   verdict[6]: 0 yes, 1 maybe, 2 no, for Windows, PlayStation, Saturn,
   Saturn + 4 MB, Dreamcast, N64. reason[6] point into the table.
   Returns 1 if found. */
int ap_compat_lookup(const ap_compat *c, const char *set, int verdict[6], const char *reason[6],
                     char *found_as, size_t found_n);
const char *ap_compat_system(int i);
/* Set names a zip may stand for: its file stem. */
void ap_set_from_filename(const char *filename, char *stem, size_t n);

#endif

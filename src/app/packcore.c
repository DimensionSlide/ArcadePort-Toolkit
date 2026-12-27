#include "arcadeport/packcore.h"
#include "arcadeport/boards/cps2.h"
#include "arcadeport/boards/pacman.h"
#include "arcadeport/boards/galaga.h"
#include "arcadeport/boards/williams.h"
#include "arcadeport/boards/atarivec.h"
#include "arcadeport/boards/cps1.h"
#include "arcadeport/boards/dkong.h"
#include "arcadeport/boards/invaders.h"
#include "arcadeport/boards/frogger.h"
#include "arcadeport/boards/centiped.h"
#include "arcadeport/boards/midtunit.h"
#include "arcadeport/boards/simpsons.h"
#include "arcadeport/boards/tmnt.h"
#include "arcadeport/boards/model2.h"
#include <zlib.h>

#define NCPS2 33
static const ap_game g_cps2_games[NCPS2];
static int cps2_set_ok(int id, const uint8_t *zip, size_t zn);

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

/* Namco Pac-Man board (Phase 10): the table is built once from the board's
   own set list (names and titles only). */
#define NPM_MAX 64
static ap_game g_pm_games[NPM_MAX];
static char g_pm_exe[NPM_MAX][64];
static int g_pm_n;
static void pm_init(void) {
    int i, k;
    if (g_pm_n) return;
    g_pm_n = pacman_set_count();
    if (g_pm_n > NPM_MAX) g_pm_n = NPM_MAX;
    for (i = 0; i < g_pm_n; i++) {
        const char *t = pacman_title((pacman_machine)(PACMAN_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_pm_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_pm_exe[i][o - 1] != '_') g_pm_exe[i][o++] = '_';
                up = 0;
                g_pm_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ') up = 1;
        }
        g_pm_exe[i][o] = 0;
        g_pm_games[i].machine = (leland_machine)(PACMAN_FIRST + i);
        g_pm_games[i].set = pacman_set_name((pacman_machine)(PACMAN_FIRST + i));
        g_pm_games[i].title = pacman_title((pacman_machine)(PACMAN_FIRST + i));
        g_pm_games[i].exe_name = g_pm_exe[i];
    }
}

/* Namco Galaga board (Phase 11: Galaga and Dig Dug): the table is built once from the board's
   own set list (names and titles only). */
#define NGG_MAX 32
static ap_game g_gg_games[NGG_MAX];
static char g_gg_exe[NGG_MAX][64];
static int g_gg_n;
static void gg_init(void) {
    int i, k;
    if (g_gg_n) return;
    g_gg_n = galaga_set_count();
    if (g_gg_n > NGG_MAX) g_gg_n = NGG_MAX;
    for (i = 0; i < g_gg_n; i++) {
        const char *t = galaga_title((galaga_machine)(GALAGA_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_gg_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_gg_exe[i][o - 1] != '_') g_gg_exe[i][o++] = '_';
                up = 0;
                g_gg_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ') up = 1;
        }
        g_gg_exe[i][o] = 0;
        g_gg_games[i].machine = (leland_machine)(GALAGA_FIRST + i);
        g_gg_games[i].set = galaga_set_name((galaga_machine)(GALAGA_FIRST + i));
        g_gg_games[i].title = galaga_title((galaga_machine)(GALAGA_FIRST + i));
        g_gg_games[i].exe_name = g_gg_exe[i];
    }
}

/* Namco Galaga board (Phase 11: Galaga and Dig Dug): the table is built once from the board's
   own set list (names and titles only). */
#define NWM_MAX 32
static ap_game g_wm_games[NWM_MAX];
static char g_wm_exe[NWM_MAX][64];
static int g_wm_n;
static void wm_init(void) {
    int i, k;
    if (g_wm_n) return;
    g_wm_n = williams_set_count();
    if (g_wm_n > NWM_MAX) g_wm_n = NWM_MAX;
    for (i = 0; i < g_wm_n; i++) {
        const char *t = williams_title((williams_machine)(WILLIAMS_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_wm_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_wm_exe[i][o - 1] != '_') g_wm_exe[i][o++] = '_';
                up = 0;
                g_wm_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ') up = 1;
        }
        g_wm_exe[i][o] = 0;
        g_wm_games[i].machine = (leland_machine)(WILLIAMS_FIRST + i);
        g_wm_games[i].set = williams_set_name((williams_machine)(WILLIAMS_FIRST + i));
        g_wm_games[i].title = williams_title((williams_machine)(WILLIAMS_FIRST + i));
        g_wm_games[i].exe_name = g_wm_exe[i];
    }
}

/* Atari vector boards (Phase 13: Asteroids, Tempest, Star Wars): same table built from the board set list. */
#define NAV_MAX 32
static ap_game g_av_games[NAV_MAX];
static char g_av_exe[NAV_MAX][64];
static int g_av_n;
static void av_init(void) {
    int i, k;
    if (g_av_n) return;
    g_av_n = atarivec_set_count();
    if (g_av_n > NAV_MAX) g_av_n = NAV_MAX;
    for (i = 0; i < g_av_n; i++) {
        const char *t = atarivec_title((atarivec_machine)(ATARIVEC_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_av_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_av_exe[i][o - 1] != '_') g_av_exe[i][o++] = '_';
                up = 0;
                g_av_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ') up = 1;
        }
        g_av_exe[i][o] = 0;
        g_av_games[i].machine = (leland_machine)(ATARIVEC_FIRST + i);
        g_av_games[i].set = atarivec_set_name((atarivec_machine)(ATARIVEC_FIRST + i));
        g_av_games[i].title = atarivec_title((atarivec_machine)(ATARIVEC_FIRST + i));
        g_av_games[i].exe_name = g_av_exe[i];
    }
}

/* Capcom CPS-1 (Phase 14: Street Fighter II family): table built from the board set list. */
#define NC1_MAX 32
static ap_game g_c1_games[NC1_MAX];
static char g_c1_exe[NC1_MAX][64];
static int g_c1_n;
static void c1_init(void) {
    int i, k;
    if (g_c1_n) return;
    g_c1_n = cps1_set_count();
    if (g_c1_n > NC1_MAX) g_c1_n = NC1_MAX;
    for (i = 0; i < g_c1_n; i++) {
        const char *t = cps1_title((cps1_machine)(CPS1_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_c1_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_c1_exe[i][o - 1] != '_') g_c1_exe[i][o++] = '_';
                up = 0;
                g_c1_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ' || c == ':') up = 1;
        }
        g_c1_exe[i][o] = 0;
        g_c1_games[i].machine = (leland_machine)(CPS1_FIRST + i);
        g_c1_games[i].set = cps1_set_name((cps1_machine)(CPS1_FIRST + i));
        g_c1_games[i].title = cps1_title((cps1_machine)(CPS1_FIRST + i));
        g_c1_games[i].exe_name = g_c1_exe[i];
    }
}

/* Nintendo Donkey Kong (Phase 15): table built from the board set list. */
#define NDK_MAX 32
static ap_game g_dk_games[NDK_MAX];
static char g_dk_exe[NDK_MAX][64];
static int g_dk_n;
static void dk_init(void) {
    int i, k;
    if (g_dk_n) return;
    g_dk_n = dkong_set_count();
    if (g_dk_n > NDK_MAX) g_dk_n = NDK_MAX;
    for (i = 0; i < g_dk_n; i++) {
        const char *t = dkong_title((dkong_machine)(DKONG_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_dk_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_dk_exe[i][o - 1] != '_') g_dk_exe[i][o++] = '_';
                up = 0;
                g_dk_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ' || c == ':') up = 1;
        }
        g_dk_exe[i][o] = 0;
        g_dk_games[i].machine = (leland_machine)(DKONG_FIRST + i);
        g_dk_games[i].set = dkong_set_name((dkong_machine)(DKONG_FIRST + i));
        g_dk_games[i].title = dkong_title((dkong_machine)(DKONG_FIRST + i));
        g_dk_games[i].exe_name = g_dk_exe[i];
    }
}

/* Taito / Midway Space Invaders (Phase 15): table built from the board set list. */
#define NIV_MAX 32
static ap_game g_iv_games[NIV_MAX];
static char g_iv_exe[NIV_MAX][64];
static int g_iv_n;
static void iv_init(void) {
    int i, k;
    if (g_iv_n) return;
    g_iv_n = invaders_set_count();
    if (g_iv_n > NIV_MAX) g_iv_n = NIV_MAX;
    for (i = 0; i < g_iv_n; i++) {
        const char *t = invaders_title((invaders_machine)(INVADERS_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_iv_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_iv_exe[i][o - 1] != '_') g_iv_exe[i][o++] = '_';
                up = 0;
                g_iv_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ' || c == ':') up = 1;
        }
        g_iv_exe[i][o] = 0;
        g_iv_games[i].machine = (leland_machine)(INVADERS_FIRST + i);
        g_iv_games[i].set = invaders_set_name((invaders_machine)(INVADERS_FIRST + i));
        g_iv_games[i].title = invaders_title((invaders_machine)(INVADERS_FIRST + i));
        g_iv_games[i].exe_name = g_iv_exe[i];
    }
}

/* Konami Frogger (Phase 15): table built from the board set list. */
#define NFR_MAX 32
static ap_game g_fr_games[NFR_MAX];
static char g_fr_exe[NFR_MAX][64];
static int g_fr_n;
static void fr_init(void) {
    int i, k;
    if (g_fr_n) return;
    g_fr_n = frogger_set_count();
    if (g_fr_n > NFR_MAX) g_fr_n = NFR_MAX;
    for (i = 0; i < g_fr_n; i++) {
        const char *t = frogger_title((frogger_machine)(FROGGER_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_fr_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_fr_exe[i][o - 1] != '_') g_fr_exe[i][o++] = '_';
                up = 0;
                g_fr_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ' || c == ':') up = 1;
        }
        g_fr_exe[i][o] = 0;
        g_fr_games[i].machine = (leland_machine)(FROGGER_FIRST + i);
        g_fr_games[i].set = frogger_set_name((frogger_machine)(FROGGER_FIRST + i));
        g_fr_games[i].title = frogger_title((frogger_machine)(FROGGER_FIRST + i));
        g_fr_games[i].exe_name = g_fr_exe[i];
    }
}

/* Atari Centipede (Phase 15): table built from the board set list. */
#define NCP_MAX 32
static ap_game g_cp_games[NCP_MAX];
static char g_cp_exe[NCP_MAX][64];
static int g_cp_n;
static void cp_init(void) {
    int i, k;
    if (g_cp_n) return;
    g_cp_n = centiped_set_count();
    if (g_cp_n > NCP_MAX) g_cp_n = NCP_MAX;
    for (i = 0; i < g_cp_n; i++) {
        const char *t = centiped_title((centiped_machine)(CENTIPED_FIRST + i));
        size_t o = 0;
        int up = 0;
        for (k = 0; t[k] && o + 1 < sizeof g_cp_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_cp_exe[i][o - 1] != '_') g_cp_exe[i][o++] = '_';
                up = 0;
                g_cp_exe[i][o++] = c;
            } else if (c == '(' || c == ',' || c == ' ' || c == ':') up = 1;
        }
        g_cp_exe[i][o] = 0;
        g_cp_games[i].machine = (leland_machine)(CENTIPED_FIRST + i);
        g_cp_games[i].set = centiped_set_name((centiped_machine)(CENTIPED_FIRST + i));
        g_cp_games[i].title = centiped_title((centiped_machine)(CENTIPED_FIRST + i));
        g_cp_games[i].exe_name = g_cp_exe[i];
    }
}

int ap_is_pacman(leland_machine machine) { return pacman_is_machine((int)machine); }
int ap_is_galaga(leland_machine machine) { return galaga_is_machine((int)machine); }
int ap_is_williams(leland_machine machine) { return williams_is_machine((int)machine); }
int ap_is_atarivec(leland_machine machine) { return atarivec_is_machine((int)machine); }
int ap_is_cps1(leland_machine machine) { return cps1_is_machine((int)machine); }
int ap_is_dkong(leland_machine machine) { return dkong_is_machine((int)machine); }
int ap_is_invaders(leland_machine machine) { return invaders_is_machine((int)machine); }
int ap_is_frogger(leland_machine machine) { return frogger_is_machine((int)machine); }
/* Midway T-Unit (Phase 16): Mortal Kombat. */
#define NMT_MAX 32
static ap_game g_mt_games[NMT_MAX];
static char g_mt_exe[NMT_MAX][64];
static int g_mt_n;
static void mt_init(void) {
    int i;
    if (g_mt_n) return;
    g_mt_n = midtunit_set_count();
    if (g_mt_n > NMT_MAX) g_mt_n = NMT_MAX;
    for (i = 0; i < g_mt_n; i++) {
        const char *t = midtunit_title((midtunit_machine)(MIDTUNIT_FIRST + i));
        size_t o = 0, k;
        int up = 1;
        for (k = 0; t[k] && o + 1 < sizeof g_mt_exe[i]; k++) {
            char c = t[k];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
                if (up && o && g_mt_exe[i][o - 1] != '_') g_mt_exe[i][o++] = '_';
                if (up && c >= 'a' && c <= 'z') c = (char)(c - 32);
                g_mt_exe[i][o++] = c;
                up = 0;
            } else up = 1;
        }
        g_mt_exe[i][o] = 0;
        g_mt_games[i].machine = (leland_machine)(MIDTUNIT_FIRST + i);
        g_mt_games[i].set = midtunit_set_name((midtunit_machine)(MIDTUNIT_FIRST + i));
        g_mt_games[i].title = midtunit_title((midtunit_machine)(MIDTUNIT_FIRST + i));
        g_mt_games[i].exe_name = g_mt_exe[i];
    }
}

int ap_is_centiped(leland_machine machine) { return centiped_is_machine((int)machine); }
#define NSIMP_MAX 16
static ap_game g_sp_games[NSIMP_MAX];
static char g_sp_exe[NSIMP_MAX][64];
static int g_sp_n;
static void sp_init(void) {
    int i;
    if (g_sp_n) return;
    g_sp_n = simpsons_set_count();
    if (g_sp_n > NSIMP_MAX) g_sp_n = NSIMP_MAX;
    for (i = 0; i < g_sp_n; i++) {
        const char *t = simpsons_title((simpsons_machine)(SIMPSONS_FIRST + i));
        size_t o = 0, k;
        int up = 1;
        for (k = 0; t[k] && o + 1 < sizeof g_sp_exe[i]; k++) {
            char ch = t[k];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
                g_sp_exe[i][o++] = (up && ch >= 'a' && ch <= 'z') ? (char)(ch - 32) : ch;
                up = 0;
            } else up = 1;
        }
        g_sp_exe[i][o] = 0;
        g_sp_games[i].machine = (leland_machine)(SIMPSONS_FIRST + i);
        g_sp_games[i].set = simpsons_set_name((simpsons_machine)(SIMPSONS_FIRST + i));
        g_sp_games[i].title = simpsons_title((simpsons_machine)(SIMPSONS_FIRST + i));
        g_sp_games[i].exe_name = g_sp_exe[i];
    }
}
int ap_is_midtunit(leland_machine machine) { return midtunit_is_machine((int)machine); }
#define NTMNT_MAX 16
static ap_game g_tt_games[NTMNT_MAX];
static char g_tt_exe[NTMNT_MAX][96];
static int g_tt_n;
static void tt_init(void) {
    int i;
    if (g_tt_n) return;
    g_tt_n = tmnt_set_count();
    if (g_tt_n > NTMNT_MAX) g_tt_n = NTMNT_MAX;
    for (i = 0; i < g_tt_n; i++) {
        const char *t = tmnt_title((tmnt_machine)(TMNT_FIRST + i));
        size_t o = 0, k;
        int up = 1;
        for (k = 0; t[k] && o + 1 < sizeof g_tt_exe[i]; k++) {
            char ch = t[k];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
                g_tt_exe[i][o++] = (up && ch >= 'a' && ch <= 'z') ? (char)(ch - 32) : ch;
                up = 0;
            } else up = 1;
        }
        g_tt_exe[i][o] = 0;
        g_tt_games[i].machine = (leland_machine)(TMNT_FIRST + i);
        g_tt_games[i].set = tmnt_set_name((tmnt_machine)(TMNT_FIRST + i));
        g_tt_games[i].title = tmnt_title((tmnt_machine)(TMNT_FIRST + i));
        g_tt_games[i].exe_name = g_tt_exe[i];
    }
}
int ap_is_tmnt(leland_machine machine) { return tmnt_is_machine((int)machine); }
int ap_is_simpsons(leland_machine machine) { return simpsons_is_machine((int)machine); }
#define NM2_MAX 16
static ap_game g_m2_games[NM2_MAX];
static char g_m2_exe[NM2_MAX][64];
static int g_m2_n;
static void m2_init(void) {
    int i;
    if (g_m2_n) return;
    g_m2_n = model2_set_count();
    if (g_m2_n > NM2_MAX) g_m2_n = NM2_MAX;
    for (i = 0; i < g_m2_n; i++) {
        const char *t = model2_title((model2_machine)(MODEL2_FIRST + i));
        size_t o = 0, k;
        int up = 1;
        for (k = 0; t[k] && o + 1 < sizeof g_m2_exe[i]; k++) {
            char ch = t[k];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
                g_m2_exe[i][o++] = (up && ch >= 'a' && ch <= 'z') ? (char)(ch - 32) : ch;
                up = 0;
            } else up = 1;
        }
        g_m2_exe[i][o] = 0;
        g_m2_games[i].machine = (leland_machine)(MODEL2_FIRST + i);
        g_m2_games[i].set = model2_set_name((model2_machine)(MODEL2_FIRST + i));
        g_m2_games[i].title = model2_title((model2_machine)(MODEL2_FIRST + i));
        g_m2_games[i].exe_name = g_m2_exe[i];
    }
}
int ap_is_model2(leland_machine machine) { return model2_is_machine((int)machine); }

const char *ap_board_label(const ap_game *g) {
    if (g && ap_is_cps2(g->machine)) return "Capcom CPS-2";
    if (g && ap_is_pacman(g->machine)) return "Namco Pac-Man";
    if (g && ap_is_galaga(g->machine)) return "Namco Galaga";
    if (g && ap_is_williams(g->machine)) return "Williams Gen-1";
    if (g && ap_is_atarivec(g->machine)) return "Atari Vector";
    if (g && ap_is_cps1(g->machine)) return "Capcom CPS-1";
    if (g && ap_is_dkong(g->machine)) return "Nintendo Donkey Kong";
    if (g && ap_is_invaders(g->machine)) return "Taito / Midway Space Invaders";
    if (g && ap_is_frogger(g->machine)) return "Konami Frogger";
    if (g && ap_is_centiped(g->machine)) return "Atari Centipede";
    if (g && ap_is_midtunit(g->machine)) return "Midway T-Unit";
    if (g && ap_is_simpsons(g->machine)) return "Konami GX072";
    if (g && ap_is_model2(g->machine)) return "Sega Model 2";
    if (g && ap_is_tmnt(g->machine)) return "Konami TMNT";
    return AP_BOARD_FAMILY;
}

static const ap_game g_games[] = {
    {LELAND_OFFROAD, "offroad", "Super Off-Road", "SuperOffRoad"},
    {LELAND_OFFROADT, "offroadt", "Super Off-Road Track-Pak", "SuperOffRoadTrackPak"},
    {LELAND_OFFROADT2P, "offroadt2p", "Super Off-Road Track-Pak 2P", "SuperOffRoadTrackPak2P"},
};
#define NGAMES ((int)(sizeof g_games / sizeof g_games[0]))


const ap_game *ap_game_for(leland_machine machine) {
    int i;
    for (i = 0; i < NGAMES; i++)
        if (g_games[i].machine == machine) return &g_games[i];
    for (i = 0; i < NCPS2; i++)
        if ((int)g_cps2_games[i].machine == (int)machine) return &g_cps2_games[i];
    pm_init();
    for (i = 0; i < g_pm_n; i++)
        if ((int)g_pm_games[i].machine == (int)machine) return &g_pm_games[i];
    gg_init();
    for (i = 0; i < g_gg_n; i++)
        if ((int)g_gg_games[i].machine == (int)machine) return &g_gg_games[i];
    wm_init();
    for (i = 0; i < g_wm_n; i++)
        if ((int)g_wm_games[i].machine == (int)machine) return &g_wm_games[i];
    av_init();
    for (i = 0; i < g_av_n; i++)
        if ((int)g_av_games[i].machine == (int)machine) return &g_av_games[i];
    c1_init();
    for (i = 0; i < g_c1_n; i++)
        if ((int)g_c1_games[i].machine == (int)machine) return &g_c1_games[i];
    dk_init();
    for (i = 0; i < g_dk_n; i++)
        if ((int)g_dk_games[i].machine == (int)machine) return &g_dk_games[i];
    iv_init();
    for (i = 0; i < g_iv_n; i++)
        if ((int)g_iv_games[i].machine == (int)machine) return &g_iv_games[i];
    fr_init();
    for (i = 0; i < g_fr_n; i++)
        if ((int)g_fr_games[i].machine == (int)machine) return &g_fr_games[i];
    cp_init();
    for (i = 0; i < g_cp_n; i++)
        if ((int)g_cp_games[i].machine == (int)machine) return &g_cp_games[i];
    mt_init();
    for (i = 0; i < g_mt_n; i++)
        if ((int)g_mt_games[i].machine == (int)machine) return &g_mt_games[i];
    sp_init();
    for (i = 0; i < g_sp_n; i++)
        if ((int)g_sp_games[i].machine == (int)machine) return &g_sp_games[i];
    m2_init();
    for (i = 0; i < g_m2_n; i++)
        if ((int)g_m2_games[i].machine == (int)machine) return &g_m2_games[i];
    tt_init();
    for (i = 0; i < g_tt_n; i++)
        if ((int)g_tt_games[i].machine == (int)machine) return &g_tt_games[i];
    return NULL;
}

const ap_game *ap_game_by_set(const char *set) {
    int i;
    if (!set) return NULL;
    for (i = 0; i < NCPS2; i++)
        if (strcmp(g_cps2_games[i].set, set) == 0) return &g_cps2_games[i];
    for (i = 0; i < NGAMES; i++)
        if (strcmp(g_games[i].set, set) == 0) return &g_games[i];
    pm_init();
    for (i = 0; i < g_pm_n; i++)
        if (strcmp(g_pm_games[i].set, set) == 0) return &g_pm_games[i];
    gg_init();
    for (i = 0; i < g_gg_n; i++)
        if (strcmp(g_gg_games[i].set, set) == 0) return &g_gg_games[i];
    wm_init();
    for (i = 0; i < g_wm_n; i++)
        if (strcmp(g_wm_games[i].set, set) == 0) return &g_wm_games[i];
    av_init();
    for (i = 0; i < g_av_n; i++)
        if (strcmp(g_av_games[i].set, set) == 0) return &g_av_games[i];
    c1_init();
    for (i = 0; i < g_c1_n; i++)
        if (strcmp(g_c1_games[i].set, set) == 0) return &g_c1_games[i];
    dk_init();
    for (i = 0; i < g_dk_n; i++)
        if (strcmp(g_dk_games[i].set, set) == 0) return &g_dk_games[i];
    iv_init();
    for (i = 0; i < g_iv_n; i++)
        if (strcmp(g_iv_games[i].set, set) == 0) return &g_iv_games[i];
    fr_init();
    for (i = 0; i < g_fr_n; i++)
        if (strcmp(g_fr_games[i].set, set) == 0) return &g_fr_games[i];
    cp_init();
    for (i = 0; i < g_cp_n; i++)
        if (strcmp(g_cp_games[i].set, set) == 0) return &g_cp_games[i];
    mt_init();
    for (i = 0; i < g_mt_n; i++)
        if (strcmp(g_mt_games[i].set, set) == 0) return &g_mt_games[i];
    sp_init();
    for (i = 0; i < g_sp_n; i++)
        if (strcmp(g_sp_games[i].set, set) == 0) return &g_sp_games[i];
    m2_init();
    for (i = 0; i < g_m2_n; i++)
        if (strcmp(g_m2_games[i].set, set) == 0) return &g_m2_games[i];
    tt_init();
    for (i = 0; i < g_tt_n; i++)
        if (strcmp(g_tt_games[i].set, set) == 0) return &g_tt_games[i];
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
    "ArcadePort can currently port games on these boards:\n"
    "  - Leland: Super Off-Road, Super Off-Road Track-Pak\n"
    "  - Capcom CPS-2: Alien vs. Predator, Dungeons & Dragons: Tower of Doom / Shadow over Mystara\n"
    "  - Namco Pac-Man: Pac-Man, Puck Man, Ms. Pac-Man\n"
    "  - Namco Galaga: Galaga, Dig Dug\n"
    "  - Williams Gen-1: Defender, Joust, Robotron: 2084\n"
    "  - Atari Vector: Asteroids, Tempest, Star Wars\n";

/* Preferred set of a zip: Pac-Man (Midway), else Ms. Pac-Man, else the first. */
static const ap_game *pm_default(const uint8_t *zip, size_t size) {
    static const char *pref[2] = {"pacman", "mspacman"};
    int i, k;
    pm_init();
    for (k = 0; k < 2; k++)
        for (i = 0; i < g_pm_n; i++)
            if (strcmp(g_pm_games[i].set, pref[k]) == 0 && pacman_zip_set_ok((pacman_machine)(PACMAN_FIRST + i), zip, size))
                return &g_pm_games[i];
    for (i = 0; i < g_pm_n; i++)
        if (pacman_zip_set_ok((pacman_machine)(PACMAN_FIRST + i), zip, size)) return &g_pm_games[i];
    return NULL;
}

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
    if (complete_best < 0) {
        /* CPS-2 sets (Aliens vs. Predator regions). Prefer the zip stem. */
        const ap_game *pick = NULL;
        int nv = 0;
        for (i = 0; i < NCPS2; i++) {
            if (!cps2_set_ok(16 + i, zip, size)) continue;
            nv++;
            if (!pick || strcmp(stem, g_cps2_games[i].set) == 0) pick = &g_cps2_games[i];
        }
        if (pick) {
            out->status = AP_ID_OK;
            out->game = pick;
            for (i = 0; i < NCPS2; i++) {
                if (&g_cps2_games[i] == pick || !cps2_set_ok(16 + i, zip, size)) continue;
                if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                strncat(out->also, g_cps2_games[i].set, sizeof out->also - strlen(out->also) - 1);
            }
            fmt(out->rom_check, sizeof out->rom_check, "OK - all CPS-2 ROMs and the decryption key present, CRCs match MAME");
            fmt(out->message, sizeof out->message, "%s is ready to port (Capcom CPS-2).%s%s%s",
                pick->title, out->also[0] ? "\nOther regions in this zip: " : "", out->also,
                nv > 1 ? "\nPick the region/version to port." : "");
            return;
        }
        {
            /* Namco Pac-Man board: Pac-Man / Puck Man and Ms. Pac-Man families.
               puckman.zip defaults to Pac-Man (Midway, the US set); a zip named
               like one of its sets (mspacman.zip) defaults to that set. */
            const ap_game *pm_pick = NULL;
            int nvp = 0;
            pm_init();
            for (i = 0; i < g_pm_n; i++) {
                if (!pacman_zip_set_ok((pacman_machine)(PACMAN_FIRST + i), zip, size)) continue;
                nvp++;
                if (strcmp(stem, g_pm_games[i].set) == 0 && strcmp(stem, "puckman") != 0) { pm_pick = &g_pm_games[i]; break; }
            }
            if (!pm_pick && nvp) pm_pick = pm_default(zip, size);
            if (pm_pick) {
                out->status = AP_ID_OK;
                out->game = pm_pick;
                for (i = 0; i < g_pm_n; i++) {
                    if (&g_pm_games[i] == pm_pick || !pacman_zip_set_ok((pacman_machine)(PACMAN_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_pm_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_pm_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all ROMs and PROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Namco Pac-Man board).%s%s%s",
                    pm_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvp > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Namco Galaga board: Galaga and Dig Dug families. A zip named like
               one of its sets (galaga.zip, digdug.zip) defaults to that set;
               otherwise Galaga (rev. B), then Dig Dug (rev 2), then the first. */
            const ap_game *gg_pick = NULL;
            int nvg = 0, k;
            static const char *gpref[2] = {"galaga", "digdug"};
            gg_init();
            for (i = 0; i < g_gg_n; i++) {
                if (!galaga_zip_set_ok((galaga_machine)(GALAGA_FIRST + i), zip, size)) continue;
                nvg++;
                if (!gg_pick && strcmp(stem, g_gg_games[i].set) == 0) gg_pick = &g_gg_games[i];
            }
            for (k = 0; !gg_pick && nvg && k < 2; k++)
                for (i = 0; i < g_gg_n; i++)
                    if (strcmp(g_gg_games[i].set, gpref[k]) == 0 && galaga_zip_set_ok((galaga_machine)(GALAGA_FIRST + i), zip, size)) { gg_pick = &g_gg_games[i]; break; }
            for (i = 0; !gg_pick && nvg && i < g_gg_n; i++)
                if (galaga_zip_set_ok((galaga_machine)(GALAGA_FIRST + i), zip, size)) gg_pick = &g_gg_games[i];
            if (gg_pick) {
                out->status = AP_ID_OK;
                out->game = gg_pick;
                for (i = 0; i < g_gg_n; i++) {
                    if (&g_gg_games[i] == gg_pick || !galaga_zip_set_ok((galaga_machine)(GALAGA_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_gg_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_gg_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all ROMs and PROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Namco Galaga board).%s%s%s",
                    gg_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvg > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Williams Gen-1 board (Phase 12): Defender, Joust, Robotron: 2084 families. A zip
               named like one of its sets (joust.zip) defaults to that set; otherwise
               Robotron, then Joust, then Defender, then the first complete set. */
            const ap_game *wm_pick = NULL;
            int nvw = 0, k;
            static const char *gpref[3] = {"robotron", "joust", "defender"};
            wm_init();
            for (i = 0; i < g_wm_n; i++) {
                if (!williams_zip_set_ok((williams_machine)(WILLIAMS_FIRST + i), zip, size)) continue;
                nvw++;
                if (!wm_pick && strcmp(stem, g_wm_games[i].set) == 0) wm_pick = &g_wm_games[i];
            }
            for (k = 0; !wm_pick && nvw && k < 3; k++)
                for (i = 0; i < g_wm_n; i++)
                    if (strcmp(g_wm_games[i].set, gpref[k]) == 0 && williams_zip_set_ok((williams_machine)(WILLIAMS_FIRST + i), zip, size)) { wm_pick = &g_wm_games[i]; break; }
            for (i = 0; !wm_pick && nvw && i < g_wm_n; i++)
                if (williams_zip_set_ok((williams_machine)(WILLIAMS_FIRST + i), zip, size)) wm_pick = &g_wm_games[i];
            if (wm_pick) {
                out->status = AP_ID_OK;
                out->game = wm_pick;
                for (i = 0; i < g_wm_n; i++) {
                    if (&g_wm_games[i] == wm_pick || !williams_zip_set_ok((williams_machine)(WILLIAMS_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_wm_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_wm_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all ROMs and PROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Williams Gen-1 board).%s%s%s",
                    wm_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvw > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Atari vector boards (Phase 13): Asteroids, Tempest, Star Wars. A zip named like one
               of its sets (tempest.zip) defaults to that set; otherwise Asteroids, then Tempest,
               then Star Wars. */
            const ap_game *av_pick = NULL;
            int nva = 0, k;
            static const char *gpref[3] = {"asteroid", "tempest", "starwars"};
            av_init();
            for (i = 0; i < g_av_n; i++) {
                if (!atarivec_zip_set_ok((atarivec_machine)(ATARIVEC_FIRST + i), zip, size)) continue;
                nva++;
                if (!av_pick && strcmp(stem, g_av_games[i].set) == 0) av_pick = &g_av_games[i];
            }
            for (k = 0; !av_pick && nva && k < 3; k++)
                for (i = 0; i < g_av_n; i++)
                    if (strcmp(g_av_games[i].set, gpref[k]) == 0 && atarivec_zip_set_ok((atarivec_machine)(ATARIVEC_FIRST + i), zip, size)) { av_pick = &g_av_games[i]; break; }
            for (i = 0; !av_pick && nva && i < g_av_n; i++)
                if (atarivec_zip_set_ok((atarivec_machine)(ATARIVEC_FIRST + i), zip, size)) av_pick = &g_av_games[i];
            if (av_pick) {
                out->status = AP_ID_OK;
                out->game = av_pick;
                for (i = 0; i < g_av_n; i++) {
                    if (&g_av_games[i] == av_pick || !atarivec_zip_set_ok((atarivec_machine)(ATARIVEC_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_av_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_av_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all ROMs and PROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Atari vector board).%s%s%s",
                    av_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nva > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Capcom CPS-1 (Phase 14): Street Fighter II, Champion Edition, Hyper Fighting.
               A zip named like one of its sets (sf2ce.zip) defaults to that set; otherwise the
               first set that is fully present (parents come first in the table). */
            const ap_game *c1_pick = NULL;
            int nvc = 0;
            c1_init();
            for (i = 0; i < g_c1_n; i++) {
                if (!cps1_zip_set_ok((cps1_machine)(CPS1_FIRST + i), zip, size)) continue;
                nvc++;
                if (!c1_pick && strcmp(stem, g_c1_games[i].set) == 0) c1_pick = &g_c1_games[i];
            }
            for (i = 0; !c1_pick && nvc && i < g_c1_n; i++)
                if (cps1_zip_set_ok((cps1_machine)(CPS1_FIRST + i), zip, size)) c1_pick = &g_c1_games[i];
            if (c1_pick) {
                out->status = AP_ID_OK;
                out->game = c1_pick;
                for (i = 0; i < g_c1_n; i++) {
                    if (&g_c1_games[i] == c1_pick || !cps1_zip_set_ok((cps1_machine)(CPS1_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_c1_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_c1_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all CPS-1 ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Capcom CPS-1).%s%s%s",
                    c1_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Nintendo Donkey Kong (Phase 15): Donkey Kong.
               A zip named like one of its sets (sf2ce.zip) defaults to that set; otherwise the
               first set that is fully present (parents come first in the table). */
            const ap_game *dk_pick = NULL;
            int nvc = 0;
            dk_init();
            for (i = 0; i < g_dk_n; i++) {
                if (!dkong_zip_set_ok((dkong_machine)(DKONG_FIRST + i), zip, size)) continue;
                nvc++;
                if (!dk_pick && strcmp(stem, g_dk_games[i].set) == 0) dk_pick = &g_dk_games[i];
            }
            for (i = 0; !dk_pick && nvc && i < g_dk_n; i++)
                if (dkong_zip_set_ok((dkong_machine)(DKONG_FIRST + i), zip, size)) dk_pick = &g_dk_games[i];
            if (dk_pick) {
                out->status = AP_ID_OK;
                out->game = dk_pick;
                for (i = 0; i < g_dk_n; i++) {
                    if (&g_dk_games[i] == dk_pick || !dkong_zip_set_ok((dkong_machine)(DKONG_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_dk_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_dk_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all Donkey Kong ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Nintendo Donkey Kong).%s%s%s",
                    dk_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Taito / Midway Space Invaders (Phase 15): Space Invaders.
               A zip named like one of its sets (sitv.zip) defaults to that set; otherwise the
               first set that is fully present (parents come first in the table). */
            const ap_game *iv_pick = NULL;
            int nvc = 0;
            iv_init();
            for (i = 0; i < g_iv_n; i++) {
                if (!invaders_zip_set_ok((invaders_machine)(INVADERS_FIRST + i), zip, size)) continue;
                nvc++;
                if (!iv_pick && strcmp(stem, g_iv_games[i].set) == 0) iv_pick = &g_iv_games[i];
            }
            for (i = 0; !iv_pick && nvc && i < g_iv_n; i++)
                if (invaders_zip_set_ok((invaders_machine)(INVADERS_FIRST + i), zip, size)) iv_pick = &g_iv_games[i];
            if (iv_pick) {
                out->status = AP_ID_OK;
                out->game = iv_pick;
                for (i = 0; i < g_iv_n; i++) {
                    if (&g_iv_games[i] == iv_pick || !invaders_zip_set_ok((invaders_machine)(INVADERS_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_iv_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_iv_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all Space Invaders ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Taito / Midway Space Invaders).%s%s%s",
                    iv_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Konami Frogger (Phase 15): Frogger.
               A zip named like one of its sets (sitv.zip) defaults to that set; otherwise the
               first set that is fully present (parents come first in the table). */
            const ap_game *fr_pick = NULL;
            int nvc = 0;
            fr_init();
            for (i = 0; i < g_fr_n; i++) {
                if (!frogger_zip_set_ok((frogger_machine)(FROGGER_FIRST + i), zip, size)) continue;
                nvc++;
                if (!fr_pick && strcmp(stem, g_fr_games[i].set) == 0) fr_pick = &g_fr_games[i];
            }
            for (i = 0; !fr_pick && nvc && i < g_fr_n; i++)
                if (frogger_zip_set_ok((frogger_machine)(FROGGER_FIRST + i), zip, size)) fr_pick = &g_fr_games[i];
            if (fr_pick) {
                out->status = AP_ID_OK;
                out->game = fr_pick;
                for (i = 0; i < g_fr_n; i++) {
                    if (&g_fr_games[i] == fr_pick || !frogger_zip_set_ok((frogger_machine)(FROGGER_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_fr_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_fr_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all Frogger ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Konami Frogger).%s%s%s",
                    fr_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        {
            /* Atari Centipede (Phase 15): Centipede.
               A zip named like one of its sets (sitv.zip) defaults to that set; otherwise the
               first set that is fully present (parents come first in the table). */
            const ap_game *cp_pick = NULL;
            int nvc = 0;
            cp_init();
            for (i = 0; i < g_cp_n; i++) {
                if (!centiped_zip_set_ok((centiped_machine)(CENTIPED_FIRST + i), zip, size)) continue;
                nvc++;
                if (!cp_pick && strcmp(stem, g_cp_games[i].set) == 0) cp_pick = &g_cp_games[i];
            }
            for (i = 0; !cp_pick && nvc && i < g_cp_n; i++)
                if (centiped_zip_set_ok((centiped_machine)(CENTIPED_FIRST + i), zip, size)) cp_pick = &g_cp_games[i];
            if (cp_pick) {
                out->status = AP_ID_OK;
                out->game = cp_pick;
                for (i = 0; i < g_cp_n; i++) {
                    if (&g_cp_games[i] == cp_pick || !centiped_zip_set_ok((centiped_machine)(CENTIPED_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_cp_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_cp_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all Centipede ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Atari Centipede).%s%s%s",
                    cp_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
        /* Midway T-Unit (Phase 16): Mortal Kombat */
        {
            const ap_game *mt_pick = NULL;
            int nvc = 0, i;
            mt_init();
            for (i = 0; i < g_mt_n; i++) {
                if (!midtunit_zip_set_ok((midtunit_machine)(MIDTUNIT_FIRST + i), zip, size)) continue;
                nvc++;
                if (!mt_pick && strcmp(stem, g_mt_games[i].set) == 0) mt_pick = &g_mt_games[i];
            }
            for (i = 0; !mt_pick && nvc && i < g_mt_n; i++)
                if ((strcmp(g_mt_games[i].set, "mk") == 0 || strcmp(g_mt_games[i].set, "nbajam") == 0 || strcmp(g_mt_games[i].set, "mk2") == 0) && midtunit_zip_set_ok((midtunit_machine)(MIDTUNIT_FIRST + i), zip, size)) mt_pick = &g_mt_games[i];
            for (i = 0; !mt_pick && nvc && i < g_mt_n; i++)
                if (midtunit_zip_set_ok((midtunit_machine)(MIDTUNIT_FIRST + i), zip, size)) mt_pick = &g_mt_games[i];
            if (!mt_pick) {
                const ap_game *sp_pick = NULL;
                int snvc = 0;
                sp_init();
                for (i = 0; i < g_sp_n; i++) {
                    if (!simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, size)) continue;
                    snvc++;
                    /* a zip named simpsons.zip is the merged zip: use the 2P default below */
                    if (!sp_pick && strcmp(stem, "simpsons") != 0 && strcmp(stem, g_sp_games[i].set) == 0) sp_pick = &g_sp_games[i];
                }
                /* Phase 20: default to the 2-player World set, where coin + start opens the
                   character select (the 4-player sets tie each coin slot to one character). */
                for (i = 0; !sp_pick && snvc && i < g_sp_n; i++)
                    if (strcmp(g_sp_games[i].set, "simpsons2p") == 0 && simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, size)) sp_pick = &g_sp_games[i];
                for (i = 0; !sp_pick && snvc && i < g_sp_n; i++)
                    if (strcmp(g_sp_games[i].set, "simpsons") == 0 && simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, size)) sp_pick = &g_sp_games[i];
                for (i = 0; !sp_pick && snvc && i < g_sp_n; i++)
                    if (simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, size)) sp_pick = &g_sp_games[i];
                if (sp_pick) {
                    out->status = AP_ID_OK;
                    out->game = sp_pick;
                    for (i = 0; i < g_sp_n; i++) {
                        if (&g_sp_games[i] == sp_pick || !simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, size)) continue;
                        if (strlen(out->also) + strlen(g_sp_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                        if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                        strncat(out->also, g_sp_games[i].set, sizeof out->also - strlen(out->also) - 1);
                    }
                    return;
                }
                {
                    const ap_game *m2_pick = NULL;
                    int m2nvc = 0;
                    m2_init();
                    for (i = 0; i < g_m2_n; i++) {
                        if (!model2_zip_set_ok((model2_machine)(MODEL2_FIRST + i), zip, size)) continue;
                        m2nvc++;
                        if (!m2_pick && strcmp(stem, g_m2_games[i].set) == 0) m2_pick = &g_m2_games[i];
                    }
                    for (i = 0; !m2_pick && m2nvc && i < g_m2_n; i++)
                        if (strcmp(g_m2_games[i].set, "daytona") == 0 && model2_zip_set_ok((model2_machine)(MODEL2_FIRST + i), zip, size)) m2_pick = &g_m2_games[i];
                    for (i = 0; !m2_pick && m2nvc && i < g_m2_n; i++)
                        if (model2_zip_set_ok((model2_machine)(MODEL2_FIRST + i), zip, size)) m2_pick = &g_m2_games[i];
                    if (m2_pick) {
                        out->status = AP_ID_OK;
                        out->game = m2_pick;
                        for (i = 0; i < g_m2_n; i++) {
                            if (&g_m2_games[i] == m2_pick || !model2_zip_set_ok((model2_machine)(MODEL2_FIRST + i), zip, size)) continue;
                            if (strlen(out->also) + strlen(g_m2_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                            if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                            strncat(out->also, g_m2_games[i].set, sizeof out->also - strlen(out->also) - 1);
                        }
                        fmt(out->rom_check, sizeof out->rom_check, "OK - all Sega Model 2 ROMs present, CRCs match MAME");
                        fmt(out->message, sizeof out->message, "%s is ready to port (Sega Model 2).%s%s%s",
                            m2_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                            m2nvc > 1 ? "\nPick the version to port." : "");
                        return;
                    }
                }
                    {
                        const ap_game *tt_pick = NULL;
                        int ttnvc = 0;
                        tt_init();
                        for (i = 0; i < g_tt_n; i++) {
                            if (!tmnt_zip_set_ok((tmnt_machine)(TMNT_FIRST + i), zip, size)) continue;
                            ttnvc++;
                            if (!tt_pick && strcmp(stem, g_tt_games[i].set) == 0) tt_pick = &g_tt_games[i];
                        }
                        for (i = 0; !tt_pick && ttnvc && i < g_tt_n; i++)
                            if (strcmp(g_tt_games[i].set, "tmnt") == 0) tt_pick = &g_tt_games[i];
                        for (i = 0; !tt_pick && ttnvc && i < g_tt_n; i++) tt_pick = &g_tt_games[i];
                        if (tt_pick) {
                            out->status = AP_ID_OK;
                            out->game = tt_pick;
                            for (i = 0; i < g_tt_n; i++) {
                                if (&g_tt_games[i] == tt_pick || !tmnt_zip_set_ok((tmnt_machine)(TMNT_FIRST + i), zip, size)) continue;
                                if (strlen(out->also) + strlen(g_tt_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                                if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                                strncat(out->also, g_tt_games[i].set, sizeof out->also - strlen(out->also) - 1);
                            }
                            fmt(out->rom_check, sizeof out->rom_check, "OK - all Konami TMNT ROMs present, CRCs match MAME");
                            fmt(out->message, sizeof out->message, "%s is ready to port (Konami TMNT).%s%s%s",
                                tt_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                                ttnvc > 1 ? "\nPick the version to port." : "");
                            return;
                        }
                    }
            }
            if (mt_pick) {
                out->status = AP_ID_OK;
                out->game = mt_pick;
                for (i = 0; i < g_mt_n; i++) {
                    if (&g_mt_games[i] == mt_pick || !midtunit_zip_set_ok((midtunit_machine)(MIDTUNIT_FIRST + i), zip, size)) continue;
                    if (strlen(out->also) + strlen(g_mt_games[i].set) + 4 > 200) { strncat(out->also, ", ...", sizeof out->also - strlen(out->also) - 1); break; }
                    if (out->also[0]) strncat(out->also, ", ", sizeof out->also - strlen(out->also) - 1);
                    strncat(out->also, g_mt_games[i].set, sizeof out->also - strlen(out->also) - 1);
                }
                fmt(out->rom_check, sizeof out->rom_check, "OK - all Midway T-Unit ROMs present, CRCs match MAME");
                fmt(out->message, sizeof out->message, "%s is ready to port (Midway T-Unit).%s%s%s",
                    mt_pick->title, out->also[0] ? "\nOther versions in this zip: " : "", out->also,
                    nvc > 1 ? "\nPick the version to port." : "");
                return;
            }
        }
    }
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

static int write_readme_pacman(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "The picture is portrait 224x288, like the upright cabinet. The window opens\r\n"
            "at about half the screen height; drag its border to resize (it keeps the\r\n"
            "shape), or press Alt+Enter for fullscreen. Video > Integer scale keeps\r\n"
            "every pixel the same size.\r\n"
            "Keys: arrows move, 5 coin, 1 / 2 start 1 / 2 players. Player 2: R F D G.\r\n"
            "Game > Controls... (Input menu) rebinds keys and gamepads for both players.\r\n",
            g->title, file_name, stem, stem);
    fclose(f);
    return 0;
}

static int pack_pacman(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    pacman_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = pacman_create((pacman_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (pacman_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); pacman_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(pacman_load_log(b), "MISMATCH") || strstr(pacman_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        pacman_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        pacman_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        pacman_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (pacman_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_pacman(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    pacman_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    pacman_destroy(b);
    return -1;
}

static int write_readme_galaga(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "The picture is portrait 224x288, like the upright cabinet. The window opens\r\n"
            "at about half the screen height; drag its border to resize (it keeps the\r\n"
            "shape), or press Alt+Enter for fullscreen. Video > Integer scale keeps\r\n"
            "every pixel the same size.\r\n"
            "%s"
            "Game > Controls... (Input menu) rebinds keys and gamepads for both players.\r\n",
            g->title, file_name, stem, stem,
            galaga_is_digdug((galaga_machine)(int)g->machine)
                ? "Keys: arrows move, Ctrl pump, 5 coin, 1 / 2 start 1 / 2 players. Player 2: R F D G, A pump.\r\n"
                : "Keys: Left / Right arrows move, Ctrl fire, 5 coin, 1 / 2 start 1 / 2 players. Player 2: D G, A fire.\r\n");
    fclose(f);
    return 0;
}

static int pack_galaga(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    galaga_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = galaga_create((galaga_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (galaga_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); galaga_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(galaga_load_log(b), "MISMATCH") || strstr(galaga_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        galaga_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        galaga_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        galaga_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (galaga_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_galaga(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    galaga_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    galaga_destroy(b);
    return -1;
}

static int write_readme_williams(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "  %s.nv    battery-backed CMOS: high scores and the game's settings\r\n"
            "\r\n"
            "The picture is landscape 292x240 like the cabinet monitor. The window opens\r\n"
            "at about half the screen height; drag its border to resize (it keeps the\r\n"
            "shape), or press Alt+Enter for fullscreen. Video > Integer scale keeps\r\n"
            "every pixel the same size.\r\n"
            "%s"
            "Game > Controls... (Input menu) rebinds keys and gamepads.\r\n",
            g->title, file_name, stem, stem, stem,
            williams_kind((williams_machine)(int)g->machine) == WILLIAMS_DEFENDER
                ? "Keys: Up / Down arrows move, Left = Reverse, Right = Thrust, Ctrl fire, Space smart bomb, Z hyperspace, 5 coin, 1 / 2 start.\r\n"
                : williams_kind((williams_machine)(int)g->machine) == WILLIAMS_JOUST
                ? "Keys: Left / Right arrows, Ctrl flap, 5 coin, 1 start. Player 2: A D, W flap, 6 coin, 2 start.\r\n"
                : "Keys: W A S D move, I J K L fire (arrows and numpad also work), 5 coin, 1 / 2 start. Gamepad: left stick or D-pad moves, right stick or Y A X B fires.\r\n");
    fclose(f);
    return 0;
}

static int pack_williams(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    williams_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = williams_create((williams_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (williams_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); williams_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(williams_load_log(b), "MISMATCH") || strstr(williams_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        williams_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        williams_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        williams_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (williams_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_williams(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    williams_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    williams_destroy(b);
    return -1;
}

static int write_readme_atarivec(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    int kind = atarivec_kind((atarivec_machine)(int)g->machine);
    char nvline[200];
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
    if (kind == ATARIVEC_ASTEROIDS) nvline[0] = 0;
    else fmt(nvline, sizeof nvline, "  %s.nv    battery-backed %s: high scores and settings\r\n", stem, kind == ATARIVEC_TEMPEST ? "EAROM" : "NOVRAM");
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "%s"
            "\r\n"
            "The picture is drawn as anti-aliased vector lines with a soft phosphor glow.\r\n"
            "Drag the window border to resize (it keeps the shape), or press Alt+Enter for\r\n"
            "fullscreen. Game > Controls... (Input menu) rebinds keys and gamepads.\r\n"
            "%s",
            g->title, file_name, stem, stem,
            nvline,
            kind == ATARIVEC_ASTEROIDS
                ? "Keys: Left / Right rotate, Up thrust, Ctrl fire, Space hyperspace, 5 coin, 1 / 2 start. Gamepad: D-pad or left stick rotates, A fire, B thrust, Y hyperspace.\r\n"
                : kind == ATARIVEC_TEMPEST
                ? "Keys: Left / Right spin the claw (hold to speed up), Ctrl fire, Space superzapper, 5 coin, 1 / 2 start. Gamepad: left stick or D-pad spins, A fire, B superzapper. Mouse: click the picture to capture it, move sideways to spin, left button fires, right button superzaps, Esc releases.\r\n"
                : "Keys: arrows or W A S D move the crosshair, Ctrl fires, 5 coin (press fire to start). Gamepad: left stick or D-pad steers, A fires. Mouse: click the picture to capture it, move to steer, left button fires, Esc releases.\r\n");
    fclose(f);
    return 0;
}

static int pack_atarivec(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    atarivec_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = atarivec_create((atarivec_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (atarivec_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); atarivec_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(atarivec_load_log(b), "MISMATCH") || strstr(atarivec_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        atarivec_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        atarivec_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        atarivec_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (atarivec_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_atarivec(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    atarivec_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    atarivec_destroy(b);
    return -1;
}

static int write_readme_cps1(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "Keys, player 1: arrows move, A S D = Jab / Strong / Fierce punch, Z X C = Short / Forward /\r\n"
            "Roundhouse kick, 5 coin, 1 start. Player 2: I K J L move, U O P punches, N M comma kicks,\r\n"
            "6 coin, 2 start. Gamepad: D-pad or left stick moves, X Y LB = punches, A B RB = kicks,\r\n"
            "Back = coin, Start = start. Game > Controls... rebinds everything.\r\n"
            "Drag the window border to resize (it keeps the 4:3 shape), or press Alt+Enter for fullscreen.\r\n",
            g->title, file_name, stem, stem);
    fclose(f);
    return 0;
}

static int pack_cps1(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    cps1_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = cps1_create((cps1_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (cps1_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); cps1_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(cps1_load_log(b), "MISMATCH") || strstr(cps1_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        cps1_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        cps1_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        cps1_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (cps1_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_cps1(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    cps1_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    cps1_destroy(b);
    return -1;
}

static int write_readme_dkong(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "Keys, player 1: arrows move, Space = jump, 5 coin, 1 start. Player 2: R F D G move,\r\n"
            "Q jump, 6 coin, 2 start. Gamepad: D-pad or left stick moves, A = jump, Back = coin,\r\n"
            "Start = start. Game > Controls... rebinds everything.\r\n"
            "Drag the window border to resize (it keeps the portrait shape), or press Alt+Enter for fullscreen.\r\n",
            g->title, file_name, stem, stem);
    fclose(f);
    return 0;
}

static int pack_dkong(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    dkong_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = dkong_create((dkong_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (dkong_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); dkong_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(dkong_load_log(b), "MISMATCH") || strstr(dkong_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        dkong_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        dkong_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        dkong_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (dkong_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_dkong(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    dkong_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    dkong_destroy(b);
    return -1;
}

static int write_readme_invaders(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "Keys, player 1: Left/Right arrows move, Space = fire, 5 coin, 1 start (2 = two players). Player 2:\r\n"
            "D G move, Q fire, 6 coin, 2 start. Gamepad: D-pad or left stick moves, A = fire, Back = coin,\r\n"
            "Start = start. Game > Controls... rebinds everything.\r\n"
            "Drag the window border to resize (it keeps the portrait shape), or press Alt+Enter for fullscreen.\r\n",
            g->title, file_name, stem, stem);
    fclose(f);
    return 0;
}

static int pack_invaders(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    invaders_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = invaders_create((invaders_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (invaders_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); invaders_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(invaders_load_log(b), "MISMATCH") || strstr(invaders_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        invaders_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        invaders_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        invaders_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (invaders_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_invaders(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    invaders_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    invaders_destroy(b);
    return -1;
}

static int write_readme_frogger(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "\r\n"
            "Keys, player 1: arrow keys hop, 5 coin, 1 start (2 = two players). Player 2:\r\n"
            "D G move, Q fire, 6 coin, 2 start. Gamepad: D-pad or left stick moves, A = fire, Back = coin,\r\n"
            "Start = start. Game > Controls... rebinds everything.\r\n"
            "Drag the window border to resize (it keeps the portrait shape), or press Alt+Enter for fullscreen.\r\n",
            g->title, file_name, stem, stem);
    fclose(f);
    return 0;
}

static int pack_frogger(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    frogger_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = frogger_create((frogger_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (frogger_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); frogger_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(frogger_load_log(b), "MISMATCH") || strstr(frogger_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        frogger_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        frogger_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        frogger_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (frogger_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_frogger(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    frogger_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    frogger_destroy(b);
    return -1;
}

static int write_readme_centiped(const char *outdir, const ap_game *g, const char *file_name) {
    char path[1100], stem[256];
    char *dot;
    FILE *f;
    fmt(stem, sizeof stem, "%s", file_name);
    dot = strrchr(stem, '.');
    if (dot) *dot = 0;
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
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "  %s.nv    high-score memory (the EAROM)\r\n"
            "\r\n"
            "Trackball: move the mouse over the game, or use the arrow keys / gamepad D-pad or left stick.\r\n"
            "Keys, player 1: arrows move, Space or a mouse button = fire, 5 coin, 1 start (2 = two players).\r\n"
            "Player 2: R F D G move, Q fire, 6 coin, 2 start. Gamepad: A = fire, Back = coin, Start = start.\r\n"
            "Game > Controls... rebinds everything. High scores are kept in %s.nv next to the exe.\r\n"
            "Drag the window border to resize (it keeps the portrait shape), or press Alt+Enter for fullscreen.\r\n",
            g->title, file_name, stem, stem, stem, stem);
    fclose(f);
    return 0;
}

static int pack_centiped(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    centiped_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = centiped_create((centiped_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (centiped_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); centiped_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(centiped_load_log(b), "MISMATCH") || strstr(centiped_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        centiped_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        centiped_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        centiped_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (centiped_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_centiped(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    centiped_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    centiped_destroy(b);
    return -1;
}

static int pack_cps2(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    cps2_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = cps2_create((cps2_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (cps2_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); cps2_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(cps2_load_log(b), "MISMATCH") || strstr(cps2_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM or the key is missing or differs from the MAME set); nothing was written.");
        cps2_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        cps2_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        cps2_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (cps2_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme(o->outdir, g, o->file_name, o->needs_sdl_dll);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    cps2_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    cps2_destroy(b);
    return -1;
}

static int write_readme_midtunit(const char *outdir, const ap_game *g, const char *file_name) {
    char p[1100], stem[256];
    FILE *f;
    const char *dot;
    size_t n;
    fmt(p, sizeof p, "%s%cREADME.txt", outdir, AP_SEP);
    dot = strrchr(file_name, '.');
    n = dot ? (size_t)(dot - file_name) : strlen(file_name);
    if (n >= sizeof stem) n = sizeof stem - 1;
    memcpy(stem, file_name, n);
    stem[n] = 0;
    f = ap_fopen(p, "wb");
    if (!f) return -1;
    if (midtunit_is_nbajam((midtunit_machine)(int)g->machine)) {
        fprintf(f,
            "%s  (built with ArcadePort, Midway T-Unit)\r\n"
            "========================================================================\r\n"
            "Run %s. It boots straight into the game; no zip is needed.\r\n"
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "  %s.nv    battery-backed CMOS memory (records and cabinet settings)\r\n"
            "\r\n"
            "First launch: if %s.nv does not exist yet, ArcadePort initializes the\r\n"
            "factory CMOS automatically on startup and saves %s.nv.\r\n"
            "\r\n"
            "Player 1 keys: Arrows move, Z=Shoot/Block, X=Pass/Steal, C=Turbo, 5=Coin, 1=Start.\r\n"
            "Player 2 keys: W/S/A/D move, F=Shoot/Block, G=Pass/Steal, H=Turbo, 6=Coin, 2=Start.\r\n"
            "Player 3 keys: I/K/J/L move, U=Shoot/Block, O=Pass/Steal, P=Turbo, 7=Coin, 3=Start.\r\n"
            "Player 4 keys: Numpad 8/5/4/6 move, KP1=Shoot/Block, KP2=Pass/Steal, KP3=Turbo, 8=Coin, 4=Start.\r\n"
            "Gamepads (up to 4): D-pad/Left Stick move, A=Shoot/Block, B=Pass/Steal, X=Turbo, Back=Coin, Start=Start.\r\n"
            "Input > Controls... rebinds all 4 players. Alt+Enter toggles fullscreen.\r\n",
            g->title, file_name, stem, stem, stem, stem, stem);
    } else {
        fprintf(f,
            "%s  (built with ArcadePort, Midway T-Unit)\r\n"
            "========================================================================\r\n"
            "Run %s. It boots straight into the game; no zip is needed.\r\n"
            "Files it creates next to itself (keep the folder writable):\r\n"
            "  %s.ini   window size, fullscreen, video/audio/controls settings\r\n"
            "  %s.log   load report and timing lines\r\n"
            "  %s.nv    battery-backed CMOS memory (scores and cabinet settings)\r\n"
            "\r\n"
            "First launch: if %s.nv does not exist yet, ArcadePort initializes the\r\n"
            "factory CMOS automatically on startup and saves %s.nv.\r\n"
            "\r\n"
            "Player 1 keys: Arrows move, A=High Punch, S=Block, D=High Kick,\r\n"
            "  Z=Low Punch, X=Low Kick, C=Block 2, 5=Coin, 1=Start.\r\n"
            "Player 2 keys: I/K/J/L move, U=High Punch, O=Block, P=High Kick,\r\n"
            "  N=Low Punch, M=Low Kick, ,=Block 2, 6=Coin, 2=Start.\r\n"
            "Gamepads: D-pad or Left Stick move, X=HP, Y=Block, LB=HK, A=LP, B=LK,\r\n"
            "  RB=Block 2, Back=Coin, Start=Start.\r\n"
            "Input > Controls... rebinds both players. Alt+Enter toggles fullscreen.\r\n",
            g->title, file_name, stem, stem, stem, stem, stem);
    }
    fclose(f);
    return 0;
}

static int pack_midtunit(const ap_pack_opts *o, const ap_game *g, char *out_path, size_t out_n, char *msg, size_t msg_n) {
    midtunit_t *b;
    uint8_t *zip;
    size_t zn = 0;
    char err[200], path[1100];
    FILE *exe;
    long at0, at1;
    uint32_t size;
    uint8_t tail[8];
    zip = ap_read_file(o->zip_path, &zn);
    if (!zip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
    b = midtunit_create((midtunit_machine)(int)o->machine);
    if (!b) { free(zip); fmt(msg, msg_n, "Out of memory."); return -1; }
    if (midtunit_load_zip_mem(b, zip, zn, err, sizeof err) != 0) {
        free(zip); midtunit_destroy(b);
        fmt(msg, msg_n, "The zip could not be loaded: %s.", err);
        return -1;
    }
    free(zip);
    if (strstr(midtunit_load_log(b), "MISMATCH") || strstr(midtunit_load_log(b), "MISSING")) {
        fmt(msg, msg_n, "ROM check failed (a ROM is missing or differs from the MAME set); nothing was written.");
        midtunit_destroy(b);
        return -1;
    }
    if (ap_mkdirs(o->outdir) != 0) {
        fmt(msg, msg_n, "Could not create or write to the folder %s.", o->outdir);
        midtunit_destroy(b);
        return -1;
    }
    fmt(path, sizeof path, "%s%c%s", o->outdir, AP_SEP, o->file_name);
    exe = ap_fopen(path, "wb");
    if (!exe) {
        fmt(msg, msg_n, "Could not write %s (is it still running?).", path);
        midtunit_destroy(b);
        return -1;
    }
    if (fwrite(o->runtime, 1, o->runtime_size, exe) != o->runtime_size) goto fail;
    at0 = ftell(exe);
    if (midtunit_write_gamebin(b, exe) != 0) goto fail;
    at1 = ftell(exe);
    size = (uint32_t)(at1 - at0);
    tail[0] = (uint8_t)size; tail[1] = (uint8_t)(size >> 8);
    tail[2] = (uint8_t)(size >> 16); tail[3] = (uint8_t)(size >> 24);
    memcpy(tail + 4, "APGX", 4);
    if (fwrite(tail, 1, 8, exe) != 8) goto fail;
    if (fclose(exe) != 0) { exe = NULL; goto fail; }
#ifndef _WIN32
    chmod(path, 0755);
#endif
    write_readme_midtunit(o->outdir, g, o->file_name);
    if (out_path) fmt(out_path, out_n, "%s", path);
    fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
        g->title, path, (unsigned long)(o->runtime_size + size + 8), size);
    midtunit_destroy(b);
    return 0;
fail:
    if (exe) fclose(exe);
    remove(path);
    fmt(msg, msg_n, "Writing %s failed (disk full or no permission?).", path);
    midtunit_destroy(b);
    return -1;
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
    if (g && ap_is_cps2(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size)) {
        if (out_path && out_n) out_path[0] = 0;
        return pack_cps2(o, g, out_path, out_n, msg, msg_n);
    }
    if (g && ap_is_galaga(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_galaga(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_williams(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_williams(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_cps1(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_cps1(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_dkong(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_dkong(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_invaders(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_invaders(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_frogger(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_frogger(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_centiped(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_centiped(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_midtunit(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_midtunit(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_model2(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size)) {
        model2_t *mb; uint8_t *mzip; size_t mzn = 0; char merr[200], mpath[1100];
        FILE *mexe; long mat0, mat1; uint32_t msize; uint8_t mtail[8];
        mzip = ap_read_file(o->zip_path, &mzn);
        if (!mzip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
        mb = model2_create((model2_machine)(int)o->machine);
        if (!mb) { free(mzip); return -1; }
        if (model2_load_zip_mem(mb, mzip, mzn, merr, sizeof merr) != 0) {
            free(mzip); model2_destroy(mb);
            fmt(msg, msg_n, "%s", merr); return -1;
        }
        free(mzip);
        if (ap_mkdirs(o->outdir) != 0) { model2_destroy(mb); fmt(msg, msg_n, "Could not create %s.", o->outdir); return -1; }
        fmt(mpath, sizeof mpath, "%s/%s", o->outdir, o->file_name);
        mexe = fopen(mpath, "wb");
        if (!mexe) { model2_destroy(mb); fmt(msg, msg_n, "Could not write %s.", mpath); return -1; }
        if (fwrite(o->runtime, 1, o->runtime_size, mexe) != o->runtime_size) { fclose(mexe); remove(mpath); model2_destroy(mb); return -1; }
        mat0 = ftell(mexe);
        if (model2_write_gamebin(mb, mexe) != 0) { fclose(mexe); remove(mpath); model2_destroy(mb); return -1; }
        mat1 = ftell(mexe);
        msize = (uint32_t)(mat1 - mat0);
        mtail[0] = (uint8_t)msize; mtail[1] = (uint8_t)(msize >> 8);
        mtail[2] = (uint8_t)(msize >> 16); mtail[3] = (uint8_t)(msize >> 24);
        memcpy(mtail + 4, "APGX", 4);
        if (fwrite(mtail, 1, 8, mexe) != 8) { fclose(mexe); remove(mpath); model2_destroy(mb); return -1; }
        fclose(mexe);
#ifndef _WIN32
        chmod(mpath, 0755);
#endif
        if (out_path) fmt(out_path, out_n, "%s", mpath);
        fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
            g->title, mpath, (unsigned long)(o->runtime_size + msize + 8), msize);
        model2_destroy(mb);
        return 0;
    }
    if (g && ap_is_tmnt(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size)) {
        tmnt_t *tb; uint8_t *tzip; size_t tzn = 0; char terr[200], tpath[1100];
        FILE *texe = NULL; long tat0, tat1; uint32_t tsize; uint8_t ttail[8];
        tzip = ap_read_file(o->zip_path, &tzn);
        if (!tzip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
        tb = tmnt_create((tmnt_machine)(int)o->machine);
        if (!tb) { free(tzip); fmt(msg, msg_n, "Out of memory."); return -1; }
        if (tmnt_load_zip_mem(tb, tzip, tzn, terr, sizeof terr) != 0) {
            free(tzip); tmnt_destroy(tb);
            fmt(msg, msg_n, "The zip could not be loaded: %s.", terr); return -1;
        }
        free(tzip);
        if (ap_mkdirs(o->outdir) != 0) { tmnt_destroy(tb); fmt(msg, msg_n, "Could not create %s.", o->outdir); return -1; }
        fmt(tpath, sizeof tpath, "%s%c%s", o->outdir, AP_SEP, o->file_name);
        texe = ap_fopen(tpath, "wb");
        if (!texe) { tmnt_destroy(tb); fmt(msg, msg_n, "Could not write %s.", tpath); return -1; }
        if (fwrite(o->runtime, 1, o->runtime_size, texe) != o->runtime_size) { fclose(texe); remove(tpath); tmnt_destroy(tb); return -1; }
        tat0 = ftell(texe);
        if (tmnt_write_gamebin(tb, texe) != 0) { fclose(texe); remove(tpath); tmnt_destroy(tb); return -1; }
        tat1 = ftell(texe);
        tsize = (uint32_t)(tat1 - tat0);
        ttail[0] = (uint8_t)tsize; ttail[1] = (uint8_t)(tsize >> 8);
        ttail[2] = (uint8_t)(tsize >> 16); ttail[3] = (uint8_t)(tsize >> 24);
        memcpy(ttail + 4, "APGX", 4);
        if (fwrite(ttail, 1, 8, texe) != 8) { fclose(texe); remove(tpath); tmnt_destroy(tb); return -1; }
        fclose(texe);
#ifndef _WIN32
        chmod(tpath, 0755);
#endif
        if (out_path) fmt(out_path, out_n, "%s", tpath);
        fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
            g->title, tpath, (unsigned long)(o->runtime_size + tsize + 8), tsize);
        tmnt_destroy(tb);
        return 0;
    }
    if (g && ap_is_simpsons(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size)) {
        simpsons_t *sb; uint8_t *szip; size_t szn = 0; char serr[200], spath[1100];
        FILE *sexe = NULL; long sat0, sat1; uint32_t ssize; uint8_t stail[8];
        szip = ap_read_file(o->zip_path, &szn);
        if (!szip) { fmt(msg, msg_n, "Could not read %s.", o->zip_path); return -1; }
        sb = simpsons_create((simpsons_machine)(int)o->machine);
        if (!sb) { free(szip); fmt(msg, msg_n, "Out of memory."); return -1; }
        if (simpsons_load_zip_mem(sb, szip, szn, serr, sizeof serr) != 0) {
            free(szip); simpsons_destroy(sb);
            fmt(msg, msg_n, "The zip could not be loaded: %s.", serr); return -1;
        }
        free(szip);
        if (ap_mkdirs(o->outdir) != 0) { simpsons_destroy(sb); fmt(msg, msg_n, "Could not create %s.", o->outdir); return -1; }
        fmt(spath, sizeof spath, "%s%c%s", o->outdir, AP_SEP, o->file_name);
        sexe = ap_fopen(spath, "wb");
        if (!sexe) { simpsons_destroy(sb); fmt(msg, msg_n, "Could not write %s.", spath); return -1; }
        if (fwrite(o->runtime, 1, o->runtime_size, sexe) != o->runtime_size) { fclose(sexe); remove(spath); simpsons_destroy(sb); return -1; }
        sat0 = ftell(sexe);
        if (simpsons_write_gamebin(sb, sexe) != 0) { fclose(sexe); remove(spath); simpsons_destroy(sb); return -1; }
        sat1 = ftell(sexe);
        ssize = (uint32_t)(sat1 - sat0);
        stail[0] = (uint8_t)ssize; stail[1] = (uint8_t)(ssize >> 8);
        stail[2] = (uint8_t)(ssize >> 16); stail[3] = (uint8_t)(ssize >> 24);
        memcpy(stail + 4, "APGX", 4);
        if (fwrite(stail, 1, 8, sexe) != 8) { fclose(sexe); remove(spath); simpsons_destroy(sb); return -1; }
        fclose(sexe);
#ifndef _WIN32
        chmod(spath, 0755);
#endif
        if (out_path) fmt(out_path, out_n, "%s", spath);
        fmt(msg, msg_n, "Built %s: %s (%lu bytes, game image %u bytes).",
            g->title, spath, (unsigned long)(o->runtime_size + ssize + 8), ssize);
        simpsons_destroy(sb);
        return 0;
    }
    if (g && ap_is_atarivec(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_atarivec(o, g, out_path, out_n, msg, msg_n);
    if (g && ap_is_pacman(g->machine) && o->runtime && o->runtime_size && o->file_name && o->file_name[0] &&
        !strchr(o->file_name, '/') && !strchr(o->file_name, '\\') && !ap_has_trailer(o->runtime, o->runtime_size))
        return pack_pacman(o, g, out_path, out_n, msg, msg_n);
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

/* ---------------- CPS-2 (Aliens vs. Predator) and region choices ---------- */

static const ap_game g_cps2_games[] = {
    {(leland_machine)CPS2_AVSP, "avsp", "Alien vs. Predator (Europe)", "AvP_Europe"},
    {(leland_machine)CPS2_AVSPU, "avspu", "Alien vs. Predator (USA)", "AvP_USA"},
    {(leland_machine)CPS2_AVSPJ, "avspj", "Alien vs. Predator (Japan)", "AvP_Japan"},
    {(leland_machine)CPS2_AVSPA, "avspa", "Alien vs. Predator (Asia)", "AvP_Asia"},
    {(leland_machine)CPS2_AVSPH, "avsph", "Alien vs. Predator (Hispanic)", "AvP_Hispanic"},
    {(leland_machine)CPS2_AVSPD, "avspd", "Alien vs. Predator (Phoenix bootleg)", "AvP_Phoenix"},
    {(leland_machine)22, "ddsom", "Dungeons & Dragons: Shadow over Mystara (Europe 960619)", "DnD_ShadowoverMystara_Europe960619"},
    {(leland_machine)23, "ddsoma", "Dungeons & Dragons: Shadow over Mystara (Asia 960619)", "DnD_ShadowoverMystara_Asia960619"},
    {(leland_machine)24, "ddsomar1", "Dungeons & Dragons: Shadow over Mystara (Asia 960208)", "DnD_ShadowoverMystara_Asia960208"},
    {(leland_machine)25, "ddsomb", "Dungeons & Dragons: Shadow over Mystara (Brazil 960223)", "DnD_ShadowoverMystara_Brazil960223"},
    {(leland_machine)26, "ddsomh", "Dungeons & Dragons: Shadow over Mystara (Hispanic 960223)", "DnD_ShadowoverMystara_Hispanic960223"},
    {(leland_machine)27, "ddsomj", "Dungeons & Dragons: Shadow over Mystara (Japan 960619)", "DnD_ShadowoverMystara_Japan960619"},
    {(leland_machine)28, "ddsomjr1", "Dungeons & Dragons: Shadow over Mystara (Japan 960223)", "DnD_ShadowoverMystara_Japan960223"},
    {(leland_machine)29, "ddsomjr2", "Dungeons & Dragons: Shadow over Mystara (Japan 960206)", "DnD_ShadowoverMystara_Japan960206"},
    {(leland_machine)30, "ddsomr1", "Dungeons & Dragons: Shadow over Mystara (Europe 960223)", "DnD_ShadowoverMystara_Europe960223"},
    {(leland_machine)31, "ddsomr2", "Dungeons & Dragons: Shadow over Mystara (Europe 960209)", "DnD_ShadowoverMystara_Europe960209"},
    {(leland_machine)32, "ddsomr3", "Dungeons & Dragons: Shadow over Mystara (Europe 960208)", "DnD_ShadowoverMystara_Europe960208"},
    {(leland_machine)33, "ddsomu", "Dungeons & Dragons: Shadow over Mystara (USA 960619)", "DnD_ShadowoverMystara_USA960619"},
    {(leland_machine)34, "ddsomud", "Dungeons & Dragons: Shadow over Mystara (USA 960619 Phoenix Edition) (bootleg)", "DnD_ShadowoverMystara_USA960619PhoenixEdition_bootleg"},
    {(leland_machine)35, "ddsomur1", "Dungeons & Dragons: Shadow over Mystara (USA 960209)", "DnD_ShadowoverMystara_USA960209"},
    {(leland_machine)36, "ddtod", "Dungeons & Dragons: Tower of Doom (Europe 940412)", "DnD_TowerofDoom_Europe940412"},
    {(leland_machine)37, "ddtoda", "Dungeons & Dragons: Tower of Doom (Asia 940412)", "DnD_TowerofDoom_Asia940412"},
    {(leland_machine)38, "ddtodar1", "Dungeons & Dragons: Tower of Doom (Asia 940113)", "DnD_TowerofDoom_Asia940113"},
    {(leland_machine)39, "ddtodd", "Dungeons & Dragons: Tower of Doom (Europe 940412 Phoenix Edition) (bootleg)", "DnD_TowerofDoom_Europe940412PhoenixEdition_bootleg"},
    {(leland_machine)40, "ddtodh", "Dungeons & Dragons: Tower of Doom (Hispanic 940412)", "DnD_TowerofDoom_Hispanic940412"},
    {(leland_machine)41, "ddtodhr1", "Dungeons & Dragons: Tower of Doom (Hispanic 940125)", "DnD_TowerofDoom_Hispanic940125"},
    {(leland_machine)42, "ddtodhr2", "Dungeons & Dragons: Tower of Doom (Hispanic 940113)", "DnD_TowerofDoom_Hispanic940113"},
    {(leland_machine)43, "ddtodj", "Dungeons & Dragons: Tower of Doom (Japan 940412)", "DnD_TowerofDoom_Japan940412"},
    {(leland_machine)44, "ddtodjr1", "Dungeons & Dragons: Tower of Doom (Japan 940125)", "DnD_TowerofDoom_Japan940125"},
    {(leland_machine)45, "ddtodjr2", "Dungeons & Dragons: Tower of Doom (Japan 940113)", "DnD_TowerofDoom_Japan940113"},
    {(leland_machine)46, "ddtodr1", "Dungeons & Dragons: Tower of Doom (Europe 940113)", "DnD_TowerofDoom_Europe940113"},
    {(leland_machine)47, "ddtodu", "Dungeons & Dragons: Tower of Doom (USA 940125)", "DnD_TowerofDoom_USA940125"},
    {(leland_machine)48, "ddtodur1", "Dungeons & Dragons: Tower of Doom (USA 940113)", "DnD_TowerofDoom_USA940113"},
};
/* NCPS2 is defined at the top of this file. */

static const ap_game *all_games[NGAMES + NCPS2 + NPM_MAX + NGG_MAX + NWM_MAX + NAV_MAX + NC1_MAX + NDK_MAX + NIV_MAX + NFR_MAX + NCP_MAX + NMT_MAX + NSIMP_MAX + NM2_MAX + NTMNT_MAX];

int ap_is_cps2(leland_machine machine) { return cps2_is_machine((int)machine); }

const ap_game *ap_games(int *count) {
    int i;
    for (i = 0; i < NGAMES; i++) all_games[i] = &g_games[i];
    for (i = 0; i < NCPS2; i++) all_games[NGAMES + i] = &g_cps2_games[i];
    pm_init();
    for (i = 0; i < g_pm_n; i++) all_games[NGAMES + NCPS2 + i] = &g_pm_games[i];
    gg_init();
    for (i = 0; i < g_gg_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + i] = &g_gg_games[i];
    wm_init();
    for (i = 0; i < g_wm_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + i] = &g_wm_games[i];
    av_init();
    for (i = 0; i < g_av_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + i] = &g_av_games[i];
    c1_init();
    for (i = 0; i < g_c1_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + i] = &g_c1_games[i];
    dk_init();
    for (i = 0; i < g_dk_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + i] = &g_dk_games[i];
    iv_init();
    for (i = 0; i < g_iv_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + i] = &g_iv_games[i];
    fr_init();
    for (i = 0; i < g_fr_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + i] = &g_fr_games[i];
    cp_init();
    for (i = 0; i < g_cp_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + i] = &g_cp_games[i];
    mt_init();
    for (i = 0; i < g_mt_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + g_cp_n + i] = &g_mt_games[i];
    sp_init();
    for (i = 0; i < g_sp_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + g_cp_n + g_mt_n + i] = &g_sp_games[i];
    m2_init();
    for (i = 0; i < g_m2_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + g_cp_n + g_mt_n + g_sp_n + i] = &g_m2_games[i];
    tt_init();
    for (i = 0; i < g_tt_n; i++) all_games[NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + g_cp_n + g_mt_n + g_sp_n + g_m2_n + i] = &g_tt_games[i];
    if (count) *count = NGAMES + NCPS2 + g_pm_n + g_gg_n + g_wm_n + g_av_n + g_c1_n + g_dk_n + g_iv_n + g_fr_n + g_cp_n + g_mt_n + g_sp_n + g_m2_n + g_tt_n;
    return all_games[0];
}

/* True when set `id` is fully present in the zip with matching size and
   stored CRC (Phase 8b: Central Directory only, no decompression). */
static int cps2_set_ok(int id, const uint8_t *zip, size_t zn) {
    return cps2_zip_set_ok((cps2_machine)id, zip, zn);
}

int ap_variants_mem(const uint8_t *zip, size_t zn, const ap_game **out, int max) {
    int i, n = 0;
    zent *list = NULL;
    int cnt = 0;
    if (list_zip(zip, zn, &list, &cnt) == 0) {
        for (i = 0; i < NGAMES && n < max; i++) {
            mscore ms;
            score_game(&g_games[i], list, cnt, &ms);
            if (ms.needed && ms.found == ms.needed && !ms.bad_size && !ms.bad_crc) out[n++] = &g_games[i];
        }
        free(list);
    }
    for (i = 0; i < NCPS2 && n < max; i++)
        if (cps2_set_ok(16 + i, zip, zn)) out[n++] = &g_cps2_games[i];
    pm_init();
    for (i = 0; i < g_pm_n && n < max; i++)
        if (pacman_zip_set_ok((pacman_machine)(PACMAN_FIRST + i), zip, zn)) out[n++] = &g_pm_games[i];
    gg_init();
    for (i = 0; i < g_gg_n && n < max; i++)
        if (galaga_zip_set_ok((galaga_machine)(GALAGA_FIRST + i), zip, zn)) out[n++] = &g_gg_games[i];
    wm_init();
    for (i = 0; i < g_wm_n && n < max; i++)
        if (williams_zip_set_ok((williams_machine)(WILLIAMS_FIRST + i), zip, zn)) out[n++] = &g_wm_games[i];
    av_init();
    for (i = 0; i < g_av_n && n < max; i++)
        if (atarivec_zip_set_ok((atarivec_machine)(ATARIVEC_FIRST + i), zip, zn)) out[n++] = &g_av_games[i];
    c1_init();
    for (i = 0; i < g_c1_n && n < max; i++)
        if (cps1_zip_set_ok((cps1_machine)(CPS1_FIRST + i), zip, zn)) out[n++] = &g_c1_games[i];
    dk_init();
    for (i = 0; i < g_dk_n && n < max; i++)
        if (dkong_zip_set_ok((dkong_machine)(DKONG_FIRST + i), zip, zn)) out[n++] = &g_dk_games[i];
    iv_init();
    for (i = 0; i < g_iv_n && n < max; i++)
        if (invaders_zip_set_ok((invaders_machine)(INVADERS_FIRST + i), zip, zn)) out[n++] = &g_iv_games[i];
    fr_init();
    for (i = 0; i < g_fr_n && n < max; i++)
        if (frogger_zip_set_ok((frogger_machine)(FROGGER_FIRST + i), zip, zn)) out[n++] = &g_fr_games[i];
    cp_init();
    for (i = 0; i < g_cp_n && n < max; i++)
        if (centiped_zip_set_ok((centiped_machine)(CENTIPED_FIRST + i), zip, zn)) out[n++] = &g_cp_games[i];
    mt_init();
    for (i = 0; i < g_mt_n && n < max; i++)
        if (midtunit_zip_set_ok((midtunit_machine)(MIDTUNIT_FIRST + i), zip, zn)) out[n++] = &g_mt_games[i];
    sp_init();
    /* Phase 20: list the 2-player character-select sets first (simpsons2p leads). */
    for (i = 0; i < g_sp_n && n < max; i++)
        if (!strncmp(g_sp_games[i].set, "simpsons2p", 10) && simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, zn)) out[n++] = &g_sp_games[i];
    for (i = 0; i < g_sp_n && n < max; i++)
        if (strncmp(g_sp_games[i].set, "simpsons2p", 10) != 0 && simpsons_zip_set_ok((simpsons_machine)(SIMPSONS_FIRST + i), zip, zn)) out[n++] = &g_sp_games[i];
    m2_init();
    for (i = 0; i < g_m2_n && n < max; i++)
        if (model2_zip_set_ok((model2_machine)(MODEL2_FIRST + i), zip, zn)) out[n++] = &g_m2_games[i];
    tt_init();
    /* TMNT: tmnt, tmntu and the 2-player character-select tmnt2po lead the list. */
    for (i = 0; i < g_tt_n && n < max; i++)
        if (tmnt_zip_set_ok((tmnt_machine)(TMNT_FIRST + i), zip, zn)) out[n++] = &g_tt_games[i];
    return n;
}

int ap_variants_file(const char *path, const ap_game **out, int max) {
    size_t zn = 0;
    uint8_t *zip = ap_read_file(path, &zn);
    int n;
    if (!zip) return 0;
    n = ap_variants_mem(zip, zn, out, max);
    free(zip);
    return n;
}

void ap_set_from_filename(const char *filename, char *stem, size_t n) { stem_of(filename, stem, n); }

/* ---------------- compact compatibility table ---------------------------- */

struct ap_compat {
    uint8_t *raw;
    uint32_t count, pool_len;
    const char *pool;
    const uint8_t *recs;
};
#define AP_REC 34

ap_compat *ap_compat_open(const uint8_t *zz, size_t n) {
    ap_compat *c;
    z_stream zs;
    uLongf cap;
    if (!zz || n < 8) return NULL;
    c = (ap_compat *)calloc(1, sizeof *c);
    if (!c) return NULL;
    cap = 8u * 1024u * 1024u;
    c->raw = (uint8_t *)malloc(cap);
    memset(&zs, 0, sizeof zs);
    if (!c->raw || inflateInit(&zs) != Z_OK) { ap_compat_close(c); return NULL; }
    zs.next_in = (Bytef *)zz;
    zs.avail_in = (uInt)n;
    zs.next_out = c->raw;
    zs.avail_out = (uInt)cap;
    if (inflate(&zs, Z_FINISH) != Z_STREAM_END) { inflateEnd(&zs); ap_compat_close(c); return NULL; }
    cap = zs.total_out;
    inflateEnd(&zs);
    if (cap < 12 || memcmp(c->raw, "APCT", 4) != 0) { ap_compat_close(c); return NULL; }
    c->count = ru32(c->raw + 4);
    c->pool_len = ru32(c->raw + 8);
    if (12u + c->pool_len + (size_t)c->count * AP_REC > cap) { ap_compat_close(c); return NULL; }
    c->pool = (const char *)c->raw + 12;
    c->recs = c->raw + 12 + c->pool_len;
    return c;
}

void ap_compat_close(ap_compat *c) {
    if (!c) return;
    free(c->raw);
    free(c);
}

static const char *pool_at(const ap_compat *c, uint32_t off) {
    return off < c->pool_len ? c->pool + off : "";
}

static long compat_find(const ap_compat *c, const char *name) {
    long lo = 0, hi = (long)c->count - 1;
    while (lo <= hi) {
        long mid = (lo + hi) / 2;
        int d = strcmp(pool_at(c, ru32(c->recs + mid * AP_REC)), name);
        if (d == 0) return mid;
        if (d < 0) lo = mid + 1; else hi = mid - 1;
    }
    return -1;
}

int ap_compat_lookup(const ap_compat *c, const char *set, int verdict[6], const char *reason[6],
                     char *found_as, size_t found_n) {
    long k;
    int i;
    const uint8_t *r;
    unsigned v;
    if (found_as && found_n) found_as[0] = 0;
    if (!c || !set) return 0;
    k = compat_find(c, set);
    if (k < 0) return 0;
    r = c->recs + k * AP_REC;
    v = ru16(r + 8);
    for (i = 0; i < 6; i++) {
        verdict[i] = (int)((v >> (2 * i)) & 3);
        reason[i] = pool_at(c, ru32(r + 10 + 4 * i));
    }
    if (found_as) fmt(found_as, found_n, "%s", pool_at(c, ru32(r)));
    return 1;
}

const char *ap_compat_system(int i) {
    static const char *names[6] = {"Windows", "PlayStation", "Sega Saturn", "Saturn + 4 MB", "Dreamcast", "Nintendo 64"};
    return i >= 0 && i < 6 ? names[i] : "";
}

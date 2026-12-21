/* ArcadePort Builder: a small native Windows GUI around packcore.c.
   Drop your own MAME zip on the window (or Browse), check what it is, pick
   the target and press Port to get a standalone exe. The builder itself
   contains no ROM data and embeds no other exe: Port reads the clean,
   ROM-free arcadeport.exe that sits beside ArcadePortBuilder.exe, and the
   compatibility view reads compat.zz from the same folder. */
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "arcadeport/packcore.h"

enum {
    ID_TITLE = 100, ID_SUB, ID_HINT, ID_ZIP, ID_BROWSE,
    ID_GAME_L, ID_GAME, ID_BOARD_L, ID_BOARD, ID_ROMS_L, ID_ROMS, ID_MSG,
    ID_T_WIN, ID_T_PS1, ID_T_SAT, ID_T_DC, ID_T_N64,
    ID_OUTDIR_L, ID_OUTDIR, ID_OUTBROWSE, ID_OUTNAME_L, ID_OUTNAME,
    ID_PORT, ID_OPEN, ID_PLAY, ID_LOG,
    ID_G1, ID_G2, ID_G3, ID_G4,
    ID_REGION_L, ID_REGION, ID_G5, ID_COMPAT
};

#define CLIENT_W 640
#define CLIENT_H 884

static HINSTANCE g_inst;
static HWND g_main;
static HFONT g_font, g_title_font, g_bold_font;
static HBRUSH g_bg;
static int g_dpi = 96;
static ap_ident g_id;
static int g_have_id;
static wchar_t g_zip[1024];
static wchar_t g_last_exe[1200];
static wchar_t g_dir[1024];
static const ap_game *g_var[40];
static int g_nvar;
static const ap_game *g_sel;
static ap_compat *g_compat; /* folder of this exe, with trailing backslash */

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static HWND ctl(int id) { return GetDlgItem(g_main, id); }

static HWND mk(const wchar_t *cls, const wchar_t *text, DWORD style, DWORD ex, int x, int y, int w, int h, int id, HFONT font) {
    HWND hw = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
                              g_main, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(hw, WM_SETFONT, (WPARAM)(font ? font : g_font), TRUE);
    return hw;
}

static void to_utf8(const wchar_t *w, char *out, int n) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, NULL, NULL)) out[0] = 0;
}

static void from_utf8(const char *s, wchar_t *out, int n) {
    if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n)) out[0] = 0;
}

/* UTF-8 text with \n line ends -> a wide string with \r\n. */
static void set_text_utf8(int id, const char *s) {
    static char crlf[4096];
    static wchar_t w[4096];
    size_t i, k = 0;
    for (i = 0; s[i] && k + 2 < sizeof crlf; i++) {
        if (s[i] == '\n' && (i == 0 || s[i - 1] != '\r')) crlf[k++] = '\r';
        crlf[k++] = s[i];
    }
    crlf[k] = 0;
    from_utf8(crlf, w, 4096);
    SetWindowTextW(ctl(id), w);
}

static void log_utf8(const char *s) {
    static char crlf[4096];
    static wchar_t w[4096];
    HWND lg = ctl(ID_LOG);
    size_t i, k = 0;
    int len;
    for (i = 0; s[i] && k + 4 < sizeof crlf; i++) {
        if (s[i] == '\n') crlf[k++] = '\r';
        crlf[k++] = s[i];
    }
    crlf[k++] = '\r';
    crlf[k++] = '\n';
    crlf[k] = 0;
    from_utf8(crlf, w, 4096);
    len = GetWindowTextLengthW(lg);
    SendMessageW(lg, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessageW(lg, EM_REPLACESEL, FALSE, (LPARAM)w);
}

static void update_buttons(void) {
    EnableWindow(ctl(ID_PORT), g_have_id && g_id.status == AP_ID_OK);
    EnableWindow(ctl(ID_PLAY), g_last_exe[0] != 0);
}


static uint8_t *g_compat_file; /* compat.zz bytes, kept for the table's lifetime */
static int g_compat_missing;

/* Phase 7b: compat.zz is a plain file beside ArcadePortBuilder.exe. */
static void open_compat(void) {
    wchar_t p[1200];
    char u8[2400];
    size_t n = 0;
    swprintf(p, 1200, L"%lscompat.zz", g_dir);
    to_utf8(p, u8, sizeof u8);
    g_compat_file = ap_read_file(u8, &n);
    if (g_compat_file) g_compat = ap_compat_open(g_compat_file, n);
    if (!g_compat) g_compat_missing = 1;
}

static void show_compat(const char *zip_u8) {
    char stem[96], found[96], text[4096];
    int verdict[6], i;
    const char *reason[6];
    static const char *vn[3] = {"Yes", "Maybe", "No"};
    const ap_game *g = g_sel ? g_sel : (g_id.game ? g_id.game : NULL);
    size_t k;
    ap_set_from_filename(zip_u8, stem, sizeof stem);
    if (!g_compat) {
        set_text_utf8(ID_COMPAT, g_compat_missing
            ? "compat.zz was not found (or could not be read) beside ArcadePortBuilder.exe, so the compatibility table is not available. Keep compat.zz in the same folder as ArcadePortBuilder.exe."
            : "The compatibility table is not available in this build.");
        return;
    }
    if (!ap_compat_lookup(g_compat, stem, verdict, reason, found, sizeof found) &&
        !(g && ap_compat_lookup(g_compat, g->set, verdict, reason, found, sizeof found))) {
        snprintf(text, sizeof text, "\"%s\" is not in the MAME list used for the compatibility table.", stem);
        set_text_utf8(ID_COMPAT, text);
        return;
    }
    k = (size_t)snprintf(text, sizeof text, "MAME set \"%s\": estimated portability (analyzer scores, not a guarantee)\n", found);
    for (i = 0; i < 6; i++) {
        const char *impl;
        if (i == 0) impl = (g && g_id.status == AP_ID_OK) ? "one-click port: implemented" : "one-click port: not yet";
        else impl = "one-click port: not yet";
        k += (size_t)snprintf(text + k, sizeof text - k, "%-14s %-5s  %s%s%s\n", ap_compat_system(i), vn[verdict[i] % 3],
                              impl, reason[i][0] ? " - " : "", reason[i]);
    }
    set_text_utf8(ID_COMPAT, text);
}

static void select_region(int idx) {
    wchar_t name[300];
    char u8[2048], line[300];
    if (idx < 0 || idx >= g_nvar) return;
    g_sel = g_var[idx];
    set_text_utf8(ID_GAME, g_sel->title);
    snprintf(line, sizeof line, "%s (MAME set \"%s\")", ap_is_cps2(g_sel->machine) ? "Capcom CPS-2" : AP_BOARD_FAMILY, g_sel->set);
    set_text_utf8(ID_BOARD, line);
    swprintf(name, 300, L"%hs.exe", g_sel->exe_name);
    SetWindowTextW(ctl(ID_OUTNAME), name);
    to_utf8(g_zip, u8, sizeof u8);
    show_compat(u8);
}

static void fill_regions(const char *zip_u8) {
    HWND cb = ctl(ID_REGION);
    int i, pick = 0;
    g_nvar = 0;
    g_sel = g_id.game;
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    if (g_id.status == AP_ID_OK) g_nvar = ap_variants_file(zip_u8, g_var, 40);
    for (i = 0; i < g_nvar; i++) {
        wchar_t w[300];
        swprintf(w, 300, L"%hs  (%hs)", g_var[i]->title, g_var[i]->set);
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)w);
        if (g_id.game && g_var[i]->machine == g_id.game->machine) pick = i;
    }
    EnableWindow(cb, g_nvar > 1);
    if (g_nvar > 0) {
        SendMessageW(cb, CB_SETCURSEL, (WPARAM)pick, 0);
        select_region(pick);
    } else if (g_nvar == 0) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)(g_id.game ? L"(only one version)" : L"-"));
        SendMessageW(cb, CB_SETCURSEL, 0, 0);
    }
}

static void load_zip(const wchar_t *path) {
    char u8[2048], line[900];
    wcsncpy(g_zip, path, 1023);
    g_zip[1023] = 0;
    SetWindowTextW(ctl(ID_ZIP), g_zip);
    to_utf8(g_zip, u8, sizeof u8);
    ap_identify_file(u8, &g_id);
    g_have_id = 1;
    g_last_exe[0] = 0;
    if (g_id.game) {
        wchar_t name[300];
        set_text_utf8(ID_GAME, g_id.game->title);
        snprintf(line, sizeof line, "%s (MAME set \"%s\")", AP_BOARD_FAMILY, g_id.game->set);
        set_text_utf8(ID_BOARD, line);
        swprintf(name, 300, L"%hs.exe", g_id.game->exe_name);
        SetWindowTextW(ctl(ID_OUTNAME), name);
    } else {
        SetWindowTextW(ctl(ID_GAME), g_id.status == AP_ID_UNSUPPORTED ? L"Not supported yet" : L"-");
        SetWindowTextW(ctl(ID_BOARD), L"-");
    }
    set_text_utf8(ID_ROMS, g_id.rom_check);
    set_text_utf8(ID_MSG, g_id.message);
    InvalidateRect(ctl(ID_ROMS), NULL, TRUE);
    fill_regions(u8);
    show_compat(u8);
    snprintf(line, sizeof line, "Zip: %s", u8);
    log_utf8(line);
    log_utf8(g_id.rom_check);
    if (g_id.status == AP_ID_OK) log_utf8("Ready: choose the output folder and press Port.");
    update_buttons();
}

/* Phase 7b: the clean runtime is arcadeport.exe beside ArcadePortBuilder.exe
   (nothing is embedded in the Builder any more). */
static const uint8_t *runtime_bytes(size_t *n, uint8_t **owned) {
    wchar_t p[1200];
    char u8[2400];
    swprintf(p, 1200, L"%lsarcadeport.exe", g_dir);
    to_utf8(p, u8, sizeof u8);
    *owned = ap_read_file(u8, n);
    return *owned;
}

static int file_exists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void do_port(void) {
    wchar_t outdir[1024], name[300];
    char u8zip[2048], u8dir[2048], u8name[600], outp[2400], msg[1600];
    const uint8_t *rt;
    uint8_t *owned = NULL;
    size_t rn = 0;
    ap_pack_opts o;
    wchar_t dll_src[1200], dll_dst[1200];
    int i, has_dll;
    if (!g_have_id || g_id.status != AP_ID_OK) return;
    if (!IsDlgButtonChecked(g_main, ID_T_WIN)) {
        log_utf8("Only the Windows target is available in this version.");
        return;
    }
    GetWindowTextW(ctl(ID_OUTDIR), outdir, 1024);
    GetWindowTextW(ctl(ID_OUTNAME), name, 260);
    while (wcslen(outdir) > 3 && (outdir[wcslen(outdir) - 1] == L'\\' || outdir[wcslen(outdir) - 1] == L'/'))
        outdir[wcslen(outdir) - 1] = 0;
    if (!outdir[0] || !name[0]) {
        log_utf8("Please fill in the output folder and the file name.");
        return;
    }
    for (i = 0; name[i]; i++) {
        if (wcschr(L"\\/:*?\"<>|", name[i])) {
            log_utf8("The file name cannot contain \\ / : * ? \" < > |");
            return;
        }
    }
    {
        size_t L = wcslen(name);
        if (L < 4 || _wcsicmp(name + L - 4, L".exe") != 0) {
            wcscat(name, L".exe");
            SetWindowTextW(ctl(ID_OUTNAME), name);
        }
    }
    rt = runtime_bytes(&rn, &owned);
    if (!rt || !rn) {
        log_utf8("arcadeport.exe was not found beside ArcadePortBuilder.exe. Keep arcadeport.exe (the clean runtime) in the same folder as ArcadePortBuilder.exe, then press Port again.");
        return;
    }
    swprintf(dll_src, 1200, L"%lsSDL2.dll", g_dir);
    has_dll = file_exists(dll_src);
    to_utf8(g_zip, u8zip, sizeof u8zip);
    to_utf8(outdir, u8dir, sizeof u8dir);
    to_utf8(name, u8name, sizeof u8name);
    memset(&o, 0, sizeof o);
    o.zip_path = u8zip;
    o.machine = g_sel ? g_sel->machine : g_id.game->machine;
    o.outdir = u8dir;
    o.file_name = u8name;
    o.runtime = rt;
    o.runtime_size = rn;
    o.needs_sdl_dll = has_dll;
    SetCursor(LoadCursor(NULL, IDC_WAIT));
    log_utf8("Porting... (checking ROMs, building the exe)");
    UpdateWindow(ctl(ID_LOG));
    if (ap_pack(&o, outp, sizeof outp, msg, sizeof msg) == 0) {
        if (has_dll) {
            swprintf(dll_dst, 1200, L"%ls\\SDL2.dll", outdir);
            CopyFileW(dll_src, dll_dst, FALSE);
        }
        log_utf8(msg);
        log_utf8("Done. Press Play to start it, or Open output folder.");
        from_utf8(outp, g_last_exe, 1200);
        for (i = 0; g_last_exe[i]; i++)
            if (g_last_exe[i] == L'/') g_last_exe[i] = L'\\';
    } else {
        log_utf8(msg);
    }
    free(owned);
    SetCursor(LoadCursor(NULL, IDC_ARROW));
    update_buttons();
}

static void browse_zip(void) {
    wchar_t file[1024] = L"";
    OPENFILENAMEW of;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of;
    of.hwndOwner = g_main;
    of.lpstrFilter = L"MAME romset (*.zip)\0*.zip\0All files (*.*)\0*.*\0";
    of.lpstrFile = file;
    of.nMaxFile = 1024;
    of.lpstrTitle = L"Choose your MAME zip";
    of.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&of)) load_zip(file);
}

static void browse_dir(void) {
    BROWSEINFOW bi;
    PIDLIST_ABSOLUTE pidl;
    wchar_t path[MAX_PATH];
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = g_main;
    bi.lpszTitle = L"Choose the output folder";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW(&bi);
    if (pidl) {
        if (SHGetPathFromIDListW(pidl, path)) SetWindowTextW(ctl(ID_OUTDIR), path);
        CoTaskMemFree(pidl);
    }
}

static void open_folder(void) {
    wchar_t outdir[1024];
    GetWindowTextW(ctl(ID_OUTDIR), outdir, 1024);
    if (g_last_exe[0]) {
        wchar_t args[1300];
        swprintf(args, 1300, L"/select,\"%ls\"", g_last_exe);
        ShellExecuteW(g_main, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
    } else if ((INT_PTR)ShellExecuteW(g_main, L"open", outdir, NULL, NULL, SW_SHOWNORMAL) <= 32) {
        log_utf8("The output folder does not exist yet; it is created when you press Port.");
    }
}

static void play(void) {
    wchar_t dir[1200];
    wchar_t *cut;
    if (!g_last_exe[0]) return;
    wcscpy(dir, g_last_exe);
    cut = wcsrchr(dir, L'\\');
    if (cut) *cut = 0;
    if ((INT_PTR)ShellExecuteW(g_main, L"open", g_last_exe, NULL, dir, SW_SHOWNORMAL) <= 32)
        log_utf8("Could not start the game exe.");
}

static void create_controls(void) {
    const DWORD grp = BS_GROUPBOX;
    wchar_t outdir[1200];
    mk(L"STATIC", L"ArcadePort Builder", SS_LEFT, 0, 20, 12, 600, 32, ID_TITLE, g_title_font);
    mk(L"STATIC", L"Turn your own MAME zip into a standalone Windows game. No ROMs are included in this tool.",
       SS_LEFT, 0, 20, 46, 600, 20, ID_SUB, NULL);

    mk(L"BUTTON", L"1. Game zip", grp, 0, 12, 74, 616, 96, ID_G1, g_bold_font);
    mk(L"STATIC", L"Drag and drop a MAME .zip anywhere on this window, or click Browse.", SS_CENTER, 0,
       24, 96, 592, 20, ID_HINT, NULL);
    mk(L"EDIT", L"", ES_AUTOHSCROLL | ES_READONLY, WS_EX_CLIENTEDGE, 24, 126, 486, 26, ID_ZIP, NULL);
    mk(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, 520, 125, 96, 28, ID_BROWSE, NULL);

    mk(L"BUTTON", L"2. Detected game", grp, 0, 12, 178, 616, 190, ID_G2, g_bold_font);
    mk(L"STATIC", L"Game:", SS_LEFT, 0, 24, 202, 90, 20, ID_GAME_L, NULL);
    mk(L"STATIC", L"-", SS_LEFT | SS_ENDELLIPSIS, 0, 118, 202, 498, 20, ID_GAME, g_bold_font);
    mk(L"STATIC", L"Board:", SS_LEFT, 0, 24, 226, 90, 20, ID_BOARD_L, NULL);
    mk(L"STATIC", L"-", SS_LEFT | SS_ENDELLIPSIS, 0, 118, 226, 498, 20, ID_BOARD, NULL);
    mk(L"STATIC", L"ROM check:", SS_LEFT, 0, 24, 250, 90, 20, ID_ROMS_L, NULL);
    mk(L"STATIC", L"-", SS_LEFT | SS_ENDELLIPSIS, 0, 118, 250, 498, 20, ID_ROMS, NULL);
    mk(L"STATIC", L"Region/Version:", SS_LEFT, 0, 24, 276, 94, 20, ID_REGION_L, NULL);
    mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, 118, 272, 498, 240, ID_REGION, NULL);
    EnableWindow(ctl(ID_REGION), FALSE);
    mk(L"STATIC", L"No zip loaded yet.", SS_LEFT, 0, 24, 302, 592, 58, ID_MSG, NULL);

    mk(L"BUTTON", L"3. Target", grp, 0, 12, 376, 616, 78, ID_G3, g_bold_font);
    mk(L"BUTTON", L"Windows (.exe standalone)", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, 24, 398, 206, 22, ID_T_WIN, NULL);
    mk(L"BUTTON", L"PlayStation (coming soon)", BS_AUTORADIOBUTTON | WS_DISABLED, 0, 238, 398, 186, 22, ID_T_PS1, NULL);
    mk(L"BUTTON", L"Sega Saturn (coming soon)", BS_AUTORADIOBUTTON | WS_DISABLED, 0, 428, 398, 192, 22, ID_T_SAT, NULL);
    mk(L"BUTTON", L"Dreamcast (coming soon)", BS_AUTORADIOBUTTON | WS_DISABLED, 0, 238, 424, 186, 22, ID_T_DC, NULL);
    mk(L"BUTTON", L"Nintendo 64 (coming soon)", BS_AUTORADIOBUTTON | WS_DISABLED, 0, 428, 424, 192, 22, ID_T_N64, NULL);
    CheckDlgButton(g_main, ID_T_WIN, BST_CHECKED);

    mk(L"BUTTON", L"4. Output", grp, 0, 12, 462, 616, 92, ID_G4, g_bold_font);
    mk(L"STATIC", L"Folder:", SS_LEFT, 0, 24, 488, 74, 20, ID_OUTDIR_L, NULL);
    swprintf(outdir, 1200, L"%lsported", g_dir);
    mk(L"EDIT", outdir, ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 100, 484, 410, 26, ID_OUTDIR, NULL);
    mk(L"BUTTON", L"Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, 520, 483, 96, 28, ID_OUTBROWSE, NULL);
    mk(L"STATIC", L"File name:", SS_LEFT, 0, 24, 520, 74, 20, ID_OUTNAME_L, NULL);
    mk(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, 100, 516, 410, 26, ID_OUTNAME, NULL);

    mk(L"BUTTON", L"Port", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 12, 564, 200, 36, ID_PORT, g_bold_font);
    mk(L"BUTTON", L"Open output folder", BS_PUSHBUTTON | WS_TABSTOP, 0, 222, 564, 200, 36, ID_OPEN, NULL);
    mk(L"BUTTON", L"Play", BS_PUSHBUTTON | WS_TABSTOP, 0, 432, 564, 196, 36, ID_PLAY, NULL);

    mk(L"BUTTON", L"5. Compatibility by system (from the MAME analyzer)", grp, 0, 12, 608, 616, 166, ID_G5, g_bold_font);
    mk(L"EDIT", L"Drop a MAME zip to see how it scores for each system.", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
       WS_EX_CLIENTEDGE, 24, 630, 592, 136, ID_COMPAT, NULL);

    mk(L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, WS_EX_CLIENTEDGE,
       12, 780, 616, 94, ID_LOG, NULL);
    log_utf8("ArcadePort Builder - supported now: Super Off-Road, Super Off-Road Track-Pak (Leland board); Alien vs. Predator (Capcom CPS-2, six regions).");
    update_buttons();
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE:
        g_main = h;
        create_controls();
        open_compat();
        DragAcceptFiles(h, TRUE);
        return 0;
    case WM_DROPFILES: {
        wchar_t path[1024];
        HDROP d = (HDROP)wp;
        if (DragQueryFileW(d, 0, path, 1024)) load_zip(path);
        DragFinish(d);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        HWND c = (HWND)lp;
        int id = GetDlgCtrlID(c);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(32, 32, 32));
        if (id == ID_ROMS && g_have_id)
            SetTextColor(dc, g_id.status == AP_ID_OK ? RGB(0, 120, 40) : RGB(190, 20, 20));
        if (id == ID_SUB || id == ID_HINT) SetTextColor(dc, RGB(90, 90, 90));
        if (id == ID_ZIP || id == ID_LOG) {
            SetBkMode(dc, OPAQUE);
            SetBkColor(dc, RGB(250, 250, 250));
        }
        return (LRESULT)g_bg;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_BROWSE: browse_zip(); break;
        case ID_OUTBROWSE: browse_dir(); break;
        case ID_PORT: do_port(); break;
        case ID_OPEN: open_folder(); break;
        case ID_PLAY: play(); break;
        case ID_REGION: if (HIWORD(wp) == CBN_SELCHANGE) select_region((int)SendMessageW(ctl(ID_REGION), CB_GETCURSEL, 0, 0)); break;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    WNDCLASSEXW wc;
    INITCOMMONCONTROLSEX icc;
    HDC sdc;
    RECT r;
    MSG msg;
    int argc = 0, auto_port = 0, i;
    wchar_t **argv;
    wchar_t *cut;
    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    (void)prev;
    (void)cmd;
    g_inst = inst;
    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    GetModuleFileNameW(NULL, g_dir, 1024);
    cut = wcsrchr(g_dir, L'\\');
    if (cut) cut[1] = 0;
    sdc = GetDC(NULL);
    g_dpi = GetDeviceCaps(sdc, LOGPIXELSY);
    ReleaseDC(NULL, sdc);
    if (g_dpi < 96) g_dpi = 96;
    g_font = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_bold_font = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_title_font = CreateFontW(-MulDiv(16, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    g_bg = CreateSolidBrush(RGB(255, 255, 255));
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = wndproc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = g_bg;
    wc.lpszClassName = L"ArcadePortBuilder";
    RegisterClassExW(&wc);
    r.left = 0;
    r.top = 0;
    r.right = S(CLIENT_W);
    r.bottom = S(CLIENT_H);
    AdjustWindowRectEx(&r, style, FALSE, 0);
    CreateWindowExW(0, L"ArcadePortBuilder", L"ArcadePort Builder", style, CW_USEDEFAULT, CW_USEDEFAULT,
                    r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    if (!g_main) return 1;
    ShowWindow(g_main, show);
    UpdateWindow(g_main);
    /* A zip dropped on the builder's icon arrives as the first argument.
       --port presses Port once the zip is identified. */
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (i = 1; argv && i < argc; i++) {
        if (wcscmp(argv[i], L"--port") == 0) auto_port = 1;
        else if (i + 1 < argc && wcscmp(argv[i], L"--out") == 0) SetWindowTextW(ctl(ID_OUTDIR), argv[++i]);
        else load_zip(argv[i]);
    }
    if (argv) LocalFree(argv);
    if (auto_port) do_port();
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_main, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    CoUninitialize();
    return 0;
}

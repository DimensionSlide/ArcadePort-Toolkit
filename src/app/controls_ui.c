/* Shared Controls binding model + Win32 Controls dialog (Phase 7d). */
#define _POSIX_C_SOURCE 200809L
#include "controls_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#include <SDL_syswm.h>
#endif

#ifdef _WIN32
/* Windows set-1 scan code -> SDL scancode (non-extended keys). */
static const SDL_Scancode win_scancode[128] = {
    0, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6,
    SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB,
    SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_T, SDL_SCANCODE_Y, SDL_SCANCODE_U, SDL_SCANCODE_I,
    SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_RETURN, SDL_SCANCODE_LCTRL, SDL_SCANCODE_A, SDL_SCANCODE_S,
    SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L, SDL_SCANCODE_SEMICOLON,
    SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_GRAVE, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V,
    SDL_SCANCODE_B, SDL_SCANCODE_N, SDL_SCANCODE_M, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_KP_MULTIPLY,
    SDL_SCANCODE_LALT, SDL_SCANCODE_SPACE, SDL_SCANCODE_CAPSLOCK, SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5,
    SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_NUMLOCKCLEAR, SDL_SCANCODE_SCROLLLOCK, SDL_SCANCODE_KP_7,
    SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_MINUS, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_KP_1,
    SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_PERIOD, 0, 0, SDL_SCANCODE_NONUSBACKSLASH, SDL_SCANCODE_F11,
    SDL_SCANCODE_F12,
};
#endif

void ap_controls_init(ap_controls *c, int num_players) {
    memset(c, 0, sizeof *c);
    if (num_players < 1) num_players = 1;
    if (num_players > AP_MAX_PLAYERS) num_players = AP_MAX_PLAYERS;
    c->num_players = num_players;
}

void ap_controls_action(ap_controls *c, int act, const char *label, const char *ini_name) {
    if (act < 0 || act >= AP_MAX_ACTIONS) return;
    c->used[act] = 1;
    c->label[act] = label;
    c->key_name[act] = ini_name;
}

void ap_controls_reset(ap_controls *c, int player) {
    int p, a;
    for (p = 0; p < AP_MAX_PLAYERS; p++) {
        if (player >= 0 && p != player) continue;
        for (a = 0; a < AP_MAX_ACTIONS; a++) {
            c->key[p][a] = c->def_key[p][a];
            c->pad[p][a] = c->def_pad[p][a];
        }
    }
}

void ap_controls_load(ap_controls *c, const char *ini_path) {
    FILE *f = fopen(ini_path, "r");
    char line[200];
    int p, a;
    ap_controls_reset(c, -1);
    c->loaded = 0;
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        for (p = 0; p < AP_MAX_PLAYERS; p++)
            for (a = 0; a < AP_MAX_ACTIONS; a++) {
                char k[64];
                int v;
                if (!c->used[a]) continue;
                snprintf(k, sizeof k, "bind_key_p%d_%s=%%d", p + 1, c->key_name[a]);
                if (sscanf(line, k, &v) == 1 && v >= 0 && v < SDL_NUM_SCANCODES) { c->key[p][a] = v; c->loaded = 1; }
                snprintf(k, sizeof k, "bind_pad_p%d_%s=%%d", p + 1, c->key_name[a]);
                if (sscanf(line, k, &v) == 1 && v >= 0 && v < 200) { c->pad[p][a] = v; c->loaded = 1; }
            }
    }
    fclose(f);
}

void ap_controls_write(FILE *f, const ap_controls *c) {
    int p, a;
    for (p = 0; p < c->num_players; p++)
        for (a = 0; a < AP_MAX_ACTIONS; a++) {
            if (!c->used[a]) continue;
            fprintf(f, "bind_key_p%d_%s=%d\nbind_pad_p%d_%s=%d\n", p + 1, c->key_name[a], c->key[p][a],
                    p + 1, c->key_name[a], c->pad[p][a]);
        }
}

int ap_key_down(const ap_controls *c, const Uint8 *keys, int player, int act) {
    int sc;
    if (!keys || player < 0 || player >= AP_MAX_PLAYERS) return 0;
    sc = c->key[player][act];
    return sc > 0 && sc < SDL_NUM_SCANCODES && keys[sc];
}

int ap_pad_down(const ap_controls *c, SDL_GameController *pad, int player, int act) {
    int code;
    if (!pad || player < 0 || player >= AP_MAX_PLAYERS) return 0;
    code = c->pad[player][act];
    if (code <= 0) return 0;
    if (code < 100) {
        int b = code - 1;
        return b < SDL_CONTROLLER_BUTTON_MAX && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b);
    }
    {
        int a = (code - 100) / 2, pos = (code - 100) & 1;
        int v;
        if (a >= SDL_CONTROLLER_AXIS_MAX) return 0;
        v = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)a);
        if (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
            return pos && v > 8000;
        return pos ? v > 16000 : v < -16000;
    }
}

void ap_key_label(int scancode, char *out, size_t n) {
    const char *nm = scancode > 0 ? SDL_GetScancodeName((SDL_Scancode)scancode) : "";
    snprintf(out, n, "%s", nm && nm[0] ? nm : "(none)");
}

void ap_pad_label(int code, char *out, size_t n) {
    static const char *btn[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "L-Stick Click", "R-Stick Click",
                                "LB", "RB", "D-Pad Up", "D-Pad Down", "D-Pad Left", "D-Pad Right"};
    static const char *axis[] = {"L-Stick", "L-Stick", "R-Stick", "R-Stick", "L-Trigger", "R-Trigger"};
    if (code <= 0) { snprintf(out, n, "(none)"); return; }
    if (code < 100) {
        int b = code - 1;
        if (b < (int)(sizeof btn / sizeof btn[0])) snprintf(out, n, "Pad %s", btn[b]);
        else snprintf(out, n, "Pad Button %d", b);
        return;
    }
    {
        int a = (code - 100) / 2, pos = (code - 100) & 1;
        if (a >= 6) { snprintf(out, n, "Pad Axis %d", a); return; }
        if (a >= 4) snprintf(out, n, "Pad %s", axis[a]);
        else snprintf(out, n, "Pad %s %s", axis[a], a & 1 ? (pos ? "Down" : "Up") : (pos ? "Right" : "Left"));
    }
}

void ap_default_window_size(int menu_h, int *w, int *h) {
    SDL_Rect b = {0, 0, 1920, 1040};
    int cw, ch;
    if (SDL_GetDisplayUsableBounds(0, &b) != 0 || b.w < 320 || b.h < 240) { b.w = 1920; b.h = 1040; }
    cw = b.w / 2;
    ch = cw * 3 / 4;
    if (ch > b.h * 75 / 100) { ch = b.h * 75 / 100; cw = ch * 4 / 3; }
    *w = cw;
    *h = ch + menu_h;
}

#ifndef _WIN32
int ap_controls_dialog(SDL_Window *owner, ap_controls *c) { (void)owner; (void)c; return 0; }
#else

/* ---------------- Win32 native menu bar ---------------- */

static int g_cmd;
static WNDPROC g_menu_prev[4];
static HWND g_menu_hwnd[4];
static int g_menu_n;

HWND ap_native_hwnd(SDL_Window *win) {
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (win && SDL_GetWindowWMInfo(win, &info) && info.subsystem == SDL_SYSWM_WINDOWS) return info.info.win.window;
    return NULL;
}

static LRESULT CALLBACK menu_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    int i;
    WNDPROC prev = NULL;
    for (i = 0; i < g_menu_n; i++) if (g_menu_hwnd[i] == h) prev = g_menu_prev[i];
    if (msg == WM_COMMAND && HIWORD(wp) == 0 && (LOWORD(wp) == AP_CMD_CONTROLS || LOWORD(wp) == AP_CMD_FULLSCREEN)) {
        g_cmd = LOWORD(wp);
        return 0;
    }
    /* Alt+Enter arrives as WM_SYSKEYDOWN with VK_RETURN. */
    if (msg == WM_SYSKEYDOWN && wp == VK_RETURN && (lp & (1 << 29))) {
        if (!(lp & (1 << 30))) g_cmd = AP_CMD_FULLSCREEN; /* ignore auto-repeat */
        return 0;
    }
    if (!prev) return DefWindowProcW(h, msg, wp, lp);
    return CallWindowProcW(prev, h, msg, wp, lp);
}

HMENU ap_native_menu_install(SDL_Window *win) {
    HWND hwnd = ap_native_hwnd(win);
    HMENU bar, ctl, view;
    if (!hwnd || g_menu_n >= 4) return NULL;
    bar = CreateMenu();
    ctl = CreatePopupMenu();
    view = CreatePopupMenu();
    AppendMenuW(ctl, MF_STRING, AP_CMD_CONTROLS, L"Controls...");
    AppendMenuW(view, MF_STRING, AP_CMD_FULLSCREEN, L"Fullscreen (Alt+Enter)");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)ctl, L"&Controls");
    AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"&View");
    SetMenu(hwnd, bar);
    DrawMenuBar(hwnd);
    g_menu_hwnd[g_menu_n] = hwnd;
    g_menu_prev[g_menu_n] = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)menu_proc);
    g_menu_n++;
    return bar;
}

void ap_native_fullscreen(SDL_Window *win, HMENU menu, int on) {
    HWND hwnd = ap_native_hwnd(win);
    SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!hwnd) return;
    SetMenu(hwnd, on ? NULL : menu);
    if (!on && menu) {
        HMENU view = GetSubMenu(menu, 1);
        (void)view;
        DrawMenuBar(hwnd);
    }
    if (menu) CheckMenuItem(menu, AP_CMD_FULLSCREEN, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
}

int ap_native_take_command(void) {
    int c = g_cmd;
    g_cmd = 0;
    return c;
}

/* ---------------- Win32 Controls dialog ---------------- */

enum { IDC_TAB = 100, IDC_LBL = 200, IDC_KEY = 300, IDC_PAD = 400, IDC_HDRK = 150, IDC_HDRP = 151,
       IDC_WIZK = 160, IDC_WIZP = 161, IDC_RESET = 162, IDC_RESETALL = 163, IDC_CLOSE = 164, IDC_STATUS = 165 };

typedef struct dlg_state {
    ap_controls *c;
    ap_controls before;
    HWND dlg, tab, status;
    HWND lbl[AP_MAX_ACTIONS], kb[AP_MAX_ACTIONS], pb[AP_MAX_ACTIONS];
    int order[AP_MAX_ACTIONS], norder;
    int player;
    int cap_act;     /* action being captured, -1 none */
    int cap_pad;     /* 0 keyboard, 1 gamepad */
    int wizard;      /* 0 none, 1 keyboard, 2 gamepad */
    int wiz_pos;
    int changed;
    int done;
    unsigned char prev_btn[SDL_CONTROLLER_BUTTON_MAX];
    unsigned char prev_axis[SDL_CONTROLLER_AXIS_MAX * 2];
    HFONT font;
} dlg_state;

static dlg_state *g_ds;

static void set_status(dlg_state *s, const char *t) { SetWindowTextA(s->status, t); }

static void refresh(dlg_state *s) {
    int i;
    for (i = 0; i < s->norder; i++) {
        int a = s->order[i];
        char t[80];
        if (s->cap_act == a && !s->cap_pad) SetWindowTextA(s->kb[a], "Press key...");
        else { ap_key_label(s->c->key[s->player][a], t, sizeof t); SetWindowTextA(s->kb[a], t); }
        if (s->cap_act == a && s->cap_pad) SetWindowTextA(s->pb[a], "Press pad button...");
        else { ap_pad_label(s->c->pad[s->player][a], t, sizeof t); SetWindowTextA(s->pb[a], t); }
    }
}

static void prompt_capture(dlg_state *s) {
    char t[160];
    int a = s->cap_act;
    if (s->wizard)
        snprintf(t, sizeof t, "Wizard (P%d): Press %s for %s...  (Esc cancels)", s->player + 1,
                 s->cap_pad ? "pad button" : "key", s->c->label[a]);
    else
        snprintf(t, sizeof t, "P%d %s: press a %s.  Esc = cancel, Backspace = clear", s->player + 1,
                 s->c->label[a], s->cap_pad ? "gamepad button / D-pad / stick" : "key");
    set_status(s, t);
    refresh(s);
}

static void snapshot_pads(dlg_state *s) {
    int i, j, b, a;
    memset(s->prev_btn, 0, sizeof s->prev_btn);
    memset(s->prev_axis, 0, sizeof s->prev_axis);
    SDL_GameControllerUpdate();
    for (i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_GameController *p;
        if (!SDL_IsGameController(i)) continue;
        p = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!p) p = SDL_GameControllerOpen(i);
        if (!p) continue;
        for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
            if (SDL_GameControllerGetButton(p, (SDL_GameControllerButton)b)) s->prev_btn[b] = 1;
        for (a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++)
            for (j = 0; j < 2; j++) {
                int v = SDL_GameControllerGetAxis(p, (SDL_GameControllerAxis)a);
                int on = (a >= SDL_CONTROLLER_AXIS_TRIGGERLEFT) ? (j && v > 16000) : (j ? v > 20000 : v < -20000);
                if (on) s->prev_axis[a * 2 + j] = 1;
            }
    }
}

static void begin_capture(dlg_state *s, int act, int pad) {
    s->cap_act = act;
    s->cap_pad = pad;
    if (pad) snapshot_pads(s);
    prompt_capture(s);
    SetFocus(s->dlg);
}

static void end_capture(dlg_state *s, const char *msg) {
    s->cap_act = -1;
    s->wizard = 0;
    set_status(s, msg);
    refresh(s);
}

/* Store a captured value and advance the wizard if running. */
static void captured(dlg_state *s, int value) {
    int a = s->cap_act;
    if (a < 0) return;
    if (s->cap_pad) s->c->pad[s->player][a] = value;
    else s->c->key[s->player][a] = value;
    s->changed = 1;
    if (s->wizard) {
        s->wiz_pos++;
        if (s->wiz_pos < s->norder) {
            begin_capture(s, s->order[s->wiz_pos], s->cap_pad);
            return;
        }
        end_capture(s, "Wizard finished. Bindings saved when the dialog closes.");
        return;
    }
    end_capture(s, "Bound. Bindings are saved when the dialog closes.");
}

static void poll_pads(dlg_state *s) {
    int i, b, a, j;
    unsigned char cur_btn[SDL_CONTROLLER_BUTTON_MAX] = {0};
    unsigned char cur_axis[SDL_CONTROLLER_AXIS_MAX * 2] = {0};
    int hit = 0;
    SDL_GameControllerUpdate();
    for (i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_GameController *p;
        if (!SDL_IsGameController(i)) continue;
        p = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!p) continue;
        for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
            if (SDL_GameControllerGetButton(p, (SDL_GameControllerButton)b)) cur_btn[b] = 1;
        for (a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++)
            for (j = 0; j < 2; j++) {
                int v = SDL_GameControllerGetAxis(p, (SDL_GameControllerAxis)a);
                int on = (a >= SDL_CONTROLLER_AXIS_TRIGGERLEFT) ? (j && v > 16000) : (j ? v > 20000 : v < -20000);
                if (on) cur_axis[a * 2 + j] = 1;
            }
    }
    if (s->cap_act >= 0 && s->cap_pad) {
        for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX && !hit; b++)
            if (cur_btn[b] && !s->prev_btn[b]) { hit = AP_PAD_BTN(b); }
        for (a = 0; a < SDL_CONTROLLER_AXIS_MAX * 2 && !hit; a++)
            if (cur_axis[a] && !s->prev_axis[a]) hit = 100 + a;
        if (hit) {
            memcpy(s->prev_btn, cur_btn, sizeof cur_btn);
            memcpy(s->prev_axis, cur_axis, sizeof cur_axis);
            captured(s, hit);
            return;
        }
    }
    memcpy(s->prev_btn, cur_btn, sizeof cur_btn);
    memcpy(s->prev_axis, cur_axis, sizeof cur_axis);
}

static void close_dialog(dlg_state *s) {
    s->done = 1;
}

static LRESULT CALLBACK dlg_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    dlg_state *s = g_ds;
    switch (msg) {
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (!s) break;
        if (HIWORD(wp) == BN_CLICKED) {
            if (id >= IDC_KEY && id < IDC_KEY + AP_MAX_ACTIONS) {
                s->wizard = 0;
                begin_capture(s, id - IDC_KEY, 0);
                return 0;
            }
            if (id >= IDC_PAD && id < IDC_PAD + AP_MAX_ACTIONS) {
                s->wizard = 0;
                begin_capture(s, id - IDC_PAD, 1);
                return 0;
            }
            if (id == IDC_WIZK || id == IDC_WIZP) {
                s->wizard = id == IDC_WIZK ? 1 : 2;
                s->wiz_pos = 0;
                if (s->norder) begin_capture(s, s->order[0], id == IDC_WIZP);
                return 0;
            }
            if (id == IDC_RESET || id == IDC_RESETALL) {
                s->cap_act = -1; s->wizard = 0;
                ap_controls_reset(s->c, id == IDC_RESET ? s->player : -1);
                s->changed = 1;
                set_status(s, id == IDC_RESET ? "Defaults restored for this player." : "Defaults restored for all players.");
                refresh(s);
                return 0;
            }
            if (id == IDC_CLOSE || id == IDCANCEL) {
                if (s->cap_act >= 0 && id == IDCANCEL) { end_capture(s, "Cancelled."); return 0; }
                close_dialog(s);
                return 0;
            }
        }
        break;
    }
    case WM_NOTIFY:
        if (s && ((NMHDR *)lp)->idFrom == IDC_TAB && ((NMHDR *)lp)->code == TCN_SELCHANGE) {
            int sel = TabCtrl_GetCurSel(s->tab);
            if (sel >= 0 && sel < s->c->num_players) s->player = sel;
            s->cap_act = -1; s->wizard = 0;
            set_status(s, "Click a Keyboard or Gamepad cell to rebind it, or use a Wizard.");
            refresh(s);
            return 0;
        }
        break;
    case WM_TIMER:
        if (s) poll_pads(s);
        return 0;
    case WM_CLOSE:
        if (s) close_dialog(s);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static HWND mk(HWND parent, const wchar_t *cls, const char *text, DWORD style, int x, int y, int w, int hh, int id, HFONT f) {
    wchar_t wt[160];
    HWND c;
    MultiByteToWideChar(CP_UTF8, 0, text, -1, wt, 160);
    c = CreateWindowExW(0, cls, wt, WS_CHILD | WS_VISIBLE | style, x, y, w, hh, parent, (HMENU)(INT_PTR)id,
                        GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)f, TRUE);
    return c;
}

int ap_controls_dialog(SDL_Window *owner, ap_controls *c) {
    static int registered;
    dlg_state st;
    HWND owner_hwnd = ap_native_hwnd(owner);
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_TAB_CLASSES};
    RECT rc;
    int W = 560, H, i, p, x, y, dlg_w, dlg_h;
    MSG msg;
    HINSTANCE inst = GetModuleHandleW(NULL);

    memset(&st, 0, sizeof st);
    st.c = c;
    st.before = *c;
    st.cap_act = -1;
    for (i = 0; i < AP_MAX_ACTIONS; i++) if (c->used[i]) st.order[st.norder++] = i;
    H = 120 + st.norder * 30 + 90;
    g_ds = &st;

    InitCommonControlsEx(&icc);
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = dlg_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"ArcadePortControls";
        RegisterClassW(&wc);
        registered = 1;
    }
    st.font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    rc.left = 0; rc.top = 0; rc.right = W; rc.bottom = H;
    AdjustWindowRectEx(&rc, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    dlg_w = rc.right - rc.left; dlg_h = rc.bottom - rc.top;
    if (owner_hwnd) {
        RECT o;
        GetWindowRect(owner_hwnd, &o);
        x = o.left + ((o.right - o.left) - dlg_w) / 2;
        y = o.top + ((o.bottom - o.top) - dlg_h) / 2;
    } else { x = y = CW_USEDEFAULT; }
    st.dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"ArcadePortControls", L"Controls",
                             WS_CAPTION | WS_SYSMENU | WS_POPUP, x, y, dlg_w, dlg_h, owner_hwnd, NULL, inst, NULL);
    if (!st.dlg) { g_ds = NULL; return 0; }

    st.tab = mk(st.dlg, WC_TABCONTROLW, "", WS_TABSTOP, 8, 8, W - 16, 30 + st.norder * 30 + 36, IDC_TAB, st.font);
    for (p = 0; p < c->num_players; p++) {
        TCITEMW ti;
        wchar_t t[8];
        memset(&ti, 0, sizeof ti);
        ti.mask = TCIF_TEXT;
        swprintf(t, 8, L"P%d", p + 1);
        ti.pszText = t;
        /* Always the Unicode message: without UNICODE, TabCtrl_InsertItem sends TCM_INSERTITEMA,
           which reads the UTF-16 "P1" as ANSI and stops at the NUL after "P". */
        SendMessageW(st.tab, TCM_INSERTITEMW, (WPARAM)p, (LPARAM)&ti);
    }
    mk(st.dlg, L"STATIC", "Action", 0, 28, 46, 150, 20, 0, st.font);
    mk(st.dlg, L"STATIC", "Keyboard", 0, 190, 46, 150, 20, IDC_HDRK, st.font);
    mk(st.dlg, L"STATIC", "Gamepad", 0, 360, 46, 150, 20, IDC_HDRP, st.font);
    for (i = 0; i < st.norder; i++) {
        int a = st.order[i];
        int ry = 68 + i * 30;
        st.lbl[a] = mk(st.dlg, L"STATIC", c->label[a], 0, 28, ry + 4, 150, 20, IDC_LBL + a, st.font);
        st.kb[a] = mk(st.dlg, L"BUTTON", "", WS_TABSTOP | BS_PUSHBUTTON, 190, ry, 160, 26, IDC_KEY + a, st.font);
        st.pb[a] = mk(st.dlg, L"BUTTON", "", WS_TABSTOP | BS_PUSHBUTTON, 360, ry, 160, 26, IDC_PAD + a, st.font);
    }
    y = 68 + st.norder * 30 + 8;
    st.status = mk(st.dlg, L"STATIC", "Click a Keyboard or Gamepad cell to rebind it, or use a Wizard.", 0, 16, y, W - 32, 20, IDC_STATUS, st.font);
    y += 26;
    mk(st.dlg, L"BUTTON", "Wizard: Keyboard", WS_TABSTOP, 16, y, 130, 28, IDC_WIZK, st.font);
    mk(st.dlg, L"BUTTON", "Wizard: Gamepad", WS_TABSTOP, 152, y, 130, 28, IDC_WIZP, st.font);
    mk(st.dlg, L"BUTTON", "Reset Player", WS_TABSTOP, 288, y, 100, 28, IDC_RESET, st.font);
    mk(st.dlg, L"BUTTON", "Reset All", WS_TABSTOP, 392, y, 76, 28, IDC_RESETALL, st.font);
    mk(st.dlg, L"BUTTON", "Close", WS_TABSTOP | BS_DEFPUSHBUTTON, 474, y, 70, 28, IDC_CLOSE, st.font);
    refresh(&st);

    if (owner_hwnd) EnableWindow(owner_hwnd, FALSE);
    ShowWindow(st.dlg, SW_SHOW);
    SetTimer(st.dlg, 1, 16, NULL);

    while (!st.done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        /* Capture keys before IsDialogMessage turns them into navigation. */
        if (st.cap_act >= 0 && (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) &&
            (msg.hwnd == st.dlg || IsChild(st.dlg, msg.hwnd))) {
            int vk = (int)msg.wParam;
            if (vk == VK_ESCAPE) { end_capture(&st, "Cancelled."); continue; }
            if (vk == VK_BACK) { captured(&st, 0); continue; }
            if (!st.cap_pad) {
                /* Hardware scan code (set 1, bit 24 = extended) -> SDL scancode. */
                int hw = (int)((msg.lParam >> 16) & 0xff);
                int ext = (msg.lParam & (1 << 24)) != 0;
                SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
                if (!ext && hw > 0 && hw < 128) sc = win_scancode[hw];
                else if (ext) {
                    switch (hw) {
                    case 0x1c: sc = SDL_SCANCODE_KP_ENTER; break;
                    case 0x1d: sc = SDL_SCANCODE_RCTRL; break;
                    case 0x35: sc = SDL_SCANCODE_KP_DIVIDE; break;
                    case 0x38: sc = SDL_SCANCODE_RALT; break;
                    case 0x47: sc = SDL_SCANCODE_HOME; break;
                    case 0x48: sc = SDL_SCANCODE_UP; break;
                    case 0x49: sc = SDL_SCANCODE_PAGEUP; break;
                    case 0x4b: sc = SDL_SCANCODE_LEFT; break;
                    case 0x4d: sc = SDL_SCANCODE_RIGHT; break;
                    case 0x4f: sc = SDL_SCANCODE_END; break;
                    case 0x50: sc = SDL_SCANCODE_DOWN; break;
                    case 0x51: sc = SDL_SCANCODE_PAGEDOWN; break;
                    case 0x52: sc = SDL_SCANCODE_INSERT; break;
                    case 0x53: sc = SDL_SCANCODE_DELETE; break;
                    case 0x5b: sc = SDL_SCANCODE_LGUI; break;
                    case 0x5c: sc = SDL_SCANCODE_RGUI; break;
                    default: break;
                    }
                }
                if (sc == SDL_SCANCODE_UNKNOWN) {
                    /* Fall back to the virtual key for letters/digits. */
                    if ((vk >= 'A' && vk <= 'Z')) sc = (SDL_Scancode)(SDL_SCANCODE_A + vk - 'A');
                }
                if (sc != SDL_SCANCODE_UNKNOWN) captured(&st, (int)sc);
            }
            continue;
        }
        if (st.cap_act >= 0 && msg.message == WM_CHAR) continue;
        if (!IsDialogMessageW(st.dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    KillTimer(st.dlg, 1);
    if (owner_hwnd) { EnableWindow(owner_hwnd, TRUE); SetForegroundWindow(owner_hwnd); }
    DestroyWindow(st.dlg);
    g_ds = NULL;
    /* Drop input that arrived while the dialog was open. */
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    return st.changed;
}
#endif

/* ---------------- Phase 8b: Version Selector dialog ---------------- */
#ifndef _WIN32
int ap_version_dialog(const char *zip_name, const char *const *labels, int n, int preselect) {
    (void)zip_name; (void)labels; (void)n; (void)preselect;
    return -2;
}
#else
typedef struct vs_state { HWND dlg, list; int result, done; } vs_state;
static vs_state *g_vs;

static LRESULT CALLBACK vs_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    vs_state *s = g_vs;
    switch (msg) {
    case WM_COMMAND:
        if (!s) break;
        if (LOWORD(wp) == IDOK || (LOWORD(wp) == 100 && HIWORD(wp) == LBN_DBLCLK)) {
            int sel = (int)SendMessageW(s->list, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR) { s->result = sel; s->done = 1; }
            return 0;
        }
        if (LOWORD(wp) == IDCANCEL) { s->result = -1; s->done = 1; return 0; }
        break;
    case WM_CLOSE:
        if (s) { s->result = -1; s->done = 1; }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int ap_version_dialog(const char *zip_name, const char *const *labels, int n, int preselect) {
    static int registered;
    vs_state st;
    HWND owner = GetActiveWindow();
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    RECT rc, o;
    int W = 520, rows = n > 14 ? 14 : n, LH, H, i, x, y;
    MSG msg;
    wchar_t title[300], line[400];
    HINSTANCE inst = GetModuleHandleW(NULL);
    if (n <= 0) return -1;
    memset(&st, 0, sizeof st);
    st.result = -1;
    g_vs = &st;
    if (!registered) {
        WNDCLASSW wc;
        memset(&wc, 0, sizeof wc);
        wc.lpfnWndProc = vs_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"ArcadePortVersions";
        RegisterClassW(&wc);
        registered = 1;
    }
    LH = 18 * rows + 8;
    H = 44 + LH + 52;
    rc.left = 0; rc.top = 0; rc.right = W; rc.bottom = H;
    AdjustWindowRectEx(&rc, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    if (owner) GetWindowRect(owner, &o);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &o, 0);
    x = o.left + ((o.right - o.left) - (rc.right - rc.left)) / 2;
    y = o.top + ((o.bottom - o.top) - (rc.bottom - rc.top)) / 2;
    {
        wchar_t wz[200];
        MultiByteToWideChar(CP_UTF8, 0, zip_name ? zip_name : "", -1, wz, 200);
        swprintf(title, 300, L"Choose version - %ls", wz);
    }
    st.dlg = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST, L"ArcadePortVersions", title,
                             WS_CAPTION | WS_SYSMENU | WS_POPUP, x, y, rc.right - rc.left, rc.bottom - rc.top,
                             owner, NULL, inst, NULL);
    if (!st.dlg) { g_vs = NULL; return -2; }
    {
        wchar_t t[200];
        HWND p;
        swprintf(t, 200, L"This zip contains %d supported versions. Choose one to play:", n);
        p = CreateWindowExW(0, L"STATIC", t, WS_CHILD | WS_VISIBLE, 16, 12, W - 32, 20, st.dlg, NULL, inst, NULL);
        SendMessageW(p, WM_SETFONT, (WPARAM)font, TRUE);
    }
    st.list = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                              16, 38, W - 32, LH, st.dlg, (HMENU)(INT_PTR)100, inst, NULL);
    SendMessageW(st.list, WM_SETFONT, (WPARAM)font, TRUE);
    for (i = 0; i < n; i++) {
        MultiByteToWideChar(CP_UTF8, 0, labels[i], -1, line, 400);
        SendMessageW(st.list, LB_ADDSTRING, 0, (LPARAM)line);
    }
    SendMessageW(st.list, LB_SETCURSEL, (WPARAM)(preselect >= 0 && preselect < n ? preselect : 0), 0);
    {
        HWND b1 = CreateWindowExW(0, L"BUTTON", L"Play", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                  W - 200, 46 + LH, 88, 28, st.dlg, (HMENU)(INT_PTR)IDOK, inst, NULL);
        HWND b2 = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                  W - 104, 46 + LH, 88, 28, st.dlg, (HMENU)(INT_PTR)IDCANCEL, inst, NULL);
        SendMessageW(b1, WM_SETFONT, (WPARAM)font, TRUE);
        SendMessageW(b2, WM_SETFONT, (WPARAM)font, TRUE);
    }
    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(st.dlg, SW_SHOW);
    SetForegroundWindow(st.dlg);
    SetFocus(st.list);
    while (!st.done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { st.result = -1; break; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            int sel = (int)SendMessageW(st.list, LB_GETCURSEL, 0, 0);
            if (sel != LB_ERR) { st.result = sel; break; }
        }
        if (!IsDialogMessageW(st.dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    DestroyWindow(st.dlg);
    g_vs = NULL;
    return st.result;
}
#endif

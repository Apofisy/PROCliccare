/*
 * Pro Cliccare 1.0 - mouse automation tool for Windows (native Win32).
 * One small exe with no runtime.
 */
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <math.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>
#include "config.h"
#include "shot.h"

#define APP_NAME  L"PRO CLICCARE v1.0"
#define APP_CLASS L"ProCliccareMain"

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x11
#endif
#ifndef WDA_MONITOR
#define WDA_MONITOR 1
#endif

enum { WM_APP_DONE = WM_APP + 1, WM_APP_SNAP, WM_TRAY, WM_APP_FAILSAFE };
enum { HK_STOP = 0x5151, HK_TRAY, HK_EXIT, HK_PAUSE };
enum { T_STATUS = 1, T_MARQ = 2 };
static int g_mq, g_mqOn;
enum { PANEL_ENGINE, PANEL_NODES, PANEL_SYS };

/* ------------------------------------------------------------------ theme */
typedef struct {
    COLORREF bgDeep, bgGlass, cyan, cyanGlow, orange, danger, text, muted, border;
} Theme;
static const Theme THEME_DARK  = { RGB(0x02,0x05,0x0a), RGB(0x0a,0x12,0x1e), RGB(0x00,0xf2,0xff), RGB(0x00,0xa2,0xff),
                                   RGB(0xff,0x9d,0x00), RGB(0xff,0x2e,0x63), RGB(0xe0,0xf7,0xff), RGB(0x5a,0x7a,0x8a), RGB(0x1a,0x3a,0x5a) };
static const Theme THEME_LIGHT = { RGB(0xf0,0xf5,0xf9), RGB(0xff,0xff,0xff), RGB(0x00,0x99,0xcc), RGB(0x00,0x77,0xaa),
                                   RGB(0xe6,0x8a,0x00), RGB(0xcc,0x00,0x33), RGB(0x1a,0x2a,0x3a), RGB(0x7a,0x8a,0x9a), RGB(0xd0,0xdc,0xe5) };
#define TH (g_cfg.light ? THEME_LIGHT : THEME_DARK)

/* ---------------------------------------------------------------- globals */
static HINSTANCE g_inst;
static HWND g_hwnd, g_guide, g_viewer, g_overlay;
static Config g_cfg;
static int g_dpi = 96;
static int g_panel = PANEL_ENGINE, g_compact;
static wchar_t g_status[64] = L"SYSTEM READY";
static volatile LONG g_running;
static int g_trayActive;
static int g_bind = -1;                  /* hotkey being re-bound, -1 none */
static int g_nodeScroll, g_listDrag;
#define LIST_Y 170
#define LIST_ROW 20
#define LIST_ROWS 7
static HFONT fSeg8, fSeg7, fSeg9, fCon8, fCon10, fCon7, fCon20, fSym10, fSym8, fEdit;
enum { E_MIN, E_MAX, E_ROUNDS, E_JIT, E_COUNT, E_PROF, E_X, E_Y, E_WAIT, E_N };
static HWND g_ed[E_N];
static RECT g_box[E_N];
#define edMin g_ed[E_MIN]
#define edMax g_ed[E_MAX]
#define edRounds g_ed[E_ROUNDS]
#define edJit g_ed[E_JIT]
#define edCount g_ed[E_COUNT]
static int g_sel = -1;               /* node selected in the list */
static int g_inSet;                  /* >0 while we fill edit boxes ourselves */
static int g_pick = -1;              /* node being re-picked, -1 when recording normally */
static HBRUSH g_editBrush;

#define SC(v) MulDiv((v), g_dpi, 96)
#define WIN_W 260
#define WIN_H 430
#define COMPACT_H 78

/* ------------------------------------------------------- hit-test registry */
enum {
    ID_NONE, ID_CLOSE, ID_MIN, ID_HELP, ID_COLLAPSE, ID_START, ID_PAUSE,
    ID_TAB_ENGINE, ID_TAB_NODES, ID_GEAR, ID_LOG,
    ID_FOLDER, ID_T_JITTER, ID_T_RANDOM, ID_T_SHOTS, ID_T_STEALTH, ID_SHOTAREA,
    ID_T_STARTWIN, ID_T_TOP, ID_T_THEME, ID_T_CORNER, ID_T_PORTABLE, ID_SLIDER, ID_OPENLOG,
    ID_RECORD, ID_ADD, ID_CLEAR, ID_PICK, ID_PREV, ID_NEXT, ID_PNEW, ID_PDEL,
    ID_HK0, ID_HK1, ID_HK2, ID_HK3,
    ID_NSCROLL, ID_NBTN = 1000, ID_NCLK = 2000, ID_NDEL = 3000, ID_NSEL = 4000, ID_NUP = 5000, ID_NDN = 6000
};
typedef struct { RECT r; int id; } Item;
static Item g_items[400];
static int g_nitems, g_hover, g_press;
static int g_slideDrag;

static void reg(int id, RECT r) { if (g_nitems < 400) { g_items[g_nitems].r = r; g_items[g_nitems].id = id; g_nitems++; } }
static int hit(int x, int y) {
    int i;
    for (i = g_nitems - 1; i >= 0; i--)
        if (x >= g_items[i].r.left && x < g_items[i].r.right && y >= g_items[i].r.top && y < g_items[i].r.bottom) return g_items[i].id;
    return ID_NONE;
}

/* ---------------------------------------------------------------- helpers */
static void msgbox(const wchar_t *title, const wchar_t *text, UINT icon) {
    MessageBoxW(g_hwnd && IsWindowVisible(g_hwnd) ? g_hwnd : NULL, text, title, MB_OK | icon | MB_SETFOREGROUND);
}

static HFONT mkfont(const wchar_t *face, int pt, int bold) {
    return CreateFontW(-MulDiv(pt, g_dpi, 72), 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}
static void free_fonts(void) {
    HFONT *f[] = { &fSeg8, &fSeg7, &fSeg9, &fCon8, &fCon10, &fCon7, &fCon20, &fSym10, &fSym8, &fEdit };
    int i;
    for (i = 0; i < 10; i++) if (*f[i]) { DeleteObject(*f[i]); *f[i] = NULL; }
}
static void make_fonts(void) {
    free_fonts();
    fSeg8 = mkfont(L"Segoe UI", 8, 1);  fSeg7 = mkfont(L"Segoe UI", 7, 1);  fSeg9 = mkfont(L"Segoe UI", 9, 0);
    fCon8 = mkfont(L"Consolas", 8, 1);  fCon10 = mkfont(L"Consolas", 10, 1); fCon7 = mkfont(L"Consolas", 7, 0);
    fCon20 = mkfont(L"Consolas", 20, 1);
    fSym10 = mkfont(L"Segoe UI Symbol", 10, 1); fSym8 = mkfont(L"Segoe UI Symbol", 8, 1);
    fEdit = mkfont(L"Consolas", 9, 0);
}

static RECT SR(int l, int t, int w, int h) { RECT r; r.left = SC(l); r.top = SC(t); r.right = SC(l + w); r.bottom = SC(t + h); return r; }

static void text_in(HDC dc, const wchar_t *s, RECT r, HFONT f, COLORREF c, UINT fmt) {
    HGDIOBJ o = SelectObject(dc, f);
    SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, fmt | DT_NOPREFIX | DT_SINGLELINE);
    SelectObject(dc, o);
}

static void rrect(HDC dc, RECT r, int rad, COLORREF fill, COLORREF line, int lw) {
    HBRUSH b = fill == (COLORREF)-1 ? (HBRUSH)GetStockObject(NULL_BRUSH) : CreateSolidBrush(fill);
    HPEN p = line == (COLORREF)-1 ? (HPEN)GetStockObject(NULL_PEN) : CreatePen(PS_SOLID, SC(lw) < 1 ? 1 : SC(lw), line);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, SC(rad) * 2, SC(rad) * 2);
    SelectObject(dc, ob); SelectObject(dc, op);
    if (fill != (COLORREF)-1) DeleteObject(b);
    if (line != (COLORREF)-1) DeleteObject(p);
}
static void fillr(HDC dc, RECT r, COLORREF c) { HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void framer(HDC dc, RECT r, COLORREF c, int w) {
    RECT t;
    int p = SC(w) < 1 ? 1 : SC(w);
    t = r; t.bottom = t.top + p; fillr(dc, t, c);
    t = r; t.top = t.bottom - p; fillr(dc, t, c);
    t = r; t.right = t.left + p; fillr(dc, t, c);
    t = r; t.left = t.right - p; fillr(dc, t, c);
}

static double frand(void) {
    static unsigned long long s;
    if (!s) { LARGE_INTEGER q; QueryPerformanceCounter(&q); s = (unsigned long long)q.QuadPart * 2862933555777941757ULL + 3037000493ULL; }
    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
    return (double)(s >> 11) / 9007199254740992.0;
}

static int parse_double(const wchar_t *s, double *out) {
    wchar_t *e; double v;
    while (*s == L' ') s++;
    if (!*s) return 0;
    v = wcstod(s, &e);
    while (*e == L' ') e++;
    if (*e || e == s) return 0;
    *out = v; return 1;
}
static int parse_int(const wchar_t *s, int *out) {
    wchar_t *e; long v;
    while (*s == L' ') s++;
    if (!*s) return 0;
    v = wcstol(s, &e, 10);
    while (*e == L' ') e++;
    if (*e || e == s) return 0;
    *out = (int)v; return 1;
}
static void get_edit(HWND h, wchar_t *b, int n) { GetWindowTextW(h, b, n); }
static void set_edit_num(HWND h, double v, int isint) {
    wchar_t b[40];
    if (isint) swprintf(b, 40, L"%d", (int)v); else swprintf(b, 40, L"%g", v);
    SetWindowTextW(h, b);
}

static void set_status(const wchar_t *s, int flash) {
    wcsncpy(g_status, s, 63); g_status[63] = 0;
    g_mq = -20;
    if (g_hwnd) {
        InvalidateRect(g_hwnd, NULL, FALSE);
        if (flash) SetTimer(g_hwnd, T_STATUS, 2000, NULL);
        SetTimer(g_hwnd, T_MARQ, 60, NULL);
    }
}

static void apply_affinity(HWND h) {
    if (!h) return;
    if (g_cfg.stealth) {
        if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) SetWindowDisplayAffinity(h, WDA_MONITOR);
    } else SetWindowDisplayAffinity(h, 0);
}
static void apply_affinity_all(void) { apply_affinity(g_hwnd); apply_affinity(g_guide); apply_affinity(g_viewer); }

static void apply_alpha(void) {
    int a = g_cfg.transparency * 255 / 10;
    int min = 3 * 255 / 10;
    if (a < min) a = min;
    if (g_hwnd) SetLayeredWindowAttributes(g_hwnd, 0, (BYTE)a, LWA_ALPHA);
    if (g_guide) SetLayeredWindowAttributes(g_guide, 0, (BYTE)a, LWA_ALPHA);
}

/* ------------------------------------------------------- engine (clicking) */
typedef struct { int index; wchar_t rel[64]; wchar_t time[16]; } Step;
static Step g_steps[4096];
static int g_nsteps;
static CRITICAL_SECTION g_stepsCs;
static HANDLE g_stopEv, g_thread;
static LONG g_gen;
static wchar_t g_sessionDir[MAX_PATH];
static wchar_t g_lastSession[MAX_PATH];

typedef struct {
    Node nodes[MAX_NODES]; int count;
    double minD, maxD; int rounds, jitter, jitterPx, random, shots, area;
    wchar_t dir[MAX_PATH]; LONG gen;
} Job;

static volatile LONG g_paused, g_cornerOn, g_failsafe, g_lastX, g_lastY;

/* Is the cursor in a corner of the monitor it is on? */
static BOOL at_corner(POINT p) {
    MONITORINFO mi; int nx, ny;
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi)) return FALSE;
    nx = p.x <= mi.rcMonitor.left + 1 || p.x >= mi.rcMonitor.right - 2;
    ny = p.y <= mi.rcMonitor.top + 1 || p.y >= mi.rcMonitor.bottom - 2;
    return nx && ny;
}
/* Corner stop: only when the USER moved the mouse there (a node placed in a corner by us does not count). */
static BOOL failsafe_hit(void) {
    POINT p;
    if (!g_cornerOn || !GetCursorPos(&p)) return FALSE;
    if (abs(p.x - g_lastX) <= 4 && abs(p.y - g_lastY) <= 4) return FALSE;
    return at_corner(p);
}

/* Waits `sec` seconds, but only while not paused. TRUE = time elapsed, FALSE = stopped (STOP or corner).
   isleep(0) is the "gate" before every click. */
static BOOL isleep(double sec) {
    LONG ms = sec <= 0 ? 0 : (LONG)(sec * 1000.0 + 0.5);
    for (;;) {
        if (WaitForSingleObject(g_stopEv, 0) != WAIT_TIMEOUT) return FALSE;
        if (g_paused) { WaitForSingleObject(g_stopEv, 50); continue; }
        if (failsafe_hit()) {
            if (!InterlockedExchange(&g_failsafe, 1)) PostMessageW(g_hwnd, WM_APP_FAILSAFE, 0, 0);
            SetEvent(g_stopEv);
            return FALSE;
        }
        if (ms <= 0) return TRUE;
        { LONG sl = ms > 50 ? 50 : ms; if (WaitForSingleObject(g_stopEv, (DWORD)sl) != WAIT_TIMEOUT) return FALSE; ms -= sl; }
    }
}

static void mouse_event_send(DWORD flag) {
    INPUT in; memset(&in, 0, sizeof in);
    in.type = INPUT_MOUSE; in.mi.dwFlags = flag;
    SendInput(1, &in, sizeof in);
}

static void do_click(int x, int y, int right, int clicks) {
    DWORD dn = right ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN, up = right ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
    int i; POINT p;
    SetCursorPos(x, y);
    if (GetCursorPos(&p)) { g_lastX = p.x; g_lastY = p.y; }
    if (!isleep(0.05)) return;             /* STOP between move and click: no click (fix vs 1.2) */
    if (clicks == 0) return;
    for (i = 0; i < clicks; i++) {
        mouse_event_send(dn);
        Sleep(30);                         /* never leave a button held down */
        mouse_event_send(up);
        if (clicks > 1 && !isleep(0.08)) return;
    }
}

static void ts_now(wchar_t *a, size_t an, const wchar_t *fmt) {
    time_t t = time(NULL); struct tm tmv;
    localtime_s(&tmv, &t);
    wcsftime(a, an, fmt, &tmv);
}

/* which part of the screen a screenshot covers, for a click at (x,y) */
static void shot_target_rect(int area, int x, int y, RECT *r) {
    POINT pt; pt.x = x; pt.y = y;
    r->left = GetSystemMetrics(SM_XVIRTUALSCREEN); r->top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    r->right = r->left + GetSystemMetrics(SM_CXVIRTUALSCREEN); r->bottom = r->top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (area >= 1) {
        MONITORINFO mi; mi.cbSize = sizeof mi;
        if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi)) *r = mi.rcMonitor;
    }
    if (area == 2) {
        HWND w = GetAncestor(WindowFromPoint(pt), GA_ROOT);
        RECT wr;
        if (w && !IsIconic(w)) {
            if (DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &wr, sizeof wr) != S_OK) GetWindowRect(w, &wr);
            if (wr.right - wr.left > 20 && wr.bottom - wr.top > 20) {
                RECT vs = *r; IntersectRect(r, &wr, &vs);      /* stay inside the monitor of the target */
                if (IsRectEmpty(r)) *r = vs;
            }
        }
    }
}

static DWORD WINAPI click_thread(LPVOID p) {
    Job *j = (Job *)p;
    int done = 0, i, hasSteps;
    while (WaitForSingleObject(g_stopEv, 0) == WAIT_TIMEOUT) {
        Node order[MAX_NODES]; int n = j->count;
        memcpy(order, j->nodes, sizeof(Node) * (size_t)n);
        if (j->random) for (i = n - 1; i > 0; i--) { int k = (int)(frand() * (i + 1)); Node t = order[i]; order[i] = order[k]; order[k] = t; }
        for (i = 0; i < n; i++) {
            Node *nd = &order[i]; int x = nd->x, y = nd->y;
            if (!isleep(j->minD + (j->maxD - j->minD) * frand())) break;
            if (nd->delay > 0 && !isleep(nd->delay)) break;
            if (j->jitter && j->jitterPx > 0) {
                int span = j->jitterPx * 2 + 1;
                x += (int)(frand() * span) - j->jitterPx;
                y += (int)(frand() * span) - j->jitterPx;
            }
            if (j->shots && nd->clicks > 0) {
                wchar_t stamp[32], name[96], path[MAX_PATH + 120]; int idx; RECT sr;
                if (!isleep(0.5)) break;
                EnterCriticalSection(&g_stepsCs); idx = g_nsteps + 1; LeaveCriticalSection(&g_stepsCs);
                ts_now(stamp, 32, L"%Y-%m-%d_%H-%M-%S");
                swprintf(name, 96, L"%ls_step_%d.jpg", stamp, idx);
                swprintf(path, MAX_PATH + 120, L"%ls\\%ls", j->dir, name);
                shot_target_rect(j->area, x, y, &sr);
                if (shot_capture_rect_jpeg(path, sr.left, sr.top, sr.right - sr.left, sr.bottom - sr.top)) {
                    EnterCriticalSection(&g_stepsCs);
                    if (g_nsteps < 4096) {
                        Step *s = &g_steps[g_nsteps++];
                        s->index = idx; wcsncpy(s->rel, name, 63); s->rel[63] = 0;
                        ts_now(s->time, 16, L"%H:%M:%S");
                    }
                    LeaveCriticalSection(&g_stepsCs);
                    PostMessageW(g_hwnd, WM_APP_SNAP, (WPARAM)idx, 0);
                } else log_write(L"ERROR screenshot failed: %ls", path);
            }
            if (!isleep(0)) break;                       /* pause gate / STOP / corner right before the click */
            do_click(x, y, nd->right, nd->clicks);
        }
        if (WaitForSingleObject(g_stopEv, 0) != WAIT_TIMEOUT) break;
        done++;
        if (j->rounds > 0 && done >= j->rounds) break;
    }
    EnterCriticalSection(&g_stepsCs); hasSteps = g_nsteps > 0; LeaveCriticalSection(&g_stepsCs);
    PostMessageW(g_hwnd, WM_APP_DONE, (WPARAM)(hasSteps && j->shots), (LPARAM)j->gen);
    free(j);
    return 0;
}

/* ------------------------------------------------------- config <-> UI */
static void layout_edits(void);
static void sync_node_edits(void) {
    int ok = g_sel >= 0 && g_sel < g_cfg.nodeCount; wchar_t b[40];
    g_inSet++;
    if (ok) {
        Node *n = &g_cfg.nodes[g_sel];
        swprintf(b, 40, L"%d", n->x); SetWindowTextW(g_ed[E_X], b);
        swprintf(b, 40, L"%d", n->y); SetWindowTextW(g_ed[E_Y], b);
        swprintf(b, 40, L"%g", n->delay); SetWindowTextW(g_ed[E_WAIT], b);
    } else {
        SetWindowTextW(g_ed[E_X], L""); SetWindowTextW(g_ed[E_Y], L""); SetWindowTextW(g_ed[E_WAIT], L"");
    }
    g_inSet--;
    EnableWindow(g_ed[E_X], ok); EnableWindow(g_ed[E_Y], ok); EnableWindow(g_ed[E_WAIT], ok);
    if (g_hwnd) layout_edits();
}

static void edits_from_cfg(void) {
    g_inSet++;
    set_edit_num(edMin, g_cfg.minDelay, 0);
    set_edit_num(edMax, g_cfg.maxDelay, 0);
    set_edit_num(edRounds, g_cfg.rounds, 1);
    set_edit_num(edJit, g_cfg.jitterPx, 1);
    SetWindowTextW(g_ed[E_PROF], g_cfg.prof[g_cfg.cur].name);
    g_inSet--;
    sync_node_edits();
}

/* Read the number fields. Returns 0 and fills err if one is not a valid number. */
static int cfg_from_edits(wchar_t *err, size_t en) {
    wchar_t b[64]; double d; int v, ok = 1;
    get_edit(edMin, b, 64);
    if (parse_double(b, &d) && d >= 0) g_cfg.minDelay = d; else { swprintf(err, en, L"Min Delay must be a number (seconds)."); ok = 0; }
    get_edit(edMax, b, 64);
    if (ok) { if (parse_double(b, &d) && d >= 0) g_cfg.maxDelay = d; else { swprintf(err, en, L"Max Delay must be a number (seconds)."); ok = 0; } }
    get_edit(edRounds, b, 64);
    if (ok) { if (parse_int(b, &v) && v >= 0) g_cfg.rounds = v; else { swprintf(err, en, L"Rounds must be a whole number (0 = until stopped)."); ok = 0; } }
    get_edit(edJit, b, 64);
    if (ok) { if (parse_int(b, &v)) g_cfg.jitterPx = v < 0 ? -v : v; else { swprintf(err, en, L"Jitter PX must be a whole number."); ok = 0; } }
    if (ok && g_cfg.minDelay > g_cfg.maxDelay) { double t = g_cfg.minDelay; g_cfg.minDelay = g_cfg.maxDelay; g_cfg.maxDelay = t; edits_from_cfg(); }
    return ok;
}

static void save_cfg(int explicitSave) {
    wchar_t err[160]; RECT r;
    (void)explicitSave;
    cfg_from_edits(err, 160);                 /* a half-typed invalid value is simply not applied */
    if (g_hwnd && !IsIconic(g_hwnd) && GetWindowRect(g_hwnd, &r)) { g_cfg.hasPos = 1; g_cfg.winX = r.left; g_cfg.winY = r.top; }
    if (!cfg_save(&g_cfg)) set_status(L"SAVE FAILED", 1);
}

/* A number box lost focus: keep a valid value, put the old one back if it was not a number. */
static void commit_edit(int i) {
    wchar_t err[160];
    if (i == E_PROF) {
        wchar_t n[40], *a, *b; int j, dup = 0;
        GetWindowTextW(g_ed[E_PROF], n, 40);
        a = n; while (*a == L' ') a++;
        b = a + wcslen(a); while (b > a && b[-1] == L' ') *--b = 0;
        for (j = 0; j < g_cfg.nprof; j++) if (j != g_cfg.cur && !_wcsicmp(g_cfg.prof[j].name, a)) dup = 1;
        if (!*a || dup) { if (dup) set_status(L"NAME ALREADY USED", 1); edits_from_cfg(); return; }
        if (wcscmp(g_cfg.prof[g_cfg.cur].name, a)) {
            wcsncpy(g_cfg.prof[g_cfg.cur].name, a, 31); g_cfg.prof[g_cfg.cur].name[31] = 0;
            log_write(L"setup renamed: %ls", a); save_cfg(0);
        }
        edits_from_cfg();
    } else if (i <= E_JIT) {
        if (!cfg_from_edits(err, 160)) edits_from_cfg();
        save_cfg(0);
    }
}

static void node_edit_changed(int idx) {
    wchar_t b[64]; double d; int v; Node *n;
    if (g_inSet || g_sel < 0 || g_sel >= g_cfg.nodeCount) return;
    n = &g_cfg.nodes[g_sel]; GetWindowTextW(g_ed[idx], b, 64);
    if (idx == E_WAIT) { if (parse_double(b, &d) && d >= 0 && d <= 3600) n->delay = d; else return; }
    else if (parse_int(b, &v) && v > -100000 && v < 100000) { if (idx == E_X) n->x = v; else n->y = v; }
    else return;
    save_cfg(0); InvalidateRect(g_hwnd, NULL, FALSE);
}

static void profile_switch(int i) {
    wchar_t err[160];
    if (g_running) { set_status(L"STOP FIRST", 1); return; }
    cfg_from_edits(err, 160);
    if (i == g_cfg.cur) return;
    cfg_select(&g_cfg, i); g_sel = -1; g_nodeScroll = 0; edits_from_cfg(); save_cfg(0);
    log_write(L"setup: %ls", g_cfg.prof[g_cfg.cur].name);
}
static void profile_new(void) {
    wchar_t err[160]; int n;
    if (g_running) { set_status(L"STOP FIRST", 1); return; }
    cfg_from_edits(err, 160);
    n = cfg_new_profile(&g_cfg);
    if (n < 0) { set_status(L"MAX 16 SETUPS", 1); return; }
    g_sel = -1; g_nodeScroll = 0; edits_from_cfg(); save_cfg(0);
    log_write(L"setup created: %ls", g_cfg.prof[g_cfg.cur].name);
    SetFocus(g_ed[E_PROF]); SendMessageW(g_ed[E_PROF], EM_SETSEL, 0, -1);
}
static void profile_delete(void) {
    wchar_t t[120];
    if (g_running) { set_status(L"STOP FIRST", 1); return; }
    if (g_cfg.nprof <= 1) { set_status(L"LAST SETUP STAYS", 1); return; }
    swprintf(t, 120, L"Delete the setup \"%ls\" and its nodes?", g_cfg.prof[g_cfg.cur].name);
    if (MessageBoxW(g_hwnd, t, L"DELETE SETUP", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    log_write(L"setup deleted: %ls", g_cfg.prof[g_cfg.cur].name);
    cfg_delete_profile(&g_cfg); g_sel = -1; g_nodeScroll = 0; edits_from_cfg(); save_cfg(0);
}

/* --------------------------------------------------- start with windows */
static void startup_path(wchar_t *out, size_t n) {
    wchar_t ap[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, 0, ap) != S_OK) ap[0] = 0;
    swprintf(out, n, L"%ls\\%ls.bat", ap, APP_NAME);
}
static void apply_startup(void) {
    wchar_t p[MAX_PATH + 80];
    startup_path(p, MAX_PATH + 80);
    if (g_cfg.startWithWindows) {
        wchar_t exe[MAX_PATH]; char buf[MAX_PATH * 4 + 64]; char exe8[MAX_PATH * 3]; FILE *f;
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        WideCharToMultiByte(CP_UTF8, 0, exe, -1, exe8, sizeof exe8, NULL, NULL);
        sprintf(buf, "@echo off\r\nchcp 65001 >nul\r\nstart \"\" \"%s\"\r\n", exe8);
        f = _wfopen(p, L"wb");
        if (!f) { msgbox(L"STARTUP ERROR", L"Could not write the startup script.", MB_ICONERROR); g_cfg.startWithWindows = 0; return; }
        fwrite(buf, 1, strlen(buf), f); fclose(f);
    } else DeleteFileW(p);
}

/* ---------------------------------------------------------------- hotkeys */
static void register_hotkeys(void) {
    int i, bad = 0;
    for (i = 0; i < NUM_HK; i++) UnregisterHotKey(g_hwnd, HK_STOP + i);
    for (i = 0; i < NUM_HK; i++)
        if (!RegisterHotKey(g_hwnd, HK_STOP + i, g_cfg.hk[i].mods, (UINT)g_cfg.hk[i].key)) { bad++; log_write(L"hotkey %d is used by another program", i); }
    if (bad) set_status(L"HOTKEY IN USE", 1);
}

/* -------------------------------------------------------------- run/stop */
static void layout_edits(void);
static void generate_report(void);
static void open_viewer(void);
static void tray_toggle(void);

static void stop_clicking_why(const wchar_t *why) {
    int was = (int)g_running;
    InterlockedExchange(&g_running, 0); InterlockedExchange(&g_paused, 0);
    SetEvent(g_stopEv);
    set_status(L"SYSTEM READY", 0);
    if (was) log_write(L"STOP (%ls)", why);
    if (g_trayActive) tray_toggle(); else if (g_hwnd) ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static void stop_clicking(void) { stop_clicking_why(L"stopped by user"); }

static void toggle_pause(void) {
    POINT p;
    if (!g_running) return;
    if (g_paused) {
        if (GetCursorPos(&p)) { g_lastX = p.x; g_lastY = p.y; }   /* moving the mouse while paused must not trigger the corner stop */
        InterlockedExchange(&g_paused, 0); set_status(L"SYSTEM RUNNING", 0); log_write(L"RESUME");
    } else { InterlockedExchange(&g_paused, 1); set_status(L"PAUSED", 0); log_write(L"PAUSE"); }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static BOOL pick_folder(wchar_t *out) {
    BROWSEINFOW bi; PIDLIST_ABSOLUTE pidl;
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = g_hwnd; bi.lpszTitle = L"SELECT MASTER FOLDER FOR TRACES";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return FALSE;
    { BOOL ok = SHGetPathFromIDListW(pidl, out); CoTaskMemFree(pidl); return ok; }
}

static void start_clicking(void) {
    wchar_t err[160]; Job *j; POINT cp;
    if (g_cfg.nodeCount == 0) { msgbox(L"NO NODES", L"Record at least one target node first.", MB_ICONWARNING); return; }
    if (!cfg_from_edits(err, 160)) { msgbox(L"INPUT ERROR", err, MB_ICONERROR); return; }
    if (g_thread) {                                   /* previous run still winding down */
        if (WaitForSingleObject(g_thread, 3000) == WAIT_TIMEOUT) return;
        CloseHandle(g_thread); g_thread = NULL;
    }
    EnterCriticalSection(&g_stepsCs); g_nsteps = 0; LeaveCriticalSection(&g_stepsCs);
    g_sessionDir[0] = 0;
    if (g_cfg.screenshots) {
        wchar_t stamp[32];
        if (!g_cfg.sessionDir[0]) {
            if (!pick_folder(g_cfg.sessionDir)) { g_cfg.sessionDir[0] = 0; return; }
            save_cfg(0);
        }
        ts_now(stamp, 32, L"%Y-%m-%d_%H-%M-%S");
        swprintf(g_sessionDir, MAX_PATH, L"%ls\\Session_%ls", g_cfg.sessionDir, stamp);
        SHCreateDirectoryExW(NULL, g_sessionDir, NULL);
        if (!PathIsDirectoryW(g_sessionDir)) { msgbox(L"ERROR", L"Could not create the session folder.", MB_ICONERROR); return; }
        wcscpy(g_lastSession, g_sessionDir);
    }
    j = (Job *)calloc(1, sizeof *j);
    memcpy(j->nodes, g_cfg.nodes, sizeof(Node) * (size_t)g_cfg.nodeCount);
    j->count = g_cfg.nodeCount; j->minD = g_cfg.minDelay; j->maxD = g_cfg.maxDelay; j->rounds = g_cfg.rounds;
    j->jitter = g_cfg.jitterEnabled; j->jitterPx = g_cfg.jitterPx; j->random = g_cfg.randomOrder; j->shots = g_cfg.screenshots;
    j->area = g_cfg.shotArea;
    wcscpy(j->dir, g_sessionDir);
    j->gen = InterlockedIncrement(&g_gen);
    ResetEvent(g_stopEv);
    InterlockedExchange(&g_failsafe, 0); InterlockedExchange(&g_paused, 0);
    InterlockedExchange(&g_cornerOn, g_cfg.cornerStop);
    if (GetCursorPos(&cp)) { g_lastX = cp.x; g_lastY = cp.y; }
    InterlockedExchange(&g_running, 1);
    set_status(L"SYSTEM RUNNING", 0);
    log_write(L"START setup=%ls nodes=%d rounds=%d delay=%g-%g jitter=%d random=%d shots=%d area=%d",
              g_cfg.prof[g_cfg.cur].name, j->count, j->rounds, j->minD, j->maxD, j->jitter ? j->jitterPx : 0, j->random, j->shots, j->area);
    g_thread = CreateThread(NULL, 0, click_thread, j, 0, NULL);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void toggle_clicking(void) { if (g_running) stop_clicking(); else start_clicking(); }

/* --------------------------------------------------------- HTML report */
static void generate_report(void) {
    wchar_t path[MAX_PATH + 40], now[40]; FILE *f; int i; const Theme t = TH;
    if (!g_lastSession[0]) return;
    swprintf(path, MAX_PATH + 40, L"%ls\\Step_Report.html", g_lastSession);
    f = _wfopen(path, L"wb");
    if (!f) return;
    ts_now(now, 40, L"%Y/%m/%d %H:%M:%S");
#define HEX(c) GetRValue(c), GetGValue(c), GetBValue(c)
    fprintf(f, "\xEF\xBB\xBF<!DOCTYPE html><html><head><meta charset='utf-8'><title>Pro Cliccare - Step Report</title><style>"
        "body{background:#%02x%02x%02x;color:#%02x%02x%02x;font-family:'Segoe UI',sans-serif;padding:20px}"
        ".step{background:#%02x%02x%02x;border:1px solid #%02x%02x%02x;border-radius:12px;padding:15px;margin-bottom:20px;box-shadow:0 4px 15px rgba(0,0,0,.3)}"
        ".meta{color:#%02x%02x%02x;font-family:'Consolas',monospace;font-size:14px;margin-bottom:10px;font-weight:bold}"
        "img{max-width:100%%;border-radius:8px;border:1px solid #%02x%02x%02x}"
        "h1{color:#%02x%02x%02x;border-bottom:2px solid #%02x%02x%02x;padding-bottom:10px}"
        ".error{color:#%02x%02x%02x;font-weight:bold}</style></head><body><h1>STEP RECORDING REPORT</h1>",
        HEX(t.bgDeep), HEX(t.text), HEX(t.bgGlass), HEX(t.border), HEX(t.cyan), HEX(t.border), HEX(t.cyan), HEX(t.cyan), HEX(t.danger));
    { char n8[80]; WideCharToMultiByte(CP_UTF8, 0, now, -1, n8, 80, NULL, NULL); fprintf(f, "<p>Session: %s</p>\n", n8); }
    EnterCriticalSection(&g_stepsCs);
    for (i = 0; i < g_nsteps; i++) {
        char rel[200], tm[40]; wchar_t full[MAX_PATH + 80];
        WideCharToMultiByte(CP_UTF8, 0, g_steps[i].rel, -1, rel, 200, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, g_steps[i].time, -1, tm, 40, NULL, NULL);
        swprintf(full, MAX_PATH + 80, L"%ls\\%ls", g_lastSession, g_steps[i].rel);
        fprintf(f, "<div class=\"step\"><div class=\"meta\">STEP #%d | TIME: %s</div>", g_steps[i].index, tm);
        if (PathFileExistsW(full)) fprintf(f, "<img src=\"%s\"></div>\n", rel);
        else fprintf(f, "<p class=\"error\">IMAGE DELETED: %s</p></div>\n", rel);
    }
    LeaveCriticalSection(&g_stepsCs);
    fprintf(f, "</body></html>");
    fclose(f);
}

/* ------------------------------------------------------ click feedback ring */
static LRESULT CALLBACK ring_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: SetTimer(h, 1, 40, NULL); SetWindowLongPtrW(h, GWLP_USERDATA, 178); return 0;
    case WM_TIMER: {
        LONG a = (LONG)GetWindowLongPtrW(h, GWLP_USERDATA) - 25;
        if (a <= 0) { DestroyWindow(h); return 0; }
        SetWindowLongPtrW(h, GWLP_USERDATA, a);
        SetLayeredWindowAttributes(h, 0, (BYTE)a, LWA_COLORKEY | LWA_ALPHA);
        return 0; }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; HPEN pn; HGDIOBJ op, ob;
        GetClientRect(h, &rc); FillRect(dc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
        pn = CreatePen(PS_SOLID, 3, TH.cyan);
        op = SelectObject(dc, pn); ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, 5, 5, 35, 35);
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn);
        EndPaint(h, &ps); return 0; }
    case WM_NCHITTEST: return HTTRANSPARENT;
    }
    return DefWindowProcW(h, m, w, l);
}
static void show_ring(int x, int y) {
    HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"PCRing", L"",
                             WS_POPUP, x - 20, y - 20, 40, 40, NULL, NULL, g_inst, NULL);
    if (!h) return;
    SetLayeredWindowAttributes(h, 0, 178, LWA_COLORKEY | LWA_ALPHA);
    ShowWindow(h, SW_SHOWNOACTIVATE);
}

/* ------------------------------------------------------------- recording */
static Node g_oldNodes[MAX_NODES]; static int g_oldCount, g_recTotal;
static HWND g_recLabel; static int g_recBase;

static LRESULT CALLBACK label_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; wchar_t t[80];
        GetClientRect(h, &rc);
        fillr(dc, rc, RGB(2, 5, 10)); framer(dc, rc, TH.cyan, 2);
        if (g_pick >= 0) swprintf(t, 80, L"CLICK THE NEW SPOT FOR NODE %d", g_pick + 1); else swprintf(t, 80, L"RECORDING NODES: %d/%d", g_cfg.nodeCount + 1, g_recTotal);
        { RECT a = rc; a.bottom = rc.bottom * 2 / 3; text_in(dc, t, a, g_pick >= 0 ? fCon10 : fCon20, TH.cyan, DT_CENTER | DT_VCENTER); }
        { RECT b = rc; b.top = rc.bottom * 2 / 3; text_in(dc, L"click each target  \x2022  ESC to cancel", b, fSeg8, TH.muted, DT_CENTER | DT_VCENTER); }
        EndPaint(h, &ps); return 0;
    }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    return DefWindowProcW(h, m, w, l);
}

static void rec_finish(int cancel) {
    if (!cancel && g_recBase > 0 && g_pick < 0) g_nodeScroll = 99999;   /* show the nodes just added */
    g_recBase = 0;
    if (cancel) { memcpy(g_cfg.nodes, g_oldNodes, sizeof(Node) * (size_t)g_oldCount); g_cfg.nodeCount = g_oldCount; }
    if (g_overlay) { KillTimer(g_overlay, 1); DestroyWindow(g_overlay); g_overlay = NULL; }
    if (g_recLabel) { DestroyWindow(g_recLabel); g_recLabel = NULL; }
    ShowWindow(g_hwnd, SW_SHOW);
    if (g_pick < 0) g_sel = -1;
    g_pick = -1;
    g_panel = PANEL_NODES; layout_edits(); sync_node_edits();
    if (!cancel) save_cfg(0);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static LRESULT CALLBACK overlay_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, IDC_CROSS)); return TRUE;
    case WM_LBUTTONDOWN: {
        POINT p; GetCursorPos(&p);
        if (g_pick >= 0 && g_pick < g_cfg.nodeCount) {
            g_cfg.nodes[g_pick].x = p.x; g_cfg.nodes[g_pick].y = p.y;
            show_ring(p.x, p.y); rec_finish(0); return 0;
        }
        if (g_cfg.nodeCount < MAX_NODES) {
            Node *n = &g_cfg.nodes[g_cfg.nodeCount++];
            n->x = p.x; n->y = p.y; n->right = 0; n->clicks = 0;
        }
        show_ring(p.x, p.y);
        if (g_cfg.nodeCount >= g_recTotal) rec_finish(0); else { InvalidateRect(h, NULL, TRUE); if (g_recLabel) InvalidateRect(g_recLabel, NULL, FALSE); }
        return 0; }
    case WM_KEYDOWN: if (w == VK_ESCAPE) { rec_finish(1); return 0; } break;
    case WM_TIMER: if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) rec_finish(1); return 0;
    case WM_ERASEBKGND: { RECT rc; GetClientRect(h, &rc); FillRect((HDC)w, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
    case WM_PAINT: {
        PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}

/* mode 0: record a new list, 1: add to the list, 2: pick a new position for node `pick` */
static void start_recording(int mode, int pick) {
    wchar_t b[32]; int total = 5, vx, vy, vw, vh;
    get_edit(edCount, b, 32);
    if (!parse_int(b, &total) || total < 1) total = 5;
    if (total > MAX_NODES) total = MAX_NODES;
    if (mode == 1 && g_cfg.nodeCount >= MAX_NODES) { set_status(L"MAX NODES", 1); return; }
    memcpy(g_oldNodes, g_cfg.nodes, sizeof(Node) * (size_t)g_cfg.nodeCount); g_oldCount = g_cfg.nodeCount;
    g_pick = mode == 2 ? pick : -1;
    if (mode == 0) { g_cfg.nodeCount = 0; g_recTotal = total; }
    else if (mode == 1) { g_recBase = g_cfg.nodeCount; g_recTotal = g_cfg.nodeCount + total; if (g_recTotal > MAX_NODES) g_recTotal = MAX_NODES; }
    else g_recTotal = 1;
    ShowWindow(g_hwnd, SW_HIDE);
    vx = GetSystemMetrics(SM_XVIRTUALSCREEN); vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    vw = GetSystemMetrics(SM_CXVIRTUALSCREEN); vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    g_overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"PCOverlay", L"", WS_POPUP, vx, vy, vw, vh, NULL, NULL, g_inst, NULL);
    SetLayeredWindowAttributes(g_overlay, 0, 77, LWA_ALPHA);
    ShowWindow(g_overlay, SW_SHOW);
    SetForegroundWindow(g_overlay); SetFocus(g_overlay);
    SetTimer(g_overlay, 1, 40, NULL);                       /* ESC works even if focus is elsewhere */
    {
        int lw = SC(420), lh = SC(70);
        g_recLabel = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"PCLabel", L"", WS_POPUP,
                                     (GetSystemMetrics(SM_CXSCREEN) - lw) / 2, (GetSystemMetrics(SM_CYSCREEN) - lh) / 2, lw, lh, NULL, NULL, g_inst, NULL);
        ShowWindow(g_recLabel, SW_SHOWNOACTIVATE);
    }
}

/* ------------------------------------------------------------------- tray */
static void tray_toggle(void) {
    NOTIFYICONDATAW nid;
    memset(&nid, 0, sizeof nid);
    nid.cbSize = sizeof nid; nid.hWnd = g_hwnd; nid.uID = 1;
    if (IsWindowVisible(g_hwnd) && !g_trayActive) {
        ShowWindow(g_hwnd, SW_HIDE);
        nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP; nid.uCallbackMessage = WM_TRAY;
        nid.hIcon = (HICON)LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
        wcscpy(nid.szTip, L"Pro Cliccare");
        Shell_NotifyIconW(NIM_ADD, &nid);
        g_trayActive = 1;
    } else {
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_trayActive = 0;
        ShowWindow(g_hwnd, SW_SHOW);
    }
}

static void quit_app(void) {
    if (g_trayActive) { NOTIFYICONDATAW nid; memset(&nid, 0, sizeof nid); nid.cbSize = sizeof nid; nid.hWnd = g_hwnd; nid.uID = 1; Shell_NotifyIconW(NIM_DELETE, &nid); g_trayActive = 0; }
    SetEvent(g_stopEv);
    save_cfg(0);
    log_write(L"EXIT");
    DestroyWindow(g_hwnd);
}

/* ----------------------------------------------------------------- drawing */
static void draw_button(HDC dc, int id, RECT r, const wchar_t *label, COLORREF color, HFONT font) {
    int hot = (g_hover == id), act = (g_press == id && hot);
    COLORREF fill = act ? color : TH.bgGlass, tc = act ? TH.bgDeep : color;
    if (hot && !act) fill = RGB((GetRValue(TH.bgDeep) * 3 + GetRValue(color) * 2) / 5, (GetGValue(TH.bgDeep) * 3 + GetGValue(color) * 2) / 5, (GetBValue(TH.bgDeep) * 3 + GetBValue(color) * 2) / 5);
    rrect(dc, r, 5, fill, color, 2);
    if (hot && !act) { RECT g = r; InflateRect(&g, SC(1), SC(1)); rrect(dc, g, 6, (COLORREF)-1, color, 1); InflateRect(&g, SC(1), SC(1)); rrect(dc, g, 7, (COLORREF)-1, color, 1); }
    if (act) OffsetRect(&r, SC(1), SC(1));
    text_in(dc, label, r, font, tc, DT_CENTER | DT_VCENTER);
    reg(id, r);
}

/* a small gear drawn with lines, so it looks the same on every PC (no font needed) */
static void draw_cog(HDC dc, int cx, int cy, int R, COLORREF c) {
    HPEN tooth = CreatePen(PS_SOLID | PS_ENDCAP_FLAT, SC(3), c), ring = CreatePen(PS_SOLID, SC(2), c);
    HGDIOBJ op = SelectObject(dc, tooth), ob = SelectObject(dc, GetStockObject(NULL_BRUSH)); int i;
    for (i = 0; i < 8; i++) {
        double a = i * 3.14159265 / 4;
        MoveToEx(dc, cx + (int)(cos(a) * R * 0.65), cy + (int)(sin(a) * R * 0.65), NULL);
        LineTo(dc, cx + (int)(cos(a) * R * 1.1), cy + (int)(sin(a) * R * 1.1));
    }
    SelectObject(dc, ring);
    Ellipse(dc, cx - (int)(R * 0.72), cy - (int)(R * 0.72), cx + (int)(R * 0.72) + 1, cy + (int)(R * 0.72) + 1);
    Ellipse(dc, cx - (int)(R * 0.28), cy - (int)(R * 0.28), cx + (int)(R * 0.28) + 1, cy + (int)(R * 0.28) + 1);
    SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(tooth); DeleteObject(ring);
}

static void draw_toggle(HDC dc, int id, int x, int y, int on) {
    COLORREF c = on ? TH.cyan : TH.muted;
    RECT r = SR(x + 2, y + 2, 30, 14), k = SR(x + (on ? 18 : 4), y + 4, 12, 10), hitr = SR(x, y, 36, 18);
    rrect(dc, r, 7, TH.bgDeep, c, 1);
    rrect(dc, k, 5, c, c, 1);
    reg(id, hitr);
}

static void draw_label(HDC dc, const wchar_t *s, int x, int y, int w) {
    RECT r = SR(x, y, w, 16);
    text_in(dc, s, r, fSeg8, TH.muted, DT_LEFT | DT_VCENTER);
}

static void edit_frame_all(HDC dc) {
    int i;
    for (i = 0; i < E_N; i++) if (IsWindowVisible(g_ed[i])) {
        int on = IsWindowEnabled(g_ed[i]);
        fillr(dc, g_box[i], TH.bgDeep);
        framer(dc, g_box[i], !on ? TH.border : GetFocus() == g_ed[i] ? TH.cyan : TH.border, 1);
    }
}

static int slider_x0(void) { return SC(122); }
static int slider_w(void) { return SC(104); }

static void paint_main(HDC dc, int cw, int ch) {
    RECT cr = { 0, 0, cw, ch }, r; int i;
    static const int RY[8] = { 138, 164, 190, 216, 242, 268, 294, 320 };
    static const wchar_t *AREAS[3] = { L"SCREEN", L"MONITOR", L"WINDOW" };
    g_nitems = 0;
    fillr(dc, cr, TH.bgDeep);
    framer(dc, cr, TH.cyan, 1);

    /* title bar */
    r = SR(10, 2, 150, 26);
    text_in(dc, APP_NAME, r, fCon8, TH.cyan, DT_LEFT | DT_VCENTER);
    {
        struct { int id; int x; const wchar_t *t; COLORREF c; } tb[4];
        tb[0].id = ID_CLOSE; tb[0].x = 230; tb[0].t = L"\x2715"; tb[0].c = TH.danger;
        tb[1].id = ID_MIN; tb[1].x = 204; tb[1].t = L"\x2014"; tb[1].c = TH.cyan;
        tb[2].id = ID_HELP; tb[2].x = 178; tb[2].t = L"?"; tb[2].c = TH.muted;
        tb[3].id = ID_COLLAPSE; tb[3].x = 152; tb[3].t = g_compact ? L"\x25B2" : L"\x25BC"; tb[3].c = TH.cyan;
        for (i = 0; i < 4; i++) {
            RECT b = SR(tb[i].x, 3, 24, 24); int hot = g_hover == tb[i].id;
            if (hot) fillr(dc, b, tb[i].c);
            text_in(dc, tb[i].t, b, fSym10, hot ? TH.bgDeep : tb[i].c, DT_CENTER | DT_VCENTER);
            reg(tb[i].id, b);
        }
    }

    /* header */
    r = SR(15, 34, 130, 12); text_in(dc, L"IDENTITY STATUS", r, fSeg7, TH.muted, DT_LEFT | DT_VCENTER);
    r = SR(15, 46, g_running ? 105 : 150, 20);
    {   /* long status text scrolls like a ticker instead of being cut off */
        SIZE sz; HGDIOBJ o = SelectObject(dc, fCon10); int gap = SC(30), w = r.right - r.left;
        GetTextExtentPoint32W(dc, g_status, (int)wcslen(g_status), &sz); SelectObject(dc, o);
        if (sz.cx <= w) { g_mqOn = 0; text_in(dc, g_status, r, fCon10, TH.cyan, DT_LEFT | DT_VCENTER); }
        else {
            int sv = SaveDC(dc), off = g_mq < 0 ? 0 : g_mq % (sz.cx + gap); RECT a = r, b = r;
            g_mqOn = 1;
            IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
            a.left = r.left - off; a.right = a.left + sz.cx + SC(4);
            b.left = a.left + sz.cx + gap; b.right = b.left + sz.cx + SC(4);
            text_in(dc, g_status, a, fCon10, TH.cyan, DT_LEFT | DT_VCENTER | DT_NOCLIP);
            text_in(dc, g_status, b, fCon10, TH.cyan, DT_LEFT | DT_VCENTER | DT_NOCLIP);
            RestoreDC(dc, sv);
        }
    }
    if (g_running) { r = SR(122, 36, 50, 30); draw_button(dc, ID_PAUSE, r, g_paused ? L"RESUME" : L"PAUSE", TH.orange, fSeg7); }
    r = SR(175, 36, 70, 30);
    draw_button(dc, ID_START, r, g_running ? L"STOP" : L"START", g_running ? TH.danger : TH.cyan, fSeg8);

    if (g_compact) return;

    /* glass panel */
    r = SR(10, 76, 240, WIN_H - 86);
    fillr(dc, r, TH.bgGlass); framer(dc, r, TH.border, 1);
    r = SR(20, 80, 100, 22); text_in(dc, L"ENGINE", r, fSeg8, g_panel == PANEL_ENGINE ? TH.cyan : TH.muted, DT_CENTER | DT_VCENTER); reg(ID_TAB_ENGINE, r);
    r = SR(140, 80, 100, 22); text_in(dc, L"NODES", r, fSeg8, g_panel == PANEL_NODES ? TH.cyan : TH.muted, DT_CENTER | DT_VCENTER); reg(ID_TAB_NODES, r);
    r = SR(20, 384, 110, 28); { COLORREF gc = g_panel == PANEL_SYS ? TH.cyan : TH.orange; RECT gr = r;
      draw_button(dc, ID_GEAR, r, L"     SETTINGS", gc, fSeg8);
      draw_cog(dc, gr.left + SC(20), (gr.top + gr.bottom) / 2, SC(8), gc); }
    r = SR(138, 384, 100, 28); draw_button(dc, ID_LOG, r, L"TRACES", TH.cyan, fSeg8);

    edit_frame_all(dc);

    if (g_panel != PANEL_SYS) {                       /* saved setups */
        r = SR(20, 106, 22, 24); draw_button(dc, ID_PREV, r, L"\x25C0", TH.cyan, fSym8);
        r = SR(154, 106, 22, 24); draw_button(dc, ID_NEXT, r, L"\x25B6", TH.cyan, fSym8);
        r = SR(180, 106, 24, 24); draw_button(dc, ID_PNEW, r, L"+", TH.orange, fSeg9);
        r = SR(208, 106, 24, 24);
        if (g_cfg.nprof > 1) draw_button(dc, ID_PDEL, r, L"\x2715", TH.danger, fSym8);
        else { rrect(dc, r, 5, TH.bgGlass, TH.muted, 1); text_in(dc, L"\x2715", r, fSym8, TH.muted, DT_CENTER | DT_VCENTER); }
    }

    if (g_panel == PANEL_ENGINE) {
        draw_label(dc, L"MIN DELAY", 20, RY[0] + 3, 90);
        draw_label(dc, L"MAX DELAY", 20, RY[1] + 3, 90);
        draw_label(dc, L"ROUNDS", 20, RY[2] + 3, 90);
        draw_label(dc, L"JITTER PX", 20, RY[3] + 3, 90);
        draw_toggle(dc, ID_T_JITTER, 199, RY[3] + 2, g_cfg.jitterEnabled);
        draw_label(dc, L"RANDOM ORDER", 20, RY[4] + 3, 120);   draw_toggle(dc, ID_T_RANDOM, 199, RY[4] + 2, g_cfg.randomOrder);
        draw_label(dc, L"AUTO SCREENSHOTS", 20, RY[5] + 3, 130); draw_toggle(dc, ID_T_SHOTS, 199, RY[5] + 2, g_cfg.screenshots);
        draw_label(dc, L"STEALTH CAPTURE", 20, RY[6] + 3, 130);  draw_toggle(dc, ID_T_STEALTH, 199, RY[6] + 2, g_cfg.stealth);
        draw_label(dc, L"SHOT AREA", 20, RY[7] + 3, 90);
        r = SR(140, RY[7], 98, 22); draw_button(dc, ID_SHOTAREA, r, AREAS[g_cfg.shotArea], g_cfg.screenshots ? TH.orange : TH.muted, fSeg7);
        draw_label(dc, L"SAVE TO", 20, 348 + 3, 90);
        r = SR(110, 348, 128, 22); draw_button(dc, ID_FOLDER, r, g_cfg.sessionDir[0] ? L"CHANGE FOLDER" : L"CHOOSE FOLDER", g_cfg.screenshots ? TH.orange : TH.muted, fSeg7);
    } else if (g_panel == PANEL_NODES) {
        RECT list = SR(20, LIST_Y, 220, LIST_ROW * LIST_ROWS + 2);
        int rows = LIST_ROWS, vis;
        r = SR(54, 136, 66, 28);  draw_button(dc, ID_RECORD, r, L"RECORD", TH.orange, fSeg8);
        r = SR(124, 136, 44, 28); draw_button(dc, ID_ADD, r, L"ADD", TH.cyan, fSeg8);
        r = SR(172, 136, 66, 28); draw_button(dc, ID_CLEAR, r, L"CLEAR", TH.danger, fSeg8);
        fillr(dc, list, TH.bgDeep); framer(dc, list, TH.border, 1);
        if (g_nodeScroll > g_cfg.nodeCount - rows) g_nodeScroll = g_cfg.nodeCount - rows;
        if (g_nodeScroll < 0) g_nodeScroll = 0;
        vis = g_cfg.nodeCount - g_nodeScroll; if (vis > rows) vis = rows;
        for (i = 0; i < vis; i++) {
            int idx = g_nodeScroll + i, ry = LIST_Y + 1 + LIST_ROW * i; wchar_t t[48]; Node *n = &g_cfg.nodes[idx];
            int sbw = g_cfg.nodeCount > rows ? 0 : 10;
            if (idx == g_sel) { RECT sr = SR(22, ry, 204 + sbw, LIST_ROW); fillr(dc, sr, TH.bgGlass); framer(dc, sr, TH.cyan, 1); }
            swprintf(t, 48, L"%d  %d,%d%ls", idx + 1, n->x, n->y, n->delay > 0 ? L"+" : L"");
            r = SR(26, ry, 68, LIST_ROW); text_in(dc, t, r, fCon7, TH.text, DT_LEFT | DT_VCENTER);
            r = SR(22, ry, 72, LIST_ROW); reg(ID_NSEL + idx, r);
            r = SR(96, ry + 2, 40, 16); draw_button(dc, ID_NBTN + idx, r, n->right ? L"RIGHT" : L"LEFT", TH.cyan, fSeg7);
            { wchar_t c[4]; swprintf(c, 4, L"%d", n->clicks);
              r = SR(140, ry + 2, 22, 16); draw_button(dc, ID_NCLK + idx, r, c, TH.orange, fSeg7); }
            r = SR(166, ry + 2, 16, 16); draw_button(dc, ID_NUP + idx, r, L"\x25B2", TH.cyan, fSym8);
            r = SR(184, ry + 2, 16, 16); draw_button(dc, ID_NDN + idx, r, L"\x25BC", TH.cyan, fSym8);
            r = SR(204, ry + 2, 20, 16); draw_button(dc, ID_NDEL + idx, r, L"\x2715", TH.danger, fSym8);
        }
        if (g_cfg.nodeCount > rows) {                       /* scrollbar: drag it, or use the wheel */
            int th = SC(LIST_ROW * LIST_ROWS - 2), bh = th * rows / g_cfg.nodeCount, by;
            RECT tr, sb;
            if (bh < SC(20)) bh = SC(20);
            by = list.top + SC(2) + (th - bh) * g_nodeScroll / (g_cfg.nodeCount - rows);
            tr = SR(229, LIST_Y + 2, 8, LIST_ROW * LIST_ROWS - 2); fillr(dc, tr, TH.bgGlass); framer(dc, tr, TH.border, 1);
            sb.left = tr.left + SC(1); sb.right = tr.right - SC(1); sb.top = by; sb.bottom = by + bh;
            fillr(dc, sb, g_listDrag || g_hover == ID_NSCROLL ? TH.orange : TH.cyan);
            r = SR(226, LIST_Y, 14, LIST_ROW * LIST_ROWS + 2); reg(ID_NSCROLL, r);
        }
        if (g_sel >= 0 && g_sel < g_cfg.nodeCount) {
            wchar_t t[40]; swprintf(t, 40, L"NODE %d", g_sel + 1);
            r = SR(20, 319, 100, 22); text_in(dc, t, r, fSeg8, TH.cyan, DT_LEFT | DT_VCENTER);
            r = SR(150, 318, 88, 22); draw_button(dc, ID_PICK, r, L"PICK SPOT", TH.orange, fSeg7);
            draw_label(dc, L"X", 20, 351, 10); draw_label(dc, L"Y", 90, 351, 10); draw_label(dc, L"WAIT", 158, 351, 30);
        } else {
            r = SR(20, 330, 220, 30); text_in(dc, L"click a node to edit it", r, fSeg8, TH.muted, DT_CENTER | DT_VCENTER);
        }
    } else {
        static const int ORD[4] = { 0, 3, 1, 2 };
        static const wchar_t *names[4] = { L"STOP", L"TRAY", L"EXIT", L"PAUSE" };
        draw_label(dc, L"START WIN", 20, 113, 120);     draw_toggle(dc, ID_T_STARTWIN, 199, 112, g_cfg.startWithWindows);
        draw_label(dc, L"ALWAYS TOP", 20, 139, 120);    draw_toggle(dc, ID_T_TOP, 199, 138, g_cfg.alwaysOnTop);
        draw_label(dc, L"LIGHT THEME", 20, 165, 120);   draw_toggle(dc, ID_T_THEME, 199, 164, g_cfg.light);
        draw_label(dc, L"CORNER STOP", 20, 191, 120);   draw_toggle(dc, ID_T_CORNER, 199, 190, g_cfg.cornerStop);
        draw_label(dc, L"PORTABLE DATA", 20, 217, 120); draw_toggle(dc, ID_T_PORTABLE, 199, 216, cfg_is_portable());
        draw_label(dc, L"TRANSPARENCY", 20, 245, 100);
        {
            RECT tr = SR(122, 252, 104, 6), th; int kx = slider_x0() + (g_cfg.transparency - 1) * slider_w() / 9;
            fillr(dc, tr, TH.bgDeep); framer(dc, tr, TH.border, 1);
            th.left = kx - SC(5); th.right = kx + SC(5); th.top = SC(245); th.bottom = SC(265);
            rrect(dc, th, 3, TH.cyan, TH.cyan, 1);
            { RECT hr = SR(118, 241, 112, 26); reg(ID_SLIDER, hr); }
        }
        r = SR(20, 270, 130, 16); text_in(dc, L"SYSTEM HOTKEYS", r, fCon8, TH.cyan, DT_LEFT | DT_VCENTER);
        r = SR(170, 268, 68, 20); draw_button(dc, ID_OPENLOG, r, L"OPEN LOG", TH.orange, fSeg7);
        for (i = 0; i < 4; i++) {
            int idx = ORD[i], y = 294 + 22 * i; wchar_t t[64]; int bound = (g_bind == idx), hot = g_hover == ID_HK0 + idx;
            if (bound) wcscpy(t, L"BINDING..."); else hk_text(&g_cfg.hk[idx], t, 64);
            r = SR(20, y + 2, 50, 16); text_in(dc, names[idx], r, fSeg7, TH.muted, DT_LEFT | DT_VCENTER);
            r = SR(72, y, 166, 20);
            fillr(dc, r, TH.bgDeep); framer(dc, r, hot || bound ? TH.cyan : TH.border, 1);
            text_in(dc, t, r, fCon7, bound ? TH.danger : TH.cyan, DT_CENTER | DT_VCENTER);
            reg(ID_HK0 + idx, r);
        }
    }
}

/* edits live over the panel; place and show/hide them */
static void place_edit(int i, int x, int y, int w) {
    HWND e = g_ed[i]; HDC dc = GetDC(e); TEXTMETRICW tm; HGDIOBJ o = SelectObject(dc, fEdit); int bh = SC(22), eh;
    GetTextMetricsW(dc, &tm); SelectObject(dc, o); ReleaseDC(e, dc);
    eh = tm.tmHeight;
    g_box[i] = SR(x, y, w, 22);
    SetWindowPos(e, NULL, g_box[i].left + SC(4), g_box[i].top + (bh - eh) / 2, g_box[i].right - g_box[i].left - SC(8), eh, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void layout_edits(void) {
    int eng = !g_compact && g_panel == PANEL_ENGINE, nod = !g_compact && g_panel == PANEL_NODES, prof = eng || nod;
    place_edit(E_MIN, 108, 138, 80); place_edit(E_MAX, 108, 164, 80); place_edit(E_ROUNDS, 108, 190, 80); place_edit(E_JIT, 108, 216, 50);
    place_edit(E_COUNT, 20, 138, 30); place_edit(E_PROF, 46, 107, 104);
    place_edit(E_X, 32, 348, 50); place_edit(E_Y, 102, 348, 50); place_edit(E_WAIT, 188, 348, 50);
    ShowWindow(g_ed[E_MIN], eng ? SW_SHOW : SW_HIDE); ShowWindow(g_ed[E_MAX], eng ? SW_SHOW : SW_HIDE);
    ShowWindow(g_ed[E_ROUNDS], eng ? SW_SHOW : SW_HIDE); ShowWindow(g_ed[E_JIT], eng ? SW_SHOW : SW_HIDE);
    ShowWindow(g_ed[E_COUNT], nod ? SW_SHOW : SW_HIDE); ShowWindow(g_ed[E_PROF], prof ? SW_SHOW : SW_HIDE);
    { int dv = nod && g_sel >= 0 && g_sel < g_cfg.nodeCount; ShowWindow(g_ed[E_X], dv ? SW_SHOW : SW_HIDE); ShowWindow(g_ed[E_Y], dv ? SW_SHOW : SW_HIDE); ShowWindow(g_ed[E_WAIT], dv ? SW_SHOW : SW_HIDE); }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void resize_main(void) {
    SetWindowPos(g_hwnd, NULL, 0, 0, SC(WIN_W), SC(g_compact ? COMPACT_H : WIN_H), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    layout_edits();
}

static void set_font_all(void) {
    int i;
    for (i = 0; i < E_N; i++) SendMessageW(g_ed[i], WM_SETFONT, (WPARAM)fEdit, TRUE);
}

static void set_topmost(void) {
    SetWindowPos(g_hwnd, g_cfg.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

static void rebuild_brushes(void) {
    if (g_editBrush) DeleteObject(g_editBrush);
    g_editBrush = CreateSolidBrush(TH.bgDeep);
}

static void guide_open(void);

static void list_scroll_set(int y) {
    int n = g_cfg.nodeCount - LIST_ROWS, th = SC(LIST_ROW * LIST_ROWS - 2);
    if (n <= 0) return;
    g_nodeScroll = (int)((double)(y - SC(LIST_Y) - th / 14) * n / (th - th / 7) + 0.5);
    if (g_nodeScroll < 0) g_nodeScroll = 0;
    if (g_nodeScroll > n) g_nodeScroll = n;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void do_action(int id) {
    int i;
    switch (id) {
    case ID_CLOSE: quit_app(); return;
    case ID_MIN: ShowWindow(g_hwnd, SW_MINIMIZE); return;
    case ID_HELP: guide_open(); return;
    case ID_COLLAPSE: g_compact = !g_compact; resize_main(); return;
    case ID_START: toggle_clicking(); return;
    case ID_PAUSE: toggle_pause(); return;
    case ID_TAB_ENGINE: g_panel = PANEL_ENGINE; layout_edits(); return;
    case ID_TAB_NODES: g_panel = PANEL_NODES; layout_edits(); return;
    case ID_GEAR: g_panel = g_panel == PANEL_SYS ? PANEL_ENGINE : PANEL_SYS; layout_edits(); return;
    case ID_LOG: open_viewer(); return;
    case ID_OPENLOG: {
        wchar_t p[MAX_PATH + 40]; log_path(p, MAX_PATH + 40);
        if (!PathFileExistsW(p)) log_write(L"log opened");
        ShellExecuteW(NULL, L"open", p, NULL, NULL, SW_SHOWNORMAL);
        return; }
    case ID_T_JITTER: g_cfg.jitterEnabled = !g_cfg.jitterEnabled; save_cfg(0); break;
    case ID_T_RANDOM: g_cfg.randomOrder = !g_cfg.randomOrder; save_cfg(0); break;
    case ID_T_SHOTS: g_cfg.screenshots = !g_cfg.screenshots; save_cfg(0); break;
    case ID_FOLDER: {
        wchar_t f[MAX_PATH];
        wcscpy(f, g_cfg.sessionDir);
        if (pick_folder(f)) { wcscpy(g_cfg.sessionDir, f); save_cfg(0); set_status(L"FOLDER SAVED", 1); log_write(L"screenshot folder: %ls", f); }
        break; }
    case ID_SHOTAREA: g_cfg.shotArea = (g_cfg.shotArea + 1) % 3; save_cfg(0); break;
    case ID_T_STEALTH:
        g_cfg.stealth = !g_cfg.stealth; apply_affinity_all(); save_cfg(0);
        set_status(g_cfg.stealth ? L"STEALTH ON" : L"STEALTH OFF", 1); break;
    case ID_T_STARTWIN: g_cfg.startWithWindows = !g_cfg.startWithWindows; apply_startup(); save_cfg(0); break;
    case ID_T_TOP: g_cfg.alwaysOnTop = !g_cfg.alwaysOnTop; set_topmost(); save_cfg(0); break;
    case ID_T_CORNER: g_cfg.cornerStop = !g_cfg.cornerStop; save_cfg(0); break;
    case ID_T_PORTABLE: {
        int on = !cfg_is_portable();
        save_cfg(0);
        if (!cfg_set_portable(&g_cfg, on)) msgbox(L"PORTABLE DATA", L"Could not change the data folder (is the exe in a write-protected place?).", MB_ICONERROR);
        else log_write(on ? L"portable mode ON (data next to the exe)" : L"portable mode OFF (data in %%APPDATA%%)");
        break; }
    case ID_T_THEME: g_cfg.light = !g_cfg.light; rebuild_brushes(); save_cfg(0);
        if (g_guide) InvalidateRect(g_guide, NULL, TRUE);
        if (g_viewer) InvalidateRect(g_viewer, NULL, TRUE);
        break;
    case ID_RECORD: start_recording(0, -1); return;
    case ID_ADD: start_recording(1, -1); return;
    case ID_PICK: if (g_sel >= 0 && g_sel < g_cfg.nodeCount) start_recording(2, g_sel); return;
    case ID_CLEAR: g_cfg.nodeCount = 0; g_nodeScroll = 0; g_sel = -1; sync_node_edits(); save_cfg(0); break;
    case ID_PREV: profile_switch((g_cfg.cur + g_cfg.nprof - 1) % g_cfg.nprof); break;
    case ID_NEXT: profile_switch((g_cfg.cur + 1) % g_cfg.nprof); break;
    case ID_PNEW: profile_new(); break;
    case ID_PDEL: profile_delete(); break;
    case ID_HK0: case ID_HK1: case ID_HK2: case ID_HK3:
        g_bind = id - ID_HK0; SetFocus(g_hwnd); break;
    default:
        if (id >= ID_NDN && id < ID_NDN + MAX_NODES) {
            i = id - ID_NDN;
            if (i + 1 < g_cfg.nodeCount) { Node t = g_cfg.nodes[i]; g_cfg.nodes[i] = g_cfg.nodes[i + 1]; g_cfg.nodes[i + 1] = t; if (g_sel == i) g_sel = i + 1; else if (g_sel == i + 1) g_sel = i; save_cfg(0); }
        } else if (id >= ID_NUP && id < ID_NUP + MAX_NODES) {
            i = id - ID_NUP;
            if (i > 0) { Node t = g_cfg.nodes[i]; g_cfg.nodes[i] = g_cfg.nodes[i - 1]; g_cfg.nodes[i - 1] = t; if (g_sel == i) g_sel = i - 1; else if (g_sel == i - 1) g_sel = i; save_cfg(0); }
        } else if (id >= ID_NSEL && id < ID_NSEL + MAX_NODES) {
            g_sel = id - ID_NSEL; sync_node_edits();
        } else if (id >= ID_NDEL && id < ID_NDEL + MAX_NODES) {
            i = id - ID_NDEL;
            memmove(&g_cfg.nodes[i], &g_cfg.nodes[i + 1], sizeof(Node) * (size_t)(g_cfg.nodeCount - i - 1));
            g_cfg.nodeCount--;
            if (g_sel == i) g_sel = -1; else if (g_sel > i) g_sel--;
            sync_node_edits(); save_cfg(0);
        } else if (id >= ID_NCLK && id < ID_NCLK + MAX_NODES) {
            i = id - ID_NCLK; g_cfg.nodes[i].clicks = (g_cfg.nodes[i].clicks + 1) % 3; save_cfg(0);
        } else if (id >= ID_NBTN && id < ID_NBTN + MAX_NODES) {
            i = id - ID_NBTN; g_cfg.nodes[i].right = !g_cfg.nodes[i].right; save_cfg(0);
        }
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void slider_set(int x) {
    int v = 1 + (int)((double)(x - slider_x0()) * 9.0 / slider_w() + 0.5);
    if (v < 1) v = 1;
    if (v > 10) v = 10;
    if (v != g_cfg.transparency) { g_cfg.transparency = v; apply_alpha(); InvalidateRect(g_hwnd, NULL, FALSE); }
}

static void bind_key(UINT vk) {
    UINT mods = 0; char key;
    if (vk == VK_ESCAPE) { g_bind = -1; InvalidateRect(g_hwnd, NULL, FALSE); return; }
    if (vk >= 'A' && vk <= 'Z') key = (char)vk; else if (vk >= '0' && vk <= '9') key = (char)vk; else return;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= MOD_ALT;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= MOD_SHIFT;
    if ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) mods |= MOD_WIN;
    g_cfg.hk[g_bind].mods = mods; g_cfg.hk[g_bind].key = key;
    g_bind = -1;
    register_hotkeys(); save_cfg(0);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static LRESULT CALLBACK edit_sub(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR ref) {
    (void)id; (void)ref;
    if (m == WM_KEYDOWN && (w == VK_RETURN || w == VK_ESCAPE)) { SetFocus(g_hwnd); return 0; }   /* leaving the box commits it */
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE)) return 0;
    return DefSubclassProc(h, m, w, l);
}

static LRESULT CALLBACK main_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        DWORD es = WS_CHILD | ES_AUTOHSCROLL; int i;
        g_hwnd = h;
        for (i = 0; i < E_N; i++) {
            g_ed[i] = CreateWindowExW(0, L"EDIT", L"", es, 0, 0, 10, 10, h, (HMENU)(INT_PTR)(100 + i), g_inst, NULL);
            SetWindowSubclass(g_ed[i], edit_sub, 1, 0);
        }
        SetWindowTextW(g_ed[E_COUNT], L"5");
        SendMessageW(g_ed[E_PROF], EM_LIMITTEXT, 24, 0);
        set_font_all(); edits_from_cfg(); rebuild_brushes();
        return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; HDC mem; HBITMAP bm, ob;
        GetClientRect(h, &rc);
        mem = CreateCompatibleDC(dc); bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); ob = (HBITMAP)SelectObject(mem, bm);
        paint_main(mem, rc.right, rc.bottom);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)w; SetTextColor(dc, TH.cyan); SetBkColor(dc, TH.bgDeep);
        return (LRESULT)g_editBrush; }
    case WM_CTLCOLORSTATIC: {                         /* disabled edit boxes */
        HDC dc = (HDC)w; SetTextColor(dc, TH.muted); SetBkColor(dc, TH.bgDeep);
        return (LRESULT)g_editBrush; }
    case WM_COMMAND: {
        int idx = (int)LOWORD(w) - 100, code = HIWORD(w);
        if (idx >= 0 && idx < E_N && (HWND)l == g_ed[idx]) {
            if (code == EN_KILLFOCUS) { commit_edit(idx); InvalidateRect(h, NULL, FALSE); }
            else if (code == EN_SETFOCUS) InvalidateRect(h, NULL, FALSE);
            else if (code == EN_CHANGE && (idx == E_X || idx == E_Y || idx == E_WAIT)) node_edit_changed(idx);
        }
        return 0; }
    case WM_EXITSIZEMOVE: save_cfg(0); return 0;
    case WM_NCHITTEST: {
        POINT p; p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l); ScreenToClient(h, &p);
        return hit(p.x, p.y) == ID_NONE ? HTCAPTION : HTCLIENT; }
    case WM_NCMOUSEMOVE: case WM_MOUSELEAVE:
        if (g_hover) { g_hover = 0; InvalidateRect(h, NULL, FALSE); }
        break;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l), id;
        TRACKMOUSEEVENT te; te.cbSize = sizeof te; te.dwFlags = TME_LEAVE; te.hwndTrack = h; TrackMouseEvent(&te);
        if (g_slideDrag) { slider_set(x); return 0; }
        if (g_listDrag) { list_scroll_set(y); return 0; }
        id = hit(x, y);
        if (id != g_hover) { g_hover = id; InvalidateRect(h, NULL, FALSE); }
        return 0; }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT && g_hover) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
        break;
    case WM_LBUTTONDOWN: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        SetFocus(h);
        if (id == ID_NSCROLL) { g_listDrag = 1; SetCapture(h); list_scroll_set(GET_Y_LPARAM(l)); InvalidateRect(h, NULL, FALSE); return 0; }
        if (id == ID_SLIDER) { g_slideDrag = 1; SetCapture(h); slider_set(GET_X_LPARAM(l)); return 0; }
        g_press = id; InvalidateRect(h, NULL, FALSE);
        return 0; }
    case WM_LBUTTONUP: {
        int id = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l)), p = g_press;
        if (g_slideDrag) { g_slideDrag = 0; ReleaseCapture(); save_cfg(0); return 0; }
        if (g_listDrag) { g_listDrag = 0; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); return 0; }
        g_press = 0; InvalidateRect(h, NULL, FALSE);
        if (p && id == p) do_action(id);
        return 0; }
    case WM_MOUSEWHEEL:
        if (!g_compact && g_panel == PANEL_NODES) {
            g_nodeScroll -= GET_WHEEL_DELTA_WPARAM(w) / 120 * 3;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (g_bind >= 0) { bind_key((UINT)w); return 0; }
        break;
    case WM_SYSCHAR: if (g_bind >= 0) return 0; break;
    case WM_HOTKEY:
        if (w == HK_STOP) stop_clicking_why(L"stopped by hotkey");
        else if (w == HK_PAUSE) toggle_pause();
        else if (w == HK_TRAY) tray_toggle();
        else if (w == HK_EXIT) quit_app();
        return 0;
    case WM_TIMER:
        if (w == T_MARQ) {
            if (g_mqOn) { RECT sr = SR(15, 46, 160, 20); g_mq += 2; InvalidateRect(h, &sr, FALSE); }
            return 0;
        }
        if (w == T_STATUS) { KillTimer(h, T_STATUS); set_status(g_running ? L"SYSTEM RUNNING" : L"SYSTEM READY", 0); }
        else if (w == 99) { KillTimer(h, 99); open_viewer(); }
        return 0;
    case WM_APP_FAILSAFE: stop_clicking_why(L"mouse moved to a corner"); set_status(L"CORNER STOP", 1); return 0;
    case WM_APP_SNAP: { wchar_t t[40]; swprintf(t, 40, L"SNAP CAPTURED #%d", (int)w); set_status(t, 0); return 0; }
    case WM_APP_DONE:
        if ((LONG)l == g_gen) {
            if (g_running) stop_clicking_why(L"run finished");
            if (w) { generate_report(); SetTimer(h, 99, 100, NULL); }
        }
        return 0;
    case WM_TRAY:
        if (l == WM_LBUTTONUP || l == WM_LBUTTONDBLCLK) tray_toggle();
        else if (l == WM_RBUTTONUP) {
            HMENU mn = CreatePopupMenu(); POINT p; int cmd;
            AppendMenuW(mn, MF_STRING, 1, L"Restore"); AppendMenuW(mn, MF_STRING, 2, L"Exit");
            GetCursorPos(&p); SetForegroundWindow(h);
            cmd = TrackPopupMenu(mn, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
            PostMessageW(h, WM_NULL, 0, 0); DestroyMenu(mn);
            if (cmd == 1) tray_toggle(); else if (cmd == 2) quit_app();
        }
        return 0;
    case WM_DPICHANGED: {
        RECT *nr = (RECT *)l;
        g_dpi = HIWORD(w);
        make_fonts(); set_font_all();
        SetWindowPos(h, NULL, nr->left, nr->top, SC(WIN_W), SC(g_compact ? COMPACT_H : WIN_H), SWP_NOZORDER | SWP_NOACTIVATE);
        layout_edits();
        return 0; }
    case WM_CLOSE: quit_app(); return 0;
    case WM_DESTROY:
        { int i; for (i = 0; i < NUM_HK; i++) UnregisterHotKey(h, HK_STOP + i); }
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

/* ============================================================== guide window */
static int g_gs, g_gdrag, g_gdy;   /* guide scroll offset (px), thumb drag state */

static LRESULT CALLBACK guide_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static const wchar_t *TEXT_ =
        L"PRO CLICCARE v1.0 \x2014 QUICK START GUIDE\n"
        L"\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\x2500\n\n"
        L"1. CONFIGURE YOUR ENGINE  (ENGINE TAB)\n"
        L"   \x2022 Set Min/Max delays to simulate human clicking.\n"
        L"   \x2022 Use 'Jitter PX' to avoid the exact same pixel.\n"
        L"   \x2022 Enable 'Auto Screenshots' to document steps.\n\n"
        L"2. CAPTURE YOUR TARGETS  (NODES TAB)\n"
        L"   \x2022 Enter the number of points to record.\n"
        L"   \x2022 Click 'RECORD' and click the spots on screen.\n"
        L"   \x2022 Click a node to edit it: X, Y, extra WAIT, PICK a new spot.\n"
        L"   \x2022 ADD appends nodes, \x25B2\x25BC reorder, clicks 0 = move only.\n"
        L"   \x2022 \x25C0 \x25B6 + switch between saved setups.\n"
        L"   \x2022 Press ESC to cancel and restore previous nodes.\n\n"
        L"3. EXECUTE & STEALTH  (RUNNING)\n"
        L"   \x2022 Click 'START'. CTRL+ALT+Q stops, CTRL+ALT+P pauses.\n"
        L"   \x2022 Moving the mouse to a screen corner also stops.\n"
        L"   \x2022 'Stealth Capture' hides the app from screen capture.\n"
        L"   \x2022 Click \x25B2/\x25BC to shrink the window while running.\n\n"
        L"4. VIEW YOUR TRACES  (LOG BUTTON)\n"
        L"   \x2022 Click 'TRACES' to open the Explorer.\n"
        L"   \x2022 Select a session to see its screenshots.\n"
        L"   \x2022 Hover for a large preview; click to open full size.\n"
        L"   \x2022 Open 'Step_Report.html' from the Explorer.\n\n"
        L"\x25B6 SYSTEM HOTKEYS (change them in the gear panel)\n"
        L"   STOP            : CTRL + ALT + Q\n"
        L"   PAUSE / RESUME  : CTRL + ALT + P\n"
        L"   HIDE TO TRAY    : CTRL + ALT + T\n"
        L"   EMERGENCY EXIT  : CTRL + ALT + E\n";
    int vh = SC(470), tw = SC(326), th = 0, maxs, tt = SC(48), tlen, thh = 0, thy = 0;
    if (m == WM_PAINT || m == WM_MOUSEWHEEL || m == WM_LBUTTONDOWN || m == WM_MOUSEMOVE || m == WM_KEYDOWN) {
        HDC sd = GetDC(h); RECT mr; HGDIOBJ o;
        mr.left = mr.top = 0; mr.right = tw; mr.bottom = 0;
        o = SelectObject(sd, fSeg9); DrawTextW(sd, TEXT_, -1, &mr, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT); SelectObject(sd, o);
        ReleaseDC(h, sd); th = mr.bottom;
    }
    maxs = th > vh ? th - vh : 0;
    if (g_gs > maxs) g_gs = maxs;
    if (g_gs < 0) g_gs = 0;
    tlen = vh - SC(4);
    if (maxs > 0) { thh = tlen * vh / th; if (thh < SC(24)) thh = SC(24); thy = tt + SC(2) + (tlen - thh) * g_gs / maxs; }
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL: g_gs -= GET_WHEEL_DELTA_WPARAM(w) * SC(40) / 120; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_KEYDOWN:
        if (w == VK_DOWN) g_gs += SC(30); else if (w == VK_UP) g_gs -= SC(30);
        else if (w == VK_NEXT) g_gs += vh; else if (w == VK_PRIOR) g_gs -= vh;
        else if (w == VK_HOME) g_gs = 0; else if (w == VK_END) g_gs = maxs;
        InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        POINT p; p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l);
        SetFocus(h);
        if (maxs > 0 && p.x >= SC(350) && p.x <= SC(368) && p.y >= tt && p.y <= tt + vh) {
            if (p.y >= thy && p.y <= thy + thh) { g_gdrag = 1; g_gdy = p.y - thy; SetCapture(h); }
            else { g_gs += p.y < thy ? -vh : vh; InvalidateRect(h, NULL, FALSE); }
        }
        return 0; }
    case WM_MOUSEMOVE:
        if (g_gdrag && tlen > thh) {
            int y = GET_Y_LPARAM(l) - g_gdy - tt - SC(2);
            g_gs = (int)((double)y * maxs / (tlen - thh));
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_CAPTURECHANGED: g_gdrag = 0; return 0;
    case WM_NCHITTEST: {
        POINT p; RECT cb;
        p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l); ScreenToClient(h, &p);
        cb = SR(344, 3, 28, 24);
        if (PtInRect(&cb, p)) return HTCLIENT;
        return p.y < SC(30) ? HTCAPTION : HTCLIENT; }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc, r; HDC mem; HBITMAP bm, ob;
        GetClientRect(h, &rc);
        mem = CreateCompatibleDC(dc); bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); ob = (HBITMAP)SelectObject(mem, bm);
        fillr(mem, rc, TH.bgDeep); framer(mem, rc, TH.cyan, 1);
        r = SR(10, 2, 250, 26); text_in(mem, L"PRO CLICCARE GUIDE", r, fCon8, TH.cyan, DT_LEFT | DT_VCENTER);
        r = SR(344, 3, 28, 24); text_in(mem, L"\x2715", r, fSym10, TH.danger, DT_CENTER | DT_VCENTER);
        r = SR(10, 36, 360, 494); fillr(mem, r, TH.bgGlass); framer(mem, r, TH.border, 1);
        { HGDIOBJ o = SelectObject(mem, fSeg9); int sv = SaveDC(mem);
          r.left = SC(22); r.right = SC(22) + tw; r.top = tt - g_gs; r.bottom = r.top + th + SC(4);
          IntersectClipRect(mem, SC(12), tt, SC(348), tt + vh);
          SetTextColor(mem, TH.text); SetBkMode(mem, TRANSPARENT);
          DrawTextW(mem, TEXT_, -1, &r, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
          RestoreDC(mem, sv); SelectObject(mem, o); }
        if (maxs > 0) {
            RECT tr, tb; tr.left = SC(356); tr.right = SC(362); tr.top = tt; tr.bottom = tt + vh;
            fillr(mem, tr, TH.bgDeep); framer(mem, tr, TH.border, 1);
            tb.left = SC(357); tb.right = SC(361); tb.top = thy; tb.bottom = thy + thh;
            fillr(mem, tb, TH.cyan);
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps); return 0; }
    case WM_LBUTTONUP: {
        RECT cb = SR(344, 3, 28, 24); POINT p; p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l);
        if (g_gdrag) { g_gdrag = 0; ReleaseCapture(); return 0; }
        if (PtInRect(&cb, p)) DestroyWindow(h);
        return 0; }
    case WM_DESTROY: g_guide = NULL; return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void guide_open(void) {
    RECT r;
    if (g_guide) { SetForegroundWindow(g_guide); return; }
    g_gs = 0;
    GetWindowRect(g_hwnd, &r);
    g_guide = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"PCGuide", L"PRO CLICCARE GUIDE", WS_POPUP,
                              r.left + SC(25), r.top + SC(25), SC(380), SC(540), g_hwnd, NULL, g_inst, NULL);
    apply_alpha(); apply_affinity(g_guide);
    ShowWindow(g_guide, SW_SHOW);
}

/* ============================================================ report viewer */
typedef struct { wchar_t path[MAX_PATH]; wchar_t name[64]; HBITMAP bmp; int w, h; } Pic;
static HWND vList, vGallery, vPreview;
static wchar_t (*vSess)[MAX_PATH]; static int vNSess;
static Pic *vPics; static int vNPics;
static wchar_t vReport[MAX_PATH];
static int vHoverPic = -1;
static wchar_t vPrevPath[MAX_PATH];
static HBITMAP vPrevBmp; static int vPrevW, vPrevH;

static int cmp_desc(const void *a, const void *b) { return wcscmp((const wchar_t *)b, (const wchar_t *)a); }
static int cmp_asc(const void *a, const void *b) { return wcscmp((const wchar_t *)a, (const wchar_t *)b); }

static void v_free_pics(void) {
    int i;
    for (i = 0; i < vNPics; i++) if (vPics[i].bmp) DeleteObject(vPics[i].bmp);
    free(vPics); vPics = NULL; vNPics = 0;
}

static void v_update_scroll(void) {
    SCROLLINFO si; RECT rc; int total = 0, i;
    if (!vGallery) return;
    GetClientRect(vGallery, &rc);
    for (i = 0; i < vNPics; i++) total += SC(24) + vPics[i].h + SC(14) + SC(12);
    si.cbSize = sizeof si; si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
    si.nMin = 0; si.nMax = total; si.nPage = (UINT)rc.bottom; si.nPos = 0;
    SetScrollInfo(vGallery, SB_VERT, &si, TRUE);
    InvalidateRect(vGallery, NULL, FALSE);
}

static void v_load_session(int sel) {
    wchar_t pat[MAX_PATH + 8]; WIN32_FIND_DATAW fd; HANDLE fh;
    wchar_t (*names)[MAX_PATH] = NULL; int n = 0, cap = 0, i;
    v_free_pics(); vReport[0] = 0;
    if (sel < 0 || sel >= vNSess) { v_update_scroll(); InvalidateRect(g_viewer, NULL, FALSE); return; }
    swprintf(pat, MAX_PATH + 8, L"%ls\\*.jpg", vSess[sel]);
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (n == cap) { cap = cap ? cap * 2 : 32; names = (wchar_t (*)[MAX_PATH])realloc(names, sizeof(wchar_t[MAX_PATH]) * (size_t)cap); }
            wcsncpy(names[n], fd.cFileName, MAX_PATH - 1); names[n][MAX_PATH - 1] = 0; n++;
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
    if (n) qsort(names, (size_t)n, sizeof(wchar_t[MAX_PATH]), cmp_asc);
    vPics = (Pic *)calloc((size_t)(n ? n : 1), sizeof(Pic));
    for (i = 0; i < n; i++) {
        Pic *p = &vPics[vNPics];
        wchar_t *us;
        swprintf(p->path, MAX_PATH, L"%ls\\%ls", vSess[sel], names[i]);
        p->bmp = shot_load_thumb(p->path, SC(440), SC(250), &p->w, &p->h);
        if (!p->bmp) { p->w = SC(440); p->h = SC(60); }
        wcsncpy(p->name, names[i], 63);
        us = wcsstr(p->name, L".jpg"); if (us) *us = 0;
        vNPics++;
    }
    free(names);
    swprintf(pat, MAX_PATH + 8, L"%ls\\Step_Report.html", vSess[sel]);
    if (PathFileExistsW(pat)) wcscpy(vReport, pat);
    v_update_scroll();
    InvalidateRect(g_viewer, NULL, FALSE);
}

static void v_refresh(void) {
    wchar_t pat[MAX_PATH + 8]; WIN32_FIND_DATAW fd; HANDLE fh; int cap = 0, i;
    free(vSess); vSess = NULL; vNSess = 0;
    SendMessageW(vList, LB_RESETCONTENT, 0, 0);
    swprintf(pat, MAX_PATH + 8, L"%ls\\Session_*", g_cfg.sessionDir);
    fh = FindFirstFileW(pat, &fd);
    if (fh != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            if (vNSess == cap) { cap = cap ? cap * 2 : 32; vSess = (wchar_t (*)[MAX_PATH])realloc(vSess, sizeof(wchar_t[MAX_PATH]) * (size_t)cap); }
            wcsncpy(vSess[vNSess], fd.cFileName, MAX_PATH - 1); vSess[vNSess][MAX_PATH - 1] = 0; vNSess++;
        } while (FindNextFileW(fh, &fd));
        FindClose(fh);
    }
    if (vNSess) qsort(vSess, (size_t)vNSess, sizeof(wchar_t[MAX_PATH]), cmp_desc);
    for (i = 0; i < vNSess; i++) {                                   /* show the date part, keep full path */
        wchar_t shown[MAX_PATH], full[MAX_PATH];
        wcscpy(shown, vSess[i] + 8);
        swprintf(full, MAX_PATH, L"%ls\\%ls", g_cfg.sessionDir, vSess[i]);
        wcscpy(vSess[i], full);
        SendMessageW(vList, LB_ADDSTRING, 0, (LPARAM)shown);
    }
    if (vNSess) { SendMessageW(vList, LB_SETCURSEL, 0, 0); v_load_session(0); }
    else v_load_session(-1);
}

static void v_hide_preview(void) { if (vPreview) ShowWindow(vPreview, SW_HIDE); vHoverPic = -1; }

static LRESULT CALLBACK preview_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_PAINT) {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; HDC mem;
        GetClientRect(h, &rc); fillr(dc, rc, TH.cyan);
        if (vPrevBmp) { HGDIOBJ o; mem = CreateCompatibleDC(dc); o = SelectObject(mem, vPrevBmp); BitBlt(dc, SC(2), SC(2), vPrevW, vPrevH, mem, 0, 0, SRCCOPY); SelectObject(mem, o); DeleteDC(mem); }
        EndPaint(h, &ps); return 0;
    }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, m, w, l);
}

static void v_show_preview(const wchar_t *path, int x, int y) {
    if (wcscmp(path, vPrevPath) != 0) {
        if (vPrevBmp) DeleteObject(vPrevBmp);
        vPrevBmp = shot_load_thumb(path, SC(600), SC(600), &vPrevW, &vPrevH);
        wcscpy(vPrevPath, path);
    }
    if (!vPrevBmp) return;
    if (!vPreview) {
        vPreview = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"PCPreview", L"", WS_POPUP, 0, 0, 10, 10, g_viewer, NULL, g_inst, NULL);
        apply_affinity(vPreview);
    }
    SetWindowPos(vPreview, HWND_TOPMOST, x + 15, y + 15, vPrevW + SC(4), vPrevH + SC(4), SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(vPreview, NULL, FALSE);
}

static int v_pic_at(int x, int y, RECT *imgr) {      /* gallery client coords */
    int i, top = -(int)GetScrollPos(vGallery, SB_VERT), cw; RECT rc;
    GetClientRect(vGallery, &rc); cw = rc.right;
    for (i = 0; i < vNPics; i++) {
        int bh = SC(24) + vPics[i].h + SC(14);
        RECT ir; ir.left = (cw - vPics[i].w) / 2; ir.right = ir.left + vPics[i].w; ir.top = top + SC(24); ir.bottom = ir.top + vPics[i].h;
        if (x >= ir.left && x < ir.right && y >= ir.top && y < ir.bottom) { if (imgr) *imgr = ir; return i; }
        top += bh + SC(12);
    }
    return -1;
}

static LRESULT CALLBACK gallery_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc; HDC mem, md; HBITMAP bm, ob; int i, top;
        GetClientRect(h, &rc);
        mem = CreateCompatibleDC(dc); bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); ob = (HBITMAP)SelectObject(mem, bm);
        fillr(mem, rc, TH.bgDeep);
        top = -(int)GetScrollPos(h, SB_VERT);
        if (!vNPics) { text_in(mem, L"NO CAPTURES FOUND", rc, fSeg9, TH.muted, DT_CENTER | DT_VCENTER); }
        md = CreateCompatibleDC(dc);
        for (i = 0; i < vNPics; i++) {
            int bh = SC(24) + vPics[i].h + SC(14);
            if (top + bh >= 0 && top <= rc.bottom) {
                RECT box, hd; wchar_t t[160], *us; wchar_t stamp[64];
                box.left = SC(5); box.right = rc.right - SC(5); box.top = top; box.bottom = top + bh;
                fillr(mem, box, TH.bgGlass); framer(mem, box, TH.border, 1);
                wcscpy(stamp, vPics[i].name); us = wcsstr(stamp, L"_step_");
                if (us) { *us = 0; swprintf(t, 160, L"STEP #%ls | TIME: %ls", us + 6, stamp); } else swprintf(t, 160, L"STEP #%d", i + 1);
                hd = box; hd.left += SC(6); hd.bottom = hd.top + SC(24);
                text_in(mem, t, hd, fCon8, TH.cyan, DT_LEFT | DT_VCENTER);
                if (vPics[i].bmp) {
                    HGDIOBJ o = SelectObject(md, vPics[i].bmp);
                    BitBlt(mem, (rc.right - vPics[i].w) / 2, top + SC(24), vPics[i].w, vPics[i].h, md, 0, 0, SRCCOPY);
                    SelectObject(md, o);
                } else {
                    RECT er = box; er.top += SC(24);
                    text_in(mem, L"[ IMAGE CORRUPT ]", er, fSeg9, TH.danger, DT_CENTER | DT_VCENTER);
                }
            }
            top += bh + SC(12);
        }
        DeleteDC(md);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps); return 0; }
    case WM_VSCROLL: {
        SCROLLINFO si; int pos;
        si.cbSize = sizeof si; si.fMask = SIF_ALL; GetScrollInfo(h, SB_VERT, &si); pos = si.nPos;
        switch (LOWORD(w)) {
        case SB_LINEUP: pos -= SC(30); break; case SB_LINEDOWN: pos += SC(30); break;
        case SB_PAGEUP: pos -= (int)si.nPage; break; case SB_PAGEDOWN: pos += (int)si.nPage; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: pos = si.nTrackPos; break;
        }
        si.fMask = SIF_POS; si.nPos = pos; SetScrollInfo(h, SB_VERT, &si, TRUE);
        v_hide_preview(); InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_MOUSEWHEEL: {
        SCROLLINFO si; si.cbSize = sizeof si; si.fMask = SIF_POS;
        GetScrollInfo(h, SB_VERT, &si);
        si.nPos -= GET_WHEEL_DELTA_WPARAM(w) / 120 * SC(60);
        SetScrollInfo(h, SB_VERT, &si, TRUE);
        v_hide_preview(); InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_MOUSEMOVE: {
        int i = v_pic_at(GET_X_LPARAM(l), GET_Y_LPARAM(l), NULL);
        TRACKMOUSEEVENT te; te.cbSize = sizeof te; te.dwFlags = TME_LEAVE; te.hwndTrack = h; TrackMouseEvent(&te);
        if (i != vHoverPic) {
            v_hide_preview();
            if (i >= 0 && vPics[i].bmp) { POINT p; GetCursorPos(&p); v_show_preview(vPics[i].path, p.x, p.y); vHoverPic = i; }
        }
        return 0; }
    case WM_MOUSELEAVE: v_hide_preview(); return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) { POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
            SetCursor(LoadCursorW(NULL, v_pic_at(p.x, p.y, NULL) >= 0 ? IDC_HAND : IDC_ARROW)); return TRUE; }
        break;
    case WM_LBUTTONUP: {
        int i = v_pic_at(GET_X_LPARAM(l), GET_Y_LPARAM(l), NULL);
        if (i >= 0) ShellExecuteW(NULL, L"open", vPics[i].path, NULL, NULL, SW_SHOWNORMAL);
        return 0; }
    }
    return DefWindowProcW(h, m, w, l);
}

static void v_layout(void) {
    RECT rc; GetClientRect(g_viewer, &rc);
    SetWindowPos(vList, NULL, SC(10), SC(66), SC(190), rc.bottom - SC(76), SWP_NOZORDER);
    SetWindowPos(vGallery, NULL, SC(210), SC(75), rc.right - SC(215), rc.bottom - SC(80), SWP_NOZORDER);
    v_update_scroll();
}

static LRESULT CALLBACK viewer_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    RECT cb, mb, rb, db;
    cb = SR(662, 3, 30, 24); mb = SR(630, 3, 30, 24);
    { RECT cr; GetClientRect(h, &cr); rb.left = SC(210) + (cr.right - SC(215) - SC(260)) / 2; rb.top = SC(38); rb.right = rb.left + SC(170); rb.bottom = rb.top + SC(30);
      db.left = rb.right + SC(10); db.right = db.left + SC(80); db.top = rb.top; db.bottom = rb.bottom; }
    switch (m) {
    case WM_CREATE:
        g_viewer = h;
        vList = CreateWindowExW(0, L"LISTBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT, 0, 0, 10, 10, h, (HMENU)1, g_inst, NULL);
        vGallery = CreateWindowExW(0, L"PCGallery", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_CLIPSIBLINGS, 0, 0, 10, 10, h, NULL, g_inst, NULL);
        return 0;
    case WM_CTLCOLORLISTBOX: SetBkColor((HDC)w, TH.bgDeep); SetTextColor((HDC)w, TH.text); return (LRESULT)g_editBrush;
    case WM_MEASUREITEM: { MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)l; mi->itemHeight = (UINT)SC(20); return TRUE; }
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)l; wchar_t t[MAX_PATH]; int sel;
        if ((int)d->itemID < 0) return TRUE;
        sel = (d->itemState & ODS_SELECTED) != 0;
        SendMessageW(vList, LB_GETTEXT, d->itemID, (LPARAM)t);
        fillr(d->hDC, d->rcItem, sel ? TH.cyan : TH.bgDeep);
        { RECT r = d->rcItem; r.left += SC(5); text_in(d->hDC, t, r, fSeg8, sel ? TH.bgDeep : TH.text, DT_LEFT | DT_VCENTER); }
        return TRUE; }
    case WM_COMMAND:
        if (LOWORD(w) == 1 && HIWORD(w) == LBN_SELCHANGE) { v_hide_preview(); v_load_session((int)SendMessageW(vList, LB_GETCURSEL, 0, 0)); }
        return 0;
    case WM_SIZE: if (vList) v_layout(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p; p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l); ScreenToClient(h, &p);
        if (PtInRect(&cb, p) || PtInRect(&mb, p) || PtInRect(&rb, p) || PtInRect(&db, p)) return HTCLIENT;
        return p.y < SC(30) ? HTCAPTION : HTCLIENT; }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT rc, r; HDC mem; HBITMAP bm, ob;
        GetClientRect(h, &rc);
        mem = CreateCompatibleDC(dc); bm = CreateCompatibleBitmap(dc, rc.right, rc.bottom); ob = (HBITMAP)SelectObject(mem, bm);
        fillr(mem, rc, TH.bgDeep); framer(mem, rc, TH.cyan, 1);
        r = SR(10, 2, 400, 26); text_in(mem, L"PRO CLICCARE Explorer  " APP_NAME, r, fCon8, TH.cyan, DT_LEFT | DT_VCENTER);
        text_in(mem, L"\x2715", cb, fSym10, TH.danger, DT_CENTER | DT_VCENTER);
        text_in(mem, L"\x2014", mb, fSym10, TH.cyan, DT_CENTER | DT_VCENTER);
        r = SR(5, 34, 200, rc.bottom * 96 / g_dpi - 39); fillr(mem, r, TH.bgGlass); framer(mem, r, TH.border, 1);
        r = SR(5, 38, 200, 24); text_in(mem, L"SESSIONS", r, fCon10, TH.orange, DT_CENTER | DT_VCENTER);
        { int ok = vReport[0] != 0; rrect(mem, rb, 5, TH.bgGlass, ok ? TH.orange : TH.muted, 2);
          text_in(mem, L"OPEN HTML REPORT", rb, fSeg8, ok ? TH.orange : TH.muted, DT_CENTER | DT_VCENTER);
          ok = vNSess > 0; rrect(mem, db, 5, TH.bgGlass, ok ? TH.danger : TH.muted, 2);
          text_in(mem, L"DELETE", db, fSeg8, ok ? TH.danger : TH.muted, DT_CENTER | DT_VCENTER); }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, ob); DeleteObject(bm); DeleteDC(mem);
        EndPaint(h, &ps); return 0; }
    case WM_LBUTTONUP: {
        POINT p; p.x = GET_X_LPARAM(l); p.y = GET_Y_LPARAM(l);
        if (PtInRect(&cb, p)) { DestroyWindow(h); return 0; }
        if (PtInRect(&mb, p)) { ShowWindow(h, SW_MINIMIZE); return 0; }
        if (PtInRect(&rb, p) && vReport[0]) ShellExecuteW(NULL, L"open", vReport, NULL, NULL, SW_SHOWNORMAL);
        if (PtInRect(&db, p) && vNSess > 0) {                 /* delete the selected session (to the Recycle Bin) */
            int sel = (int)SendMessageW(vList, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < vNSess) {
                wchar_t q[MAX_PATH + 120], from[MAX_PATH + 2]; SHFILEOPSTRUCTW op;
                swprintf(q, MAX_PATH + 120, L"Delete this session and all its screenshots?\n\n%ls\n\n(It goes to the Recycle Bin.)", vSess[sel]);
                if (MessageBoxW(h, q, L"DELETE SESSION", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                    memset(from, 0, sizeof from); wcsncpy(from, vSess[sel], MAX_PATH - 1);
                    memset(&op, 0, sizeof op);
                    op.hwnd = h; op.wFunc = FO_DELETE; op.pFrom = from; op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
                    SHFileOperationW(&op);
                    log_write(L"session deleted: %ls", vSess[sel]);
                    v_hide_preview(); v_refresh();
                }
            }
        }
        return 0; }
    case WM_DESTROY:
        v_hide_preview(); if (vPreview) { DestroyWindow(vPreview); vPreview = NULL; }
        v_free_pics(); free(vSess); vSess = NULL; vNSess = 0;
        if (vPrevBmp) { DeleteObject(vPrevBmp); vPrevBmp = NULL; } vPrevPath[0] = 0;
        g_viewer = NULL; vList = vGallery = NULL;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void open_viewer(void) {
    if (!g_cfg.sessionDir[0] || !PathIsDirectoryW(g_cfg.sessionDir)) {
        msgbox(L"NOTICE", L"No master trace folder set yet.\nRun an automation with 'Auto Screenshots' enabled first.", MB_ICONWARNING);
        return;
    }
    if (g_viewer) { v_refresh(); ShowWindow(g_viewer, SW_RESTORE); SetForegroundWindow(g_viewer); return; }
    g_viewer = CreateWindowExW(WS_EX_TOPMOST | WS_EX_APPWINDOW, L"PCViewer", L"PRO CLICCARE Explorer", WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                               CW_USEDEFAULT, CW_USEDEFAULT, SC(700), SC(600), NULL, NULL, g_inst, NULL);
    if (!g_viewer) return;
    { RECT mr; GetWindowRect(g_hwnd, &mr); SetWindowPos(g_viewer, NULL, mr.left > SC(720) ? mr.left - SC(710) : mr.right + SC(10), mr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER); }
    SendMessageW(vList, WM_SETFONT, (WPARAM)fSeg8, TRUE);
    apply_affinity(g_viewer);
    v_layout(); v_refresh();
    ShowWindow(g_viewer, SW_SHOW);
}

/* ============================================================== entry point */
static void reg_class(const wchar_t *name, WNDPROC p, HBRUSH bg, UINT style) {
    WNDCLASSW wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = p; wc.hInstance = g_inst; wc.lpszClassName = name; wc.hbrBackground = bg;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW); wc.style = style;
    wc.hIcon = LoadIconW(g_inst, MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cmd, int show) {
    MSG msg; int px, py; HDC sdc; UINT dpi;
    (void)hp; (void)cmd; (void)show;
    g_inst = hi;
    InitializeCriticalSection(&g_stepsCs);
    g_stopEv = CreateEventW(NULL, TRUE, TRUE, NULL);      /* starts set: nothing running */
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    shot_init();
    cfg_load(&g_cfg);
    log_write(L"STARTED %ls  setup=%ls", APP_NAME, g_cfg.prof[g_cfg.cur].name);

    reg_class(APP_CLASS, main_proc, NULL, 0);
    reg_class(L"PCRing", ring_proc, NULL, 0);
    reg_class(L"PCOverlay", overlay_proc, NULL, 0);
    reg_class(L"PCLabel", label_proc, NULL, 0);
    reg_class(L"PCGuide", guide_proc, NULL, 0);
    reg_class(L"PCViewer", viewer_proc, NULL, 0);
    reg_class(L"PCGallery", gallery_proc, NULL, 0);
    reg_class(L"PCPreview", preview_proc, NULL, 0);

    sdc = GetDC(NULL); g_dpi = GetDeviceCaps(sdc, LOGPIXELSX); ReleaseDC(NULL, sdc);
    make_fonts();

    if (g_cfg.hasPos) { px = g_cfg.winX; py = g_cfg.winY; }
    else { px = (GetSystemMetrics(SM_CXSCREEN) - SC(WIN_W)) / 2; py = (GetSystemMetrics(SM_CYSCREEN) - SC(WIN_H)) / 2; }
    {   /* keep the saved position on a visible monitor */
        POINT pt; pt.x = px + 20; pt.y = py + 20;
        if (!MonitorFromPoint(pt, MONITOR_DEFAULTTONULL)) { px = 100; py = 100; }
    }
    g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW | (g_cfg.alwaysOnTop ? WS_EX_TOPMOST : 0), APP_CLASS, APP_NAME,
                             WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN, px, py, SC(WIN_W), SC(WIN_H), NULL, NULL, hi, NULL);
    if (!g_hwnd) return 1;
    dpi = GetDpiForWindow(g_hwnd);
    if (dpi && (int)dpi != g_dpi) { g_dpi = (int)dpi; make_fonts(); set_font_all(); }
    resize_main();
    apply_alpha(); apply_affinity(g_hwnd);
    register_hotkeys();
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }

    SetEvent(g_stopEv);
    if (g_thread) { WaitForSingleObject(g_thread, 2000); CloseHandle(g_thread); }
    shot_shutdown();
    free_fonts();
    return 0;
}

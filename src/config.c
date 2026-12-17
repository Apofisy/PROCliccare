#include "config.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <wchar.h>
#include <shlobj.h>

static const char *HKN[NUM_HK] = { "stop", "tray", "exit", "pause" };

static void defaults_profile(Profile *p, const wchar_t *name) {
    memset(p, 0, sizeof *p);
    wcsncpy(p->name, name, 31);
    p->minDelay = 1.0; p->maxDelay = 1.0; p->rounds = 1; p->jitterPx = 2;
    p->nodeCount = 1; p->nodes[0].clicks = 1;
}

void cfg_defaults(Config *c) {
    memset(c, 0, sizeof *c);
    c->minDelay = 1.0; c->maxDelay = 1.0;
    c->rounds = 1; c->jitterPx = 2;
    c->alwaysOnTop = 1; c->transparency = 9;
    c->screenshots = 1; c->stealth = 1; c->cornerStop = 1;
    c->hk[0].mods = MOD_CONTROL | MOD_ALT; c->hk[0].key = 'Q';
    c->hk[1].mods = MOD_CONTROL | MOD_ALT; c->hk[1].key = 'T';
    c->hk[2].mods = MOD_CONTROL | MOD_ALT; c->hk[2].key = 'E';
    c->hk[3].mods = MOD_CONTROL | MOD_ALT; c->hk[3].key = 'P';
    c->nodeCount = 1; c->nodes[0].clicks = 1;
    c->nprof = 1; c->cur = 0;
    wcscpy(c->prof[0].name, L"Default");
}

/* ------------------------------------------------------------------ paths */
static void exe_dir(wchar_t *out, size_t n) {
    wchar_t *sl;
    GetModuleFileNameW(NULL, out, (DWORD)n);
    sl = wcsrchr(out, L'\\'); if (sl) *sl = 0;
}
static void portable_dir(wchar_t *out, size_t n) {
    wchar_t d[MAX_PATH]; exe_dir(d, MAX_PATH);
    swprintf(out, n, L"%ls\\ProCliccare-Data", d);
}
int cfg_is_portable(void) {
    wchar_t p[MAX_PATH + 40]; DWORD a;
    portable_dir(p, MAX_PATH + 40);
    a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static void appdata_dir(wchar_t *out, size_t n) {
    wchar_t ap[MAX_PATH];
    if (SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, ap) != S_OK) GetTempPathW(MAX_PATH, ap);
    swprintf(out, n, L"%ls\\ProCliccare", ap);
}
void cfg_dir(wchar_t *out, size_t n) {
    if (cfg_is_portable()) portable_dir(out, n); else appdata_dir(out, n);
}
void cfg_path(wchar_t *out, size_t n) {
    wchar_t d[MAX_PATH + 8]; cfg_dir(d, MAX_PATH + 8);
    swprintf(out, n, L"%ls\\config.json", d);
}
static void legacy_path(wchar_t *out, size_t n) {          /* where the Python 1.2 keeps it */
    wchar_t t[MAX_PATH];
    DWORD len = GetEnvironmentVariableW(L"TEMP", t, MAX_PATH);
    if (!len || len >= MAX_PATH) len = GetEnvironmentVariableW(L"TMP", t, MAX_PATH);
    if (!len || len >= MAX_PATH) GetTempPathW(MAX_PATH, t);
    swprintf(out, n, L"%ls\\ProCliccare\\config.json", t);
}
void log_path(wchar_t *out, size_t n) {
    wchar_t d[MAX_PATH + 8]; cfg_dir(d, MAX_PATH + 8);
    swprintf(out, n, L"%ls\\pro_cliccare.log", d);
}

/* -------------------------------------------------------------------- log */
static CRITICAL_SECTION g_logCs; static int g_logInit;
void log_write(const wchar_t *fmt, ...) {
    wchar_t lp[MAX_PATH + 40], line[600], ts[32]; va_list ap; FILE *f; time_t t = time(NULL); struct tm tmv; char u[1800];
    if (!g_logInit) { InitializeCriticalSection(&g_logCs); g_logInit = 1; }
    va_start(ap, fmt); vswprintf(line, 600, fmt, ap); va_end(ap);
    localtime_s(&tmv, &t); wcsftime(ts, 32, L"%Y-%m-%d %H:%M:%S", &tmv);
    EnterCriticalSection(&g_logCs);
    log_path(lp, MAX_PATH + 40);
    {   wchar_t d[MAX_PATH + 8]; cfg_dir(d, MAX_PATH + 8); SHCreateDirectoryExW(NULL, d, NULL); }
    f = _wfopen(lp, L"ab");
    if (f) {
        long sz; wchar_t full[700];
        swprintf(full, 700, L"%ls  %ls\r\n", ts, line);
        WideCharToMultiByte(CP_UTF8, 0, full, -1, u, sizeof u, NULL, NULL);
        fwrite(u, 1, strlen(u), f);
        sz = ftell(f); fclose(f);
        if (sz > 512 * 1024) {                       /* keep one old copy */
            wchar_t o[MAX_PATH + 48]; swprintf(o, MAX_PATH + 48, L"%ls.old", lp);
            MoveFileExW(lp, o, MOVEFILE_REPLACE_EXISTING);
        }
    }
    LeaveCriticalSection(&g_logCs);
}

/* ------------------------------------------------------------- load / save */
static char *w2u(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = (char *)malloc((size_t)n + 1);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
    return s;
}

static double num(const JV *o, const char *k, double d) {
    JV *v = json_get(o, k);
    return (v && (v->t == J_NUM || v->t == J_BOOL)) ? v->n : d;
}

static void parse_hk(const JV *o, Hotkey *h) {
    JV *mods = json_get(o, "mod"), *key = json_get(o, "key");
    UINT m = 0; int i;
    if (!mods || mods->t != J_ARR || !key || key->t != J_STR || !key->s[0]) return;
    for (i = 0; i < mods->cnt; i++) {
        const char *s = mods->kid[i]->t == J_STR ? mods->kid[i]->s : "";
        if (!_stricmp(s, "CTRL")) m |= MOD_CONTROL;
        else if (!_stricmp(s, "ALT")) m |= MOD_ALT;
        else if (!_stricmp(s, "SHIFT")) m |= MOD_SHIFT;
        else if (!_stricmp(s, "WIN")) m |= MOD_WIN;
    }
    {
        char k = key->s[0];
        if (k >= 'a' && k <= 'z') k = (char)(k - 32);
        if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) { h->mods = m; h->key = k; }
    }
}

static void parse_nodes(const JV *arr, Node *out, int *count) {
    int i; *count = 0;
    if (!arr || arr->t != J_ARR) return;
    for (i = 0; i < arr->cnt && *count < MAX_NODES; i++) {
        JV *n = arr->kid[i], *b; Node *d;
        if (n->t != J_OBJ) continue;
        d = &out[(*count)++]; memset(d, 0, sizeof *d);
        d->x = (int)num(n, "x", 0); d->y = (int)num(n, "y", 0);
        d->clicks = (int)num(n, "clicks", 0);
        if (d->clicks < 0) d->clicks = 0;
        if (d->clicks > 2) d->clicks = 2;
        d->delay = num(n, "delay", 0); if (d->delay < 0) d->delay = 0;
        b = json_get(n, "button");
        d->right = (b && b->t == J_STR && !_stricmp(b->s, "right"));
    }
}

static void parse_engine(const JV *o, double *mn, double *mx, int *rounds, int *jen, int *jpx, int *rnd) {
    *mn = num(o, "min_delay", *mn); *mx = num(o, "max_delay", *mx);
    *rounds = (int)num(o, "rounds", *rounds); if (*rounds < 0) *rounds = 0;
    *jen = (int)num(o, "jitter_enabled", 0) != 0;
    *jpx = (int)num(o, "jitter_pixels", *jpx);
    *rnd = (int)num(o, "random_order", 0) != 0;
}

static BOOL load_file(Config *c, const wchar_t *p) {
    FILE *f; long len; char *buf; JV *r, *v; size_t got; int i;
    f = _wfopen(p, L"rb");
    if (!f) return FALSE;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    if (len < 0 || len > 16 * 1024 * 1024) { fclose(f); return FALSE; }
    buf = (char *)malloc((size_t)len + 1);
    got = fread(buf, 1, (size_t)len, f); buf[got] = 0; fclose(f);
    r = json_parse(buf); free(buf);
    if (!r || r->t != J_OBJ) { json_free(r); return FALSE; }

    parse_engine(r, &c->minDelay, &c->maxDelay, &c->rounds, &c->jitterEnabled, &c->jitterPx, &c->randomOrder);
    c->startWithWindows = (int)num(r, "start_with_windows", 0) != 0;
    c->alwaysOnTop = (int)num(r, "always_on_top", 1) != 0;
    c->transparency = (int)num(r, "transparency", 9);
    if (c->transparency < 1) c->transparency = 1;
    if (c->transparency > 10) c->transparency = 10;
    c->screenshots = (int)num(r, "screenshot_enabled", 1) != 0;
    c->stealth = (int)num(r, "capture_hidden", 1) != 0;
    c->cornerStop = (int)num(r, "corner_stop", 1) != 0;
    c->shotArea = (int)num(r, "screenshot_area", 0); if (c->shotArea < 0 || c->shotArea > 2) c->shotArea = 0;
    v = json_get(r, "theme");
    c->light = (v && v->t == J_STR && !strcmp(v->s, "light"));
    v = json_get(r, "window_pos");
    if (v && v->t == J_OBJ) { c->hasPos = 1; c->winX = (int)num(v, "x", 0); c->winY = (int)num(v, "y", 0); }
    v = json_get(r, "master_session_dir");
    if (v && v->t == J_STR) MultiByteToWideChar(CP_UTF8, 0, v->s, -1, c->sessionDir, MAX_PATH);
    v = json_get(r, "hotkeys");
    if (v && v->t == J_OBJ) for (i = 0; i < NUM_HK; i++) { JV *h = json_get(v, HKN[i]); if (h) parse_hk(h, &c->hk[i]); }
    parse_nodes(json_get(r, "nodes"), c->nodes, &c->nodeCount);

    /* saved setups: if the file has none (e.g. written by 1.2) the top-level values become "Default" */
    v = json_get(r, "profiles");
    c->nprof = 0;
    if (v && v->t == J_ARR) {
        for (i = 0; i < v->cnt && c->nprof < MAX_PROF; i++) {
            JV *o = v->kid[i], *nm; Profile *pr;
            if (o->t != J_OBJ) continue;
            pr = &c->prof[c->nprof++];
            defaults_profile(pr, L"Setup");
            nm = json_get(o, "name");
            if (nm && nm->t == J_STR && nm->s[0]) MultiByteToWideChar(CP_UTF8, 0, nm->s, -1, pr->name, 32);
            parse_engine(o, &pr->minDelay, &pr->maxDelay, &pr->rounds, &pr->jitterEnabled, &pr->jitterPx, &pr->randomOrder);
            parse_nodes(json_get(o, "nodes"), pr->nodes, &pr->nodeCount);
        }
    }
    if (c->nprof == 0) {
        defaults_profile(&c->prof[0], L"Default"); c->nprof = 1; c->cur = 0;
        c->prof[0].minDelay = c->minDelay; c->prof[0].maxDelay = c->maxDelay; c->prof[0].rounds = c->rounds;
        c->prof[0].jitterEnabled = c->jitterEnabled; c->prof[0].jitterPx = c->jitterPx; c->prof[0].randomOrder = c->randomOrder;
        memcpy(c->prof[0].nodes, c->nodes, sizeof(Node) * (size_t)c->nodeCount); c->prof[0].nodeCount = c->nodeCount;
    } else {
        JV *ap = json_get(r, "active_profile"); c->cur = 0;
        if (ap && ap->t == J_STR) {
            wchar_t w[32]; MultiByteToWideChar(CP_UTF8, 0, ap->s, -1, w, 32);
            for (i = 0; i < c->nprof; i++) if (!wcscmp(c->prof[i].name, w)) c->cur = i;
        }
        cfg_select(c, c->cur);
    }
    json_free(r);
    return TRUE;
}

BOOL cfg_load(Config *c) {
    wchar_t p[MAX_PATH + 40];
    cfg_defaults(c);
    cfg_path(p, MAX_PATH + 40);
    if (load_file(c, p)) return TRUE;
    cfg_defaults(c);
    legacy_path(p, MAX_PATH + 40);               /* first run: take over the settings of the Python 1.2 */
    if (load_file(c, p)) { cfg_save(c); return TRUE; }
    cfg_defaults(c);
    return FALSE;
}

void cfg_store_live(Config *c) {
    Profile *p = &c->prof[c->cur];
    p->minDelay = c->minDelay; p->maxDelay = c->maxDelay; p->rounds = c->rounds;
    p->jitterEnabled = c->jitterEnabled; p->jitterPx = c->jitterPx; p->randomOrder = c->randomOrder;
    memcpy(p->nodes, c->nodes, sizeof(Node) * (size_t)c->nodeCount); p->nodeCount = c->nodeCount;
}
static void load_live(Config *c, int i) {
    Profile *p = &c->prof[i];
    c->cur = i;
    c->minDelay = p->minDelay; c->maxDelay = p->maxDelay; c->rounds = p->rounds;
    c->jitterEnabled = p->jitterEnabled; c->jitterPx = p->jitterPx; c->randomOrder = p->randomOrder;
    memcpy(c->nodes, p->nodes, sizeof(Node) * (size_t)p->nodeCount); c->nodeCount = p->nodeCount;
}
void cfg_select(Config *c, int i) {
    if (i < 0 || i >= c->nprof) return;
    if (i != c->cur) cfg_store_live(c);
    load_live(c, i);
}
int cfg_new_profile(Config *c) {
    int i, n = c->nprof; wchar_t name[32];
    if (n >= MAX_PROF) return -1;
    cfg_store_live(c);
    c->prof[n] = c->prof[c->cur];
    for (i = 1; i < 100; i++) {
        int j, clash = 0; swprintf(name, 32, L"Setup %d", i);
        for (j = 0; j < n; j++) if (!wcscmp(c->prof[j].name, name)) clash = 1;
        if (!clash) break;
    }
    wcscpy(c->prof[n].name, name);
    c->nprof = n + 1;
    cfg_select(c, n);
    return n;
}
int cfg_delete_profile(Config *c) {
    int i;
    if (c->nprof <= 1) return FALSE;
    for (i = c->cur; i < c->nprof - 1; i++) c->prof[i] = c->prof[i + 1];
    c->nprof--;
    if (c->cur >= c->nprof) c->cur = c->nprof - 1;
    load_live(c, c->cur);
    return TRUE;
}

static JV *nodes_json(const Node *n, int count) {
    JV *a = json_new(J_ARR); int i;
    for (i = 0; i < count; i++) {
        JV *o = json_new(J_OBJ);
        json_set(o, "x", json_num(n[i].x)); json_set(o, "y", json_num(n[i].y));
        json_set(o, "button", json_str(n[i].right ? "right" : "left"));
        json_set(o, "clicks", json_num(n[i].clicks));
        if (n[i].delay > 0) json_set(o, "delay", json_num(n[i].delay));
        json_add(a, o);
    }
    return a;
}

BOOL cfg_save(Config *c) {
    wchar_t p[MAX_PATH + 40], dir[MAX_PATH + 40], tmp[MAX_PATH + 48];
    JV *r = json_new(J_OBJ), *hk, *profs; int i; char *txt; FILE *f;
    cfg_store_live(c);

    /* top-level keys mirror the active setup, so the Python 1.2 can still read this file */
    json_set(r, "min_delay", json_num(c->minDelay));
    json_set(r, "max_delay", json_num(c->maxDelay));
    json_set(r, "rounds", json_num(c->rounds));
    json_set(r, "jitter_enabled", json_bool(c->jitterEnabled));
    json_set(r, "jitter_pixels", json_num(c->jitterPx));
    json_set(r, "random_order", json_bool(c->randomOrder));
    json_set(r, "theme", json_str(c->light ? "light" : "dark"));
    json_set(r, "start_with_windows", json_bool(c->startWithWindows));
    json_set(r, "always_on_top", json_bool(c->alwaysOnTop));
    json_set(r, "transparency", json_num(c->transparency));
    if (c->hasPos) {
        JV *w = json_new(J_OBJ);
        json_set(w, "x", json_num(c->winX)); json_set(w, "y", json_num(c->winY));
        json_set(r, "window_pos", w);
    } else json_set(r, "window_pos", json_new(J_NULL));
    if (c->sessionDir[0]) { char *u = w2u(c->sessionDir); json_set(r, "master_session_dir", json_str(u)); free(u); }
    else json_set(r, "master_session_dir", json_new(J_NULL));
    json_set(r, "screenshot_enabled", json_bool(c->screenshots));
    json_set(r, "screenshot_area", json_num(c->shotArea));
    json_set(r, "capture_hidden", json_bool(c->stealth));
    json_set(r, "corner_stop", json_bool(c->cornerStop));
    hk = json_new(J_OBJ);
    for (i = 0; i < NUM_HK; i++) {
        JV *h = json_new(J_OBJ), *m = json_new(J_ARR); char k[2];
        if (c->hk[i].mods & MOD_CONTROL) json_add(m, json_str("CTRL"));
        if (c->hk[i].mods & MOD_ALT) json_add(m, json_str("ALT"));
        if (c->hk[i].mods & MOD_SHIFT) json_add(m, json_str("SHIFT"));
        if (c->hk[i].mods & MOD_WIN) json_add(m, json_str("WIN"));
        k[0] = c->hk[i].key; k[1] = 0;
        json_set(h, "mod", m); json_set(h, "key", json_str(k));
        json_set(hk, HKN[i], h);
    }
    json_set(r, "hotkeys", hk);
    json_set(r, "nodes", nodes_json(c->nodes, c->nodeCount));

    profs = json_new(J_ARR);
    for (i = 0; i < c->nprof; i++) {
        Profile *pr = &c->prof[i]; JV *o = json_new(J_OBJ); char *nm = w2u(pr->name);
        json_set(o, "name", json_str(nm));
        json_set(o, "min_delay", json_num(pr->minDelay)); json_set(o, "max_delay", json_num(pr->maxDelay));
        json_set(o, "rounds", json_num(pr->rounds));
        json_set(o, "jitter_enabled", json_bool(pr->jitterEnabled)); json_set(o, "jitter_pixels", json_num(pr->jitterPx));
        json_set(o, "random_order", json_bool(pr->randomOrder));
        json_set(o, "nodes", nodes_json(pr->nodes, pr->nodeCount));
        json_add(profs, o);
        if (i == c->cur) json_set(r, "active_profile", json_str(nm));
        free(nm);
    }
    json_set(r, "profiles", profs);

    txt = json_dump(r); json_free(r);
    cfg_path(p, MAX_PATH + 40);
    cfg_dir(dir, MAX_PATH + 40);
    SHCreateDirectoryExW(NULL, dir, NULL);
    swprintf(tmp, MAX_PATH + 48, L"%ls.tmp", p);          /* write, then swap: a crash never leaves half a file */
    f = _wfopen(tmp, L"wb");
    if (!f) { free(txt); log_write(L"ERROR could not write %ls", tmp); return FALSE; }
    fwrite(txt, 1, strlen(txt), f);
    fclose(f); free(txt);
    if (!MoveFileExW(tmp, p, MOVEFILE_REPLACE_EXISTING)) { log_write(L"ERROR could not replace %ls", p); return FALSE; }
    return TRUE;
}

BOOL cfg_set_portable(Config *c, int on) {
    wchar_t pd[MAX_PATH + 8];
    portable_dir(pd, MAX_PATH + 8);
    if (on) {
        if (!CreateDirectoryW(pd, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
        return cfg_save(c);
    } else {
        wchar_t f[MAX_PATH + 48];
        swprintf(f, MAX_PATH + 48, L"%ls\\config.json", pd); DeleteFileW(f);
        swprintf(f, MAX_PATH + 48, L"%ls\\pro_cliccare.log", pd); DeleteFileW(f);
        swprintf(f, MAX_PATH + 48, L"%ls\\pro_cliccare.log.old", pd); DeleteFileW(f);
        RemoveDirectoryW(pd);                      /* only succeeds if nothing else is in there */
        return cfg_save(c);
    }
}

void hk_text(const Hotkey *h, wchar_t *out, size_t n) {
    out[0] = 0;
    if (h->mods & MOD_CONTROL) wcsncat(out, L"CTRL + ", n - wcslen(out) - 1);
    if (h->mods & MOD_ALT) wcsncat(out, L"ALT + ", n - wcslen(out) - 1);
    if (h->mods & MOD_SHIFT) wcsncat(out, L"SHIFT + ", n - wcslen(out) - 1);
    if (h->mods & MOD_WIN) wcsncat(out, L"WIN + ", n - wcslen(out) - 1);
    { wchar_t k[2]; k[0] = (wchar_t)h->key; k[1] = 0; wcsncat(out, k, n - wcslen(out) - 1); }
}

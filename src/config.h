#ifndef PC_CONFIG_H
#define PC_CONFIG_H
#include <windows.h>

#define MAX_NODES 512
#define MAX_PROF  16
#define NUM_HK    4          /* 0 stop, 1 tray, 2 exit, 3 pause */

typedef struct { int x, y; int right; int clicks; double delay; } Node;   /* clicks: 0 = move only; delay = extra seconds before this node */
typedef struct { UINT mods; char key; } Hotkey;               /* mods: MOD_ALT|MOD_CONTROL|MOD_SHIFT|MOD_WIN, key: 'A'-'Z','0'-'9' */

typedef struct {                /* one saved setup */
    wchar_t name[32];
    double minDelay, maxDelay;
    int rounds, jitterEnabled, jitterPx, randomOrder;
    Node nodes[MAX_NODES];
    int nodeCount;
} Profile;

typedef struct {
    /* the live values of the ACTIVE setup (copied to/from prof[cur]) */
    double minDelay, maxDelay;
    int rounds;                 /* 0 = until stopped */
    int jitterEnabled, jitterPx;
    int randomOrder;
    Node nodes[MAX_NODES];
    int nodeCount;
    /* global settings */
    int light;                  /* 0 dark, 1 light */
    int startWithWindows, alwaysOnTop;
    int transparency;           /* 1..10 */
    int hasPos, winX, winY;
    wchar_t sessionDir[MAX_PATH];
    int screenshots, stealth;
    int shotArea;               /* 0 whole screen, 1 monitor of the target, 2 window under the target */
    int cornerStop;             /* move the mouse to a screen corner to stop */
    Hotkey hk[NUM_HK];
    /* saved setups */
    Profile prof[MAX_PROF];
    int nprof, cur;
} Config;

void cfg_defaults(Config *c);
void cfg_dir(wchar_t *out, size_t n);           /* data folder: ProCliccare-Data next to the exe, else %APPDATA%\ProCliccare */
void cfg_path(wchar_t *out, size_t n);          /* <data folder>\config.json */
int  cfg_is_portable(void);
BOOL cfg_set_portable(Config *c, int on);       /* move the data folder next to the exe / back to %APPDATA% */
BOOL cfg_load(Config *c);                       /* FALSE if no file found (defaults kept) */
BOOL cfg_save(Config *c);
void cfg_store_live(Config *c);                 /* live values -> prof[cur] */
void cfg_select(Config *c, int i);              /* store live, then load prof[i] */
int  cfg_new_profile(Config *c);                /* copy of the active one; returns its index or -1 */
int  cfg_delete_profile(Config *c);             /* deletes the active one; FALSE if it is the last */
void hk_text(const Hotkey *h, wchar_t *out, size_t n);   /* "CTRL + ALT + Q" */

void log_write(const wchar_t *fmt, ...);        /* <data folder>\pro_cliccare.log */
void log_path(wchar_t *out, size_t n);
#endif

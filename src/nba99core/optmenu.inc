/* ------------------------------------------------------------------------- */
/* Enhanced Options: our settings pages in the game's own menus (0.6.0)      */
/* [nba99] OptionsMenu=1 (default); v1.1 exe only.                           */
/*                                                                           */
/* NBA Live 99 builds every front-end screen from a text layout through its  */
/* layout manager ("Layman") and EA's controls in CTRLS.DLL, and is event     */
/* driven. Our pages use the same calls, so they look                         */
/* and behave like the game's Rules and Options pop-ups.                      */
/*                                                                           */
/*  - Main menu button: the game's gsetup.lay is served by name with RULES,  */
/*    OPTIONS and DETAILS moved left and one more button (IDENT ZNBA99OPT,    */
/*    x 473, y 381). Layman sorts a layout's items by IDENT and a control's   */
/*    id is its place in that order, so ours sorts after every one of the     */
/*    game's (id 22). The file is only changed when it is the disc's own      */
/*    (size and SHA-256); otherwise there is no button and no menu.           */
/*    pre_init_gamesetup makes the DETAILS button with Layman_CreateButton    */
/*    (call at 0x498EAC); that call goes through our thunk, which then makes  */
/*    ours on the same layout.                                                */
/*  - Screen: every front-end state 0 to 0x5A is used (handler table at      */
/*    0x4C9EAC). mainloop_initstate's range check (0x4CA04B) jumps to our     */
/*    thunk, which runs our pages for state 0x5B and passes the rest on.       */
/*    Our button does what Options does: ferender_popupenter, then            */
/*    SetFEState(0x5B); leaving does ferender_popupexit, then                 */
/*    SetFEState(GetPrevFEState()).                                           */
/*  - Pages: a pop-up panel each (our own layout files nba99op<n>.lay, served */
/*    by name), with a title, a red line, the back arrow and the tick. The    */
/*    first page lists the others; the others have rows of a label and a      */
/*    boxed value (the game's Rules and Options rows). A click on either      */
/*    moves the value on, writes nba99fix.ini at once and sets the text.      */
/*    Pages are switched with ferender_screenexit / screenenter inside our    */
/*    one state. Esc (message 0x62D) is the back arrow.                       */
/*  - Restart: settings marked * take effect when the game starts. Leaving a  */
/*    page whose * settings now differ from the ones the game started with    */
/*    asks "Restart now to apply the changes?" on a page of ours (the game's  */
/*    own Yes/No pop-up cannot open over a pop-up: its picture of the screen  */
/*    underneath leaves our controls showing through). Tick:                  */
/*    the core leaves a request for the launcher and quits the way Exit Game  */
/*    does (gsetup_exit(0)); the launcher starts the game again. Only asked   */
/*    when the launcher started the game (NBA99_RESTART_OK=1).                */
/* ------------------------------------------------------------------------- */

#define OM_GETFESTATE   0x004C9D60u
#define OM_SETFESTATE   0x004C9B90u
#define OM_GETPREV      0x004C9D80u
#define OM_LAY_LOAD     0x004C8DF0u
#define OM_LAY_PURGE    0x004C9830u
#define OM_LAY_BUTTON   0x004C5FE0u
#define OM_LAY_TEXT     0x004C5BC0u
#define OM_LAY_SETTEXT  0x004C5370u
#define OM_LAY_ENABLE   0x004C5610u
#define OM_LAY_DISABLE  0x004C5670u
#define OM_LAY_LINE     0x004C7310u
#define OM_SETMSGMON    0x00518210u
#define OM_SCREENENTER  0x004879A0u
#define OM_SCREENEXIT   0x00487A70u
#define OM_POPUPENTER   0x00488CD0u
#define OM_POPUPEXIT    0x00488D20u
#define OM_GSETUP_EXIT  0x004987D0u
#define OM_GSETUP_LAY   ((volatile uint32_t *)(uintptr_t)0x0066FC14u)
#define OM_BTN_SITE     0x00498EACu   /* pre_init_gamesetup: Layman_CreateButton for DETAILS */
#define OM_STATE_SITE   0x004CA04Bu   /* mainloop_initstate: cmp eax, 0x5A; ja 0x4CA207 */
#define OM_STATE_TABLE  0x004CA054u   /* jmp [eax*4 + 0x4C9EAC] */
#define OM_STATE_DONE   0x004CA207u   /* mainloop_initstate's return */
#define OM_STATE        0x5Bu         /* our front-end state (first unused) */
#define OM_MSG_CLICK    0xF5u         /* button clicked */
#define OM_MSG_TEXTDOWN 0x201u        /* text clicked */
#define OM_MSG_BACK     0x62Du        /* Esc */

/* the disc's main menu layout, the only one we change */
#define OM_GSETUP_SIZE  4933u
static const char k_om_gsetup_sha[] = "a9a142346cfddd7b5a51feab5c9ec9557a22fd1fcf84349f6554691675057027";
#define OM_GSETUP_ID    22            /* our button's id: after the game's 22 items */

static int g_om_on;                   /* menu set up: served layouts written, hooks in */
static char g_om_dir[MAX_PATH];       /* %TEMP%\NBALive99\<folder hash>\menu */
static int g_om_can_restart;          /* started by our launcher, which can start the game again */

/* ---------------------------------------------------------------- files */

static char *om_read_all(const char *path, DWORD *n)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD size, got = 0;
    char *d;
    *n = 0;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    size = GetFileSize(f, NULL);
    if (size == INVALID_FILE_SIZE || size > 4u << 20) { CloseHandle(f); return NULL; }
    d = (char *)HeapAlloc(GetProcessHeap(), 0, size + 1);
    if (d && (!ReadFile(f, d, size, &got, NULL) || got != size)) { HeapFree(GetProcessHeap(), 0, d); d = NULL; }
    CloseHandle(f);
    if (d) { d[size] = 0; *n = size; }
    return d;
}

/* write through <path>.new, then replace */
static int om_write_all(const char *path, const char *d, DWORD n)
{
    char tmp[MAX_PATH];
    HANDLE f;
    DWORD put = 0;
    int ok;
    _snprintf(tmp, sizeof tmp, "%s.new", path);
    tmp[sizeof tmp - 1] = 0;
    f = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    ok = WriteFile(f, d, n, &put, NULL) && put == n;
    CloseHandle(f);
    if (!ok) { DeleteFileA(tmp); return 0; }
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    DeleteFileA(path);
    if (!MoveFileA(tmp, path)) { DeleteFileA(tmp); return 0; }
    return 1;
}

/* ---------------------------------------------------------------- settings in nba99fix.ini */

/*
 * Set key=value in one section of nba99fix.ini, keeping every comment and the order of the
 * file: an existing "key=" line gets the new value; otherwise the commented example line
 * ";key=" is made active; otherwise the line is added at the end of the section (or a new
 * section at the end of the file). Ported from NBA Live 98 (0.6.4).
 */
static int om_ini_set(const char *section, const char *key, const char *value)
{
    DWORD n = 0;
    char *s = om_read_all(g_ini, &n), *out, *line, *end, *sec_end = NULL, *hit = NULL, *hit_end = NULL;
    char *comment = NULL, *comment_end = NULL, add[160];
    size_t kl = strlen(key), sl = strlen(section);
    int in_sec = 0, len, ok;
    if (!s) { s = (char *)HeapAlloc(GetProcessHeap(), 0, 1); n = 0; if (!s) return 0; s[0] = 0; }
    for (line = s; *line; line = end) {
        char *t = line;
        end = strchr(line, '\n');
        end = end ? end + 1 : line + strlen(line);
        while (t < end && (*t == ' ' || *t == '\t')) t++;
        if (*t == '[') {
            if (in_sec) { sec_end = line; break; }
            in_sec = !_strnicmp(t + 1, section, sl) && t[1 + sl] == ']';
            continue;
        }
        if (!in_sec) continue;
        if (!_strnicmp(t, key, kl) && (t[kl] == '=' || t[kl] == ' ')) { hit = line; hit_end = end; break; }
        if (*t == ';' && !comment && !_strnicmp(t + 1, key, kl) && t[1 + kl] == '=') { comment = line; comment_end = end; }
    }
    if (in_sec && !sec_end) sec_end = s + n;
    if (!hit && comment) { hit = comment; hit_end = comment_end; }
    _snprintf(add, sizeof add, "%s=%s\r\n", key, value);
    add[sizeof add - 1] = 0;
    out = (char *)HeapAlloc(GetProcessHeap(), 0, n + sizeof add + sl + 16);
    if (!out) { HeapFree(GetProcessHeap(), 0, s); return 0; }
    if (hit) {                                   /* replace that line */
        len = (int)(hit - s);
        memcpy(out, s, len);
        memcpy(out + len, add, strlen(add)); len += (int)strlen(add);
        memcpy(out + len, hit_end, n - (hit_end - s));
        len += (int)(n - (hit_end - s));
    } else if (sec_end) {                        /* add at the end of the section, before its blank lines */
        char *at = sec_end;
        for (;;) {
            char *q = at, *ls;
            if (q > s && q[-1] == '\n') q--;
            if (q > s && q[-1] == '\r') q--;
            for (ls = q; ls > s && ls[-1] != '\n'; ls--) {}
            if (ls == q && ls < at && ls > s) { at = ls; continue; }
            break;
        }
        len = (int)(at - s);
        memcpy(out, s, len);
        if (len && out[len - 1] != '\n') { out[len++] = '\r'; out[len++] = '\n'; }
        memcpy(out + len, add, strlen(add)); len += (int)strlen(add);
        memcpy(out + len, at, n - (at - s));
        len += (int)(n - (at - s));
    } else {                                     /* no such section yet */
        len = (int)n;
        memcpy(out, s, n);
        if (len && out[len - 1] != '\n') { out[len++] = '\r'; out[len++] = '\n'; }
        len += _snprintf(out + len, sl + sizeof add + 8, "\r\n[%s]\r\n%s", section, add);
    }
    ok = om_write_all(g_ini, out, (DWORD)len);
    HeapFree(GetProcessHeap(), 0, out);
    HeapFree(GetProcessHeap(), 0, s);
    LOG("options menu: [%s] %s=%s %s", section, key, value, ok ? "saved" : "NOT saved (nba99fix.ini could not be written)");
    return ok;
}

static int om_int(const char *sec, const char *key, int def) { return (int)GetPrivateProfileIntA(sec, key, def, g_ini); }
static void om_str(const char *sec, const char *key, const char *def, char *v, int n)
{
    GetPrivateProfileStringA(sec, key, def, v, n, g_ini);
}
static void om_set_int(const char *sec, const char *key, int v)
{
    char b[16];
    _snprintf(b, sizeof b, "%d", v);
    b[sizeof b - 1] = 0;
    om_ini_set(sec, key, b);
}
/* next value in a list after cur (a value typed into the ini by hand goes on from the next bigger one) */
static int om_next_in(const int *list, int n, int cur)
{
    int i;
    for (i = 0; i < n; i++) if (list[i] > cur) return list[i];
    return list[0];
}

/* ---------------------------------------------------------------- the settings */

enum { S_WINDOWED, S_RES, S_CRT, S_OVERLAY, S_ROSTERS, S_PADS, S_DEADZONE, S_STICK, S_RUMBLE, S_LATENCY, S_VOLUME,
       S_SKIPINTROS, S_SKIPLICENCE,
       S_MSAA, S_A2C, S_SS, S_FILTER, S_DDETAIL, S_REFLKEY, S_VSYNC, S_WIDE, S_WIDECAP, S_WIDEHUD,   /* 0.7.0 Visuals */
       S_MENUSLIDE,                                                                              /* 0.7.1 */
       S_COUNT };
/* 1 = takes effect when the game starts (marked * on the pages, and the restart question) */
static const int k_om_restart[S_COUNT] = { 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0,
                                           1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
                                           1 };

static const int k_om_res[][2] = {
    {0, 0}, {640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1440, 1080}, {1600, 1200}, {1920, 1440}, {2560, 1920},
    {2880, 2160},
};
#define OM_NRES ((int)(sizeof k_om_res / sizeof k_om_res[0]))
static const int k_om_deadzone[] = {10, 15, 20, 25, 30};
static const int k_om_latency[] = {20, 40, 60, 80};
static const int k_om_volume[] = {10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
static const char *const k_om_crt[4] = {"off", "auto", "sharp", "soft"};
static const char *const k_om_crt_name[4] = {"OFF", "AUTO", "SHARP", "SOFT"};
static const char *const k_om_stick[3] = {"auto", "8way", "raw"};
static const char *const k_om_stick_name[3] = {"AUTO", "8-WAY", "RAW"};
static const char *const k_om_rumble[4] = {"off", "low", "medium", "high"};
static const char *const k_om_rumble_name[4] = {"OFF", "LOW", "MEDIUM", "HIGH"};
/* 0.7.0 Visuals (glide2x reads them when the game starts; distance detail applies at once) */
static const int k_om_msaa[] = {0, 2, 4, 8};
static const char *const k_om_ss[5] = {"1", "1.5", "2", "3", "4"};
static const char *const k_om_ss_name[5] = {"OFF", "1.5X", "2X", "3X", "4X"};
static const char *const k_om_filter[8] = {"original", "point", "bilinear", "trilinear", "af2", "af4", "af8", "af16"};
static const char *const k_om_filter_name[8] = {"ORIGINAL", "POINT", "BILINEAR", "TRILINEAR", "ANISOTROPIC 2X",
                                                "ANISOTROPIC 4X", "ANISOTROPIC 8X", "ANISOTROPIC 16X"};
static const char *const k_om_dd[3] = {"full", "auto", "original"};
static const char *const k_om_dd_name[3] = {"FULL", "AUTO", "ORIGINAL"};
static const char *const k_om_refl[2] = {"fixed", "ea"};
static const char *const k_om_refl_name[2] = {"OWN SETTING", "AS SHIPPED"};
static const char *const k_om_cap[4] = {"window", "16:10", "16:9", "21:9"};
static const char *const k_om_cap_name[4] = {"THE WINDOW'S", "16:10", "16:9", "21:9"};
static int om_onoff(const char *sec, const char *key, int def)   /* on/off, 1/0 */
{
    char v[16];
    GetPrivateProfileStringA(sec, key, def ? "on" : "off", v, sizeof v, g_ini);
    return !(lstrcmpiA(v, "off") == 0 || lstrcmpA(v, "0") == 0);
}
static int om_crt_on(void)
{
    char v[16];
    GetPrivateProfileStringA("glide", "CRT", "off", v, sizeof v, g_ini);
    return !(lstrcmpiA(v, "off") == 0 || lstrcmpA(v, "0") == 0);
}

/* what Auto means: in full screen the 4:3 part of the monitor, in a window 1280x960 (as glide2x.dll does it) */
static void om_auto_res(int windowed, int *w, int *h)
{
    int mw = GetSystemMetrics(SM_CXSCREEN), mh = GetSystemMetrics(SM_CYSCREEN);
    if (windowed || mw <= 0 || mh <= 0) { *w = 1280; *h = 960; return; }
    if (mw * 3 >= mh * 4) { *h = mh; *w = mh * 4 / 3; } else { *w = mw; *h = mw * 3 / 4; }
}

static int om_index_of(const char *const *list, int n, const char *v)
{
    int i;
    for (i = 0; i < n; i++) if (!lstrcmpiA(v, list[i])) return i;
    return -1;
}

static int om_set_exists(const char *set)
{
    char p[MAX_PATH];
    _snprintf(p, sizeof p, "rosters\\%s\\dbdata", set);   /* dir_exists adds the game folder */
    p[sizeof p - 1] = 0;
    return dir_exists(p);
}

static void pad_reload_live(void);         /* pad_input.inc: Deadzone and Stick */
static void detail_reload(void);           /* detail.inc: DistanceDetail, applied at the next match frame */
static void rumble_reload_strength(void);  /* rumble.inc: [input] Rumble */

/* the value text a row shows */
static void om_text(int set, char *b, int cap)
{
    char v[32];
    int i, w, h;
    b[0] = 0;
    switch (set) {
    case S_WINDOWED: _snprintf(b, cap, "%s", om_int("glide", "Windowed", 0) ? "WINDOW" : "FULL SCREEN"); break;
    case S_RES:
        w = om_int("glide", "Width", 0); h = om_int("glide", "Height", 0);
        if (w <= 0 || h <= 0) { om_auto_res(om_int("glide", "Windowed", 0), &w, &h); _snprintf(b, cap, "AUTO (%d X %d)", w, h); }
        else _snprintf(b, cap, "%d X %d", w, h);
        break;
    case S_CRT:
        om_str("glide", "CRT", "off", v, sizeof v);
        i = om_index_of(k_om_crt, 4, v);
        _snprintf(b, cap, "%s", i < 0 ? v : k_om_crt_name[i]);
        break;
    case S_OVERLAY: _snprintf(b, cap, "%s", om_int("glide", "Overlay", NBA99_DEBUG) ? "ON" : "OFF"); break;
    case S_ROSTERS:
        om_str("rosters", "Set", "", v, sizeof v);
        if (!om_set_exists("shipped") && !om_set_exists("patch")) _snprintf(b, cap, "NOT INSTALLED");
        else if (!lstrcmpiA(v, "shipped")) _snprintf(b, cap, "SHIPPED");
        else if (!lstrcmpiA(v, "patch")) _snprintf(b, cap, "EA V1.1");
        else if (!v[0]) _snprintf(b, cap, "THE GAME'S OWN");   /* no Set: the game's own DBDATA */
        else _snprintf(b, cap, "%s", v);                          /* typed by hand: shown as it is */
        break;
    case S_PADS: _snprintf(b, cap, "%s", om_int("input", "Gamepads", 1) ? "ON" : "OFF"); break;
    case S_DEADZONE: _snprintf(b, cap, "%d%%", om_int("input", "Deadzone", 20)); break;
    case S_STICK:
        om_str("input", "Stick", "auto", v, sizeof v);
        i = om_index_of(k_om_stick, 3, v);
        _snprintf(b, cap, "%s", i < 0 ? v : k_om_stick_name[i]);
        break;
    case S_RUMBLE:
        om_str("input", "Rumble", "medium", v, sizeof v);
        i = om_index_of(k_om_rumble, 4, v);
        if (i < 0 && !lstrcmpiA(v, "on")) i = 2;
        if (i >= 0) _snprintf(b, cap, "%s", k_om_rumble_name[i]); else _snprintf(b, cap, "%d%%", atoi(v));
        break;
    case S_LATENCY: _snprintf(b, cap, "%d MS", om_int("sound", "LatencyMs", 40)); break;
    case S_VOLUME: _snprintf(b, cap, "%d%%", om_int("sound", "Volume", 100)); break;
    case S_SKIPINTROS: _snprintf(b, cap, "%s", om_int("nba99", "SkipIntros", 1) ? "ON" : "OFF"); break;
    case S_MENUSLIDE: _snprintf(b, cap, "%s", om_int("glide", "FrontEndSlide", 1) ? "FULL WIDTH" : "4:3 AREA"); break;
    case S_SKIPLICENCE: _snprintf(b, cap, "%s", om_int("nba99", "SkipLicence", 1) ? "ON" : "OFF"); break;
    case S_MSAA:
        i = om_int("glide", "MSAA", 4);
        if (i <= 1) _snprintf(b, cap, "OFF"); else _snprintf(b, cap, "MSAA %dX", i);
        break;
    case S_A2C: _snprintf(b, cap, "%s", om_int("glide", "AlphaToCoverage", 0) ? "ON" : "OFF"); break;
    case S_SS:
        if (om_crt_on()) { _snprintf(b, cap, "OFF (CRT FILTER ON)"); break; }
        om_str("glide", "Supersampling", "1", v, sizeof v);
        i = om_index_of(k_om_ss, 5, v);
        _snprintf(b, cap, "%s", i < 0 ? "OFF" : k_om_ss_name[i]);
        break;
    case S_FILTER:
        om_str("glide", "Filter", "af16", v, sizeof v);
        i = om_index_of(k_om_filter, 8, v);
        _snprintf(b, cap, "%s", k_om_filter_name[i < 0 ? 7 : i]);
        break;
    case S_DDETAIL:
        om_str("nba99", "DistanceDetail", "full", v, sizeof v);
        i = om_index_of(k_om_dd, 3, v);
        if (i < 0) i = !lstrcmpA(v, "0") ? 2 : !lstrcmpA(v, "1") ? 1 : 0;
        _snprintf(b, cap, "%s", k_om_dd_name[i]);
        break;
    case S_REFLKEY:
        om_str("nba99", "ReflectionsKey", "fixed", v, sizeof v);
        _snprintf(b, cap, "%s", k_om_refl_name[!lstrcmpiA(v, "ea") ? 1 : 0]);
        break;
    case S_VSYNC: _snprintf(b, cap, "%s", om_int("glide", "VSync", 0) ? "ON" : "OFF"); break;
    case S_WIDE: _snprintf(b, cap, "%s", om_onoff("glide", "Widescreen", 1) ? "ON" : "OFF (4:3)"); break;
    case S_WIDECAP:
        om_str("glide", "WideCap", "21:9", v, sizeof v);
        i = om_index_of(k_om_cap, 4, v);
        _snprintf(b, cap, "%s", k_om_cap_name[i < 0 ? 0 : i]);
        break;
    case S_WIDEHUD:
        om_str("glide", "WideHud", "edges", v, sizeof v);
        _snprintf(b, cap, "%s", !lstrcmpiA(v, "centre") || !lstrcmpiA(v, "center") ? "CENTRE" : "SCREEN EDGES");
        break;
    }
    b[cap - 1] = 0;
}

/* a click on a row: the next value, written at once */
static void om_next(int set)
{
    char v[32];
    int i, w, h;
    switch (set) {
    case S_WINDOWED: om_set_int("glide", "Windowed", !om_int("glide", "Windowed", 0)); break;
    case S_RES: {
        int windowed = om_int("glide", "Windowed", 0), mh = GetSystemMetrics(SM_CYSCREEN), k, n;
        w = om_int("glide", "Width", 0); h = om_int("glide", "Height", 0);
        for (i = 0; i < OM_NRES && k_om_res[i][1] <= (w > 0 && h > 0 ? h : -1); i++) {}
        if (w <= 0 || h <= 0) i = 1;                 /* Auto -> the first size */
        for (n = 0; n < OM_NRES; n++, i++) {         /* in a window, sizes taller than the screen are skipped */
            k = i % OM_NRES;
            if (!k || !windowed || mh <= 0 || k_om_res[k][1] <= mh) break;
        }
        k = i % OM_NRES;
        om_set_int("glide", "Width", k_om_res[k][0]);
        om_set_int("glide", "Height", k_om_res[k][1]);
        break;
    }
    case S_CRT:
        om_str("glide", "CRT", "off", v, sizeof v);
        i = om_index_of(k_om_crt, 4, v);
        om_ini_set("glide", "CRT", k_om_crt[(i + 1) % 4]);
        break;
    case S_OVERLAY: om_set_int("glide", "Overlay", !om_int("glide", "Overlay", NBA99_DEBUG)); break;
    case S_ROSTERS: {
        int sh = om_set_exists("shipped"), pa = om_set_exists("patch");
        om_str("rosters", "Set", "", v, sizeof v);
        if (!sh && !pa) return;                      /* an install without roster sets: nothing to choose */
        if (!lstrcmpiA(v, "shipped") && pa) om_ini_set("rosters", "Set", "patch");
        else if (!lstrcmpiA(v, "patch") && sh) om_ini_set("rosters", "Set", "shipped");
        else om_ini_set("rosters", "Set", sh ? "shipped" : "patch");
        break;
    }
    case S_PADS: om_set_int("input", "Gamepads", !om_int("input", "Gamepads", 1)); break;
    case S_DEADZONE:
        om_set_int("input", "Deadzone", om_next_in(k_om_deadzone, 5, om_int("input", "Deadzone", 20)));
        if (g_pad_on) pad_reload_live();
        break;
    case S_STICK:
        om_str("input", "Stick", "auto", v, sizeof v);
        i = om_index_of(k_om_stick, 3, v);
        om_ini_set("input", "Stick", k_om_stick[(i + 1) % 3]);
        if (g_pad_on) pad_reload_live();
        break;
    case S_RUMBLE:
        om_str("input", "Rumble", "medium", v, sizeof v);
        i = om_index_of(k_om_rumble, 4, v);
        if (i < 0 && !lstrcmpiA(v, "on")) i = 2;
        if (i < 0) i = 0;                            /* a percent typed by hand goes on to Low */
        om_ini_set("input", "Rumble", k_om_rumble[(i + 1) % 4]);
        if (g_pad_on) { rumble_reload_strength(); LOG("rumble: strength now %d%%", g_rumble_pct); }
        break;
    case S_LATENCY: om_set_int("sound", "LatencyMs", om_next_in(k_om_latency, 4, om_int("sound", "LatencyMs", 40))); break;
    case S_VOLUME: om_set_int("sound", "Volume", om_next_in(k_om_volume, 10, om_int("sound", "Volume", 100))); break;
    case S_SKIPINTROS: om_set_int("nba99", "SkipIntros", !om_int("nba99", "SkipIntros", 1)); break;
    case S_MENUSLIDE: om_set_int("glide", "FrontEndSlide", !om_int("glide", "FrontEndSlide", 1)); break;
    case S_SKIPLICENCE: om_set_int("nba99", "SkipLicence", !om_int("nba99", "SkipLicence", 1)); break;
    case S_MSAA: {
        int m = om_int("glide", "MSAA", 4);
        om_set_int("glide", "MSAA", m <= 1 ? 2 : m < 4 ? 4 : m < 8 ? 8 : 0);
        break;
    }
    case S_A2C: om_set_int("glide", "AlphaToCoverage", !om_int("glide", "AlphaToCoverage", 0)); break;
    case S_SS:
        if (om_crt_on()) return;                     /* supersampling is not used with the CRT filter */
        om_str("glide", "Supersampling", "1", v, sizeof v);
        i = om_index_of(k_om_ss, 5, v);
        om_ini_set("glide", "Supersampling", k_om_ss[(i + 1) % 5]);
        break;
    case S_FILTER:
        om_str("glide", "Filter", "af16", v, sizeof v);
        i = om_index_of(k_om_filter, 8, v);
        om_ini_set("glide", "Filter", k_om_filter[(i < 0 ? 7 : i + 1) % 8]);
        break;
    case S_DDETAIL:
        om_str("nba99", "DistanceDetail", "full", v, sizeof v);
        i = om_index_of(k_om_dd, 3, v);
        if (i < 0) i = !lstrcmpA(v, "0") ? 2 : !lstrcmpA(v, "1") ? 1 : 0;
        om_ini_set("nba99", "DistanceDetail", k_om_dd[(i + 1) % 3]);
        detail_reload();
        break;
    case S_REFLKEY:
        om_str("nba99", "ReflectionsKey", "fixed", v, sizeof v);
        om_ini_set("nba99", "ReflectionsKey", !lstrcmpiA(v, "ea") ? "fixed" : "ea");
        break;
    case S_VSYNC: om_set_int("glide", "VSync", !om_int("glide", "VSync", 0)); break;
    case S_WIDE: om_ini_set("glide", "Widescreen", om_onoff("glide", "Widescreen", 1) ? "off" : "on"); break;
    case S_WIDECAP:
        om_str("glide", "WideCap", "21:9", v, sizeof v);
        i = om_index_of(k_om_cap, 4, v);
        om_ini_set("glide", "WideCap", k_om_cap[(i < 0 ? 0 : i + 1) % 4]);
        break;
    case S_WIDEHUD:
        om_str("glide", "WideHud", "edges", v, sizeof v);
        om_ini_set("glide", "WideHud", !lstrcmpiA(v, "centre") || !lstrcmpiA(v, "center") ? "edges" : "centre");
        break;
    }
}

/* each restart setting's text when the game started */
static char g_om_start[S_COUNT][40];
static void om_restart_snapshot(void)
{
    int i;
    for (i = 0; i < S_COUNT; i++) if (k_om_restart[i]) om_text(i, g_om_start[i], sizeof g_om_start[i]);
}

/* ---------------------------------------------------------------- the pages */

#define OM_MAXROWS 10
#define OM_MAXNOTES 4
typedef struct { const char *label; int set; } om_row;
typedef struct {
    const char *title;
    om_row rows[OM_MAXROWS];
    const char *notes[OM_MAXNOTES];
} om_page;
enum { P_ROOT, P_DISPLAY, P_VISUALS, P_ROSTERS, P_CONTROLS, P_SOUND, P_UI, P_RESTART, P_COUNT };
#define OM_NPAGEBUTTONS (P_UI - P_ROOT)   /* the first page's buttons: Display to User Interface */
static const char *const k_om_root_buttons[OM_NPAGEBUTTONS] = {"DISPLAY", "VISUALS", "ROSTERS", "CONTROLS", "SOUND",
                                                               "USER INTERFACE"};
#define OM_NOTE_RESTART "* TAKES EFFECT WHEN THE GAME STARTS AGAIN."
static const om_page k_om_pages[P_COUNT] = {
    { "ENHANCED OPTIONS", {}, {"NBA LIVE 99 FIX " NBA99_VERSION} },
    { "DISPLAY", { {"DISPLAY MODE *", S_WINDOWED}, {"RESOLUTION *", S_RES}, {"CRT FILTER *", S_CRT},
                   {"FRAME RATE OVERLAY *", S_OVERLAY} },
      {OM_NOTE_RESTART, "CTRL+F11 SHOWS OR HIDES THE OVERLAY AT ANY TIME."} },
    { "VISUALS", { {"ANTI-ALIASING *", S_MSAA}, {"ALPHA TO COVERAGE *", S_A2C}, {"SUPERSAMPLING *", S_SS},
                   {"TEXTURE FILTERING *", S_FILTER}, {"DISTANCE DETAIL", S_DDETAIL}, {"MENU REFLECTIONS ROW *", S_REFLKEY},
                   {"VSYNC *", S_VSYNC}, {"WIDESCREEN *", S_WIDE}, {"WIDESCREEN UP TO *", S_WIDECAP},
                   {"MATCH HUD *", S_WIDEHUD} },
      {"* AT THE NEXT START. DISTANCE DETAIL APPLIES AT ONCE."} },
    { "ROSTERS", { {"ROSTER SET *", S_ROSTERS} },
      {"SHIPPED: THE DISC'S ROSTERS, WITH MICHAEL JORDAN. EA V1.1: THE PATCH'S",
       "ROSTERS, WITH THE 1998 ROOKIES. EACH SET KEEPS ITS OWN CURRENT ROSTERS;",
       "SAVED SEASONS, PLAYOFFS AND ROSTERS ARE SHARED.", OM_NOTE_RESTART} },   /* RC 4: own line (ran off the box) */
    { "CONTROLS", { {"GAMEPADS *", S_PADS}, {"DEAD ZONE", S_DEADZONE}, {"STICK", S_STICK}, {"RUMBLE", S_RUMBLE} },
      {OM_NOTE_RESTART, "DEAD ZONE, STICK AND RUMBLE APPLY AT ONCE."} },
    { "SOUND", { {"AUDIO LATENCY *", S_LATENCY}, {"VOLUME *", S_VOLUME} },
      {OM_NOTE_RESTART, "THE GAME'S OWN VOLUMES ARE ON ITS OPTIONS SCREEN."} },
    { "USER INTERFACE", { {"SKIP INTRO MOVIES", S_SKIPINTROS}, {"SKIP LICENCE SCREEN", S_SKIPLICENCE},
                          {"MENU SLIDES *", S_MENUSLIDE} },
      {"THE SKIPS APPLY THE NEXT TIME THE GAME STARTS.",
       "MENU SLIDES: PANELS SLIDE IN FROM THE SCREEN EDGE ON A WIDE SCREEN.", OM_NOTE_RESTART} },
    /* the restart question, as one of our pages: the game's own pop-up cannot open over a pop-up */
    { "RESTART", {}, {"RESTART NOW TO APPLY", "THE CHANGES?",
                      "TICK: RESTART NOW.  CROSS: LATER (THEY APPLY AT THE NEXT START)."} },
};

/* item ids: Layman sorts by IDENT, so every IDENT is I<nn> and the id is nn (creation order) */
#define OM_I_TITLE 0
#define OM_I_LINE  1
#define OM_I_BACK  2
#define OM_I_DONE  3
#define OM_I_FIRST 4                  /* root: buttons from here; pages: label, value per row, then notes */

static int om_nrows(int p)
{
    int n = 0;
    if (p == P_ROOT) return OM_NPAGEBUTTONS;
    while (n < OM_MAXROWS && k_om_pages[p].rows[n].label) n++;
    return n;
}
static int om_nnotes(int p)
{
    int n = 0;
    while (n < OM_MAXNOTES && k_om_pages[p].notes[n]) n++;
    return n;
}
static int om_note_id(int p, int k) { return OM_I_FIRST + (p == P_ROOT ? om_nrows(p) : 2 * om_nrows(p)) + k; }

/* our layout file for one page (our own items and text; the game's fonts, colours and pop-up frame by name) */
#define OM_W 531
#define OM_H 264
static int om_write_page_lay(int p)
{
    static char buf[16384];
    char path[MAX_PATH];
    int len = 0, n = 0, i, nr = om_nrows(p), nn = om_nnotes(p);
#define ADD(...) (len += _snprintf(buf + len, sizeof buf - len, __VA_ARGS__))
#define TEXTITEM(x, y, w, h, style, font, col, fill)                                                                 \
    ADD("[item%d]\r\nobjecttype=2\r\nnbatype=1\r\nIDENT=\"I%02d\"\r\nxpos=%d\r\nypos=%d\r\nwidth=%d\r\nheight=%d\r\n"    \
        "style=%d\r\ntext=\"\"\r\nfont=\"%s\"\r\ncolour=\"%s\"\r\nborder_colour=\"COLOUR_DEF_WHITE\"\r\n"                \
        "fill_colour=\"%s\"\r\nhilite_colour=\"COLOUR_DEF_YELLOW\"\r\nSHAPE_vpath=\"\"\r\nSHAPE_file=\"\"\r\n"            \
        "SHAPE_startID=0\r\n\r\n", n + 1, n, x, y, w, h, style, font, col, fill), n++
#define BUTTONITEM(x, y, w, h, style)                                                                                \
    ADD("[item%d]\r\nobjecttype=1\r\nnbatype=2\r\nIDENT=\"I%02d\"\r\nxpos=%d\r\nypos=%d\r\nwidth=%d\r\nheight=%d\r\n"    \
        "style=%d\r\ntext=\"\"\r\nfont=\"FONT_BUTTON_REGULAR\"\r\nRadioGroup=0\r\nuse_custom_shape=0\r\n"               \
        "SHAPE_vpath_up=\"\"\r\nSHAPE_file_up=\"\"\r\nSHAPE_startID_up=0\r\nSHAPE_vpath_dn=\"\"\r\nSHAPE_file_dn=\"\"\r\n"  \
        "SHAPE_startID_dn=0\r\nSHAPE_vpath_hl=\"\"\r\nSHAPE_file_hl=\"\"\r\nSHAPE_startID_hl=0\r\n\r\n",                  \
        n + 1, n, x, y, w, h, style), n++
    int total = OM_I_FIRST + (p == P_ROOT ? nr : 2 * nr) + nn;
    ADD("\r\n[item0]\r\nobjecttype=0\r\nobjectname=\"\"\r\nxpos=-1\r\nypos=-1\r\nwidth=%d\r\nheight=%d\r\nstyle=133122\r\n"
        "LocalCSV_file=\"options.csv\"\r\nSHAPE_vpath=\"febgs\"\r\nSHAPE_file=\"1gameset.fsh\"\r\n"
        "resource_header=\"SOURCE\\nba99op.hl\"\r\nnumber_items=%d\r\n\r\n", OM_W, OM_H, total);
    TEXTITEM(15, 14, 400, 12, 257, "FONT_STAT_TITLE_MEDIUM", "COLOUR_DEF_CYAN", "COLOUR_DEF_WHITE");   /* I00 title */
    ADD("[item%d]\r\nobjecttype=10\r\nnbatype=8\r\nIDENT=\"I%02d\"\r\nxpos=15\r\nypos=31\r\nwidth=300\r\nheight=3\r\n"
        "style=1\r\ncolour=\"COLOUR_DEF_RED\"\r\nborder_colour=\"COLOUR_DEF_WHITE\"\r\nsize=3\r\n\r\n", n + 1, n); n++;  /* I01 */
    BUTTONITEM(8, 223, 30, 35, 163841);        /* I02 back arrow */
    BUTTONITEM(484, 222, 30, 35, 147457);      /* I03 tick */
    if (p == P_ROOT) {
        for (i = 0; i < nr; i++) BUTTONITEM(165, 46 + 26 * i, 200, 24, 513);
    } else if (nr > 6) {   /* 0.7.0: a long page (Visuals): closer rows, notes between the back arrow and the tick */
        for (i = 0; i < nr; i++) {
            TEXTITEM(30, 46 + 19 * i, 260, 11, 8449, "FONT_STAT_LARGE", "COLOUR_DEF_WHITE", "COLOUR_DEF_WHITE");
            TEXTITEM(300, 43 + 19 * i, 200, 18, 8220, "FONT_STAT_LARGE", "COLOUR_DEF_WHITE", "COLOUR_DEF_BLACK");
        }
    } else {
        for (i = 0; i < nr; i++) {
            TEXTITEM(30, 55 + 28 * i, 260, 11, 8449, "FONT_STAT_LARGE", "COLOUR_DEF_WHITE", "COLOUR_DEF_WHITE");
            TEXTITEM(300, 52 + 28 * i, 200, 18, 8220, "FONT_STAT_LARGE", "COLOUR_DEF_WHITE", "COLOUR_DEF_BLACK");
        }
    }
    for (i = 0; i < nn; i++) {
        if (p == P_RESTART && i < 2)                 /* the question: large, centred, as the game's pop-up lines */
            TEXTITEM(13, 75 + 34 * i, 505, 25, 4, "FONT_STAT_TITLE_LARGE", "COLOUR_DEF_WHITE", "COLOUR_DEF_WHITE");
        else if (nr > 6)
            TEXTITEM(45, 240 + 14 * i, 420, 12, 257, "FONT_STAT_SMALL", "COLOUR_DEF_LIGHTGREY", "COLOUR_DEF_WHITE");
        else
            TEXTITEM(30, p == P_RESTART ? 172 : (p == P_ROOT ? 205 : nn > 3 ? 158 : 172) + 14 * i, 470, 12,
                     257, "FONT_STAT_SMALL", "COLOUR_DEF_LIGHTGREY", "COLOUR_DEF_WHITE");
    }
#undef ADD
#undef TEXTITEM
#undef BUTTONITEM
    if (len >= (int)sizeof buf - 1 || n != total) return 0;
    _snprintf(path, sizeof path, "%s\\NBA99OP%d.LAY", g_om_dir, p);
    path[sizeof path - 1] = 0;
    return om_write_all(path, buf, (DWORD)len);
}

/* the main menu with our button: the disc's own gsetup.lay only */
static int om_write_gsetup_lay(void)
{
    static const struct { const char *ident; int x; } k_move[3] = { {"RULES", 53}, {"OPTIONS", 193}, {"DETAILS", 333} };
    char path[MAX_PATH], hex[65], *d, *out, *p, *q;
    DWORD n = 0;
    s256_ctx c;
    int i, len;
    _snprintf(path, sizeof path, "%sART\\FRONTEND\\LAYOUT\\LAYOUTE\\GSETUP.LAY", g_exe_dir);
    path[sizeof path - 1] = 0;
    d = om_read_all(path, &n);
    if (!d) { LOG("options menu: %s not readable; no Enhanced Options button", path); return 0; }
    s256_init(&c); s256_update(&c, (const unsigned char *)d, n); s256_final(&c, hex);
    if (n != OM_GSETUP_SIZE || strcmp(hex, k_om_gsetup_sha)) {
        LOG("options menu: gsetup.lay is not the disc's own (%lu bytes); left as it is, no Enhanced Options button",
            (unsigned long)n);
        HeapFree(GetProcessHeap(), 0, d);
        return 0;
    }
    out = (char *)HeapAlloc(GetProcessHeap(), 0, n + 2048);
    if (!out) { HeapFree(GetProcessHeap(), 0, d); return 0; }
    memcpy(out, d, n + 1);
    HeapFree(GetProcessHeap(), 0, d);
    len = (int)n;
    /* RULES, OPTIONS and DETAILS move left, at the same y (the file has each IDENT once, xpos two lines on) */
    for (i = 0; i < 3; i++) {
        char key[32], val[16];
        _snprintf(key, sizeof key, "IDENT=\"%s\"", k_move[i].ident);
        if (!(p = strstr(out, key)) || !(p = strstr(p, "xpos=")) || !(q = strstr(p, "\r\n"))) { len = 0; break; }
        _snprintf(val, sizeof val, "xpos=%d", k_move[i].x);
        memmove(p + strlen(val), q, len - (q - out) + 1);
        memcpy(p, val, strlen(val));
        len = (int)strlen(out);
    }
    if (len && (p = strstr(out, "number_items=22\r\n"))) {
        p[14] = '3';                                  /* 22 -> 23 */
        while (len > 0 && (out[len - 1] == '\r' || out[len - 1] == '\n')) len--;
        len += _snprintf(out + len, 2048 - 64,
            "\r\n\r\n[item23]\r\nobjecttype=1\r\nnbatype=2\r\nIDENT=\"ZNBA99OPT\"\r\nxpos=473\r\nypos=381\r\nwidth=113\r\n"
            "height=23\r\nstyle=513\r\ntext=\"\"\r\nfont=\"FONT_BUTTON_REGULAR\"\r\nRadioGroup=0\r\nuse_custom_shape=0\r\n"
            "SHAPE_vpath_up=\"\"\r\nSHAPE_file_up=\"\"\r\nSHAPE_startID_up=0\r\nSHAPE_vpath_dn=\"\"\r\nSHAPE_file_dn=\"\"\r\n"
            "SHAPE_startID_dn=0\r\nSHAPE_vpath_hl=\"\"\r\nSHAPE_file_hl=\"\"\r\nSHAPE_startID_hl=0\r\n");
    } else len = 0;
    if (!len) { LOG("options menu: gsetup.lay not as expected; no Enhanced Options button"); HeapFree(GetProcessHeap(), 0, out); return 0; }
    _snprintf(path, sizeof path, "%s\\GSETUP.LAY", g_om_dir);
    path[sizeof path - 1] = 0;
    i = om_write_all(path, out, (DWORD)len);
    HeapFree(GetProcessHeap(), 0, out);
    return i;
}

/* the game asks for a layout by name: ours are served from g_om_dir */
static int om_redirect(const char *name, char *out, size_t cap)
{
    const char *b, *s;
    if (!g_om_on || !name) return 0;
    for (b = s = name; *s; s++) if (*s == '\\' || *s == '/' || *s == ':') b = s + 1;
    if (!_stricmp(b, "GSETUP.LAY") || (!_strnicmp(b, "NBA99OP", 7) && strlen(b) == 12 && !_stricmp(b + 8, ".LAY"))) {
        _snprintf(out, cap, "%s\\%s", g_om_dir, b);
        out[cap - 1] = 0;
        return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- running the pages */

static uint32_t g_om_lay;               /* the open page's layout */
static int g_om_page = -1;              /* the open page */
static int g_om_next;                   /* after the page closes: a page, OM_TO_MENU or OM_TO_RESTART */
#define OM_TO_MENU (-1)
#define OM_TO_RESTART (-2)
static char g_om_val[OM_MAXROWS][40];   /* the value texts shown (the controls keep pointers to them) */
static const char k_om_empty[] = "";

static void om_page_open(int p);
static void om_leave(int next);

/* restart settings on page p that now differ from the ones the game started with */
static int om_restart_pending(int p)
{
    int i, nr = p == P_ROOT ? 0 : om_nrows(p);
    char t[40];
    for (i = 0; i < nr; i++) {
        int s = k_om_pages[p].rows[i].set;
        if (!k_om_restart[s]) continue;
        om_text(s, t, sizeof t);
        if (strcmp(t, g_om_start[s])) return 1;
    }
    return 0;
}

static void om_back(void)
{
    if (g_om_page == P_ROOT) { om_leave(OM_TO_MENU); return; }
    if (g_om_page != P_RESTART && g_om_can_restart && om_restart_pending(g_om_page)) {
        LOG("options menu: restart settings changed on page %d; asking", g_om_page);
        om_leave(P_RESTART);
        return;
    }
    if (g_om_page == P_RESTART) LOG("options menu: restart question answered later");
    om_leave(P_ROOT);
}

/* buttons: the back arrow, the tick, and the first page's page buttons */
WCB(om_button, om_c_button)
extern "C" uint32_t __cdecl om_c_button(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    int id;
    (void)ebx; (void)ecx;
    if (edx != OM_MSG_CLICK) return 0;
    id = *(volatile int *)(uintptr_t)(eax + 0x28);
    if (g_om_page == P_RESTART && id == OM_I_DONE) { LOG("options menu: restart question answered now"); om_leave(OM_TO_RESTART); }
    else if (id == OM_I_BACK || id == OM_I_DONE) om_back();
    else if (g_om_page == P_ROOT && id >= OM_I_FIRST && id < OM_I_FIRST + OM_NPAGEBUTTONS) om_leave(P_DISPLAY + id - OM_I_FIRST);
    return 0;
}

/* a click on a row's label or value */
WCB(om_rowclick, om_c_rowclick)
extern "C" uint32_t __cdecl om_c_rowclick(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    int id, r, s;
    (void)ebx; (void)ecx;
    if (edx != OM_MSG_TEXTDOWN || g_om_page <= P_ROOT) return 0;
    id = *(volatile int *)(uintptr_t)(eax + 0x24);
    r = (id - OM_I_FIRST) / 2;
    if (id < OM_I_FIRST || r >= om_nrows(g_om_page)) return 0;
    s = k_om_pages[g_om_page].rows[r].set;
    om_next(s);
    om_text(s, g_om_val[r], sizeof g_om_val[r]);
    wcall(OM_LAY_SETTEXT, g_om_lay, (uint32_t)(OM_I_FIRST + 2 * r + 1), (uint32_t)(uintptr_t)g_om_val[r], 0);
    return 0;
}

/* Esc */
WCB(om_monitor, om_c_monitor)
extern "C" uint32_t __cdecl om_c_monitor(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    (void)eax; (void)ebx; (void)ecx;
    if (edx == OM_MSG_BACK) om_back();
    return 0;
}

WCB(om_enter, om_c_enter)
extern "C" uint32_t __cdecl om_c_enter(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    (void)eax; (void)edx; (void)ebx; (void)ecx;
    wcall(OM_LAY_ENABLE, g_om_lay, 0, 0, 0);
    wcall(OM_SETMSGMON, WFN(om_monitor), 0, 0, 0);
    return 0;
}

/* a page has closed: open the next one, or go back to the main menu, or quit for the restart */
static int om_write_restart_request(void);
WCB(om_exit, om_c_exit)
extern "C" uint32_t __cdecl om_c_exit(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    (void)eax; (void)edx; (void)ebx; (void)ecx;
    wcall(OM_SETMSGMON, 0, 0, 0, 0);
    if (g_om_lay) wcall(OM_LAY_PURGE, g_om_lay, 0, 0, 0);
    g_om_lay = 0;
    if (g_om_next >= 0) { om_page_open(g_om_next); return 0; }
    g_om_page = -1;
    wcall(OM_POPUPEXIT, 0, 0, 0, 0);
    if (g_om_next == OM_TO_RESTART && om_write_restart_request()) {
        LOG("options menu: quitting for the restart (as Exit Game)");
        wcall(OM_GSETUP_EXIT, 0, 0, 0, 0);
        return 0;
    }
    LOG("options menu: closed");
    wcall(OM_SETFESTATE, wcall(OM_GETPREV, 0, 0, 0, 0), 0, 0, 0);
    return 0;
}

static void om_leave(int next)
{
    g_om_next = next;
    wcall(OM_SETMSGMON, 0, 0, 0, 0);
    if (g_om_lay) wcall(OM_LAY_DISABLE, g_om_lay, 0, 0, 0);
    wcall(OM_SCREENEXIT, WFN(om_exit), 6, 9, 4);
}

static void om_text_item(int id, const char *text, uint32_t click)
{
    nba99_wcall(OM_LAY_TEXT, g_om_lay, (uint32_t)id, (uint32_t)(uintptr_t)text, 0, 2, 0, click);
}
static void om_button_item(int id, const char *text)
{
    nba99_wcall(OM_LAY_BUTTON, g_om_lay, (uint32_t)id, (uint32_t)(uintptr_t)text, WFN(om_button), 1, 0, 0);
}

static void om_page_open(int p)
{
    char name[16];
    int i, nr = om_nrows(p), nn = om_nnotes(p);
    _snprintf(name, sizeof name, "nba99op%d.lay", p);
    name[sizeof name - 1] = 0;
    g_om_page = p;
    g_om_lay = wcall(OM_LAY_LOAD, (uint32_t)(uintptr_t)name, 4, 0, 0);
    LOG("options menu: page %d (%s), layout %s", p, k_om_pages[p].title, g_om_lay ? "loaded" : "NOT loaded");
    om_text_item(OM_I_TITLE, k_om_pages[p].title, 0);
    wcall(OM_LAY_LINE, g_om_lay, OM_I_LINE, 0, 0);
    om_button_item(OM_I_BACK, k_om_empty);
    om_button_item(OM_I_DONE, k_om_empty);
    if (p == P_ROOT) {
        for (i = 0; i < nr; i++) om_button_item(OM_I_FIRST + i, k_om_root_buttons[i]);
    } else {
        for (i = 0; i < nr; i++) {
            om_text(k_om_pages[p].rows[i].set, g_om_val[i], sizeof g_om_val[i]);
            om_text_item(OM_I_FIRST + 2 * i, k_om_pages[p].rows[i].label, WFN(om_rowclick));
            om_text_item(OM_I_FIRST + 2 * i + 1, g_om_val[i], WFN(om_rowclick));
        }
    }
    for (i = 0; i < nn; i++) om_text_item(om_note_id(p, i), k_om_pages[p].notes[i], 0);
    wcall(OM_LAY_DISABLE, g_om_lay, 0, 0, 0);
    wcall(OM_SCREENENTER, WFN(om_enter), 0, 4, 4);
}

/* state 0x5B: from mainloop_initstate */
extern "C" void __cdecl om_enter_state(void) __asm__("nba99_om_enter_state");
extern "C" void __cdecl om_enter_state(void)
{
    LOG("options menu: opened");
    om_page_open(P_ROOT);
}

/* our button on the main menu */
WCB(om_mainbutton, om_c_mainbutton)
extern "C" uint32_t __cdecl om_c_mainbutton(uint32_t eax, uint32_t edx, uint32_t ebx, uint32_t ecx)
{
    (void)eax; (void)ebx; (void)ecx;
    if (edx != OM_MSG_CLICK || wcall(OM_GETFESTATE, 0, 0, 0, 0) != 4) return 0;
    wcall(OM_POPUPENTER, 0, 0, 0, 0);
    wcall(OM_SETFESTATE, OM_STATE, 0, 0, 0);
    return 0;
}

static const char k_om_button_text[] = "ENHANCED";
extern "C" void __cdecl om_add_button(void) __asm__("nba99_om_add_button");
extern "C" void __cdecl om_add_button(void)
{
    nba99_wcall(OM_LAY_BUTTON, *OM_GSETUP_LAY, OM_GSETUP_ID, (uint32_t)(uintptr_t)k_om_button_text, WFN(om_mainbutton), 1, 0, 0);
    LOG("options menu: Enhanced Options button added to the main menu");
}

/* pre_init_gamesetup's call for DETAILS comes here: that call, then ours */
uint32_t g_om_btn_fn __asm__("nba99_om_btn_fn") = OM_LAY_BUTTON;
uint32_t g_om_btn_ret __asm__("nba99_om_btn_ret");
__asm__(".text\n"
        "nba99_om_btn_thunk:\n"
        "  popl nba99_om_btn_ret\n"           /* the button's stack argument is now on top */
        "  call *nba99_om_btn_fn\n"           /* EA's Layman_CreateButton (removes its argument) */
        "  pushal\n"
        "  call nba99_om_add_button\n"
        "  popal\n"
        "  jmp *nba99_om_btn_ret\n");
extern "C" void om_btn_thunk(void) __asm__("nba99_om_btn_thunk");

/* mainloop_initstate's range check comes here: our state, or on to the game's table */
uint32_t g_om_va_table __asm__("nba99_om_va_table") = OM_STATE_TABLE;
uint32_t g_om_va_done __asm__("nba99_om_va_done") = OM_STATE_DONE;
__asm__(".text\n"
        "nba99_om_state_thunk:\n"
        "  cmpl $0x5B, %eax\n"
        "  jne 1f\n"
        "  pushal\n"
        "  call nba99_om_enter_state\n"
        "  popal\n"
        "  jmp *nba99_om_va_done\n"
        "1:\n"
        "  cmpl $0x5A, %eax\n"
        "  ja 2f\n"
        "  jmp *nba99_om_va_table\n"
        "2:\n"
        "  jmp *nba99_om_va_done\n");
extern "C" void om_state_thunk(void) __asm__("nba99_om_state_thunk");

/* ---------------------------------------------------------------- restart request */

static void om_restart_marker(char *out, size_t cap, DWORD pid)
{
    char tmp[MAX_PATH];
    GetTempPathA(sizeof tmp, tmp);
    _snprintf(out, cap, "%sNBALive99\\restart_%lu.req", tmp, (unsigned long)pid);
    out[cap - 1] = 0;
}

static int om_write_restart_request(void)
{
    char p[MAX_PATH];
    om_restart_marker(p, sizeof p, GetCurrentProcessId());
    if (!om_write_all(p, "restart\r\n", 9)) { LOG("options menu: could not write %s; no restart", p); return 0; }
    LOG("options menu: restart requested (%s)", p);
    return 1;
}

/* ---------------------------------------------------------------- setup */

static void optmenu_setup(void)
{
    char tmp[MAX_PATH];
    uint8_t expect_btn[5], with_btn[5], expect_st[9], with_st[9];
    int32_t rel;
    uint32_t h = 2166136261u;
    const char *s;
    int p, ok = 1;
    if (!ini_int("OptionsMenu", 1)) { LOG("options menu: off (OptionsMenu=0)"); return; }
    if (!g_is_v11) { LOG("options menu: not the v1.1 exe; off"); return; }
    {
        char e[8];
        g_om_can_restart = GetEnvironmentVariableA("NBA99_RESTART_OK", e, sizeof e) > 0;
    }
    /* our files: %TEMP%\NBALive99\<hash of the game folder>\menu (beside the generated install.dat) */
    for (s = g_exe_dir; *s; s++) { h ^= (uint8_t)toupper((unsigned char)*s); h *= 16777619u; }
    GetTempPathA(sizeof tmp, tmp);
    _snprintf(g_om_dir, sizeof g_om_dir, "%sNBALive99", tmp);
    CreateDirectoryA(g_om_dir, NULL);
    _snprintf(g_om_dir, sizeof g_om_dir, "%sNBALive99\\%08lX", tmp, (unsigned long)h);
    CreateDirectoryA(g_om_dir, NULL);
    strncat(g_om_dir, "\\menu", sizeof g_om_dir - strlen(g_om_dir) - 1);
    CreateDirectoryA(g_om_dir, NULL);
    if (!om_write_gsetup_lay()) return;
    for (p = 0; p < P_COUNT; p++) if (!om_write_page_lay(p)) ok = 0;
    if (!ok) { LOG("options menu: our page layouts could not be written to %s; off", g_om_dir); return; }

    /* the DETAILS button call */
    rel = (int32_t)(OM_LAY_BUTTON - (OM_BTN_SITE + 5));
    expect_btn[0] = 0xE8; memcpy(expect_btn + 1, &rel, 4);
    rel = (int32_t)((uintptr_t)om_btn_thunk - (OM_BTN_SITE + 5));
    with_btn[0] = 0xE8; memcpy(with_btn + 1, &rel, 4);
    /* cmp eax, 0x5A; ja OM_STATE_DONE */
    expect_st[0] = 0x83; expect_st[1] = 0xF8; expect_st[2] = 0x5A; expect_st[3] = 0x0F; expect_st[4] = 0x87;
    rel = (int32_t)(OM_STATE_DONE - (OM_STATE_SITE + 9));
    memcpy(expect_st + 5, &rel, 4);
    rel = (int32_t)((uintptr_t)om_state_thunk - (OM_STATE_SITE + 5));
    with_st[0] = 0xE9; memcpy(with_st + 1, &rel, 4);
    memset(with_st + 5, 0x90, 4);
    if (memcmp((const void *)(uintptr_t)OM_BTN_SITE, expect_btn, 5) ||
        memcmp((const void *)(uintptr_t)OM_STATE_SITE, expect_st, 9)) {
        LOG("options menu: the game's code is not as expected; off");
        return;
    }
    om_restart_snapshot();
    g_om_on = 1;       /* before the patches: the layouts are served from here on */
    patch_code(OM_STATE_SITE, expect_st, with_st, 9);
    patch_code(OM_BTN_SITE, expect_btn, with_btn, 5);
    LOG("options menu: on (layouts in %s; restart question %s)", g_om_dir,
        g_om_can_restart ? "on" : "off: the game was not started by our launcher");
}

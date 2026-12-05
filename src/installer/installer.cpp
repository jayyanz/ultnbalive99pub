/*
 * NBALive99Setup.exe - the portable installer for NBA Live 99 with our fixes (0.5.0).
 *
 * One plain window: the NBA Live 99 disc or image, EA's v1.1 patch, the folder to install to,
 * and the roster set to start with. The work itself is in inst_engine.inc (shared with the
 * cloud test); this file is the window and a worker thread. Everything we install is built into
 * the exe, so it needs nothing next to it: RCDATA 101, 102 and 104 are the roster data files (from
 * src/nba99db), 103 the list of our release files (one name per line), and 200 + n the file on
 * line n of that list. build.sh makes them.
 *
 * Portable: nothing is written to the registry or outside the chosen folder (the log is
 * <folder>\logs\install.log). Run it again on an install to repair it: game files and the
 * roster sets' starting tables are rebuilt; saves, working tables and settings are kept.
 *
 * Windows calls are ones Windows 95/98 already had: kernel32, user32, gdi32, comdlg32
 * (GetOpenFileNameA), shell32 (SHBrowseForFolderA), ole32 (OleInitialize, CoTaskMemFree) and comctl32
 * (the progress bar). A manifest (installer.manifest) makes it run as the user: without it Windows
 * runs any "setup" exe as administrator, which hides the user's mapped network drives.
 */
#define WIN32_LEAN_AND_MEAN
#include "nba99_cxx.h"
#include <windows.h>
#include <ole2.h>
#include <commdlg.h>
#include <cderr.h>
#include <shlobj.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>
#include "nba99_build.h"

NBA99_C_BEGIN
#include "sha256.inc"
#include "viv.inc"
#include "inflate.inc"
#include "zipread.inc"
#include "isoread.inc"
#include "rosterdb.inc"
#include "freeagents.inc"
#include "filefix.inc"
#include "speechfix.inc"
#include "jordanbase.inc"
#include "cabread.inc"
#include "refpack.inc"
#include "jordan2000.inc"
#include "headconv.inc"
#include "../third_party/utkencode/utk.h"
#include "../third_party/utkencode/utkenc.inc"
#include "jordanspeech.inc"
#include "inst_fs.inc"
#include "inst_engine.inc"

enum { ID_SRC = 100, ID_SRC_DIR, ID_SRC_IMG, ID_PATCH, ID_PATCH_BR, ID_DEST, ID_DEST_BR, ID_SHIPPED, ID_PATCHSET,
       ID_STATE, ID_PROG, ID_LOG, ID_GO, ID_CLOSE, ID_D2K, ID_D2K_BR, ID_D2001, ID_D2001_BR };
enum { WM_INST_LOG = WM_APP + 1, WM_INST_PROG, WM_INST_DONE };
#define TITLE "NBA Live 99 setup " NBA99_VERSION

static HWND g_wnd, g_src, g_patch, g_d2k, g_d2001, g_dest, g_state, g_prog, g_log, g_go, g_close, g_shipped, g_patchset;
static HFONT g_font;
static inst_job g_job;
static HANDLE g_thread;
static int g_running;
static char g_self[FS_MAXPATH];

/* ------------------------------------------------------------------ engine hooks */
static void ui_log(inst_job *j, const char *line)
{
    size_t n = strlen(line);
    char *copy = (char *)HeapAlloc(GetProcessHeap(), 0, n + 1);
    (void)j;
    if (!copy) return;
    memcpy(copy, line, n + 1);
    if (!PostMessageA(g_wnd, WM_INST_LOG, 0, (LPARAM)copy)) HeapFree(GetProcessHeap(), 0, copy);
}
static void ui_progress(inst_job *j, int permille) { (void)j; PostMessageA(g_wnd, WM_INST_PROG, (WPARAM)permille, 0); }
static const unsigned char *res_get(int id, size_t *n)
{
    HRSRC r;
    HGLOBAL g;
    *n = 0;
    if (!(r = FindResourceA(NULL, MAKEINTRESOURCEA(id), (LPCSTR)RT_RCDATA)) || !(g = LoadResource(NULL, r))) return NULL;
    *n = SizeofResource(NULL, r);
    return (const unsigned char *)LockResource(g);
}
static const unsigned char *ui_data(inst_job *j, const char *name, size_t *n)
{
    char line[FS_MAXPATH];
    int i;
    *n = 0;
    if (!strcmp(name, "nba99_jordan.dat")) return res_get(101, n);
    if (!strcmp(name, "nba99_cutplayers.dat")) return res_get(102, n);
    if (!strcmp(name, INST_OURS_LIST)) return res_get(103, n);
    if (!strcmp(name, "nba99_jordan_allstar.dat")) return res_get(104, n);
    for (i = 0; inst_ours_name(j, i, line, sizeof line); i++)
        if (inst_same(line, name)) return res_get(200 + i, n);
    return NULL;
}
static DWORD WINAPI worker(LPVOID p)
{
    int ok = inst_run((inst_job *)p);
    PostMessageA(g_wnd, WM_INST_DONE, (WPARAM)ok, 0);
    return 0;
}

/* ------------------------------------------------------------------ helpers */
static void get_text(HWND h, char *out, int cap)
{
    int n = GetWindowTextA(h, out, cap), i;
    out[n < cap ? n : cap - 1] = 0;
    for (i = 0; out[i] == ' '; i++) {}
    if (i) memmove(out, out + i, strlen(out + i) + 1);
    n = (int)strlen(out);
    while (n && (out[n - 1] == ' ' || out[n - 1] == '"')) out[--n] = 0;
    if (out[0] == '"') memmove(out, out + 1, strlen(out));
}

static void append_log(const char *line)
{
    int n = GetWindowTextLengthA(g_log);
    if (n > 60000) { SendMessageA(g_log, EM_SETSEL, 0, 20000); SendMessageA(g_log, EM_REPLACESEL, 0, (LPARAM)""); n = GetWindowTextLengthA(g_log); }
    SendMessageA(g_log, EM_SETSEL, (WPARAM)n, (LPARAM)n);
    SendMessageA(g_log, EM_REPLACESEL, 0, (LPARAM)line);
    SendMessageA(g_log, EM_REPLACESEL, 0, (LPARAM)"\r\n");
}

/* what the chosen folder is, shown under it and on the button */
static void update_state(void)
{
    char d[FS_MAXPATH];
    int s;
    if (g_running) return;
    get_text(g_dest, d, sizeof d);
    s = inst_dest_state(d);
    SetWindowTextA(g_state, !d[0] ? "Choose a folder." :
                   s == INST_NEW ? "A new install will be made in this folder." :
                   s == INST_REPAIR ? "This folder holds NBA Live 99: it will be repaired (saves and settings are kept)." :
                   "This folder is not empty and holds no NBA Live 99 install: choose another.");
    SetWindowTextA(g_go, s == INST_REPAIR ? "Repair" : "Install");
    EnableWindow(g_go, s != INST_BAD_DEST);
}

static void browse_folder(HWND edit, const char *title)
{
    BROWSEINFOA bi;
    char path[MAX_PATH];
    LPITEMIDLIST pidl;
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = g_wnd; bi.pszDisplayName = path; bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_EDITBOX | BIF_NEWDIALOGSTYLE;   /* Windows 98 ignores the last two */
    pidl = SHBrowseForFolderA(&bi);
    if (!pidl) return;
    if (SHGetPathFromIDListA(pidl, path)) SetWindowTextA(edit, path);
    CoTaskMemFree(pidl);
}

static void browse_file(HWND edit, const char *filter, const char *title)
{
    OPENFILENAMEA of;
    char path[MAX_PATH];
    get_text(edit, path, sizeof path);
    if (fs_attr(path) != 1) path[0] = 0;
    memset(&of, 0, sizeof of);
    of.lStructSize = sizeof of; of.hwndOwner = g_wnd; of.lpstrFilter = filter;   /* the full dialog, with its places */
    of.lpstrFile = path; of.nMaxFile = sizeof path; of.lpstrTitle = title;
    of.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameA(&of)) { SetWindowTextA(edit, path); return; }
    if (CommDlgExtendedError() == CDERR_STRUCTSIZE) {                           /* Windows 95/98: the older size */
        of.lStructSize = OPENFILENAME_SIZE_VERSION_400A;
        if (GetOpenFileNameA(&of)) SetWindowTextA(edit, path);
    }
}

/* the first CD drive holding the game, for the source box */
static void find_disc(char *out, int cap)
{
    char drives[256], *d;
    out[0] = 0;
    if (!GetLogicalDriveStringsA(sizeof drives, drives)) return;
    for (d = drives; *d; d += strlen(d) + 1) {
        char p[MAX_PATH];
        UINT old;
        int found;
        if (GetDriveTypeA(d) != DRIVE_CDROM) continue;
        old = SetErrorMode(SEM_FAILCRITICALERRORS);     /* an empty drive: no "insert a disc" box */
        _snprintf(p, sizeof p, "%sNBA99\\NBAWIN.EXE", d); p[sizeof p - 1] = 0;
        found = fs_attr(p) == 1;
        SetErrorMode(old);
        if (found) { _snprintf(out, cap, "%s", d); out[cap - 1] = 0; return; }
    }
}

static HWND ctl(const char *cls, const char *text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExA(!strcmp(cls, "EDIT") ? WS_EX_CLIENTEDGE : 0, cls, text, WS_CHILD | WS_VISIBLE | style,
                             x, y, w, h, g_wnd, (HMENU)(INT_PTR)id, GetModuleHandleA(NULL), NULL);
    SendMessageA(c, WM_SETFONT, (WPARAM)g_font, FALSE);
    return c;
}

static void build_window(void)
{
    char p[FS_MAXPATH];
    int y = 12;
    ctl("STATIC", "NBA Live 99 disc, mounted image or game folder, or an image file (.iso, .bin, .cue, .img):", 0, 12, y, 600, 16, -1);
    y += 20;
    g_src = ctl("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, 12, y, 420, 22, ID_SRC);
    ctl("BUTTON", "Folder...", BS_PUSHBUTTON | WS_TABSTOP, 440, y, 80, 22, ID_SRC_DIR);
    ctl("BUTTON", "Image...", BS_PUSHBUTTON | WS_TABSTOP, 526, y, 80, 22, ID_SRC_IMG);
    y += 32;
    ctl("STATIC", "EA's v1.1 patch, nbalive99patch_english.exe:", 0, 12, y, 600, 16, -1);
    y += 20;
    g_patch = ctl("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, 12, y, 508, 22, ID_PATCH);
    ctl("BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 526, y, 80, 22, ID_PATCH_BR);
    y += 32;
    ctl("STATIC", "Optional, for Michael Jordan's head, face and portrait: the NBA Live 2000 demo, NBADEMOG.EXE:", 0, 12, y, 600, 16, -1);
    y += 20;
    g_d2k = ctl("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, 12, y, 508, 22, ID_D2K);
    ctl("BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 526, y, 80, 22, ID_D2K_BR);
    y += 32;
    ctl("STATIC", "Optional, for his excited arena call: the NBA Live 2001 demo, nbalive2001demo_english.exe:", 0, 12, y, 600, 16, -1);
    y += 20;
    g_d2001 = ctl("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, 12, y, 508, 22, ID_D2001);
    ctl("BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 526, y, 80, 22, ID_D2001_BR);
    y += 32;
    ctl("STATIC", "Install to (a new folder, or an existing install to repair):", 0, 12, y, 600, 16, -1);
    y += 20;
    g_dest = ctl("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, 12, y, 508, 22, ID_DEST);
    ctl("BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 526, y, 80, 22, ID_DEST_BR);
    y += 26;
    g_state = ctl("STATIC", "", 0, 12, y, 600, 16, ID_STATE);
    y += 26;
    ctl("STATIC", "Roster set to start with (change it later in nba99fix.ini, [rosters] Set):", 0, 12, y, 600, 16, -1);
    y += 20;
    g_shipped = ctl("BUTTON", "Shipped 1998-99 rosters, with Michael Jordan", BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 24, y, 580, 18, ID_SHIPPED);
    y += 20;
    g_patchset = ctl("BUTTON", "EA's v1.1 patch rosters (February 1999), with 12 added players", BS_AUTORADIOBUTTON, 24, y, 580, 18, ID_PATCHSET);
    SendMessageA(g_shipped, BM_SETCHECK, BST_CHECKED, 0);
    y += 30;
    g_prog = CreateWindowExA(0, PROGRESS_CLASSA, "", WS_CHILD | WS_VISIBLE, 12, y, 594, 16, g_wnd, (HMENU)ID_PROG, GetModuleHandleA(NULL), NULL);
    SendMessageA(g_prog, PBM_SETRANGE, 0, MAKELPARAM(0, 1000));
    y += 24;
    g_log = ctl("EDIT", "", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 12, y, 594, 170, ID_LOG);
    y += 180;
    g_go = ctl("BUTTON", "Install", BS_DEFPUSHBUTTON | WS_TABSTOP, 420, y, 90, 26, ID_GO);
    g_close = ctl("BUTTON", "Close", BS_PUSHBUTTON | WS_TABSTOP, 516, y, 90, 26, ID_CLOSE);
    /* starting values */
    find_disc(p, sizeof p);
    SetWindowTextA(g_src, p);
    fs_join(p, sizeof p, g_self, "nbalive99patch_english.exe");
    if (fs_attr(p) == 1) SetWindowTextA(g_patch, p);
    fs_join(p, sizeof p, g_self, "NBADEMOG.EXE");
    if (fs_attr(p) == 1) SetWindowTextA(g_d2k, p);
    fs_join(p, sizeof p, g_self, "nbalive2001demo_english.exe");
    if (fs_attr(p) == 1) SetWindowTextA(g_d2001, p);
    fs_join(p, sizeof p, g_self, "NBAWIN.EXE");
    if (fs_attr(p) == 1) strcpy(p, g_self);                     /* the installer in a game folder: repair it */
    else fs_join(p, sizeof p, g_self, "NBA Live 99");
    SetWindowTextA(g_dest, p);
    update_state();
    append_log(TITLE " (" NBA99_BUILD_NAME ", " NBA99_BUILD_STAMP "). Nothing is written to the registry or outside the folder you choose.");
}

static void set_inputs(int on)
{
    static const int ids[] = { ID_SRC, ID_SRC_DIR, ID_SRC_IMG, ID_PATCH, ID_PATCH_BR, ID_D2K, ID_D2K_BR, ID_D2001, ID_D2001_BR,
                               ID_DEST, ID_DEST_BR, ID_SHIPPED, ID_PATCHSET, ID_GO };
    int i;
    for (i = 0; i < (int)(sizeof ids / sizeof ids[0]); i++) EnableWindow(GetDlgItem(g_wnd, ids[i]), on);
}

static void start(void)
{
    DWORD tid;
    memset(&g_job, 0, sizeof g_job);
    get_text(g_src, g_job.source, sizeof g_job.source);
    get_text(g_patch, g_job.patch, sizeof g_job.patch);
    get_text(g_dest, g_job.dest, sizeof g_job.dest);
    get_text(g_d2k, g_job.demo2000, sizeof g_job.demo2000);
    get_text(g_d2001, g_job.demo2001, sizeof g_job.demo2001);
    g_job.set = SendMessageA(g_patchset, BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_job.log = ui_log; g_job.progress = ui_progress; g_job.data = ui_data;
    if (!g_job.source[0] || !g_job.patch[0] || !g_job.dest[0]) {
        MessageBoxA(g_wnd, "Fill in the disc or image, the patch and the folder to install to.", TITLE, MB_ICONINFORMATION);
        return;
    }
    if (strlen(g_job.dest) < 3 || g_job.dest[1] != ':' || g_job.dest[2] != '\\') {
        if (!(g_job.dest[0] == '\\' && g_job.dest[1] == '\\')) {
            MessageBoxA(g_wnd, "Give the folder to install to as a full path, for example C:\\Games\\NBA Live 99.", TITLE, MB_ICONINFORMATION);
            return;
        }
    }
    SendMessageA(g_prog, PBM_SETPOS, 0, 0);
    g_running = 1;
    set_inputs(0);
    SetWindowTextA(g_close, "Stop");
    g_thread = CreateThread(NULL, 0, worker, &g_job, 0, &tid);
    if (!g_thread) { g_running = 0; set_inputs(1); SetWindowTextA(g_close, "Close"); append_log("Cannot start the install."); }
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case ID_SRC_DIR: browse_folder(g_src, "The NBA Live 99 disc, a mounted image, or a folder holding the game"); return 0;
        case ID_SRC_IMG: browse_file(g_src, "CD images (*.iso, *.bin, *.cue, *.img)\0*.iso;*.bin;*.cue;*.img\0All files\0*.*\0", "NBA Live 99 CD image"); return 0;
        case ID_PATCH_BR: browse_file(g_patch, "EA's v1.1 patch (nbalive99patch_english.exe)\0nbalive99patch_english.exe\0Programs (*.exe)\0*.exe\0", "EA's v1.1 patch"); return 0;
        case ID_D2K_BR: browse_file(g_d2k, "NBA Live 2000 demo (NBADEMOG.EXE)\0NBADEMOG.EXE\0Programs (*.exe)\0*.exe\0", "NBA Live 2000 demo"); return 0;
        case ID_D2001_BR: browse_file(g_d2001, "NBA Live 2001 demo (nbalive2001demo_english.exe)\0nbalive2001demo_english.exe\0Programs (*.exe)\0*.exe\0", "NBA Live 2001 demo"); return 0;
        case ID_DEST_BR: browse_folder(g_dest, "Folder to install to (or an install to repair)"); return 0;
        case ID_DEST: if (HIWORD(w) == EN_CHANGE) update_state(); return 0;
        case ID_GO: if (!g_running) start(); return 0;
        case ID_CLOSE:
            if (g_running) {
                if (MessageBoxA(h, "Stop the install? Run the installer again on the same folder later to finish it.", TITLE, MB_YESNO | MB_ICONQUESTION) == IDYES)
                    g_job.cancel = 1;
            } else {
                DestroyWindow(h);
            }
            return 0;
        }
        break;
    case WM_INST_LOG: append_log((const char *)l); HeapFree(GetProcessHeap(), 0, (void *)l); return 0;
    case WM_INST_PROG: SendMessageA(g_prog, PBM_SETPOS, w, 0); return 0;
    case WM_INST_DONE:
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread); g_thread = NULL;
        g_running = 0;
        set_inputs(1);
        SetWindowTextA(g_close, "Close");
        update_state();
        MessageBoxA(h, w ? "Finished. Start the game with NBALive99.exe in the folder you chose." :
                           "The install did not finish: the box above and logs\\install.log say why.", TITLE,
                    w ? MB_ICONINFORMATION : MB_ICONWARNING);
        return 0;
    case WM_CLOSE:
        if (g_running) { SendMessageA(h, WM_COMMAND, ID_CLOSE, 0); return 0; }
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSA wc;
    MSG msg;
    RECT r = { 0, 0, 618, 624 };
    NONCLIENTMETRICSA ncm;
    char *s;
    (void)prev; (void)cmd;
    InitCommonControls();
    OleInitialize(NULL);                    /* for the folder browser's newer style */
    GetModuleFileNameA(NULL, g_self, sizeof g_self);
    g_self[sizeof g_self - 1] = 0;
    if ((s = strrchr(g_self, '\\')) != NULL) *s = 0;
    memset(&ncm, 0, sizeof ncm);
#if WINVER >= 0x0600
    ncm.cbSize = sizeof ncm - sizeof ncm.iPaddedBorderWidth;     /* the size Windows 98 knows */
#else
    ncm.cbSize = sizeof ncm;
#endif
    g_font = SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, ncm.cbSize, &ncm, 0) ? CreateFontIndirectA(&ncm.lfMessageFont)
                                                                                 : (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc; wc.hInstance = inst; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); wc.lpszClassName = "NBA99Setup";
    wc.hIcon = LoadIconA(NULL, (LPCSTR)IDI_APPLICATION);
    RegisterClassA(&wc);
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    g_wnd = CreateWindowExA(0, "NBA99Setup", TITLE, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                            CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    if (!g_wnd) return 1;
    build_window();
    ShowWindow(g_wnd, show);
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        if (IsDialogMessageA(g_wnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
NBA99_C_END

/* ------------------------------------------------------------------------- */
/* Alt-Tab in the menus ([nba99] AltTabFix=1, default; v1.1 exe only)        */
/*                                                                           */
/* The front end draws each frame from the main thread: ferender_drawframe   */
/* (0x487780) posts message 0x5FE to the game window, whose thread answers   */
/* in eacthdlr_renderupdate (0x516400) by setting one of two events          */
/* (0x6218A0 to draw, 0x6218A4 to skip), and the main thread waits for them  */
/* (WaitForMultipleObjectsEx, INFINITE). When the game window is minimised   */
/* (IsIconic) or the game is not the active app (dword 0x6E466C = 0) it      */
/* skips the post and only waits. The game window's WM_ACTIVATEAPP handler   */
/* (0x549D40, registered at 0x54AC3C) only sets 0x6E466C to wParam; the      */
/* handler that would also set the skip event (eacthdlr_activateapp          */
/* 0x515DA0) is never registered in this exe. So once the game loses focus   */
/* the main thread waits for good, and getting the focus back does not wake  */
/* it (desktop test PC, 22 Nov 2026: minimised by Windows on Alt-Tab, no     */
/* call from the game, WM_ACTIVATEAPP 0 then 1, main thread waiting from     */
/* ferender_drawframe+0x186 throughout).                                     */
/*                                                                           */
/* Fix, in the exe's IsIconic for that one call (return address 0x48779B,    */
/* ferender_drawframe+0x1B, on the main thread):                             */
/*  - minimised: answer FALSE, so the front end goes on drawing (into the    */
/*    minimised window) while it is the active app;                          */
/*  - not the active app: after a 15 ms pause, set the skip event ourselves */
/*    (the window thread's answer to 0x5FE when the game is not active) and  */
/*    answer TRUE, so the game goes straight to its wait without looking at   */
/*    0x6E466C or posting: it wakes, draws nothing and comes back here; the  */
/*    front end idles until WM_ACTIVATEAPP 1 and then draws as normal.       */
/*    (0.5.0 posted 0x5FE itself and answered the real IsIconic. When        */
/*    0x6E466C went back to 1 between our post and the game's own check,     */
/*    both posted: two answers for one wait left an event set, the front end */
/*    ran one frame ahead of the window thread for good, and the menus       */
/*    flickered on and off until the game was closed. Seen 29 Nov 2026 once  */
/*    the window stopped being top-most: Windows then sends WM_ACTIVATEAPP 0  */
/*    and 1 within a millisecond on Alt-Tab.)                                */
/* Every other caller gets the real answer: the window thread uses it before */
/* SetForegroundWindow (0x54AB0B), which must not take the focus back while  */
/* the player is elsewhere.                                                  */
/* ------------------------------------------------------------------------- */
#define AT_DRAWFRAME_RET 0x0048779Bu
#define AT_ACTIVE_FLAG ((volatile LONG *)(uintptr_t)0x006E466Cu)   /* WM_ACTIVATEAPP wParam */
#define AT_SKIP_EVENT ((HANDLE *)(uintptr_t)0x006218A4u)              /* auto-reset; set at 0x51642F */

typedef BOOL (WINAPI *IsIconic_fn)(HWND);
static IsIconic_fn o_IsIconic;
static LONG g_at_logged;

static LONG g_at_idle_logged;

static BOOL WINAPI h_IsIconic(HWND h)
{
    BOOL r = o_IsIconic(h);
    if ((uint32_t)(uintptr_t)__builtin_return_address(0) != AT_DRAWFRAME_RET) return r;
    if (*AT_ACTIVE_FLAG == 0 && *AT_SKIP_EVENT) {
        /* not the active app: answer the game's wait ourselves, once, and send it straight to the wait */
        if (NBA99_DEBUG && InterlockedIncrement(&g_at_idle_logged) <= 4)
            LOG("Alt-Tab: game not active; the front end idles until it is active again");
        Sleep(15);
        SetEvent(*AT_SKIP_EVENT);
        return TRUE;
    }
    if (r) {
        if (NBA99_DEBUG && InterlockedIncrement(&g_at_logged) <= 4)
            LOG("Alt-Tab: game window minimised; the front end keeps drawing instead of waiting for good");
        return FALSE;
    }
    return r;
}

/* ------------------------------------------------------------------------- */
/* Alt-Tab away (0.5.1): the game took the focus back                       */
/*                                                                           */
/* After every message its window thread handles (0x54AA2E), the game checks */
/* whether it is the active app (0x54CBB0: dword 0x6E466C); if not, and its  */
/* window is not minimised, it calls SetForegroundWindow on it (0x54AB21).   */
/* Its paint handler does the same (0x54A520). Windows 98 mostly refused     */
/* these calls from a background app; with a full-screen game window on     */
/* Windows 10 and 11 they succeed, so Alt-Tab and Task Manager bounced back  */
/* to the game (29 Nov 2026). Those two calls are dropped unless the game's  */
/* own window is in the foreground (0.6.0: also when no window is, as for a */
/* moment mid Alt-Tab); the first one at start (0x54A8F9, when the launcher  */
/* is still in front) always goes through.                                   */
/* ------------------------------------------------------------------------- */
#define AT_REFOCUS_LOOP_RET 0x0054AB28u
#define AT_REFOCUS_PAINT_RET 0x0054A527u
typedef BOOL (WINAPI *SetForegroundWindow_fn)(HWND);
static SetForegroundWindow_fn o_at_SetForegroundWindow;
static LONG g_at_refocus_logged;

static int g_at_refocus_on;   /* the filter below is on (v1.1 exe, AltTabFix=1) */

/* 1 = drop this SetForegroundWindow from the game. Also used by the Debug build's focus logger
   (diag.inc), which wraps this hook: there our return address is the logger's, so it asks with
   the game's own (0.6.0; before, Debug builds never dropped these calls). */
static int at_refocus_drop(uint32_t at)
{
    HWND fg;
    DWORD pid = 0;
    if (!g_at_refocus_on || (at != AT_REFOCUS_LOOP_RET && at != AT_REFOCUS_PAINT_RET)) return 0;
    fg = GetForegroundWindow();
    /* 0.6.0: also while no window is in front, as for a moment mid Alt-Tab */
    if (fg && GetWindowThreadProcessId(fg, &pid) && pid == GetCurrentProcessId()) return 0;
    if (NBA99_DEBUG && InterlockedIncrement(&g_at_refocus_logged) <= 8) {
        char t[64] = "";
        if (fg) GetWindowTextA(fg, t, sizeof t);
        LOG("Alt-Tab: the game's SetForegroundWindow from 0x%08lx dropped (%s%s%s)", (unsigned long)at,
            fg ? "\"" : "no window in front", t, fg ? "\" is in front" : "");
    }
    return 1;
}

static BOOL WINAPI h_at_SetForegroundWindow(HWND h)
{
    if (at_refocus_drop((uint32_t)(uintptr_t)__builtin_return_address(0))) return FALSE;
    return o_at_SetForegroundWindow(h);
}

static void alttab_setup(HMODULE exe)
{
    if (!g_is_v11) return;
    if (!ini_int("AltTabFix", 1)) { LOG("Alt-Tab: fix off (AltTabFix=0)"); return; }
    o_IsIconic = (IsIconic_fn)iat_hook(exe, "USER32.dll", "IsIconic", (void *)h_IsIconic);
    if (!o_IsIconic) LOG("Alt-Tab: IsIconic import not found, front-end part not applied");
    else LOG("Alt-Tab: the front end no longer waits for good while the game is minimised or not the active app");
    o_at_SetForegroundWindow = (SetForegroundWindow_fn)iat_hook(exe, "USER32.dll", "SetForegroundWindow",
                                                                (void *)h_at_SetForegroundWindow);
    if (!o_at_SetForegroundWindow) { o_at_SetForegroundWindow = SetForegroundWindow; LOG("Alt-Tab: SetForegroundWindow import not found"); }
    else { g_at_refocus_on = 1; LOG("Alt-Tab: the game no longer takes the focus back while another program is in front"); }
}

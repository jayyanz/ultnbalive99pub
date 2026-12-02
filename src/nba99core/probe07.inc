/* ------------------------------------------------------------------------- */
/* 0.7.0 probes (Debug build only; v1.1 exe only). [nba99] Probe07=1         */
/* (default 0) switches on every 0.7.0 probe in nba99core and glide2x;       */
/* [nba99] Probe07Secs (default 10) is how often the counts are logged.      */
/* Nothing here changes what the game does: the two hooks run EA's code      */
/* exactly as it was and only read memory.                                   */
/*                                                                           */
/* A2 start-up capability bytes: init_system calls startthrash at 0x401944   */
/*    (its only caller). startthrash runs safe_initgraphics and then         */
/*    RunAlphaTests (call at 0x40179F) and writes the results to the bytes   */
/*    0x681201, 0x681202, 0x681208, 0x681209 and the dwords 0x5FD1D4,        */
/*    0x5FD1D8 on every path before its one "ret" (0x4017F7). The call at    */
/*    0x401944 goes to our thunk, which calls startthrash and, once it has   */
/*    returned, logs those values once. Same thread, same moment as the game */
/*    first sees them, before the front end starts.                          */
/* A6 setrenderwindow (0x40BB40, Watcom registers: EAX x0, EDX y0, EBX x1,   */
/*    ECX y1, one stack dword = view angle (float), "ret 4"). Its first six  */
/*    bytes (push esi; push edi; push ebp; sub esp, 0x30) become a jump to   */
/*    our thunk, which saves the flags, every register and the whole FPU     */
/*    state (fnsave), calls srw_enter with a frame of the saved registers,   */
/*    restores everything, runs the six stolen bytes as they were and jumps  */
/*    back to 0x40BB46. No branch in the exe lands inside those six bytes    */
/*    and no table points at them (13 direct calls only; r07 check script).  */
/*    The first SRW_LOG_FIRST calls are logged in full; after that each      */
/*    caller is counted, and the counts are logged every Probe07Secs and at  */
/*    exit. 0.7.0 widescreen grows here: srw_enter may change the frame (a   */
/*    changed field is what the game's code sees once the thunk returns).    */
/* ------------------------------------------------------------------------- */
#define P7_CALL_STARTTHRASH 0x00401944u   /* init_system: call startthrash */
#define P7_STARTTHRASH      0x004016D0u
#define P7_SRW              0x0040BB40u   /* setrenderwindow */
#define P7_SRW_BACK         0x0040BB46u   /* after the six stolen bytes */
#define P7_CALL_MIPLEVEL    0x004AC7E9u   /* draw3dplayer3rash: call miplevel */
#define P7_MIPLEVEL         0x004AC330u
#define SRW_LOG_FIRST 200
#define SRW_CALLERS 32

static int g_p7_on;
static double g_p7_secs = 10.0;

/* ---- A2: the capability bytes after startthrash ---- */
uint32_t g_p7_startthrash __asm__("nba99_p7_startthrash") = P7_STARTTHRASH;
extern "C" void __cdecl p7_caps_log(void) __asm__("nba99_p7_caps_log");
__asm__(".text\n"
        "nba99_p7_caps_thunk:\n"          /* called in place of startthrash */
        "  call *nba99_p7_startthrash\n"
        "  pushfl\n"
        "  pushal\n"
        "  subl $108, %esp\n"             /* the game's FPU state, untouched by our C code */
        "  fnsave (%esp)\n"
        "  cld\n"
        "  call nba99_p7_caps_log\n"
        "  frstor (%esp)\n"
        "  addl $108, %esp\n"
        "  popal\n"
        "  popfl\n"
        "  ret\n");
extern "C" void p7_caps_thunk(void) __asm__("nba99_p7_caps_thunk");

extern "C" void __cdecl p7_caps_log(void)
{
    const volatile uint8_t *b = (const volatile uint8_t *)(uintptr_t)0x00681200u;
    const volatile uint32_t *d = (const volatile uint32_t *)(uintptr_t)0x005FD1D4u;
    LOG("probe07 caps: after startthrash (RunAlphaTests done): 681201=%02X 681202=%02X 681208=%02X 681209=%02X "
        "5FD1D4=%08lX 5FD1D8=%08lX (also 5FD1CC=%08lX 6811EC=%02X)",
        b[1], b[2], b[8], b[9], (unsigned long)d[0], (unsigned long)d[1],
        (unsigned long)*(const volatile uint32_t *)(uintptr_t)0x005FD1CCu, *(const volatile uint8_t *)(uintptr_t)0x006811ECu);
}

/* ---- distance detail (0.7.0 C): the level miplevel gives each player drawn ---- */
/* draw3dplayer3rash's call of miplevel (register arguments only, plain ret) goes to this thunk,
   which calls miplevel and counts the level it returned (EAX) with what draw3dplayer3rash will
   read as Player Detail; the model is Player Detail + 1 - level (0 when Player Detail is 0). */
uint32_t g_p7_miplevel __asm__("nba99_p7_miplevel") = P7_MIPLEVEL;
extern "C" void __cdecl p7_level(uint32_t level) __asm__("nba99_p7_level");
__asm__(".text\n"
        "nba99_p7_level_thunk:\n"
        "  call *nba99_p7_miplevel\n"
        "  pushfl\n"
        "  pushal\n"
        "  subl $108, %esp\n"
        "  fnsave (%esp)\n"
        "  cld\n"
        "  pushl %eax\n"
        "  call nba99_p7_level\n"
        "  addl $4, %esp\n"
        "  frstor (%esp)\n"
        "  addl $108, %esp\n"
        "  popal\n"
        "  popfl\n"
        "  ret\n");
extern "C" void p7_level_thunk(void) __asm__("nba99_p7_level_thunk");
static volatile long g_p7_lv[3][4];   /* [level 0..2][Player Detail read 0..2, other] since the last report */
static double g_p7_lv_last;

extern "C" void __cdecl p7_level(uint32_t level)
{
    uint32_t at;
    uint8_t pd;
    double now = now_ms();
    memcpy(&at, (const void *)(uintptr_t)0x004AC80Eu, 4);   /* where the cmp reads Player Detail now */
    pd = *(const volatile uint8_t *)(uintptr_t)at;
    g_p7_lv[level < 3 ? level : 2][pd < 3 ? pd : 3]++;
    if (now - g_p7_lv_last >= g_p7_secs * 1000.0) {
        long n[3][4];
        int i, j;
        g_p7_lv_last = now;
        for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) { n[i][j] = g_p7_lv[i][j]; g_p7_lv[i][j] = 0; }
        LOG("probe07 detail: players drawn since the last report by level (with Player Detail 0/1/2/other read): "
            "L0 %ld/%ld/%ld/%ld, L1 %ld/%ld/%ld/%ld, L2 %ld/%ld/%ld/%ld; reads %s; near %.0f far %.0f forced %ld",
            n[0][0], n[0][1], n[0][2], n[0][3], n[1][0], n[1][1], n[1][2], n[1][3], n[2][0], n[2][1], n[2][2], n[2][3],
            at == 0x006811F4u ? "the game's row" : "ours", (double)*(const volatile float *)(uintptr_t)0x005DAD60u,
            (double)*(const volatile float *)(uintptr_t)0x005DAD64u, (long)*(const volatile int32_t *)(uintptr_t)0x006144F4u);
    }
}

/* ---- A6: setrenderwindow ---- */
typedef struct {
    uint32_t edi, esi, ebp, esp_, ebx, edx, ecx, eax;   /* pushal order */
    uint32_t eflags;
    uint32_t ret;                                      /* return address in the caller */
    uint32_t angle;                                    /* the stack argument: view angle, float bits */
} srw_frame;

uint32_t g_p7_srw_back __asm__("nba99_p7_srw_back") = P7_SRW_BACK;
extern "C" void __cdecl srw_enter(srw_frame *f) __asm__("nba99_srw_enter");
__asm__(".text\n"
        "nba99_srw_thunk:\n"              /* jumped to from setrenderwindow's first byte */
        "  pushfl\n"
        "  pushal\n"
        "  movl %esp, %eax\n"             /* the srw_frame */
        "  subl $108, %esp\n"
        "  fnsave (%esp)\n"               /* saves and resets the FPU: our C code starts clean */
        "  cld\n"
        "  pushl %eax\n"
        "  call nba99_srw_enter\n"
        "  addl $4, %esp\n"
        "  frstor (%esp)\n"
        "  addl $108, %esp\n"
        "  popal\n"
        "  popfl\n"
        "  pushl %esi\n"                  /* the six stolen bytes, as they were */
        "  pushl %edi\n"
        "  pushl %ebp\n"
        "  subl $0x30, %esp\n"
        "  jmp *nba99_p7_srw_back\n");
extern "C" void srw_thunk(void) __asm__("nba99_srw_thunk");

static CRITICAL_SECTION g_srw_cs;
static long g_srw_calls;
static struct { uint32_t ret; long n; } g_srw_by[SRW_CALLERS];
static int g_srw_nby;
static long g_srw_other;               /* calls from callers past the table */
static double g_srw_last_report;

/* return addresses of the 13 calls in the v1.1 exe (r07 check script) */
static const char *srw_caller_name(uint32_t ret)
{
    static const struct { uint32_t ret; const char *name; } k[] = {
        {0x0040BAE0u, "CAM_NewWindowSize"}, {0x0040BE85u, "renderworld+80"}, {0x0040BEC1u, "renderworld+BC"},
        {0x0040BED9u, "renderworld+D4"}, {0x0040BF44u, "renderworld+13F"}, {0x00413F69u, "replay_checkplayerclick+74"},
        {0x00414031u, "replay_checkplayerclick+13C"}, {0x0044A496u, "replay_drawframe"}, {0x004A767Bu, "handlelinedoubling"},
        {0x004B0493u, "renderhead+36E"}, {0x004B04D3u, "renderhead+3AE"}, {0x004B8EE6u, "initrenderengine"},
        {0x004BCA1Bu, "drawfeplayers"},
    };
    int i;
    for (i = 0; i < (int)(sizeof k / sizeof k[0]); i++) if (k[i].ret == ret) return k[i].name;
    return "?";
}

static void srw_report(const char *why)
{
    char line[1000];
    int i, k, n = 0;
    line[0] = 0;
    EnterCriticalSection(&g_srw_cs);
    for (i = 0; i < g_srw_nby; i++) {
        k = _snprintf(line + n, sizeof line - n - 1, "%s%08lX %s %ld", i ? ", " : "", (unsigned long)g_srw_by[i].ret,
                      srw_caller_name(g_srw_by[i].ret), g_srw_by[i].n);
        if (k < 0) { line[n] = 0; break; }   /* full: the rest is left out */
        n += k;
        line[n] = 0;
    }
    LOG("probe07 srw: %s: %ld calls; by caller: %s (other callers %ld)", why, g_srw_calls, line[0] ? line : "none", g_srw_other);
    LeaveCriticalSection(&g_srw_cs);
}

extern "C" void __cdecl srw_enter(srw_frame *f)
{
    long n;
    int i, isnew = 0;
    double now;
    float angle;
    memcpy(&angle, &f->angle, 4);
    EnterCriticalSection(&g_srw_cs);
    n = ++g_srw_calls;
    for (i = 0; i < g_srw_nby; i++) if (g_srw_by[i].ret == f->ret) break;
    if (i < g_srw_nby) g_srw_by[i].n++;
    else if (g_srw_nby < SRW_CALLERS) { g_srw_by[g_srw_nby].ret = f->ret; g_srw_by[g_srw_nby].n = 1; g_srw_nby++; isnew = 1; }
    else g_srw_other++;
    LeaveCriticalSection(&g_srw_cs);
    if (n <= SRW_LOG_FIRST || isnew)
        LOG("probe07 srw #%ld: from %08lX %s  window x %ld..%ld y %ld..%ld  angle %.4f (%08lX)%s", n, (unsigned long)f->ret,
            srw_caller_name(f->ret), (long)(int32_t)f->eax, (long)(int32_t)f->ebx, (long)(int32_t)f->edx,
            (long)(int32_t)f->ecx, (double)angle, (unsigned long)f->angle, n > SRW_LOG_FIRST ? "  (new caller)" : "");
    if (n == SRW_LOG_FIRST)
        LOG("probe07 srw: first %d calls logged; from now on counted per caller (every %.0f s and at exit)", SRW_LOG_FIRST, g_p7_secs);
    now = now_ms();
    if (now - g_srw_last_report >= g_p7_secs * 1000.0) {
        g_srw_last_report = now;
        if (n > SRW_LOG_FIRST) srw_report("so far");
    }
}

static void probe07_setup(void)
{
    uint8_t e[6], w[6];
    int32_t rel;
    g_p7_on = ini_int("Probe07", 0);
    if (!g_p7_on) return;
    g_p7_secs = ini_int("Probe07Secs", 10);   /* whole seconds (no atof: nba99core's imports stay as they are) */
    if (g_p7_secs < 1.0) g_p7_secs = 1.0;
    if (!g_is_v11) { LOG("probe07: not the v1.1 exe; the nba99core probes are off (glide2x probes still run)"); return; }
    InitializeCriticalSection(&g_srw_cs);
    /* A2 */
    rel = (int32_t)(P7_STARTTHRASH - (P7_CALL_STARTTHRASH + 5));
    e[0] = 0xE8; memcpy(e + 1, &rel, 4);
    rel = (int32_t)((uintptr_t)p7_caps_thunk - (P7_CALL_STARTTHRASH + 5));
    w[0] = 0xE8; memcpy(w + 1, &rel, 4);
    LOG("probe07 caps: %s", patch_code(P7_CALL_STARTTHRASH, e, w, 5) ? "startthrash call at 0x401944 hooked (values logged once it returns)"
                                                                     : "code at 0x401944 not as expected; not hooked");
    /* A6 (the widescreen hook takes this entry when it is in; its "ws probe" lines log the calls) */
    if (g_ws_in) LOG("probe07 srw: the widescreen hook is in at 0x40BB40; see the ws probe lines");
    else {
        static const uint8_t srw_expect[6] = { 0x56, 0x57, 0x55, 0x83, 0xEC, 0x30 };   /* push esi, edi, ebp; sub esp, 0x30 */
        rel = (int32_t)((uintptr_t)srw_thunk - (P7_SRW + 5));
        w[0] = 0xE9; memcpy(w + 1, &rel, 4);
        w[5] = 0x90;   /* never run: the thunk comes back at 0x40BB46 */
        LOG("probe07 srw: %s", patch_code(P7_SRW, srw_expect, w, 6) ? "setrenderwindow (0x40BB40) hooked"
                                                                    : "setrenderwindow code not as expected; not hooked");
    }
    /* distance detail levels */
    rel = (int32_t)(P7_MIPLEVEL - (P7_CALL_MIPLEVEL + 5));
    e[0] = 0xE8; memcpy(e + 1, &rel, 4);
    rel = (int32_t)((uintptr_t)p7_level_thunk - (P7_CALL_MIPLEVEL + 5));
    w[0] = 0xE8; memcpy(w + 1, &rel, 4);
    LOG("probe07 detail: %s", patch_code(P7_CALL_MIPLEVEL, e, w, 5) ? "miplevel call at 0x4AC7E9 counted"
                                                                    : "code at 0x4AC7E9 not as expected; not counted");
    LOG("probe07: on, counts every %.0f s", g_p7_secs);
}

static void probe07_report(void)
{
    if (!g_p7_on || !g_is_v11) return;
    srw_report("at exit");
}

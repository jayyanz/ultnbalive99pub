/* ------------------------------------------------------------------------- */
/* 0.7.1: menu panels moving in from beside the 4:3 area ([glide]          */
/* FrontEndSlide, on by default; glide2x gl_feside.inc shows the strips).    */
/*                                                                           */
/* The front end moves panels in and out with transitions: while one runs   */
/* ([0x61386C] set), drawlist_drawentry 0x489450 moves every entry of the    */
/* moving group (entry +0x24 & [0x66D910]) by transition_offsets 0x487BA0,   */
/* 8 game pixels a frame sideways, from x -640 (or +640) to its place. The   */
/* game's picture is 640 pixels wide, so the part beside the 4:3 area is not */
/* drawn. Here, after the normal draw list (ferender_flip, 3D-card branch,   */
/* the call at 0x48871B), the draw list is drawn twice more while a          */
/* transition runs, into 640x480 scratch pictures: only the moving group,   */
/* its x moved by +640 (what is at -640..0 lands at 0..640) and by -640      */
/* (what is at 640..1280), each drawn over black and over white, so glide2x  */
/* gets each pixel's colour and coverage (blended text edges too). Only the */
/* sideways transitions (types 0, 1, 5, 6, 10, 11); not the zooms. The      */
/* library's                                                                  */
/* bitmap pointer (descriptor 0x62AE9C +0x20) is pointed at the scratch for  */
/* each pass (same 1280-byte rows). glide2x shows the columns beside the 4:3 */
/* area from them. Nothing that is not moving is drawn there, so nothing the */
/* game parks off-screen shows. Not when screen transitions are off (0.7.2). */
/* ------------------------------------------------------------------------- */
static_assert(offsetof(nba99_stats, fs_want) == 236 && offsetof(nba99_stats, fs_right) == 248, "fs offsets");

uint32_t g_fs_dlfn __asm__("nba99_fs_dlfn") = 0x004897D0u;      /* drawlist_process */
uint32_t g_fs_entryfn __asm__("nba99_fs_entryfn") = 0x00489450u; /* drawlist_drawentry */
long g_fs_pass __asm__("nba99_fs_pass");                         /* 0, or the x shift of this pass */
static uint8_t g_fs_tmp[0x30];
static uint16_t *g_fs_buf[2];   /* each 2 x 640x480: over black, over white */
static long g_fs_n;

/* a draw-list entry in an extra pass: the moving group only, moved by the pass's shift */
extern "C" uint32_t __cdecl fs_entry(uint32_t e) __asm__("nba99_fs_entry_c");
extern "C" uint32_t __cdecl fs_entry(uint32_t e)
{
    int32_t *t = (int32_t *)g_fs_tmp;
    if (!*(volatile long *)(uintptr_t)0x0061386Cu) return 0;
    if (!(*(const uint32_t *)(uintptr_t)(e + 0x24) & *(volatile uint32_t *)(uintptr_t)0x0066D910u)) return 0;
    memcpy(g_fs_tmp, (const void *)(uintptr_t)e, sizeof g_fs_tmp);
    t[0] += g_fs_pass;   /* x */
    t[2] += g_fs_pass;   /* clip x0 */
    t[4] += g_fs_pass;   /* clip x1 */
    return (uint32_t)(uintptr_t)g_fs_tmp;
}

/* after the normal draw list: the two extra passes while a transition runs */
extern "C" void fs_passes(void) __asm__("nba99_fs_passes");
extern "C" void fs_passes(void)
{
    volatile uint32_t *ptr = (volatile uint32_t *)(uintptr_t)0x0062AEBCu;     /* descriptor +0x20 */
    const volatile uint32_t *stride = (const volatile uint32_t *)(uintptr_t)0x0062AEC4u;
    uint32_t keep;
    int i, n;
    long ty = *(volatile long *)(uintptr_t)0x0066D91Cu;
    if (!g_stats.fs_want || g_stats.fs_ready || !*(volatile long *)(uintptr_t)0x0061386Cu) return;
    /* 0.7.2: screen transitions off (Options; byte [0x67E4B4] 0): ferender_screenenter / screenexit start the step
       at 0, not 79, so the moving group is drawn once at its end place. For an exit that is x -640 (or +640), which
       the strips would show for that one frame. Nothing moves, so nothing to show. */
    if (!*(volatile uint8_t *)(uintptr_t)0x0067E4B4u) return;
    if (ty != 0 && ty != 1 && ty != 5 && ty != 6 && ty != 10 && ty != 11) return;   /* sideways only */
    if (*stride != 1280 || *(volatile uint32_t *)(uintptr_t)0x0062AF2Cu != *ptr || *(volatile uint32_t *)(uintptr_t)0x0062AEA0u != 640 ||
        *(volatile uint32_t *)(uintptr_t)0x0062AEA4u != 480) return;
    for (i = 0; i < 2; i++) {
        if (!g_fs_buf[i]) g_fs_buf[i] = (uint16_t *)HeapAlloc(GetProcessHeap(), 0, 640 * 480 * 2 * 2);
        if (!g_fs_buf[i]) return;
    }
    keep = *ptr;
    for (i = 0; i < 4; i++) {
        uint16_t *b = g_fs_buf[i >> 1] + (i & 1) * 640 * 480;
        uint16_t bg = (i & 1) ? 0xFFFFu : 0;
        for (n = 0; n < 640 * 480; n++) b[n] = bg;
        *ptr = (uint32_t)(uintptr_t)b;
        *(volatile uint32_t *)(uintptr_t)0x0062AF2Cu = (uint32_t)(uintptr_t)b;   /* the lock descriptor's copy */
        g_fs_pass = (i >> 1) ? -640 : 640;
        ((void (*)(void))(uintptr_t)g_fs_dlfn)();
        g_fs_pass = 0;
    }
    *ptr = keep;
    *(volatile uint32_t *)(uintptr_t)0x0062AF2Cu = keep;
    g_stats.fs_left = (long)(uintptr_t)g_fs_buf[0];
    g_stats.fs_right = (long)(uintptr_t)g_fs_buf[1];
    g_stats.fs_ready = 1;
    {
        static long last_type = -1;
        g_fs_n++;
        if (ty != last_type) LOG("front end slide: strips drawn (transition type %ld, step %ld)", ty,
                                 *(volatile long *)(uintptr_t)0x0066D918u);
        last_type = ty;
    }
}

__asm__(".text\n"
        /* the call at 0x48871B: the draw list, then the extra passes */
        "nba99_fs_dl:\n"
        "  call *nba99_fs_dlfn\n"
        MK_CCALL("nba99_fs_passes")
        "  ret\n"
        /* the calls at 0x489810 and 0x489863: drawlist_drawentry (eax = entry) */
        "nba99_fs_entry:\n"
        "  cmpl $0, nba99_fs_pass\n"
        "  jne 1f\n"
        "  jmp *nba99_fs_entryfn\n"
        "1:\n"
        "  pushal\n"
        "  pushl %eax\n"
        "  call nba99_fs_entry_c\n"
        "  addl $4, %esp\n"
        "  movl %eax, 28(%esp)\n"
        "  popal\n"
        "  testl %eax, %eax\n"
        "  jz 2f\n"
        "  jmp *nba99_fs_entryfn\n"
        "2:\n"
        "  ret\n");
extern "C" void fs_dl_t(void) __asm__("nba99_fs_dl");
extern "C" void fs_entry_t(void) __asm__("nba99_fs_entry");

static void feslide_setup(void)
{
    static const uint32_t at[3] = { 0x0048871Bu, 0x00489810u, 0x00489863u };
    static const uint32_t to[3] = { 0x004897D0u, 0x00489450u, 0x00489450u };
    uint8_t e[3][5], w[3][5];
    int i;
    g_stats.fs_ready = 0;
    if (!g_is_v11 || !g_ws_in || !GetPrivateProfileIntA("glide", "FrontEndSlide", 1, g_ini)) return;
    for (i = 0; i < 3; i++) {
        ws_rel(e[i], 0xE8, at[i], to[i]);
        ws_rel(w[i], 0xE8, at[i], (uint32_t)(uintptr_t)(i ? fs_entry_t : fs_dl_t));
        if (memcmp((const void *)(uintptr_t)at[i], e[i], 5)) { LOG("front end slide: code not as expected; off"); return; }
    }
    for (i = 2; i >= 0; i--)
        if (!patch_code(at[i], e[i], w[i], 5)) { LOG("front end slide: could not patch; off"); return; }
    LOG("front end slide: in (draw list 0x48871B, entries 0x489810 and 0x489863)");
}

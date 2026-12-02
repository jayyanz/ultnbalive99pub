/* ------------------------------------------------------------------------- */
/* Widescreen (0.7.0 work item F; v1.1 exe only)                             */
/*                                                                           */
/* Hor+: the game's 3D is drawn with a wider horizontal view at the same     */
/* vertical view, so a wide screen shows more of the court and arena with    */
/* nothing stretched. glide2x draws the widened 3D across the whole          */
/* window-shaped target ("wide layer") and everything else (HUD, menus,      */
/* portraits, the game's 640x480 picture) in the centred 4:3 area ("4:3      */
/* layer"), from the picture markers (markers.inc) and ws_wide.              */
/*                                                                           */
/* setrenderwindow 0x40BB40 (Watcom: EAX x0, EDX y0, EBX x1, ECX y1, stack:  */
/* view angle in degrees) builds the horizontal half-angle as               */
/* angle x 1/720 x (x1 - x0) / 640 turns with "fmul [0x5D40DC]" at 0x40BBF9; */
/* the vertical one reads the same constant at 0x40BC3E. So:                 */
/*   0x40BB40 entry (6 bytes, jmp + nop): our stub decides whether this     */
/*     window is widened, sets g_ws_k (the horizontal multiplier) and        */
/*     ws_wide, replays push esi / push edi / push ebp / sub esp,0x30 and    */
/*     jumps back to 0x40BB46;                                               */
/*   0x40BBFB: the address operand of that fmul (whole 6-byte instruction    */
/*     checked) points at g_ws_k. 0x5D40DC itself and the vertical fmul are  */
/*     not touched: the vertical view never changes.                         */
/* Widened when the aspect from glide2x (ws_aspect) is wider than 4:3, the   */
/* angle is 45.0, the window is the full height and the full width or a     */
/* split-screen half (0..320, 320..640: the 3-Point Shootout), and either   */
/* a match frame (front-end flag 0x673B6C clear, no front end over the       */
/* match) or the front end with ws_fe on. The replay inset (x 62..640), the  */
/* 22 degree portraits and every front end entered from a match stay as      */
/* shipped. The new half-angle is atan(tan(old) x r), r = aspect / (4/3),    */
/* which keeps the focal length in pixels: a point in the middle 4:3 area    */
/* lands where it did before.                                                */
/*                                                                           */
/* Front end: renderfebg never calls setrenderwindow, it draws with the      */
/* projection the last call left. The marker thunk on its call at 0x4889F7   */
/* (markers.inc) first calls ws_febg(): when the state the last call's saved */
/* arguments (0x63CC58 x0, 0x63CC5C x1, 0x63CC60 y0, 0x63CC64 y1, 0x63CC68   */
/* angle) should have differs from ws_wide (a match front end just started,  */
/* or the setting changed), setrenderwindow is called again with them.       */
/* With a 3D card the front end's still-picture path never runs: its test    */
/* at 0x4BCAD3 is checked as shipped (else the front end stays 4:3).         */
/*                                                                           */
/* Names, IDs, fatigue bars and edge arrows are 2D drawn at 3D positions     */
/* inside the wide layer. glide2x squeezes them about their own x (ws_anchor) */
/* while ws_flat is 1, so they keep their 4:3 width:                         */
/*   0x4A6CC2 call drawnames: ws_flat = 1 for the length of the call;        */
/*   0x4A253E drawnames' player loop head, "mov edx,[esp+0x4A]; xor eax,eax" */
/*     (6 bytes, call + nop): ws_anchor = the player's screen x (0x673830 +  */
/*     4 x player, the signed word at [esp+0x4C]), then both replayed;       */
/*   0x40B4AE call draw_arrow (EBX = x): ws_anchor = EBX, ws_flat = 1 for    */
/*     the length of the call;                                               */
/*   0x40BEF6, 0x40BF0E: renderworld's two drawrect3rash calls for the       */
/*     split-screen divider (x 317 width 6, x 318 width 4): ws_anchor = 320, */
/*     ws_flat = 1, so it stays 6 pixels wide.                               */
/* Everything goes in only when all three marker groups are in and every     */
/* site matches the v1.1 bytes. Rendering only: no game state is read or     */
/* written apart from the projection the game builds for its own drawing.    */
/* ------------------------------------------------------------------------- */
static_assert(offsetof(nba99_stats, ws_wide) == 156, "widescreen.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, ws_flat) == 164, "widescreen.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, ws_anchor) == 168, "widescreen.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, ws_title) == 192, "widescreen.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, cur_out) == 224, "widescreen.inc reads at fixed offsets");

#define WS_SRW      0x0040BB40u
#define WS_FMUL     0x0040BBF9u
#define WS_FE_FLAG  (*(volatile uint32_t *)0x00673B6Cu)
#define WS_SAVED    ((volatile int32_t *)0x0063CC58u)   /* x0, x1, y0, y1, angle (float) */
#define WS_REPLAY   (*(volatile uint8_t *)0x0061271Cu)  /* the Instant Replay screen is up (replay_init / replay_release) */

float g_ws_k __asm__("nba99_ws_k") = 1.0f / 720.0f;
uint32_t g_ws_back __asm__("nba99_ws_back") = 0x0040BB46u;
uint32_t g_ws_drawnames __asm__("nba99_ws_drawnames") = 0x004A24E0u;
uint32_t g_ws_draw_arrow __asm__("nba99_ws_draw_arrow") = 0x0040B100u;
uint32_t g_ws_drawrect __asm__("nba99_ws_drawrect") = 0x004A7840u;
uint32_t g_ws_ret[4] __asm__("nba99_ws_ret");
uint32_t g_ws_titlefn __asm__("nba99_ws_titlefn") = 0x004E82D0u;
uint32_t g_ws_loadfn __asm__("nba99_ws_loadfn") = 0x004C3890u;      /* simpleloadscreen */
#ifndef MK_CCALL   /* as in markers.inc (included after this file) */
#define MK_CCALL(fn) "  pushfl\n  pushal\n  subl $108, %esp\n  fnsave (%esp)\n  cld\n  call " fn "\n" \
                     "  frstor (%esp)\n  addl $108, %esp\n  popal\n  popfl\n"
#endif
uint32_t g_ws_mdraw __asm__("nba99_ws_mdraw") = 0x00486D40u;        /* mouse_draw */
static float g_ws_k0 = 1.0f / 720.0f;   /* the shipped multiplier (read from 0x5D40DC) */
static int g_ws_in;                     /* hooks in */
static int g_ws_fe_ok;                  /* the front end's still-picture path is as shipped */

/* the multiplier for this window; *wide = 1 when widened, *split = 1 for a split-screen half */
static float ws_k_for(float angle, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int *wide, int *split)
{
    float a = g_stats.ws_aspect;
    double r, w, old, nw;
    *wide = *split = 0;
    if (!g_ws_in || !(a > 4.0f / 3.0f + 0.001f)) return g_ws_k0;
    if (angle == 45.0f && WS_REPLAY && x0 == 62 && x1 == 640 && y0 == 0 && y1 == 419) {
        /* the replay screen laid out full width (common/nba99_wsmap.h): its window, 578 game pixels at
           4:3, is shown from the toolbar to the screen's right edge, 640 x r - 62 of them */
        r = (640.0 * a / (4.0 / 3.0) - 62.0) / 578.0;
        old = angle / 720.0 * 578.0 / 640.0;
        nw = atan(tan(old * 6.283185307179586) * r) / 6.283185307179586;
        *wide = 2;
        return (float)(nw / (angle * 578.0 / 640.0));
    }
    if (angle != 45.0f || y0 != 0 || y1 != 480) return g_ws_k0;
    if (!((x0 == 0 && x1 == 640) || (x0 == 0 && x1 == 320) || (x0 == 320 && x1 == 640))) return g_ws_k0;
    /* front ends, and since 0.7.0 RC 2 the ones over a match too (pause, between periods,
       from 30 Nov 2026), show the arena Hor+ like the main menu */
    if (WS_FE_FLAG || g_stats.fe_over_match) { if (!g_stats.ws_fe || !g_ws_fe_ok) return g_ws_k0; }
    r = a / (4.0 / 3.0);
    w = (double)(x1 - x0);
    old = angle / 720.0 * w / 640.0;                                  /* turns */
    nw = atan(tan(old * 6.283185307179586) * r) / 6.283185307179586;
    if (nw > 0.24) nw = 0.24;                                          /* the library clamps at 0.2472 */
    *wide = 1;
    *split = x1 - x0 != 640;
    return (float)(nw / (angle * w / 640.0));
}

/* the stub at setrenderwindow's entry calls this with the game's arguments */
extern "C" void __cdecl ws_srw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t angle_bits) __asm__("nba99_ws_srw_c");
extern "C" void __cdecl ws_srw(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t angle_bits)
{
    float angle;
    int wide, split;
    memcpy(&angle, &angle_bits, 4);
    g_ws_k = ws_k_for(angle, x0, y0, x1, y1, &wide, &split);
    g_stats.ws_wide = wide;
    g_stats.ws_replay = g_ws_in && g_stats.ws_aspect > 4.0f / 3.0f + 0.001f && WS_REPLAY;
    if (split) g_stats.ws_split = 1;   /* glide2x clears it at the swap */
    g_stats.ws_fov = wide ? (float)(g_ws_k * angle * (x1 - x0) / 640.0) : 0.0f;
    if (wide) {   /* once per aspect and kind (integers: no x87 precision in the compare) */
        static long logged[2];
        long am = (long)(g_stats.ws_aspect * 1000.0f + 0.5f);
        if (logged[split] != am) {
            logged[split] = am;
            LOG("widescreen: camera wider%s, aspect %.3f: half-angle %.2f degrees (view %.1f, shipped %.1f)",
                split ? " (split-screen half)" : "", (double)g_stats.ws_aspect, (double)g_stats.ws_fov * 360.0,
                (double)g_stats.ws_fov * 720.0, split ? 22.5 : 45.0);
        }
    }
#if NBA99_DEBUG
    {   /* the first calls of each kind, with the decision */
        static int n;
        static int32_t last[6];
        int32_t now[6];
        now[0] = x0; now[1] = y0; now[2] = x1; now[3] = y1; now[4] = (int32_t)angle_bits; now[5] = wide | (int32_t)(WS_FE_FLAG ? 2 : 0);
        if (n < 60 && memcmp(now, last, sizeof now)) {
            n++;
            memcpy(last, now, sizeof now);
            LOG("ws probe: setrenderwindow %ld..%ld x %ld..%ld, %.1f, %s%s: %s (k %.7f)", (long)x0, (long)x1, (long)y0, (long)y1,
                (double)angle, WS_FE_FLAG ? "front end" : "match", g_stats.fe_over_match ? " (from a match)" : "",
                wide == 2 ? "widened replay" : wide ? (split ? "widened half" : "widened") : "as shipped", (double)g_ws_k);
        }
    }
#endif
}

/* before each renderfebg (markers.inc, 0x4889F7): bring the projection in line with the rule */
extern "C" void __cdecl ws_febg(void) __asm__("nba99_ws_febg");
extern "C" void __cdecl ws_febg(void)
{
    int32_t x0, x1, y0, y1;
    uint32_t ab;
    float a;
    int wide, split;
    if (!g_ws_in) return;
    g_stats.ws_replay = g_stats.ws_aspect > 4.0f / 3.0f + 0.001f && WS_REPLAY;
    x0 = WS_SAVED[0]; x1 = WS_SAVED[1]; y0 = WS_SAVED[2]; y1 = WS_SAVED[3];
    ab = (uint32_t)WS_SAVED[4];
    memcpy(&a, &ab, 4);
    ws_k_for(a, x0, y0, x1, y1, &wide, &split);
    if (wide != g_stats.ws_wide) {
#if NBA99_DEBUG
        static int n;
        if (n++ < 20) LOG("ws probe: front end projection %s again before renderfebg", wide ? "widened" : "as shipped");
#endif
        nba99_wcall(WS_SRW, (uint32_t)x0, (uint32_t)y0, (uint32_t)x1, (uint32_t)y1, 1, ab, 0);
    }
}

__asm__(".text\n"
        /* setrenderwindow entry: [esp] = return address, [esp+4] = angle */
        "nba99_ws_srw:\n"
        "  pushfl\n"
        "  pushal\n"
        "  subl $108, %esp\n"
        "  fnsave (%esp)\n"
        "  pushl 148(%esp)\n"           /* 108 + 32 + 4 + 4: the angle */
        "  pushl %ecx\n"
        "  pushl %ebx\n"
        "  pushl %edx\n"
        "  pushl %eax\n"
        "  cld\n"
        "  call nba99_ws_srw_c\n"
        "  addl $20, %esp\n"
        "  frstor (%esp)\n"
        "  addl $108, %esp\n"
        "  popal\n"
        "  popfl\n"
        "  pushl %esi\n"                /* the replaced instructions */
        "  pushl %edi\n"
        "  pushl %ebp\n"
        "  subl $0x30, %esp\n"
        "  jmp *nba99_ws_back\n"
        /* 0x4A6CC2: drawnames squeezed */
        "nba99_ws_names:\n"
        "  movl $1, nba99_g_stats+164\n"
        "  popl nba99_ws_ret+0\n"
        "  call *nba99_ws_drawnames\n"
        "  movl $0, nba99_g_stats+164\n"
        "  pushl nba99_ws_ret+0\n"
        "  ret\n"
        /* 0x4A253E: the player loop head (EAX is cleared by the replayed xor, so it is free here) */
        "nba99_ws_name1:\n"
        "  movswl 0x50(%esp), %eax\n"   /* the game's [esp+0x4C]: the player number */
        "  movl 0x673830(,%eax,4), %eax\n"
        "  movl %eax, nba99_g_stats+168\n"
        "  movl 0x4E(%esp), %edx\n"     /* mov edx,[esp+0x4A] */
        "  xorl %eax, %eax\n"           /* xor eax,eax (flags as the game's) */
        "  ret\n"
        /* 0x40B4AE: an edge arrow at (EBX, ECX) */
        "nba99_ws_arrow:\n"
        "  movl %ebx, nba99_g_stats+168\n"
        "  movl $1, nba99_g_stats+164\n"
        "  popl nba99_ws_ret+4\n"
        "  call *nba99_ws_draw_arrow\n"
        "  movl $0, nba99_g_stats+164\n"
        "  pushl nba99_ws_ret+4\n"
        "  ret\n"
        /* 0x40BEF6, 0x40BF0E: the split-screen divider (the colour stays on the stack for drawrect3rash) */
        "nba99_ws_div:\n"
        "  movl $320, nba99_g_stats+168\n"
        "  movl $1, nba99_g_stats+164\n"
        "  popl nba99_ws_ret+8\n"
        "  call *nba99_ws_drawrect\n"
        "  movl $0, nba99_g_stats+164\n"
        "  pushl nba99_ws_ret+8\n"
        "  ret\n"
        /* 0x4CA2D2: start-up state 3, the title screen (glide2x crops it to fill a wide screen) */
        "nba99_ws_title:\n"
        "  movl $1, nba99_g_stats+192\n"
        "  popl nba99_ws_ret+12\n"
        "  call *nba99_ws_titlefn\n"
        "  movl $0, nba99_g_stats+192\n"
        "  pushl nba99_ws_ret+12\n"
        "  ret\n"
        /* 0x4022EE, 0x4F9FED: the loading screen after a match (the title picture again); the flag
           stays up while the game loads, glide2x clears it when the next screen draws */
        "nba99_ws_load:\n"
        "  movl $3, nba99_g_stats+192\n"
        "  jmp *nba99_ws_loadfn\n"
        /* 0x4886BD, 0x488720: mouse_draw, skipped while glide2x draws the cursor beyond the 4:3 area */
        "nba99_ws_cur:\n"
        MK_CCALL("nba99_mm_cur_sync")
        "  cmpl $0, nba99_g_stats+224\n"
        "  jne 1f\n"
        "  jmp *nba99_ws_mdraw\n"
        "1:\n"
        "  ret\n");
extern "C" void ws_srw_stub(void) __asm__("nba99_ws_srw");
extern "C" void ws_names_t(void) __asm__("nba99_ws_names");
extern "C" void ws_name1_t(void) __asm__("nba99_ws_name1");
extern "C" void ws_arrow_t(void) __asm__("nba99_ws_arrow");
extern "C" void ws_div_t(void) __asm__("nba99_ws_div");
extern "C" void ws_title_t(void) __asm__("nba99_ws_title");
extern "C" void ws_load_t(void) __asm__("nba99_ws_load");
extern "C" void ws_cur_t(void) __asm__("nba99_ws_cur");

static void ws_rel(uint8_t *b, uint8_t op, uint32_t site, uint32_t to)
{
    int32_t rel = (int32_t)(to - (site + 5));
    b[0] = op;
    memcpy(b + 1, &rel, 4);
}

static void widescreen_setup(void)
{
    static const uint8_t e_entry[6] = { 0x56, 0x57, 0x55, 0x83, 0xEC, 0x30 };
    static const uint8_t e_fmul[6] = { 0xD8, 0x0D, 0xDC, 0x40, 0x5D, 0x00 };
    static const uint8_t e_loop[6] = { 0x8B, 0x54, 0x24, 0x4A, 0x31, 0xC0 };
    static const uint8_t e_static[21] = { 0x84, 0xDB, 0x0F, 0x84, 0x55, 0x04, 0x00, 0x00, 0x83, 0x3D, 0xCC, 0xD1,
                                          0x5F, 0x00, 0x00, 0x0F, 0x85, 0x48, 0x04, 0x00, 0x00 };
    uint8_t e_names[5], e_arrow[5], w_names[5], w_arrow[5], w_entry[6], w_fmul[6], w_loop[6];
    uint8_t e_div1[5], e_div2[5], w_div1[5], w_div2[5];
    uint32_t k = (uint32_t)(uintptr_t)&g_ws_k;
    const long all = NBA99_MK_MATCH | NBA99_MK_FE | NBA99_MK_OVER;
    g_ws_in = 0;
    if (!g_is_v11) { LOG("widescreen: not the v1.1 exe; 4:3 only"); return; }
    if ((g_stats.markers & all) != all) { LOG("widescreen: picture markers not all in; 4:3 only"); return; }
    ws_rel(e_names, 0xE8, 0x004A6CC2u, 0x004A24E0u);
    ws_rel(e_arrow, 0xE8, 0x0040B4AEu, 0x0040B100u);
    ws_rel(e_div1, 0xE8, 0x0040BEF6u, 0x004A7840u);
    ws_rel(e_div2, 0xE8, 0x0040BF0Eu, 0x004A7840u);
    if (memcmp((const void *)(uintptr_t)WS_SRW, e_entry, 6) || memcmp((const void *)(uintptr_t)WS_FMUL, e_fmul, 6) ||
        memcmp((const void *)(uintptr_t)0x004A6CC2u, e_names, 5) || memcmp((const void *)(uintptr_t)0x004A253Eu, e_loop, 6) ||
        memcmp((const void *)(uintptr_t)0x0040B4AEu, e_arrow, 5) || memcmp((const void *)(uintptr_t)0x0040BEF6u, e_div1, 5) ||
        memcmp((const void *)(uintptr_t)0x0040BF0Eu, e_div2, 5)) {
        LOG("widescreen: code not as expected (setrenderwindow, drawnames, draw_arrows or the split divider); 4:3 only");
        return;
    }
    g_ws_fe_ok = !memcmp((const void *)(uintptr_t)0x004BCAD3u, e_static, 21);
    if (!g_ws_fe_ok) LOG("widescreen: front end still-picture test not as expected; the front end stays 4:3");
    memcpy(&g_ws_k0, (const void *)(uintptr_t)0x005D40DCu, 4);
    g_ws_k = g_ws_k0;
    /* the squeeze sites first, then the multiplier, then the entry hook that uses them */
    ws_rel(w_names, 0xE8, 0x004A6CC2u, (uint32_t)(uintptr_t)ws_names_t);
    ws_rel(w_arrow, 0xE8, 0x0040B4AEu, (uint32_t)(uintptr_t)ws_arrow_t);
    ws_rel(w_loop, 0xE8, 0x004A253Eu, (uint32_t)(uintptr_t)ws_name1_t);
    ws_rel(w_div1, 0xE8, 0x0040BEF6u, (uint32_t)(uintptr_t)ws_div_t);
    ws_rel(w_div2, 0xE8, 0x0040BF0Eu, (uint32_t)(uintptr_t)ws_div_t);
    w_loop[5] = 0x90;
    memcpy(w_fmul, e_fmul, 2);
    memcpy(w_fmul + 2, &k, 4);
    ws_rel(w_entry, 0xE9, WS_SRW, (uint32_t)(uintptr_t)ws_srw_stub);
    w_entry[5] = 0x90;
    if (!patch_code(0x004A6CC2u, e_names, w_names, 5) || !patch_code(0x004A253Eu, e_loop, w_loop, 6) ||
        !patch_code(0x0040B4AEu, e_arrow, w_arrow, 5) || !patch_code(0x0040BEF6u, e_div1, w_div1, 5) ||
        !patch_code(0x0040BF0Eu, e_div2, w_div2, 5) || !patch_code(WS_FMUL, e_fmul, w_fmul, 6)) {
        LOG("widescreen: could not patch the names, arrows or multiplier; 4:3 only");
        return;   /* those sites are harmless without the entry hook: g_ws_k stays as shipped */
    }
    {   /* the title screen marker: independent of the rest, harmless if missing */
        uint8_t e_t[5], w_t[5];
        ws_rel(e_t, 0xE8, 0x004CA2D2u, 0x004E82D0u);
        ws_rel(w_t, 0xE8, 0x004CA2D2u, (uint32_t)(uintptr_t)ws_title_t);
        if (!patch_code(0x004CA2D2u, e_t, w_t, 5)) LOG("widescreen: title screen call not as expected; title not cropped");
    }
    {   /* 0.7.0 RC 2: the loading screen after a match, the same picture */
        static const uint32_t at[2] = { 0x004022EEu, 0x004F9FEDu };
        uint8_t e_l[2][5], w_l[2][5];
        int i;
        for (i = 0; i < 2; i++) { ws_rel(e_l[i], 0xE8, at[i], 0x004C3890u); ws_rel(w_l[i], 0xE8, at[i], (uint32_t)(uintptr_t)ws_load_t); }
        if (memcmp((const void *)(uintptr_t)at[0], e_l[0], 5) || memcmp((const void *)(uintptr_t)at[1], e_l[1], 5) ||
            !patch_code(at[0], e_l[0], w_l[0], 5) || !patch_code(at[1], e_l[1], w_l[1], 5))
            LOG("widescreen: loading screen calls not as expected; loading screen not cropped");
    }
    {   /* 0.7.0 RC 2: the menu cursor may leave the 4:3 area: glide2x draws it there
           and the game skips its own; mouse_draw's flag and shape block must be as expected */
        static const uint8_t e_md[13] = { 0x53, 0x51, 0x52, 0x56, 0x57, 0x55, 0x80, 0x3D, 0xE0, 0x5F, 0x66, 0x00, 0x00 };
        uint8_t e_c1[5], e_c2[5], w_c1[5], w_c2[5];
        ws_rel(e_c1, 0xE8, 0x004886BDu, 0x00486D40u); ws_rel(w_c1, 0xE8, 0x004886BDu, (uint32_t)(uintptr_t)ws_cur_t);
        ws_rel(e_c2, 0xE8, 0x00488720u, 0x00486D40u); ws_rel(w_c2, 0xE8, 0x00488720u, (uint32_t)(uintptr_t)ws_cur_t);
        g_stats.cur_out = 0;
        if (memcmp((const void *)(uintptr_t)0x00486D40u, e_md, 13) ||
            memcmp((const void *)(uintptr_t)0x004886BDu, e_c1, 5) || memcmp((const void *)(uintptr_t)0x00488720u, e_c2, 5) ||
            !patch_code(0x004886BDu, e_c1, w_c1, 5) || !patch_code(0x00488720u, e_c2, w_c2, 5))
            LOG("widescreen: mouse_draw not as expected; the menu cursor stays in the 4:3 area");
        else
            g_stats.cur_addr = 0x00665FE0;
    }
    g_ws_in = 1;
    if (!patch_code(WS_SRW, e_entry, w_entry, 6)) { g_ws_in = 0; LOG("widescreen: could not hook setrenderwindow; 4:3 only"); return; }
    LOG("widescreen: in (setrenderwindow 0x40BB40, multiplier 0x40BBFB, names 0x4A6CC2/0x4A253E, edge arrows 0x40B4AE, divider 0x40BEF6/0x40BF0E)%s",
        g_ws_fe_ok ? "" : "; front end 4:3");
}

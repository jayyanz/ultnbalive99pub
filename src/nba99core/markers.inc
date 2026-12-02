/* ------------------------------------------------------------------------- */
/* Picture markers (0.7.0 work item B; v1.1 exe only)                        */
/*                                                                           */
/* glide2x only sees triangles. To treat the match 3D, the 2D on top of it   */
/* and the front ends differently (filtering, anti-aliasing, widescreen     */
/* layers), it needs to know which part of a frame the game is drawing.     */
/* These thunks set fields in the shared statistics (common/nba99_stats.h)  */
/* around EA's own calls; glide2x clears the per-frame ones at every swap.  */
/*                                                                           */
/* Match frame (renderframe 0x40BF60, NBA99_MK_MATCH):                       */
/*   0x40BFA1 call renderworld       match_3d = 1 before, draw_2d = 1 after; */
/*                                   mk_frame() before (game-thread settings) */
/*   0x40C00D call draw_arrows       ws_hud = 1 after (the edge arrows are   */
/*                                   placed in the wide picture, 0.7.0 F)    */
/*   0x40C012 call overlay_updateall draw_2d, ws_hud = 1 before              */
/*   0x40C034 call renderhead        draw_2d, ws_hud = 1 before              */
/*   0x40C21F jmp renderworld        match_3d = 1 (drawview_nooverlays,      */
/*                                   between periods: world only)            */
/* Front end (NBA99_MK_FE):                                                  */
/*   0x4889F7 call renderfebg        draw_2d, ws_hud = 1 after the call that */
/*                                   returns 0 (the game repeats the call    */
/*                                   while it returns non-zero: more arena   */
/*                                   stages to draw; seen in Wine on the     */
/*                                   first pause frame). Before each call:   */
/*                                   ws_febg() (widescreen.inc) re-applies   */
/*                                   the projection when it should change.   */
/*   0x4BC9C0 call ferender_updateportraits (in drawfeplayers): draw_2d,     */
/*                                   ws_hud = 1 before: portrait frames,     */
/*                                   heads and text are 4:3, the 3D player   */
/*                                   drawn just before stays in the arena    */
/* Front ends from inside a match (NBA99_MK_OVER): fe_over_match = 1 for    */
/* the length of the call, 0 after it returns (also on the quit path):       */
/*   0x42EB54 call pause_overlay     (dopause: the pause menu, replays)     */
/*   0x42F41C call domainloop        (betweenperiods)                        */
/*   0x430056 call go_to_frontend    (dogame: end of game, 0x3E)             */
/*                                                                           */
/* Each world or arena render first clears draw_2d and ws_hud: the game can */
/* draw the background twice before one swap (seen in Wine on the first     */
/* frame of a front end entered from a match), and every pass is 3D.        */
/*                                                                           */
/* Every site is a 5-byte rel32 call (or the 0x40C21F jmp) checked byte for  */
/* byte; a group goes in only when all its sites match, and                  */
/* stats.markers says which groups are in. The thunks change no register     */
/* and no flag (plain movl stores). A thunk that does something after EA's   */
/* function returns keeps the game's return address in its own slot, so EA's */
/* function sees its stack exactly as the game set it up (Watcom: the callee */
/* pops its stack arguments). None of these calls is re-entered.             */
/* Rendering only: no game state is read or written.                         */
/* ------------------------------------------------------------------------- */
static_assert(offsetof(nba99_stats, markers) == 136, "markers.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, match_3d) == 140, "markers.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, draw_2d) == 144, "markers.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, ws_hud) == 148, "markers.inc stores at fixed offsets");
static_assert(offsetof(nba99_stats, fe_over_match) == 152, "markers.inc stores at fixed offsets");

/* EA's functions the thunks go on to */
uint32_t g_mk_renderworld __asm__("nba99_mk_renderworld") = 0x0040BE00u;
uint32_t g_mk_draw_arrows __asm__("nba99_mk_draw_arrows") = 0x0040B260u;
uint32_t g_mk_overlay __asm__("nba99_mk_overlay") = 0x00412AF0u;
uint32_t g_mk_renderhead __asm__("nba99_mk_renderhead") = 0x004B0120u;
uint32_t g_mk_renderfebg __asm__("nba99_mk_renderfebg") = 0x004BCA50u;
uint32_t g_mk_portraits __asm__("nba99_mk_portraits") = 0x00488220u;
uint32_t g_mk_pause __asm__("nba99_mk_pause") = 0x0046C500u;
uint32_t g_mk_domainloop __asm__("nba99_mk_domainloop") = 0x004CA940u;
uint32_t g_mk_gofe __asm__("nba99_mk_gofe") = 0x0046C4B0u;
/* the game's return address, one slot per thunk that runs code after EA's function */
uint32_t g_mk_ret[6] __asm__("nba99_mk_ret");

#define MK_AFTER(name, slot, fn, before, after) \
        name ":\n" before \
        "  popl nba99_mk_ret+" #slot "\n" \
        "  call *" fn "\n" after \
        "  pushl nba99_mk_ret+" #slot "\n" \
        "  ret\n"
#define MK_SET(off, v) "  movl $" #v ", nba99_g_stats+" #off "\n"
/* a C call with every register, the flags and the whole FPU state kept as the game had them */
#define MK_CCALL(fn) "  pushfl\n  pushal\n  subl $108, %esp\n  fnsave (%esp)\n  cld\n  call " fn "\n" \
                     "  frstor (%esp)\n  addl $108, %esp\n  popal\n  popfl\n"

/* start of every match world render (renderframe), on the game thread: settings that must
   change between frames are applied here (distance detail; 0.7.0 F adds widescreen) */
extern "C" void __cdecl mk_frame(void) __asm__("nba99_mk_frame");
extern "C" void __cdecl mk_frame(void)
{
    detail_apply();
}

__asm__(".text\n"
        MK_AFTER("nba99_mk_world", 0, "nba99_mk_renderworld", MK_SET(140, 1) MK_SET(144, 0) MK_SET(148, 0) MK_CCALL("nba99_mk_frame"), MK_SET(144, 1))
        MK_AFTER("nba99_mk_arrows", 4, "nba99_mk_draw_arrows", "", MK_SET(148, 1))
        "nba99_mk_overlay_t:\n" MK_SET(144, 1) MK_SET(148, 1) "  jmp *nba99_mk_overlay\n"
        "nba99_mk_head_t:\n" MK_SET(144, 1) MK_SET(148, 1) "  jmp *nba99_mk_renderhead\n"
        "nba99_mk_world_only:\n" MK_SET(140, 1) MK_SET(144, 0) MK_SET(148, 0) "  jmp *nba99_mk_renderworld\n"
        /* renderfebg is called again while it returns non-zero (more stages to draw): the marker goes
           up only once it returns 0. The game tests EAX straight after the call, so the flags are free. */
        MK_AFTER("nba99_mk_febg", 8, "nba99_mk_renderfebg", MK_SET(144, 0) MK_SET(148, 0) MK_CCALL("nba99_ws_febg"), "  testl %eax, %eax\n  jnz 1f\n" MK_SET(144, 1) MK_SET(148, 1) "1:\n")
        "nba99_mk_portraits_t:\n" MK_SET(144, 1) MK_SET(148, 1) "  jmp *nba99_mk_portraits\n"
        MK_AFTER("nba99_mk_pause_t", 12, "nba99_mk_pause", MK_SET(152, 1), MK_SET(152, 0))
        MK_AFTER("nba99_mk_periods_t", 16, "nba99_mk_domainloop", MK_SET(152, 1), MK_SET(152, 0))
        MK_AFTER("nba99_mk_endgame_t", 20, "nba99_mk_gofe", MK_SET(152, 1), MK_SET(152, 0)));
extern "C" void mk_world(void) __asm__("nba99_mk_world");
extern "C" void mk_arrows(void) __asm__("nba99_mk_arrows");
extern "C" void mk_overlay_t(void) __asm__("nba99_mk_overlay_t");
extern "C" void mk_head_t(void) __asm__("nba99_mk_head_t");
extern "C" void mk_world_only(void) __asm__("nba99_mk_world_only");
extern "C" void mk_febg(void) __asm__("nba99_mk_febg");
extern "C" void mk_portraits_t(void) __asm__("nba99_mk_portraits_t");
extern "C" void mk_pause_t(void) __asm__("nba99_mk_pause_t");
extern "C" void mk_periods_t(void) __asm__("nba99_mk_periods_t");
extern "C" void mk_endgame_t(void) __asm__("nba99_mk_endgame_t");

typedef struct {
    uint32_t site;          /* address of the call (E8) or jmp (E9) */
    uint8_t op;             /* 0xE8 or 0xE9 */
    uint32_t target;        /* EA's function it goes to now */
    void (*thunk)(void);
    int group;              /* NBA99_MK_* */
    const char *what;
} mk_site;

static const mk_site k_mk_sites[] = {
    { 0x0040BFA1u, 0xE8, 0x0040BE00u, mk_world,       NBA99_MK_MATCH, "renderframe: renderworld" },
    { 0x0040C00Du, 0xE8, 0x0040B260u, mk_arrows,      NBA99_MK_MATCH, "renderframe: draw_arrows" },
    { 0x0040C012u, 0xE8, 0x00412AF0u, mk_overlay_t,   NBA99_MK_MATCH, "renderframe: overlay_updateall" },
    { 0x0040C034u, 0xE8, 0x004B0120u, mk_head_t,      NBA99_MK_MATCH, "renderframe: renderhead" },
    { 0x0040C21Fu, 0xE9, 0x0040BE00u, mk_world_only,  NBA99_MK_MATCH, "drawview_nooverlays: renderworld" },
    { 0x004889F7u, 0xE8, 0x004BCA50u, mk_febg,        NBA99_MK_FE,    "ferender_updatebackground: renderfebg" },
    { 0x004BC9C0u, 0xE8, 0x00488220u, mk_portraits_t, NBA99_MK_FE,    "drawfeplayers: ferender_updateportraits" },
    { 0x0042EB54u, 0xE8, 0x0046C500u, mk_pause_t,     NBA99_MK_OVER,  "dopause: pause_overlay" },
    { 0x0042F41Cu, 0xE8, 0x004CA940u, mk_periods_t,   NBA99_MK_OVER,  "betweenperiods: domainloop" },
    { 0x00430056u, 0xE8, 0x0046C4B0u, mk_endgame_t,   NBA99_MK_OVER,  "dogame: go_to_frontend (end of game)" },
};
#define MK_NSITES ((int)(sizeof k_mk_sites / sizeof k_mk_sites[0]))

static void mk_bytes(uint8_t *b, uint8_t op, uint32_t site, uint32_t to)
{
    int32_t rel = (int32_t)(to - (site + 5));
    b[0] = op;
    memcpy(b + 1, &rel, 4);
}

static void markers_setup(void)
{
    static const int groups[3] = { NBA99_MK_MATCH, NBA99_MK_FE, NBA99_MK_OVER };
    static const char *const gname[3] = { "match frame", "front end", "front ends from a match" };
    uint8_t e[5], w[5];
    int g, i, ok;
    g_stats.markers = 0;
    if (!g_is_v11) { LOG("markers: not the v1.1 exe; no picture markers (0.7.0 picture changes off)"); return; }
    for (g = 0; g < 3; g++) {
        ok = 1;
        for (i = 0; i < MK_NSITES; i++) {
            const mk_site *s = &k_mk_sites[i];
            if (s->group != groups[g]) continue;
            mk_bytes(e, s->op, s->site, s->target);
            if (memcmp((const void *)(uintptr_t)s->site, e, 5)) {
                LOG("markers: %s code at 0x%08lX (%s) not as expected", gname[g], (unsigned long)s->site, s->what);
                ok = 0;
            }
        }
        if (!ok) { LOG("markers: %s markers not in", gname[g]); continue; }
        for (i = 0; i < MK_NSITES; i++) {
            const mk_site *s = &k_mk_sites[i];
            if (s->group != groups[g]) continue;
            mk_bytes(e, s->op, s->site, s->target);
            mk_bytes(w, s->op, s->site, (uint32_t)(uintptr_t)s->thunk);
            if (!patch_code(s->site, e, w, 5)) { ok = 0; LOG("markers: could not patch 0x%08lX (%s)", (unsigned long)s->site, s->what); }
        }
        if (ok) g_stats.markers |= groups[g];
    }
    LOG("markers: in: %s%s%s%s", g_stats.markers & NBA99_MK_MATCH ? "match frame " : "",
        g_stats.markers & NBA99_MK_FE ? "front end " : "", g_stats.markers & NBA99_MK_OVER ? "front ends from a match" : "",
        g_stats.markers ? "" : "none");
}

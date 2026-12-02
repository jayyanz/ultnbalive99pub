/* ------------------------------------------------------------------------- */
/* Distance detail for players (0.7.0 work item C; v1.1 exe only)           */
/*                                                                           */
/* miplevel 0x4AC330 (called by draw3dplayer3rash and drawreflections3rash)  */
/* gives each player a level L from his camera-space depth (float at         */
/* 0x671838 + 36 x player): 0 below 1800.0 (float 0x5DAD60), 1 below 3600.0  */
/* (0x5DAD64), else 2; it returns the dword 0x6144F4 instead when that is    */
/* not -1 (EA's own developer override, -1 as shipped, written by no code). */
/* L picks the player's texture; draw3dplayer3rash picks the model from it:  */
/* M = Player Detail (byte 0x6811F4, the Details screen's row) + 1 - L       */
/* (low3r, med3r, main3r, high3r for M 0 to 3), or 0 when Player Detail is   */
/* 0. On High, nobody beyond 3600 gets more than med3r.                      */
/*                                                                           */
/* [nba99] DistanceDetail (default full):                                    */
/*   full      every player gets high3r and his largest texture at any       */
/*             distance, whatever the game's Player Detail row says: the two */
/*             reads of 0x6811F4 in draw3dplayer3rash (cmp at 0x4AC80C, mov  */
/*             at 0x4ACBEA; whole instructions checked) read our byte (2)    */
/*             and 0x6144F4 = 0 (EA's forced level 0).                       */
/*   auto      EA's switch points scaled to our picture: 1800 and 3600 x     */
/*             render height / 480 (glide2x's stats render_h; 480 with the   */
/*             CRT filter on); the game's Player Detail row decides.         */
/*   original  as shipped.                                                   */
/* Applied on the game thread at the start of each match world render       */
/* (markers.inc mk_frame), so a changed setting or picture height takes     */
/* effect from the next match frame and never while a player is drawn.     */
/* Rendering only: these values feed nothing but the model and texture      */
/* choice (research B2/B5); replays keep writing 0x6811F4 as before.        */
/* ------------------------------------------------------------------------- */
#define DD_CMP_SITE   0x004AC80Cu   /* cmp byte [0x6811F4], 0 (7 bytes; operand at +2) */
#define DD_MOV_SITE   0x004ACBEAu   /* mov al, [0x6811F4] (5 bytes; operand at +1) */
#define DD_PLAYER_DETAIL 0x006811F4u
#define DD_NEAR       0x005DAD60u   /* 1800.0 */
#define DD_FAR        0x005DAD64u   /* 3600.0 */
#define DD_FORCED     0x006144F4u   /* -1 = none */

enum { DD_ORIGINAL = 0, DD_AUTO = 1, DD_FULL = 2 };
static const char *const k_dd_name[3] = { "original", "auto", "full" };

static int g_dd_ok;                       /* sites and values as expected */
static volatile long g_dd_want = -1;      /* mode asked for (setup, options page); -1 = not read yet */
static int g_dd_mode = -1;                /* mode in force */
static long g_dd_h = -1;                  /* render height the Auto values were made for */
static uint8_t g_dd_byte = 2;             /* what draw3dplayer3rash reads as Player Detail in Full */

static int dd_mode_ini(void)
{
    char v[16];
    GetPrivateProfileStringA("nba99", "DistanceDetail", "full", v, sizeof v, g_ini);
    if (!lstrcmpiA(v, "original") || !lstrcmpA(v, "0")) return DD_ORIGINAL;
    if (!lstrcmpiA(v, "auto") || !lstrcmpA(v, "1")) return DD_AUTO;
    return DD_FULL;
}

/* point both Player Detail reads at 'to' (0x6811F4 or our byte) */
static int dd_point_reads(uint32_t to)
{
    uint8_t ec[7] = { 0x80, 0x3D, 0, 0, 0, 0, 0x00 }, wc[7];
    uint8_t em[5] = { 0xA0, 0, 0, 0, 0 }, wm[5];
    uint32_t cur;
    memcpy(&cur, (const void *)(uintptr_t)(DD_CMP_SITE + 2), 4);   /* whichever is there now */
    memcpy(ec + 2, &cur, 4); memcpy(wc, ec, 7); memcpy(wc + 2, &to, 4);
    memcpy(em + 1, &cur, 4); memcpy(wm, em, 5); memcpy(wm + 1, &to, 4);
    if (cur == to) return 1;
    return patch_code(DD_CMP_SITE, ec, wc, 7) && patch_code(DD_MOV_SITE, em, wm, 5);
}

/* on the game thread: make the exe's values match the wanted mode and picture height */
static void detail_apply(void)
{
    long want = g_dd_want, h = g_stats.render_h;
    float nearz = 1800.0f, farz = 3600.0f;
    int32_t forced = -1;
    if (!g_dd_ok) return;
    if (want < 0) want = g_dd_want = dd_mode_ini();
    if (want == g_dd_mode && (want != DD_AUTO || h == g_dd_h)) return;
    if (want == DD_AUTO && h > 480) { nearz *= (float)h / 480.0f; farz *= (float)h / 480.0f; }
    if (want == DD_FULL) forced = 0;
    if (!dd_point_reads(want == DD_FULL ? (uint32_t)(uintptr_t)&g_dd_byte : DD_PLAYER_DETAIL)) {
        LOG("distance detail: could not change the Player Detail reads; left as they are");
        g_dd_ok = 0;
        return;
    }
    *(volatile float *)(uintptr_t)DD_NEAR = nearz;   /* DGROUP: writable */
    *(volatile float *)(uintptr_t)DD_FAR = farz;
    *(volatile int32_t *)(uintptr_t)DD_FORCED = forced;
    if (want == DD_FULL) LOG("distance detail: full (every player high3r with his largest texture at any distance)");
    else if (want == DD_AUTO) LOG("distance detail: auto (switch points %.0f and %.0f for a %ld-line picture; the game's Player Detail row decides)",
                                  nearz, farz, h > 480 ? h : 480L);
    else LOG("distance detail: original (as shipped)");
    g_dd_mode = (int)want;
    g_dd_h = h;
}

/* the options page changed DistanceDetail: applied at the next match frame (game thread) */
static void detail_reload(void)
{
    if (g_dd_ok) g_dd_want = dd_mode_ini();
}

/*
 * EA's key clash (0.7.0, decision 7): in the Details table, entry 3 (front end Reflections, 0x681140)
 * and entry 4 (Glass Reflections) both save and load under "glassreflections_fe" (one string,
 * 0x5DCFE0), so the menus' Reflections row always comes back with the Glass Reflections value.
 * [nba99] ReflectionsKey=fixed (default) points entry 3's key at "reflections_fe" (the pointer at
 * 0x615484, in DGROUP); =ea leaves it as shipped. Set before the game reads nba99.ini.
 */
static const char k_refl_key[] = "reflections_fe";
static void reflkey_setup(void)
{
    char v[16];
    const uint32_t ea_key = 0x005DCFE0u;
    volatile uint32_t *slot = (volatile uint32_t *)(uintptr_t)0x00615484u;
    if (!g_is_v11) return;
    GetPrivateProfileStringA("nba99", "ReflectionsKey", "fixed", v, sizeof v, g_ini);
    if (!lstrcmpiA(v, "ea")) { LOG("details: menu Reflections row saved as EA's \"glassreflections_fe\" (ReflectionsKey=ea)"); return; }
    if (*slot != ea_key || *(volatile uint32_t *)(uintptr_t)0x006154F4u != ea_key ||
        memcmp((const void *)(uintptr_t)ea_key, "glassreflections_fe", 20)) {
        LOG("details: the Details table is not as expected; key clash left as shipped");
        return;
    }
    *slot = (uint32_t)(uintptr_t)k_refl_key;
    LOG("details: menu Reflections row saved under its own key \"reflections_fe\" (EA's clash with Glass Reflections fixed)");
}

static void detail_setup(void)
{
    static const uint8_t ec[7] = { 0x80, 0x3D, 0xF4, 0x11, 0x68, 0x00, 0x00 };
    static const uint8_t em[5] = { 0xA0, 0xF4, 0x11, 0x68, 0x00 };
    float a, b;
    int32_t f;
    if (!g_is_v11) { LOG("distance detail: not the v1.1 exe; as shipped"); return; }
    memcpy(&a, (const void *)(uintptr_t)DD_NEAR, 4);
    memcpy(&b, (const void *)(uintptr_t)DD_FAR, 4);
    memcpy(&f, (const void *)(uintptr_t)DD_FORCED, 4);
    if (memcmp((const void *)(uintptr_t)DD_CMP_SITE, ec, 7) || memcmp((const void *)(uintptr_t)DD_MOV_SITE, em, 5) ||
        a != 1800.0f || b != 3600.0f || f != -1) {
        LOG("distance detail: the exe differs from what was expected; as shipped");
        return;
    }
    if (!(g_stats.markers & NBA99_MK_MATCH)) { LOG("distance detail: needs the match frame markers; as shipped"); return; }
    g_dd_ok = 1;
    g_dd_want = dd_mode_ini();
    LOG("distance detail: %s from the first match frame", k_dd_name[g_dd_want]);
}

/* ------------------------------------------------------------------------- */
/* Skip the start-up screens (0.6.0; v1.1 exe only)                          */
/*                                                                           */
/* Start-up runs front-end states 1 (licence screen, license_screen          */
/* 0x4E8450, returns 2), 2 (the EA Sports and NBA movies), 3 (the title      */
/* screen, which does not wait for a key) and 4 (the main menu). NBA Live 99 */
/* has no exit credits: View Credits is only a button on the quit pop-up.    */
/*                                                                           */
/*  - [nba99] SkipLicence=1 (default): state 1's call to license_screen      */
/*    (0x4CA221) goes to our thunk, which answers 2 (the movies next)        */
/*    without showing the screen or waiting for a key.                       */
/*  - [nba99] SkipIntros=1 (default): state 2 loads 'easports.mad' at        */
/*    0x4CA25A; that goes to our thunk, which jumps past both play_movie     */
/*    calls to 0x4CA272, where the state carries on to the title screen.     */
/*    Only on the start-up path: the idle demo also uses state 2 (demo flag  */
/*    [0x63E690], in DL here) and keeps its movies.                          */
/* Both are read at start; a change in the options menu applies at the next  */
/* start.                                                                    */
/* ------------------------------------------------------------------------- */
#define SK_LICENCE_SITE 0x004CA221u   /* call license_screen */
#define SK_LICENCE_FN   0x004E8450u
#define SK_MOVIE_SITE   0x004CA25Au   /* mov eax, offset 'easports.mad' */
#define SK_MOVIE_NAME   0x005DCC4Cu
#define SK_MOVIE_ON     0x004CA25Fu   /* call play_movie (the EA Sports movie) */
#define SK_MOVIE_PAST   0x004CA272u   /* after the second play_movie */

uint32_t g_sk_licence_fn __asm__("nba99_sk_licence_fn") = SK_LICENCE_FN;
uint32_t g_sk_movie_on __asm__("nba99_sk_movie_on") = SK_MOVIE_ON;
uint32_t g_sk_movie_past __asm__("nba99_sk_movie_past") = SK_MOVIE_PAST;
__asm__(".text\n"
        "nba99_sk_licence_thunk:\n"     /* called in place of license_screen */
        "  movl $2, %eax\n"             /* the next state: the movies */
        "  ret\n"
        "nba99_sk_movie_thunk:\n"       /* jumped to in place of mov eax, 'easports.mad' */
        "  testb %dl, %dl\n"            /* the idle demo: its movies as made */
        "  jne 1f\n"
        "  jmp *nba99_sk_movie_past\n"
        "1:\n"
        "  movl $0x5DCC4C, %eax\n"
        "  jmp *nba99_sk_movie_on\n");
extern "C" void sk_licence_thunk(void) __asm__("nba99_sk_licence_thunk");
extern "C" void sk_movie_thunk(void) __asm__("nba99_sk_movie_thunk");

static void skip_screens_setup(void)
{
    uint8_t e[5], w[5];
    int32_t rel;
    uint32_t name = SK_MOVIE_NAME;
    int lic = ini_int("SkipLicence", 1), intro = ini_int("SkipIntros", 1);
    if (!g_is_v11) { if (lic || intro) LOG("skip screens: not the v1.1 exe; off"); return; }
    if (lic) {
        rel = (int32_t)(SK_LICENCE_FN - (SK_LICENCE_SITE + 5));
        e[0] = 0xE8; memcpy(e + 1, &rel, 4);
        rel = (int32_t)((uintptr_t)sk_licence_thunk - (SK_LICENCE_SITE + 5));
        w[0] = 0xE8; memcpy(w + 1, &rel, 4);
        LOG("skip screens: licence screen %s", patch_code(SK_LICENCE_SITE, e, w, 5) ? "skipped" : "code not as expected; shown");
    } else LOG("skip screens: licence screen shown (SkipLicence=0)");
    if (intro) {
        e[0] = 0xB8; memcpy(e + 1, &name, 4);
        rel = (int32_t)((uintptr_t)sk_movie_thunk - (SK_MOVIE_SITE + 5));
        w[0] = 0xE9; memcpy(w + 1, &rel, 4);
        LOG("skip screens: intro movies %s", patch_code(SK_MOVIE_SITE, e, w, 5) ? "skipped" : "code not as expected; shown");
    } else LOG("skip screens: intro movies shown (SkipIntros=0)");
}

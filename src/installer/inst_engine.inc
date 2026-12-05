/*
 * inst_engine.inc - the installer's work, without its window: used by installer.cpp on Windows
 * and by the cloud test (test/inst_test.cpp) on Linux.
 *
 * What it does (0.5.0 decisions):
 *  1. Checks everything before writing anything: the source (a disc or mounted image, a folder
 *     holding the game, or an image file) has the files the game needs; EA's v1.1 patch is the
 *     known file (size and SHA-256) and unpacks cleanly; the destination is empty (new install)
 *     or holds an install (repair); our release files are built into the installer.
 *  2. Copies the disc's \NBA99\ folder, except SHLWAPI.DLL and WININET.DLL (1998 Windows files),
 *     and with EA's EACSND.DLL written as eacsnd_ea.dll (our eacsnd.dll takes its name; only the
 *     Debug sound log uses EA's). Makes the empty folders the 1998 setup made.
 *  3. Unpacks the patch over it and checks NBAWIN.EXE is then the v1.1 exe.
 *  4. Builds both roster sets (rosters\shipped, rosters\patch: dbdata, origdb, saves) from the
 *     disc's and the patch's tables and our roster data files (Jordan; the 12 cut players).
 *  5. Writes the file fixes: speech names (Krajcarski, Olthuis) and Jordan's base files.
 *  5b. Builds Jordan's demo files (0.5.1): with the user's NBA Live 2000 demo, his head (two
 *     detail levels), face and portrait; always, his arena announcer entry (two calls spliced
 *     from the disc's arena bank, and the excited intro from the NBA Live 2001 demo, or the
 *     surname alone without it). Both demos are optional and checked by size and SHA-256.
 *     A repair without a demo keeps what an earlier run built from it ([rosters] JordanArt and
 *     JordanIntro in nba99fix.ini record what was built).
 *  6. Writes our release files (built into the installer, so it needs nothing next to it) and
 *     nba99fix.ini with the roster set chosen.
 * A repair does the same over an existing install (one made by this installer or by the README
 * steps of 0.1.0 to 0.4.0) but keeps the user's working tables (DBDATA, rosters\*\dbdata), saves
 * and settings: origdb folders and game files are rebuilt, nba99fix.ini only gets [rosters] Set.
 * Nothing is written outside the destination folder, and nothing to the registry.
 *
 * Needs inst_fs.inc, and the common readers (sha256, viv, inflate, zipread, isoread, cabread,
 * rosterdb, filefix, speechfix, jordanbase, refpack, jordan2000, headconv, utk.h, utkenc.inc,
 * jordanspeech) included first.
 */
#include <stdarg.h>

#define INST_EXE_V11_SIZE 2488320u
#define INST_EXE_V11_SHA "3563b929b75379df3d93468d1c957b742f17b2a708098b7cfbeeac3fda51287d"
#define INST_PATCH_SIZE 6990336u
#define INST_PATCH_SHA "739f383c417eae0d83a853f6eace6311307291a406d9fab48fece6f814e11a0f"
#define INST_DEMO2000_SIZE 34469327u      /* NBADEMOG.EXE, the NBA Live 2000 demo */
#define INST_DEMO2000_SHA "e0ca86f6f2745a33ed0aa8d957428c6c8d2976ba57768d4d51acc7d1561462e9"
#define INST_D2K_PLRDATA "demo/Art/INGAME/PLAYERS/plrdata.viv"
#define INST_D2K_UHIGH3R "demo/Art/INGAME/ANIMS/uhigh3r.bin"
#ifdef _WIN32
#define INST_VFMT _vsnprintf
#define INST_FMT _snprintf
#else
#define INST_VFMT vsnprintf
#define INST_FMT snprintf
#endif

/* files the source must have (from the game folder); the copy takes the whole folder */
static const char *const k_inst_required[] = {
    "NBAWIN.EXE", "CTRLS.DLL", "EACSND.DLL", "FONTRES.DLL", "INPDEVS.INI", "MOUSE.FSH", "3RASH\\VOODOOA.DLL",
    "ART\\INGAME\\PLAYERS\\PLRDATA.VIV", "ART\\INGAME\\MISC\\POTATO.VIV", "ART\\INGAME\\ANIMS\\HIGH3R.BIN",
    "ART\\INGAME\\ANIMS\\MAIN3R.BIN",
    "SPEECH\\PLAYSPCH\\PLYRHDRS.VIV", "SPEECH\\PLAYSPCH\\PLYRDATA.VIV",
    "SPEECH\\GAMESPCH\\PLYRHDRS.VIV", "SPEECH\\GAMESPCH\\PLYRDATA.VIV",
    "ORIGDB\\PLAYERS.DBF", "ORIGDB\\CAREER.DBF", "ORIGDB\\TEAMS.DBF", "ORIGDB\\SCHOOLS.DBF", "ORIGDB\\LOCATION.DBF",
    "ORIGDB\\INJURY.DBF", "ORIGDB\\GMRESULT.DBF", "ORIGDB\\INJURLOG.DBF", "ORIGDB\\TRADELOG.DBF",
    "ORIGDB\\PLAYSTAT.DBF", "ORIGDB\\TMCAREER.DBF", "ORIGDB\\SEASONL.DBF", "ORIGDB\\SEASONM.DBF", "ORIGDB\\SEASONS.DBF",
    "DBDATA\\PLAYERS.DBF", "DBDATA\\CAREER.DBF", "DBDATA\\TEAMS.DBF",
    NULL };
/* left out of the copy */
static const char *const k_inst_skip[] = { "SHLWAPI.DLL", "WININET.DLL", NULL };
/* the empty folders EA's setup made */
static const char *const k_inst_dirs[] = { "SAVES", "art\\ingame\\players\\user", "art\\frontend\\foregrnd\\logos\\user",
    "speech\\gamespch\\user", "speech\\playspch\\user", "logs", NULL };
/* the tables "reset rosters" copies from origdb to dbdata (the exe's list at 0x6161AC) */
static const char *const k_inst_reset_tables[] = { "PLAYERS.DBF", "SCHOOLS.DBF", "LOCATION.DBF", "TEAMS.DBF", "CAREER.DBF",
    "INJURY.DBF", "GMRESULT.DBF", "INJURLOG.DBF", "TRADELOG.DBF", "PLAYSTAT.DBF", "TMCAREER.DBF", NULL };
/* our release files that must be in the installer (the Debug build carries two more) */
static const char *const k_inst_ours[] = { "NBALive99.exe", "nba99core.dll", "glide2x.dll", "eacsnd.dll", "SDL3.dll",
    "SDL3-LICENSE.txt", "CRT-SHADERS-LICENSE.txt", "nba99fix.ini.default", NULL };
/* the list of our files built into the installer: one name per line, from the game folder */
#define INST_OURS_LIST "ourfiles.txt"

enum { INST_NEW = 0, INST_REPAIR = 1, INST_BAD_DEST = -1 };

typedef struct {
    int is_iso;
    iso_image im;
    char dir[FS_MAXPATH];       /* folder source: the game folder */
    char isoroot[16];           /* image source: "NBA99" or "" */
} inst_src;

typedef struct inst_job inst_job;
struct inst_job {
    /* set by the caller */
    char source[FS_MAXPATH], patch[FS_MAXPATH], dest[FS_MAXPATH];
    int set;                                    /* 0 shipped, 1 patch */
    char demo2000[FS_MAXPATH], demo2001[FS_MAXPATH];   /* optional ("" = none) */
    void (*log)(inst_job *j, const char *line);
    void (*progress)(inst_job *j, int permille);
    /* what is built into the installer: the roster data files, INST_OURS_LIST and every file it names */
    const unsigned char *(*data)(inst_job *j, const char *name, size_t *n);
    volatile int cancel;
    void *ud;
    /* the engine's own */
    FILE *logf;
    inst_src src;
    int repair, errors;
    unsigned char *patch_buf;
    size_t patch_len;
    zip_archive zip;
    char **files;               /* the source's files, from the game folder */
    int nfiles, cfiles;
    int step_base, step_span;   /* progress: this step's share of 1000 */
    const char *jordan_art, *jordan_intro;      /* what Jordan's files were built from, for the ini */
    const char *jordan_tone;                    /* 0.7.2: "1" when his demo-built face has the skin tone fix */
};

static void il(inst_job *j, const char *fmt, ...)
{
    char line[1200];
    va_list ap;
    va_start(ap, fmt);
    INST_VFMT(line, sizeof line - 3, fmt, ap);
    va_end(ap);
    line[sizeof line - 3] = 0;
    if (j->logf) { fputs(line, j->logf); fputs("\r\n", j->logf); fflush(j->logf); }
    if (j->log) j->log(j, line);
}

static void inst_prog(inst_job *j, int part, int whole)
{
    if (j->progress) j->progress(j, j->step_base + (whole ? (int)((long long)j->step_span * part / whole) : 0));
}

static int inst_same(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x == '/') x = '\\';
        if (y == '/') y = '\\';
        if (x != y) return 0;
    }
    while (*a == '\\') a++;
    while (*b == '\\') b++;
    return !*a && !*b;
}

static int inst_ends(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && inst_same(s + a - b, tail);
}

/* rel starts with folder and a '\\' (case ignored) */
static int inst_in(const char *rel, const char *folder)
{
    size_t n = strlen(folder), i;
    for (i = 0; i < n; i++) {
        int x = rel[i] >= 'a' && rel[i] <= 'z' ? rel[i] - 32 : rel[i];
        if (!rel[i] || x != folder[i]) return 0;
    }
    return rel[n] == '\\';
}

/* ------------------------------------------------------------------ source */
static int src_attr(inst_src *s, const char *rel)
{
    char p[FS_MAXPATH];
    if (s->is_iso) {
        iso_entry e;
        fs_join(p, sizeof p, s->isoroot, rel);
        return iso_lookup(&s->im, p, &e) ? (e.dir ? 2 : 1) : 0;
    }
    fs_join(p, sizeof p, s->dir, rel);
    return fs_attr(p);
}

static int src_open(inst_job *j)
{
    inst_src *s = &j->src;
    const char *p = j->source;
    char buf[FS_MAXPATH];
    memset(s, 0, sizeof *s);
    while (strlen(p) > 3 && p[strlen(p) - 1] == '\\') { strcpy(buf, p); buf[strlen(buf) - 1] = 0; strcpy(j->source, buf); }
    if (fs_attr(p) == 2) {
        fs_join(buf, sizeof buf, p, "NBA99\\NBAWIN.EXE");
        if (fs_attr(buf) == 1) { fs_join(s->dir, sizeof s->dir, p, "NBA99"); return 1; }
        fs_join(buf, sizeof buf, p, "NBAWIN.EXE");
        if (fs_attr(buf) == 1) { strcpy(s->dir, p); return 1; }
        il(j, "Source: %s has neither NBA99\\NBAWIN.EXE nor NBAWIN.EXE.", p);
        return 0;
    }
    if (fs_attr(p) != 1) { il(j, "Source: %s not found.", p); return 0; }
    if (inst_ends(p, ".cue")) {
        size_t n;
        unsigned char *cue = fs_read(p, &n);
        if (!cue || !iso_cue_bin(p, (const char *)cue, buf, sizeof buf)) { free(cue); il(j, "Source: %s names no data file.", p); return 0; }
        free(cue);
        il(j, "Source: the cue sheet names %s.", buf);
    } else {
        strcpy(buf, p);
    }
    {
        char nat[FS_MAXPATH];
        if (!iso_open(&s->im, fs_native(buf, nat))) { il(j, "Source: %s is not a CD image this installer can read (ISO 9660).", buf); return 0; }
    }
    s->is_iso = 1;
    il(j, "Source: image with %u-byte sectors (data at +%u).", s->im.stride, s->im.data_off);
    strcpy(s->isoroot, "NBA99");
    if (src_attr(s, "NBAWIN.EXE") == 1) return 1;
    s->isoroot[0] = 0;
    if (src_attr(s, "NBAWIN.EXE") == 1) return 1;
    il(j, "Source: the image has no NBA99\\NBAWIN.EXE.");
    return 0;
}

static unsigned char *src_read(inst_src *s, const char *rel, size_t *n)
{
    char p[FS_MAXPATH];
    *n = 0;
    if (s->is_iso) {
        iso_entry e;
        unsigned char *b;
        fs_join(p, sizeof p, s->isoroot, rel);
        if (!iso_lookup(&s->im, p, &e) || e.dir) return NULL;
        b = (unsigned char *)malloc((size_t)e.size + 1);
        if (b && !iso_read(&s->im, &e, 0, b, e.size)) { free(b); b = NULL; }
        if (b) *n = e.size;
        return b;
    }
    fs_join(p, sizeof p, s->dir, rel);
    return fs_read(p, n);
}

/* copies one source file to a destination path, in 256 KB pieces */
static int src_copy(inst_job *j, const char *rel, const char *dst)
{
    enum { CHUNK = 262144 };
    inst_src *s = &j->src;
    char p[FS_MAXPATH], tmp[FS_MAXPATH];
    unsigned char *buf = (unsigned char *)malloc(CHUNK);
    FILE *in = NULL, *out;
    iso_entry e;
    unsigned int off = 0;
    int ok = 1;
    if (!buf) return 0;
    if (s->is_iso) {
        fs_join(p, sizeof p, s->isoroot, rel);
        if (!iso_lookup(&s->im, p, &e) || e.dir) { free(buf); return 0; }
    } else {
        fs_join(p, sizeof p, s->dir, rel);
        if (!(in = fs_open(p, "rb"))) { free(buf); return 0; }
    }
    if (strlen(dst) + 5 > sizeof tmp) { if (in) fclose(in); free(buf); return 0; }
    strcpy(tmp, dst); strcat(tmp, ".new");
    out = fs_open(tmp, "wb");
    if (!out) { if (in) fclose(in); free(buf); return 0; }
    for (;;) {
        size_t k;
        if (s->is_iso) {
            k = e.size - off < (unsigned int)CHUNK ? e.size - off : (unsigned int)CHUNK;
            if (k && !iso_read(&s->im, &e, off, buf, (unsigned int)k)) { ok = 0; break; }
            off += (unsigned int)k;
        } else {
            k = fread(buf, 1, CHUNK, in);
            if (!k && ferror(in)) { ok = 0; break; }
        }
        if (!k) break;
        if (fwrite(buf, 1, k, out) != k) { ok = 0; break; }
        if (j->cancel) { ok = 0; break; }
    }
    if (in) fclose(in);
    if (fclose(out)) ok = 0;
    free(buf);
    if (ok && fs_attr(dst) == 1 && !fs_delete(dst)) ok = 0;
    if (ok && !fs_rename(tmp, dst)) ok = 0;
    if (!ok) fs_delete(tmp);
    return ok;
}

/* collects every file under the game folder into j->files */
static int inst_addfile(inst_job *j, const char *rel)
{
    if (j->nfiles == j->cfiles) {
        int c = j->cfiles ? j->cfiles * 2 : 1024;
        char **f = (char **)realloc(j->files, sizeof *f * (size_t)c);
        if (!f) return 0;
        j->files = f; j->cfiles = c;
    }
    j->files[j->nfiles] = (char *)malloc(strlen(rel) + 1);
    if (!j->files[j->nfiles]) return 0;
    strcpy(j->files[j->nfiles++], rel);
    return 1;
}

typedef struct { inst_job *j; char rel[FS_MAXPATH]; int ok; } inst_walk_ctx;
static int inst_walk(inst_job *j, const char *rel);
static int inst_walk_dir_cb(const char *name, int is_dir, void *ctx)
{
    inst_walk_ctx *c = (inst_walk_ctx *)ctx;
    char p[FS_MAXPATH];
    fs_join(p, sizeof p, c->rel, name);
    if (is_dir) { if (!inst_walk(c->j, p)) c->ok = 0; }
    else if (!inst_addfile(c->j, p)) c->ok = 0;
    return c->ok;
}
static int inst_walk_iso_cb(const iso_entry *e, void *ctx) { return inst_walk_dir_cb(e->name, e->dir, ctx); }
static int inst_walk(inst_job *j, const char *rel)
{
    inst_walk_ctx c;
    char p[FS_MAXPATH];
    c.j = j; c.ok = 1;
    strcpy(c.rel, rel);
    if (j->src.is_iso) {
        iso_entry e;
        fs_join(p, sizeof p, j->src.isoroot, rel);
        if (!p[0]) { e.lba = j->src.im.root_lba; e.size = j->src.im.root_size; }
        else if (!iso_lookup(&j->src.im, p, &e)) return 0;
        if (!iso_list(&j->src.im, e.lba, e.size, inst_walk_iso_cb, &c)) return 0;
    } else {
        fs_join(p, sizeof p, j->src.dir, rel);
        if (!fs_list(p, inst_walk_dir_cb, &c)) return 0;
    }
    return c.ok;
}

/* ------------------------------------------------------------------ checks */
static int inst_hash_is(const unsigned char *p, size_t n, const char *sha)
{
    s256_ctx c;
    char hex[65];
    s256_init(&c); s256_update(&c, p, n); s256_final(&c, hex);
    return !memcmp(hex, sha, 64);
}

/* what the destination is: INST_NEW (missing or empty), INST_REPAIR (holds NBAWIN.EXE, or our own
   logs\install.log from an install that was stopped or did not finish) or INST_BAD_DEST */
static int inst_dest_cb(const char *name, int is_dir, void *ctx) { (void)name; (void)is_dir; *(int *)ctx = 1; return 0; }
/* 1 if dest\logs\install.log is ours: an earlier run of this installer started there */
static int inst_started_here(const char *dest)
{
    char p[FS_MAXPATH];
    size_t n;
    unsigned char *t;
    int ours;
    fs_join(p, sizeof p, dest, "logs\\install.log");
    if (fs_attr(p) != 1 || (t = fs_read(p, &n)) == NULL) return 0;
    ours = n >= 17 && (!memcmp(t, "---- Install ----", 17) || !memcmp(t, "---- Repair ----", 16));
    free(t);
    return ours;
}

static int inst_dest_state(const char *dest)
{
    char p[FS_MAXPATH];
    int any = 0;
    if (!dest[0]) return INST_BAD_DEST;
    if (!fs_attr(dest)) return INST_NEW;
    if (fs_attr(dest) != 2) return INST_BAD_DEST;
    fs_join(p, sizeof p, dest, "NBAWIN.EXE");
    if (fs_attr(p) == 1) return INST_REPAIR;
    if (inst_started_here(dest)) return INST_REPAIR;
    fs_list(dest, inst_dest_cb, &any);
    return any ? INST_BAD_DEST : INST_NEW;
}

/* line i (0-based) of the built-in file list into out; 0 past the end */
static int inst_ours_name(inst_job *j, int i, char *out, size_t cap)
{
    size_t n = 0, k;
    const char *t = j->data ? (const char *)j->data(j, INST_OURS_LIST, &n) : NULL, *e = t ? t + n : NULL;
    while (t && t < e) {
        const char *q = t;
        while (q < e && *q != '\n' && *q != '\r') q++;
        if (q > t && i-- == 0) {
            k = (size_t)(q - t) < cap - 1 ? (size_t)(q - t) : cap - 1;
            memcpy(out, t, k); out[k] = 0;
            return 1;
        }
        t = q;
        while (t < e && (*t == '\n' || *t == '\r')) t++;
    }
    return 0;
}

static int inst_check(inst_job *j)
{
    int i, ok = 1;
    zip_entry e;
    size_t pos = 0;
    int has_exe = 0, has_seasona = 0;
    const char *const *list;
    /* destination */
    j->repair = inst_dest_state(j->dest);
    if (j->repair == INST_BAD_DEST) { il(j, "Destination: %s is not empty and holds no NBA Live 99 install. Choose an empty or new folder.", j->dest); return 0; }
    il(j, "Destination: %s (%s).", j->dest, j->repair ? "repair of the install there" : "new install");
    /* source */
    if (!src_open(j)) return 0;
    for (i = 0; k_inst_required[i]; i++)
        if (src_attr(&j->src, k_inst_required[i]) != 1) { il(j, "Source: %s is missing.", k_inst_required[i]); ok = 0; }
    if (!ok) { il(j, "Source: this does not look like the NBA Live 99 disc."); return 0; }
    il(j, "Source: the NBA Live 99 files are there.");
    /* patch */
    j->patch_buf = fs_read(j->patch, &j->patch_len);
    if (!j->patch_buf) { il(j, "Patch: %s cannot be read.", j->patch); return 0; }
    if (j->patch_len != INST_PATCH_SIZE || !inst_hash_is(j->patch_buf, j->patch_len, INST_PATCH_SHA)) {
        il(j, "Patch: %s is not EA's v1.1 patch nbalive99patch_english.exe (%u bytes, SHA-256 %.16s...).",
           j->patch, INST_PATCH_SIZE, INST_PATCH_SHA);
        return 0;
    }
    if (!zip_open(&j->zip, j->patch_buf, j->patch_len)) { il(j, "Patch: the archive in it cannot be read."); return 0; }
    while (zip_next(&j->zip, &pos, &e)) {
        if (inst_same(e.name, "NBAWIN.EXE")) has_exe = 1;
        if (inst_same(e.name, "origdb/seasona.DBF")) has_seasona = 1;
    }
    if (!has_exe || !has_seasona) { il(j, "Patch: the archive lacks files it should have."); return 0; }
    il(j, "Patch: EA's v1.1 patch, checked.");
    /* the demos (optional) */
    if (j->demo2000[0]) {
        size_t n;
        unsigned char *b = fs_read(j->demo2000, &n);
        zip_archive z;
        int has_p = 0, has_u = 0;
        if (!b || n != INST_DEMO2000_SIZE || !inst_hash_is(b, n, INST_DEMO2000_SHA)) {
            free(b); il(j, "NBA Live 2000 demo: %s is not NBADEMOG.EXE (%u bytes, SHA-256 %.16s...).", j->demo2000, INST_DEMO2000_SIZE, INST_DEMO2000_SHA);
            return 0;
        }
        if (zip_open(&z, b, n)) {
            size_t q = 0;
            while (zip_next(&z, &q, &e)) { if (inst_same(e.name, INST_D2K_PLRDATA)) has_p = 1; if (inst_same(e.name, INST_D2K_UHIGH3R)) has_u = 1; }
        }
        free(b);
        if (!has_p || !has_u) { il(j, "NBA Live 2000 demo: the archive in it cannot be read."); return 0; }
        il(j, "NBA Live 2000 demo: checked.");
    }
    if (j->demo2001[0]) {
        size_t n;
        unsigned char *b = fs_read(j->demo2001, &n);
        int good = b && n == JS_DEMO2001_SIZE && inst_hash_is(b, n, JS_DEMO2001_SHA) && cab_find(b, n) >= 0;
        free(b);
        if (!good) { il(j, "NBA Live 2001 demo: %s is not nbalive2001demo_english.exe (%u bytes, SHA-256 %.16s...).", j->demo2001, JS_DEMO2001_SIZE, JS_DEMO2001_SHA); return 0; }
        il(j, "NBA Live 2001 demo: checked.");
    }
    /* our files, built into the installer */
    for (list = k_inst_ours, i = 0; list[i]; i++) {
        char name[FS_MAXPATH];
        int k, found = 0;
        size_t n;
        for (k = 0; inst_ours_name(j, k, name, sizeof name); k++) if (inst_same(name, list[i])) found = 1;
        if (!found || !j->data(j, list[i], &n)) { il(j, "Installer: %s is not built in (a damaged installer?).", list[i]); ok = 0; }
    }
    if (!ok) return 0;
    /* our roster data */
    {
        static const char *const dats[] = { "nba99_jordan.dat", "nba99_cutplayers.dat", "nba99_jordan_allstar.dat", NULL };
        for (i = 0; dats[i]; i++) {
            rdb_section sec[RDB_MAXSEC];
            char msg[200];
            size_t n = 0;
            const unsigned char *d = j->data ? j->data(j, dats[i], &n) : NULL;
            if (!d || rdb_data_parse(d, (uint32_t)n, sec, RDB_MAXSEC, msg, sizeof msg) < 0) {
                il(j, "Release: roster data %s is missing or damaged.", dats[i]); ok = 0;
            }
        }
    }
    return ok;
}

/* ------------------------------------------------------------------ steps */
static int inst_copy_disc(inst_job *j)
{
    int i, copied = 0, kept = 0;
    il(j, "Listing the disc's files...");
    if (!inst_walk(j, "")) { il(j, "Cannot list the source's files."); return 0; }
    for (i = 0; i < j->nfiles; i++) {
        const char *rel = j->files[i];
        char dst[FS_MAXPATH], dir[FS_MAXPATH];
        int k, skip = 0;
        if (j->cancel) { il(j, "Copied %d of the disc's %d files before the stop.", copied, j->nfiles); return 0; }
        inst_prog(j, i, j->nfiles);
        for (k = 0; k_inst_skip[k]; k++) if (inst_same(rel, k_inst_skip[k])) skip = 1;
        if (skip) continue;
        if (inst_same(rel, "EACSND.DLL")) fs_join(dst, sizeof dst, j->dest, "eacsnd_ea.dll");
        else fs_join(dst, sizeof dst, j->dest, rel);
        /* a repair keeps the user's working tables */
        if (j->repair && inst_in(rel, "DBDATA") && fs_attr(dst) == 1) { kept++; continue; }
        fs_parent(dst, dir, sizeof dir);
        if (dir[0] && !fs_mkdirs(dir)) { il(j, "Cannot make folder %s.", dir); return 0; }
        if (!src_copy(j, rel, dst)) { il(j, "Cannot copy %s.", rel); return 0; }
        copied++;
    }
    il(j, "Copied %d files from the disc (EACSND.DLL as eacsnd_ea.dll)%s.", copied, kept ? ", kept the working tables in DBDATA" : "");
    for (i = 0; k_inst_dirs[i]; i++) {
        char p[FS_MAXPATH];
        fs_join(p, sizeof p, j->dest, k_inst_dirs[i]);
        if (!fs_mkdirs(p)) { il(j, "Cannot make folder %s.", p); return 0; }
    }
    return 1;
}

static int inst_unpack_patch(inst_job *j)
{
    zip_entry e;
    size_t pos = 0;
    int n = 0, i = 0;
    char p[FS_MAXPATH], dir[FS_MAXPATH];
    size_t len;
    unsigned char *exe;
    while (zip_next(&j->zip, &pos, &e)) {
        unsigned char *buf;
        size_t k = strlen(e.name);
        inst_prog(j, i++, (int)j->zip.count);
        if (j->cancel) return 0;
        if (strstr(e.name, "..") || e.name[0] == '/' || e.name[0] == '\\' || strchr(e.name, ':')) { il(j, "Patch: unsafe name %s.", e.name); return 0; }
        fs_join(p, sizeof p, j->dest, e.name);
        if (k && (e.name[k - 1] == '/' || e.name[k - 1] == '\\')) { fs_mkdirs(p); continue; }
        if (inst_same(e.name, "EACSND.DLL")) continue;          /* not in the patch; never over ours */
        buf = (unsigned char *)malloc((size_t)e.size + 1);
        if (!buf || !zip_extract(&j->zip, &e, buf)) { free(buf); il(j, "Patch: %s does not unpack (damaged).", e.name); return 0; }
        fs_parent(p, dir, sizeof dir);
        if ((dir[0] && !fs_mkdirs(dir)) || !fs_write(p, buf, e.size)) { free(buf); il(j, "Cannot write %s.", p); return 0; }
        free(buf);
        n++;
    }
    fs_join(p, sizeof p, j->dest, "NBAWIN.EXE");
    exe = fs_read(p, &len);
    if (!exe || len != INST_EXE_V11_SIZE || !inst_hash_is(exe, len, INST_EXE_V11_SHA)) { free(exe); il(j, "NBAWIN.EXE is not the v1.1 exe after the patch."); return 0; }
    free(exe);
    il(j, "Unpacked the v1.1 patch (%d files); NBAWIN.EXE is v1.1.", n);
    return 1;
}

/* a set of tables in memory: name (upper case) and contents */
typedef struct { char name[32]; unsigned char *buf; size_t len; } inst_table;
typedef struct { inst_table t[40]; int n; } inst_tables;

static void tables_free(inst_tables *ts) { int i; for (i = 0; i < ts->n; i++) free(ts->t[i].buf); ts->n = 0; }
static inst_table *tables_find(inst_tables *ts, const char *name)
{
    int i;
    for (i = 0; i < ts->n; i++) if (inst_same(ts->t[i].name, name)) return &ts->t[i];
    return NULL;
}
/* takes ownership of buf */
static int tables_put(inst_tables *ts, const char *name, unsigned char *buf, size_t len)
{
    inst_table *t = tables_find(ts, name);
    size_t k;
    if (!t) {
        if (ts->n == 40 || strlen(name) >= sizeof t->name) { free(buf); return 0; }
        t = &ts->t[ts->n++];
        for (k = 0; name[k]; k++) t->name[k] = name[k] >= 'a' && name[k] <= 'z' ? (char)(name[k] - 32) : name[k];
        t->name[k] = 0;
    } else {
        free(t->buf);
    }
    t->buf = buf; t->len = len;
    return 1;
}
static int tables_copy(inst_tables *dst, inst_tables *src, const char *name)
{
    inst_table *t = tables_find(src, name);
    unsigned char *b;
    if (!t) return 0;
    b = (unsigned char *)malloc(t->len + 1);
    if (!b) return 0;
    memcpy(b, t->buf, t->len);
    return tables_put(dst, name, b, t->len);
}

/* the disc's tables in one folder (ORIGDB or DBDATA) */
static int tables_from_disc(inst_job *j, const char *folder, inst_tables *ts)
{
    int i;
    size_t fl = strlen(folder);
    for (i = 0; i < j->nfiles; i++) {
        const char *rel = j->files[i];
        if (inst_in(rel, folder) && !strchr(rel + fl + 1, '\\') && inst_ends(rel, ".DBF")) {
            size_t n;
            unsigned char *b = src_read(&j->src, rel, &n);
            if (!b || !tables_put(ts, rel + fl + 1, b, n)) { il(j, "Cannot read %s from the source.", rel); return 0; }
        }
    }
    return 1;
}

/* the patch's origdb tables, over ts */
static int tables_from_patch(inst_job *j, inst_tables *ts, int seasona_only)
{
    zip_entry e;
    size_t pos = 0;
    while (zip_next(&j->zip, &pos, &e)) {
        unsigned char *b;
        if (strncmp(e.name, "origdb/", 7) || !inst_ends(e.name, ".dbf")) continue;
        if (seasona_only && !inst_same(e.name + 7, "SEASONA.DBF")) continue;
        b = (unsigned char *)malloc((size_t)e.size + 1);
        if (!b || !zip_extract(&j->zip, &e, b) || !tables_put(ts, e.name + 7, b, e.size)) { il(j, "Patch: cannot unpack %s.", e.name); return 0; }
    }
    return 1;
}

static int tables_apply(inst_job *j, inst_tables *ts, const char *dat, const char *what)
{
    rdb_section sec[RDB_MAXSEC];
    char msg[200];
    size_t n = 0;
    const unsigned char *d = j->data(j, dat, &n);
    int ns = rdb_data_parse(d, (uint32_t)n, sec, RDB_MAXSEC, msg, sizeof msg), i;
    if (ns < 0) { il(j, "%s: %s", dat, msg); return 0; }
    for (i = 0; i < ns; i++) {
        inst_table *t = tables_find(ts, sec[i].table);
        uint8_t *o;
        uint32_t on;
        int r;
        if (!t) { il(j, "%s: no table %s.", what, sec[i].table); return 0; }
        r = rdb_apply(t->buf, (uint32_t)t->len, &sec[i], &o, &on, msg, sizeof msg);
        il(j, "%s, %s: %s", what, sec[i].table, msg);
        if (r == RDB_CHANGED) { free(t->buf); t->buf = o; t->len = on; }
        else if (r != RDB_UNCHANGED) return 0;
    }
    return 1;
}

static int tables_write(inst_job *j, inst_tables *ts, const char *folder)
{
    char dir[FS_MAXPATH], p[FS_MAXPATH];
    int i;
    fs_join(dir, sizeof dir, j->dest, folder);
    if (!fs_mkdirs(dir)) { il(j, "Cannot make folder %s.", dir); return 0; }
    for (i = 0; i < ts->n; i++) {
        fs_join(p, sizeof p, dir, ts->t[i].name);
        if (!fs_write(p, ts->t[i].buf, ts->t[i].len)) { il(j, "Cannot write %s.", p); return 0; }
    }
    return 1;
}

/* a set's dbdata is kept on a repair if it has its tables */
static int inst_keep_dbdata(inst_job *j, const char *folder)
{
    char p[FS_MAXPATH], q[FS_MAXPATH];
    fs_join(p, sizeof p, j->dest, folder);
    fs_join(q, sizeof q, p, "PLAYERS.DBF");
    return j->repair && fs_attr(q) == 1;
}

/* the free agent exchange (common/freeagents.inc): ts gets the players of the other set (from) it lacks */
static int tables_exchange(inst_job *j, inst_tables *ts, inst_tables *from, const char *what)
{
    inst_table *tp = tables_find(ts, "PLAYERS.DBF"), *tc = tables_find(ts, "CAREER.DBF");
    inst_table *fp = tables_find(from, "PLAYERS.DBF"), *fc = tables_find(from, "CAREER.DBF");
    uint8_t *op, *oc;
    uint32_t opn, ocn;
    char msg[200];
    int r;
    if (!tp || !tc || !fp || !fc) { il(j, "%s: PLAYERS.DBF or CAREER.DBF missing.", what); return 0; }
    r = fa_exchange(tp->buf, (uint32_t)tp->len, tc->buf, (uint32_t)tc->len, fp->buf, (uint32_t)fp->len, fc->buf, (uint32_t)fc->len,
                    &op, &opn, &oc, &ocn, msg, sizeof msg);
    il(j, "%s: %s", what, msg);
    if (r == RDB_CHANGED) {
        free(tp->buf); tp->buf = op; tp->len = opn;
        free(tc->buf); tc->buf = oc; tc->len = ocn;
    }
    return r == RDB_CHANGED || r == RDB_UNCHANGED;
}

/* 0.7.3: is record 505 of the PLAYERS table EA's Roster Player (NAME "Player", FNAME "Roster") or already our
   Jordan (a table this step ran on)? 1 if so; why not in msg otherwise */
static int tables_505_ok(inst_tables *ts, char *msg, size_t cap)
{
    inst_table *t = tables_find(ts, "PLAYERS.DBF");
    rdb_table ti;
    fa_field pid, nm, fn;
    uint32_t i;
    int n = 0, ok = 0;
    msg[0] = 0;
    if (!t || !rdb_table_info(t->buf, (uint32_t)t->len, &ti) || !fa_find(t->buf, &ti, "PLAYERID", &pid) ||
        !fa_find(t->buf, &ti, "NAME", &nm) || !fa_find(t->buf, &ti, "FNAME", &fn)) { RDB_FMT(msg, cap, "PLAYERS.DBF not readable"); return 0; }
    for (i = 0; i < ti.count; i++) {
        const uint8_t *u = t->buf + ti.hlen + (size_t)i * ti.rlen;
        if (u[0] == '*' || fa_num(u, &pid) != 505) continue;
        n++;
        ok = (fa_text_is(u, &nm, "Player") && fa_text_is(u, &fn, "Roster")) || (fa_text_is(u, &nm, "Jordan") && fa_text_is(u, &fn, "Michael"));
    }
    if (n != 1) { RDB_FMT(msg, cap, "%d records with PLAYERID 505", n); return 0; }
    if (!ok) { RDB_FMT(msg, cap, "record 505 is not EA's Roster Player"); return 0; }
    return 1;
}

static int inst_rosters(inst_job *j)
{
    inst_tables disc_o, disc_d, so, sd, po, pd, s0, p0;
    int i, ok = 0;
    char p[FS_MAXPATH];
    memset(&disc_o, 0, sizeof disc_o); memset(&disc_d, 0, sizeof disc_d); memset(&s0, 0, sizeof s0); memset(&p0, 0, sizeof p0);
    memset(&so, 0, sizeof so); memset(&sd, 0, sizeof sd); memset(&po, 0, sizeof po); memset(&pd, 0, sizeof pd);
    if (!tables_from_disc(j, "ORIGDB", &disc_o) || !tables_from_disc(j, "DBDATA", &disc_d)) goto done;
    inst_prog(j, 1, 6);
    /* shipped: the disc's tables with Jordan; origdb also gets the patch's 50-game schedule.
       patch: the disc's origdb with the patch's tables and the 12 cut players */
    for (i = 0; i < disc_o.n; i++) if (!tables_copy(&so, &disc_o, disc_o.t[i].name)) goto done;
    if (!tables_from_patch(j, &so, 1) || !tables_apply(j, &so, "nba99_jordan.dat", "Shipped origdb")) goto done;
    for (i = 0; i < disc_o.n; i++) if (!tables_copy(&po, &disc_o, disc_o.t[i].name)) goto done;
    if (!tables_from_patch(j, &po, 0) || !tables_apply(j, &po, "nba99_cutplayers.dat", "Patch origdb")) goto done;
    /* then each set gets the other's players it lacks, as free agents (both from the sets as built
       so far) */
    if (!tables_copy(&s0, &so, "PLAYERS.DBF") || !tables_copy(&s0, &so, "CAREER.DBF") ||
        !tables_copy(&p0, &po, "PLAYERS.DBF") || !tables_copy(&p0, &po, "CAREER.DBF")) goto done;
    if (!tables_exchange(j, &so, &p0, "Shipped origdb, free agents from the patch set") ||
        !tables_exchange(j, &po, &s0, "Patch origdb, free agents from the shipped set")) goto done;
    /* 0.7.3: Jordan on the patch set's East All-Stars too (record 505, EA's Roster Player there), after the
       exchange so his ID7 there does not stop him joining the patch set as a free agent */
    {
        char why[120];
        if (tables_505_ok(&po, why, sizeof why)) { if (!tables_apply(j, &po, "nba99_jordan_allstar.dat", "Patch origdb, East All-Stars")) goto done; }
        else il(j, "Patch origdb, East All-Stars: %s; Jordan not added there.", why);
    }
    if (!tables_write(j, &so, "rosters\\shipped\\origdb")) goto done;
    if (inst_keep_dbdata(j, "rosters\\shipped\\dbdata")) il(j, "Shipped dbdata: kept (your current rosters and seasons).");
    else {
        for (i = 0; i < disc_d.n; i++) if (!tables_copy(&sd, &disc_d, disc_d.t[i].name)) goto done;
        if (!tables_apply(j, &sd, "nba99_jordan.dat", "Shipped dbdata") ||
            !tables_exchange(j, &sd, &p0, "Shipped dbdata, free agents from the patch set") ||
            !tables_write(j, &sd, "rosters\\shipped\\dbdata")) goto done;
    }
    inst_prog(j, 3, 6);
    /* patch dbdata takes the tables "reset rosters" would copy from that origdb */
    if (!tables_write(j, &po, "rosters\\patch\\origdb")) goto done;
    if (inst_keep_dbdata(j, "rosters\\patch\\dbdata")) il(j, "Patch dbdata: kept (your current rosters and seasons).");
    else {
        for (i = 0; i < disc_d.n; i++) if (!tables_copy(&pd, &disc_d, disc_d.t[i].name)) goto done;
        for (i = 0; k_inst_reset_tables[i]; i++)
            if (!tables_copy(&pd, &po, k_inst_reset_tables[i])) { il(j, "Patch origdb has no %s.", k_inst_reset_tables[i]); goto done; }
        if (!tables_write(j, &pd, "rosters\\patch\\dbdata")) goto done;
    }
    fs_join(p, sizeof p, j->dest, "rosters\\shipped\\saves");
    if (!fs_mkdirs(p)) goto done;
    fs_join(p, sizeof p, j->dest, "rosters\\patch\\saves");
    if (!fs_mkdirs(p)) goto done;
    il(j, "Roster sets ready: rosters\\shipped (with Michael Jordan) and rosters\\patch (with the 12 added players and Jordan on the East All-Stars); each set has the other's players as free agents.");
    ok = 1;
done:
    tables_free(&disc_o); tables_free(&disc_d); tables_free(&so); tables_free(&sd); tables_free(&po); tables_free(&pd);
    tables_free(&s0); tables_free(&p0);
    return ok;
}

static int inst_fixes_run(inst_job *j, const filefix_t *t, int count)
{
    unsigned char *out = (unsigned char *)malloc(FF_MAXOUT), *arch = NULL;
    char last[FS_MAXPATH] = "";
    size_t an = 0;
    int i, ok = 1;
    if (!out) return 0;
    for (i = 0; i < count && ok; i++) {
        const filefix_t *f = &t[i];
        char ap[FS_MAXPATH], tp[FS_MAXPATH], dir[FS_MAXPATH];
        size_t en = 0, on = 0;
        unsigned char *ex;
        const char *why = "";
        int r;
        fs_join(ap, sizeof ap, j->dest, f->archive);
        if (strcmp(ap, last)) { free(arch); arch = fs_read(ap, &an); strcpy(last, ap); }
        fs_join(tp, sizeof tp, j->dest, f->target);
        ex = fs_read(tp, &en);
        r = ff_plan(f, arch, an, ex, en, out, &on, &why);
        free(ex);
        if (r == FF_WRITE) {
            fs_parent(tp, dir, sizeof dir);
            if (!fs_mkdirs(dir) || !fs_write(tp, out, on)) { why = "cannot be written"; r = FF_ERROR; }
        }
        il(j, "%s: %s.", f->target, why);
        if (r == FF_ERROR) ok = 0;          /* FF_REFUSED: the user's own file stays, not an error */
    }
    free(arch); free(out);
    return ok;
}

/* ------------------------------------------------------------------ Jordan's demo files (0.5.1) */
static int inst_ini_get(const char *text, const char *key, char *out, size_t cap);
static int inst_dest_file(inst_job *j, const char *rel) { char p[FS_MAXPATH]; fs_join(p, sizeof p, j->dest, rel); return fs_attr(p) == 1; }

static int inst_put(inst_job *j, const char *rel, const void *b, size_t n)
{
    char p[FS_MAXPATH], dir[FS_MAXPATH];
    fs_join(p, sizeof p, j->dest, rel);
    fs_parent(p, dir, sizeof dir);
    if ((dir[0] && !fs_mkdirs(dir)) || !fs_write(p, b, n)) { il(j, "Cannot write %s.", p); return 0; }
    return 1;
}

static unsigned char *inst_dest_read(inst_job *j, const char *rel, size_t *n)
{
    char p[FS_MAXPATH];
    fs_join(p, sizeof p, j->dest, rel);
    return fs_read(p, n);
}

#define INST_J_HEAD2 "ART\\INGAME\\PLAYERS\\update\\2MIJORDA.bin"
#define INST_J_HEAD3 "ART\\INGAME\\PLAYERS\\update\\3MIJORDA.bin"
#define INST_J_FACE "ART\\INGAME\\PLAYERS\\update\\0MIJORDA.fsh"
#define INST_J_PORT "ART\\INGAME\\PLAYERS\\update\\1MIJORDA.fsh"
#define INST_J_AHDR "SPEECH\\GAMESPCH\\update\\MIJORDA.HDR"
#define INST_J_ADAT "SPEECH\\GAMESPCH\\update\\MIJORDA.DAT"

/* head, face and portrait from the 2000 demo. 1 if written; 0 if not (the base files stay) */
static int inst_jordan_art(inst_job *j)
{
    size_t dn = 0, pn = 0, un = 0;
    unsigned char *demo = fs_read(j->demo2000, &dn), *p00 = NULL, *uh = NULL, *out2 = NULL, *out3 = NULL, *out0 = NULL, *port = NULL;
    unsigned char *p99 = NULL, *hi = NULL, *mn = NULL, *dbf = NULL;
    size_t p99n = 0, hin = 0, mnn = 0, dbfn = 0, q = 0, en;
    zip_archive z;
    zip_entry e;
    hc_inputs in;
    const unsigned char *pe;
    char msg[240] = "", tone[600] = "";
    int ok = 0;
    if (!demo || !zip_open(&z, demo, dn)) { il(j, "Jordan's art: the 2000 demo cannot be read."); goto done; }
    while (zip_next(&z, &q, &e)) {
        unsigned char **dst = inst_same(e.name, INST_D2K_PLRDATA) ? &p00 : inst_same(e.name, INST_D2K_UHIGH3R) ? &uh : NULL;
        if (!dst) continue;
        *dst = (unsigned char *)malloc((size_t)e.size + 1);
        if (!*dst || !zip_extract(&z, &e, *dst)) { il(j, "Jordan's art: %s does not unpack.", e.name); goto done; }
        if (dst == &p00) pn = e.size; else un = e.size;
    }
    p99 = inst_dest_read(j, "ART\\INGAME\\PLAYERS\\PLRDATA.VIV", &p99n);
    hi = inst_dest_read(j, "ART\\INGAME\\ANIMS\\HIGH3R.BIN", &hin);
    mn = inst_dest_read(j, "ART\\INGAME\\ANIMS\\MAIN3R.BIN", &mnn);
    dbf = inst_dest_read(j, "DBDATA\\PLAYERS.DBF", &dbfn);           /* 0.7.2: COLOR of every player, for the skin tone */
    if (!dbf) dbf = inst_dest_read(j, "ORIGDB\\PLAYERS.DBF", &dbfn);
    out2 = (unsigned char *)malloc(HC_HEAD2_SIZE); out3 = (unsigned char *)malloc(HC_HEAD3_SIZE);
    out0 = (unsigned char *)malloc(FF_FACE_SIZE); port = (unsigned char *)malloc(J2K_PORTRAIT_SIZE);
    if (!p00 || !uh || !p99 || !hi || !mn || !out2 || !out3 || !out0 || !port) { il(j, "Jordan's art: a file is missing or out of memory."); goto done; }
    if (!viv_find(p00, pn, "1MIJORDA.fsh", &pe, &en) || !j2k_portrait(pe, en, port)) { il(j, "Jordan's art: the demo's portrait cannot be read."); goto done; }
    memset(&in, 0, sizeof in);
    in.p99 = p99; in.p99_len = p99n; in.high3r = hi; in.high3r_len = hin; in.main3r = mn; in.main3r_len = mnn;
    in.p00 = p00; in.p00_len = pn; in.uhigh3r = uh; in.uhigh3r_len = un; in.key = "MIJORDA";
    in.dbf = dbf; in.dbf_len = dbfn; in.color = 5;   /* Jordan is COLOR 5 (the shipped roster) */
    il(j, "Jordan's art: converting his head from the 2000 demo (a few seconds)...");
    if (!hc_convert(&in, out2, out3, out0, msg, sizeof msg, tone, sizeof tone)) { il(j, "Jordan's art: head conversion failed (%s).", msg); goto done; }
    il(j, "Jordan's art: %s.", msg);
    il(j, "Jordan's art: %s.", tone);
    j->jordan_tone = strncmp(tone, "skin tone moved", 15) ? "0" : "1";
    if (!inst_put(j, INST_J_HEAD2, out2, HC_HEAD2_SIZE) || !inst_put(j, INST_J_HEAD3, out3, HC_HEAD3_SIZE) ||
        !inst_put(j, INST_J_FACE, out0, FF_FACE_SIZE) || !inst_put(j, INST_J_PORT, port, J2K_PORTRAIT_SIZE)) goto done;
    il(j, "Jordan's art: head (two detail levels), face and portrait from the 2000 demo written.");
    ok = 1;
done:
    free(demo); free(p00); free(uh); free(p99); free(hi); free(mn); free(dbf); free(out2); free(out3); free(out0); free(port);
    return ok;
}

/* 0.7.2: the skin tone fix on the face kept from an earlier run (built from the demo before 0.7.2). 1 if done */
static int inst_jordan_tone_kept(inst_job *j)
{
    size_t fn = 0, p99n = 0, dbfn = 0;
    unsigned char *face = inst_dest_read(j, INST_J_FACE, &fn), *p99 = inst_dest_read(j, "ART\\INGAME\\PLAYERS\\PLRDATA.VIV", &p99n);
    unsigned char *dbf = inst_dest_read(j, "DBDATA\\PLAYERS.DBF", &dbfn);
    hc_inputs in;
    char tone[600] = "";
    int ok = 0;
    if (!dbf) dbf = inst_dest_read(j, "ORIGDB\\PLAYERS.DBF", &dbfn);
    if (!face || !p99) { il(j, "Jordan's art: the kept face or PLRDATA.VIV cannot be read; skin tone left as it is."); goto done; }
    memset(&in, 0, sizeof in);
    in.p99 = p99; in.p99_len = p99n; in.dbf = dbf; in.dbf_len = dbfn; in.color = 5;
    if (!hc_tone_face(&in, face, fn, tone, sizeof tone)) { il(j, "Jordan's art (kept face): %s.", tone); goto done; }
    if (!inst_put(j, INST_J_FACE, face, fn)) goto done;
    il(j, "Jordan's art (kept face): %s.", tone);
    ok = 1;
done:
    free(face); free(p99); free(dbf);
    return ok;
}

/* the arena announcer entry: 1 if written */
static int inst_jordan_arena(inst_job *j)
{
    js_inputs in;
    unsigned char *gh = NULL, *gd = NULL, *demo = NULL, *oh = NULL, *od = NULL;
    size_t ghn, gdn, dn = 0, ohn, odn;
    cab_want w[4];
    char msg[240] = "";
    int ok = 0, k;
    memset(w, 0, sizeof w);
    w[0].name = "\\speech\\XEARPLHR.IDX"; w[1].name = "\\speech\\XEARPLHR.FCD";
    w[2].name = "\\speech\\XEARNDT.IDX"; w[3].name = "\\speech\\XEARNDT.FCD";
    memset(&in, 0, sizeof in);
    gh = inst_dest_read(j, "SPEECH\\GAMESPCH\\PLYRHDRS.VIV", &ghn); gd = inst_dest_read(j, "SPEECH\\GAMESPCH\\PLYRDATA.VIV", &gdn);
    if (!gh || !gd) { il(j, "Jordan's arena speech: the speech banks cannot be read."); goto done; }
    in.hdrs = gh; in.hn = ghn; in.data = gd; in.dn = gdn;
    if (j->demo2001[0]) {
        demo = fs_read(j->demo2001, &dn);
        if (!demo || cab_extract(demo, dn, w, 4) != 4 ||
            !js_fcd_find(w[0].data, w[0].size, w[1].data, w[1].size, "mijordaa.hdr", &in.mj_hdr, &in.mjh) ||
            !js_fcd_find(w[2].data, w[2].size, w[3].data, w[3].size, "mijordaa.dat", &in.mj_dat, &in.mjd)) {
            il(j, "Jordan's arena speech: the 2001 demo's speech cannot be read."); goto done;
        }
    }
    il(j, "Jordan's arena speech: building%s...", demo ? " (with the 2001 demo's intro)" : " (surname-only intro, no 2001 demo)");
    if (!js_build_arena(&in, &oh, &ohn, &od, &odn, msg, sizeof msg)) { il(j, "Jordan's arena speech: %s.", msg); goto done; }
    if (!inst_put(j, INST_J_AHDR, oh, ohn) || !inst_put(j, INST_J_ADAT, od, odn)) goto done;
    il(j, "Jordan's arena speech: %s.", msg);
    ok = 1;
done:
    for (k = 0; k < 4; k++) free(w[k].data);
    free(gh); free(gd); free(demo); free(oh); free(od);
    return ok;
}

/* Jordan's base files and his demo-built files. Never fails the install: without them he still has
   head K, face K and the jersey-number arena call. 0 only on a write error */
static int inst_jordan(inst_job *j)
{
    char old_art[32] = "", old_intro[32] = "", old_tone[8] = "", p[FS_MAXPATH];
    int keep_art, keep_intro;
    size_t n;
    unsigned char *t;
    fs_join(p, sizeof p, j->dest, "nba99fix.ini");
    if (j->repair && (t = fs_read(p, &n)) != NULL) {
        char *z = (char *)realloc(t, n + 1);
        if (z) { z[n] = 0; inst_ini_get(z, "JordanArt", old_art, sizeof old_art); inst_ini_get(z, "JordanIntro", old_intro, sizeof old_intro);
                 inst_ini_get(z, "JordanTone", old_tone, sizeof old_tone); free(z); }
        else free(t);
    }
    keep_art = !j->demo2000[0] && !strcmp(old_art, "demo2000") && inst_dest_file(j, INST_J_HEAD2) && inst_dest_file(j, INST_J_HEAD3) &&
               inst_dest_file(j, INST_J_FACE) && inst_dest_file(j, INST_J_PORT);
    keep_intro = !j->demo2001[0] && !strcmp(old_intro, "demo2001") && inst_dest_file(j, INST_J_AHDR) && inst_dest_file(j, INST_J_ADAT);
    /* base files: head K, face K (not over art an earlier run built from the 2000 demo), play-by-play */
    /* play-by-play (k_jordanbase 3, 4) always; the base head and face (0 to 2) only when nothing better is there */
    if (!inst_fixes_run(j, k_jordanbase + 3, JORDANBASE_COUNT - 3)) return 0;
    j->jordan_art = "base"; j->jordan_tone = "0";
    if (j->demo2000[0] && inst_jordan_art(j)) j->jordan_art = "demo2000";
    else if (keep_art) {
        il(j, "Jordan's art: kept the head, face and portrait built from the 2000 demo earlier.");
        j->jordan_art = "demo2000";
        j->jordan_tone = strcmp(old_tone, "1") ? (inst_jordan_tone_kept(j) ? "1" : "0") : "1";
    } else {
        if (!inst_fixes_run(j, k_jordanbase, 3)) return 0;
        il(j, j->demo2000[0] ? "Jordan's art: Create Player head and face K instead." : "Jordan's art: Create Player head and face K, no portrait (no 2000 demo given).");
    }
    if (keep_intro) { il(j, "Jordan's arena speech: kept the entry built with the 2001 demo earlier."); j->jordan_intro = "demo2001"; }
    else if (inst_jordan_arena(j)) j->jordan_intro = j->demo2001[0] ? "demo2001" : "surname";
    else { il(j, "Jordan's arena speech: not built; the announcer gives his number."); j->jordan_intro = "none"; }
    return 1;
}

static int inst_ours(inst_job *j)
{
    char name[FS_MAXPATH];
    int i, n = 0;
    for (i = 0; inst_ours_name(j, i, name, sizeof name); i++) {
        char d[FS_MAXPATH], dir[FS_MAXPATH];
        size_t len = 0;
        const unsigned char *b = j->data(j, name, &len);
        if (!b || strstr(name, "..") || strchr(name, ':')) { il(j, "Installer: %s is not built in.", name); return 0; }
        fs_join(d, sizeof d, j->dest, name);
        fs_parent(d, dir, sizeof dir);
        if ((dir[0] && !fs_mkdirs(dir)) || !fs_write(d, b, len)) { il(j, "Cannot write %s.", d); return 0; }
        n++;
    }
    il(j, "Wrote our %d release files.", n);
    return 1;
}

/* is the line (from s) "key=" or ";key=", key case ignored */
static int inst_ini_is(const char *s, const char *key, int commented_too)
{
    size_t k = strlen(key), i;
    if (*s == ';' && commented_too) s++;
    for (i = 0; i < k; i++) if ((s[i] | 32) != (key[i] | 32)) return 0;
    return s[k] == '=';
}

/* sets key=value in [rosters] of the ini text; returns a new malloc'd text */
static char *inst_ini_set(const char *text, const char *key, const char *value)
{
    const char *nl = strstr(text, "\r\n") ? "\r\n" : "\n";
    size_t tl = strlen(text), cap = tl + 96 + strlen(key) + strlen(value);
    char *out = (char *)malloc(cap), line[96];
    const char *p = text, *sec = NULL, *hit = NULL, *hit_end = NULL;
    int in = 0;
    if (!out) return NULL;
    INST_FMT(line, sizeof line, "%s=%s", key, value); line[sizeof line - 1] = 0;
    while (*p) {
        const char *e = p, *s = p;
        while (*e && *e != '\n') e++;
        while (s < e && (*s == ' ' || *s == '\t')) s++;
        if (*s == '[') {
            in = (size_t)(e - s) >= 9 && !strncmp(s, "[rosters]", 9);
            if (in) sec = *e ? e + 1 : e;
        } else if (in && !hit && inst_ini_is(s, key, 1)) {
            hit = p; hit_end = e; if (hit_end > p && hit_end[-1] == '\r') hit_end--;
        } else if (in && s < e && *s != '\r') {
            sec = *e ? e + 1 : e;           /* a new key goes after the section's last line, not before its comments */
        }
        p = *e ? e + 1 : e;
    }
    if (hit) {
        size_t a = (size_t)(hit - text);
        memcpy(out, text, a); strcpy(out + a, line); strcat(out, hit_end);
    } else if (sec) {
        size_t a = (size_t)(sec - text);
        memcpy(out, text, a); out[a] = 0; strcat(out, line); strcat(out, nl); strcat(out, sec);
    } else {
        strcpy(out, text);
        if (tl && text[tl - 1] != '\n') strcat(out, nl);
        strcat(out, "[rosters]"); strcat(out, nl); strcat(out, line); strcat(out, nl);
    }
    return out;
}

/* key's value in [rosters] of the ini text (not commented out) into out; 0 if not there */
static int inst_ini_get(const char *text, const char *key, char *out, size_t cap)
{
    const char *p = text;
    int in = 0;
    while (*p) {
        const char *e = p, *s = p;
        while (*e && *e != '\n') e++;
        while (s < e && (*s == ' ' || *s == '\t')) s++;
        if (*s == '[') in = (size_t)(e - s) >= 9 && !strncmp(s, "[rosters]", 9);
        else if (in && inst_ini_is(s, key, 0)) {
            const char *v = s + strlen(key) + 1, *ve = e;
            size_t n;
            while (ve > v && (ve[-1] == '\r' || ve[-1] == ' ' || ve[-1] == '\t')) ve--;
            n = (size_t)(ve - v) < cap - 1 ? (size_t)(ve - v) : cap - 1;
            memcpy(out, v, n); out[n] = 0;
            return 1;
        }
        p = *e ? e + 1 : e;
    }
    return 0;
}

static int inst_ini(inst_job *j)
{
    char p[FS_MAXPATH], d[FS_MAXPATH];
    size_t n;
    unsigned char *t;
    char *o;
    const char *v = j->set ? "patch" : "shipped";
    int had;
    fs_join(p, sizeof p, j->dest, "nba99fix.ini");
    had = fs_attr(p) == 1;
    if (had) t = fs_read(p, &n);
    else { fs_join(d, sizeof d, j->dest, "nba99fix.ini.default"); t = fs_read(d, &n); }
    if (!t) { il(j, "Cannot read %s.", had ? "nba99fix.ini" : "nba99fix.ini.default"); return 0; }
    o = inst_ini_set((const char *)t, "Set", v);
    free(t);
    if (o && j->jordan_art) { char *o2 = inst_ini_set(o, "JordanArt", j->jordan_art); free(o); o = o2; }
    if (o && j->jordan_intro) { char *o2 = inst_ini_set(o, "JordanIntro", j->jordan_intro); free(o); o = o2; }
    if (o && j->jordan_tone) { char *o2 = inst_ini_set(o, "JordanTone", j->jordan_tone); free(o); o = o2; }
    if (!o || !fs_write(p, o, strlen(o))) { free(o); il(j, "Cannot write nba99fix.ini."); return 0; }
    free(o);
    il(j, "nba99fix.ini: %s, roster set %s.", had ? "your settings kept" : "made from nba99fix.ini.default", v);
    return 1;
}

static void inst_cleanup(inst_job *j)
{
    int i;
    for (i = 0; i < j->nfiles; i++) free(j->files[i]);
    free(j->files); j->files = NULL; j->nfiles = j->cfiles = 0;
    free(j->patch_buf); j->patch_buf = NULL;
    if (j->src.is_iso) iso_close(&j->src.im);
    if (j->logf) fclose(j->logf);
    j->logf = NULL;
}

/* the whole job. 1 if the install (or repair) finished */
static int inst_run(inst_job *j)
{
    char p[FS_MAXPATH];
    int ok = 0;
    j->step_base = 0; j->step_span = 10;
    if (!inst_check(j)) { il(j, "Nothing was written."); goto out; }
    if (!fs_mkdirs(j->dest)) { il(j, "Cannot make the folder %s.", j->dest); goto out; }
    fs_join(p, sizeof p, j->dest, "logs");
    fs_mkdirs(p);
    fs_join(p, sizeof p, j->dest, "logs\\install.log");
    j->logf = fs_open(p, "ab");
    il(j, "---- %s ----", j->repair ? "Repair" : "Install");
    il(j, "Source %s, patch %s, destination %s, roster set %s.", j->source, j->patch, j->dest, j->set ? "patch" : "shipped");
    il(j, "NBA Live 2000 demo: %s. NBA Live 2001 demo: %s.", j->demo2000[0] ? j->demo2000 : "none", j->demo2001[0] ? j->demo2001 : "none");
    j->step_base = 10; j->step_span = 820;
    if (!inst_copy_disc(j)) goto fail;
    j->step_base = 830; j->step_span = 60;
    if (!inst_unpack_patch(j)) goto fail;
    j->step_base = 890; j->step_span = 60;
    if (!inst_rosters(j)) goto fail;
    j->step_base = 950; j->step_span = 30;
    if (!inst_fixes_run(j, k_speechfix, SPEECHFIX_COUNT) || !inst_jordan(j)) goto fail;
    j->step_base = 980; j->step_span = 20;
    if (!inst_ours(j) || !inst_ini(j)) goto fail;
    inst_prog(j, 1, 1);
    il(j, "%s finished. Start the game with NBALive99.exe in %s.", j->repair ? "Repair" : "Install", j->dest);
    ok = 1;
    goto out;
fail:
    il(j, j->cancel ? "Stopped. Run the installer again on the same folder to finish (it repairs)." :
                      "The install did not finish. Run the installer again on the same folder to finish (it repairs).");
out:
    inst_cleanup(j);
    return ok;
}

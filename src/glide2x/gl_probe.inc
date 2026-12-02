/*
 * 0.7.0 probes (Debug build only; [nba99] Probe07=1, default 0; [nba99] Probe07Secs, default 10).
 * Included by gl_d3d.cpp. Counting and logging only: nothing the game sees changes.
 *
 * A1 texture formats: every grTexSource, grTexDownloadMipMap, grTexDownloadMipMapLevel and
 *    grTexDownloadMipMapLevelPartial call is counted by Glide texture format, separately for the
 *    front end and the match. The first call of each format is logged at once. Question: do the
 *    8-bit palettised formats P_8 (0x5) and AP_88 (0xE) ever arrive?
 * A3 anti-aliased draws: grAADrawTriangle, grAADrawLine (and grAADrawPoint, grAADrawPolygon,
 *    grAADrawPolygonVertexList, guAADrawTriangleWithClip) counted the same way.
 * A4 texture memory: after every buffer swap, our texture cache is measured (valid textures,
 *    their Glide bytes and the Direct3D bytes we made for them); the high-water marks are kept
 *    with the frame they were reached, plus the highest texture memory address the game
 *    downloaded to on each TMU.
 * A7 fog: grFogMode calls counted by mode, grFogColorValue and grFogTable calls counted; the
 *    first non-zero mode is logged once with the fog colour and table state at that moment.
 *
 * Front end or match: the same signal as the step lock (gl_d3d.cpp step_lock): a match is
 * running while nba99core's simulation step count (singleailoop) has moved within the last
 * 250 ms. Without nba99core's statistics every call counts as front end (the report says so).
 * Report: every Probe07Secs (checked at each buffer swap) and when the DLL unloads (the game
 * loads glide2x twice: the detect pass gives a short report "at unload", the real one "at exit").
 * All counts are totals since this load of the DLL.
 *
 * Picture markers (0.7.0 work item B, nba99core markers.inc): every queued batch is tallied by the
 * marker in force (front-end 3D, match 3D, 2D, HUD / 4:3 layer, or "no markers"), and the tally of
 * the first frames after every change of frame kind (front end, match, front end over a match) is
 * logged, so a Wine run shows where each marker lands.
 */
static const char *const k_pr_fmt[16] = {
    "RGB_332", "YIQ_422", "ALPHA_8", "INTENSITY_8", "ALPHA_INTENSITY_44", "P_8", "0x6", "0x7",
    "ARGB_8332", "AYIQ_8422", "RGB_565", "ARGB_1555", "ARGB_4444", "ALPHA_INTENSITY_88", "AP_88", "other",
};
static const char *const k_pr_where[PR_NWHERE] = { "grTexSource", "grTexDownloadMipMap", "grTexDownloadMipMapLevel",
                                                   "grTexDownloadMipMapLevelPartial" };
static const char *const k_pr_aa[PR_NAA] = { "grAADrawTriangle", "grAADrawLine", "grAADrawPoint", "grAADrawPolygon",
                                             "grAADrawPolygonVertexList", "guAADrawTriangleWithClip" };
#define PR_FOGMODES 8

static struct {
    int match;                              /* 1 while a match runs (see above) */
    int signal;                             /* 1 when nba99core's step count is there */
    long last_steps;
    double last_step_ms, last_report_ms;
    long phase_changes;
    long tex[2][PR_NWHERE][16];             /* [front end, match][where][format] */
    int fmt_seen[16];
    long aa[2][PR_NAA];
    int aa_seen[PR_NAA];
    /* texture memory */
    int now_n;
    double now_glide, now_d3d;
    int hw_n; uint32_t hw_n_frame;
    double hw_glide; uint32_t hw_glide_frame;
    double hw_d3d; uint32_t hw_d3d_frame;
    int hw_slots;                           /* entries in the cache list, valid or not */
    FxU32 top[NUM_TMUS];                    /* highest start + size downloaded, per TMU */
    /* fog */
    struct { FxI32 mode; long n[2]; } fog[PR_FOGMODES];
    int nfog;
    long fog_other, fog_colour_n, fog_table_n;
    FxU32 fog_colour;
    int fog_logged;
} pr;

static const char *pr_phase(int m) { return m ? "match" : "front end"; }

/* picture markers */
static struct {
    long tris[5];          /* this frame: [0] 3D outside the match, [1] match 3D, [2] 2D, [3] HUD/4:3, [4] no markers */
    int kind;              /* last frame's kind: 0 front end, 1 match, 2 front end over a match, -1 none yet */
    int left;              /* frames still to log after a change */
    long changes;
    long over_edges;
    long last_over;
    long gm[2][2][2];      /* since start: triangles by [our 3D phase][game's mipmapping on][game's bilinear on] */
} pk = { {0, 0, 0, 0, 0}, -1, 0, 0, 0, 0, {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}} };
static const char *const k_pk_kind[3] = { "front end", "match", "front end over a match" };

void probe_draw(int n)
{
    nba99_stats *st = core_stats();
    int ph = !st || !st->markers ? 4 : st->ws_hud ? 3 : st->draw_2d ? 2 : st->match_3d ? 1 : 0;
    pk.tris[ph] += n / 3;
    pk.gm[G.phase3d ? 1 : 0][G.tex_mipmode[0] != GR_MIPMAP_DISABLE][G.tex_filter_min[0] || G.tex_filter_mag[0] ? 1 : 0] += n / 3;
}

void probe_marks_swap(nba99_stats *st)
{
    int kind = st->fe_over_match ? 2 : st->match_3d ? 1 : 0;
    if (st->fe_over_match != pk.last_over) {
        pk.last_over = st->fe_over_match;
        if (pk.over_edges++ < 200) glog("probe07 marks: front end over a match %s (frame %u)", st->fe_over_match ? "starts" : "ends", G.frame);
    }
    if (kind != pk.kind) {
        if (pk.changes++ < 200) {
            glog("probe07 marks: frame %u is %s (was %s); markers in 0x%lx", G.frame, k_pk_kind[kind],
                 pk.kind < 0 ? "none" : k_pk_kind[pk.kind], (long)st->markers);
            pk.left = 3;
        }
        pk.kind = kind;
    }
    if (!pk.left && G.frame % 600 == 0) pk.left = 1;   /* a steady sample as well */
    if (pk.left > 0) {
        pk.left--;
        glog("probe07 marks: frame %u triangles: 3D outside the match %ld, match 3D %ld, 2D %ld, HUD/4:3 %ld, no markers %ld",
             G.frame, pk.tris[0], pk.tris[1], pk.tris[2], pk.tris[3], pk.tris[4]);
    }
    memset(pk.tris, 0, sizeof pk.tris);
}

void probe_tex(int where, FxI32 format, FxU32 start, FxU32 size, int tmu)
{
    int f = format >= 0 && format < 15 ? format : 15;
    if (where < 0 || where >= PR_NWHERE) return;
    pr.tex[pr.match][where][f]++;
    if (!(pr.fmt_seen[f] & (1 << where))) {
        pr.fmt_seen[f] |= 1 << where;
        glog("probe07 tex: first %s of format 0x%lx %s (tmu %d, address 0x%lx, %s, frame %u)", k_pr_where[where],
             (long)format, k_pr_fmt[f], tmu, (unsigned long)start, pr_phase(pr.match), G.frame);
    }
    if (size && tmu >= 0 && tmu < NUM_TMUS && start + size > pr.top[tmu]) pr.top[tmu] = start + size;
}

void probe_aa(int what, uint32_t caller)
{
    if (what < 0 || what >= PR_NAA) return;
    pr.aa[pr.match][what]++;
    if (!pr.aa_seen[what]++)
        glog("probe07 aa: first %s (caller %08x, %s, frame %u)", k_pr_aa[what], caller, pr_phase(pr.match), G.frame);
}

static const char *pr_fog_name(FxI32 mode, char *b, int cap)
{
    static const char *const base[4] = { "disable", "with iterated alpha", "with table", "with iterated z" };
    int m = mode & 0xFF;
    _snprintf(b, cap, "%s%s%s", m < 4 ? base[m] : "unknown", (mode & 0x100) ? " + mult2" : "", (mode & 0x200) ? " + add2" : "");
    b[cap - 1] = 0;
    return b;
}

void probe_fog(int what, FxI32 value)
{
    int i;
    if (what == 1) { pr.fog_colour_n++; pr.fog_colour = (FxU32)value; return; }
    if (what == 2) { pr.fog_table_n++; return; }
    for (i = 0; i < pr.nfog; i++) if (pr.fog[i].mode == value) break;
    if (i == pr.nfog) {
        if (pr.nfog < PR_FOGMODES) { pr.fog[i].mode = value; pr.nfog++; }
        else { pr.fog_other++; i = -1; }
    }
    if (i >= 0) pr.fog[i].n[pr.match]++;
    if (value && !pr.fog_logged) {
        char b[64];
        pr.fog_logged = 1;
        glog("probe07 fog: first grFogMode with a non-zero mode: 0x%lx (%s), %s, frame %u; fog colour 0x%06lx (%ld grFogColorValue "
             "calls so far), %ld grFogTable calls so far",
             (long)value, pr_fog_name(value, b, sizeof b), pr_phase(pr.match), G.frame, (unsigned long)(pr.fog_colour & 0xFFFFFF),
             pr.fog_colour_n, pr.fog_table_n);
    }
}

/* our texture cache now: valid textures, their Glide bytes and the Direct3D bytes we made */
static void pr_measure(void)
{
    int i, L, n = 0;
    double gb = 0, db = 0;
    for (i = 0; i < tex_count; i++) {
        const TexEntry *e = tex_list[i];
        if (!e->valid) continue;
        n++;
        gb += e->size;
        for (L = 0; L < e->levels; L++) {
            int w, h;
            tex_dims(e->largeLod + L, e->aspect, &w, &h);
            db += (double)w * h * (e->kind >= 2 ? 2 : 4);
        }
    }
    pr.now_n = n; pr.now_glide = gb; pr.now_d3d = db;
    if (n > pr.hw_n) { pr.hw_n = n; pr.hw_n_frame = G.frame; }
    if (gb > pr.hw_glide) { pr.hw_glide = gb; pr.hw_glide_frame = G.frame; }
    if (db > pr.hw_d3d) { pr.hw_d3d = db; pr.hw_d3d_frame = G.frame; }
    if (tex_count > pr.hw_slots) pr.hw_slots = tex_count;
}

static void pr_report(const char *why)
{
    char line[900];
    int f, w, m, i, n, k, pal = 0;
    pr_measure();
    glog("probe07 report %s: frame %u, now %s, match signal %s, %ld front end/match changes", why, G.frame, pr_phase(pr.match),
         pr.signal ? "nba99core steps" : "none (no nba99core statistics: all counted as front end)", pr.phase_changes);
    for (f = 0; f < 16; f++) {
        long any = 0;
        for (m = 0; m < 2; m++) for (w = 0; w < PR_NWHERE; w++) any += pr.tex[m][w][f];
        if (!any) continue;
        if (f == GR_TEXFMT_P_8 || f == GR_TEXFMT_AP_88) pal = 1;
        glog("probe07 tex fmt 0x%x %-18s source fe %ld match %ld | mipmap fe %ld match %ld | level fe %ld match %ld | partial fe %ld match %ld",
             f, k_pr_fmt[f], pr.tex[0][PR_SOURCE][f], pr.tex[1][PR_SOURCE][f], pr.tex[0][PR_MIPMAP][f], pr.tex[1][PR_MIPMAP][f],
             pr.tex[0][PR_LEVEL][f], pr.tex[1][PR_LEVEL][f], pr.tex[0][PR_PARTIAL][f], pr.tex[1][PR_PARTIAL][f]);
    }
    glog("probe07 tex: 8-bit palettised (P_8 0x5, AP_88 0xE) %s", pal ? "SEEN (see the lines above)" : "not seen so far");
    glog("probe07 filter: triangles by the game's TMU0 settings (mip off point / mip off bilinear / mip on point / mip on bilinear): "
         "our 3D %ld/%ld/%ld/%ld, rest %ld/%ld/%ld/%ld", pk.gm[1][0][0], pk.gm[1][0][1], pk.gm[1][1][0], pk.gm[1][1][1],
         pk.gm[0][0][0], pk.gm[0][0][1], pk.gm[0][1][0], pk.gm[0][1][1]);
    n = 0; line[0] = 0;
    for (i = 0; i < PR_NAA; i++) {
        k = _snprintf(line + n, sizeof line - n - 1, "%s%s fe %ld match %ld", i ? " | " : "", k_pr_aa[i], pr.aa[0][i], pr.aa[1][i]);
        if (k < 0) break;
        n += k; line[n] = 0;
    }
    glog("probe07 aa: %s", line);
    glog("probe07 texmem: now %d textures, %.0f KB Glide, %.0f KB D3D; high-water %d textures (frame %u), %.0f KB Glide (frame %u), "
         "%.0f KB D3D (frame %u); cache list %d entries; highest address downloaded TMU0 0x%lx TMU1 0x%lx (of 0x%lx)",
         pr.now_n, pr.now_glide / 1024.0, pr.now_d3d / 1024.0, pr.hw_n, pr.hw_n_frame, pr.hw_glide / 1024.0, pr.hw_glide_frame,
         pr.hw_d3d / 1024.0, pr.hw_d3d_frame, pr.hw_slots, (unsigned long)pr.top[0], (unsigned long)pr.top[1],
         (unsigned long)TMU_MEM_SIZE);
    n = 0; line[0] = 0;
    for (i = 0; i < pr.nfog; i++) {
        k = _snprintf(line + n, sizeof line - n - 1, "%smode 0x%lx fe %ld match %ld", i ? ", " : "", (long)pr.fog[i].mode,
                      pr.fog[i].n[0], pr.fog[i].n[1]);
        if (k < 0) break;
        n += k; line[n] = 0;
    }
    glog("probe07 fog: grFogMode %s%s; grFogColorValue %ld (last 0x%06lx); grFogTable %ld", pr.nfog ? line : "never called",
         pr.fog_other ? " (more modes not listed)" : "", pr.fog_colour_n, (unsigned long)(pr.fog_colour & 0xFFFFFF), pr.fog_table_n);
}

void probe_swap(void)
{
    nba99_stats *st = core_stats();
    double now = gnow_ms();
    int m = 0;
    if (st) {
        pr.signal = 1;
        if (st->sim_steps != pr.last_steps) { pr.last_steps = st->sim_steps; pr.last_step_ms = now; }
        m = pr.last_step_ms > 0 && now - pr.last_step_ms <= 250.0;
    }
    if (m != pr.match) {
        pr.match = m;
        if (pr.phase_changes++ < 100) glog("probe07: now %s (frame %u)", pr_phase(m), G.frame);
    }
    pr_measure();
    if (!pr.last_report_ms) pr.last_report_ms = now;
    if (now - pr.last_report_ms >= G.cfg_probe07_ms) {
        pr.last_report_ms = now;
        pr_report("every interval");
    }
}

void probe_exit(const char *why)
{
    pr_report(why);
}

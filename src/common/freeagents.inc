/*
 * freeagents.inc - the free agent exchange between the two roster sets (0.5.1).
 *
 * Each set gets, as free agents, the players of the other set it does not have: the shipped set
 * the players the v1.1 patch added (and our 12), the patch set the players the patch deleted (and
 * Jordan). The records come from the user's own tables at install time; nothing of EA's is here.
 * The rule and its reasons are in src/nba99db/freeagents.py (the Python reference); this code
 * gives byte-identical tables (the rosterdb test checks it).
 *
 * Memory buffers only; malloc/free/memcpy/memcmp (msvcrt). Needs rosterdb.inc first.
 */

#define FA_TEAM 29
#define FA_GAME_IDS_FROM 1000

typedef struct { uint32_t off, len; } fa_field;

/* offset (in the record, byte 0 = delete flag) and length of a field; 0 if missing */
static int fa_find(const uint8_t *b, const rdb_table *t, const char *name, fa_field *f)
{
    uint32_t o, pos = 1;
    size_t n = strlen(name);
    for (o = 32; o + 32 <= t->hlen && b[o] != 0x0D; o += 32) {
        size_t i;
        int same = 1;
        for (i = 0; i < 11; i++) {
            char c = (char)((b[o + i] >= 'a' && b[o + i] <= 'z') ? b[o + i] - 32 : b[o + i]);
            char w = i < n ? name[i] : 0;
            if (c != w) { same = 0; break; }
            if (!c) break;
        }
        if (same) { f->off = pos; f->len = b[o + 16]; return 1; }
        pos += b[o + 16];
    }
    return 0;
}

static int fa_num(const uint8_t *r, const fa_field *f)
{
    uint32_t i;
    int v = 0, neg = 0, any = 0;
    for (i = 0; i < f->len; i++) {
        uint8_t c = r[f->off + i];
        if (c == '-') neg = 1;
        else if (c >= '0' && c <= '9') { v = v * 10 + (c - '0'); any = 1; }
    }
    return any ? (neg ? -v : v) : 0;
}

/* a whole number, right-aligned and space padded, as the game writes it */
static void fa_put_num(uint8_t *r, const fa_field *f, int v)
{
    uint32_t i = f->len;
    memset(r + f->off, ' ', f->len);
    if (v == 0) { r[f->off + f->len - 1] = '0'; return; }
    while (v && i) { r[f->off + --i] = (uint8_t)('0' + v % 10); v /= 10; }
}

static int fa_blank(const uint8_t *r, const fa_field *f)
{
    uint32_t i;
    for (i = 0; i < f->len; i++) if (r[f->off + i] != ' ' && r[f->off + i] != 0) return 0;
    return 1;
}

/* 0.7.3: is the text field exactly s (padded with spaces or zeros)? */
static int fa_text_is(const uint8_t *r, const fa_field *f, const char *s)
{
    uint32_t i, n = (uint32_t)strlen(s);
    if (n > f->len || memcmp(r + f->off, s, n)) return 0;
    for (i = n; i < f->len; i++) if (r[f->off + i] != ' ' && r[f->off + i] != 0) return 0;
    return 1;
}

/* is the key (padded ID7 bytes) in the table's live records? */
static int fa_has_key(const uint8_t *b, const rdb_table *t, const fa_field *id7, const uint8_t *key)
{
    uint32_t i;
    for (i = 0; i < t->count; i++) {
        const uint8_t *r = b + t->hlen + (size_t)i * t->rlen;
        if (r[0] != '*' && !memcmp(r + id7->off, key, id7->len)) return 1;
    }
    return 0;
}

static int fa_key_is(const uint8_t *key, uint32_t len, const char *s)
{
    uint32_t i, n = (uint32_t)strlen(s);
    if (n > len) return 0;
    for (i = 0; i < len; i++) if (key[i] != (i < n ? (uint8_t)s[i] : ' ')) return 0;
    return 1;
}

/* one man under two keys: Brian Williams took the name Bison Dele in 1998 */
static const char *const k_fa_same_man[][2] = { { "BRWILLI", "BIDELE" } };

static int fa_same_man_present(const uint8_t *b, const rdb_table *t, const fa_field *id7, const uint8_t *key)
{
    size_t p;
    uint8_t other[16];
    for (p = 0; p < sizeof k_fa_same_man / sizeof k_fa_same_man[0]; p++) {
        int k;
        for (k = 0; k < 2; k++) {
            const char *o = k_fa_same_man[p][1 - k];
            uint32_t i, n = (uint32_t)strlen(o);
            if (!fa_key_is(key, id7->len, k_fa_same_man[p][k]) || id7->len > sizeof other) continue;
            for (i = 0; i < id7->len; i++) other[i] = (uint8_t)(i < n ? o[i] : ' ');
            if (fa_has_key(b, t, id7, other)) return 1;
        }
    }
    return 0;
}

/* table image with extra records appended (count updated); NULL if out of memory */
static uint8_t *fa_grow(const uint8_t *b, uint32_t n, const rdb_table *t, const uint8_t *add, uint32_t nadd, uint32_t *outn)
{
    uint32_t keep = t->hlen + t->count * t->rlen, tail = n - keep, nrec = t->count + nadd;
    uint8_t *o = (uint8_t *)malloc((size_t)keep + (size_t)nadd * t->rlen + tail);
    if (!o) return NULL;
    memcpy(o, b, keep);
    if (nadd) memcpy(o + keep, add, (size_t)nadd * t->rlen);
    memcpy(o + keep + (size_t)nadd * t->rlen, b + keep, tail);
    o[4] = (uint8_t)nrec; o[5] = (uint8_t)(nrec >> 8); o[6] = (uint8_t)(nrec >> 16); o[7] = (uint8_t)(nrec >> 24);
    *outn = keep + nadd * t->rlen + tail;
    return o;
}

/* order: NAME then FNAME bytes, then source order (stable) */
static int fa_before(const uint8_t *a, const uint8_t *b, const fa_field *nm, const fa_field *fn, uint32_t ia, uint32_t ib)
{
    int c = memcmp(a + nm->off, b + nm->off, nm->len);
    if (!c) c = memcmp(a + fn->off, b + fn->off, fn->len);
    if (!c) return ia < ib;
    return c < 0;
}

/*
 * Add to the target set (to_pl, to_ca) the source set's players it lacks, as free agents.
 * RDB_CHANGED: *out_pl and *out_ca (malloc'd) hold the new tables; RDB_UNCHANGED: nothing to add;
 * RDB_REFUSED or RDB_ERROR: not changed. msg says what happened.
 */
static int fa_exchange(const uint8_t *to_pl, uint32_t to_pln, const uint8_t *to_ca, uint32_t to_can,
                       const uint8_t *fr_pl, uint32_t fr_pln, const uint8_t *fr_ca, uint32_t fr_can,
                       uint8_t **out_pl, uint32_t *out_pln, uint8_t **out_ca, uint32_t *out_can,
                       char *msg, size_t msgn)
{
    rdb_table tp, tc, fp, fc;
    fa_field id7, team, oteam, pos, pid, nm, fn, cpid;
    uint32_t i, k, nmove = 0, nrows = 0, *idx = NULL;
    uint8_t *pl = NULL, *ca = NULL;
    int next_id = 0, fa = 0, r = RDB_ERROR;
    *out_pl = *out_ca = NULL; *out_pln = *out_can = 0;
    if (!rdb_table_info(to_pl, to_pln, &tp) || !rdb_table_info(to_ca, to_can, &tc) ||
        !rdb_table_info(fr_pl, fr_pln, &fp) || !rdb_table_info(fr_ca, fr_can, &fc)) {
        RDB_FMT(msg, msgn, "a table is not readable"); return RDB_ERROR;
    }
    if (tp.layout_crc != fp.layout_crc || tp.rlen != fp.rlen || tc.layout_crc != fc.layout_crc || tc.rlen != fc.rlen) {
        RDB_FMT(msg, msgn, "the two sets' tables have different layouts; not changed"); return RDB_REFUSED;
    }
    if (!fa_find(to_pl, &tp, "ID7", &id7) || !fa_find(to_pl, &tp, "TEAM", &team) || !fa_find(to_pl, &tp, "ORIGTEAM", &oteam) ||
        !fa_find(to_pl, &tp, "ROSTERPOS", &pos) || !fa_find(to_pl, &tp, "PLAYERID", &pid) ||
        !fa_find(to_pl, &tp, "NAME", &nm) || !fa_find(to_pl, &tp, "FNAME", &fn) || !fa_find(to_ca, &tc, "PLAYERID", &cpid)) {
        RDB_FMT(msg, msgn, "a field is missing; not changed"); return RDB_REFUSED;
    }
    for (i = 0; i < tp.count; i++) {
        const uint8_t *u = to_pl + tp.hlen + (size_t)i * tp.rlen;
        if (u[0] == '*') continue;
        if (fa_num(u, &pid) > next_id) next_id = fa_num(u, &pid);
        if (fa_num(u, &team) == FA_TEAM) fa++;
    }
    next_id++;
    idx = (uint32_t *)malloc(sizeof *idx * (fp.count + 1));
    if (!idx) { RDB_FMT(msg, msgn, "out of memory"); return RDB_ERROR; }
    for (i = 0; i < fp.count; i++) {
        const uint8_t *u = fr_pl + fp.hlen + (size_t)i * fp.rlen;
        uint32_t m;
        int dup = 0;
        if (u[0] == '*' || fa_blank(u, &id7) || fa_num(u, &team) > FA_TEAM) continue;
        if (fa_has_key(to_pl, &tp, &id7, u + id7.off) || fa_same_man_present(to_pl, &tp, &id7, u + id7.off)) continue;
        for (m = 0; m < nmove && !dup; m++) dup = !memcmp(fr_pl + fp.hlen + (size_t)idx[m] * fp.rlen + id7.off, u + id7.off, id7.len);
        if (dup) continue;
        /* insertion in order */
        m = nmove++;
        while (m > 0 && fa_before(u, fr_pl + fp.hlen + (size_t)idx[m - 1] * fp.rlen, &nm, &fn, i, idx[m - 1])) { idx[m] = idx[m - 1]; m--; }
        idx[m] = i;
    }
    if (!nmove) { free(idx); RDB_FMT(msg, msgn, "already has every player of the other set"); return RDB_UNCHANGED; }
    if (next_id + (int)nmove > FA_GAME_IDS_FROM) { free(idx); RDB_FMT(msg, msgn, "PLAYERIDs would reach %d; not changed", FA_GAME_IDS_FROM); return RDB_REFUSED; }
    if (fa + (int)nmove > 99) { free(idx); RDB_FMT(msg, msgn, "more than 99 free agents; not changed"); return RDB_REFUSED; }
    /* new player records */
    pl = (uint8_t *)malloc((size_t)nmove * tp.rlen);
    if (!pl) goto oom;
    for (k = 0; k < nmove; k++) {
        uint8_t *w = pl + (size_t)k * tp.rlen;
        const uint8_t *u = fr_pl + fp.hlen + (size_t)idx[k] * fp.rlen;
        uint32_t c;
        int old = fa_num(u, &pid);
        memcpy(w, u, tp.rlen);
        fa_put_num(w, &pid, next_id + (int)k);
        fa_put_num(w, &team, FA_TEAM);
        fa_put_num(w, &oteam, FA_TEAM);
        fa_put_num(w, &pos, fa + (int)k);
        for (c = 0; c < fc.count; c++) {
            const uint8_t *cr = fr_ca + fc.hlen + (size_t)c * fc.rlen;
            if (cr[0] != '*' && fa_num(cr, &cpid) == old) nrows++;
        }
    }
    /* their career rows */
    ca = (uint8_t *)malloc((size_t)(nrows ? nrows : 1) * tc.rlen);
    if (!ca) goto oom;
    nrows = 0;
    for (k = 0; k < nmove; k++) {
        const uint8_t *u = fr_pl + fp.hlen + (size_t)idx[k] * fp.rlen;
        int old = fa_num(u, &pid);
        uint32_t c;
        for (c = 0; c < fc.count; c++) {
            const uint8_t *cr = fr_ca + fc.hlen + (size_t)c * fc.rlen;
            if (cr[0] == '*' || fa_num(cr, &cpid) != old) continue;
            memcpy(ca + (size_t)nrows * tc.rlen, cr, tc.rlen);
            fa_put_num(ca + (size_t)nrows * tc.rlen, &cpid, next_id + (int)k);
            nrows++;
        }
    }
    *out_pl = fa_grow(to_pl, to_pln, &tp, pl, nmove, out_pln);
    *out_ca = fa_grow(to_ca, to_can, &tc, ca, nrows, out_can);
    if (!*out_pl || !*out_ca) { free(*out_pl); free(*out_ca); *out_pl = *out_ca = NULL; goto oom; }
    /* every free agent gets a new ROSTERPOS in name order: the game lists them by ROSTERPOS */
    {
        uint32_t total = tp.count + nmove, nfa = 0, m;
        uint8_t *base = *out_pl + tp.hlen;
        uint32_t *fi = (uint32_t *)malloc(sizeof *fi * (total + 1));
        if (!fi) { free(*out_pl); free(*out_ca); *out_pl = *out_ca = NULL; goto oom; }
        for (i = 0; i < total; i++) {
            const uint8_t *u = base + (size_t)i * tp.rlen;
            if (u[0] == '*' || fa_num(u, &team) != FA_TEAM) continue;
            m = nfa++;
            while (m > 0 && fa_before(u, base + (size_t)fi[m - 1] * tp.rlen, &nm, &fn, i, fi[m - 1])) { fi[m] = fi[m - 1]; m--; }
            fi[m] = i;
        }
        for (m = 0; m < nfa; m++) fa_put_num(base + (size_t)fi[m] * tp.rlen, &pos, (int)m);
        free(fi);
    }
    RDB_FMT(msg, msgn, "added %u free agents (PLAYERID %d to %d) with %u career rows", (unsigned)nmove, next_id, next_id + (int)nmove - 1, (unsigned)nrows);
    r = RDB_CHANGED;
    goto out;
oom:
    RDB_FMT(msg, msgn, "out of memory");
out:
    free(idx); free(pl); free(ca);
    return r;
}

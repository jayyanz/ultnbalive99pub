/*
 * rosterdb.inc - applies our roster data files (NBA99ADD v1) to the game's DBF tables.
 *
 * Used by the installer (and the rosterdb test program). Works on memory buffers only, so the
 * caller does all file I/O; uses malloc/free/memcpy/memcmp/strlen (msvcrt) and nothing else.
 * Same rules as the Python reference (src/nba99db/rosterdat.py); the test checks the two give
 * byte-identical tables.
 *
 * Data file (little endian):
 *   header, 32 bytes: "NBA99ADD", u32 version (1), u32 section count, u32 CRC-32 of every byte
 *                     after the header, 12 bytes zero
 *   per section, 32 bytes: table name (16, zero padded), u32 layout CRC, u16 record length,
 *                     u16 key offset, u8 key length, u8 operation, u16 zero, u32 record count;
 *                     for MODIFY a record-length byte mask; then the records
 * Layout CRC: CRC-32 (zlib polynomial) of "NAME:T:LEN:DEC;" for every field descriptor, in order,
 * name in upper case. Operations (each safe to repeat):
 *   APPEND   add the records; skipped if all their keys are there, refused if only some are
 *   MODIFY   copy the masked bytes into every live record with the same key
 *   REPLACE  remove every record with one of our keys, then add ours
 * Included into a .cpp after common/nba99_cxx.h; the caller's NBA99_C_BEGIN/END apply.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum { RDB_APPEND = 0, RDB_MODIFY = 1, RDB_REPLACE = 2 };
enum { RDB_ERROR = -1, RDB_REFUSED = 0, RDB_UNCHANGED = 1, RDB_CHANGED = 2 };
#define RDB_MAXSEC 16
#ifdef _WIN32
#define RDB_FMT _snprintf     /* msvcrt; the messages are far shorter than the buffers */
#else
#define RDB_FMT snprintf      /* the native test build */
#endif

typedef struct {
    char table[17];
    uint32_t layout_crc;
    uint16_t reclen, key_off;
    uint8_t key_len, op;
    uint32_t count;
    const uint8_t *mask;        /* MODIFY only */
    const uint8_t *recs;        /* count * reclen bytes */
} rdb_section;

typedef struct {
    uint32_t count, hlen, rlen, layout_crc, nfields;
} rdb_table;

static uint32_t rdb_crc32(uint32_t c, const uint8_t *p, size_t n)
{
    size_t i;
    int k;
    c = ~c;
    for (i = 0; i < n; i++) {
        c ^= p[i];
        for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static uint32_t rdb_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rdb_u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* Header of a dBase III (0x03) or Visual FoxPro (0x30) table. Returns 1 if it is sound. */
static int rdb_table_info(const uint8_t *b, uint32_t n, rdb_table *t)
{
    uint32_t o, pos = 1, crc = 0;
    char txt[40];
    memset(t, 0, sizeof *t);
    if (n < 33 || (b[0] != 0x03 && b[0] != 0x30)) return 0;
    t->count = rdb_u32(b + 4);
    t->hlen = rdb_u16(b + 8);
    t->rlen = rdb_u16(b + 10);
    if (t->hlen > n || t->rlen == 0) return 0;
    for (o = 32; o + 32 <= t->hlen && b[o] != 0x0D; o += 32) {
        char name[12];
        int i, len;
        for (i = 0; i < 11 && b[o + i]; i++) name[i] = (char)((b[o + i] >= 'a' && b[o + i] <= 'z') ? b[o + i] - 32 : b[o + i]);
        name[i] = 0;
        len = RDB_FMT(txt, sizeof txt, "%s:%c:%u:%u;", name, (char)b[o + 11], (unsigned)b[o + 16], (unsigned)b[o + 17]);
        if (len <= 0 || len >= (int)sizeof txt) return 0;
        crc = rdb_crc32(crc, (const uint8_t *)txt, (size_t)len);
        pos += b[o + 16];
        t->nfields++;
    }
    if (pos != t->rlen) return 0;
    if ((uint64_t)t->hlen + (uint64_t)t->count * t->rlen > n) return 0;
    t->layout_crc = crc;
    return 1;
}

/* Parse a data file. Returns the section count, or -1 (msg says why). */
static int rdb_data_parse(const uint8_t *b, uint32_t n, rdb_section *s, int max, char *msg, size_t msgn)
{
    uint32_t nsec, i, o = 32;
    if (n < 32 || memcmp(b, "NBA99ADD", 8)) { RDB_FMT(msg, msgn, "not a roster data file"); return -1; }
    if (rdb_u32(b + 8) != 1) { RDB_FMT(msg, msgn, "version %u not supported", (unsigned)rdb_u32(b + 8)); return -1; }
    nsec = rdb_u32(b + 12);
    if (nsec > (uint32_t)max) { RDB_FMT(msg, msgn, "%u sections, at most %d", (unsigned)nsec, max); return -1; }
    if (rdb_crc32(0, b + 32, n - 32) != rdb_u32(b + 16)) { RDB_FMT(msg, msgn, "damaged (CRC)"); return -1; }
    for (i = 0; i < nsec; i++) {
        rdb_section *x = &s[i];
        uint64_t need;
        if (o + 32 > n) { RDB_FMT(msg, msgn, "section %u header cut short", (unsigned)i); return -1; }
        memcpy(x->table, b + o, 16); x->table[16] = 0;
        x->layout_crc = rdb_u32(b + o + 16);
        x->reclen = rdb_u16(b + o + 20);
        x->key_off = rdb_u16(b + o + 22);
        x->key_len = b[o + 24];
        x->op = b[o + 25];
        x->count = rdb_u32(b + o + 28);
        o += 32;
        if (x->op > RDB_REPLACE || x->reclen == 0 || !x->key_len || x->key_off + x->key_len > x->reclen) {
            RDB_FMT(msg, msgn, "section %u (%s) is not valid", (unsigned)i, x->table); return -1;
        }
        x->mask = NULL;
        if (x->op == RDB_MODIFY) {
            if (o + x->reclen > n) { RDB_FMT(msg, msgn, "section %u mask cut short", (unsigned)i); return -1; }
            x->mask = b + o; o += x->reclen;
        }
        need = (uint64_t)x->count * x->reclen;
        if (o + need > n) { RDB_FMT(msg, msgn, "section %u records cut short", (unsigned)i); return -1; }
        x->recs = b + o; o += (uint32_t)need;
    }
    if (o != n) { RDB_FMT(msg, msgn, "%u bytes left over", (unsigned)(n - o)); return -1; }
    return (int)nsec;
}

static int rdb_key_in(const rdb_section *s, const uint8_t *rec)
{
    uint32_t k;
    for (k = 0; k < s->count; k++)
        if (!memcmp(rec + s->key_off, s->recs + (size_t)k * s->reclen + s->key_off, s->key_len)) return 1;
    return 0;
}

/* Apply one section to a table image. On RDB_CHANGED *out (malloc'd, caller frees) holds the new
   table; otherwise *out is NULL. msg describes the outcome either way. */
static int rdb_apply(const uint8_t *b, uint32_t n, const rdb_section *s, uint8_t **out, uint32_t *outn,
                     char *msg, size_t msgn)
{
    rdb_table t;
    uint32_t i, k, tail, nrec;
    const uint8_t *recs;
    uint8_t *o, *w;
    *out = NULL; *outn = 0;
    if (!rdb_table_info(b, n, &t)) { RDB_FMT(msg, msgn, "not a readable table"); return RDB_ERROR; }
    if (t.rlen != s->reclen || t.layout_crc != s->layout_crc) {
        RDB_FMT(msg, msgn, "layout differs from the one the data was built for; not changed"); return RDB_REFUSED;
    }
    recs = b + t.hlen;
    tail = n - (t.hlen + t.count * t.rlen);

    if (s->op == RDB_APPEND) {
        uint32_t present = 0;
        for (k = 0; k < s->count; k++) {
            const uint8_t *r = s->recs + (size_t)k * s->reclen;
            for (i = 0; i < t.count; i++) {
                const uint8_t *u = recs + (size_t)i * t.rlen;
                if (u[0] != '*' && !memcmp(u + s->key_off, r + s->key_off, s->key_len)) { present++; break; }
            }
        }
        if (present == s->count) { RDB_FMT(msg, msgn, "already has these %u records", (unsigned)s->count); return RDB_UNCHANGED; }
        if (present) { RDB_FMT(msg, msgn, "already has %u of our %u keys; not changed", (unsigned)present, (unsigned)s->count); return RDB_REFUSED; }
        nrec = t.count + s->count;
        o = (uint8_t *)malloc((size_t)t.hlen + (size_t)nrec * t.rlen + tail);
        if (!o) { RDB_FMT(msg, msgn, "out of memory"); return RDB_ERROR; }
        memcpy(o, b, t.hlen + t.count * t.rlen);
        memcpy(o + t.hlen + t.count * t.rlen, s->recs, (size_t)s->count * s->reclen);
        memcpy(o + t.hlen + (size_t)nrec * t.rlen, b + n - tail, tail);
        RDB_FMT(msg, msgn, "appended %u records (now %u)", (unsigned)s->count, (unsigned)nrec);
    } else if (s->op == RDB_MODIFY) {
        uint32_t changed = 0, missing = 0;
        o = (uint8_t *)malloc(n);
        if (!o) { RDB_FMT(msg, msgn, "out of memory"); return RDB_ERROR; }
        memcpy(o, b, n);
        nrec = t.count;
        for (k = 0; k < s->count; k++) {
            const uint8_t *r = s->recs + (size_t)k * s->reclen;
            int hit = 0;
            for (i = 0; i < t.count; i++) {
                uint8_t *u = o + t.hlen + (size_t)i * t.rlen;
                uint32_t j;
                int diff = 0;
                if (u[0] == '*' || memcmp(u + s->key_off, r + s->key_off, s->key_len)) continue;
                hit = 1;
                for (j = 0; j < t.rlen; j++)
                    if (s->mask[j] && u[j] != r[j]) { u[j] = r[j]; diff = 1; }
                changed += (uint32_t)diff;
            }
            if (!hit) missing++;
        }
        if (!changed) {
            free(o);
            if (missing) RDB_FMT(msg, msgn, "already has our changes (%u keys not found)", (unsigned)missing);
            else RDB_FMT(msg, msgn, "already has our changes");
            return RDB_UNCHANGED;
        }
        if (missing) RDB_FMT(msg, msgn, "modified %u records, %u keys not found", (unsigned)changed, (unsigned)missing);
        else RDB_FMT(msg, msgn, "modified %u records", (unsigned)changed);
    } else {   /* RDB_REPLACE */
        uint32_t mine = 0, same = 1;
        for (i = 0; i < t.count; i++) {
            const uint8_t *u = recs + (size_t)i * t.rlen;
            if (!rdb_key_in(s, u)) continue;
            if (mine >= s->count || u[0] == '*' || memcmp(u, s->recs + (size_t)mine * s->reclen, t.rlen)) same = 0;
            mine++;
        }
        if (same && mine == s->count) { RDB_FMT(msg, msgn, "already has our %u rows", (unsigned)s->count); return RDB_UNCHANGED; }
        nrec = t.count - mine + s->count;
        o = (uint8_t *)malloc((size_t)t.hlen + (size_t)nrec * t.rlen + tail);
        if (!o) { RDB_FMT(msg, msgn, "out of memory"); return RDB_ERROR; }
        memcpy(o, b, t.hlen);
        w = o + t.hlen;
        for (i = 0; i < t.count; i++) {
            const uint8_t *u = recs + (size_t)i * t.rlen;
            if (rdb_key_in(s, u)) continue;
            memcpy(w, u, t.rlen); w += t.rlen;
        }
        memcpy(w, s->recs, (size_t)s->count * s->reclen); w += (size_t)s->count * s->reclen;
        memcpy(w, b + n - tail, tail);
        RDB_FMT(msg, msgn, "replaced %u rows with %u (now %u)", (unsigned)mine, (unsigned)s->count, (unsigned)nrec);
    }
    o[4] = (uint8_t)nrec; o[5] = (uint8_t)(nrec >> 8); o[6] = (uint8_t)(nrec >> 16); o[7] = (uint8_t)(nrec >> 24);
    *out = o;
    *outn = t.hlen + nrec * t.rlen + tail;
    return RDB_CHANGED;
}

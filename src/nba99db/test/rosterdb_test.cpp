/*
 * rosterdb_test - applies a roster data file to tables with the C++ applier (common/rosterdb.inc).
 *
 *   rosterdb_test DATA.dat IN_FOLDER OUT_FOLDER
 *
 * For every section, reads IN_FOLDER/<table> (or the copy already written to OUT_FOLDER by an
 * earlier section), applies it and writes OUT_FOLDER/<table>. The cloud test (run_test.sh)
 * compares the result with the Python reference (dbtool.py apply) byte for byte, and applies
 * twice to check that a second run changes nothing. Builds natively (g++) or with mingw.
 * Not part of a release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NBA99_C_BEGIN
#include "rosterdb.inc"

static uint8_t *read_all(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    long len;
    uint8_t *b;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    b = (uint8_t *)malloc((size_t)len + 1);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
    fclose(f);
    *n = (uint32_t)len;
    return b;
}

static int write_all(const char *path, const uint8_t *b, uint32_t n)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(b, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

int main(int argc, char **argv)
{
    rdb_section sec[RDB_MAXSEC];
    char msg[200], in[512], outp[512];
    uint32_t dn, i;
    uint8_t *d;
    int ns, bad = 0;
    if (argc != 4) { fprintf(stderr, "usage: rosterdb_test DATA.dat IN_FOLDER OUT_FOLDER\n"); return 2; }
    d = read_all(argv[1], &dn);
    if (!d) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    ns = rdb_data_parse(d, dn, sec, RDB_MAXSEC, msg, sizeof msg);
    if (ns < 0) { fprintf(stderr, "%s: %s\n", argv[1], msg); return 2; }
    for (i = 0; i < (uint32_t)ns; i++) {
        uint8_t *t, *o;
        uint32_t tn, on;
        int r;
        snprintf(outp, sizeof outp, "%s/%s", argv[3], sec[i].table);
        snprintf(in, sizeof in, "%s/%s", argv[2], sec[i].table);
        t = read_all(outp, &tn);              /* an earlier section's result wins */
        if (!t) t = read_all(in, &tn);
        if (!t) { printf("%s: not found, skipped\n", sec[i].table); continue; }
        r = rdb_apply(t, tn, &sec[i], &o, &on, msg, sizeof msg);
        printf("%s op %u: %s\n", sec[i].table, (unsigned)sec[i].op, msg);
        if (r == RDB_CHANGED) {
            if (!write_all(outp, o, on)) { printf("  cannot write %s\n", outp); bad = 1; }
            free(o);
        } else if (r == RDB_UNCHANGED) {
            if (!write_all(outp, t, tn)) bad = 1;
        } else {
            bad = 1;
        }
        free(t);
    }
    free(d);
    return bad;
}
NBA99_C_END

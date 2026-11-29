/*
 * fa_test - the free agent exchange with the C++ code (common/freeagents.inc).
 *
 *   fa_test SHIPPED_FOLDER PATCH_FOLDER OUT_FOLDER
 *
 * Reads each set's PLAYERS.DBF and CAREER.DBF, gives each set the other's players it lacks (both
 * from the tables as read) and writes OUT_FOLDER/shipped and OUT_FOLDER/patch. Then runs the
 * exchange again on the results and fails if that changes anything. run_test.sh compares the
 * output with the Python reference (dbtool.py exchange). Not part of a release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NBA99_C_BEGIN
#include "rosterdb.inc"
#include "freeagents.inc"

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
    static const char *const sets[2] = { "shipped", "patch" };
    uint8_t *pl[2], *ca[2], *npl[2], *nca[2];
    uint32_t pln[2], can[2], npln[2], ncan[2];
    char p[600], msg[200];
    int s, r, bad = 0;
    if (argc != 4) { fprintf(stderr, "usage: fa_test SHIPPED_FOLDER PATCH_FOLDER OUT_FOLDER\n"); return 2; }
    for (s = 0; s < 2; s++) {
        snprintf(p, sizeof p, "%s/PLAYERS.DBF", argv[1 + s]); pl[s] = read_all(p, &pln[s]);
        snprintf(p, sizeof p, "%s/CAREER.DBF", argv[1 + s]); ca[s] = read_all(p, &can[s]);
        if (!pl[s] || !ca[s]) { fprintf(stderr, "cannot read %s's tables\n", sets[s]); return 2; }
    }
    for (s = 0; s < 2; s++) {
        r = fa_exchange(pl[s], pln[s], ca[s], can[s], pl[1 - s], pln[1 - s], ca[1 - s], can[1 - s],
                        &npl[s], &npln[s], &nca[s], &ncan[s], msg, sizeof msg);
        printf("%s: %s\n", sets[s], msg);
        if (r != RDB_CHANGED) return 1;
    }
    for (s = 0; s < 2; s++) {
        uint8_t *a, *b;
        uint32_t an, bn;
        snprintf(p, sizeof p, "%s/%s/PLAYERS.DBF", argv[3], sets[s]); bad |= !write_all(p, npl[s], npln[s]);
        snprintf(p, sizeof p, "%s/%s/CAREER.DBF", argv[3], sets[s]); bad |= !write_all(p, nca[s], ncan[s]);
        r = fa_exchange(npl[s], npln[s], nca[s], ncan[s], pl[1 - s], pln[1 - s], ca[1 - s], can[1 - s], &a, &an, &b, &bn, msg, sizeof msg);
        printf("%s again: %s\n", sets[s], msg);
        if (r != RDB_UNCHANGED) bad = 1;
        free(a); free(b);
    }
    for (s = 0; s < 2; s++) { free(pl[s]); free(ca[s]); free(npl[s]); free(nca[s]); }
    return bad;
}
NBA99_C_END

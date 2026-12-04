/*
 * tonefix_test - the installer's skin tone step (common/headconv.inc hc_tone_fix, 0.7.2) on one face.
 *
 *   tonefix_test PLRDATA.VIV PLAYERS.DBF FACE.fsh COLOR OUT.rgb|OUT.fsh
 *
 * Decodes FACE.fsh (a 192x96 player face), runs the tone fix with the faces of that COLOR learnt from
 * PLRDATA.VIV, prints the log line and writes the fixed picture: OUT.rgb as 192x96x3 RGB bytes (before the
 * median cut), for comparing with the research script on the same input; OUT.fsh as the repair path writes
 * a kept face (hc_tone_face, 256 colours). Builds natively (g++) or with mingw.
 * Not part of a release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NBA99_C_BEGIN
#include "sha256.inc"
#include "viv.inc"
#include "refpack.inc"
#include "filefix.inc"
#include "headconv.inc"

static unsigned char *read_all(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long len;
    unsigned char *b;
    *n = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
    b = (unsigned char *)malloc((size_t)len + 1);
    if (b && fread(b, 1, (size_t)len, f) != (size_t)len) { free(b); b = NULL; }
    fclose(f);
    *n = (size_t)len;
    return b;
}

int main(int argc, char **argv)
{
    hc_inputs in;
    unsigned char rgb[HC_FACE_W * HC_FACE_H * 3], *face;
    size_t fn;
    char note[600];
    FILE *f;
    int r;
    if (argc != 6) { fprintf(stderr, "usage: tonefix_test PLRDATA.VIV PLAYERS.DBF FACE.fsh COLOR OUT.rgb\n"); return 2; }
    memset(&in, 0, sizeof in);
    in.p99 = read_all(argv[1], &in.p99_len);
    in.dbf = read_all(argv[2], &in.dbf_len);
    face = read_all(argv[3], &fn);
    in.color = atoi(argv[4]);
    if (!in.p99 || !in.dbf || !face || !hc_face_rgb(face, fn, rgb)) { fprintf(stderr, "cannot read the inputs\n"); return 1; }
    if (strlen(argv[5]) > 4 && !strcmp(argv[5] + strlen(argv[5]) - 4, ".fsh")) {
        r = hc_tone_face(&in, face, fn, note, sizeof note);
        printf("%s: %s\n", r ? "done" : "not done", note);
        f = fopen(argv[5], "wb");
        if (!f || fwrite(face, 1, fn, f) != fn) return 1;
        fclose(f);
        return r ? 0 : 1;
    }
    r = hc_tone_fix(&in, rgb, note, sizeof note);
    printf("%s: %s\n", r ? "done" : "not done", note);
    f = fopen(argv[5], "wb");
    if (!f || fwrite(rgb, 1, sizeof rgb, f) != sizeof rgb) return 1;
    fclose(f);
    return r ? 0 : 1;
}
NBA99_C_END

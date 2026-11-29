/*
 * filefix_test - runs the installer's file fixes (common/filefix.inc) on a copy of the game.
 *
 *   filefix_test GAME_FOLDER OUT_FOLDER
 *
 * For the speech name fixes (speechfix.inc) and Jordan's base files (jordanbase.inc): reads the
 * archive from GAME_FOLDER, looks at the target in OUT_FOLDER and writes it when needed (the
 * target folders must exist). Also checks SHA-256 against the FIPS 180-4 test vectors, the VIV
 * reader against damaged archives, and the face rewrite: same pixels and colours as the source,
 * and the same layout as the game's own ART\INGAME\PLAYERS\0DEFFACE.FSH. The cloud test
 * (run_test.sh) runs it again to check a second run changes nothing. Builds natively (g++) or
 * with mingw. Not part of a release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

NBA99_C_BEGIN
#include "sha256.inc"
#include "viv.inc"
#include "filefix.inc"
#include "speechfix.inc"
#include "jordanbase.inc"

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

static void join(char *out, size_t cap, const char *root, const char *rel)
{
    size_t i;
    snprintf(out, cap, "%s/%s", root, rel);
    for (i = 0; out[i]; i++) if (out[i] == '\\') out[i] = '/';
}

static int self_test(void)
{
    static const struct { const char *in; const char *hex; } v[] = {
        { "abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" },
        { "", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" },
        { "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" } };
    static const unsigned char good[] = { 'B','I','G','F', 0,0,0,32, 0,0,0,1, 0,0,0,24,
                                          0,0,0,26, 0,0,0,2, 'a','\0', 'h','i', 0,0,0,0 };
    unsigned char bad[sizeof good];
    const unsigned char *p;
    size_t n;
    int i, fails = 0;
    for (i = 0; i < 3; i++) {
        s256_ctx c; char hex[65];
        s256_init(&c); s256_update(&c, (const unsigned char *)v[i].in, strlen(v[i].in)); s256_final(&c, hex);
        if (strcmp(hex, v[i].hex)) { printf("sha256 vector %d wrong: %s\n", i, hex); fails++; }
    }
    if (!viv_find(good, sizeof good, "A", &p, &n) || n != 2 || p[0] != 'h') { printf("viv: entry not found\n"); fails++; }
    if (viv_find(good, sizeof good, "a.x", &p, &n) || viv_find(good, sizeof good, "", &p, &n)) { printf("viv: wrong match\n"); fails++; }
    memcpy(bad, good, sizeof good); bad[23] = 40;           /* size past the end */
    if (viv_find(bad, sizeof bad, "a", &p, &n)) { printf("viv: read past the end\n"); fails++; }
    memcpy(bad, good, sizeof good); bad[25] = 'x';          /* name not terminated */
    if (viv_find(bad, 26, "ax", &p, &n)) { printf("viv: unterminated name\n"); fails++; }
    memcpy(bad, good, sizeof good); bad[11] = 200;          /* count too big */
    if (viv_count(bad, sizeof bad) >= 0) { printf("viv: bad count accepted\n"); fails++; }
    if (viv_count(good, 15) >= 0) { printf("viv: short buffer accepted\n"); fails++; }
    return fails;
}

/* the rewritten face against its source and the game's own face template */
static int face_test(const char *game)
{
    char path[1024];
    size_t an = 0, tn = 0, n, i;
    unsigned char *arch, *tmpl, *out = (unsigned char *)malloc(FF_FACE_SIZE);
    const unsigned char *src;
    int fails = 0;
    join(path, sizeof path, game, "ART\\INGAME\\MISC\\POTATO.VIV"); arch = read_all(path, &an);
    join(path, sizeof path, game, "ART\\INGAME\\PLAYERS\\0DEFFACE.FSH"); tmpl = read_all(path, &tn);
    if (!arch || !tmpl || tn != FF_FACE_SIZE || !viv_find(arch, an, "ZZZK.fsh", &src, &n) || !ff_face(src, n, out)) {
        printf("face test: inputs missing or rewrite failed\n"); fails = 1;
    } else {
        if (memcmp(out, tmpl, 24 + 16) || memcmp(out + 18472, tmpl + 18472, 16)) { printf("face: layout differs from 0DEFFACE.FSH\n"); fails++; }
        for (i = 0; i < 192 * 96; i++) {
            const unsigned char *a = src + 24 + 16 + 192 * 96 + 16 + 4 * src[40 + i];
            const unsigned char *b = out + 18488 + 3 * out[40 + i];
            if (a[2] != b[0] || a[1] != b[1] || a[0] != b[2]) { printf("face: colour differs at %u\n", (unsigned)i); fails++; break; }
        }
    }
    free(arch); free(tmpl); free(out);
    return fails;
}

static int run(const filefix_t *t, int count, const char *game, const char *outroot)
{
    unsigned char *out = (unsigned char *)malloc(FF_MAXOUT);
    int i, errors = 0;
    for (i = 0; i < count; i++) {
        const filefix_t *f = &t[i];
        char ap[1024], tp[1024];
        size_t an = 0, en = 0, on = 0;
        unsigned char *arch, *ex;
        const char *why = "";
        int r;
        join(ap, sizeof ap, game, f->archive);
        join(tp, sizeof tp, outroot, f->target);
        arch = read_all(ap, &an);
        ex = read_all(tp, &en);
        r = ff_plan(f, arch, an, ex, en, out, &on, &why);
        if (r == FF_WRITE) {
            FILE *o = fopen(tp, "wb");
            if (!o || fwrite(out, 1, on, o) != on) { why = "could not write"; r = FF_ERROR; }
            if (o) fclose(o);
        }
        printf("%s: %s\n", f->target, why);
        if (r == FF_ERROR || r == FF_REFUSED) errors++;
        free(arch); free(ex);
    }
    free(out);
    return errors;
}

int main(int argc, char **argv)
{
    int errors;
    if (argc != 3) { printf("usage: filefix_test GAME_FOLDER OUT_FOLDER\n"); return 2; }
    if (self_test() || face_test(argv[1])) return 1;
    errors = run(k_speechfix, SPEECHFIX_COUNT, argv[1], argv[2]);
    errors += run(k_jordanbase, JORDANBASE_COUNT, argv[1], argv[2]);
    return errors ? 1 : 0;
}
NBA99_C_END

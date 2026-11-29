/*
 * jordanspeech_test - builds Michael Jordan's arena announcer entry (common/jordanspeech.inc) from
 * the user's files, as the installer will.
 *
 *   jordanspeech_test DEMO2001_EXE|- SPEECH_FOLDER OUT_FOLDER
 *
 * With "-" for the demo, the intro is the surname-only one (cut from Reggie Jordan's excited take).
 *
 * Reads the 2001 demo's speech banks out of its cabinet (common/cabread.inc), the 99 arena bank from
 * SPEECH_FOLDER (GAMESPCH\\PLYRHDRS.VIV and PLYRDATA.VIV), and writes MIJORDA.HDR and MIJORDA.DAT to
 * OUT_FOLDER, plus take0.wav, take1.wav and take2.wav decoded back from what was written (for
 * comparing with the approved entry and for listening). Runs the build twice to check it gives the
 * same bytes. Builds natively (g++) or with mingw. Not part of a release.
 */
#include "nba99_cxx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

NBA99_C_BEGIN
#include "sha256.inc"
#include "viv.inc"
#include "filefix.inc"
#include "inflate.inc"
#include "cabread.inc"
#include "../third_party/utkencode/utk.h"
#include "../third_party/utkencode/utkenc.inc"
#include "jordanspeech.inc"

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

static int write_all(const char *path, const void *p, size_t n)
{
    FILE *f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(p, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

static void put32(unsigned char *p, unsigned int v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }

static int write_wav(const char *path, const short *pcm, size_t n)
{
    unsigned char h[44];
    FILE *f = fopen(path, "wb");
    size_t i;
    if (!f) return 0;
    memcpy(h, "RIFF", 4); put32(h + 4, (unsigned int)(36 + n * 2)); memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16); h[20] = 1; h[21] = 0; h[22] = 1; h[23] = 0; put32(h + 24, JS_RATE); put32(h + 28, JS_RATE * 2);
    h[32] = 2; h[33] = 0; h[34] = 16; h[35] = 0; memcpy(h + 36, "data", 4); put32(h + 40, (unsigned int)(n * 2));
    fwrite(h, 1, 44, f);
    for (i = 0; i < n; i++) { unsigned char b[2]; b[0] = (unsigned char)pcm[i]; b[1] = (unsigned char)(pcm[i] >> 8); fwrite(b, 1, 2, f); }
    return fclose(f) == 0;
}
NBA99_C_END

int main(int argc, char **argv)
{
    char path[1024], msg[256], hex[65];
    unsigned char *demo = NULL, *hdrs, *data, *oh = NULL, *od = NULL, *oh2 = NULL, *od2 = NULL;
    size_t dn = 0, hn, an, ohn, odn, ohn2, odn2, mjh = 0, mjd = 0;
    const unsigned char *ph = NULL, *pd = NULL;
    cab_want w[4] = { { "\\speech\\XEARPLHR.IDX" }, { "\\speech\\XEARPLHR.FCD" }, { "\\speech\\XEARNDT.IDX" }, { "\\speech\\XEARNDT.FCD" } };
    size_t off[6], len[6];
    int attr[6], nt, k, fails = 0;
    s256_ctx c;
    js_inputs in;
    if (argc != 4) { fprintf(stderr, "usage: jordanspeech_test DEMO2001_EXE|- SPEECH_FOLDER OUT_FOLDER\n"); return 2; }
    snprintf(path, sizeof path, "%s/GAMESPCH/PLYRHDRS.VIV", argv[2]); hdrs = read_all(path, &hn);
    snprintf(path, sizeof path, "%s/GAMESPCH/PLYRDATA.VIV", argv[2]); data = read_all(path, &an);
    if (!hdrs || !data) { fprintf(stderr, "cannot read the speech banks\n"); return 1; }
    if (strcmp(argv[1], "-")) {
        demo = read_all(argv[1], &dn);
        if (!demo || !js_hash(demo, dn, JS_DEMO2001_SIZE, JS_DEMO2001_SHA)) { fprintf(stderr, "not the known 2001 demo\n"); return 1; }
        if (cab_extract(demo, dn, w, 4) != 4) { fprintf(stderr, "cabinet: speech banks not found\n"); return 1; }
        for (k = 0; k < 4; k++) {
            s256_init(&c); s256_update(&c, w[k].data, w[k].size); s256_final(&c, hex);
            printf("cab: %s %u bytes %.16s\n", w[k].name, (unsigned int)w[k].size, hex);
        }
        if (!js_fcd_find(w[0].data, w[0].size, w[1].data, w[1].size, "mijordaa.hdr", &ph, &mjh) ||
            !js_fcd_find(w[2].data, w[2].size, w[3].data, w[3].size, "mijordaa.dat", &pd, &mjd)) { fprintf(stderr, "mijordaa not in the banks\n"); return 1; }
    }
    memset(&in, 0, sizeof in);
    in.hdrs = hdrs; in.hn = hn; in.data = data; in.dn = an;
    in.mj_hdr = ph; in.mjh = mjh; in.mj_dat = pd; in.mjd = mjd;
    if (!js_build_arena(&in, &oh, &ohn, &od, &odn, msg, sizeof msg)) { fprintf(stderr, "build: %s\n", msg); return 1; }
    printf("%s\n", msg);
    if (!js_build_arena(&in, &oh2, &ohn2, &od2, &odn2, msg, sizeof msg) ||
        ohn != ohn2 || odn != odn2 || memcmp(oh, oh2, ohn) || memcmp(od, od2, odn)) { printf("FAIL second build differs\n"); fails++; }
    else printf("second build: same bytes\n");
    s256_init(&c); s256_update(&c, oh, ohn); s256_final(&c, hex); printf("MIJORDA.HDR %u %s\n", (unsigned int)ohn, hex);
    s256_init(&c); s256_update(&c, od, odn); s256_final(&c, hex); printf("MIJORDA.DAT %u %s\n", (unsigned int)odn, hex);
    printf("hdr:"); for (k = 0; k < (int)ohn; k++) printf(" %02x", oh[k]); printf("\n");
    snprintf(path, sizeof path, "%s/MIJORDA.HDR", argv[3]); if (!write_all(path, oh, ohn)) fails++;
    snprintf(path, sizeof path, "%s/MIJORDA.DAT", argv[3]); if (!write_all(path, od, odn)) fails++;
    if (!js_arena_takes(oh, ohn, odn, off, len, attr, &nt) || nt != 3) { printf("FAIL our header does not read back\n"); return 1; }
    for (k = 0; k < nt; k++) {
        js_pcm p;
        size_t hl;
        if (!js_pt_decode(od + off[k], len[k], &p, &hl)) { printf("FAIL take %d does not decode\n", k); fails++; continue; }
        printf("take %d: attr %d, %u bytes, %u samples (%.3f s)\n", k, attr[k], (unsigned int)len[k], (unsigned int)p.n, (double)p.n / JS_RATE);
        snprintf(path, sizeof path, "%s/take%d.wav", argv[3], k);
        if (!write_wav(path, p.pcm, p.n)) fails++;
        free(p.pcm);
    }
    printf(fails ? "FAILED (%d)\n" : "all good\n", fails);
    return fails ? 1 : 0;
}

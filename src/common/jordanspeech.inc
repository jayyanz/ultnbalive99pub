/*
 * jordanspeech.inc - Michael Jordan's arena announcer entry (SPEECH\GAMESPCH\update\MIJORDA.HDR/.DAT),
 * built from the user's own files, for the installer and its tests (Jordan doc section 7.1).
 *
 * Three takes, in EA's order:
 *   attr 2  the excited lineup call: the NBA Live 2001 demo's own "Michael ... Jordan" (mijordaa,
 *           16 kHz) resampled to 22,050 Hz, with a hall echo added to match 99's excited calls;
 *           without that demo, the surname alone: "Jordan" cut from Reggie Jordan's own excited arena
 *           take, after "Reggie" (chosen by ear on 29 Nov 2026 over the play-by-play "Jordan"
 *           with our echo)
 *   attr 1  "Michael" from Michael Stewart's attr 1 take + "Jordan" from Reggie Jordan's attr 1
 *   attr 0  the same from their attr 0 takes (both from 99's arena bank, the same announcer)
 * Each take encoded with MicroTalk 10:1 at 56 kbit/s (distortion heard at 32) and written with
 * the take header of the user's own Reggie Jordan take (sample count changed), on 256-byte
 * boundaries, with an arena header (85 00 01 03, length / 256, then offset / 256 and attr per take).
 * These calls were approved by ear on 10 Nov 2026 and heard in game on 29 Nov.
 *
 * Our data (not EA's): the splice points, gains and crossfade (measured 29 Nov 2026 against the
 * approved entry: a 15 ms linear crossfade from the cut, Stewart at gain 1, Reggie's take shifted
 * and level-matched; fits the approved takes at 22.8 and 23.5 dB SNR, the codec's own error), and
 * the echo (band-passed 200 to 4,500 Hz decaying noise from a fixed seed, 20 ms pre-delay, RT60
 * 2.2 s, wet energy equal to the dry, 1.054 s of tail; the research echo used random noise, so the
 * rebuilt intro sounds the same kind but is not the same samples and was checked by ear again).
 * Inputs are checked by size and SHA-256 before use. Uses malloc/free and math.h.
 * Needs stdio.h, viv.inc, sha256.inc, filefix.inc (ff_le32), third_party/utkencode/utk.h and utkenc.inc.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define JS_FMT _snprintf
#else
#define JS_FMT snprintf
#endif

#define JS_RATE 22050
#define JS_BITRATE 56000
#define JS_INTRO_EXTRA 23240        /* samples of echo tail after the dry intro (the approved length) */
#define JS_INTRO_RT60 2.2
#define JS_INTRO_WET_DB 0.2         /* wet energy over dry, measured on the approved intro */
#define JS_INTRO_VOICED_RMS 0.157   /* level of the voiced parts, as the approved take was encoded */
#define JS_XFADE 331                /* 15 ms */
#define JS_PI 3.14159265358979323846

/* the user's files these are checked against */
static const struct { const char *entry; size_t size; const char *sha; } k_js_inputs[4] = {
    { "rejorda.hdr", 20, "d734b7b6a9e9fd6dc0df6ef3e9ec35e3a00f99bd38af104de742b66c7b44231a" },
    { "rejorda.dat", 42752, "2acb0de0be928abf2676e62d2e28c707890ded4c140187c07cedc11359e2e756" },
    { "mistewa.hdr", 20, "3b25e873a0976b86d3fbdec493f8516da494ec80327d7aa48c601e3988839124" },
    { "mistewa.dat", 37632, "a344fb72410134f2c59edf0cf15499257900329f31b638d6ac012bf3c7a73a1d" },
};
#define JS_DEMO2001_SIZE 55632405u
#define JS_DEMO2001_SHA "906c4937773a2a73e0c41932bdba98c22f17427ae82dada52c900cfe9853827f"
#define JS_MJ01_HDR_SHA "ed9031dcaa2fe9427d96f5f1f9f15a88799e71cf8af28bec5c6f0c6e6798286e"
#define JS_MJ01_DAT_SHA "b31a81b4495d2855d7a169b813a01eb69dda01fe239bf66dbfced0c6dedb28f1"

/* the splices: attr, cut (samples), Reggie's take shifted by roff, Reggie's gain */
static const struct { int attr, cut, roff; double gain; } k_js_splice[2] = {
    { 1, 12676, 1212, 0.9249 },
    { 0, 10690, 5622, 1.3200 },
};

typedef struct { short *pcm; size_t n; } js_pcm;

/* the takes of an arena entry: offsets (bytes into dat) and attrs, n of them. 1 if good */
static int js_arena_takes(const unsigned char *h, size_t hn, size_t dn, size_t *off, size_t *len, int *attr, int *n)
{
    int i, k;
    if (hn < 8 || h[0] != 0x85 || h[2] != 1) return 0;
    k = h[3];
    if (k < 1 || k > 6 || hn < 8 + 3u * k) return 0;
    for (i = 0; i < k; i++) { off[i] = ((size_t)h[8 + 3 * i] << 8 | h[9 + 3 * i]) * 256; attr[i] = h[10 + 3 * i]; }
    for (i = 0; i < k; i++) {
        size_t e = i + 1 < k ? off[i + 1] : dn;
        if (off[i] >= dn || e > dn || e <= off[i]) return 0;
        len[i] = e - off[i];
    }
    *n = k;
    return 1;
}

/* reads an EA tag list (cmd bytes, then FD key/value pairs to FF). Sets *samples, *codec, *rate */
static int js_tags(const unsigned char *p, size_t n, unsigned int *samples, unsigned int *codec, unsigned int *rate, unsigned int *rev)
{
    size_t i = 0;
    while (i < n) {
        unsigned int cmd = p[i++], sz;
        if (cmd == 0xFD) {
            while (i + 2 <= n) {
                unsigned int key = p[i++], v = 0, k;
                sz = p[i++];
                if (sz > 4 || i + sz > n) return 0;
                for (k = 0; k < sz; k++) v = v << 8 | p[i + k];
                i += sz;
                if (key == 0xFF) return 1;
                if (key == 0x85) *samples = v;
                else if (key == 0x83 || key == 0xA0) *codec = v;
                else if (key == 0x84) *rate = v;
                else if (key == 0x80) *rev = v;
            }
            return 0;
        }
        if (i >= n) return 0;
        sz = p[i++];
        if (sz > 4 || i + sz > n) return 0;
        i += sz;
    }
    return 0;
}

static int js_round16(float f) { int x = (int)(f >= 0 ? f + 0.5f : f - 0.5f); return x < -32768 ? -32768 : x > 32767 ? 32767 : x; }

/* a 99 take ("PT" chunk, MicroTalk 10:1 = codec 9, 22,050 Hz) to PCM. *hdr_len gets the header size */
static int js_pt_decode(const unsigned char *t, size_t n, js_pcm *out, size_t *hdr_len)
{
    unsigned int size, samples = 0, codec = 0, rate = JS_RATE, rev = 0;
    UTKContext *utk;
    size_t pos = 0;
    if (n < 8 || t[0] != 'P' || t[1] != 'T') return 0;
    size = (unsigned int)t[4] | (unsigned int)t[5] << 8 | (unsigned int)t[6] << 16 | (unsigned int)t[7] << 24;
    if (size < 8 || size > n || !js_tags(t + 8, size - 8, &samples, &codec, &rate, &rev) || codec != 9 || !samples || samples > (1u << 22)) return 0;
    out->pcm = (short *)malloc(sizeof(short) * samples); out->n = samples;
    utk = (UTKContext *)malloc(sizeof *utk);
    if (!out->pcm || !utk) { free(out->pcm); free(utk); return 0; }
    utk_init(utk); utk_set_ptr(utk, t + size, t + n);
    while (pos < samples) {
        size_t k, c = samples - pos < 432 ? samples - pos : 432;
        utk_decode_frame(utk);
        for (k = 0; k < c; k++) out->pcm[pos + k] = (short)js_round16(utk->decompressed_frame[k]);
        pos += c;
    }
    free(utk);
    *hdr_len = size;
    return 1;
}

/* the 2001 demo's take (SCHl / SCCl / SCDl... / SCEl, MicroTalk = codec 4) to PCM; *rate set */
static int js_scxl_decode(const unsigned char *s, size_t n, js_pcm *out, unsigned int *rate)
{
    unsigned int samples = 0, codec = 0, rev = 0, done = 0;
    size_t p = 0;
    UTKContext *utk = (UTKContext *)malloc(sizeof *utk);
    int header = 0;
    *rate = 22050; out->pcm = NULL; out->n = 0;
    if (!utk) return 0;
    utk_init(utk);
    while (p + 8 <= n) {
        unsigned int sz = (unsigned int)s[p + 4] | (unsigned int)s[p + 5] << 8 | (unsigned int)s[p + 6] << 16 | (unsigned int)s[p + 7] << 24;
        if (sz < 8 || sz > n - p) break;
        if (!memcmp(s + p, "SCHl", 4)) {
            if (sz < 12 || s[p + 8] != 'P' || s[p + 9] != 'T' || !js_tags(s + p + 12, sz - 12, &samples, &codec, rate, &rev)) break;
            if (codec != 4 || rev >= 3 || !samples || samples > (1u << 22)) break;
            out->pcm = (short *)malloc(sizeof(short) * samples); out->n = samples;
            if (!out->pcm) break;
            header = 1;
        } else if (!memcmp(s + p, "SCDl", 4) && header) {
            unsigned int c = sz >= 12 ? (unsigned int)s[p + 8] | (unsigned int)s[p + 9] << 8 | (unsigned int)s[p + 10] << 16 | (unsigned int)s[p + 11] << 24 : 0;
            if (sz < 17) break;
            if (c > samples - done) c = samples - done;
            utk_set_ptr(utk, s + p + 17, s + p + sz);
            while (c) {
                unsigned int k, m = c < 432 ? c : 432;
                utk_decode_frame(utk);
                for (k = 0; k < m; k++) out->pcm[done + k] = (short)js_round16(utk->decompressed_frame[k]);
                done += m; c -= m;
            }
        } else if (!memcmp(s + p, "SCEl", 4)) {
            break;
        }
        p += sz;
    }
    free(utk);
    if (!header || done != samples) { free(out->pcm); out->pcm = NULL; return 0; }
    return 1;
}

/* ------------------------------------------------------------------ signal work (doubles, -1..1) */
static double js_bessel_i0(double x)
{
    double s = 1, t = 1;
    int k;
    for (k = 1; k < 50; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
    return s;
}

/* resamples in_rate to 22,050 Hz with a Kaiser-windowed sinc (24 input samples each side) */
static double *js_resample(const short *x, size_t n, unsigned int in_rate, size_t *out_n)
{
    const double ratio = (double)JS_RATE / in_rate, fc = 0.5 * (ratio < 1 ? ratio : 1) * 0.95, beta = 8.6;
    const int half = 24;
    size_t m = (size_t)ceil(n * ratio), i;
    double *y = (double *)malloc(sizeof *y * (m ? m : 1)), i0b = js_bessel_i0(beta);
    if (!y) return NULL;
    for (i = 0; i < m; i++) {
        double t = i / ratio, s = 0;
        long k, k0 = (long)floor(t) - half + 1, k1 = (long)floor(t) + half;
        for (k = k0; k <= k1; k++) {
            double d = t - k, w, sinc, r;
            if (k < 0 || k >= (long)n) continue;
            r = d / half;
            if (r <= -1 || r >= 1) continue;
            w = js_bessel_i0(beta * sqrt(1 - r * r)) / i0b;
            sinc = d == 0 ? 2 * fc : sin(2 * JS_PI * fc * d) / (JS_PI * d);
            s += x[k] / 32768.0 * sinc * w;
        }
        y[i] = s;
    }
    *out_n = m;
    return y;
}

/* in-place radix-2 complex FFT (n a power of two); inverse if inv */
static void js_fft(double *re, double *im, size_t n, int inv)
{
    size_t i, j, len;
    for (i = 1, j = 0; i < n; i++) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (len = 2; len <= n; len <<= 1) {
        double ang = 2 * JS_PI / len * (inv ? 1 : -1), wr = cos(ang), wi = sin(ang);
        for (i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (j = 0; j < len / 2; j++) {
                double ur = re[i + j], ui = im[i + j], vr = re[i + j + len / 2] * cr - im[i + j + len / 2] * ci;
                double vi = re[i + j + len / 2] * ci + im[i + j + len / 2] * cr, t;
                re[i + j] = ur + vr; im[i + j] = ui + vi; re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi;
                t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
    if (inv) for (i = 0; i < n; i++) { re[i] /= n; im[i] /= n; }
}

/* RBJ biquad (Butterworth Q), high pass if hp */
static void js_biquad(double *x, size_t n, double f0, int hp)
{
    double w = 2 * JS_PI * f0 / JS_RATE, al = sin(w) / (2 * 0.70710678118654752), c = cos(w), b0, b1, b2, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    size_t i;
    if (hp) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = (1 + c) / 2; } else { b0 = (1 - c) / 2; b1 = 1 - c; b2 = (1 - c) / 2; }
    for (i = 0; i < n; i++) {
        double y = (b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = x1; x1 = x[i]; y2 = y1; y1 = y; x[i] = y;
    }
}

/* RMS of the voiced parts: 20 ms frames within 30 dB of the loudest */
static double js_voiced_rms(const double *x, size_t n)
{
    size_t f, nf = n / 441, i, cnt = 0;
    double mx = 0, s = 0;
    for (f = 0; f < nf; f++) {
        double e = 0;
        for (i = 0; i < 441; i++) e += x[f * 441 + i] * x[f * 441 + i];
        if (e > mx) mx = e;
    }
    for (f = 0; f < nf; f++) {
        double e = 0;
        for (i = 0; i < 441; i++) e += x[f * 441 + i] * x[f * 441 + i];
        if (e > mx * 1e-3) { s += e; cnt += 441; }
    }
    return cnt ? sqrt(s / cnt) : 0;
}

/* the excited intro: dry 22,050 Hz take plus our hall echo. New buffer of *n samples */
static double *js_intro(const double *dry, size_t dn, size_t *n)
{
    const size_t ir_n = 66150, pre = 441, total = dn + JS_INTRO_EXTRA;
    size_t fft = 1, i;
    double *re, *im, *hre, *him, *y, ed = 0, ew = 0, g, sc;
    unsigned int s = 0x4A4D3233u;                       /* fixed seed */
    while (fft < dn + pre + ir_n) fft <<= 1;
    re = (double *)calloc(fft, sizeof *re); im = (double *)calloc(fft, sizeof *im);
    hre = (double *)calloc(fft, sizeof *hre); him = (double *)calloc(fft, sizeof *him);
    y = (double *)calloc(total, sizeof *y);
    if (!re || !im || !hre || !him || !y) { free(re); free(im); free(hre); free(him); free(y); return NULL; }
    /* impulse response: xorshift noise, 200 Hz high pass, 4.5 kHz low pass, RT60 decay, pre-delay */
    for (i = 0; i < ir_n; i++) {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        hre[pre + i] = s / 4294967296.0 * 2 - 1;
    }
    js_biquad(hre + pre, ir_n, 200, 1); js_biquad(hre + pre, ir_n, 4500, 0);
    for (i = 0; i < ir_n; i++) hre[pre + i] *= exp(-6.907755278982137 * i / JS_RATE / JS_INTRO_RT60);
    for (i = 0; i < pre + ir_n; i++) ew += hre[i] * hre[i];
    for (i = 0; i < pre + ir_n; i++) hre[i] /= sqrt(ew);
    for (i = 0; i < dn; i++) re[i] = dry[i];
    js_fft(re, im, fft, 0); js_fft(hre, him, fft, 0);
    for (i = 0; i < fft; i++) { double a = re[i] * hre[i] - im[i] * him[i], b = re[i] * him[i] + im[i] * hre[i]; re[i] = a; im[i] = b; }
    js_fft(re, im, fft, 1);
    /* wet energy = dry energy (+0.2 dB), then the voiced level */
    for (ew = 0, i = 0; i < total; i++) ew += re[i] * re[i];
    for (i = 0; i < dn; i++) ed += dry[i] * dry[i];
    g = sqrt(ed * pow(10, JS_INTRO_WET_DB / 10) / (ew > 0 ? ew : 1));
    for (i = 0; i < total; i++) y[i] = (i < dn ? dry[i] : 0) + g * re[i];
    sc = JS_INTRO_VOICED_RMS / js_voiced_rms(y, total);
    for (i = 0; i < total; i++) y[i] *= sc;
    free(re); free(im); free(hre); free(him);
    *n = total;
    return y;
}

static short *js_to16(const double *x, size_t n)
{
    short *o = (short *)malloc(sizeof(short) * (n ? n : 1));
    size_t i;
    if (!o) return NULL;
    for (i = 0; i < n; i++) o[i] = (short)js_round16((float)(x[i] * 32768.0));
    return o;
}

/* one take: the user's take header (sample count set), the encoded stream, padded to 256 */
static unsigned char *js_take(const unsigned char *hdr, size_t hl, const short *pcm, size_t n, size_t *out_n)
{
    unsigned char *enc = NULL, *t;
    size_t el = ue_encode((const int16_t *)pcm, n, JS_BITRATE, &enc), i, tl;
    if (!el) return NULL;
    tl = (hl + el + 255) / 256 * 256;
    t = (unsigned char *)calloc(tl, 1);
    if (!t) { free(enc); return NULL; }
    memcpy(t, hdr, hl); memcpy(t + hl, enc, el); free(enc);
    for (i = 8; i + 4 < hl; i++)
        if (t[i] == 0x85 && t[i + 1] == 3) { t[i + 2] = (unsigned char)(n >> 16); t[i + 3] = (unsigned char)(n >> 8); t[i + 4] = (unsigned char)n; break; }
    *out_n = tl;
    return t;
}

/* a file from the 2001 demo's speech banks: IDX of 24-byte records (name[16], offset, size) */
static int js_fcd_find(const unsigned char *idx, size_t in, const unsigned char *fcd, size_t fn, const char *name,
                       const unsigned char **p, size_t *n)
{
    size_t i;
    for (i = 0; i + 24 <= in; i += 24) {
        char nm[17];
        unsigned int o = (unsigned int)idx[i + 16] | (unsigned int)idx[i + 17] << 8 | (unsigned int)idx[i + 18] << 16 | (unsigned int)idx[i + 19] << 24;
        unsigned int z = (unsigned int)idx[i + 20] | (unsigned int)idx[i + 21] << 8 | (unsigned int)idx[i + 22] << 16 | (unsigned int)idx[i + 23] << 24;
        size_t k;
        memcpy(nm, idx + i, 16); nm[16] = 0;
        for (k = 0; nm[k] && name[k]; k++) if ((nm[k] | 32) != (name[k] | 32)) break;
        if (nm[k] || name[k]) continue;
        if (o > fn || z > fn - o) return 0;
        *p = fcd + o; *n = z;
        return 1;
    }
    return 0;
}

static int js_hash(const unsigned char *p, size_t n, size_t want, const char *sha)
{
    s256_ctx c;
    char hex[65];
    if (!p || n != want) return 0;
    s256_init(&c); s256_update(&c, p, n); s256_final(&c, hex);
    return !memcmp(hex, sha, 64);
}

/*
 * Builds the entry (js_inputs below). Out: new buffers (free them).
 */
typedef struct {
    const unsigned char *hdrs, *data;         /* SPEECH\GAMESPCH\PLYRHDRS.VIV, PLYRDATA.VIV */
    size_t hn, dn;
    const unsigned char *mj_hdr, *mj_dat;     /* the 2001 demo's mijordaa.hdr/.dat, or NULL without the demo */
    size_t mjh, mjd;
} js_inputs;

/* the excited intro without the 2001 demo: "Jordan" from Reggie Jordan's own excited arena take */
#define JS_FB_CUT_AT 51232      /* quietest point between "Reggie" and "Jordan" (5 ms window), 2.32 s in */
#define JS_FB_FADE 441          /* 20 ms fade in from the cut */

static int js_build_arena(const js_inputs *in, unsigned char **out_hdr, size_t *out_hn, unsigned char **out_dat, size_t *out_dn,
                          char *msg, size_t cap)
{
    const unsigned char *hdrs = in->hdrs, *data = in->data, *mj_hdr = in->mj_hdr, *mj_dat = in->mj_dat;
    size_t hn = in->hn, dn = in->dn, mjh = in->mjh, mjd = in->mjd;
    js_pcm rx = { NULL, 0 };
    const unsigned char *e[4];
    size_t en[4], off[2][6], len[2][6], hl = 0, tlen[3] = { 0, 0, 0 }, i, total;
    int attr[2][6], nt[2], k, ok = 0;
    js_pcm rj[2] = { { NULL, 0 }, { NULL, 0 } }, st[2] = { { NULL, 0 }, { NULL, 0 } }, mj = { NULL, 0 };
    unsigned char *takes[3] = { NULL, NULL, NULL }, *hdr = NULL, *dat = NULL, *head = NULL;
    double *dry = NULL, *intro = NULL;
    short *pcm = NULL;
    unsigned int rate;
    size_t drn, inn;
    *out_hdr = *out_dat = NULL;
    for (k = 0; k < 4; k++) {
        if (!viv_find(k & 1 ? data : hdrs, k & 1 ? dn : hn, k_js_inputs[k].entry, &e[k], &en[k]) ||
            !js_hash(e[k], en[k], k_js_inputs[k].size, k_js_inputs[k].sha)) {
            JS_FMT(msg, cap, "%s is not the disc version", k_js_inputs[k].entry); goto done;
        }
    }
    if (mj_hdr && (!js_hash(mj_hdr, mjh, 16, JS_MJ01_HDR_SHA) || !js_hash(mj_dat, mjd, 14592, JS_MJ01_DAT_SHA))) { JS_FMT(msg, cap, "the 2001 demo's mijordaa take is not the known one"); goto done; }
    if (!js_arena_takes(e[0], en[0], en[1], off[0], len[0], attr[0], &nt[0]) || !js_arena_takes(e[2], en[2], en[3], off[1], len[1], attr[1], &nt[1]) || nt[0] != 3 || nt[1] != 3) {
        JS_FMT(msg, cap, "arena entries not in the expected form"); goto done;
    }
    /* decode Reggie's and Stewart's attr 1 and 0 takes (index 1 and 2 in EA's order 2, 1, 0) */
    for (k = 0; k < 2; k++) {
        size_t h0, h1;
        if (attr[0][k + 1] != 1 - k || attr[1][k + 1] != 1 - k ||
            !js_pt_decode(e[1] + off[0][k + 1], len[0][k + 1], &rj[k], &h0) || !js_pt_decode(e[3] + off[1][k + 1], len[1][k + 1], &st[k], &h1)) {
            JS_FMT(msg, cap, "cannot decode the arena takes"); goto done;
        }
        hl = h0;
    }
    if (hl < 16 || hl > 64) { JS_FMT(msg, cap, "unexpected take header"); goto done; }
    head = (unsigned char *)malloc(hl);
    if (!head) goto done;
    memcpy(head, e[1] + off[0][1], hl);
    /* the intro */
    if (mj_hdr) {                                   /* the 2001 demo's "Michael ... Jordan", with our echo */
        if (!js_scxl_decode(mj_dat, mjd, &mj, &rate) || rate != 16000) { JS_FMT(msg, cap, "cannot decode the 2001 demo's take"); goto done; }
        dry = js_resample(mj.pcm, mj.n, rate, &drn);
        intro = dry ? js_intro(dry, drn, &inn) : NULL;
        pcm = intro ? js_to16(intro, inn) : NULL;
    } else {                                        /* "Jordan" from Reggie's excited take, as recorded */
        size_t h0;
        if (attr[0][0] != 2 || !js_pt_decode(e[1] + off[0][0], len[0][0], &rx, &h0) || rx.n <= JS_FB_CUT_AT + JS_FB_FADE) {
            JS_FMT(msg, cap, "cannot decode Reggie Jordan's arena intro"); goto done;
        }
        inn = rx.n - JS_FB_CUT_AT;
        pcm = (short *)malloc(sizeof(short) * inn);
        if (pcm)
            for (i = 0; i < inn; i++)
                pcm[i] = (short)(i < JS_FB_FADE ? js_round16((float)rx.pcm[JS_FB_CUT_AT + i] * i / JS_FB_FADE) : rx.pcm[JS_FB_CUT_AT + i]);
    }
    if (!pcm || !(takes[0] = js_take(head, hl, pcm, inn, &tlen[0]))) { JS_FMT(msg, cap, "cannot build the intro"); goto done; }
    free(pcm); pcm = NULL;
    /* the two splices */
    for (k = 0; k < 2; k++) {
        const int c = k_js_splice[k].cut, ro = k_js_splice[k].roff;
        size_t n = rj[k].n > (size_t)ro ? rj[k].n - ro : 0;
        if (n < (size_t)c + JS_XFADE) { JS_FMT(msg, cap, "splice out of range"); goto done; }
        pcm = (short *)malloc(sizeof(short) * n);
        if (!pcm) goto done;
        for (i = 0; i < n; i++) {
            double f = i < (size_t)c ? 0 : i >= (size_t)c + JS_XFADE ? 1 : (double)(i - c) / JS_XFADE;
            double sv = i < st[k].n ? st[k].pcm[i] : 0, rv = rj[k].pcm[i + ro] * k_js_splice[k].gain;
            pcm[i] = (short)js_round16((float)(sv * (1 - f) + rv * f));
        }
        if (!(takes[k + 1] = js_take(head, hl, pcm, n, &tlen[k + 1]))) { JS_FMT(msg, cap, "cannot encode a splice"); goto done; }
        free(pcm); pcm = NULL;
    }
    /* the entry */
    total = tlen[0] + tlen[1] + tlen[2];
    dat = (unsigned char *)malloc(total); hdr = (unsigned char *)malloc(20);
    if (!dat || !hdr) goto done;
    memcpy(dat, takes[0], tlen[0]); memcpy(dat + tlen[0], takes[1], tlen[1]); memcpy(dat + tlen[0] + tlen[1], takes[2], tlen[2]);
    hdr[0] = 0x85; hdr[1] = 0; hdr[2] = 1; hdr[3] = 3; ff_le32(hdr + 4, (unsigned int)(total / 256));
    {
        size_t o = 0;
        for (k = 0; k < 3; k++) {
            hdr[8 + 3 * k] = (unsigned char)((o / 256) >> 8); hdr[9 + 3 * k] = (unsigned char)(o / 256); hdr[10 + 3 * k] = (unsigned char)(2 - k);
            o += tlen[k];
        }
    }
    hdr[17] = hdr[18] = hdr[19] = 0x70;
    *out_hdr = hdr; *out_hn = 20; *out_dat = dat; *out_dn = total; hdr = dat = NULL;
    JS_FMT(msg, cap, "built: intro %.2f s (%s), two spliced calls (%u bytes)", (double)inn / JS_RATE,
           mj_hdr ? "2001 demo, with echo" : "surname, from Reggie's intro", (unsigned int)total);
    ok = 1;
done:
    for (k = 0; k < 2; k++) { free(rj[k].pcm); free(st[k].pcm); }
    for (k = 0; k < 3; k++) free(takes[k]);
    free(mj.pcm); free(rx.pcm); free(dry); free(intro); free(pcm); free(head); free(hdr); free(dat);
    return ok;
}

/* utk.h's FILE reader and its revision 3 decoder are not used here */
static void js_unused_utk(void) { (void)utk_set_fp; (void)utk_rev3_decode_frame; (void)js_unused_utk; }

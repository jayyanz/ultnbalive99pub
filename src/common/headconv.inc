/*
 * headconv.inc - a player's head from the NBA Live 2000 demo, converted to NBA Live 99's format, for
 * the installer and its tests (Jordan doc section 8; the method of the research script
 * build_mijorda_head.py, approved in game on 29 Nov 2026).
 *
 * Inputs, all the user's own files: 99's PLRDATA.VIV (every player's 2KEY.bin / 3KEY.bin), the body
 * models HIGH3R.BIN and MAIN3R.BIN (the head triangles), the demo's plrdata.viv (RefPack entries:
 * 4KEY.bin heads, 0KEY.fsh faces) and uhigh3r.bin (the demo head triangles). Outputs: 2KEY.bin
 * (19,716 bytes), 3KEY.bin (10,716) and 0KEY.fsh (19,256). Nothing of EA's is in this file; the
 * correspondence between the two games' heads is computed here from the user's files.
 *
 * Formats (doc 8.1):
 *   99 head   9 dwords (positions, normals, 3 x TL buffers, the 3 again, base index), n x 12 positions,
 *             n x 12 normals (stored pointing inwards), 3 x n x 32 TL vertices with u,v at +24;
 *             n = 164 (2KEY) or 89 (3KEY); triangles in the body model (HIGH3R base 317, MAIN3R 126).
 *   99 body   6 dwords, then 20 part records of 8 dwords (triangle count at +24, offset at +28), u32 x 3.
 *   2000 head RefPack; 9 dwords as 99's, 363 vertices for 4KEY; UVs from the TL buffer at dword 4.
 *   2000 body uhigh3r.bin: dword 6 = first 100-byte segment record (triangle offset +16, count +24,
 *             name at +36, "sg..."); head vertices from 335; "sg000..." is the inside of the mouth.
 *   Axes: 99 (x, y, z) = 2000 (x, -z, y). Texture: 99 = the 192x96 face at the top left of a 256 page;
 *   2000 = the 320x192 "face" image (16-bit 565) at (0, 192) of a 512 page.
 * Method (doc 8.2), per detail level:
 *   1. The players with a head in both games (22 in the demo) are fitted together to one similarity
 *      transform from 2000 to 99 space (12 rounds of closest points, the worst 10% left out).
 *   2. For every 99 vertex: the 2000 triangle and weights that best predict it over all those players
 *      (least squares), and their average 99-minus-2000 difference.
 *   3. The wanted head is sampled at those points, plus the difference, then held within 3 standard
 *      deviations of all of EA's 99 heads per coordinate (pins the midline and the neck join).
 *   4. Normals recomputed, inwards like EA's; texture coordinates = per-vertex median of all 99 heads.
 *   The face: every texel of 99's layout (3 x 3 samples) is traced through the new high head onto the
 *   2000 surface and takes the colour of the 2000 face there; texels not reached come from an affine
 *   fit of the two layouts; then 256 colours by our own median cut.
 *   0.7.2, skin tone: the demo's dark-skin faces are less red than 99's, so the traced face is moved to
 *   the colours of 99's own faces of the same skin value (hc_tone_fix, before the median cut): from
 *   PLAYERS.DBF COLOR and PLRDATA.VIV, the median R, G, B share per 8-level luminance band (face area) and
 *   the bottom-edge colour (join to the neck) are learnt; each texel is scaled by the ramp colour over its
 *   Gaussian-smoothed colour (sigma 4) with its own luminance kept, and the bottom 8 rows (feathered over
 *   6 more) go to the edge colour.
 * Results match the research script's within floating-point and quantiser differences (the cloud
 * test reports how close). Uses malloc/free and math.h. Needs viv.inc, refpack.inc, filefix.inc.
 */
#include <math.h>
#include <stdlib.h>

#ifdef _WIN32
#define HC_FMT _snprintf
#else
#define HC_FMT snprintf
#endif
#define HC_MAXV 400
#define HC_MAXPAIRS 64
#define HC_FACE_W 192
#define HC_FACE_H 96

typedef struct { double x, y, z; } hc_v3;
typedef struct { int a, b, c; } hc_tri;

static hc_v3 hc_sub(hc_v3 a, hc_v3 b) { hc_v3 r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
static hc_v3 hc_add(hc_v3 a, hc_v3 b) { hc_v3 r = { a.x + b.x, a.y + b.y, a.z + b.z }; return r; }
static hc_v3 hc_mul(hc_v3 a, double s) { hc_v3 r = { a.x * s, a.y * s, a.z * s }; return r; }
static double hc_dot(hc_v3 a, hc_v3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static hc_v3 hc_cross(hc_v3 a, hc_v3 b) { hc_v3 r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; return r; }
static float hc_f32(const unsigned char *p) { float f; memcpy(&f, p, 4); return f; }
static unsigned int hc_u32(const unsigned char *p) { return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 | (unsigned int)p[3] << 24; }

/* a head file read: positions, normals and UVs */
typedef struct { int n; hc_v3 pos[HC_MAXV], nrm[HC_MAXV]; double u[HC_MAXV], v[HC_MAXV]; } hc_mesh;

/* uv_dword: 2 for 99 heads, 4 for 2000 heads */
static int hc_read_head(const unsigned char *b, size_t len, int uv_dword, hc_mesh *m)
{
    unsigned int h[9], i;
    if (len < 36) return 0;
    for (i = 0; i < 9; i++) h[i] = hc_u32(b + 4 * i);
    if (h[1] < h[0] || (h[1] - h[0]) % 12) return 0;
    m->n = (int)((h[1] - h[0]) / 12);
    if (m->n <= 0 || m->n > HC_MAXV) return 0;
    if (h[0] + 12u * m->n > len || h[1] + 12u * m->n > len || h[uv_dword] + 32u * m->n > len) return 0;
    for (i = 0; i < (unsigned int)m->n; i++) {
        const unsigned char *p = b + h[0] + 12 * i, *q = b + h[1] + 12 * i, *t = b + h[uv_dword] + 32 * i + 24;
        m->pos[i].x = hc_f32(p); m->pos[i].y = hc_f32(p + 4); m->pos[i].z = hc_f32(p + 8);
        m->nrm[i].x = hc_f32(q); m->nrm[i].y = hc_f32(q + 4); m->nrm[i].z = hc_f32(q + 8);
        m->u[i] = hc_f32(t); m->v[i] = hc_f32(t + 4);
    }
    return 1;
}

/* head triangles of a 99 body model (all three corners in base..base+n-1), as head vertex indices */
static int hc_tris99(const unsigned char *b, size_t len, unsigned int base, unsigned int n, hc_tri *out, int cap)
{
    int k = 0, part;
    if (len < 24 + 20 * 32) return -1;
    for (part = 0; part < 20; part++) {
        unsigned int cnt = hc_u32(b + 24 + part * 32 + 24), off = hc_u32(b + 24 + part * 32 + 28), i;
        if (off > len || cnt > (len - off) / 12) return -1;
        for (i = 0; i < cnt; i++) {
            unsigned int a = hc_u32(b + off + 12 * i), c1 = hc_u32(b + off + 12 * i + 4), c2 = hc_u32(b + off + 12 * i + 8);
            if (a >= base && a < base + n && c1 >= base && c1 < base + n && c2 >= base && c2 < base + n) {
                if (k == cap) return -1;
                out[k].a = (int)(a - base); out[k].b = (int)(c1 - base); out[k].c = (int)(c2 - base); k++;
            }
        }
    }
    return k;
}

/* head triangles of the 2000 body model; skin[k] = 0 for the inside of the mouth (segments sg000) */
static int hc_tris00(const unsigned char *b, size_t len, unsigned int base, unsigned int n, hc_tri *out, unsigned char *skin, int cap)
{
    unsigned int o;
    int k = 0;
    if (len < 52) return -1;
    o = hc_u32(b + 24);
    for (;;) {
        unsigned int off, cnt, i;
        const unsigned char *nm;
        if (o > len || len - o < 100) return -1;
        nm = b + o + 36;
        if (nm[0] != 's' || nm[1] != 'g') break;
        off = hc_u32(b + o + 16); cnt = hc_u32(b + o + 24);
        if (off > len || cnt > (len - off) / 12) return -1;
        for (i = 0; i < cnt; i++) {
            unsigned int a = hc_u32(b + off + 12 * i), c1 = hc_u32(b + off + 12 * i + 4), c2 = hc_u32(b + off + 12 * i + 8);
            if (a >= base && a < base + n && c1 >= base && c1 < base + n && c2 >= base && c2 < base + n) {
                if (k == cap) return -1;
                out[k].a = (int)(a - base); out[k].b = (int)(c1 - base); out[k].c = (int)(c2 - base);
                skin[k] = !(nm[2] == '0' && nm[3] == '0' && nm[4] == '0');
                k++;
            }
        }
        o += 100;
    }
    return k;
}

/* closest point of triangle (a, b, c) to p: distance, and weights w[3] (Ericson's regions) */
static double hc_closest(hc_v3 p, hc_v3 a, hc_v3 b, hc_v3 c, double *w)
{
    hc_v3 ab = hc_sub(b, a), ac = hc_sub(c, a), ap = hc_sub(p, a), bp = hc_sub(p, b), cp = hc_sub(p, c), q;
    double d1 = hc_dot(ab, ap), d2 = hc_dot(ac, ap), d3 = hc_dot(ab, bp), d4 = hc_dot(ac, bp), d5 = hc_dot(ab, cp), d6 = hc_dot(ac, cp);
    double vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4, den = va + vb + vc, t;
    if (fabs(den) < 1e-12) den = 1e-12;
    w[1] = vb / den; w[2] = vc / den; w[0] = 1 - w[1] - w[2];
    if (d1 <= 0 && d2 <= 0) { w[0] = 1; w[1] = 0; w[2] = 0; }
    else if (d3 >= 0 && d4 <= d3) { w[0] = 0; w[1] = 1; w[2] = 0; }
    else if (d6 >= 0 && d5 <= d6) { w[0] = 0; w[1] = 0; w[2] = 1; }
    else if (vc <= 0 && d1 >= 0 && d3 <= 0) { t = d1 / (d1 - d3); if (t != t) t = 0; w[0] = 1 - t; w[1] = t; w[2] = 0; }
    else if (vb <= 0 && d2 >= 0 && d6 <= 0) { t = d2 / (d2 - d6); if (t != t) t = 0; w[0] = 1 - t; w[1] = 0; w[2] = t; }
    else if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        t = (d4 - d3) / ((d4 - d3) + (d5 - d6)); if (t != t) t = 0; w[0] = 0; w[1] = 1 - t; w[2] = t;
    }
    q = hc_add(hc_add(hc_mul(a, w[0]), hc_mul(b, w[1])), hc_mul(c, w[2]));
    q = hc_sub(q, p);
    return sqrt(hc_dot(q, q));
}

/* the closest triangle (of those with use[k] set, or all) to p; returns its index, fills *dist and w */
static int hc_nearest(hc_v3 p, const hc_v3 *V, const hc_tri *T, int nt, const unsigned char *use, double *dist, double *w)
{
    int k, best = -1;
    double bd = 1e300, ww[3];
    for (k = 0; k < nt; k++) {
        double d;
        if (use && !use[k]) continue;
        d = hc_closest(p, V[T[k].a], V[T[k].b], V[T[k].c], ww);
        if (d < bd) { bd = d; best = k; w[0] = ww[0]; w[1] = ww[1]; w[2] = ww[2]; }
    }
    *dist = bd;
    return best;
}

/* ------------------------------------------------------------------ small linear algebra */
/* eigenvector of the largest eigenvalue of a symmetric 4x4 (Jacobi) */
static void hc_eig4_max(double A[4][4], double v[4])
{
    double V[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };
    int sweep, p, q, k, best = 0;
    for (sweep = 0; sweep < 60; sweep++) {
        double off = 0;
        for (p = 0; p < 4; p++) for (q = p + 1; q < 4; q++) off += A[p][q] * A[p][q];
        if (off < 1e-30) break;
        for (p = 0; p < 4; p++)
            for (q = p + 1; q < 4; q++) {
                double th, t, c, s;
                if (fabs(A[p][q]) < 1e-300) continue;
                th = (A[q][q] - A[p][p]) / (2 * A[p][q]);
                t = (th >= 0 ? 1.0 : -1.0) / (fabs(th) + sqrt(th * th + 1));
                c = 1 / sqrt(t * t + 1); s = t * c;
                for (k = 0; k < 4; k++) {
                    double akp = A[k][p], akq = A[k][q];
                    A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq;
                }
                for (k = 0; k < 4; k++) {
                    double apk = A[p][k], aqk = A[q][k];
                    A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk;
                }
                for (k = 0; k < 4; k++) {
                    double vkp = V[k][p], vkq = V[k][q];
                    V[k][p] = c * vkp - s * vkq; V[k][q] = s * vkp + c * vkq;
                }
            }
    }
    for (k = 1; k < 4; k++) if (A[k][k] > A[best][best]) best = k;
    for (k = 0; k < 4; k++) v[k] = V[k][best];
}

/* similarity Y ~ s R X + t (least squares, proper rotation; Horn's quaternion method) */
static void hc_similarity(const hc_v3 *X, const hc_v3 *Y, int n, double *s, double R[3][3], hc_v3 *t)
{
    hc_v3 mx = { 0, 0, 0 }, my = { 0, 0, 0 };
    double S[3][3] = { { 0 } }, xx = 0, N[4][4], q[4], num = 0;
    int i, a, b;
    for (i = 0; i < n; i++) { mx = hc_add(mx, X[i]); my = hc_add(my, Y[i]); }
    mx = hc_mul(mx, 1.0 / n); my = hc_mul(my, 1.0 / n);
    for (i = 0; i < n; i++) {
        hc_v3 x = hc_sub(X[i], mx), y = hc_sub(Y[i], my);
        double xv[3] = { x.x, x.y, x.z }, yv[3] = { y.x, y.y, y.z };
        for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) S[a][b] += xv[a] * yv[b];
        xx += hc_dot(x, x);
    }
    N[0][0] = S[0][0] + S[1][1] + S[2][2]; N[0][1] = S[1][2] - S[2][1]; N[0][2] = S[2][0] - S[0][2]; N[0][3] = S[0][1] - S[1][0];
    N[1][1] = S[0][0] - S[1][1] - S[2][2]; N[1][2] = S[0][1] + S[1][0]; N[1][3] = S[2][0] + S[0][2];
    N[2][2] = -S[0][0] + S[1][1] - S[2][2]; N[2][3] = S[1][2] + S[2][1];
    N[3][3] = -S[0][0] - S[1][1] + S[2][2];
    for (a = 0; a < 4; a++) for (b = 0; b < a; b++) N[a][b] = N[b][a];
    hc_eig4_max(N, q);
    {
        double w = q[0], x = q[1], y = q[2], z = q[3];
        R[0][0] = w * w + x * x - y * y - z * z; R[0][1] = 2 * (x * y - w * z); R[0][2] = 2 * (x * z + w * y);
        R[1][0] = 2 * (x * y + w * z); R[1][1] = w * w - x * x + y * y - z * z; R[1][2] = 2 * (y * z - w * x);
        R[2][0] = 2 * (x * z - w * y); R[2][1] = 2 * (y * z + w * x); R[2][2] = w * w - x * x - y * y + z * z;
    }
    for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) num += R[a][b] * S[b][a];     /* sum y . R x */
    *s = num / xx;
    {
        hc_v3 rm = { R[0][0] * mx.x + R[0][1] * mx.y + R[0][2] * mx.z, R[1][0] * mx.x + R[1][1] * mx.y + R[1][2] * mx.z,
                     R[2][0] * mx.x + R[2][1] * mx.y + R[2][2] * mx.z };
        *t = hc_sub(my, hc_mul(rm, *s));
    }
}

static hc_v3 hc_apply(double s, double R[3][3], hc_v3 t, hc_v3 p)
{
    hc_v3 r = { s * (R[0][0] * p.x + R[0][1] * p.y + R[0][2] * p.z) + t.x, s * (R[1][0] * p.x + R[1][1] * p.y + R[1][2] * p.z) + t.y,
                s * (R[2][0] * p.x + R[2][1] * p.y + R[2][2] * p.z) + t.z };
    return r;
}

static int hc_cmp_double(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }

/* numpy's percentile (linear) of a copy of v[0..n) */
static double hc_percentile(const double *v, int n, double pct)
{
    double *c = (double *)malloc(sizeof *c * (size_t)n), pos, r;
    int lo;
    if (!c) return 0;
    memcpy(c, v, sizeof *c * (size_t)n);
    qsort(c, (size_t)n, sizeof *c, hc_cmp_double);
    pos = pct / 100.0 * (n - 1); lo = (int)floor(pos);
    r = lo + 1 < n ? c[lo] + (c[lo + 1] - c[lo]) * (pos - lo) : c[lo];
    free(c);
    return r;
}

static double hc_median(double *v, int n)
{
    qsort(v, (size_t)n, sizeof *v, hc_cmp_double);
    return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

/* outward vertex normals (unit), as the research script: face normals turned away from the centre */
static void hc_vertex_normals(const hc_v3 *V, int nv, const hc_tri *T, int nt, hc_v3 *N)
{
    hc_v3 m = { 0, 0, 0 };
    int i;
    for (i = 0; i < nv; i++) m = hc_add(m, V[i]);
    m = hc_mul(m, 1.0 / nv);
    for (i = 0; i < nv; i++) N[i].x = N[i].y = N[i].z = 0;
    for (i = 0; i < nt; i++) {
        hc_v3 a = V[T[i].a], b = V[T[i].b], c = V[T[i].c], n = hc_cross(hc_sub(b, a), hc_sub(c, a));
        hc_v3 cen = hc_mul(hc_add(hc_add(a, b), c), 1.0 / 3);
        double sg = hc_dot(n, hc_sub(cen, m));
        n = hc_mul(n, sg > 0 ? 1.0 : sg < 0 ? -1.0 : 0.0);
        N[T[i].a] = hc_add(N[T[i].a], n); N[T[i].b] = hc_add(N[T[i].b], n); N[T[i].c] = hc_add(N[T[i].c], n);
    }
    for (i = 0; i < nv; i++) {
        double l = sqrt(hc_dot(N[i], N[i]));
        N[i] = hc_mul(N[i], 1.0 / (l > 1e-9 ? l : 1e-9));
    }
}

static hc_v3 hc_face_normal(hc_v3 a, hc_v3 b, hc_v3 c, hc_v3 centre)
{
    hc_v3 n = hc_cross(hc_sub(b, a), hc_sub(c, a)), cen = hc_mul(hc_add(hc_add(a, b), c), 1.0 / 3);
    double sg = hc_dot(n, hc_sub(cen, centre)), l;
    n = hc_mul(n, sg > 0 ? 1.0 : sg < 0 ? -1.0 : 0.0);
    l = sqrt(hc_dot(n, n));
    return hc_mul(n, 1.0 / (l > 1e-9 ? l : 1e-9));
}

/* ------------------------------------------------------------------ the conversion */
typedef struct {
    const unsigned char *p99; size_t p99_len;           /* 99 ART\INGAME\PLAYERS\PLRDATA.VIV */
    const unsigned char *high3r; size_t high3r_len;     /* 99 ART\INGAME\ANIMS\HIGH3R.BIN */
    const unsigned char *main3r; size_t main3r_len;     /* 99 ART\INGAME\ANIMS\MAIN3R.BIN */
    const unsigned char *p00; size_t p00_len;           /* demo demo\Art\INGAME\PLAYERS\plrdata.viv */
    const unsigned char *uhigh3r; size_t uhigh3r_len;   /* demo demo\Art\INGAME\ANIMS\uhigh3r.bin */
    const char *key;                                    /* demo key, e.g. "MIJORDA" */
    const unsigned char *dbf; size_t dbf_len;           /* 0.7.2: 99 PLAYERS.DBF (COLOR, PLAYERPKG); NULL: no tone fix */
    int color;                                          /* 0.7.2: the player's COLOR (Jordan 5) */
} hc_inputs;

#define HC_HEAD2_SIZE 19716u
#define HC_HEAD3_SIZE 10716u

typedef struct {
    char k00[16], k99[16];      /* demo key, 99 key */
    hc_v3 raw[HC_MAXV];         /* demo head in 99 axes */
} hc_pair;

typedef struct {
    hc_tri T00[1024]; unsigned char skin[1024]; int nt00;
    hc_pair *pairs; int np;
    hc_v3 jraw[HC_MAXV]; double ju[HC_MAXV], jv[HC_MAXV]; int jn;
    char msg[200];
} hc_state;

static int hc_ci_eq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if ((*a >= 'a' && *a <= 'z' ? *a - 32 : *a) != (*b >= 'a' && *b <= 'z' ? *b - 32 : *b)) return 0;
    return !*a && !*b;
}

/* a VIV entry, unpacked if RefPack (*own set when the buffer must be freed) */
static const unsigned char *hc_entry(const unsigned char *viv, size_t len, const char *name, size_t *n, unsigned char **own)
{
    const unsigned char *p;
    *own = NULL;
    if (!viv_find(viv, len, name, &p, n)) return NULL;
    if (rp_is(p, *n)) { if (!rp_unpack(p, *n, own, n)) return NULL; return *own; }
    return p;
}

static int hc_load_demo_head(const hc_inputs *in, const char *key, hc_mesh *m, hc_v3 *raw)
{
    char name[32];
    unsigned char *own;
    size_t n;
    const unsigned char *b;
    int i, ok;
    if (strlen(key) > 20) return 0;
    strcpy(name, "4"); strcat(name, key); strcat(name, ".bin");
    b = hc_entry(in->p00, in->p00_len, name, &n, &own);
    ok = b && hc_read_head(b, n, 4, m);
    free(own);
    if (!ok) return 0;
    for (i = 0; i < m->n; i++) { raw[i].x = m->pos[i].x; raw[i].y = -m->pos[i].z; raw[i].z = m->pos[i].y; }
    return 1;
}

static int hc_cmp_pair(const void *a, const void *b) { return strcmp(((const hc_pair *)a)->k00, ((const hc_pair *)b)->k00); }

/* finds the players with a head in both games (in demo key order) and loads their demo heads */
static int hc_find_pairs(const hc_inputs *in, hc_state *st)
{
    int cnt = viv_count(in->p00, in->p00_len), i;
    size_t o = 16;
    hc_mesh *m = (hc_mesh *)malloc(sizeof *m);
    st->pairs = (hc_pair *)malloc(sizeof *st->pairs * HC_MAXPAIRS); st->np = 0;
    if (!m || !st->pairs || cnt < 0) { free(m); return 0; }
    for (i = 0; i < cnt; i++) {
        const char *nm;
        size_t l, z;
        char k[16], cand[2][16], want[32];
        int c;
        if (o + 9 > in->p00_len) break;
        o += 8; nm = (const char *)in->p00 + o;
        for (z = o; z < in->p00_len && in->p00[z]; z++) {}
        if (z >= in->p00_len) break;
        l = z - o; o = z + 1;
        if (l < 6 || l > 19 || nm[0] != '4' || strcmp(nm + l - 4, ".bin")) continue;
        memcpy(k, nm + 1, l - 5); k[l - 5] = 0;
        if (hc_ci_eq(k, in->key)) continue;
        strcpy(cand[0], k); strcpy(cand[1], k);
        { size_t e = strlen(cand[1]); while (e && cand[1][e - 1] == '_') cand[1][--e] = 0; }
        for (c = 0; c < 2; c++) {
            const unsigned char *p;
            size_t pn;
            strcpy(want, "2"); strcat(want, cand[c]); strcat(want, ".bin");
            if (viv_find(in->p99, in->p99_len, want, &p, &pn)) break;
        }
        if (c == 2 || st->np == HC_MAXPAIRS) continue;
        strcpy(st->pairs[st->np].k00, k); strcpy(st->pairs[st->np].k99, cand[c]);
        if (!hc_load_demo_head(in, k, m, st->pairs[st->np].raw) || m->n != 363) continue;
        st->np++;
    }
    free(m);
    qsort(st->pairs, (size_t)st->np, sizeof *st->pairs, hc_cmp_pair);
    return st->np >= 8;
}

/* one detail level: writes the 99 head file into out (size bytes); bake data returned for the face */
typedef struct {
    hc_tri T99[400]; int nt99, nv;
    hc_v3 V0[HC_MAXV], Xj[HC_MAXV];
    double u[HC_MAXV], v[HC_MAXV];          /* median texture coordinates */
    int tri[HC_MAXV]; double W[HC_MAXV][3];  /* correspondence into T00 */
} hc_lod;

static int hc_do_lod(const hc_inputs *in, hc_state *st, int hi, unsigned char *out, size_t size, hc_lod *L, char *msg, size_t cap)
{
    const char pre = hi ? '2' : '3';
    const unsigned int base = hi ? 317 : 126;
    const int nv = hi ? 164 : 89, np = st->np, nt = st->nt00;
    hc_v3 (*V99)[HC_MAXV] = (hc_v3 (*)[HC_MAXV])malloc(sizeof *V99 * (size_t)np);
    hc_v3 *X = (hc_v3 *)malloc(sizeof *X * (size_t)np * nv), *Y = (hc_v3 *)malloc(sizeof *Y * (size_t)np * nv), *al = (hc_v3 *)malloc(sizeof *al * 363);
    double *dmin = (double *)malloc(sizeof *dmin * (size_t)nv), s = 1, R[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } };
    hc_v3 t = { -2.6, 0, -1.0 }, off[HC_MAXV], V1[HC_MAXV], Vn[HC_MAXV], N[HC_MAXV];
    hc_mesh *m = (hc_mesh *)malloc(sizeof *m);
    unsigned char *hits = (unsigned char *)malloc((size_t)nv * nt);
    double *stat = NULL, *uvs = NULL;
    int i, p, it, k, ok = 0, nheads = 0, cnt99 = viv_count(in->p99, in->p99_len);
    char name[32];
    const unsigned char *b;
    size_t bn;
    if (!V99 || !X || !Y || !al || !dmin || !m || !hits) { HC_FMT(msg, cap, "out of memory"); goto done; }
    L->nv = nv;
    L->nt99 = hc_tris99(hi ? in->high3r : in->main3r, hi ? in->high3r_len : in->main3r_len, base, (unsigned int)nv, L->T99, 400);
    if (L->nt99 <= 0) { HC_FMT(msg, cap, "%s has no head triangles", hi ? "HIGH3R.BIN" : "MAIN3R.BIN"); goto done; }
    for (p = 0; p < np; p++) {
        name[0] = pre; name[1] = 0; strcat(name, st->pairs[p].k99); strcat(name, ".bin");
        if (!viv_find(in->p99, in->p99_len, name, &b, &bn) || !hc_read_head(b, bn, 2, m) || m->n != nv) { HC_FMT(msg, cap, "99 head %s unreadable", name); goto done; }
        memcpy(V99[p], m->pos, sizeof(hc_v3) * nv);
    }
    /* 1. one similarity transform between the games, from all pairs together */
    for (it = 0; it < 12; it++) {
        int nx = 0;
        for (p = 0; p < np; p++) {
            const hc_v3 *raw = st->pairs[p].raw;
            int jt[HC_MAXV];
            double w[HC_MAXV][3], thr;
            for (i = 0; i < 363; i++) al[i] = hc_apply(s, R, t, raw[i]);
            for (i = 0; i < nv; i++) jt[i] = hc_nearest(V99[p][i], al, st->T00, nt, NULL, &dmin[i], w[i]);
            thr = hc_percentile(dmin, nv, 90);
            for (i = 0; i < nv; i++) {
                const hc_tri *T = &st->T00[jt[i]];
                if (!(dmin[i] < thr)) continue;
                X[nx] = hc_add(hc_add(hc_mul(raw[T->a], w[i][0]), hc_mul(raw[T->b], w[i][1])), hc_mul(raw[T->c], w[i][2]));
                Y[nx] = V99[p][i]; nx++;
            }
        }
        hc_similarity(X, Y, nx, &s, R, &t);
    }
    /* 2. correspondence: candidate triangles = the 4 nearest for each pair, then the best least-squares fit */
    memset(hits, 0, (size_t)nv * nt);
    for (p = 0; p < np; p++) {
        for (k = 0; k < 363; k++) al[k] = hc_apply(s, R, t, st->pairs[p].raw[k]);
        for (i = 0; i < nv; i++) {
            double bd[4] = { 1e300, 1e300, 1e300, 1e300 }, w[3];
            int bk[4] = { -1, -1, -1, -1 }, q;
            for (k = 0; k < nt; k++) {
                double d = hc_closest(V99[p][i], al[st->T00[k].a], al[st->T00[k].b], al[st->T00[k].c], w);
                if (d < bd[3]) {
                    for (q = 3; q > 0 && d < bd[q - 1]; q--) { bd[q] = bd[q - 1]; bk[q] = bk[q - 1]; }
                    bd[q] = d; bk[q] = k;
                }
            }
            for (q = 0; q < 4; q++) if (bk[q] >= 0) hits[(size_t)i * nt + bk[q]] = 1;
        }
    }
    {
        /* the aligned demo heads of every pair, for the fits */
        hc_v3 (*A)[363] = (hc_v3 (*)[363])malloc(sizeof *A * (size_t)np);
        if (!A) { HC_FMT(msg, cap, "out of memory"); goto done; }
        for (p = 0; p < np; p++) for (k = 0; k < 363; k++) A[p][k] = hc_apply(s, R, t, st->pairs[p].raw[k]);
        for (i = 0; i < nv; i++) {
            double best_e = 1e300;
            int best = -1;
            double best_w[3] = { 0, 0, 0 };
            for (k = 0; k < nt; k++) {
                const hc_tri *T = &st->T00[k];
                double m00 = 0, m01 = 0, m11 = 0, r0 = 0, r1 = 0, det, w[3], e = 0;
                if (!hits[(size_t)i * nt + k]) continue;
                for (p = 0; p < np; p++) {
                    hc_v3 ca = hc_sub(A[p][T->a], A[p][T->c]), cb = hc_sub(A[p][T->b], A[p][T->c]), r = hc_sub(V99[p][i], A[p][T->c]);
                    m00 += hc_dot(ca, ca); m01 += hc_dot(ca, cb); m11 += hc_dot(cb, cb); r0 += hc_dot(ca, r); r1 += hc_dot(cb, r);
                }
                det = m00 * m11 - m01 * m01;
                if (fabs(det) > 1e-300) { w[0] = (r0 * m11 - r1 * m01) / det; w[1] = (r1 * m00 - r0 * m01) / det; }
                else { w[0] = w[1] = 1.0 / 3; }
                w[2] = 1 - w[0] - w[1];
                if (w[0] < 0 || w[1] < 0 || w[2] < 0) {
                    /* best point on one of the three edges */
                    static const int ed[3][2] = { { 0, 1 }, { 1, 2 }, { 0, 2 } };
                    double be = 1e300, bw[3] = { 0, 0, 0 };
                    int q;
                    for (q = 0; q < 3; q++) {
                        int ii = ed[q][0], jj = ed[q][1];
                        double num = 0, dd = 0, tt, ww[3] = { 0, 0, 0 }, ee = 0;
                        for (p = 0; p < np; p++) {
                            hc_v3 P[3] = { A[p][T->a], A[p][T->b], A[p][T->c] };
                            hc_v3 d = hc_sub(P[ii], P[jj]);
                            num += hc_dot(hc_sub(V99[p][i], P[jj]), d); dd += hc_dot(d, d);
                        }
                        tt = num / (dd + 1e-12); if (tt < 0) tt = 0; if (tt > 1) tt = 1;
                        ww[ii] = tt; ww[jj] = 1 - tt;
                        for (p = 0; p < np; p++) {
                            hc_v3 q3 = hc_add(hc_add(hc_mul(A[p][T->a], ww[0]), hc_mul(A[p][T->b], ww[1])), hc_mul(A[p][T->c], ww[2]));
                            hc_v3 dv = hc_sub(q3, V99[p][i]);
                            ee += hc_dot(dv, dv);
                        }
                        if (ee < be) { be = ee; bw[0] = ww[0]; bw[1] = ww[1]; bw[2] = ww[2]; }
                    }
                    w[0] = bw[0]; w[1] = bw[1]; w[2] = bw[2]; e = be;
                } else {
                    for (p = 0; p < np; p++) {
                        hc_v3 q3 = hc_add(hc_add(hc_mul(A[p][T->a], w[0]), hc_mul(A[p][T->b], w[1])), hc_mul(A[p][T->c], w[2]));
                        hc_v3 dv = hc_sub(q3, V99[p][i]);
                        e += hc_dot(dv, dv);
                    }
                }
                if (e < best_e) { best_e = e; best = k; best_w[0] = w[0]; best_w[1] = w[1]; best_w[2] = w[2]; }
            }
            if (best < 0) { free(A); HC_FMT(msg, cap, "no correspondence for vertex %d", i); goto done; }
            L->tri[i] = best; L->W[i][0] = best_w[0]; L->W[i][1] = best_w[1]; L->W[i][2] = best_w[2];
            off[i].x = off[i].y = off[i].z = 0;
            for (p = 0; p < np; p++) {
                const hc_tri *T = &st->T00[best];
                hc_v3 q3 = hc_add(hc_add(hc_mul(A[p][T->a], best_w[0]), hc_mul(A[p][T->b], best_w[1])), hc_mul(A[p][T->c], best_w[2]));
                off[i] = hc_add(off[i], hc_sub(V99[p][i], q3));
            }
            off[i] = hc_mul(off[i], 1.0 / np);
        }
        free(A);
    }
    /* 3. the wanted head at those points, held within 3 standard deviations of EA's heads */
    for (k = 0; k < st->jn; k++) L->Xj[k] = hc_apply(s, R, t, st->jraw[k]);
    for (i = 0; i < nv; i++) {
        const hc_tri *T = &st->T00[L->tri[i]];
        L->V0[i] = hc_add(hc_add(hc_mul(L->Xj[T->a], L->W[i][0]), hc_mul(L->Xj[T->b], L->W[i][1])), hc_mul(L->Xj[T->c], L->W[i][2]));
        V1[i] = hc_add(L->V0[i], off[i]);
    }
    stat = (double *)malloc(sizeof *stat * (size_t)(cnt99 > 0 ? cnt99 : 1) * nv * 3);
    uvs = (double *)malloc(sizeof *uvs * (size_t)(cnt99 > 0 ? cnt99 : 1) * nv * 2);
    if (!stat || !uvs) { HC_FMT(msg, cap, "out of memory"); goto done; }
    {
        size_t o = 16;
        for (k = 0; k < cnt99; k++) {
            unsigned int off99, sz;
            const char *nm;
            size_t z;
            if (o + 9 > in->p99_len) break;
            off99 = viv_be32(in->p99 + o); sz = viv_be32(in->p99 + o + 4); o += 8; nm = (const char *)in->p99 + o;
            for (z = o; z < in->p99_len && in->p99[z]; z++) {}
            o = z + 1;
            if (nm[0] != pre || off99 > in->p99_len || sz > in->p99_len - off99) continue;
            if (!hc_read_head(in->p99 + off99, sz, 2, m) || m->n != nv) continue;
            for (i = 0; i < nv; i++) {
                stat[((size_t)nheads * nv + i) * 3] = m->pos[i].x; stat[((size_t)nheads * nv + i) * 3 + 1] = m->pos[i].y;
                stat[((size_t)nheads * nv + i) * 3 + 2] = m->pos[i].z;
                uvs[((size_t)nheads * nv + i) * 2] = m->u[i]; uvs[((size_t)nheads * nv + i) * 2 + 1] = m->v[i];
            }
            nheads++;
        }
    }
    if (nheads < 50) { HC_FMT(msg, cap, "only %d heads in PLRDATA.VIV", nheads); goto done; }
    {
        double *col = (double *)malloc(sizeof *col * (size_t)nheads);
        if (!col) { HC_FMT(msg, cap, "out of memory"); goto done; }
        for (i = 0; i < nv; i++) {
            int c;
            double *vn = &Vn[i].x, *v1 = &V1[i].x;
            for (c = 0; c < 3; c++) {
                double mu = 0, var = 0, lo, hi2;
                for (k = 0; k < nheads; k++) mu += stat[((size_t)k * nv + i) * 3 + c];
                mu /= nheads;
                for (k = 0; k < nheads; k++) { double d = stat[((size_t)k * nv + i) * 3 + c] - mu; var += d * d; }
                var /= nheads;
                lo = mu - 3 * sqrt(var); hi2 = mu + 3 * sqrt(var);
                vn[c] = v1[c] < lo ? lo : v1[c] > hi2 ? hi2 : v1[c];
            }
            for (c = 0; c < 2; c++) {
                for (k = 0; k < nheads; k++) col[k] = uvs[((size_t)k * nv + i) * 2 + c];
                (c ? L->v : L->u)[i] = hc_median(col, nheads);
            }
        }
        free(col);
    }
    /* 4. normals, inwards like EA's (the sign checked on the first 8 pairs' own files) */
    {
        double sum = 0;
        int ne = np < 8 ? np : 8;
        for (p = 0; p < ne; p++) {
            double mean = 0;
            name[0] = pre; name[1] = 0; strcat(name, st->pairs[p].k99); strcat(name, ".bin");
            viv_find(in->p99, in->p99_len, name, &b, &bn);
            hc_read_head(b, bn, 2, m);
            hc_vertex_normals(m->pos, nv, L->T99, L->nt99, N);
            for (i = 0; i < nv; i++) mean += hc_dot(N[i], m->nrm[i]);
            sum += mean / nv;
        }
        hc_vertex_normals(Vn, nv, L->T99, L->nt99, N);
        if (sum < 0) for (i = 0; i < nv; i++) N[i] = hc_mul(N[i], -1);
    }
    /* the file: the first pair's own head file as the container (EA's layout, base 317 / 126) */
    name[0] = pre; name[1] = 0; strcat(name, st->pairs[0].k99); strcat(name, ".bin");
    if (!viv_find(in->p99, in->p99_len, name, &b, &bn) || bn != size) { HC_FMT(msg, cap, "container %s has the wrong size", name); goto done; }
    memcpy(out, b, size);
    {
        unsigned int h[9];
        for (k = 0; k < 9; k++) h[k] = hc_u32(out + 4 * k);
        if ((h[1] - h[0]) / 12 != (unsigned int)nv || h[8] != base) { HC_FMT(msg, cap, "container %s is not a head of this size", name); goto done; }
        for (i = 0; i < nv; i++) {
            float f[6] = { (float)Vn[i].x, (float)Vn[i].y, (float)Vn[i].z, (float)N[i].x, (float)N[i].y, (float)N[i].z };
            float uv[2] = { (float)L->u[i], (float)L->v[i] };
            int sec;
            memcpy(out + h[0] + 12 * i, f, 12); memcpy(out + h[1] + 12 * i, f + 3, 12);
            for (sec = 2; sec <= 4; sec++) memcpy(out + h[sec] + 32 * i + 24, uv, 8);
        }
    }
    ok = 1;
done:
    free(V99); free(X); free(Y); free(al); free(dmin); free(m); free(hits); free(stat); free(uvs);
    return ok;
}

/* ------------------------------------------------------------------ the face texture */
static void hc_bilinear(const double *img, int w, int h, double x, double y, double *out)
{
    int x0, y0, c;
    double fx, fy;
    if (x < 0) x = 0;
    if (x > w - 1.001) x = w - 1.001;
    if (y < 0) y = 0;
    if (y > h - 1.001) y = h - 1.001;
    x0 = (int)x; y0 = (int)y; fx = x - x0; fy = y - y0;
    for (c = 0; c < 3; c++)
        out[c] = img[(y0 * w + x0) * 3 + c] * (1 - fx) * (1 - fy) + img[(y0 * w + x0 + 1) * 3 + c] * fx * (1 - fy) +
                 img[((y0 + 1) * w + x0) * 3 + c] * (1 - fx) * fy + img[((y0 + 1) * w + x0 + 1) * 3 + c] * fx * fy;
}

/* our median cut: 256 boxes, each split at the median of its widest channel, biggest box first */
typedef struct { int lo, hi; } hc_box;
static int g_hc_axis;
/* by the split channel, then the other two: a total order, so every qsort gives the same boxes */
static int hc_cmp_px(const void *a, const void *b)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    int c = g_hc_axis, d = x[c] - y[c];
    if (d) return d;
    c = (c + 1) % 3; d = x[c] - y[c];
    if (d) return d;
    c = (c + 1) % 3;
    return x[c] - y[c];
}
static void hc_quantise(const unsigned char *rgb, int n, unsigned char *idx, unsigned char *pal)
{
    unsigned char *px = (unsigned char *)malloc((size_t)n * 4);
    hc_box box[256];
    int nb = 1, i, k;
    if (!px) return;
    for (i = 0; i < n; i++) { px[4 * i] = rgb[3 * i]; px[4 * i + 1] = rgb[3 * i + 1]; px[4 * i + 2] = rgb[3 * i + 2]; px[4 * i + 3] = 0; }
    box[0].lo = 0; box[0].hi = n;
    while (nb < 256) {
        int best = -1, bestn = 1, ax = 0, c;
        for (k = 0; k < nb; k++) {
            int lo = box[k].lo, hi = box[k].hi, mn[3] = { 255, 255, 255 }, mx[3] = { 0, 0, 0 };
            if (hi - lo < 2) continue;
            for (i = lo; i < hi; i++) for (c = 0; c < 3; c++) {
                if (px[4 * i + c] < mn[c]) mn[c] = px[4 * i + c];
                if (px[4 * i + c] > mx[c]) mx[c] = px[4 * i + c];
            }
            if (mx[0] == mn[0] && mx[1] == mn[1] && mx[2] == mn[2]) continue;
            if (hi - lo > bestn) {
                bestn = hi - lo; best = k; ax = 0;
                for (c = 1; c < 3; c++) if (mx[c] - mn[c] > mx[ax] - mn[ax]) ax = c;
            }
        }
        if (best < 0) break;
        g_hc_axis = ax;
        qsort(px + 4 * box[best].lo, (size_t)(box[best].hi - box[best].lo), 4, hc_cmp_px);
        {
            int mid = (box[best].lo + box[best].hi) / 2;
            box[nb].lo = mid; box[nb].hi = box[best].hi; box[best].hi = mid; nb++;
        }
    }
    memset(pal, 0, 768);
    for (k = 0; k < nb; k++) {
        double s[3] = { 0, 0, 0 };
        int c;
        for (i = box[k].lo; i < box[k].hi; i++) for (c = 0; c < 3; c++) s[c] += px[4 * i + c];
        for (c = 0; c < 3; c++) pal[3 * k + c] = (unsigned char)(s[c] / (box[k].hi - box[k].lo) + 0.5);
    }
    /* every pixel to its nearest palette colour */
    for (i = 0; i < n; i++) {
        int bd = 1 << 30, bi = 0;
        for (k = 0; k < nb; k++) {
            int dr = rgb[3 * i] - pal[3 * k], dg = rgb[3 * i + 1] - pal[3 * k + 1], db = rgb[3 * i + 2] - pal[3 * k + 2], d = dr * dr + dg * dg + db * db;
            if (d < bd) { bd = d; bi = k; }
        }
        idx[i] = (unsigned char)bi;
    }
    free(px);
}

/* ------------------------------------------------------------------ the skin tone (0.7.2) */
#define HC_TB 8                     /* luminance band width */
#define HC_TNB (256 / HC_TB)
#define HC_TMIN 10                  /* fewest faces to learn from */
static double hc_lum(const double *c) { return c[0] * .299 + c[1] * .587 + c[2] * .114; }
/* hc_median (above) sorts, and takes the mean of the middle two when n is even, as numpy */

/* a player face (192x96, 8-bit, 0x24 or 0x2A palette) to RGB bytes; 1 if good */
static int hc_face_rgb(const unsigned char *b, size_t n, unsigned char *rgb)
{
    unsigned int img = 0, nxt, i, k;
    const unsigned char *pal;
    int pt;
    if (n < 24 || memcmp(b, "SHPI", 4)) return 0;
    for (i = 0; i < hc_u32(b + 8) && 16 + 8 * i + 8 <= n; i++)
        if (!memcmp(b + 16 + 8 * i, "face", 4)) { img = hc_u32(b + 20 + 8 * i); break; }
    if (!img) img = hc_u32(b + 20);
    if (img + 16 + HC_FACE_W * HC_FACE_H > n || b[img] != 0x7B || b[img + 4] != HC_FACE_W || b[img + 5] || b[img + 6] != HC_FACE_H || b[img + 7]) return 0;
    nxt = b[img + 1] | b[img + 2] << 8 | b[img + 3] << 16;
    if (nxt < 16 + HC_FACE_W * HC_FACE_H || img + nxt + 16 > n) return 0;
    pal = b + img + nxt + 16; pt = b[img + nxt];
    if (!((pt == 0x24 && img + nxt + 16 + 768 <= n) || (pt == 0x2A && img + nxt + 16 + 1024 <= n))) return 0;
    for (i = 0; i < HC_FACE_W * HC_FACE_H; i++) {
        k = b[img + 16 + i];
        if (pt == 0x24) { rgb[3 * i] = pal[3 * k]; rgb[3 * i + 1] = pal[3 * k + 1]; rgb[3 * i + 2] = pal[3 * k + 2]; }
        else { rgb[3 * i] = pal[4 * k + 2]; rgb[3 * i + 1] = pal[4 * k + 1]; rgb[3 * i + 2] = pal[4 * k]; }
    }
    return 1;
}

/* the PLAYERPKG names (0KEY.FSH) of every player with this COLOR, without repeats; the count (-1: not a players table) */
static int hc_dbf_faces(const unsigned char *d, size_t n, int color, char (*out)[16], int cap)
{
    unsigned int nrec, hl, rl, r, p, off = 1, oc = 0, op = 0, lc = 0, lp = 0;
    int k = 0, j;
    if (n < 32) return -1;
    nrec = hc_u32(d + 4); hl = d[8] | d[9] << 8; rl = d[10] | d[11] << 8;
    for (p = 32; p + 32 <= n && p < hl && d[p] != 0x0D; p += 32) {
        if (!memcmp(d + p, "COLOR\0", 6)) { oc = off; lc = d[p + 16]; }
        if (!memcmp(d + p, "PLAYERPKG\0", 10)) { op = off; lp = d[p + 16]; }
        off += d[p + 16];
    }
    if (!oc || !op || lc < 1 || lp < 2 || lp > 15 || off > rl || (size_t)hl + (size_t)nrec * rl > n) return -1;
    for (r = 0; r < nrec && k < cap; r++) {
        const unsigned char *q = d + hl + (size_t)r * rl;
        char name[16];
        unsigned int i, m = 0;
        if (*q == '*' || q[oc + lc - 1] != '0' + color) continue;
        for (i = 0; i < lp && q[op + i] != ' ' && q[op + i]; i++) name[m++] = (char)q[op + i];
        name[m] = 0;
        if (m < 2) continue;
        for (j = 0; j < k && !hc_ci_eq(out[j], name); j++) {}
        if (j == k) strcpy(out[k++], name);
    }
    return k;
}

/* median colour of a region (rows y0..y1-1; columns x0..x1-1 and, if x2 < x3, x2..x3-1) */
static void hc_region(const double *img, int y0, int y1, int x0, int x1, int x2, int x3, double *out)
{
    double *v = (double *)malloc(sizeof *v * HC_FACE_W * HC_FACE_H);
    int c, x, y;
    size_t m;
    if (!v) { out[0] = out[1] = out[2] = 0; return; }
    for (c = 0; c < 3; c++) {
        m = 0;
        for (y = y0; y < y1; y++)
            for (x = 0; x < HC_FACE_W; x++)
                if ((x >= x0 && x < x1) || (x >= x2 && x < x3)) v[m++] = img[(y * HC_FACE_W + x) * 3 + c];
        out[c] = m ? hc_median(v, (int)m) : 0;
    }
    free(v);
}
static int hc_region_note(char *b, size_t cap, const char *name, const double *img, int y0, int y1, int x0, int x1, int x2, int x3)
{
    double c[3];
    hc_region(img, y0, y1, x0, x1, x2, x3, c);
    return HC_FMT(b, cap, "%s (%.0f, %.0f, %.0f) R/G %.2f", name, c[0], c[1], c[2], c[1] > 0 ? c[0] / c[1] : 0);
}
/* forehead, cheeks, sides and bottom, for the log */
static void hc_tone_note(char *b, size_t cap, const double *img)
{
    size_t o = 0;
    int r;
    if (!cap) return;
    b[0] = 0;
    r = hc_region_note(b, cap, "forehead", img, 16, 26, 72, 120, 0, 0); if (r > 0 && (size_t)r < cap) o = (size_t)r;
    if (o + 2 < cap) { b[o++] = ','; b[o++] = ' '; b[o] = 0; r = hc_region_note(b + o, cap - o, "cheeks", img, 40, 56, 56, 72, 120, 136); if (r > 0 && o + r < cap) o += (size_t)r; }
    if (o + 2 < cap) { b[o++] = ','; b[o++] = ' '; b[o] = 0; r = hc_region_note(b + o, cap - o, "sides", img, 56, 80, 0, 24, 168, 192); if (r > 0 && o + r < cap) o += (size_t)r; }
    if (o + 2 < cap) { b[o++] = ','; b[o++] = ' '; b[o] = 0; hc_region_note(b + o, cap - o, "bottom", img, 88, 96, 0, 192, 0, 0); }
    b[cap - 1] = 0;
}

/* Gaussian blur, sigma 4, radius 16, edges held (as scipy gaussian_filter mode "nearest") */
static void hc_blur(const double *in, double *out, double *tmp)
{
    enum { W = HC_FACE_W, H = HC_FACE_H, R = 16 };
    double k[2 * R + 1], s = 0;
    int i, x, y, c;
    for (i = -R; i <= R; i++) { k[i + R] = exp(-0.5 * i * i / 16.0); s += k[i + R]; }
    for (i = 0; i <= 2 * R; i++) k[i] /= s;
    for (y = 0; y < H; y++)              /* down the columns first (axis 0), then along the rows */
        for (x = 0; x < W; x++)
            for (c = 0; c < 3; c++) {
                double a = 0;
                for (i = -R; i <= R; i++) { int yy = y + i < 0 ? 0 : y + i >= H ? H - 1 : y + i; a += k[i + R] * in[(yy * W + x) * 3 + c]; }
                tmp[(y * W + x) * 3 + c] = a;
            }
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            for (c = 0; c < 3; c++) {
                double a = 0;
                for (i = -R; i <= R; i++) { int xx = x + i < 0 ? 0 : x + i >= W ? W - 1 : x + i; a += k[i + R] * tmp[(y * W + xx) * 3 + c]; }
                out[(y * W + x) * 3 + c] = a;
            }
}

/*
 * The tone fix on the traced face (rgb8, 192x96x3, changed in place). note gets a line for the log: the
 * faces learnt from and the colours before and after, or why it was not done (then rgb8 is unchanged).
 * 1 if done.
 */
static int hc_tone_fix(const hc_inputs *in, unsigned char *rgb8, char *note, size_t cap)
{
    enum { W = HC_FACE_W, H = HC_FACE_H, N = W * H, LX0 = 32, LX1 = 160, LY0 = 16, LY1 = 96, LN = (LX1 - LX0) * (LY1 - LY0) };
    char (*names)[16] = NULL;
    unsigned char *faces = NULL, *own;
    double *img = NULL, *S = NULL, *tmp = NULL, *v = NULL, ramp[HC_TNB][3], edge[3], w[H];
    int cnt[HC_TNB], ok[HC_TNB], nn, nf = 0, i, b, c, x, y, ok_n = 0;
    size_t bn, pos[HC_TNB + 1];
    const unsigned char *e;
    char before[160], after[160];
    if (cap) note[0] = 0;
    if (!in->dbf || !in->p99) { HC_FMT(note, cap, "no players table; skin tone left as traced"); return 0; }
    names = (char (*)[16])malloc(sizeof *names * 600);
    if (!names) goto oom;
    nn = hc_dbf_faces(in->dbf, in->dbf_len, in->color, names, 600);
    if (nn < 0) { HC_FMT(note, cap, "PLAYERS.DBF not readable; skin tone left as traced"); free(names); return 0; }
    faces = (unsigned char *)malloc((size_t)nn * N * 3 + 1);
    img = (double *)malloc(sizeof *img * N * 3); S = (double *)malloc(sizeof *S * N * 3); tmp = (double *)malloc(sizeof *tmp * N * 3);
    v = (double *)malloc(sizeof *v * ((size_t)nn * LN > (size_t)nn * W * 8 ? (size_t)nn * LN : (size_t)nn * W * 8) + 8);
    if (!faces || !img || !S || !tmp || !v) goto oom;
    for (i = 0; i < nn; i++) {
        e = hc_entry(in->p99, in->p99_len, names[i], &bn, &own);
        if (e && hc_face_rgb(e, bn, faces + (size_t)nf * N * 3)) nf++;
        free(own);
    }
    if (nf < HC_TMIN) { HC_FMT(note, cap, "only %d COLOR %d faces in PLRDATA.VIV; skin tone left as traced", nf, in->color); goto out; }
    /* the ramp: per luminance band, the median share of R, G and B (face area of every face) */
    for (b = 0; b < HC_TNB; b++) cnt[b] = 0;
    for (i = 0; i < nf; i++)
        for (y = LY0; y < LY1; y++)
            for (x = LX0; x < LX1; x++) {
                const unsigned char *p = faces + ((size_t)i * N + y * W + x) * 3;
                double px[3] = { (double)p[0], (double)p[1], (double)p[2] };
                b = (int)(hc_lum(px) / HC_TB); if (b >= HC_TNB) b = HC_TNB - 1;
                cnt[b]++;
            }
    pos[0] = 0;
    for (b = 0; b < HC_TNB; b++) pos[b + 1] = pos[b] + cnt[b];
    for (c = 0; c < 3; c++) {
        size_t at[HC_TNB];
        for (b = 0; b < HC_TNB; b++) at[b] = pos[b];
        for (i = 0; i < nf; i++)
            for (y = LY0; y < LY1; y++)
                for (x = LX0; x < LX1; x++) {
                    const unsigned char *p = faces + ((size_t)i * N + y * W + x) * 3;
                    double px[3] = { (double)p[0], (double)p[1], (double)p[2] }, sum = px[0] + px[1] + px[2];
                    b = (int)(hc_lum(px) / HC_TB); if (b >= HC_TNB) b = HC_TNB - 1;
                    v[at[b]++] = px[c] / (sum > 1 ? sum : 1);
                }
        for (b = 0; b < HC_TNB; b++) { ok[b] = cnt[b] >= 200; ramp[b][c] = ok[b] ? hc_median(v + pos[b], cnt[b]) : 0; }
    }
    for (b = 0; b < HC_TNB; b++) ok_n += ok[b];
    if (!ok_n) { HC_FMT(note, cap, "no skin colours learnt; skin tone left as traced"); goto out; }
    for (b = 0; b < HC_TNB; b++) {          /* bands with too few texels: between their neighbours (held at the ends) */
        int lo = b, hi = b;
        if (ok[b]) continue;
        while (lo >= 0 && !ok[lo]) lo--;
        while (hi < HC_TNB && !ok[hi]) hi++;
        for (c = 0; c < 3; c++)
            ramp[b][c] = lo < 0 ? ramp[hi][c] : hi >= HC_TNB ? ramp[lo][c] : ramp[lo][c] + (ramp[hi][c] - ramp[lo][c]) * (b - lo) / (double)(hi - lo);
    }
    for (c = 0; c < 3; c++) {               /* the bottom-edge colour: the median of every face's bottom 8 rows */
        size_t m = 0;
        for (i = 0; i < nf; i++)
            for (y = H - 8; y < H; y++)
                for (x = 0; x < W; x++) v[m++] = faces[((size_t)i * N + y * W + x) * 3 + c];
        edge[c] = hc_median(v, (int)m);
    }
    /* the fix */
    for (i = 0; i < N * 3; i++) img[i] = rgb8[i];
    hc_tone_note(before, sizeof before, img);
    hc_blur(img, S, tmp);
    for (y = 0; y < H; y++) w[y] = y >= H - 8 ? 1 : y >= H - 14 ? (y - (H - 14) + 1) / 7.0 : 0;
    for (i = 0; i < N; i++) {
        double *s = S + 3 * i, *o = img + 3 * i, L = hc_lum(s), xb = L / HC_TB - 0.5, sh[3], t[3], r[3], ls, lo2, lr, f, ww = w[i / W];
        int k0;
        if (xb < 0) xb = 0;
        if (xb > HC_TNB - 1) xb = HC_TNB - 1;
        k0 = (int)xb; f = xb - k0;
        for (c = 0; c < 3; c++) sh[c] = k0 + 1 < HC_TNB ? ramp[k0][c] * (1 - f) + ramp[k0 + 1][c] * f : ramp[k0][c];
        ls = hc_lum(sh);
        for (c = 0; c < 3; c++) {
            t[c] = sh[c] * (L / (ls > 1e-6 ? ls : 1e-6));
            t[c] = t[c] * (1 - ww) + edge[c] * ww;
            r[c] = o[c] * (t[c] / (s[c] > 1 ? s[c] : 1));
        }
        lr = hc_lum(r); lo2 = hc_lum(o);
        for (c = 0; c < 3; c++) {
            double k = r[c] * (lo2 / (lr > 1e-6 ? lr : 1e-6)), q = k * (1 - ww) + r[c] * ww;
            tmp[3 * i + c] = q < 0 ? 0 : q > 255 ? 255 : q;
        }
    }
    for (i = 0; i < N * 3; i++) { rgb8[i] = (unsigned char)floor(tmp[i] + 0.5); img[i] = rgb8[i]; }
    hc_tone_note(after, sizeof after, img);
    HC_FMT(note, cap, "skin tone moved to %d COLOR %d faces (edge %.0f, %.0f, %.0f): before %s; after %s", nf, in->color,
           edge[0], edge[1], edge[2], before, after);
    if (cap) note[cap - 1] = 0;
    free(names); free(faces); free(img); free(S); free(tmp); free(v);
    return 1;
oom:
    HC_FMT(note, cap, "out of memory; skin tone left as traced");
out:
    if (cap) note[cap - 1] = 0;
    free(names); free(faces); free(img); free(S); free(tmp); free(v);
    return 0;
}

/* 256 colours, written in the player face form (as filefix.inc FF_FACE writes); idx: 192x96 scratch */
static void hc_face_write(const unsigned char *rgb8, unsigned char *idx, unsigned char *fsh)
{
    memset(fsh, 0, FF_FACE_SIZE);
    memcpy(fsh, "SHPI", 4); ff_le32(fsh + 4, FF_FACE_SIZE); ff_le32(fsh + 8, 1); memcpy(fsh + 12, "GIMX", 4);
    memcpy(fsh + 16, "face", 4); ff_le32(fsh + 20, 24);
    fsh[24] = 0x7B; fsh[25] = 0x10; fsh[26] = 0x48; fsh[28] = HC_FACE_W; fsh[30] = HC_FACE_H;
    fsh[18472] = 0x24; fsh[18476] = 255; fsh[18478] = 1; fsh[18480] = 255;
    hc_quantise(rgb8, HC_FACE_W * HC_FACE_H, idx, fsh + 18488);
    memcpy(fsh + 40, idx, HC_FACE_W * HC_FACE_H);
}

/*
 * 0.7.2: the tone fix on a face an earlier installer built from the demo (a repair without the demo).
 * fsh: FF_FACE_SIZE bytes, rewritten in place when done. note as hc_tone_fix. 1 if done.
 */
static int hc_tone_face(const hc_inputs *in, unsigned char *fsh, size_t n, char *note, size_t cap)
{
    unsigned char rgb[HC_FACE_W * HC_FACE_H * 3], idx[HC_FACE_W * HC_FACE_H];
    if (n != FF_FACE_SIZE || !hc_face_rgb(fsh, n, rgb)) { HC_FMT(note, cap, "the face file is not as expected; left as it is"); if (cap) note[cap - 1] = 0; return 0; }
    if (!hc_tone_fix(in, rgb, note, cap)) return 0;
    hc_face_write(rgb, idx, fsh);
    return 1;
}

static int hc_bake(const hc_inputs *in, hc_state *st, const hc_lod *L, unsigned char *fsh, double *coverage, char *msg, size_t cap,
                   char *tone, size_t tcap)
{
    enum { W = HC_FACE_W, H = HC_FACE_H, SS = 3 };
    char name[32];
    unsigned char *own = NULL, *rgb8 = NULL, idx[W * H];
    const unsigned char *b;
    size_t bn;
    double *face = NULL, *acc = NULL, *cnt = NULL, u00[HC_MAXV], v00[HC_MAXV];
    hc_v3 n00[1024], n99[400], cen00 = { 0, 0, 0 }, cen99 = { 0, 0, 0 };
    unsigned int img, fw, fh, i;
    int ti, x, y, k, ok = 0, covered = 0;
    strcpy(name, "0"); strcat(name, in->key); strcat(name, ".fsh");
    b = hc_entry(in->p00, in->p00_len, name, &bn, &own);
    if (!b || bn < 24 || memcmp(b, "SHPI", 4)) { HC_FMT(msg, cap, "demo %s unreadable", name); goto done; }
    for (i = 0, img = 0; i < hc_u32(b + 8) && 16 + 8 * i + 8 <= bn; i++)
        if (!memcmp(b + 16 + 8 * i, "face", 4)) img = hc_u32(b + 20 + 8 * i);
    if (!img || img + 16 > bn || b[img] != 0x78) { HC_FMT(msg, cap, "demo %s has no 16-bit face image", name); goto done; }
    fw = b[img + 4] | b[img + 5] << 8; fh = b[img + 6] | b[img + 7] << 8;
    if (fw != 320 || fh != 192 || img + 16 + fw * fh * 2 > bn) { HC_FMT(msg, cap, "demo face is %ux%u, not 320x192", fw, fh); goto done; }
    face = (double *)malloc(sizeof *face * fw * fh * 3);
    acc = (double *)calloc((size_t)W * H * 3, sizeof *acc); cnt = (double *)calloc((size_t)W * H, sizeof *cnt);
    rgb8 = (unsigned char *)malloc((size_t)W * H * 3);
    if (!face || !acc || !cnt || !rgb8) { HC_FMT(msg, cap, "out of memory"); goto done; }
    for (i = 0; i < fw * fh; i++) {
        unsigned int c = b[img + 16 + 2 * i] | b[img + 17 + 2 * i] << 8;
        face[3 * i] = ((c >> 11) & 31) * 255 / 31; face[3 * i + 1] = ((c >> 5) & 63) * 255 / 63; face[3 * i + 2] = (c & 31) * 255 / 31;
    }
    for (i = 0; i < (unsigned int)st->jn; i++) { u00[i] = st->ju[i] * 512; v00[i] = st->jv[i] * 512 - 192; }
    for (i = 0; i < (unsigned int)st->jn; i++) cen00 = hc_add(cen00, L->Xj[i]);
    cen00 = hc_mul(cen00, 1.0 / st->jn);
    for (i = 0; i < (unsigned int)L->nv; i++) cen99 = hc_add(cen99, L->V0[i]);
    cen99 = hc_mul(cen99, 1.0 / L->nv);
    for (k = 0; k < st->nt00; k++) n00[k] = hc_face_normal(L->Xj[st->T00[k].a], L->Xj[st->T00[k].b], L->Xj[st->T00[k].c], cen00);
    for (k = 0; k < L->nt99; k++) n99[k] = hc_face_normal(L->V0[L->T99[k].a], L->V0[L->T99[k].b], L->V0[L->T99[k].c], cen99);
    /* trace every texel's samples through the new head onto the 2000 surface */
    for (ti = 0; ti < L->nt99; ti++) {
        const hc_tri *T = &L->T99[ti];
        double px[3] = { L->u[T->a] * 256, L->u[T->b] * 256, L->u[T->c] * 256 }, py[3] = { L->v[T->a] * 256, L->v[T->b] * 256, L->v[T->c] * 256 };
        double mxx = px[0] > px[1] ? px[0] : px[1], myy = py[0] > py[1] ? py[0] : py[1], mnx, mny, m00, m01, m10, m11, det;
        int x0, x1, y0, y1;
        if (px[2] > mxx) mxx = px[2];
        if (py[2] > myy) myy = py[2];
        if (mxx > W + 0.5 || myy > H + 0.5) continue;                  /* mouth interior: outside the face */
        mnx = px[0] < px[1] ? px[0] : px[1]; if (px[2] < mnx) mnx = px[2];
        mny = py[0] < py[1] ? py[0] : py[1]; if (py[2] < mny) mny = py[2];
        x0 = (int)floor(mnx); x1 = (int)ceil(mxx); y0 = (int)floor(mny); y1 = (int)ceil(myy);
        m00 = px[0] - px[2]; m01 = px[1] - px[2]; m10 = py[0] - py[2]; m11 = py[1] - py[2];
        det = m00 * m11 - m01 * m10;
        if (fabs(det) < 1e-9) continue;
        for (x = x0 < 0 ? 0 : x0; x <= (x1 < W - 1 ? x1 : W - 1); x++)
            for (y = y0 < 0 ? 0 : y0; y <= (y1 < H - 1 ? y1 : H - 1); y++) {
                int sx, sy;
                for (sx = 0; sx < SS; sx++)
                    for (sy = 0; sy < SS; sy++) {
                        double qx = x + (sx + 0.5) / SS - px[2], qy = y + (sy + 0.5) / SS - py[2];
                        double a = (qx * m11 - qy * m01) / det, bb = (qy * m00 - qx * m10) / det, c = 1 - a - bb, w[3], d, bd = 1e300, bw[3] = { 0, 0, 0 }, col[3];
                        hc_v3 p3;
                        int j, bj = -1;
                        if (a < -0.01 || bb < -0.01 || c < -0.01) continue;
                        p3 = hc_add(hc_add(hc_mul(L->V0[T->a], a), hc_mul(L->V0[T->b], bb)), hc_mul(L->V0[T->c], c));
                        for (j = 0; j < st->nt00; j++) {
                            if (!st->skin[j]) continue;
                            d = hc_closest(p3, L->Xj[st->T00[j].a], L->Xj[st->T00[j].b], L->Xj[st->T00[j].c], w);
                            if (!(hc_dot(n00[j], n99[ti]) > 0.1)) d += 1e3;            /* same-facing triangles only */
                            if (d < bd) { bd = d; bj = j; bw[0] = w[0]; bw[1] = w[1]; bw[2] = w[2]; }
                        }
                        if (bj < 0) continue;
                        {
                            const hc_tri *S = &st->T00[bj];
                            double fx = bw[0] * u00[S->a] + bw[1] * u00[S->b] + bw[2] * u00[S->c];
                            double fy = bw[0] * v00[S->a] + bw[1] * v00[S->b] + bw[2] * v00[S->c];
                            hc_bilinear(face, (int)fw, (int)fh, fx - 0.5, fy - 0.5, col);
                        }
                        acc[(y * W + x) * 3] += col[0]; acc[(y * W + x) * 3 + 1] += col[1]; acc[(y * W + x) * 3 + 2] += col[2];
                        cnt[y * W + x] += 1;
                    }
            }
    }
    /* texels not reached: an affine fit of 99's layout onto the 2000 face, from the correspondence */
    {
        double ata[3][3] = { { 0 } }, atb[3][2] = { { 0 } }, aff[3][2], inv[3][3], dt;
        int r, c;
        for (i = 0; i < (unsigned int)L->nv; i++) {
            const hc_tri *T = &st->T00[L->tri[i]];
            double row[3] = { L->u[i] * 256, L->v[i] * 256, 1 }, cx, cy;
            if (!(L->u[i] * 256 <= W && L->v[i] * 256 <= H)) continue;
            cx = L->W[i][0] * u00[T->a] + L->W[i][1] * u00[T->b] + L->W[i][2] * u00[T->c];
            cy = L->W[i][0] * v00[T->a] + L->W[i][1] * v00[T->b] + L->W[i][2] * v00[T->c];
            for (r = 0; r < 3; r++) { for (c = 0; c < 3; c++) ata[r][c] += row[r] * row[c]; atb[r][0] += row[r] * cx; atb[r][1] += row[r] * cy; }
        }
        dt = ata[0][0] * (ata[1][1] * ata[2][2] - ata[1][2] * ata[2][1]) - ata[0][1] * (ata[1][0] * ata[2][2] - ata[1][2] * ata[2][0]) +
             ata[0][2] * (ata[1][0] * ata[2][1] - ata[1][1] * ata[2][0]);
        if (fabs(dt) < 1e-12) { HC_FMT(msg, cap, "texture fit failed"); goto done; }
        inv[0][0] = (ata[1][1] * ata[2][2] - ata[1][2] * ata[2][1]) / dt; inv[0][1] = (ata[0][2] * ata[2][1] - ata[0][1] * ata[2][2]) / dt;
        inv[0][2] = (ata[0][1] * ata[1][2] - ata[0][2] * ata[1][1]) / dt; inv[1][0] = (ata[1][2] * ata[2][0] - ata[1][0] * ata[2][2]) / dt;
        inv[1][1] = (ata[0][0] * ata[2][2] - ata[0][2] * ata[2][0]) / dt; inv[1][2] = (ata[0][2] * ata[1][0] - ata[0][0] * ata[1][2]) / dt;
        inv[2][0] = (ata[1][0] * ata[2][1] - ata[1][1] * ata[2][0]) / dt; inv[2][1] = (ata[0][1] * ata[2][0] - ata[0][0] * ata[2][1]) / dt;
        inv[2][2] = (ata[0][0] * ata[1][1] - ata[0][1] * ata[1][0]) / dt;
        for (r = 0; r < 3; r++) for (c = 0; c < 2; c++) aff[r][c] = inv[r][0] * atb[0][c] + inv[r][1] * atb[1][c] + inv[r][2] * atb[2][c];
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++) {
                double col[3], o;
                int c3;
                if (cnt[y * W + x] >= SS * SS / 2.0) {
                    covered++;
                    for (c3 = 0; c3 < 3; c3++) col[c3] = acc[(y * W + x) * 3 + c3] / cnt[y * W + x];
                } else {
                    double gx = (x + 0.5) * aff[0][0] + (y + 0.5) * aff[1][0] + aff[2][0], gy = (x + 0.5) * aff[0][1] + (y + 0.5) * aff[1][1] + aff[2][1];
                    hc_bilinear(face, (int)fw, (int)fh, gx - 0.5, gy - 0.5, col);
                }
                for (c3 = 0; c3 < 3; c3++) { o = col[c3] + 0.5; rgb8[(y * W + x) * 3 + c3] = (unsigned char)(o < 0 ? 0 : o > 255 ? 255 : o); }
            }
    }
    *coverage = (double)covered / (W * H);
    /* 0.7.2: the demo's skin colours to 99's for this COLOR (tone gets the log line; left as traced if it cannot be done) */
    {
        char t[600];
        hc_tone_fix(in, rgb8, t, sizeof t);
        if (tone && tcap) { strncpy(tone, t, tcap - 1); tone[tcap - 1] = 0; }
    }
    hc_face_write(rgb8, idx, fsh);
    ok = 1;
done:
    free(own); free(face); free(acc); free(cnt); free(rgb8);
    return ok;
}

/*
 * The whole conversion. out2: HC_HEAD2_SIZE bytes, out3: HC_HEAD3_SIZE, out0: FF_FACE_SIZE. msg gets
 * a line for the log (pairs, coverage) or the reason it failed; tone (may be NULL) a line on the skin tone
 * fix (0.7.2). 1 if good.
 */
static int hc_convert(const hc_inputs *in, unsigned char *out2, unsigned char *out3, unsigned char *out0, char *msg, size_t cap,
                      char *tone, size_t tcap)
{
    hc_state *st = (hc_state *)calloc(1, sizeof *st);
    hc_lod *hi = (hc_lod *)calloc(1, sizeof *hi), *lo = (hc_lod *)calloc(1, sizeof *lo);
    hc_mesh *m = (hc_mesh *)malloc(sizeof *m);
    double cov = 0;
    int ok = 0, i;
    if (!st || !hi || !lo || !m) { HC_FMT(msg, cap, "out of memory"); goto done; }
    st->nt00 = hc_tris00(in->uhigh3r, in->uhigh3r_len, 335, 363, st->T00, st->skin, 1024);
    if (st->nt00 < 100) { HC_FMT(msg, cap, "the demo's uhigh3r.bin has no head triangles"); goto done; }
    if (!hc_find_pairs(in, st)) { HC_FMT(msg, cap, "too few players with a head in both games (%d)", st->np); goto done; }
    if (!hc_load_demo_head(in, in->key, m, st->jraw) || m->n != 363) { HC_FMT(msg, cap, "demo head 4%s.bin not found", in->key); goto done; }
    st->jn = m->n;
    for (i = 0; i < m->n; i++) { st->ju[i] = m->u[i]; st->jv[i] = m->v[i]; }
    if (!hc_do_lod(in, st, 1, out2, HC_HEAD2_SIZE, hi, msg, cap)) goto done;
    if (!hc_do_lod(in, st, 0, out3, HC_HEAD3_SIZE, lo, msg, cap)) goto done;
    if (!hc_bake(in, st, hi, out0, &cov, msg, cap, tone, tcap)) goto done;
    HC_FMT(msg, cap, "converted with %d players who have a head in both games; %.0f%% of the face traced through the head", st->np, cov * 100);
    ok = 1;
done:
    if (st) free(st->pairs);
    free(st); free(hi); free(lo); free(m);
    return ok;
}

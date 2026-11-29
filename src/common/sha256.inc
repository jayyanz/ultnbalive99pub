/*
 * sha256.inc - SHA-256 (FIPS 180-4), our own small version, for the installer and its tests.
 *
 * The same code as the launcher's (src/launcher/launcher.cpp), with s256_ names so both can live
 * in one program later. Uses memcpy only; hex output is done by hand, so no printf family.
 * Included into a .cpp after common/nba99_cxx.h.
 */
#include <stddef.h>
#include <string.h>

typedef struct { unsigned int h[8]; unsigned char buf[64]; unsigned long long len; unsigned int n; } s256_ctx;
static const unsigned int k_s256_k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define S256_ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void s256_block(s256_ctx *c, const unsigned char *p)
{
    unsigned int w[64], a, b, d, e, f, g, h, cc, t1, t2;
    int i;
    for (i = 0; i < 16; i++) w[i] = (unsigned int)p[4 * i] << 24 | (unsigned int)p[4 * i + 1] << 16 | (unsigned int)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 64; i++)
        w[i] = (S256_ROR(w[i - 2], 17) ^ S256_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10)) + w[i - 7] + (S256_ROR(w[i - 15], 7) ^ S256_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 16];
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
    for (i = 0; i < 64; i++) {
        t1 = h + (S256_ROR(e, 6) ^ S256_ROR(e, 11) ^ S256_ROR(e, 25)) + ((e & f) ^ (~e & g)) + k_s256_k[i] + w[i];
        t2 = (S256_ROR(a, 2) ^ S256_ROR(a, 13) ^ S256_ROR(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
        h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}
static void s256_init(s256_ctx *c)
{
    static const unsigned int iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    memcpy(c->h, iv, sizeof iv); c->len = 0; c->n = 0;
}
static void s256_update(s256_ctx *c, const unsigned char *p, size_t n)
{
    c->len += n;
    while (n) {
        size_t k = 64 - c->n < n ? 64 - c->n : n;
        memcpy(c->buf + c->n, p, k); c->n += (unsigned int)k; p += k; n -= k;
        if (c->n == 64) { s256_block(c, c->buf); c->n = 0; }
    }
}
static void s256_final(s256_ctx *c, char hex[65])
{
    unsigned long long bits = c->len * 8;
    unsigned char pad = 0x80, z = 0, l[8];
    int i;
    s256_update(c, &pad, 1);
    while (c->n != 56) s256_update(c, &z, 1);
    for (i = 0; i < 8; i++) l[i] = (unsigned char)(bits >> (56 - 8 * i));
    s256_update(c, l, 8);
    for (i = 0; i < 8; i++) { static const char hx[] = "0123456789abcdef"; int j; for (j = 0; j < 8; j++) hex[8 * i + j] = hx[(c->h[i] >> (28 - 4 * j)) & 15]; }
    hex[64] = 0;
}

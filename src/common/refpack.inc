/*
 * refpack.inc - EA RefPack (QFS) decompressor, for the installer and its tests.
 *
 * The NBA Live 2000 demo stores every PLRDATA.VIV entry RefPack compressed (header 0x10FB or
 * 0x11FB, 3- or 4-byte sizes; flag 0x01 adds a second size field, 0x80 makes sizes 4 bytes).
 * Same rules as 98's nba98art.py refpack_unpack; every read and write is bounds-checked, so a
 * damaged stream gives an error, never a read or write outside the buffers. Plain C, malloc only.
 */
#include <stdlib.h>

/* 1 if the buffer starts like a RefPack stream */
static int rp_is(const unsigned char *s, size_t n) { return n >= 5 && s[1] == 0xFB && (s[0] & 0x3E) == 0x10; }

/* unpacks into a new malloc'd buffer (*out, *out_n). 1 if good */
static int rp_unpack(const unsigned char *s, size_t n, unsigned char **out, size_t *out_n)
{
    size_t p, size, w = 0, k;
    int nb;
    unsigned char *o;
    *out = NULL; *out_n = 0;
    if (!rp_is(s, n)) return 0;
    nb = (s[0] & 0x80) ? 4 : 3;
    p = 2 + ((s[0] & 0x01) ? (size_t)nb : 0);
    if (p + (size_t)nb > n) return 0;
    for (size = 0, k = 0; k < (size_t)nb; k++) size = size << 8 | s[p + k];
    p += (size_t)nb;
    if (!size || size > (256u << 20)) return 0;
    o = (unsigned char *)malloc(size);
    if (!o) return 0;
    while (p < n) {
        unsigned int b0 = s[p], lit, ln = 0, off = 0, stop = 0;
        if (b0 < 0x80) {
            if (p + 2 > n) break;
            lit = b0 & 3; ln = ((b0 >> 2) & 7) + 3; off = ((b0 & 0x60) << 3) + s[p + 1] + 1; p += 2;
        } else if (b0 < 0xC0) {
            if (p + 3 > n) break;
            lit = s[p + 1] >> 6; ln = (b0 & 0x3F) + 4; off = ((s[p + 1] & 0x3Fu) << 8) + s[p + 2] + 1; p += 3;
        } else if (b0 < 0xE0) {
            if (p + 4 > n) break;
            lit = b0 & 3; ln = ((b0 & 0x0Cu) << 6) + s[p + 3] + 5; off = ((b0 & 0x10u) << 12) + ((unsigned int)s[p + 1] << 8) + s[p + 2] + 1; p += 4;
        } else if (b0 < 0xFC) {
            lit = ((b0 & 0x1F) << 2) + 4; p += 1;
        } else {
            lit = b0 & 3; p += 1; stop = 1;
        }
        if (lit > n - p || lit > size - w) { free(o); return 0; }
        memcpy(o + w, s + p, lit); w += lit; p += lit;
        if (stop) break;
        if (ln) {
            if (off > w || ln > size - w) { free(o); return 0; }
            while (ln--) { o[w] = o[w - off]; w++; }
        }
    }
    if (w != size) { free(o); return 0; }
    *out = o; *out_n = size;
    return 1;
}

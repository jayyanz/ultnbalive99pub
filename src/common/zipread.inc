/*
 * zipread.inc - reads zip archives held in memory, for the installer and its tests.
 *
 * Works for a plain .zip and for a self-extracting .exe with the zip appended (EA's v1.1 patch,
 * the NBA Live 2000 demo): the end record gives the central directory's size and offset, and any
 * difference from where it really is (the stub in front) is added to every offset. Entries are
 * stored (method 0) or deflated (method 8, common/inflate.inc), each checked by its CRC-32.
 * No zip64, no encryption, no multi-disk archives: those give an error. Uses malloc/free/memcmp.
 * Needs common/inflate.inc included first.
 */
#include <stdlib.h>

typedef struct {
    char name[260];             /* as stored, '/' separators */
    unsigned int method, crc, csize, size;
    size_t data;                /* offset of the entry's data in the buffer */
} zip_entry;

typedef struct {
    const unsigned char *buf;
    size_t len;
    size_t cd, cd_end;          /* central directory in the buffer */
    unsigned int count;
    long delta;                 /* stub size added to the stored offsets */
} zip_archive;

static unsigned int zip_u16(const unsigned char *p) { return (unsigned int)p[0] | (unsigned int)p[1] << 8; }
static unsigned int zip_u32(const unsigned char *p) { return zip_u16(p) | zip_u16(p + 2) << 16; }

/* 1 if the buffer holds a zip we can read */
static int zip_open(zip_archive *z, const unsigned char *buf, size_t len)
{
    size_t e, lim;
    unsigned int cd_size, cd_off;
    if (len < 22) return 0;
    lim = len > 22 + 65535 ? len - 22 - 65535 : 0;
    for (e = len - 22;; e--) {
        if (buf[e] == 'P' && buf[e + 1] == 'K' && buf[e + 2] == 5 && buf[e + 3] == 6) break;
        if (e == lim) return 0;
    }
    if (zip_u16(buf + e + 4) || zip_u16(buf + e + 6)) return 0;              /* multi-disk */
    z->count = zip_u16(buf + e + 10);
    cd_size = zip_u32(buf + e + 12); cd_off = zip_u32(buf + e + 16);
    if (cd_size > e || cd_off == 0xFFFFFFFFu) return 0;
    z->buf = buf; z->len = len;
    z->cd = e - cd_size; z->cd_end = e;
    z->delta = (long)z->cd - (long)cd_off;
    return z->delta >= 0;
}

/*
 * Entry i (0-based, in central directory order); *pos is the reading position, start it at 0 and
 * pass it back unchanged for the next entry. 1 if read, 0 at the end or on a damaged directory.
 */
static int zip_next(zip_archive *z, size_t *pos, zip_entry *out)
{
    size_t p = z->cd + *pos, lh;
    unsigned int nlen, xlen, clen;
    if (p >= z->cd_end) return 0;
    if (z->cd_end - p < 46 || memcmp(z->buf + p, "PK\1\2", 4)) return 0;
    out->method = zip_u16(z->buf + p + 10);
    out->crc = zip_u32(z->buf + p + 16);
    out->csize = zip_u32(z->buf + p + 20);
    out->size = zip_u32(z->buf + p + 24);
    nlen = zip_u16(z->buf + p + 28); xlen = zip_u16(z->buf + p + 30); clen = zip_u16(z->buf + p + 32);
    if (zip_u16(z->buf + p + 8) & 1) return 0;                              /* encrypted */
    if (nlen >= sizeof out->name || z->cd_end - p - 46 < (size_t)nlen + xlen + clen) return 0;
    memcpy(out->name, z->buf + p + 46, nlen); out->name[nlen] = 0;
    lh = (size_t)zip_u32(z->buf + p + 42) + (size_t)z->delta;
    if (lh > z->len || z->len - lh < 30 || memcmp(z->buf + lh, "PK\3\4", 4)) return 0;
    out->data = lh + 30 + zip_u16(z->buf + lh + 26) + zip_u16(z->buf + lh + 28);
    if (out->data > z->len || z->len - out->data < out->csize) return 0;
    *pos += 46 + (size_t)nlen + xlen + clen;
    return 1;
}

/* unpacks an entry into out (at least e->size bytes, may be NULL for an empty entry). 1 if good */
static int zip_extract(const zip_archive *z, const zip_entry *e, unsigned char *out)
{
    const unsigned char *src = z->buf + e->data;
    if (e->method == 0) {
        if (e->csize != e->size) return 0;
        if (e->size) memcpy(out, src, e->size);
    } else if (e->method == 8) {
        size_t n = inf_raw(src, e->csize, out, e->size, 0, NULL);
        if (n != e->size) return 0;
    } else {
        return 0;
    }
    return inf_crc32(0, out, e->size) == e->crc;
}

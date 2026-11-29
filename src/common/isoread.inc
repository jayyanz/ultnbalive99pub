/*
 * isoread.inc - reads files from a CD image (ISO 9660), for the installer and its tests.
 *
 * Image forms: a plain .iso (2,048-byte sectors), and raw images with 2,352-byte sectors (.bin
 * from a .cue, CloneCD .img, other .img/.bin), Mode 1 (data at +16) or Mode 2 Form 1 (data at
 * +24), and raw images with 96 bytes of subchannel after each sector (2,448). The form is found
 * from the image itself by looking for the primary volume descriptor in sector 16, so the file
 * extension does not matter. The data track must be the first track (as on the NBA Live 99
 * disc). Names are matched ignoring case and the ";1" version. Reads go through stdio (fseek is
 * 32-bit: images up to 2 GB, far above a CD's 700 MB). Uses fopen/fseek/fread/fclose/memcmp.
 */
#include <stdio.h>

typedef struct {
    FILE *f;
    unsigned int stride, data_off;      /* bytes per sector in the image, data offset in a sector */
    unsigned int root_lba, root_size;
} iso_image;

typedef struct {
    char name[128];
    unsigned int lba, size;
    int dir;
} iso_entry;

static int iso_sector(const iso_image *im, unsigned int lba, unsigned char *out)
{
    long pos = (long)lba * (long)im->stride + (long)im->data_off;
    if (lba > 0x7FFFFFFFu / im->stride) return 0;
    if (fseek(im->f, pos, SEEK_SET)) return 0;
    return fread(out, 1, 2048, im->f) == 2048;
}

/* opens an image file. 1 if it holds an ISO 9660 volume we can read */
static int iso_open(iso_image *im, const char *path)
{
    static const unsigned int forms[5][2] = { { 2048, 0 }, { 2352, 16 }, { 2352, 24 }, { 2448, 16 }, { 2448, 24 } };
    unsigned char s[2048];
    int i;
    im->f = fopen(path, "rb");
    if (!im->f) return 0;
    for (i = 0; i < 5; i++) {
        im->stride = forms[i][0]; im->data_off = forms[i][1];
        if (iso_sector(im, 16, s) && s[0] == 1 && !memcmp(s + 1, "CD001", 5) && s[6] == 1) {
            const unsigned char *r = s + 156;           /* root directory record */
            im->root_lba = (unsigned int)r[2] | (unsigned int)r[3] << 8 | (unsigned int)r[4] << 16 | (unsigned int)r[5] << 24;
            im->root_size = (unsigned int)r[10] | (unsigned int)r[11] << 8 | (unsigned int)r[12] << 16 | (unsigned int)r[13] << 24;
            return 1;
        }
    }
    fclose(im->f); im->f = NULL;
    return 0;
}

static void iso_close(iso_image *im) { if (im->f) fclose(im->f); im->f = NULL; }

/*
 * Lists a directory: calls cb for every entry but "." and "..". Returns 0 on a read error.
 * cb returns 0 to stop early (then iso_list returns 1).
 */
static int iso_list(const iso_image *im, unsigned int lba, unsigned int size,
                    int (*cb)(const iso_entry *e, void *ctx), void *ctx)
{
    unsigned char s[2048];
    unsigned int done;
    for (done = 0; done < size; done += 2048, lba++) {
        unsigned int o = 0;
        if (!iso_sector(im, lba, s)) return 0;
        while (o < 2048 && s[o]) {
            unsigned int len = s[o], nl = s[o + 32], k;
            iso_entry e;
            if (len < 34 || o + len > 2048 || 33 + nl > len) return 0;
            if (!(nl == 1 && (s[o + 33] == 0 || s[o + 33] == 1))) {
                for (k = 0; k < nl && k < sizeof e.name - 1 && s[o + 33 + k] != ';'; k++) e.name[k] = (char)s[o + 33 + k];
                if (k && e.name[k - 1] == '.') k--;     /* "NAME." for names with no extension */
                e.name[k] = 0;
                e.lba = (unsigned int)s[o + 2] | (unsigned int)s[o + 3] << 8 | (unsigned int)s[o + 4] << 16 | (unsigned int)s[o + 5] << 24;
                e.size = (unsigned int)s[o + 10] | (unsigned int)s[o + 11] << 8 | (unsigned int)s[o + 12] << 16 | (unsigned int)s[o + 13] << 24;
                e.dir = (s[o + 25] & 2) != 0;
                if (!cb(&e, ctx)) return 1;
            }
            o += len;
        }
    }
    return 1;
}

static int iso_same(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x != y) return 0;
    }
    return !*a && !*b;
}

typedef struct { const char *want; iso_entry found; int ok; } iso_find_ctx;
static int iso_find_cb(const iso_entry *e, void *ctx)
{
    iso_find_ctx *c = (iso_find_ctx *)ctx;
    if (iso_same(e->name, c->want)) { c->found = *e; c->ok = 1; return 0; }
    return 1;
}

/* looks up a path ('\' or '/' separators) from the root. 1 if found */
static int iso_lookup(const iso_image *im, const char *path, iso_entry *out)
{
    unsigned int lba = im->root_lba, size = im->root_size;
    char part[128];
    for (;;) {
        iso_find_ctx c;
        size_t k = 0;
        while (*path == '\\' || *path == '/') path++;
        if (!*path) return 0;
        while (*path && *path != '\\' && *path != '/' && k < sizeof part - 1) part[k++] = *path++;
        part[k] = 0;
        c.want = part; c.ok = 0;
        if (!iso_list(im, lba, size, iso_find_cb, &c) || !c.ok) return 0;
        while (*path == '\\' || *path == '/') path++;
        if (!*path) { *out = c.found; return 1; }
        if (!c.found.dir) return 0;
        lba = c.found.lba; size = c.found.size;
    }
}

/* reads part of a file: n bytes from offset off into out. 1 if good */
static int iso_read(const iso_image *im, const iso_entry *e, unsigned int off, unsigned char *out, unsigned int n)
{
    unsigned char s[2048];
    if (off > e->size || n > e->size - off) return 0;
    while (n) {
        unsigned int lba = e->lba + off / 2048, in = off % 2048, k = 2048 - in < n ? 2048 - in : n;
        if (!iso_sector(im, lba, s)) return 0;
        memcpy(out, s + in, k);
        out += k; off += k; n -= k;
    }
    return 1;
}

/*
 * The data file a .cue sheet names: the first FILE line, made relative to the .cue's folder.
 * cue: the sheet's text (zero terminated). 1 if found.
 */
static int iso_cue_bin(const char *cue_path, const char *cue, char *out, size_t cap)
{
    const char *p = cue, *q, *slash = NULL, *s;
    size_t n = 0;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if ((p[0] == 'F' || p[0] == 'f') && (p[1] == 'I' || p[1] == 'i') && (p[2] == 'L' || p[2] == 'l') &&
            (p[3] == 'E' || p[3] == 'e') && (p[4] == ' ' || p[4] == '\t')) {
            p += 5;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '"') { q = ++p; while (*q && *q != '"' && *q != '\n') q++; }
            else { q = p; while (*q && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') q++; }
            if (q == p) return 0;
            for (s = cue_path; *s; s++) if (*s == '\\' || *s == '/') slash = s;
            if ((p[0] && p[1] == ':') || p[0] == '\\' || p[0] == '/') slash = NULL;   /* already a full path */
            if (slash) { n = (size_t)(slash - cue_path) + 1; if (n >= cap) return 0; memcpy(out, cue_path, n); }
            if (n + (size_t)(q - p) >= cap) return 0;
            memcpy(out + n, p, (size_t)(q - p)); out[n + (size_t)(q - p)] = 0;
            return 1;
        }
        while (*p && *p != '\n') p++;
    }
    return 0;
}

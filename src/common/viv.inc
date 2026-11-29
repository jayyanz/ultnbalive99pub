/*
 * viv.inc - reads EA BIGF archives (.VIV) held in memory, for the installer and its tests.
 *
 * BIGF layout as NBA Live 99 ships it:
 *   "BIGF", u32 archive size, u32 entry count, u32 header size (all big endian)
 *   per entry: u32 offset, u32 size (big endian), zero-terminated name
 * Entries are stored whole (no compression in the speech banks; the art banks are handled by
 * the readers that need them). Every offset is checked against the buffer, so a damaged or
 * foreign file gives "not found" and never a read past the end.
 * Uses nothing beyond plain C. Included into a .cpp after common/nba99_cxx.h.
 */
#include <stddef.h>

static unsigned int viv_be32(const unsigned char *p)
{
    return (unsigned int)p[0] << 24 | (unsigned int)p[1] << 16 | (unsigned int)p[2] << 8 | p[3];
}

static int viv_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* number of entries, or -1 if the buffer is not a BIGF archive we can read */
static int viv_count(const unsigned char *buf, size_t len)
{
    unsigned int n;
    if (!buf || len < 16 || buf[0] != 'B' || buf[1] != 'I' || buf[2] != 'G' || buf[3] != 'F') return -1;
    n = viv_be32(buf + 8);
    if (n > (len - 16) / 9) return -1;                  /* each entry needs at least 9 bytes */
    return (int)n;
}

/* finds an entry by name, ignoring case. 1 and sets *data and *size if found, 0 if not */
static int viv_find(const unsigned char *buf, size_t len, const char *name,
                    const unsigned char **data, size_t *size)
{
    int n = viv_count(buf, len), i;
    size_t o = 16;
    for (i = 0; i < n; i++) {
        unsigned int off, sz;
        size_t z, k;
        if (o + 9 > len) return 0;
        off = viv_be32(buf + o); sz = viv_be32(buf + o + 4); o += 8;
        for (z = o; z < len && buf[z]; z++) {}
        if (z >= len) return 0;
        for (k = 0; o + k < z && name[k] && viv_lower(buf[o + k]) == viv_lower((unsigned char)name[k]); k++) {}
        if (o + k == z && !name[k]) {
            if (off > len || sz > len - off) return 0;
            *data = buf + off; *size = sz;
            return 1;
        }
        o = z + 1;
    }
    return 0;
}

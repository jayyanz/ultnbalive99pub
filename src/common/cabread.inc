/*
 * cabread.inc - reads files out of a Microsoft Cabinet (MSCF) with MSZIP compression, for the
 * installer and its tests.
 *
 * The NBA Live 2001 demo (nbalive2001demo_english.exe) is EA's stub32i.exe self-extractor with one
 * cabinet appended (at 183,741): one folder, MSZIP, 207 files. MSZIP stores 32 KB blocks, each "CK"
 * and a deflate stream whose back references may reach into the previous block's output. We inflate
 * block by block into a 64 KB window (previous block + current block, common/inflate.inc) and copy
 * out only the wanted files' bytes as they pass, so the 77 MB folder is never held in memory.
 * Single-folder cabinets without reserved fields per block are all we need (others are refused).
 * Needs common/inflate.inc first. Uses malloc/free/memcpy.
 */

typedef struct {
    const char *name;           /* path in the cabinet, '\' separators, case ignored ("\speech\X.FCD") */
    unsigned char *data;        /* filled by cab_extract (malloc'd), NULL if not found */
    size_t size;
    unsigned int off, len;      /* in the uncompressed folder (set by cab_extract) */
} cab_want;

static unsigned int cab_u16(const unsigned char *p) { return (unsigned int)p[0] | (unsigned int)p[1] << 8; }
static unsigned int cab_u32(const unsigned char *p) { return cab_u16(p) | cab_u16(p + 2) << 16; }

static int cab_same(const char *a, const char *b)
{
    while (*a == '\\') a++;
    while (*b == '\\') b++;
    for (; *a && *b; a++, b++) {
        int x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x == '/') x = '\\';
        if (y == '/') y = '\\';
        if (x != y) return 0;
    }
    return !*a && !*b;
}

/* finds the cabinet in a buffer (a plain .cab, or appended to a stub). Offset, or -1 */
static long cab_find(const unsigned char *b, size_t n)
{
    size_t i;
    for (i = 0; i + 36 <= n; i++)
        if (b[i] == 'M' && b[i + 1] == 'S' && b[i + 2] == 'C' && b[i + 3] == 'F' && !cab_u32(b + i + 4) &&
            b[i + 24] == 3 && b[i + 25] == 1 && cab_u32(b + i + 8) <= n - i)
            return (long)i;
    return -1;
}

/* extracts the wanted files. Returns how many were found and read, -1 on a damaged cabinet */
static int cab_extract(const unsigned char *buf, size_t n, cab_want *w, int nw)
{
    long at = cab_find(buf, n);
    const unsigned char *c;
    size_t cn, q;
    unsigned int coff_files, folders, files, flags, data_off, blocks, comp, i, done = 0, end = 0;
    unsigned char *win = NULL;
    size_t prev = 0;
    int found = 0, k;
    if (at < 0) return -1;
    c = buf + at; cn = cab_u32(buf + at + 8);
    coff_files = cab_u32(c + 16); folders = cab_u16(c + 26); files = cab_u16(c + 28); flags = cab_u16(c + 30);
    if (folders != 1 || (flags & 4) || cn < 44) return -1;       /* one folder, no reserved fields */
    data_off = cab_u32(c + 36); blocks = cab_u16(c + 40); comp = cab_u16(c + 42) & 15;
    if (comp != 1 || data_off > cn) return -1;                    /* MSZIP */
    for (k = 0; k < nw; k++) { w[k].data = NULL; w[k].size = 0; }
    /* file table */
    for (q = coff_files, i = 0; i < files; i++) {
        size_t z;
        if (q + 16 > cn) return -1;
        for (z = q + 16; z < cn && c[z]; z++) {}
        if (z >= cn) return -1;
        for (k = 0; k < nw; k++)
            if (!w[k].data && cab_same((const char *)c + q + 16, w[k].name)) {
                w[k].len = cab_u32(c + q); w[k].off = cab_u32(c + q + 4);
                w[k].data = (unsigned char *)malloc(w[k].len + 1);
                if (!w[k].data) return -1;
                if (w[k].off + w[k].len > end) end = w[k].off + w[k].len;
                found++;
            }
        q = z + 1;
    }
    if (!found) return 0;
    /* the folder, block by block, as far as the last wanted byte */
    win = (unsigned char *)malloc(65536);
    if (!win) return -1;
    for (q = data_off, i = 0; i < blocks && done < end; i++) {
        unsigned int cb, ucb;
        size_t got;
        if (q + 8 > cn) break;
        cb = cab_u16(c + q + 4); ucb = cab_u16(c + q + 6); q += 8;
        if (cb < 2 || q + cb > cn || c[q] != 'C' || c[q + 1] != 'K' || ucb > 32768) break;
        got = inf_raw(c + q + 2, cb - 2, win, prev + ucb, prev, NULL);
        if (got != prev + ucb) break;
        for (k = 0; k < nw; k++) {
            unsigned int a, b2;
            if (!w[k].data) continue;
            a = w[k].off > done ? w[k].off : done;
            b2 = w[k].off + w[k].len < done + ucb ? w[k].off + w[k].len : done + ucb;
            if (a < b2) memcpy(w[k].data + (a - w[k].off), win + prev + (a - done), b2 - a);
        }
        done += ucb; q += cb;
        /* keep the last 32 KB as history */
        if (prev + ucb > 32768) { memmove(win, win + prev + ucb - 32768, 32768); prev = 32768; }
        else prev += ucb;
    }
    free(win);
    if (done < end) { for (k = 0; k < nw; k++) { free(w[k].data); w[k].data = NULL; } return -1; }
    for (k = 0; k < nw; k++) if (w[k].data) w[k].size = w[k].len;
    return found;
}

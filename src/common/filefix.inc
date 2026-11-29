/*
 * filefix.inc - writes loose game files made from entries of the user's own EA archives.
 *
 * Used by the installer (and its test) for the speech name fixes (speechfix.inc) and for
 * Jordan's files built from the game's own parts (jordanbase.inc). Each fix names an archive
 * (path from the game folder), the entry in it, the file to write (path from the game folder),
 * and the size and SHA-256 of the entry we expect on the user's disc, so nothing of EA's is in
 * our code: a different or damaged entry is reported and nothing is written.
 *
 * How the entry becomes the file (xf):
 *   FF_COPY  byte for byte
 *   FF_FACE  a Create Player face (192x96, 8-bit, 32-bit B,G,R,A palette, 0x2A) rewritten in the
 *            form of every player face in PLRDATA.VIV (image "face", 24-bit R,G,B palette 0x24
 *            with count 255 and 256 entries, 19,256 bytes; as the game's own 0DEFFACE.FSH)
 * What happens to a file already there (policy):
 *   FF_KEEP_OTHER  the same bytes: left alone; anything else: never overwritten (it may be the
 *                  user's own file)
 *   FF_OURS        the same bytes: left alone; anything else: replaced (the file is ours, for
 *                  example a Jordan file from an earlier install, rebuilt by a repair)
 * Needs common/viv.inc and common/sha256.inc included first. Uses memcpy/memcmp only.
 */

enum { FF_COPY = 0, FF_FACE = 1 };
enum { FF_KEEP_OTHER = 0, FF_OURS = 1 };
enum { FF_ERROR = -1, FF_REFUSED = 0, FF_UNCHANGED = 1, FF_WRITE = 2 };
#define FF_FACE_SIZE 19256u
#define FF_MAXOUT 65536u                 /* the largest file a fix may make */

typedef struct {
    const char *archive;    /* from the game folder, '\' separators */
    const char *entry;      /* entry name in the archive (case ignored) */
    const char *target;     /* file to write, from the game folder */
    size_t size;            /* expected entry size */
    const char *sha256;     /* expected entry SHA-256, lower-case hex */
    int xf, policy;
} filefix_t;

static int ff_hash_is(const unsigned char *p, size_t n, const char *sha)
{
    s256_ctx c;
    char hex[65];
    s256_init(&c); s256_update(&c, p, n); s256_final(&c, hex);
    return memcmp(hex, sha, 64) == 0;
}

static void ff_le32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

/* Create Player face to player face form. 1 on success (out gets FF_FACE_SIZE bytes) */
static int ff_face(const unsigned char *in, size_t n, unsigned char *out)
{
    unsigned int img, nxt, pal, i;
    if (n < 16 + 8 || memcmp(in, "SHPI", 4) || in[8] != 1 || in[9] || in[10] || in[11]) return 0;
    img = (unsigned int)in[20] | (unsigned int)in[21] << 8 | (unsigned int)in[22] << 16 | (unsigned int)in[23] << 24;
    if (img > n || n - img < 16 + 192 * 96 + 16 + 1024) return 0;
    nxt = (unsigned int)in[img + 1] | (unsigned int)in[img + 2] << 8 | (unsigned int)in[img + 3] << 16;
    if (in[img] != 0x7B || in[img + 4] != 192 || in[img + 5] || in[img + 6] != 96 || in[img + 7] || nxt != 16 + 192 * 96) return 0;
    pal = img + nxt;
    if (in[pal] != 0x2A || in[pal + 4] != 0 || in[pal + 5] != 1 || n - pal < 16 + 1024) return 0;
    for (i = 0; i < 192 * 96; i++) if (in[img + 16 + i] == 255) return 0;   /* the 0x24 form holds 255 colours */
    /* file header: SHPI, size, one image, GIMX, directory entry "face" at 24 */
    memcpy(out, "SHPI", 4); ff_le32(out + 4, FF_FACE_SIZE); ff_le32(out + 8, 1); memcpy(out + 12, "GIMX", 4);
    memcpy(out + 16, "face", 4); ff_le32(out + 20, 24);
    /* image block: type 0x7B, next 18,448, 192x96, no centre or position, then the indices */
    memcpy(out + 24, in + img, 16);
    memcpy(out + 40, in + img + 16, 192 * 96);
    /* palette block: type 0x24, last block, width 255, height 1, 255 in the first field */
    memset(out + 18472, 0, 16);
    out[18472] = 0x24; out[18476] = 255; out[18478] = 1; out[18480] = 255;
    for (i = 0; i < 256; i++) {
        const unsigned char *s = in + pal + 16 + 4 * i;
        out[18488 + 3 * i] = s[2]; out[18489 + 3 * i] = s[1]; out[18490 + 3 * i] = s[0];
    }
    return 1;
}

/*
 * Decides one fix. arch, arch_len: the whole archive named by f->archive. existing, existing_len:
 * the current target file, or NULL if there is none. out: a buffer of FF_MAXOUT bytes. On
 * FF_WRITE, *out_len bytes of out are to be written. why gets a short reason for the log.
 */
static int ff_plan(const filefix_t *f, const unsigned char *arch, size_t arch_len,
                   const unsigned char *existing, size_t existing_len,
                   unsigned char *out, size_t *out_len, const char **why)
{
    const unsigned char *p;
    size_t n;
    *out_len = 0;
    if (viv_count(arch, arch_len) < 0) { *why = "archive missing or not a VIV archive"; return FF_ERROR; }
    if (!viv_find(arch, arch_len, f->entry, &p, &n)) { *why = "entry not in the archive"; return FF_ERROR; }
    if (n != f->size || !ff_hash_is(p, n, f->sha256)) { *why = "entry does not match the disc version"; return FF_ERROR; }
    if (f->xf == FF_FACE) {
        if (!ff_face(p, n, out)) { *why = "face is not in the expected form"; return FF_ERROR; }
        n = FF_FACE_SIZE;
    } else {
        if (n > FF_MAXOUT) { *why = "entry too large"; return FF_ERROR; }
        memcpy(out, p, n);
    }
    if (existing && existing_len == n && !memcmp(existing, out, n)) { *why = "already in place"; return FF_UNCHANGED; }
    if (existing && f->policy == FF_KEEP_OTHER) { *why = "a different file is already there, left as it is"; return FF_REFUSED; }
    *out_len = n; *why = existing ? "replaced" : "written";
    return FF_WRITE;
}

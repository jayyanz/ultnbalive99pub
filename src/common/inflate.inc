/*
 * inflate.inc - our own deflate decoder (RFC 1951), for the installer and its tests.
 *
 * Reads raw deflate data (as stored in zip entries and, block by block, in MSZIP cabinets) from
 * a memory buffer into a memory buffer of known size. Every read and write is bounds-checked: a
 * damaged stream gives an error, never a read or write outside the buffers. Plain C, no library
 * calls. Checked in the cloud test against zlib on the user's v1.1 patch and on generated data.
 *
 * The output buffer may already hold earlier data (inf_raw's out_pos): back references may reach
 * into it, which is how MSZIP carries history from one 32 KB block to the next.
 */

typedef struct {
    const unsigned char *in;
    size_t in_len, in_pos;
    unsigned int bits, nbits;
    unsigned char *out;
    size_t out_len, out_pos;
    int err;
} inf_state;

typedef struct {
    unsigned short count[16];       /* codes of each length */
    unsigned short symbol[320];     /* symbols in code order */
} inf_huff;

static int inf_bits(inf_state *s, unsigned int n)
{
    unsigned int v;
    while (s->nbits < n) {
        if (s->in_pos >= s->in_len) { s->err = 1; return 0; }
        s->bits |= (unsigned int)s->in[s->in_pos++] << s->nbits;
        s->nbits += 8;
    }
    v = s->bits & ((1u << n) - 1);
    s->bits >>= n; s->nbits -= n;
    return (int)v;
}

/* builds a canonical code; 0 if the lengths over-subscribe the code */
static int inf_build(inf_huff *h, const unsigned char *len, int n)
{
    unsigned short offs[16];
    int i, left = 1;
    for (i = 0; i < 16; i++) h->count[i] = 0;
    for (i = 0; i < n; i++) h->count[len[i]]++;
    if (h->count[0] == n) return 1;                 /* no codes: allowed, decoding one fails */
    for (i = 1; i < 16; i++) { left <<= 1; left -= h->count[i]; if (left < 0) return 0; }
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = (unsigned short)(offs[i] + h->count[i]);
    for (i = 0; i < n; i++) if (len[i]) h->symbol[offs[len[i]]++] = (unsigned short)i;
    return 1;
}

static int inf_decode(inf_state *s, const inf_huff *h)
{
    int code = 0, first = 0, index = 0, len;
    for (len = 1; len < 16; len++) {
        code |= inf_bits(s, 1);
        if (s->err) return -1;
        if (code - h->count[len] < first) return h->symbol[index + (code - first)];
        index += h->count[len]; first += h->count[len]; first <<= 1; code <<= 1;
    }
    s->err = 1;
    return -1;
}

static const unsigned short k_inf_lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const unsigned char k_inf_lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const unsigned short k_inf_dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const unsigned char k_inf_dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

static int inf_codes(inf_state *s, const inf_huff *lit, const inf_huff *dist)
{
    for (;;) {
        int sym = inf_decode(s, lit);
        if (sym < 0) return 0;
        if (sym < 256) {
            if (s->out_pos >= s->out_len) return 0;
            s->out[s->out_pos++] = (unsigned char)sym;
        } else if (sym == 256) {
            return 1;
        } else {
            size_t len, d;
            sym -= 257;
            if (sym >= 29) return 0;
            len = k_inf_lbase[sym] + (size_t)inf_bits(s, k_inf_lext[sym]);
            sym = inf_decode(s, dist);
            if (sym < 0 || sym >= 30) return 0;
            d = k_inf_dbase[sym] + (size_t)inf_bits(s, k_inf_dext[sym]);
            if (s->err || d > s->out_pos || len > s->out_len - s->out_pos) return 0;
            while (len--) { s->out[s->out_pos] = s->out[s->out_pos - d]; s->out_pos++; }
        }
    }
}

static int inf_fixed(inf_state *s)
{
    static inf_huff lit, dist;
    static int built = 0;
    if (!built) {
        unsigned char l[288];
        int i;
        for (i = 0; i < 144; i++) l[i] = 8;
        for (; i < 256; i++) l[i] = 9;
        for (; i < 280; i++) l[i] = 7;
        for (; i < 288; i++) l[i] = 8;
        inf_build(&lit, l, 288);
        for (i = 0; i < 30; i++) l[i] = 5;
        inf_build(&dist, l, 30);
        built = 1;
    }
    return inf_codes(s, &lit, &dist);
}

static int inf_dynamic(inf_state *s)
{
    static const unsigned char order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    unsigned char len[320];
    inf_huff lc, lit, dist;
    int nlen, ndist, ncode, i, idx;
    nlen = inf_bits(s, 5) + 257; ndist = inf_bits(s, 5) + 1; ncode = inf_bits(s, 4) + 4;
    if (s->err || nlen > 286 || ndist > 30) return 0;
    for (i = 0; i < 19; i++) len[order[i]] = i < ncode ? (unsigned char)inf_bits(s, 3) : 0;
    if (s->err || !inf_build(&lc, len, 19)) return 0;
    for (idx = 0; idx < nlen + ndist;) {
        int sym = inf_decode(s, &lc), rep, v = 0;
        if (sym < 0) return 0;
        if (sym < 16) { len[idx++] = (unsigned char)sym; continue; }
        if (sym == 16) { if (idx == 0) return 0; v = len[idx - 1]; rep = 3 + inf_bits(s, 2); }
        else if (sym == 17) rep = 3 + inf_bits(s, 3);
        else rep = 11 + inf_bits(s, 7);
        if (s->err || idx + rep > nlen + ndist) return 0;
        while (rep--) len[idx++] = (unsigned char)v;
    }
    if (len[256] == 0) return 0;
    if (!inf_build(&lit, len, nlen) || !inf_build(&dist, len + nlen, ndist)) return 0;
    return inf_codes(s, &lit, &dist);
}

/*
 * Inflates in[0..in_len) into out, starting at out[out_pos] (earlier bytes are history) and
 * stopping after the final block. Returns the new out_pos, or (size_t)-1 on a damaged stream or
 * if the output does not fit in out_len. *used, if given, gets the input bytes consumed.
 */
static size_t inf_raw(const unsigned char *in, size_t in_len, unsigned char *out, size_t out_len,
                      size_t out_pos, size_t *used)
{
    inf_state s;
    int last;
    s.in = in; s.in_len = in_len; s.in_pos = 0; s.bits = 0; s.nbits = 0;
    s.out = out; s.out_len = out_len; s.out_pos = out_pos; s.err = 0;
    do {
        int type;
        last = inf_bits(&s, 1); type = inf_bits(&s, 2);
        if (s.err) return (size_t)-1;
        if (type == 0) {
            size_t n, nc;
            s.bits = 0; s.nbits = 0;                    /* to the byte boundary */
            if (s.in_len - s.in_pos < 4) return (size_t)-1;
            n = (size_t)s.in[s.in_pos] | (size_t)s.in[s.in_pos + 1] << 8;
            nc = (size_t)s.in[s.in_pos + 2] | (size_t)s.in[s.in_pos + 3] << 8;
            s.in_pos += 4;
            if (n != (~nc & 0xFFFF) || n > s.in_len - s.in_pos || n > s.out_len - s.out_pos) return (size_t)-1;
            while (n--) s.out[s.out_pos++] = s.in[s.in_pos++];
        } else if (type == 1) {
            if (!inf_fixed(&s)) return (size_t)-1;
        } else if (type == 2) {
            if (!inf_dynamic(&s)) return (size_t)-1;
        } else {
            return (size_t)-1;
        }
        if (s.err) return (size_t)-1;
    } while (!last);
    if (used) *used = s.in_pos;
    return s.out_pos;
}

/* CRC-32 (zip, zlib polynomial), for checking unpacked entries */
static unsigned int inf_crc32(unsigned int crc, const unsigned char *p, size_t n)
{
    static unsigned int table[256];
    static int built = 0;
    if (!built) {
        unsigned int i, k, c;
        for (i = 0; i < 256; i++) { c = i; for (k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        built = 1;
    }
    crc = ~crc;
    while (n--) crc = table[(crc ^ *p++) & 255] ^ (crc >> 8);
    return ~crc;
}

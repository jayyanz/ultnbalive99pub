/*
 * jordan2000.inc - Jordan's art from the user's NBA Live 2000 demo, for the installer and its tests.
 *
 * The demo (NBADEMOG.EXE, a self-extracting zip) holds demo\Art\INGAME\PLAYERS\plrdata.viv, a BIGF
 * archive whose entries are RefPack compressed. This file turns its entries into NBA Live 99 files;
 * nothing of EA's is in it, only the layouts.
 *
 * Portrait (j2k_portrait): the demo's 1MIJORDA.fsh is one 140x140 8-bit image (0x7B) with a 32-bit
 * B,G,R,A palette (0x2A) whose alpha is 0 or 255. NBA Live 99's portraits (all 440 in PLRDATA.VIV)
 * are 142x139 8-bit with a 24-bit R,G,B palette (0x24) on black, 20,568 bytes, image tag "0000",
 * and framed closer: the head touches the top edge (median first row 1) and the face is about 83
 * pixels wide (Randy Brown 84), against 66 in the demo's picture. So the palette is put over black
 * (each colour times its alpha), and the picture is zoomed 1.26 times from (11.0, 6.2) in the demo
 * picture (29 Nov 2026: framed like Randy Brown's), bilinear, each pixel then taking the
 * nearest colour of that same palette (no new colours).
 * Needs common/refpack.inc first.
 */

#include <math.h>
#define J2K_PORTRAIT_SIZE 20568u
#define J2K_PORT_ZOOM 1.26          /* demo picture to 99's framing */
#define J2K_PORT_X 11.0             /* top left of the window in the demo picture */
#define J2K_PORT_Y 6.2

static int j2k_clamp(int v, int hi) { return v < 0 ? 0 : v > hi ? hi : v; }

static unsigned int j2k_le(const unsigned char *p, int n) { unsigned int v = 0; while (n--) v = v << 8 | p[n]; return v; }

/* fsh: the demo entry (RefPack or plain). out: J2K_PORTRAIT_SIZE bytes. 1 if good */
static int j2k_portrait(const unsigned char *fsh, size_t fn, unsigned char *out)
{
    unsigned char *u = NULL;
    const unsigned char *b = fsh, *px, *pal;
    size_t n = fn;
    unsigned int img, nxt, pal_off, i;
    int x, y;
    int ok = 0;
    if (rp_is(fsh, fn)) { if (!rp_unpack(fsh, fn, &u, &n)) return 0; b = u; }
    if (n < 24 || memcmp(b, "SHPI", 4) || j2k_le(b + 8, 4) != 1) goto done;
    img = j2k_le(b + 20, 4);
    if (img > n || n - img < 16 + 140 * 140 + 16 + 1024) goto done;
    nxt = j2k_le(b + img + 1, 3);
    if (b[img] != 0x7B || j2k_le(b + img + 4, 2) != 140 || j2k_le(b + img + 6, 2) != 140 || nxt < 16 + 140 * 140) goto done;
    pal_off = img + nxt;
    if (pal_off > n || n - pal_off < 16 + 1024 || b[pal_off] != 0x2A || j2k_le(b + pal_off + 4, 2) != 256) goto done;
    px = b + img + 16; pal = b + pal_off + 16;
    memset(out, 0, J2K_PORTRAIT_SIZE);
    memcpy(out, "SHPI", 4); ff_le32(out + 4, J2K_PORTRAIT_SIZE); ff_le32(out + 8, 1); memcpy(out + 12, "GIMX", 4);
    memcpy(out + 16, "0000", 4); ff_le32(out + 20, 24);
    out[24] = 0x7B; out[25] = (unsigned char)(19760 & 255); out[26] = (unsigned char)(19760 >> 8);
    out[28] = 142; out[30] = 139;
    /* palette over black */
    for (i = 0; i < 256; i++) {
        unsigned int a = pal[4 * i + 3], r = pal[4 * i + 2] * a / 255, g = pal[4 * i + 1] * a / 255, bl = pal[4 * i] * a / 255;
        out[19800 + 3 * i] = (unsigned char)r; out[19801 + 3 * i] = (unsigned char)g; out[19802 + 3 * i] = (unsigned char)bl;
    }
    out[19784] = 0x24; out[19789] = 1; out[19790] = 1; out[19793] = 1;   /* 256 x 1, 256 colours */
    for (y = 0; y < 139; y++)
        for (x = 0; x < 142; x++) {
            double sx = J2K_PORT_X + (x + 0.5) / J2K_PORT_ZOOM - 0.5, sy = J2K_PORT_Y + (y + 0.5) / J2K_PORT_ZOOM - 0.5;
            int x0 = (int)floor(sx), y0 = (int)floor(sy), k, c;
            double fx = sx - x0, fy = sy - y0, col[3], bd = 1e30;
            const unsigned char *q00 = out + 19800 + 3 * px[j2k_clamp(y0, 139) * 140 + j2k_clamp(x0, 139)];
            const unsigned char *q10 = out + 19800 + 3 * px[j2k_clamp(y0, 139) * 140 + j2k_clamp(x0 + 1, 139)];
            const unsigned char *q01 = out + 19800 + 3 * px[j2k_clamp(y0 + 1, 139) * 140 + j2k_clamp(x0, 139)];
            const unsigned char *q11 = out + 19800 + 3 * px[j2k_clamp(y0 + 1, 139) * 140 + j2k_clamp(x0 + 1, 139)];
            for (c = 0; c < 3; c++)
                col[c] = q00[c] * (1 - fx) * (1 - fy) + q10[c] * fx * (1 - fy) + q01[c] * (1 - fx) * fy + q11[c] * fx * fy;
            for (k = 0; k < 256; k++) {
                const unsigned char *pc = out + 19800 + 3 * k;
                double d = (pc[0] - col[0]) * (pc[0] - col[0]) + (pc[1] - col[1]) * (pc[1] - col[1]) + (pc[2] - col[2]) * (pc[2] - col[2]);
                if (d < bd) { bd = d; out[40 + y * 142 + x] = (unsigned char)k; }
            }
        }
    ok = 1;
done:
    free(u);
    return ok;
}

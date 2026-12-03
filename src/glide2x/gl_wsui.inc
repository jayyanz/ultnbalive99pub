/*
 * 0.7.0 RC 2 widescreen menu pieces (included by gl_d3d.cpp):
 *   - the menus' bottom bar beyond the 4:3 area is built from the bar's own picture
 *     (ART\FRONTEND\FOREGRND\MISC\1BOTTOM.FSH, 640x45): its columns 0 to 110 repeat without a join
 *     (column 111 is column 0 again), so the left side continues it backwards and the right side
 *     carries on from the column that follows the bar's last column best;
 *   - the menu cursor may leave the 4:3 area: while the pointer is beside it, the game skips its own
 *     cursor (nba99core thunks on mouse_draw) and we draw the same picture
 *     (ART\FRONTEND\FOREGRND\MISC\NBAMOUSE.FSH) where the pointer is.
 * Both pictures are read from the player's own game folder at run time; nothing of EA's is shipped.
 * Without them (or if the game's picture does not match) the old behaviour stays.
 */

/* a whole file of the game folder (the folder of NBAWIN.EXE), or NULL; free() the result */
static uint8_t *wsui_read(const char *rel, long *len)
{
    char path[MAX_PATH], *s;
    HANDLE f;
    DWORD n = 0, sz;
    uint8_t *d;
    if (!GetModuleFileNameA(NULL, path, sizeof path)) return NULL;
    s = strrchr(path, '\\');
    if (!s || (size_t)(s + 1 - path) + strlen(rel) + 1 > sizeof path) return NULL;
    strcpy(s + 1, rel);
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    sz = GetFileSize(f, NULL);
    d = sz != INVALID_FILE_SIZE && sz > 16 && sz < (1u << 24) ? (uint8_t *)malloc(sz) : NULL;
    if (d && (!ReadFile(f, d, sz, &n, NULL) || n != sz)) { free(d); d = NULL; }
    CloseHandle(f);
    if (d) *len = (long)sz;
    return d;
}

/* the first shape of an EA shape file: 8-bit pixels with a 256-colour palette attached;
   fills RGBA (B,G,R,A order of the palette made into R,G,B,A), returns 1 if it is one */
static int wsui_shape(const uint8_t *d, long n, int *w, int *h, int *hx, int *hy, const uint8_t **px, uint32_t *pal)
{
    uint32_t off, size, i;
    int ent;
    const uint8_t *p;
    if (n < 24 || memcmp(d, "SHPI", 4)) return 0;
    memcpy(&off, d + 20, 4);
    if (off + 16 > (uint32_t)n || d[off] != 0x7B) return 0;
    size = d[off + 1] | (d[off + 2] << 8) | (d[off + 3] << 16);
    *w = d[off + 4] | (d[off + 5] << 8); *h = d[off + 6] | (d[off + 7] << 8);
    *hx = d[off + 8] | (d[off + 9] << 8); *hy = d[off + 10] | (d[off + 11] << 8);
    if (*w <= 0 || *h <= 0 || *w > 1024 || *h > 256 || size < 16u + (uint32_t)(*w * *h) || off + size + 16 > (uint32_t)n) return 0;
    *px = d + off + 16;
    p = d + off + size;
    ent = p[0] == 0x2A ? 4 : (p[0] == 0x24 || p[0] == 0x22) ? 3 : 0;
    if (!ent || off + size + 16 + 256u * ent > (uint32_t)n) return 0;
    for (i = 0; i < 256; i++) {
        const uint8_t *e = p + 16 + i * ent;
        uint32_t r, g, b, a;
        if (ent == 4) { b = e[0]; g = e[1]; r = e[2]; a = e[3]; }
        else { r = e[0]; g = e[1]; b = e[2]; a = 255; if (p[0] == 0x22) { r = r * 255 / 63; g = g * 255 / 63; b = b * 255 / 63; } }
        pal[i] = r | (g << 8) | (b << 16) | (a << 24);
    }
    return 1;
}

/* ---- the bottom bar ---- */
#define BT_W 111
static ID3D11Texture2D *bt_tex;
static ID3D11ShaderResourceView *bt_srv;
static uint16_t bt_px[FB_H - 435][BT_W];
static int bt_state;   /* 0 = not tried, 1 = picture read, 2 = it matches the game's bar (use it), -1 = none */
static int bt_start;   /* the right side's first column */

static void bt_load(void)
{
    long n = 0;
    uint8_t *d = wsui_read("ART\\FRONTEND\\FOREGRND\\MISC\\1BOTTOM.FSH", &n);
    const uint8_t *px;
    uint32_t pal[256];
    uint16_t c639[FB_H - 435];
    int w, h, hx, hy, x, y, best = -1;
    bt_state = -1;
    if (!d) { glog("widescreen: 1BOTTOM.FSH not found; the menu bar is stretched at the sides"); return; }
    if (wsui_shape(d, n, &w, &h, &hx, &hy, &px, pal) && w == FB_W && h == FB_H - 435) {
        for (y = 0; y < h; y++) {
            for (x = 0; x < BT_W; x++) {
                uint32_t c = pal[px[y * w + x]];
                bt_px[y][x] = (uint16_t)(((c & 0xF8) << 8) | ((c >> 5) & 0x7E0) | ((c >> 19) & 0x1F));
            }
            {   uint32_t c = pal[px[y * w + FB_W - 1]];
                c639[y] = (uint16_t)(((c & 0xF8) << 8) | ((c >> 5) & 0x7E0) | ((c >> 19) & 0x1F)); }
        }
        for (x = 1; x < BT_W; x++) {   /* the column after which x follows best as the bar's next */
            int s = 0;
            for (y = 0; y < h; y++) {
                uint16_t a = bt_px[y][x - 1], b = c639[y];
                s += abs((a >> 11) - (b >> 11)) + abs(((a >> 5) & 63) - ((b >> 5) & 63)) + abs((a & 31) - (b & 31));
            }
            if (best < 0 || s < best) { best = s; bt_start = x; }
        }
        make_tex2d(BT_W, h, DXGI_FORMAT_R16_UINT, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &bt_tex, &bt_srv, NULL);
        if (bt_tex) {
            ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)bt_tex, 0, NULL, bt_px, BT_W * 2, 0);
            bt_state = 1;
        }
    }
    free(d);
    if (bt_state != 1) glog("widescreen: 1BOTTOM.FSH not as expected; the menu bar is stretched at the sides");
}

/* the game's bar (rows 435 to 479 of its picture) against ours, at its bare left edge */
static void bt_match(const uint16_t *s)
{
    int y, bad = 0;
    if (bt_state == 0) bt_load();
    if (bt_state != 1) return;
    for (y = 436; y < FB_H; y++) {
        uint16_t a = s[y * FB_W] & ~0x0821, b = bt_px[y - 435][0] & ~0x0821;   /* without the menu layer's low-bit marks */
        if (a != b) bad++;
    }
    if (bad <= 2) { bt_state = 2; glog("widescreen: menu bar built from 1BOTTOM.FSH at the sides (right side from column %d)", bt_start); }
    else if (NBA99_DEBUG) {
        static int n;
        if (n++ < 3) glog("widescreen: the bar's left column differs from 1BOTTOM.FSH in %d rows (not used yet)", bad);
    }
}

/* ---- the menu cursor beside the 4:3 area ---- */
static ID3D11Texture2D *cu_tex;
static ID3D11ShaderResourceView *cu_srv;
static ID3D11BlendState *cu_bs;
static int cu_state, cu_w, cu_h, cu_hx, cu_hy;

static void cu_load(void)
{
    long n = 0;
    uint8_t *d = wsui_read("ART\\FRONTEND\\FOREGRND\\MISC\\NBAMOUSE.FSH", &n);
    const uint8_t *px;
    uint32_t pal[256], *rgba;
    int i;
    cu_state = -1;
    if (!d) { glog("widescreen: NBAMOUSE.FSH not found; the menu cursor stays in the 4:3 area"); return; }
    if (wsui_shape(d, n, &cu_w, &cu_h, &cu_hx, &cu_hy, &px, pal) && cu_w <= 64 && cu_h <= 64 &&
        (rgba = (uint32_t *)malloc((size_t)cu_w * cu_h * 4)) != NULL) {
        D3D11_BLEND_DESC bd;
        for (i = 0; i < cu_w * cu_h; i++) rgba[i] = pal[px[i]];
        make_tex2d(cu_w, cu_h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DEFAULT, 0, &cu_tex, &cu_srv, NULL);
        if (cu_tex) ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)cu_tex, 0, NULL, rgba, cu_w * 4, 0);
        free(rgba);
        memset(&bd, 0, sizeof bd);
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        ID3D11Device_CreateBlendState(dev, &bd, &cu_bs);
        if (cu_srv && cu_bs && ps_overlay) cu_state = 1;
    }
    free(d);
    if (cu_state == 1) glog("widescreen: the menu cursor can leave the 4:3 area (NBAMOUSE.FSH, %dx%d)", cu_w, cu_h);
    else glog("widescreen: NBAMOUSE.FSH not as expected; the menu cursor stays in the 4:3 area");
}

/* 0.7.1: the pointer moved into the whole shown picture (where the cursor beside the 4:3 area is drawn) */
static void cu_clamp(POINT *p)
{
    int m = 4 * G.pic_w / FB_W;
    if (p->x < G.wv_x) p->x = G.wv_x;
    if (p->x > G.wv_x + G.wv_w - 1 - m) p->x = G.wv_x + G.wv_w - 1 - m;
    if (p->y < G.wv_y) p->y = G.wv_y;
    if (p->y > G.wv_y + G.wv_h - 1 - m) p->y = G.wv_y + G.wv_h - 1 - m;
}

/* at the swap: may the cursor leave the 4:3 area, is it beside it, and draw it there */
static void cursor_side(int idx)
{
    nba99_stats *st = core_stats();
    const uint8_t *blk, *shape;
    POINT p;
    int free_ = 0, out = 0;
    p.x = p.y = -1;
    if (!st) return;
    int rep = 0;
    if (G.ws_on && G.c43_x > 0 && st->cur_addr && (G.rep || !st->match_3d) && G.wv_w > 0 && G.pic_w > 0) {
        blk = (const uint8_t *)(uintptr_t)st->cur_addr;
        if (cu_state == 0) cu_load();
        if (cu_state == 1 && !IsBadReadPtr(blk, 16) && blk[0]) {
            memcpy(&shape, blk + 12, 4);
            free_ = shape && !IsBadReadPtr(shape, 8) && shape[0] == 0x7B &&
                    (shape[4] | (shape[5] << 8)) == cu_w && (shape[6] | (shape[7] << 8)) == cu_h;
        }
    }
    if (free_ && G.rep) {
        /* RC 4: the instant replay screen: the game's cursor is part of its picture, and the strips between the
           replay buttons are tiled from it (D5), so the cursor showed again in every tile.
           Ours is drawn at the pointer everywhere on that screen; the mouse map there already covers the width,
           so the game keeps its own clamp (cur_free 0). */
        rep = 1;
        out = win_cursor_client(&p) && p.x >= G.wv_x && p.x < G.wv_x + G.wv_w;
        free_ = 0;
    } else if (free_ && win_cursor_client(&p)) {
        /* 0.7.1: a pointer beyond the whole shown picture (the bars beside a CRT-filtered or capped picture)
           counts as at its edge: the cursor stays there instead of going back to the game's, clamped at the
           4:3 edge (1920x1080 with CRT auto: picture 106..1814 of 1920). At the right and bottom it stops 4 game
           pixels short of the edge, as the game's own clamp (636, 476) does, so a part of it stays in view */
        cu_clamp(&p);
        out = p.x < G.pic_x || p.x + (cu_w - cu_hx) * G.pic_w / FB_W > G.pic_x + G.pic_w;   /* or the game's would be cut */
    }
    (void)rep;
#if NBA99_DEBUG
    {   /* RC 4 mouse check: the game's own cursor against the pointer, in menus. The game follows a moving
           pointer a frame or more late, so only a pointer held still is checked: once it has not moved for
           300 ms, the game's position must be within 2 game pixels of the pointer's. Each still spot is
           logged once, right or wrong. */
        static POINT lastp; static DWORD since; static int done;
        static int nok, nbad;
        const uint8_t *b = st->cur_addr && !IsBadReadPtr((const void *)(uintptr_t)st->cur_addr, 16) ? (const uint8_t *)(uintptr_t)st->cur_addr : NULL;
        POINT q;
        if (b && b[0] && !st->match_3d && G.ws_on && win_cursor_client(&q)) {
            if (q.x != lastp.x || q.y != lastp.y) { lastp = q; since = GetTickCount(); done = 0; }
            else if (!done && GetTickCount() - since >= 300) {
                long gx = *(const long *)(b + 4), gy = *(const long *)(b + 8);
                int ex, ey, d, sx, sy, cx, cy, ds;
                win_map_client(q.x, q.y, &ex, &ey);
                d = abs((int)gx - ex) + abs((int)gy - ey);
                /* 0.7.1: also where the cursor is seen: ours at the pointer when out, else the game's position in
                   the picture; it must match the pointer, moved into the shown picture */
                if (out) {   /* ours: at the pointer, moved into the shown picture */
                    POINT c = q;
                    cu_clamp(&c);
                    cx = c.x; cy = c.y;
                } else {     /* the game's: at the pointer, moved into the game's picture */
                    cx = q.x < G.pic_x ? G.pic_x : q.x > G.pic_x + G.pic_w - 1 ? G.pic_x + G.pic_w - 1 : q.x;
                    cy = q.y < G.pic_y ? G.pic_y : q.y > G.pic_y + G.pic_h - 1 ? G.pic_y + G.pic_h - 1 : q.y;
                }
                if (out || G.rep) { sx = p.x; sy = p.y; }
                else { sx = G.pic_x + (int)(gx * G.pic_w / FB_W); sy = G.pic_y + (int)(gy * G.pic_h / FB_H); }
                ds = abs(sx - cx) + abs(sy - cy);
                if (G.rep) ds = 0;   /* the replay screen's own layout: the game check above covers it */
                done = 1;
                if (d > 2 || ds > 2 * G.pic_w / FB_W + 2) nbad++; else nok++;
                if (d > 2 || ds > 2 * G.pic_w / FB_W + 2 || nok + nbad <= 400)
                    glog("mouse check: pointer %ld,%ld held, game at %ld,%ld, expected %d,%d; seen at %d,%d, expected %d,%d (%s): %s (%d right, %d wrong so far)%s",
                         (long)q.x, (long)q.y, gx, gy, ex, ey, sx, sy, cx, cy, out ? "ours" : "the game's",
                         d > 2 || ds > 2 * G.pic_w / FB_W + 2 ? "WRONG" : "right", nok, nbad, G.rep ? ", replay screen" : "");
            }
        }
    }
#endif
    st->cur_free = free_;
    st->cur_out = out;
#if NBA99_DEBUG
    {   /* each change of the cursor state, with what decided it */
        static int last = -1, n;
        int now = free_ | (out << 1);
        if (now != last && n < 40) {
            const uint8_t *b = st->cur_addr && !IsBadReadPtr((const void *)(uintptr_t)st->cur_addr, 16) ? (const uint8_t *)(uintptr_t)st->cur_addr : NULL;
            const uint8_t *sh = NULL;
            if (b) memcpy(&sh, b + 12, 4);
            n++; last = now;
            glog("menu cursor: free %d out %d (shown %d at %ld,%ld, shape %08lx type %02x %dx%d, pointer %ld,%ld, picture %d..%d of %d..%d, match %ld)",
                 free_, out, b ? b[0] : -1, b ? *(const long *)(b + 4) : 0L, b ? *(const long *)(b + 8) : 0L, (unsigned long)(uintptr_t)sh, sh && !IsBadReadPtr(sh, 8) ? sh[0] : 0,
                 sh && !IsBadReadPtr(sh, 8) ? sh[4] | (sh[5] << 8) : 0, sh && !IsBadReadPtr(sh, 8) ? sh[6] | (sh[7] << 8) : 0,
                 (long)p.x, (long)p.y, G.pic_x, G.pic_x + G.pic_w, G.wv_x, G.wv_x + G.wv_w, (long)st->match_3d);
        }
    }
#endif
#if NBA99_DEBUG
    if (out) {   /* the game's own position while the cursor is beside the picture (first 60 changes) */
        static long lx = -99, ly = -99; static int n2;
        const uint8_t *b = (const uint8_t *)(uintptr_t)st->cur_addr;
        long gx = *(const long *)(b + 4), gy = *(const long *)(b + 8);
        if ((gx != lx || gy != ly) && n2 < 60) { n2++; lx = gx; ly = gy; glog("menu cursor out: game at %ld,%ld, pointer %ld,%ld", gx, gy, (long)p.x, (long)p.y); }
    }
#endif
    if (out) {
        float s = (float)G.rt_w / G.wv_w, g = G.sy;   /* target pixels per window pixel, per game pixel */
        int x = (int)floorf((p.x - G.wv_x) * s - cu_hx * g + 0.5f), y = (int)floorf((p.y - G.wv_y) * s - cu_hy * g + 0.5f);
        util_bs = cu_bs;
        util_pass(ps_overlay, tgt_rtv(idx), NULL, x, y, (int)(cu_w * g + 0.5f), (int)(cu_h * g + 0.5f), ds_off, NULL, cu_srv,
                  smp_point, NULL, NULL, NULL, NULL);
        util_bs = NULL;
        mark_drawn();
    }
}

static void wsui_release(void)
{
    REL(bt_srv); REL(bt_tex); REL(cu_srv); REL(cu_tex); REL(cu_bs);
    if (bt_state > 0) bt_state = 0;
    if (cu_state > 0) cu_state = 0;
}

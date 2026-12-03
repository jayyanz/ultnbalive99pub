/* ------------------------------------------------------------------------- */
/* 0.7.1: menu panels moving in from beside the 4:3 area                     */
/* ([glide] FrontEndSlide, on by default; nba99core feslide.inc draws them). */
/*                                                                           */
/* While a front-end transition runs, the core draws the moving panels a     */
/* second and third time into two 640x480 pictures (nba99_stats fs_left:     */
/* what is at game x -640..0, fs_right: what is at 640..1280), each over    */
/* black and over white: the difference gives each pixel's coverage, so     */
/* blended edges keep their colour. After the menu layer has drawn the 4:3 area, */
/* the columns beside it are drawn from them over the wide arena.            */
/* ------------------------------------------------------------------------- */

static ID3D11Texture2D *fs_tex[2];
static ID3D11ShaderResourceView *fs_srv[2];
static ID3D11BlendState *fs_bs;
static int fs_tex_side;
static long fs_n;

static void fs_release(void)
{
    int i;
    for (i = 0; i < 2; i++) { REL(fs_srv[i]); REL(fs_tex[i]); }
    REL(fs_bs);
    fs_tex_side = 0;
}

static int fs_make(int side)
{
    D3D11_BLEND_DESC bd;
    int i;
    if (fs_tex_side == side && fs_tex[0] && fs_tex[1] && fs_bs) return 1;
    for (i = 0; i < 2; i++) { REL(fs_srv[i]); REL(fs_tex[i]); }
    for (i = 0; i < 2; i++)
        make_tex2d(side, FB_H, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC,
                   D3D11_CPU_ACCESS_WRITE, &fs_tex[i], &fs_srv[i], NULL);
    if (!fs_bs) {
        memset(&bd, 0, sizeof bd);
        bd.RenderTarget[0].BlendEnable = TRUE;
        bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
        bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        ID3D11Device_CreateBlendState(dev, &bd, &fs_bs);
    }
    fs_tex_side = side;
    return fs_tex[0] && fs_tex[1] && fs_bs && ps_overlay;
}

/* a pixel drawn over black (b) and over white (w): straight colour and coverage */
static uint32_t fs_pix(uint16_t b, uint16_t w)
{
    int br = ((b >> 11) & 31) * 255 / 31, bg = ((b >> 5) & 63) * 255 / 63, bb = (b & 31) * 255 / 31;
    int wr = ((w >> 11) & 31) * 255 / 31, wg = ((w >> 5) & 63) * 255 / 63, wb = (w & 31) * 255 / 31;
    int a = 255 - ((wr - br) + (wg - bg) + (wb - bb)) / 3;
    if (a <= 8) return 0;
    if (a > 255) a = 255;
    br = br * 255 / a; bg = bg * 255 / a; bb = bb * 255 / a;
    if (br > 255) br = 255;
    if (bg > 255) bg = 255;
    if (bb > 255) bb = 255;
    return ((uint32_t)a << 24) | ((uint32_t)bb << 16) | ((uint32_t)bg << 8) | (uint32_t)br;
}

/* after the menu layer drew the front end's 4:3 area (target idx): the strips beside it */
static void fs_draw(int idx)
{
    D3D11_MAPPED_SUBRESOURCE m;
    nba99_stats *st = core_stats();
    long drawn = 0;
    int side, i, y, x;
    if (!st || !G.cfg_fe_slide) return;
    side = 0;
    if (G.ws_on && G.c43_x > 0 && !G.rep && !st->match_3d) {
        side = (int)(G.c43_x / G.sx43);
        if (side > FB_W) side = FB_W;
        if (side < 8) side = 0;
    }
    st->fs_want = side;
    if (!st->fs_ready) return;
    st->fs_ready = 0;
    if (!side || !st->fs_left || !st->fs_right || !fs_make(side)) return;
    for (i = 0; i < 2; i++) {
        const uint16_t *src = (const uint16_t *)(uintptr_t)(i ? st->fs_right : st->fs_left);
        if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)fs_tex[i], 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
        for (y = 0; y < FB_H; y++) {
            const uint16_t *s = src + y * FB_W + (i ? 0 : FB_W - side), *sw = s + FB_W * FB_H;
            uint32_t *d = (uint32_t *)((uint8_t *)m.pData + y * m.RowPitch);
            for (x = 0; x < side; x++) {
                d[x] = (s[x] == 0 && sw[x] == 0xFFFFu) ? 0 : fs_pix(s[x], sw[x]);
                if (d[x]) drawn++;
            }
        }
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)fs_tex[i], 0);
    }
    fs_n++;
    if (NBA99_DEBUG && (fs_n <= 5 || fs_n % 60 == 0))
        glog("front end slide (%ld): %ld pixels beside the 4:3 area (%d game pixels a side)", fs_n, drawn, side);
    if (!drawn) return;
    {
        int w = (int)(side * G.sx43 + 0.5f);
        util_bs = fs_bs;
        util_pass(ps_overlay, tgt_rtv(idx), NULL, G.c43_x - w, 0, w, G.rt_h, ds_off, NULL, fs_srv[0], smp_point,
                  NULL, NULL, NULL, NULL);
        util_pass(ps_overlay, tgt_rtv(idx), NULL, G.c43_x + G.c43_w, 0, w, G.rt_h, ds_off, NULL, fs_srv[1], smp_point,
                  NULL, NULL, NULL, NULL);
        util_bs = NULL;
        mark_drawn();
    }
}

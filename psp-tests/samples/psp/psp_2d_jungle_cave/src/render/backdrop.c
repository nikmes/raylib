#include "cave.h"
#include "hal/hal.h"

/* ------------------------------------------------------------------------------------------
 * Parallax backdrop: three 256x128 cave-rock textures (periodic in x, drawn 2x) over a
 * cool cave-haze gradient, modelled on the Parallax_Backgrounds_Cave reference pack
 * (flat-tone silhouettes, lighter far -> darker near): texture 0 bakes the far curtains
 * (ceiling/floor bands + 5 huge wavy rock columns) and the mid column row + spikes into
 * one parallax plane; texture 1 is the cave frame (ceiling with long pointed stalactites,
 * floor stalagmites, two full-height rock pillars); texture 2 is the dark foreground ceiling
 * lip + low rocky floor ledge, drawn as two thin strips. Three full-screen layers instead
 * of four keep the PSP-1000 GE fill under the 60 fps budget. Gentle vertical parallax;
 * horizontal parallax driven by the camera (title screen also gets a slow drift). Nearer
 * layers move faster than those behind: camera factors 0.10 / 0.28 / 0.55 and title drift
 * 2 / 4 / 7 px/s from far plane to frame to foreground.
 * ---------------------------------------------------------------------------------------- */


/* snap a parallax-layer offset to one of its texture texels (logical px): keeps every
 * point-sampled backdrop/foreground texel the same physical width while scrolling */
float snap_layer_px(float px, float texelLogicalPx)
{
    if (texelLogicalPx <= 0.0f) return px;
    return floorf(px/texelLogicalPx)*texelLogicalPx;
}

float bgWrapDx(float x, float c)
{
    float d = x - c;
    while (d > (float)BG_DESIGN_W*0.5f) d -= (float)BG_DESIGN_W;
    while (d < -(float)BG_DESIGN_W*0.5f) d += (float)BG_DESIGN_W;
    return d;
}

/* design-space coordinate of an output texel (256x128 design units; identity when
 * BG_S == 1, so the PSP/Vita output is identical to the original formulas) */
float bgDx(int x)
{
#if BG_S == 1
    return (float)x;
#else
    return ((float)x + 0.5f)/(float)BG_S;
#endif
}

float bgDy(int y)
{
#if BG_S == 1
    return (float)y;
#else
    return ((float)y + 0.5f)/(float)BG_S;
#endif
}

/* cave-rock backdrop mask builders (periodic in x, all within 256x128), matching a
 * cave-parallax reference pack (flat-tone silhouettes: ceiling/floor bands joined by
 * wavy full-height rock columns, plus lumpy stalactite/stalagmite teeth):
 * bgColumn = full-height rock column/curtain connecting ceiling and floor, flaring at both
 *            ends and wavering in width along its height;
 * bgTooth  = lumpy stalactite hanging from the ceiling (fromTop=1) or stalagmite rising
 *            from the floor (fromTop=0), tapering organically with sine lobes + hash jitter. */
void bgColumn(unsigned char rk[BG_H][BG_W], float cx, float hw, float ph)
{
    float adx[BG_W];
    for (int x = 0; x < BG_W; x++) adx[x] = fabsf(bgWrapDx(bgDx(x), cx));
    for (int y = 0; y < BG_H; y++)
    {
        float yd = bgDy(y);
        float fl = 1.0f + 0.22f*cosf(2.0f*3.14159265f*yd/(float)BG_DESIGN_H);
        float wv = 0.80f + 0.16f*sinf(yd*0.17f + ph) + 0.09f*sinf(yd*0.43f + 1.7f*ph) +
                   0.05f*sinf(yd*0.97f + 0.4f*ph);
        unsigned int hn = hash32((unsigned)((int)floorf(yd)*131 + (int)cx*17 + 7));
        float hj = 0.07f*((float)(hn & 7u)/7.0f - 0.5f);
        float th = hw*fl*(wv + hj);
        for (int x = 0; x < BG_W; x++)
            if (adx[x] <= th) rk[y][x] = 1;
    }
}

void bgSpike(unsigned char rk[BG_H][BG_W], float cx, float hw, float len, int fromTop, float ph)
{
    float adx[BG_W];
    for (int x = 0; x < BG_W; x++) adx[x] = fabsf(bgWrapDx(bgDx(x), cx));
    int y0 = fromTop? 0 : BG_H - (int)(len*(float)BG_S) - 2*BG_S;
    int y1 = fromTop? (int)(len*(float)BG_S) + 2*BG_S : BG_H;
    if (y0 < 0) y0 = 0;
    if (y1 > BG_H) y1 = BG_H;
    for (int y = y0; y < y1; y++)
    {
        float yd = bgDy(y);
        float q = fromTop? (yd/len) : ((float)(BG_DESIGN_H - 1) - yd)/len;
        if (q < 0.0f) q = 0.0f;
        if (q > 1.0f) q = 1.0f;
        float taper = powf(1.0f - q, 1.05f);
        float lump = 1.0f + 0.12f*sinf(q*7.0f + ph) + 0.07f*sinf(q*15.0f + 2.0f*ph);
        unsigned int hn = hash32((unsigned)((int)floorf(yd)*97 + (int)cx*31 + 3));
        float hj = 0.07f*((float)(hn & 7u)/7.0f - 0.5f);
        float hwRow = hw*taper*(lump + hj);
        for (int x = 0; x < BG_W; x++)
            if (adx[x] <= hwRow) rk[y][x] = 1;
    }
}

/* Four cave-rock design layers modelled on the Parallax_Backgrounds_Cave pack (flat-tone
 * rock silhouettes, light far wall -> dark foreground):
 *   0 far  : ceiling/floor bands joined by a row of five huge wavy rock curtains/columns;
 *   1 mid  : a staggered second row of columns + a few ceiling/floor spikes;
 *   2 frame: cave frame - ceiling band with long pointed stalactites, floor band with
 *            pointed stalagmites, two full-height rock pillars;
 *   3 near : dark foreground ceiling lip + low rocky floor ledge (content only in rows
 *            0..17 and 112..127, so it is drawn as two thin strips to save GE fill rate).
 * They are baked into 3 textures: [0] = design 0 + 1 together (far+mid share a parallax
 * plane), [1] = design 2, [2] = design 3. Shading inside each mask: vertical gradient +
 * hash mottling/cracks/specks, bright lit rim on exposed top edges and a softer under-rim
 * on exposed bottom edges. */
void bgMask(int layer, unsigned char rk[BG_H][BG_W])
{
    memset(rk, 0, sizeof(unsigned char)*BG_H*BG_W);
    const float a = 6.2831853f;
    for (int x = 0; x < BG_W; x++)
    {
        float u = bgDx(x)/(float)BG_DESIGN_W;
        float cy, by;
        if (layer == 0)
        {
            cy = 10.0f + 3.0f*sinf(a*u*2.0f + 0.3f) + 2.0f*sinf(a*u*5.0f + 1.1f);
            by = 110.0f + 5.0f*sinf(a*u*2.0f + 1.3f) + 3.0f*sinf(a*u*4.0f + 0.2f);
        }
        else if (layer == 1)
        {
            cy = 8.0f + 3.0f*sinf(a*u*3.0f + 0.7f) + 2.0f*sinf(a*u*7.0f + 0.2f);
            by = 114.0f + 5.0f*sinf(a*u*3.0f + 0.3f) + 3.0f*sinf(a*u*6.0f + 1.9f);
        }
        else if (layer == 2)
        {
            cy = 12.0f + 4.0f*sinf(a*u*2.0f + 1.2f) + 2.5f*sinf(a*u*6.0f + 0.3f);
            by = 118.0f + 4.0f*sinf(a*u*3.0f + 0.8f) + 2.0f*sinf(a*u*7.0f + 2.1f);
        }
        else
        {
            cy = 7.0f + 3.0f*sinf(a*u*3.0f + 0.2f) + 2.0f*sinf(a*u*8.0f + 1.4f);
            by = 124.0f + 4.0f*sinf(a*u*4.0f + 1.0f) + 2.5f*sinf(a*u*9.0f + 0.4f);
        }
        for (int y = 0; y < BG_H; y++)
        {
            float yd = bgDy(y);
            if ((yd < cy) || (yd >= by)) rk[y][x] = 1;
        }
    }
    if (layer == 0)
    {
        bgColumn(rk, 26.0f, 17.0f, 0.5f);
        bgColumn(rk, 86.0f, 19.0f, 1.8f);
        bgColumn(rk, 146.0f, 16.0f, 3.0f);
        bgColumn(rk, 200.0f, 20.0f, 4.2f);
        bgColumn(rk, 244.0f, 14.0f, 5.5f);
    }
    else if (layer == 1)
    {
        bgColumn(rk, 52.0f, 15.0f, 0.9f);
        bgColumn(rk, 110.0f, 13.0f, 2.3f);
        bgColumn(rk, 162.0f, 17.0f, 3.7f);
        bgColumn(rk, 220.0f, 14.0f, 4.9f);
        bgSpike(rk, 30.0f, 5.0f, 18.0f, 1, 0.6f);
        bgSpike(rk, 136.0f, 6.0f, 22.0f, 1, 2.0f);
        bgSpike(rk, 188.0f, 5.0f, 16.0f, 1, 3.3f);
        bgSpike(rk, 78.0f, 6.0f, 14.0f, 0, 1.2f);
        bgSpike(rk, 140.0f, 6.0f, 16.0f, 0, 2.8f);
        bgSpike(rk, 246.0f, 5.0f, 12.0f, 0, 4.1f);
    }
    else if (layer == 2)
    {
        bgColumn(rk, 140.0f, 9.0f, 1.1f);
        bgColumn(rk, 40.0f, 7.0f, 3.4f);
        bgSpike(rk, 18.0f, 6.0f, 30.0f, 1, 0.4f);
        bgSpike(rk, 36.0f, 4.0f, 16.0f, 1, 1.2f);
        bgSpike(rk, 66.0f, 7.0f, 44.0f, 1, 2.1f);
        bgSpike(rk, 94.0f, 4.0f, 18.0f, 1, 3.0f);
        bgSpike(rk, 124.0f, 8.0f, 54.0f, 1, 4.0f);
        bgSpike(rk, 150.0f, 5.0f, 24.0f, 1, 5.0f);
        bgSpike(rk, 184.0f, 6.0f, 34.0f, 1, 0.2f);
        bgSpike(rk, 206.0f, 4.0f, 16.0f, 1, 1.4f);
        bgSpike(rk, 234.0f, 7.0f, 46.0f, 1, 2.6f);
        bgSpike(rk, 250.0f, 3.0f, 14.0f, 1, 3.8f);
        bgSpike(rk, 12.0f, 9.0f, 22.0f, 0, 0.7f);
        bgSpike(rk, 48.0f, 5.0f, 14.0f, 0, 1.9f);
        bgSpike(rk, 78.0f, 7.0f, 20.0f, 0, 3.1f);
        bgSpike(rk, 108.0f, 4.0f, 12.0f, 0, 4.3f);
        bgSpike(rk, 168.0f, 8.0f, 30.0f, 0, 0.4f);
        bgSpike(rk, 190.0f, 4.0f, 14.0f, 0, 1.6f);
        bgSpike(rk, 222.0f, 9.0f, 26.0f, 0, 2.9f);
    }
    else
    {
        bgSpike(rk, 34.0f, 4.0f, 12.0f, 1, 0.5f);
        bgSpike(rk, 128.0f, 5.0f, 16.0f, 1, 1.8f);
        bgSpike(rk, 210.0f, 4.0f, 10.0f, 1, 3.2f);
        bgSpike(rk, 20.0f, 10.0f, 12.0f, 0, 0.9f);
        bgSpike(rk, 64.0f, 7.0f, 8.0f, 0, 2.1f);
        bgSpike(rk, 118.0f, 9.0f, 10.0f, 0, 3.3f);
        bgSpike(rk, 176.0f, 11.0f, 14.0f, 0, 4.6f);
        bgSpike(rk, 232.0f, 8.0f, 9.0f, 0, 1.5f);
    }
}

void bgPaint(int layer, const unsigned char rk[BG_H][BG_W], Color *p)
{
    Color topC, botC, rimHi, rimMid, underC;
    unsigned int hBase;
    if (layer == 0)
    {
        topC = (Color){ 64, 84, 128, 255 }; botC = (Color){ 36, 50, 82, 255 };
        rimHi = (Color){ 116, 144, 188, 255 }; rimMid = (Color){ 88, 113, 158, 255 };
        underC = (Color){ 54, 72, 110, 255 }; hBase = 131u;
    }
    else if (layer == 1)
    {
        topC = (Color){ 46, 62, 98, 255 }; botC = (Color){ 26, 38, 64, 255 };
        rimHi = (Color){ 88, 114, 160, 255 }; rimMid = (Color){ 66, 88, 126, 255 };
        underC = (Color){ 42, 58, 90, 255 }; hBase = 151u;
    }
    else if (layer == 2)
    {
        topC = (Color){ 28, 34, 52, 255 }; botC = (Color){ 12, 16, 30, 255 };
        rimHi = (Color){ 58, 72, 106, 255 }; rimMid = (Color){ 42, 54, 82, 255 };
        underC = (Color){ 28, 34, 56, 255 }; hBase = 199u;
    }
    else
    {
        topC = (Color){ 16, 20, 34, 255 }; botC = (Color){ 6, 8, 14, 255 };
        rimHi = (Color){ 32, 42, 66, 255 }; rimMid = (Color){ 22, 30, 48, 255 };
        underC = (Color){ 16, 22, 38, 255 }; hBase = 113u;
    }
    for (int y = 0; y < BG_H; y++)
        for (int x = 0; x < BG_W; x++)
        {
            if (!rk[y][x]) continue;
            int dx0 = (int)floorf(bgDx(x));
            int dy0 = (int)floorf(bgDy(y));
            float t = bgDy(y)/(float)BG_DESIGN_H;
            Color c = mixc(topC, botC, t);
            unsigned int n = hash32((unsigned)((unsigned)dx0*hBase + (unsigned)dy0*37u));
            int nz = (int)(n & 7u) - 3;
            c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
            c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
            c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
            if (((n >> 9) & 127u) == 5u)
            {
                c.r = (unsigned char)((int)c.r*4/5); c.g = (unsigned char)((int)c.g*4/5);
                c.b = (unsigned char)((int)c.b*4/5);
            }
#if BG_S > 1
            {
                /* finer PlayOS-only mottling inside each design texel */
                unsigned int fn = hash32((unsigned)((unsigned)x*73u + (unsigned)y*151u + hBase));
                int fnz = (int)(fn & 3u) - 1;
                c.r = (unsigned char)clampf((float)c.r + (float)fnz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)fnz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)fnz, 0.0f, 255.0f);
            }
#endif
            if (((n >> 14) & 255u) == 3u) c = rimMid;
            if ((y > 0) && !rk[y - 1][x]) c = rimHi;
            else if ((y > 1) && !rk[y - 2][x]) c = rimMid;
            else if ((y < BG_H - 1) && !rk[y + 1][x]) c = underC;
            else if ((y < BG_H - 2) && !rk[y + 2][x]) c = mixc(c, underC, 0.5f);
            p[y*BG_W + x] = c;
        }
}

void buildBackdropTextures(void)
{
    // 5551 (RGB555 + 1-bit alpha) halves the VRAM for the three silhouette textures; every
    // backdrop pixel is either fully opaque or fully transparent, so 1-bit alpha is exact.
    // Texture 0 bakes design layers 0 (far) + 1 (mid) together (one parallax plane), texture
    // 1 is the cave-frame design, texture 2 the foreground design.
    static unsigned char rkA[BG_H][BG_W], rkB[BG_H][BG_W];
    hal_texture_format(CAVE_TEX_5551);
    for (int out = 0; out < BG_LAYERS; out++)
    {
        Image img = GenImageColor(BG_W, BG_H, BLANK);
        Color *p = (Color *)img.data;
#if CAVE_LOG_BOOT_STAGES
        double bgT0 = GetTime();
#endif
        if (out == 0)
        {
            bgMask(0, rkA); bgPaint(0, rkA, p);
            bgMask(1, rkB); bgPaint(1, rkB, p);
        }
        else if (out == 1)
        {
            bgMask(2, rkA); bgPaint(2, rkA, p);
        }
        else
        {
            bgMask(3, rkA); bgPaint(3, rkA, p);
        }
#if CAVE_LOG_BOOT_STAGES
        double bgT1 = GetTime();
#endif
        bgLayer[out] = LoadTextureFromImage(img);
        SetTextureFilter(bgLayer[out], TEXTURE_FILTER_POINT);
        UnloadImage(img);
#if CAVE_LOG_BOOT_STAGES
        double bgT2 = GetTime();
        TraceLog(LOG_INFO, "BOOT backdrop layer %d bake=%.1f upload=%.1f ms", out,
                 (bgT1 - bgT0)*1000.0, (bgT2 - bgT1)*1000.0);
#endif
    }
    hal_texture_format(CAVE_TEX_8888);
#if CAVE_HAVE_HD_LAYERS
    TraceLog(LOG_INFO, "BACKDROP layers %dx%d scale=%d", BG_W, BG_H, BG_S);
#endif
}

void setBackdropFilter(int bilinear)
{
    for (int i = 0; i < BG_LAYERS; i++)
        if (bgLayer[i].id != 0)
            SetTextureFilter(bgLayer[i], bilinear? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
}

void drawBackdropGradient(void)
{
#if CAVE_HAVE_VIDEO_BOUNDS
    /* cover the whole visible logical rectangle (side margins included) so the
     * un-darkened letterbox strips do not show as vertical seams at the edges */
    float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
    hal_screen_bounds(&x0, &y0, &x1, &y1);
    int ix = (int)floorf(x0) - 1;
    int iy = (int)floorf(y0) - 1;
    int iw = (int)ceilf(x1) - ix + 1;
    int ih = (int)ceilf(y1) - iy + 1;
    DrawRectangleGradientV(ix, iy, iw, ih, (Color){ 24, 34, 56, 255 }, (Color){ 7, 10, 18, 255 });
#else
    DrawRectangleGradientV(0, 0, VW*S, VH*S, (Color){ 24, 34, 56, 255 }, (Color){ 7, 10, 18, 255 });
#endif
}

/* driftScale: 1 = title screen (layers drift slowly over time), 0 = gameplay (the
 * parallax is driven only by the camera, so it moves only when the player moves). */
void drawBackdropLayers(float t, float driftScale)
{
    // nearer layers always move faster: gameplay parallax factors and title drift both
    // increase from the far baked plane to the cave frame to the foreground layer
    const float factors[BG_LAYERS] = { 0.10f, 0.28f, 0.55f };
    const float drift[BG_LAYERS] = { 2.0f, 4.0f, 7.0f };
    // the 256x128 layers are stretched to cover the full 480x272 screen everwhere
    // (2x horizontally, 272/128 vertically) so no gradient strip is left at the top
    const float bgSY = (float)(VH*S)/(float)BG_H;
    const float texel = (float)BG_TILE_W/(float)BG_W;
#if CAVE_DEPTH && CAVE_DEPTH_TINT
    /* depth pass 1: gameplay only (driftScale > 0 is the title/credits screen) -- cool the
     * far plane, neutralise/darken the cave frame and keep the near lip darkest; the
     * gameplay world stays untinted so it reads in front of the receded backdrop */
    static const Color depthTint[BG_LAYERS] = {
        { 132, 148, 182, 255 }, { 178, 182, 200, 255 }, { 96, 100, 124, 255 }
    };
#endif
    for (int layer = 0; layer < BG_LAYERS; layer++)
    {
        if (bgLayer[layer].id == 0) continue;
        float cam = camTX*factors[layer] + t*drift[layer]*driftScale;
        float zoomForLayer = (driftScale > 0.0f)? ZOOM : viewZoomRender;
        float ox = -fmodf(cam*zoomForLayer, (float)BG_TILE_W);
        Color layerTint = WHITE;
#if CAVE_DEPTH && CAVE_DEPTH_TINT
        if (driftScale <= 0.0f) layerTint = depthTint[layer];
#endif
        if (layer == 2)
        {
            // foreground design only has rock in the ceiling strip (rows 0..19) and the
            // floor strip (rows 110..127): draw two thin strips instead of the full quad
            for (int s = 0; s < 2; s++)
            {
                float sy = ((s == 0)? 0.0f : 110.0f)*(float)BG_S;
                float sh = ((s == 0)? 20.0f : 18.0f)*(float)BG_S;
                for (int k = -1; k <= 1; k++)
                {
                    float px = ox + (float)BG_TILE_W*(float)k;
                    float py = sy*bgSY;
                    if (driftScale <= 0.0f) { px = snap_layer_px(px, texel); py = snap_layer_px(py, texel); }
                    DrawTexturePro(bgLayer[layer], (Rectangle){ 0.0f, sy, (float)BG_W, sh },
                                   (Rectangle){ px, py, (float)BG_TILE_W, sh*bgSY },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, layerTint);
                }
            }
            continue;
        }
        for (int k = -1; k <= 1; k++)
        {
            float px = ox + (float)BG_TILE_W*(float)k;
            if (driftScale <= 0.0f) px = snap_layer_px(px, texel);
            DrawTexturePro(bgLayer[layer], (Rectangle){ 0.0f, 0.0f, (float)BG_W, (float)BG_H },
                           (Rectangle){ px, 0.0f, (float)BG_TILE_W, (float)(VH*S) },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, layerTint);
        }
    }
}

void drawBackdrop(void)
{
    drawBackdropGradient();
    drawBackdropLayers(0.0f, 0.0f);
}


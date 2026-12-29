#include "cave.h"
#include "hal/hal.h"

// soft tileable mist layer for the title/credits backdrop (RGBA; 128x48 PSP baseline,
// 256x96 PlayOS/Vita; PSP polish keeps 128x48 because 256x64 drops the title to 54.01 fps;
// stretched to 512x60-90 bands and drawn with alpha blending behind the logo/menu)

float fogLattice(int ix, int iy, int period, unsigned int seed)
{
    ix = ((ix % period) + period) % period;
    unsigned int h = hash32((unsigned int)ix*374761393u ^ (unsigned int)iy*668265263u ^ seed);
    return (float)(h & 0xFFFFu)/65535.0f;
}

float fogNoise2(float x, float y, int period, unsigned int seed)
{
    float xi = floorf(x), yi = floorf(y);
    int ix = (int)xi, iy = (int)yi;
    float fdx = x - xi, fdy = y - yi;
    float ux = fdx*fdx*fdx*(fdx*(fdx*6.0f - 15.0f) + 10.0f);
    float uy = fdy*fdy*fdy*(fdy*(fdy*6.0f - 15.0f) + 10.0f);
    float a = fogLattice(ix, iy, period, seed);
    float b = fogLattice(ix + 1, iy, period, seed);
    float c = fogLattice(ix, iy + 1, period, seed);
    float d = fogLattice(ix + 1, iy + 1, period, seed);
    float t = a + (b - a)*ux;
    float u = c + (d - c)*ux;
    return t + (u - t)*uy;
}

void buildFogTexture(void)
{
    Image img = GenImageColor(FOG_W, FOG_H, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < FOG_H; y++)
        for (int x = 0; x < FOG_W; x++)
        {
            float u = (float)x/(float)FOG_W, v = (float)y/(float)FOG_H;
            float n = 0.55f*fogNoise2(u*4.0f, v*2.4f, 4, 0x51u)
                    + 0.30f*fogNoise2(u*8.0f, v*4.8f, 8, 0x77u)
                    + 0.15f*fogNoise2(u*16.0f, v*7.2f, 16, 0x99u);
            float edge = sinf(v*3.14159265f);
            float a = clampf((n - 0.26f)*2.1f, 0.0f, 1.0f)*edge;
            p[y*FOG_W + x] = (Color){ 190, 206, 228, (unsigned char)(a*255.0f) };
        }
    fogTex = LoadTextureFromImage(img);
    SetTextureFilter(fogTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}


#if CAVE_HAVE_POLISH_FX

void buildPlayosVignetteTexture(void)
{
    const int w = 64, h = VIGNETTE_H;
    Image img = GenImageColor(w, h, BLANK);
    Color *p = (Color *)img.data;
    if (p != NULL)
    {
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                float dx = ((float)x + 0.5f)/(float)w*2.0f - 1.0f;
                float dy = ((float)y + 0.5f)/(float)h*2.0f - 1.0f;
                float d = sqrtf(dx*dx*0.85f + dy*dy);
                float a = clampf((d - 0.55f)/0.75f, 0.0f, 1.0f);
                a = a*a;
                p[y*w + x] = (Color){ 4, 7, 14, (unsigned char)(a*90.0f + 0.5f) };
            }
        }
    }
    vignetteTex = LoadTextureFromImage(img);
    SetTextureFilter(vignetteTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

/* soft screen-edge vignette over the visible logical bounds (after lighting) */
void drawPlayosVignette(void)
{
    if (vignetteTex.id == 0) return;
#if CAVE_HAVE_VIDEO_BOUNDS
    float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
    hal_screen_bounds(&x0, &y0, &x1, &y1);
#else
    const float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
#endif
    DrawTexturePro(vignetteTex, (Rectangle){ 0.0f, 0.0f, (float)vignetteTex.width, (float)vignetteTex.height },
                   (Rectangle){ x0, y0, x1 - x0, y1 - y0 }, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
}

/* deterministic drifting dust motes in the lit cave air (PlayOS/Vita/PSP polish).
 * depth == 0 keeps the legacy 36-mote loop (title/credits); depth == 1 under
 * CAVE_DEPTH_MIST draws the depth pass 1 3-class field: far 40 (1x1), mid 20 (1x1),
 * near 10 (2x2 + 1x1 core) with per-class camera parallax (gameplay only). */
void drawPlayosDust(float t, int depth)
{
    (void)depth;
#if CAVE_LIGHTS
    BeginBlendMode(BLEND_ADDITIVE);
#if CAVE_DEPTH && CAVE_DEPTH_MIST
    if (depth)
    {
        for (int i = 0; i < 70; i++)
        {
            int cls = (i < 40)? 0 : ((i < 60)? 1 : 2);
            float fac = (cls == 0)? 0.15f : ((cls == 1)? 0.40f : 0.90f);
            float spd = (cls == 0)? 0.65f : ((cls == 1)? 1.0f : 1.7f);
            float r1 = hf((unsigned)i, 401u);
            float r2 = hf((unsigned)i, 409u);
            float r3 = hf((unsigned)i, 419u);
            float x = r1*480.0f + 14.0f*sinf(t*(0.21f + 0.17f*r3) + r2*6.3f)
                      - fmodf(camTX*fac*viewZoomRender, 480.0f);
            x = fmodf(x, 480.0f);
            if (x < 0.0f) x += 480.0f;
            float y = r2*272.0f - 9.0f*spd*fmodf(t*(0.10f + 0.08f*r3) + r1, 1.0f)
                      + 6.0f*sinf(t*(0.33f + 0.2f*r1) + r3*5.1f);
            int px = (int)floorf(x);
            int py = (int)floorf(y);
            int near = (cls == 2);
            if ((px < 0) || (px >= (near? 478 : 479)) || (py < 0) || (py >= (near? 270 : 271))) continue;
            float tw = 0.5f + 0.5f*sinf(t*(0.9f + 1.3f*r3) + r1*10.0f);
            if (!near)
            {
                unsigned char a = (unsigned char)((cls == 0)? (14.0f + 20.0f*tw) : (26.0f + 28.0f*tw));
                DrawRectangle(px, py, 1, 1, (Color){ 255, 224, 176, a });
            }
            else
            {
                unsigned char a = (unsigned char)(40.0f + 38.0f*tw);
                DrawRectangle(px, py, 2, 2, (Color){ 255, 224, 176, (unsigned char)(a*0.72f) });
                DrawRectangle(px, py, 1, 1, (Color){ 255, 224, 176, a });
            }
        }
    }
    else
#endif
    {
        for (int i = 0; i < 36; i++)
        {
            float r1 = hf((unsigned)i, 401u);
            float r2 = hf((unsigned)i, 409u);
            float r3 = hf((unsigned)i, 419u);
            float x = r1*480.0f + 14.0f*sinf(t*(0.21f + 0.17f*r3) + r2*6.3f);
            float y = r2*272.0f - 9.0f*fmodf(t*(0.10f + 0.08f*r3) + r1, 1.0f) + 6.0f*sinf(t*(0.33f + 0.2f*r1) + r3*5.1f);
            int px = (int)floorf(x);
            int py = (int)floorf(y);
            if ((px < 0) || (px >= 479) || (py < 0) || (py >= 271)) continue;
            float tw = 0.5f + 0.5f*sinf(t*(0.9f + 1.3f*r3) + r1*10.0f);
            unsigned char a = (unsigned char)(22.0f + 46.0f*tw);
            DrawRectangle(px, py, 1, 1, (Color){ 255, 224, 176, a });
        }
    }
    EndBlendMode();
#else
    (void)t;
#endif
}
#endif

#if CAVE_DEPTH && CAVE_DEPTH_MIST
/* depth pass 1 (sprint-008) gameplay mist: thin drifting bands from the shared fogTex,
 * drawn after lighting and before foreground/vignette/dust/HUD. Two bands on PlayOS/Vita,
 * one band on PSP (GE-fill budget). */
void drawGameplayMist(float t)
{
    if (fogTex.id == 0) return;
#if CAVE_HAVE_HD_LAYERS
    static const float bandY[2] = { 196.0f, 232.0f };
    static const float bandH[2] = { 40.0f, 30.0f };
    static const float bandSpd[2] = { 5.0f, 11.0f };
    static const float bandA[2] = { 20.0f, 28.0f };
    static const float bandP[2] = { 0.35f, 0.70f };
    const int bands = 2;
#else
    static const float bandY[1] = { 206.0f };
    static const float bandH[1] = { 28.0f };
    static const float bandSpd[1] = { 6.0f };
    static const float bandA[1] = { 18.0f };
    static const float bandP[1] = { 0.45f };
    const int bands = 1;
#endif
    for (int b = 0; b < bands; b++)
    {
        float off = fmodf(t*bandSpd[b] + camTX*bandP[b]*viewZoomRender + (float)b*137.0f, 512.0f);
        if (off < 0.0f) off += 512.0f;
        int a = (int)(bandA[b] + 4.0f*sinf(t*0.3f + (float)b*1.7f));
        if (a < 0) a = 0;
        unsigned char thr = 255, thg = 255, thb = 255;
        worldThemeLight(worldLevelTheme(), &thr, &thg, &thb);
        Color c = { (unsigned char)((170*thr)/255), (unsigned char)((188*thg)/255),
                    (unsigned char)((214*thb)/255), (unsigned char)a };
        float x0 = off - 512.0f;
        for (int k = 0; k < 2; k++)
            DrawTexturePro(fogTex, (Rectangle){ 0.0f, 0.0f, (float)FOG_W, (float)FOG_H },
                           (Rectangle){ x0 + (float)k*512.0f, bandY[b], 512.0f, bandH[b] },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, c);
    }
}
#endif

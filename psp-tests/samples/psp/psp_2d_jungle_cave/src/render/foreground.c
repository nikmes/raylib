#include "cave.h"
#include "hal/hal.h"

/* ------------------------------------------------------------------------------------------
 * Depth pass 1 (sprint-008) foreground occluder plane (CAVE_DEPTH_FG): sparse near-black
 * stalactites/hanging vines along the top edge and grass/fern/rock silhouettes along the
 * bottom edge, drawn in front of the playfield with faster-than-world parallax (1.35x).
 * Design canvas 256x64 design units (same 2-logical-px/design-unit scale as the backdrop),
 * baked to FG_W x FG_H (512x128 HD on PlayOS/Vita, 256x64 on PSP). Gameplay only.
 * ---------------------------------------------------------------------------------------- */
#if CAVE_DEPTH && CAVE_DEPTH_FG

void fgMark(unsigned char m[FG_DESIGN_H][FG_DESIGN_W], int x, int y)
{
    if ((x >= 0) && (x < FG_DESIGN_W) && (y >= 0) && (y < FG_DESIGN_H)) m[y][x] = 1;
}

void buildForegroundTexture(void)
{
    static unsigned char m[FG_DESIGN_H][FG_DESIGN_W];
    memset(m, 0, sizeof(m));
    /* top strip: stalactite teeth (sparse, mostly 3..10 design px, a few 13..16 px spikes)
     * and hanging vines */
    {
        int cx = 5;
        int guard = 0;
        while ((cx < FG_DESIGN_W - 5) && (guard++ < 64))
        {
            unsigned int h = hash32(0x1000u + (unsigned int)cx*2654435761u);
            int half = 1 + (int)(h % 4u);                  /* 1..4 design px half width */
            int len = 3 + (int)((h >> 3) % 8u);            /* 3..10 design px */
            if (((h >> 7) % 5u) == 0u) len = 13 + (int)((h >> 10) % 4u);  /* 13..16 */
            for (int dx = -half; dx <= half; dx++)
            {
                float t01 = 1.0f - (float)(dx < 0? -dx : dx)/(float)(half + 1);
                int d = (int)floorf((float)len*t01);
                for (int y = 0; y < d; y++) fgMark(m, (cx + dx + FG_DESIGN_W) % FG_DESIGN_W, y);
            }
            cx += half*2 + 4 + (int)((h >> 13) % 11u);
        }
        for (int i = 0; i < 16; i++)
        {
            unsigned int h = hash32(0x2000u + (unsigned int)i*97u);
            int vx = (int)(h % (unsigned int)FG_DESIGN_W);
            int len = 5 + (int)((h >> 5) % 10u);           /* 5..14 design px */
            int wide = ((h >> 9) & 3u) == 0u? 2 : 1;
            for (int y = 0; y < len; y++)
            {
                int wob = (wide == 2)? ((y >> 2) & 1) : 0;
                for (int w = 0; w < wide; w++) fgMark(m, vx + wob + w, y);
            }
        }
    }
    /* bottom strip: rock lumps, grass tufts and ferns growing up from row 63 */
    {
        for (int i = 0; i < 4; i++)
        {
            unsigned int h = hash32(0x3000u + (unsigned int)i*131u);
            int cx = 18 + i*62 + (int)(h % 26u);
            int hw = 6 + (int)((h >> 4) % 6u);             /* half width 6..11 */
            int bh = 4 + (int)((h >> 8) % 5u);             /* height 4..8 up */
            for (int dx = -hw; dx <= hw; dx++)
            {
                float u = 1.0f - (float)(dx*dx)/(float)(hw*hw);
                int y0 = FG_BOT_Y + FG_BOT_ROWS - (int)floorf((float)bh*sqrtf(u) + 0.5f);
                for (int y = y0; y < FG_BOT_Y + FG_BOT_ROWS; y++)
                    fgMark(m, (cx + dx + FG_DESIGN_W) % FG_DESIGN_W, y);
            }
        }
        for (int i = 0; i < 3; i++)
        {
            unsigned int h = hash32(0x4000u + (unsigned int)i*211u);
            int cx = 40 + i*82 + (int)(h % 30u);
            int fh = 8 + (int)((h >> 4) % 5u);             /* fern height 8..12 up */
            for (int dy = 0; dy < fh; dy++)
            {
                int y = FG_BOT_Y + FG_BOT_ROWS - 1 - dy;
                int w = (fh - dy)/3;                       /* frond widens toward the base */
                for (int dx = -w; dx <= w; dx++)
                {
                    if (((dx + w + dy) & 1) && (w > 0)) continue;   /* leafy frond gaps */
                    fgMark(m, cx + dx, y);
                }
            }
        }
        int cx = 4;
        int guard = 0;
        while ((cx < FG_DESIGN_W - 4) && (guard++ < 80))
        {
            unsigned int h = hash32(0x5000u + (unsigned int)cx*7919u);
            int blades = 3 + (int)(h % 3u);                /* 3..5 blades per tuft */
            for (int b = 0; b < blades; b++)
            {
                unsigned int hb = hash32(0x5100u + (unsigned int)cx*31u + (unsigned int)b*17u);
                int bx = cx + (int)(hb % 5u) - 2;
                int bh = 2 + (int)((hb >> 4) % 6u);        /* 2..7 design px up */
                for (int y = 0; y < bh; y++)
                    fgMark(m, bx + ((hb >> 8) & 1u? y/3 : 0), FG_BOT_Y + FG_BOT_ROWS - 1 - y);
            }
            cx += 7 + (int)((h >> 6) % 12u);
        }
    }
    Image img = GenImageColor(FG_W, FG_H, BLANK);
    Color *p = (Color *)img.data;
    if (p != NULL)
    {
        for (int y = 0; y < FG_H; y++)
        {
            for (int x = 0; x < FG_W; x++)
            {
                int dx = x / FG_S, dy = y / FG_S;
                if (!m[dy][dx]) continue;
                int topEdge = (dy == 0) || !m[dy - 1][dx];
                unsigned int h = hash32(0x7000u + (unsigned int)(dx*131 + dy*17));
                if (topEdge && (dy < FG_TOP_ROWS) && ((h & 3u) == 0u))
                    p[y*FG_W + x] = (Color){ 10, 12, 20, 255 };
                else
                    p[y*FG_W + x] = (Color){ 7, 9, 16, 255 };
            }
        }
    }
    hal_texture_format(CAVE_TEX_5551);
    fgTex = LoadTextureFromImage(img);
    SetTextureFilter(fgTex, TEXTURE_FILTER_POINT);
    hal_texture_format(CAVE_TEX_8888);
    UnloadImage(img);
#if CAVE_HAVE_HD_LAYERS
    TraceLog(LOG_INFO, "FG plane %dx%d scale=%d", FG_W, FG_H, FG_S);
#endif
}

/* sparse foreground silhouettes in screen space (after lighting + gameplay mist, before
 * vignette/dust/HUD); 1.35x faster than the world camera, 512 logical px periodic wrap */
void drawForeground(float t)
{
    if (fgTex.id == 0) return;
    float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
#if CAVE_HAVE_VIDEO_BOUNDS
    hal_screen_bounds(&x0, &y0, &x1, &y1);
#endif
    float ox = -fmodf(camTX*1.35f*viewZoomRender, 512.0f);
    int k0 = (int)floorf((x0 - ox)/512.0f);
    int k1 = (int)floorf((x1 - ox)/512.0f);
    float sway = floorf(1.2f*sinf(t*0.9f));    /* 1-px quantised sway (top strip only) */
    float ty = floorf(y0) + sway;
    float by = floorf(y1) - 48.0f;
    const float texel = 512.0f/(float)FG_W;
    for (int k = k0; k <= k1; k++)
    {
        float px = snap_layer_px(ox + 512.0f*(float)k, texel);
        DrawTexturePro(fgTex,
                       (Rectangle){ 0.0f, 0.0f, (float)FG_W, (float)(FG_TOP_ROWS*FG_S) },
                       (Rectangle){ px, ty, 512.0f, 48.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        DrawTexturePro(fgTex,
                       (Rectangle){ 0.0f, (float)(FG_BOT_Y*FG_S), (float)FG_W, (float)(FG_BOT_ROWS*FG_S) },
                       (Rectangle){ px, by, 512.0f, 48.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
}
#endif


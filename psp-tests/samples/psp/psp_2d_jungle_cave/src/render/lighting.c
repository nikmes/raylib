#include "cave.h"
#include "hal/hal.h"

/* ------------------------------------------------------------------------------------------
 * Lighting: torch point lights through the platform 2D lightmap (rlpsp_light2d).
 * The scene is rendered first, then a half-resolution colour lightmap (dark cave ambient +
 * additive warm torch falloffs) is multiplied over the frame. Every torch flickers with a
 * per-torch seed phase: radius, tint and light position all tremble like a burning flame.
 * ---------------------------------------------------------------------------------------- */

#if CAVE_LIGHTS
#endif
#if defined(CAVE_TEST)
#endif

#if CAVE_LIGHTS
void buildGlowTexture(void)
{
    const int n = GLOW_TEX_N;
    Image img = GenImageColor(n, n, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
        {
            float dx = ((float)x + 0.5f)/(float)n*2.0f - 1.0f;
            float dy = ((float)y + 0.5f)/(float)n*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float a = (d >= 1.0f)? 0.0f : (1.0f - d);
            a = a*a;
            float core = (d < 0.4f)? (1.0f - d/0.4f) : 0.0f;
            p[y*n + x] = (Color){ 255,
                                  (unsigned char)clampf(132.0f + 62.0f*core, 0.0f, 255.0f),
                                  (unsigned char)clampf(44.0f + 42.0f*core, 0.0f, 255.0f),
                                  (unsigned char)(a*255.0f) };
        }
    glowTex = LoadTextureFromImage(img);
    SetTextureFilter(glowTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

int buildFrameLights(float t, CaveLight *lights)
{
    int n = 0;
    int gi = 0;
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        const CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int li = 0; li < ch->lightN; li++)
        {
            const Torch *th = &ch->lights[li];
            int thisIndex = gi++;
            (void)thisIndex;
            /* Large levels keep many lights offscreen: reject by projected anchor + generous
             * swing/radius bound before computing expensive flicker trig. Under CAVE_TEST keep
             * the first light evaluated so the dbgLightR probe stays stable. */
#if defined(CAVE_TEST)
            if (thisIndex != 0)
#endif
            {
                float zc = viewZoomRender;
                float asx = (th->cx - camTX)*zc + (VW*S*0.5f);
                float asy = (th->cy - camTY)*zc + (VH*S*0.5f);
                float cullR = th->radius*1.2f*(zc/3.0f) + 40.0f*zc;
                if ((asx + cullR < -8.0f) || (asx - cullR > (float)(VW*S) + 8.0f) ||
                    (asy + cullR < -8.0f) || (asy - cullR > (float)(VH*S) + 8.0f)) continue;
            }
            float lx, ly, flick;
            float jx = 0.0f, jy = 0.0f;
            float gbase = 150.0f, bbase = 62.0f;
            if (th->type == LIGHT_LAMP)
            {
                float bx = th->lampX[LAMP_PBD_N - 1], by = th->lampY[LAMP_PBD_N - 1];
                float dx = bx - th->lampX[LAMP_PBD_N - 2];
                float dy = by - th->lampY[LAMP_PBD_N - 2];
                float dl = sqrtf(dx*dx + dy*dy);
                if (dl < 1e-4f) { dx = 0.0f; dy = 1.0f; }
                else { dx /= dl; dy /= dl; }
                lx = bx + dx*6.0f;
                ly = by + dy*6.0f;
                flick = 0.93f + 0.05f*sinf(t*10.3f + th->phase) + 0.035f*sinf(t*22.7f + th->phase*1.7f) +
                        0.025f*sinf(t*4.3f + th->phase*0.6f);
            }
            else if ((th->type == LIGHT_FIRE) || (th->type == LIGHT_BRAZIER))
            {
                lx = th->wx; ly = th->wy;
                flick = 0.90f + 0.06f*sinf(t*12.7f + th->phase) + 0.04f*sinf(t*27.3f + th->phase*1.7f) +
                        0.03f*sinf(t*5.1f + th->phase*0.6f);
                jx = 2.5f*sinf(t*15.0f + th->phase*2.1f) + 1.2f*sinf(t*33.0f + th->phase);
                jy = 1.8f*sinf(t*12.0f + th->phase*1.3f);
                gbase = 146.0f; bbase = 54.0f;
            }
            else
            {
                lx = th->wx; ly = th->wy;
                flick = 0.93f + 0.05f*sinf(t*9.7f + th->phase) + 0.035f*sinf(t*21.3f + th->phase*1.7f) +
                        0.025f*sinf(t*4.1f + th->phase*0.6f);
                jx = 3.0f*sinf(t*13.0f + th->phase*2.3f) + 1.5f*sinf(t*29.0f + th->phase);
                jy = 2.0f*sinf(t*11.0f + th->phase*1.3f);
            }
            float sx = (lx - camTX)*viewZoomRender + (VW*S*0.5f);
            float sy = (ly - camTY)*viewZoomRender + (VH*S*0.5f);
            float r = th->radius*flick*(viewZoomRender/3.0f);   // same world-space light radius at any zoom
            float k = clampf(flick, 0.78f, 1.00f);
            unsigned char rc = 255;
            unsigned char gc = (unsigned char)clampf(gbase*k, 0.0f, 255.0f);
            unsigned char bc = (unsigned char)clampf(bbase*k, 0.0f, 255.0f);
            if ((th->type == LIGHT_DECOTORCH) && ((th->variant & 7) == 2))
            {
                rc = (unsigned char)clampf(132.0f*k, 0.0f, 255.0f);
                gc = (unsigned char)clampf(198.0f*k, 0.0f, 255.0f);
                bc = 255;
            }
            {
                int lrx = worldRoomColOfTile((int)(th->cx/(float)TILE));
                int lry = worldRoomRowOfTile((int)(th->cy/(float)TILE));
                unsigned char tr = 255, tg = 255, tb = 255;
                worldThemeLight(worldRoomTheme(lrx, lry), &tr, &tg, &tb);
                rc = (unsigned char)((int)rc*tr/255);
                gc = (unsigned char)((int)gc*tg/255);
                bc = (unsigned char)((int)bc*tb/255);
            }
#if defined(CAVE_TEST)
            if (thisIndex == 0) { dbgLightR = r; dbgLightG = gc; dbgLightB = bc; }
#endif
            if ((sx + r < -8.0f) || (sx - r > (float)(VW*S) + 8.0f) ||
                (sy + r < -8.0f) || (sy - r > (float)(VH*S) + 8.0f)) continue;
            if (n < ACTIVE_LIGHT_MAX - 1)
            {
                lights[n].position = (Vector2){ sx + jx, sy + jy };
                lights[n].radius = r;
                lights[n].color = (Color){ rc, gc, bc, 255 };
                n++;
            }
        }
    }
#if CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT
    {
        int torchCount = n;
        if (n < ACTIVE_LIGHT_MAX)
        {
            /* depth pass 1: warm hand-held hero lantern (half a torch, no additive glow);
             * appended after the torches so CAVE_TEST l0 (torch 0) stays unchanged */
            float hx, hy;
#if CAVE_INTERP || CAVE_ZOOM
            hx = rPlX; hy = rPlY;
#else
            hx = plX; hy = plY;
#endif
            float flick = 0.94f + 0.04f*sinf(t*9.3f) + 0.02f*sinf(t*19.1f);
            float hr = 110.0f*flick*(viewZoomRender/3.0f);
            float hsx = (hx - camTX)*viewZoomRender + (VW*S*0.5f);
            float hsy = ((hy - 8.0f) - camTY)*viewZoomRender + (VH*S*0.5f);
            hsx += roundf(1.0f*sinf(t*13.1f));   /* 1-logical-px hand-held jitter */
            if (!((hsx + hr < -8.0f) || (hsx - hr > (float)(VW*S) + 8.0f) ||
                  (hsy + hr < -8.0f) || (hsy - hr > (float)(VH*S) + 8.0f)))
            {
                lights[n].position = (Vector2){ hsx, hsy };
                lights[n].radius = hr;
                lights[n].color = (Color){ 255, 176, 104, 255 };
                n++;
            }
        }
        g_torchLightCount = torchCount;
    }
#else
    g_torchLightCount = n;
#endif
    return n;
}
#endif

void drawLighting(float t)
{
#if CAVE_LIGHTS
    if (!lightReady) return;
#if CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT
    Color ambient = { 68, 74, 98, 255 };
#else
    Color ambient = { 78, 84, 108, 255 };
#endif
    {
        unsigned char tr = 255, tg = 255, tb = 255;
        worldThemeLight(worldLevelTheme(), &tr, &tg, &tb);
        ambient.r = (unsigned char)(((int)ambient.r*2 + (int)ambient.r*tr/255) / 3);
        ambient.g = (unsigned char)(((int)ambient.g*2 + (int)ambient.g*tg/255) / 3);
        ambient.b = (unsigned char)(((int)ambient.b*2 + (int)ambient.b*tb/255) / 3);
    }
    CaveLight lights[ACTIVE_LIGHT_MAX];
    int n = buildFrameLights(t, lights);
    hal_lightmap_begin(ambient);
    hal_lightmap_draw(lights, n);
    hal_lightmap_end();
    if ((n > 0) && (glowTex.id != 0))
    {
        BeginBlendMode(BLEND_ADDITIVE);
        for (int i = 0; i < g_torchLightCount; i++)
        {
            float r = lights[i].radius;
            unsigned char ga = (unsigned char)clampf(45.0f + (float)lights[i].color.g*0.22f, 0.0f, 115.0f);
            float gr = r*0.40f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, ga });
            gr = r*GLOW_OUTER_R;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*GLOW_OUTER_A) });
#if CAVE_HAVE_WIDE_GLOW
            gr = r*1.15f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*0.16f) });
#endif
        }
        EndBlendMode();
    }
#else
    (void)t;
#endif
}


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
    for (int i = 0; i < torchN; i++)
    {
        const Torch *th = &torches[i];
        float lx, ly, flick;
        float jx = 0.0f, jy = 0.0f;
        float gbase = 150.0f, bbase = 62.0f;
        if (th->type == LIGHT_LAMP)
        {
            float ang = 0.30f*sinf(t*2.6f + th->phase) + 0.09f*sinf(t*5.6f + th->phase*1.7f);
            lx = th->ax + sinf(ang)*(th->chain + 6.0f);
            ly = th->ay + cosf(ang)*(th->chain + 6.0f);
            flick = 0.93f + 0.05f*sinf(t*10.3f + th->phase) + 0.035f*sinf(t*22.7f + th->phase*1.7f) +
                    0.025f*sinf(t*4.3f + th->phase*0.6f);
        }
        else if (th->type == LIGHT_FIRE)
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
        unsigned char gc = (unsigned char)clampf(gbase*k, 0.0f, 255.0f);
        unsigned char bc = (unsigned char)clampf(bbase*k, 0.0f, 255.0f);
#if defined(CAVE_TEST)
        if (i == 0) { dbgLightR = r; dbgLightG = gc; dbgLightB = bc; }
#endif
        if ((sx + r < -8.0f) || (sx - r > (float)(VW*S) + 8.0f) ||
            (sy + r < -8.0f) || (sy - r > (float)(VH*S) + 8.0f)) continue;
        lights[n].position = (Vector2){ sx + jx, sy + jy };
        lights[n].radius = r;
        lights[n].color = (Color){ 255, gc, bc, 255 };
        n++;
    }
#if CAVE_DEPTH && CAVE_DEPTH_HERO_LIGHT
    {
        int torchCount = n;
        if (n < TORCH_MAX + 1)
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
    const Color ambient = { 68, 74, 98, 255 };
#else
    const Color ambient = { 78, 84, 108, 255 };
#endif
    CaveLight lights[TORCH_MAX + 1];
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


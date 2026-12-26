/*
 * psp_2d_lights - P7-S7 (sprint 133) demo: moving 2D lights over a tiled dark scene.
 *
 * Build:
 *   make                  default 600-frame capture run
 *   make FRAMES=0         run until power-off
 *   make LIGHTS=0         no light pass (control arm)
 *   make LIGHTS=8         default 4; 0/1/8/32 used for cost rows
 */

#include <pspkernel.h>
#include <psppower.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "raylib.h"
#include "platforms/rlpsp_light2d.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("psp_2d_lights", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
#define FRAMES 600
#endif
#ifndef LIGHTS
#define LIGHTS 4
#endif
#ifndef VSYNC
#define VSYNC 1
#endif
#ifndef LIGHT2D_DOWNSCALE
#define LIGHT2D_DOWNSCALE 2
#endif
#ifndef LIGHT2D_STAGE_TIMING
#define LIGHT2D_STAGE_TIMING 0
#endif
#ifndef LIGHT2D_ALWAYS
#define LIGHT2D_ALWAYS 0
#endif
#ifndef LIGHT2D_AMBIENT_WHITE
#define LIGHT2D_AMBIENT_WHITE 0
#endif
#ifndef LIGHT2D_FORCE_FALLBACK
#define LIGHT2D_FORCE_FALLBACK 0
#endif
#ifndef LIGHT2D_OFFSCREEN
#define LIGHT2D_OFFSCREEN 0
#endif
#ifndef LIGHT2D_BAKE
#define LIGHT2D_BAKE 0
#endif
#ifndef LIGHT2D_FREEZE_HALF
#define LIGHT2D_FREEZE_HALF 0
#endif
#ifndef LIGHT2D_SHOTHASH
#define LIGHT2D_SHOTHASH 0
#endif

#define TILE 32

int main(void)
{
    InitWindow(480, 272, "psp 2d lights");
    PSP_PROFILE_SELF_REPORT("psp_2d_lights");
    PSP_SetVsync(VSYNC);
    SetTargetFPS(0);

    // P18-S2: static HUD label via the prepared text cache (same vertices as DrawText).
    Font hudFont = GetFontDefault();
    int labelId = (hudFont.texture.id != 0)?
        PSP_TextCacheCreate(hudFont, "2D lights", (Vector2){ 10.0f, 8.0f }, 20.0f, 2.0f, RAYWHITE) : -1;

    PspLight2DTarget target = rlpspLoadLight2DTarget(LIGHT2D_DOWNSCALE);
#if LIGHT2D_FORCE_FALLBACK
    target.ready = 0;
    TraceLog(LOG_INFO, "LIGHTS arm=FALLBACK forced ready=0");
#endif
    Color ambient = LIGHT2D_AMBIENT_WHITE? (Color){ 255, 255, 255, 255 } : (Color){ 70, 70, 84, 255 };
    TraceLog(LOG_INFO, "LIGHTS target ready=%d %dx%d downscale=%d format=%s lights=%d",
             target.ready, target.width, target.height, target.downscale,
             (target.format == 1)? "5650" : "8888", LIGHTS);

#if LIGHT2D_BAKE
    PspLight2DBake bake;
    int baked = 0;
    memset(&bake, 0, sizeof(bake));
#endif
    PspLight2D lights[32];
    Color cols[8] = {
        { 255, 64, 64, 255 }, { 64, 255, 96, 255 }, { 64, 160, 255, 255 }, { 255, 220, 64, 255 },
        { 255, 96, 255, 255 }, { 64, 255, 255, 255 }, { 255, 128, 32, 255 }, { 180, 128, 255, 255 }
    };

    int nLights = LIGHTS;
    if (nLights < 0) nLights = 0;
    if (nLights > 32) nLights = 32;

    double tStart = GetTime();
#if LIGHT2D_STAGE_TIMING
    double stageBegin = 0.0;
    double stageDraw = 0.0;
    double stageEnd = 0.0;
#endif
    int frame = 0;
    for (; (FRAMES <= 0) || (frame < FRAMES); frame++)
    {
        if (LIGHTS > 0)
        {
            float t = (float)frame*0.025f;
            int frozen = (LIGHT2D_BAKE || LIGHT2D_FREEZE_HALF)? (nLights/2) : 0;
            for (int i = 0; i < nLights; i++)
            {
                if ((frame > 0) && (i < frozen)) continue;
                float ph = t + (float)i*0.7f;
                lights[i].position.x = 240.0f + 150.0f*cosf(ph*0.9f) + (float)(i%4)*12.0f;
                lights[i].position.y = 136.0f + 70.0f*sinf(ph*1.3f) + (float)(i/4)*8.0f;
                lights[i].radius = 70.0f + 18.0f*sinf(ph*0.6f);
                lights[i].color = cols[i & 7];
#if LIGHT2D_OFFSCREEN
                if (i >= (nLights/2))
                {
                    lights[i].position.x = -800.0f - 64.0f*(float)i;
                    lights[i].position.y = -800.0f;
                }
#endif
            }
        }

        BeginDrawing();
            ClearBackground((Color){ 24, 28, 40, 255 });

            for (int y = 0; y < 272; y += TILE)
                for (int x = 0; x < 480; x += TILE)
                {
                    int idx = ((x/TILE) + (y/TILE)) & 1;
                    Color c = idx? (Color){ 70, 84, 104, 255 } : (Color){ 54, 66, 84, 255 };
                    DrawRectangle(x, y, TILE - 1, TILE - 1, c);
                }

            if ((LIGHTS > 0) || LIGHT2D_ALWAYS)
            {
#if LIGHT2D_STAGE_TIMING
                double t0 = GetTime();
                rlpspBeginLight2D(&target, ambient);
                double t1 = GetTime();
                rlpspDrawLight2D(&target, lights, nLights);
                double t2 = GetTime();
                rlpspEndLight2D(&target);
                double t3 = GetTime();
                stageBegin += t1 - t0;
                stageDraw += t2 - t1;
                stageEnd += t3 - t2;
#else
#if LIGHT2D_BAKE
                {
                    /* static set = the first half; the moving lights are the dynamic rest */
                    int nStatic = nLights/2;
                    PspLight2D staticL[16];
                    if (nStatic > 16) nStatic = 16;
                    for (int i = 0; i < nStatic; i++) staticL[i] = lights[i];
                    if (!baked)
                    {
                        baked = rlpspBakeLight2D(&bake, &target, ambient, staticL, nStatic);
                    }
                    rlpspBeginBakedLight2D(&target, baked? &bake : NULL, ambient);
                    rlpspDrawLight2D(&target, lights + nStatic, nLights - nStatic);
                    rlpspEndLight2D(&target);
                }
#else
                rlpspBeginLight2D(&target, ambient);
                rlpspDrawLight2D(&target, lights, nLights);
                rlpspEndLight2D(&target);
#endif
#endif
            }

            if (!PSP_TextCacheReplay(labelId)) DrawText("2D lights", 10, 8, 20, RAYWHITE);
            DrawText(TextFormat("LIGHTS=%d frame=%d", LIGHTS, frame), 10, 248, 16, RAYWHITE);
        EndDrawing();

        if ((frame % 60) == 59)
            TraceLog(LOG_INFO, "FRAME %d fps %d", frame + 1, GetFPS());
    }

    double elapsed = GetTime() - tStart;
    double avgMs = (frame > 0)? (elapsed*1000.0)/(double)frame : 0.0;
    TraceLog(LOG_INFO, "STATS frames=%d lights=%d vsync=%d avg_ms=%.3f fps=%.2f",
             frame, LIGHTS, VSYNC, avgMs, (avgMs > 0.0001)? 1000.0/avgMs : 0.0);
#if LIGHT2D_STAGE_TIMING
    if (frame > 0)
    {
        TraceLog(LOG_INFO, "STAGE frames=%d begin_us=%.1f draw_us=%.1f end_us=%.1f total_us=%.1f",
                 frame, (stageBegin*1000000.0)/(double)frame,
                 (stageDraw*1000000.0)/(double)frame,
                 (stageEnd*1000000.0)/(double)frame,
                 ((stageBegin + stageDraw + stageEnd)*1000000.0)/(double)frame);
    }
#endif
    TraceLog(LOG_INFO, "DONE frames %d", frame);
#if LIGHT2D_SHOTHASH
    {
        Image shot = LoadImageFromScreen();
        unsigned int h = 2166136261u;
        if (shot.data != NULL)
        {
            const unsigned char *d = (const unsigned char *)shot.data;
            int bytes = shot.width*shot.height*4;
            for (int i = 0; i < bytes; i++) { h ^= d[i]; h *= 16777619u; }
            UnloadImage(shot);
        }
        TraceLog(LOG_INFO, "SHOTHASH %08x", h);
    }
#endif
#if LIGHT2D_BAKE
    if (baked) rlpspUnloadLight2DBake(&bake);
#endif
    rlpspUnloadLight2DTarget(&target);

    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }

    return 0;
}

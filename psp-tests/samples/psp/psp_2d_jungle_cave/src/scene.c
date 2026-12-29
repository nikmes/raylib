#include "cave.h"
#include "hal/hal.h"

void render_gameplay(float t, int frame)
{
    hal_screen_begin();
    drawBackdrop();
    hal_screen_end();
    drawWorld(t);
    hal_screen_begin();
    drawLighting(t);
#if CAVE_DEPTH && CAVE_DEPTH_MIST
    drawGameplayMist(t);
#endif
#if CAVE_DEPTH && CAVE_DEPTH_FG
    drawForeground(t);
#endif
#if CAVE_HAVE_POLISH_FX
    drawPlayosVignette();
    drawPlayosDust(t, 1);
#endif
    drawHud(t, frame);
    hal_screen_end();
}

void renderScene(float tDraw, int frame)
{
    BeginDrawing();
    hal_frame_begin();
#if defined(CAVE_TEST)
    (void)frame;
    render_gameplay(tDraw, frame);
#else
    if ((gameState == GS_PLAY) || (gameState == GS_DEMO) || (gameState == GS_PAUSE))
    {
        if (!(render3d_is_active() && render3d_render_gameplay(tDraw, frame)))
            render_gameplay(tDraw, frame);
#if CAVE_ATTRACT_DEMO
        if (gameState == GS_DEMO)
        {
            hal_screen_begin();
            drawDemoBadge();
            hal_screen_end();
        }
#endif
        if (gameState == GS_PAUSE)
        {
            hal_screen_begin();
            drawPauseMenu(tDraw);
            hal_screen_end();
        }
    }
    else
    {
        if (!(render3d_is_active() && render3d_render_title(tDraw, frame)))
        {
            hal_screen_begin();
            drawTitleScreen(tDraw, frame);
            hal_screen_end();
        }
    }
#endif
    hal_frame_end();
    EndDrawing();
    hal_frame_post_draw(frame);

#if defined(CAVE_TEST)
    if (((frame % 60) == 0) || (frame == 599))
        TraceLog(LOG_INFO, "CAVE TEST frame=%d pos=(%.1f,%.1f) ground=%d rope=%d chicks=%d/%d potions=%d pots=%d bullets=%d level=%d complete=%d l0=%.0f/%d,%d score=%d",
                 frame, plX, plY, grounded, onRope, chicksGot, chicksTotal, potionsGot, potsBroken,
                 bulletsActiveCount(), levelNo, levelComplete, dbgLightR, dbgLightG, dbgLightB, runScore);
#endif
}

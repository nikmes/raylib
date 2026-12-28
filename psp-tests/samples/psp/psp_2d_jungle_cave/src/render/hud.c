#include "cave.h"

/* ------------------------------------------------------------------------------------------
 * HUD (screen pixels)
 * ---------------------------------------------------------------------------------------- */

void drawHud(float t, int frame)
{
    // horizontal transparent status bar, top-left over the scene (no plate)
    if (hudBarEnabled)
    {
        char buf[32];
        int hx = 10;
        const int hy = 8;
        snprintf(buf, sizeof(buf), "CAVE %02d", levelNo);
        DrawText(buf, hx, hy, 10, (Color){ 255, 232, 176, 240 });
        hx += MeasureText(buf, 10) + 12;
        snprintf(buf, sizeof(buf), "CHICKS %02d/%02d", chicksGot, chicksTotal);
        DrawText(buf, hx, hy, 10, (Color){ 250, 226, 140, 240 });
        hx += MeasureText(buf, 10) + 12;
        snprintf(buf, sizeof(buf), "POTIONS %02d", potionsGot);
        DrawText(buf, hx, hy, 10, (Color){ 222, 178, 248, 235 });
        hx += MeasureText(buf, 10) + 12;
        snprintf(buf, sizeof(buf), "SCORE %05d", runScore);
        DrawText(buf, hx, hy, 10, (Color){ 255, 236, 176, 240 });
        hx += MeasureText(buf, 10) + 12;
#if CAVE_HUD_FPS_WALLCLOCK
        snprintf(buf, sizeof(buf), "%d FPS", (int)(hud_fps_wall + 0.5f));
#else
        snprintf(buf, sizeof(buf), "%d FPS", GetFPS());
#endif
        DrawText(buf, hx, hy, 10, (Color){ 210, 196, 156, 210 });
    }

    // cave intro
    if ((levelMsgT < 1.2f) && !levelComplete)
    {
        int a = (int)(255.0f*clampf(levelMsgT/0.2f, 0.0f, 1.0f));
        DrawText(TextFormat("CAVE %d", levelNo), 200, 60, 18, (Color){ 255, 240, 190, (unsigned char)a });
    }

    // completion overlay
    if (levelComplete)
    {
        DrawRectangle(0, 88, VW*S, 96, (Color){ 6, 10, 18, 190 });
        DrawRectangleLines(52, 94, 376, 84, (Color){ 226, 196, 112, 190 });
        DrawText("ALL CHICKS FOUND!", 146, 102, 20, (Color){ 255, 232, 150, 255 });
        DrawText(TextFormat("CAVE %d COMPLETE   POTIONS %02d   SCORE %05d", levelNo, potionsGot, runScore),
                 112, 132, 10, (Color){ 240, 230, 200, 240 });
        if (((frame/15) & 1) == 0)
            DrawText(CAVE_NEXT_CAVE_HINT, 164, 150, 10, (Color){ 255, 236, 180, 230 });
    }
    (void)t;
}


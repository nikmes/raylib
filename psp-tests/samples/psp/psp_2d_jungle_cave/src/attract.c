#include "cave.h"
#include "attract.h"

#if CAVE_ATTRACT_DEMO

/* Demo-local forced collect (testForceCollectAll only exists under CAVE_TEST). Only used by
 * the attract script to showcase the cave-complete/next-cave transition; highscore/save are
 * guarded while gameState == GS_DEMO. */
static void attractForceCollectAll(void)
{
    worldForceCollectAllChicks();
    caveLogSpool(LOG_INFO, "CAVE demo collect chicks=%d/%d", chicksGot, chicksTotal);
}

void startAttractDemo(void)
{
    gameState = GS_DEMO;
    g_ui.demoTicks = 0;
    levelNo = 1;
    runScore = 0;
    caveGenerate(CAVE_DEMO_SEED);
#if CAVE_ZOOM
    zoomPreset = 1;
    viewZoom = viewZoomRender = ZOOM*ZOOM_PRESETS[zoomPreset];
#endif
    setBackdropFilter(0);
    caveLogSpool(LOG_INFO, "CAVE demo start seed=%08x", (unsigned int)CAVE_DEMO_SEED);
}

CaveInput demoInput(int tick)
{
    CaveInput in = { 0 };
    /* ticks 0..599 mirror the CAVE_TEST start-room script (fixed seed 0x5EED1234) */
    if ((tick >= 5) && (tick <= 8)) in.shootHeld = 1;
    if ((tick >= 20) && (tick <= 70)) in.right = 1;
    if ((tick >= 75) && (tick <= 84)) in.left = 1;
    if ((tick >= 88) && (tick <= 135)) in.up = 1;
    if (tick == 140) { in.jumpPressed = 1; in.jumpHeld = 1; }
    if ((tick >= 140) && (tick <= 151)) in.right = 1;
    if ((tick >= 165) && (tick <= 185)) in.right = 1;
    if ((tick >= 195) && (tick <= 198)) in.shootHeld = 1;
    if ((tick >= 210) && (tick <= 227)) in.left = 1;
    if ((tick >= 255) && (tick <= 300)) in.up = 1;
    if ((tick >= 305) && (tick <= 308)) in.shootHeld = 1;
    if (tick == 315) { in.jumpPressed = 1; in.jumpHeld = 1; }
    if (tick == 365) { in.jumpPressed = 1; in.jumpHeld = 1; }
    if ((tick >= 400) && (tick <= 540)) in.right = 1;
    /* 600..1239: second cave roam; 1240/1265 force-complete + next cave; 1265..1799 roam */
    if ((tick >= 600) && (tick < 1240))
    {
        int c = (tick - 600) % 320;
        if (c < 70) in.right = 1;
        else if ((c == 70) || (c == 190)) { in.jumpPressed = 1; in.jumpHeld = 1; }
        else if ((c > 70) && (c < 85)) { in.jumpHeld = 1; in.right = 1; }
        else if ((c >= 90) && (c < 150))
        {
            in.right = 1;
            if ((c % 24) == 0) in.shootHeld = 1;
        }
        else if ((c >= 150) && (c < 190)) in.left = 1;
        else if ((c >= 190) && (c < 250)) { in.jumpHeld = 1; in.right = 1; }
        else if ((c >= 250) && (c < 285)) in.left = 1;
        else if ((c >= 285) && (c < 300)) in.shootHeld = 1;
        else if ((c >= 300) && (c < 320)) in.up = 1;
    }
    else if ((tick >= 1265) && (tick < 1800))
    {
        int c = (tick - 1265) % 300;
        if (c < 80) in.right = 1;
        else if ((c == 80) || (c == 170)) { in.jumpPressed = 1; in.jumpHeld = 1; }
        else if ((c > 80) && (c < 100)) { in.jumpHeld = 1; in.right = 1; }
        else if ((c >= 110) && (c < 170))
        {
            in.right = 1;
            if ((c % 22) == 0) in.shootHeld = 1;
        }
        else if ((c >= 170) && (c < 220)) { in.jumpHeld = 1; in.left = 1; }
        else if ((c >= 220) && (c < 260)) in.left = 1;
        else if ((c >= 260) && (c < 280)) in.shootHeld = 1;
        else if ((c >= 280) && (c < 300)) in.up = 1;
    }
    return in;
}

void updateAttractDemo(float dt, const CaveInput *realInput)
{
    if (inputAny(realInput))
    {
        endAttractDemo("input");
        return;
    }
    if ((g_ui.demoTicks == 340) || (g_ui.demoTicks == 1240)) attractForceCollectAll();
    CaveInput in = demoInput(g_ui.demoTicks);
    updateGame(dt, &in);
    g_ui.demoTicks++;
    if (g_ui.demoTicks >= CAVE_DEMO_PLAY_TICKS) endAttractDemo("timeout");
}

void endAttractDemo(const char *reason)
{
    gameState = GS_TITLE;
    g_ui.demoTicks = 0;
    g_ui.titleIdleTicks = 0;
    runScore = 0;
    setBackdropFilter(1);
    menuSel = 0;
    creditsIntro = 0.0f;
    creditsScroll = 0.0f;
    if (creditsFontSmooth)
    {
        SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_POINT);
        creditsFontSmooth = 0;
    }
    jumpCut = 0;
    caveLogSpool(LOG_INFO, "CAVE demo end reason=%s", (reason != NULL)? reason : "unknown");
}

void drawDemoBadge(void)
{
    const char *txt = "DEMO";
    int w = MeasureText(txt, 10);
    int x = VW*S - w - 10;
    DrawText(txt, x + 1, 9, 10, (Color){ 8, 10, 16, 170 });
    DrawText(txt, x, 8, 10, (Color){ 255, 238, 176, 225 });
}

#endif /* CAVE_ATTRACT_DEMO */

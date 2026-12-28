#include "state.h"

#undef levelNo
#undef grounded
#undef face
#undef fxSeed
#undef viewZoom
#undef viewZoomRender
#undef zoomPreset
#undef hud_fps_wall
#undef gameState
#undef hudBarEnabled
#undef musicEnabled
#undef sfxEnabled

CaveGame   g_game;
CaveRender g_render;
CaveAssets g_assets;
CaveUi     g_ui;

void cave_state_init(void)
{
    memset(&g_game, 0, sizeof(g_game));
    memset(&g_render, 0, sizeof(g_render));
    memset(&g_assets, 0, sizeof(g_assets));
    memset(&g_ui, 0, sizeof(g_ui));
    g_game.levelNo = 1;
    g_game.grounded = 1;
    g_game.face = 1;
    g_game.fxSeed = 1u;
    g_render.viewZoom = ZOOM;
    g_render.viewZoomRender = ZOOM;
#if CAVE_ZOOM
    g_render.zoomPreset = CAVE_ZOOM_TEST_INDEX;
#else
    g_render.zoomPreset = 1;
#endif
    g_render.hud_fps_wall = 60.0f;
    g_ui.gameState = GS_TITLE;
    g_ui.hudBarEnabled = 1;
    g_ui.musicEnabled = 0;
    g_ui.sfxEnabled = 0;
}

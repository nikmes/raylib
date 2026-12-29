#include "state.h"
#include <stdarg.h>

#undef levelNo
#undef gridW
#undef gridH
#undef worldW
#undef worldH
#undef roomCount
#undef edgeCount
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

#if CAVE_DEFER_LOGS
#define CAVE_LOGQ_N 32
#define CAVE_LOGQ_LEN 256
static struct { int level; char msg[CAVE_LOGQ_LEN]; } s_logq[CAVE_LOGQ_N];
static int s_logqHead;
static int s_logqCount;

void caveLogSpool(int level, const char *fmt, ...)
{
    if (fmt == NULL) return;
    char buf[CAVE_LOGQ_LEN];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (s_logqCount >= CAVE_LOGQ_N)
    {
        s_logqHead = (s_logqHead + 1) % CAVE_LOGQ_N;
        s_logqCount--;
    }
    int idx = (s_logqHead + s_logqCount) % CAVE_LOGQ_N;
    s_logq[idx].level = level;
    memcpy(s_logq[idx].msg, buf, sizeof(buf));
    s_logqCount++;
}

void caveLogFlushOne(void)
{
    if (s_logqCount <= 0) return;
    int idx = s_logqHead;
    int level = s_logq[idx].level;
    char buf[CAVE_LOGQ_LEN];
    memcpy(buf, s_logq[idx].msg, sizeof(buf));
    s_logqHead = (s_logqHead + 1) % CAVE_LOGQ_N;
    s_logqCount--;
    TraceLog(level, "%s", buf);
}

void caveLogFlushAll(void)
{
    while (s_logqCount > 0) caveLogFlushOne();
}
#endif

void cave_state_init(void)
{
    memset(&g_game, 0, sizeof(g_game));
    memset(&g_render, 0, sizeof(g_render));
    memset(&g_assets, 0, sizeof(g_assets));
    memset(&g_ui, 0, sizeof(g_ui));
    g_game.levelNo = 1;
    {
        int rx, ry;
        caveLevelGridFor(1, &rx, &ry);
        g_game.gridW = rx; g_game.gridH = ry;
        for (int i = 0; i < CAVE_MAX_ROOMS_X; i++) g_game.colW[i] = ROOM_W_MIN;
        for (int i = 0; i < CAVE_MAX_ROOMS_Y; i++) g_game.rowH[i] = ROOM_H_MIN;
        g_game.colX0[0] = 0; g_game.rowY0[0] = 0;
        for (int i = 0; i < rx; i++) g_game.colX0[i + 1] = g_game.colX0[i] + ROOM_W_MIN;
        for (int i = 0; i < ry; i++) g_game.rowY0[i + 1] = g_game.rowY0[i] + ROOM_H_MIN;
        g_game.worldW = g_game.colX0[rx]; g_game.worldH = g_game.rowY0[ry];
        g_game.roomCount = rx*ry;
        g_game.edgeCount = ry*(rx - 1) + rx*(ry - 1);
        g_game.chunkGridW = rx/CHUNK_ROOMS_X;
        g_game.chunkGridH = ry/CHUNK_ROOMS_Y;
        for (int i = 0; i < CHUNK_ACTIVE_N; i++) g_game.activeMap[i] = -1;
    }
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
    g_ui.render3d = 0;
}

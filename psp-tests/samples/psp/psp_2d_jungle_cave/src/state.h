#ifndef CAVE_STATE_H
#define CAVE_STATE_H

#include "core.h"

typedef struct {
    int gridW, gridH, worldW, worldH, roomCount, edgeCount, roomConnected;
    /* Variable room layout: per-axis widths/heights + 32-bit tile origin prefixes. */
    unsigned char colW[CAVE_MAX_ROOMS_X];
    unsigned char rowH[CAVE_MAX_ROOMS_Y];
    int colX0[CAVE_MAX_ROOMS_X + 1];
    int rowY0[CAVE_MAX_ROOMS_Y + 1];
    /* Sparse delta LRU (no dense per-room arrays). */
    DeltaSlot deltaSlots[CAVE_DELTA_SLOTS];
    unsigned int deltaClock;
    unsigned int deltaTag;
    CaveChunk chunks[CHUNK_ACTIVE_N];
    CavePrefetchChunk prefetch[CHUNK_PREFETCH_SLOTS];
    int activeMap[CHUNK_ACTIVE_N];
    int chunkCx, chunkCy, chunkGridW, chunkGridH;
    unsigned int chunkStamp;
    int chunkGenCount, chunkCacheHit, chunkCacheMiss, chunkEvictCount, chunkOverflowWarned;
    int potionsTotalLevel, torchTotalLevel, decoTotalLevel, dripTotalLevel, potTotalLevel;
    int chicksTotal, chicksGot, chicksRequired, chicksAllCollected;
    int potionsGot;
    int potsBroken;
    unsigned int lf;
    unsigned int lseed;
    unsigned int levelSig;
    unsigned int bootSeed;
    int levelNo;
    LevelPlan levelPlan;
    float plX, plY, plVx, plVy;
    int grounded, onRope, ropeGrabLock, ropeCol;
    float ropeCenterX, ropeTopY, ropeBotY;
    int face, jumpCut;
    float animDist, animT, ropeAnim;
    int ropeClimb;
    float runDustAcc;
    int camInit;
    float shootCooldown, shootFlash;
    Bullet bullets[BULLET_MAX];
    Fx fx[FX_MAX];
    int fxN;
    unsigned int fxSeed;
    int levelComplete;
    float completeT;
    float levelMsgT;
    int climbKind, climbTopRow;
    RopePbd ropes[ROPE_PBD_CHAINS];
    HangPbd hangChains[HANG_PBD_MAX];
    int runScore, highScore, highCave;
} CaveGame;

typedef struct {
    float camTX, camTY;
    float camTargetL, camTargetT;
    float camSmoothL, camSmoothT;
    float camVelL, camVelT;
    float camPrevSmoothL, camPrevSmoothT;
    float viewZoom;
    float viewZoomRender;
    int zoomPreset;
    float rPlX, rPlY;
    float rBulletX[BULLET_MAX], rBulletY[BULLET_MAX];
    float rFxX[FX_MAX], rFxY[FX_MAX];
    CavePrevState rprev;
    int g_torchLightCount;
    float dbgLightR;
    int dbgLightG, dbgLightB;
    float hud_fps_wall;
    DepthSortItem s_depthSort[DEPTH_SORT_MAX];
} CaveRender;

typedef struct {
    Image atlasImg;
    Texture2D atlas;
    Texture2D bgLayer[BG_LAYERS];
    Texture2D fgTex;
    Texture2D glowTex;
    Texture2D titleTex;
    Texture2D fogTex;
    Texture2D vignetteTex;
    int lightReady;
} CaveAssets;

typedef struct {
    int gameState;
    int menuSel, optSel;
    int musicEnabled, sfxEnabled, hudBarEnabled;
    int render3d;
    float creditsScroll, creditsIntro;
    int creditsFontSmooth;
    float titleWindTravel;
    PbdChain titleChains[3];
    float rTitleWindTravel, rCreditsIntro, rCreditsScroll;
    float rprevCreditsIntro, rprevCreditsScroll, rprevTitleWindTravel;
    int titleIdleTicks;
    int demoTicks;
    int pauseSel, pauseOptSel, pauseSub;
} CaveUi;

extern CaveGame   g_game;
extern CaveRender g_render;
extern CaveAssets g_assets;
extern CaveUi     g_ui;

void cave_state_init(void);

/* Internal shorthand: existing code keeps its original names and resolves to the state
 * structs above. New code should prefer explicit g_* access. */
#define gridW        (g_game.gridW)
#define gridH        (g_game.gridH)
#define worldW       (g_game.worldW)
#define worldH       (g_game.worldH)
#define roomCount    (g_game.roomCount)
#define edgeCount    (g_game.edgeCount)
#define lf           (g_game.lf)
#define lseed        (g_game.lseed)
#define bootSeed     (g_game.bootSeed)
#define levelNo      (g_game.levelNo)
#define plX          (g_game.plX)
#define plY          (g_game.plY)
#define plVx         (g_game.plVx)
#define plVy         (g_game.plVy)
#define grounded     (g_game.grounded)
#define onRope       (g_game.onRope)
#define ropeGrabLock (g_game.ropeGrabLock)
#define ropeCol      (g_game.ropeCol)
#define ropeCenterX  (g_game.ropeCenterX)
#define ropeTopY     (g_game.ropeTopY)
#define ropeBotY     (g_game.ropeBotY)
#define face         (g_game.face)
#define jumpCut      (g_game.jumpCut)
#define animDist     (g_game.animDist)
#define animT        (g_game.animT)
#define ropeAnim     (g_game.ropeAnim)
#define ropeClimb    (g_game.ropeClimb)
#define runDustAcc   (g_game.runDustAcc)
#define camInit      (g_game.camInit)
#define shootCooldown (g_game.shootCooldown)
#define shootFlash   (g_game.shootFlash)
#define chicksTotal  (g_game.chicksTotal)
#define chicksGot    (g_game.chicksGot)
#define chicksRequired (g_game.chicksRequired)
#define chicksAllCollected (g_game.chicksAllCollected)
#define potionsGot   (g_game.potionsGot)
#define potsBroken   (g_game.potsBroken)
#define bullets      (g_game.bullets)
#define fx           (g_game.fx)
#define fxN          (g_game.fxN)
#define fxSeed       (g_game.fxSeed)
#define levelComplete (g_game.levelComplete)
#define completeT    (g_game.completeT)
#define levelMsgT    (g_game.levelMsgT)
#define climbKind    (g_game.climbKind)
#define climbTopRow  (g_game.climbTopRow)
#define runScore     (g_game.runScore)
#define highScore    (g_game.highScore)
#define highCave     (g_game.highCave)

#define camTX        (g_render.camTX)
#define camTY        (g_render.camTY)
#define camTargetL   (g_render.camTargetL)
#define camTargetT   (g_render.camTargetT)
#define camSmoothL   (g_render.camSmoothL)
#define camSmoothT   (g_render.camSmoothT)
#define camVelL      (g_render.camVelL)
#define camVelT      (g_render.camVelT)
#define camPrevSmoothL (g_render.camPrevSmoothL)
#define camPrevSmoothT (g_render.camPrevSmoothT)
#define viewZoom     (g_render.viewZoom)
#define viewZoomRender (g_render.viewZoomRender)
#define zoomPreset   (g_render.zoomPreset)
#define rPlX         (g_render.rPlX)
#define rPlY         (g_render.rPlY)
#define rBulletX     (g_render.rBulletX)
#define rBulletY     (g_render.rBulletY)
#define rFxX         (g_render.rFxX)
#define rFxY         (g_render.rFxY)
#define rprev        (g_render.rprev)
#define g_torchLightCount (g_render.g_torchLightCount)
#define dbgLightR    (g_render.dbgLightR)
#define dbgLightG    (g_render.dbgLightG)
#define dbgLightB    (g_render.dbgLightB)
#define hud_fps_wall (g_render.hud_fps_wall)
#define s_depthSort  (g_render.s_depthSort)

#define atlasImg     (g_assets.atlasImg)
#define atlas        (g_assets.atlas)
#define bgLayer      (g_assets.bgLayer)
#define fgTex        (g_assets.fgTex)
#define glowTex      (g_assets.glowTex)
#define titleTex     (g_assets.titleTex)
#define fogTex       (g_assets.fogTex)
#define vignetteTex  (g_assets.vignetteTex)
#define lightReady   (g_assets.lightReady)

#define gameState    (g_ui.gameState)
#define menuSel      (g_ui.menuSel)
#define optSel       (g_ui.optSel)
#define musicEnabled (g_ui.musicEnabled)
#define sfxEnabled   (g_ui.sfxEnabled)
#define hudBarEnabled (g_ui.hudBarEnabled)
#define creditsScroll (g_ui.creditsScroll)
#define creditsIntro (g_ui.creditsIntro)
#define creditsFontSmooth (g_ui.creditsFontSmooth)
#define titleWindTravel (g_ui.titleWindTravel)
#define rTitleWindTravel (g_ui.rTitleWindTravel)
#define rCreditsIntro (g_ui.rCreditsIntro)
#define rCreditsScroll (g_ui.rCreditsScroll)
#define rprevCreditsIntro (g_ui.rprevCreditsIntro)
#define rprevCreditsScroll (g_ui.rprevCreditsScroll)
#define rprevTitleWindTravel (g_ui.rprevTitleWindTravel)

#endif /* CAVE_STATE_H */

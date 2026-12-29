#ifndef CAVE_RENDER_H
#define CAVE_RENDER_H

#include "core.h"
#include "state.h"
#include "hal/hal.h"

float snap_layer_px(float px, float texelLogicalPx);
float bgWrapDx(float x, float c);
float bgDx(int x);
float bgDy(int y);
void bgColumn(unsigned char rk[BG_H][BG_W], float cx, float hw, float ph);
void bgSpike(unsigned char rk[BG_H][BG_W], float cx, float hw, float len, int fromTop, float ph);
void bgMask(int layer, unsigned char rk[BG_H][BG_W]);
void bgPaint(int layer, const unsigned char rk[BG_H][BG_W], Color *p);
void buildBackdropTextures(void);
void setBackdropFilter(int bilinear);
void drawBackdropGradient(void);
void drawBackdropLayers(float t, float driftScale);
void drawBackdrop(void);
void fgMark(unsigned char m[FG_DESIGN_H][FG_DESIGN_W], int x, int y);
void buildForegroundTexture(void);
void drawForeground(float t);
void drawPotionSprite(const Pickup *p, int seed, float t);
void drawChickSprite(const Pickup *p, int seed, float t);
void drawBulletSprites(void);
void drawFxSprites(void);
void drawPlayerSprite(float t);
float floor_y_below(float x, float y);
float depth_snap_x(float v);
void drawGroundShadow(float cx, float cy, float dcx, float w, float a0);
void sortDepthItems(DepthSortItem *a, int n);
void drawWorld(float t);
void buildGlowTexture(void);
int buildFrameLights(float t, CaveLight *lights);
void drawLighting(float t);
void drawHud(float t, int frame);
float fogLattice(int ix, int iy, int period, unsigned int seed);
float fogNoise2(float x, float y, int period, unsigned int seed);
void buildFogTexture(void);
void buildPlayosVignetteTexture(void);
void drawPlayosVignette(void);
void drawPlayosDust(float t, int depth);
void drawGameplayMist(float t);
void render_gameplay(float t, int frame);
void renderScene(float tDraw, int frame);
#endif /* CAVE_RENDER_H */

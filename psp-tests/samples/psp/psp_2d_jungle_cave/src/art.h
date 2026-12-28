#ifndef CAVE_ART_H
#define CAVE_ART_H

#include "core.h"
#include "state.h"

#define ROCK_TW 24
typedef struct { short cx, cy, rx, ry; unsigned char kind; } RockCobble;

extern const Rectangle rcRockFill[4];
extern const Rectangle rcPlat;
extern const Rectangle rcRope;
extern const Rectangle rcLadder;
extern const Rectangle rcPot;
extern const Rectangle rcCamp[2];
extern const Rectangle rcWallTorch[4];
extern const Rectangle rcLamp;
extern const Rectangle rcVine[2];
extern const Rectangle rcGrass[3];
extern const Rectangle rcMoss[2];
extern const Rectangle rcSkel[2];
extern const Rectangle rcChest[2];
extern const Rectangle rcChick[2];
extern const Rectangle rcPotion;

void apx(int x, int y, Color c);
void arect(int x, int y, int w, int h, Color c);
void aellipse(int cx, int cy, int rx, int ry, Color c, float soft);
void aOutline(int x0, int y0, int w, int h, Color oc);
void heroLantern(int ox, int oy, int dy);
void heroShovel(int ox, int oy, int dy);
void heroBodyUpper(int ox, int oy, int uy);
void heroArmBackDown(int ox, int oy, int uy);
void heroArmFrontShovel(int ox, int oy, int uy);
void heroHand(int ox, int oy, int x, int y);
void heroArmsSleeves(int ox, int oy, int uy);
void genPlayerFrame(int ox, int oy, int frame);
void genIdleFrame(int ox, int oy, int frame);
void genPlayerIdleFrame(int ox, int oy, int frame);
void genPlayerClimbAlt(int ox, int oy);
unsigned int rockLcg(unsigned int *st);
int rockCobbleHit(const RockCobble *c, int x, int y);
void rockCobbleDraw(Color img[ROCK_TW][ROCK_TW], const RockCobble *c, const Color pal[4]);
void rockFillGen(Color out[18][18], int variant);
void rockEdgeGen(int mask, int variant);
void genTiles(void);
void aleaf(int ox, int oy, int x, int y, int dir, Color lt, Color md, Color dk);
void genDecor(void);
void buildAtlas(void);
Rectangle rcRockEdge(int mask, int variant);
#endif /* CAVE_ART_H */

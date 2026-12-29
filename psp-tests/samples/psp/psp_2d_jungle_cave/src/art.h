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
/* Generated decorative-object pixel art (15x15 art -> 10x10 world at 1.5x detail). */
#define ART_CRATE 0
#define ART_BARREL 3
#define ART_BOTTLE 6
#define ART_BOOK 9
#define ART_BANNER 12
#define ART_CRYSTAL 15
#define ART_MUSHROOM 18
#define ART_BRAZIER 21
#define ART_TORCH 24
#define ART_SKULL 27
#define ART_BONES 29
#define ART_COBWEB 32
#define ART_ROCK 35
#define ART_POT 38
#define ART_CHEST_OPEN 40
Rectangle rcDecoArt(int id);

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

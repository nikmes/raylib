#ifndef CAVE_WORLD_H
#define CAVE_WORLD_H

#include "core.h"
#include "state.h"

void validateTemplates(void);
unsigned int rnd32(void);
float frnd(void);
unsigned char tileAt(int c, int r);
void fxSpawn(float x, float y, float vx, float vy, float life, Color col);
void breakPot(int c, int r);
void caveGenerate(unsigned int seed);
void nextLevel(void);
void moveX(float dx);
void moveY(float dy);
int findRopeOverlap(void);
void ropePbdReset(void);
void ropePbdUpdate(float dt);
float ropePbdOffsetAt(int c, int r);
const RopePbd *ropePbdFindChain(int col, int row);
void lampPbdUpdate(float dt);
void hangPbdUpdate(float dt);
const HangPbd *hangPbdFind(float x, float y);
float levelWindAt(float t, float x, float y);
void spawnBullet(void);
int bulletsActiveCount(void);
void updateBullets(float dt);
void breakPotsTouchingPlayer(void);
void collectPickups(void);
void updateFx(float dt);
#endif /* CAVE_WORLD_H */

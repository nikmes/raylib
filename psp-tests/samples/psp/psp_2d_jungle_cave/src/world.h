#ifndef CAVE_WORLD_H
#define CAVE_WORLD_H

#include "core.h"
#include "state.h"

void validateTemplates(void);
unsigned int rnd32(void);
float frnd(void);
unsigned char tileAt(int c, int r);
void fxSpawn(float x, float y, float vx, float vy, float life, Color col);
void spawnChick(int gc, int gr);
void spawnPotion(float x, float y);
void spawnPotionCell(int gc, int gr);
int ufFind(int x);
void applyTemplate(int rx, int ry, int ti);
void buildEdges(void);
void breakPot(int c, int r);
void addDeco(int gc, int gr, int type, int variant);
void addLight(int gc, int gr, int type, int facing);
void caveGenerate(unsigned int seed);
void nextLevel(void);
void moveX(float dx);
void moveY(float dy);
int findRopeOverlap(void);
void spawnBullet(void);
int bulletsActiveCount(void);
void updateBullets(float dt);
void breakPotsTouchingPlayer(void);
void collectPickups(void);
void updateFx(float dt);
#endif /* CAVE_WORLD_H */

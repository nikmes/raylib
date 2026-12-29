#ifndef CAVE_CHUNK_H
#define CAVE_CHUNK_H

#include "core.h"

/* Chunked procedural world streaming (sprint-022) + stateless world oracle (sprint-023). */

typedef struct {
    int templateId;
    int chickN;
    int potionN;
    int templatePotN;
    int extraPotN;
    int potN;
    int lightN;
    int decoN;
    int dripN;
} RoomManifest;

void worldInitLevel(void);
void worldFreeLevel(void);
void worldUpdateStreaming(float px, float py);
void worldFlushChunkStore(void);

int  worldRoomW(int rx);
int  worldRoomH(int ry);
int  worldRoomColOfTile(int c);
int  worldRoomRowOfTile(int r);
int  worldChunkTileW(int ccx);
int  worldChunkTileH(int ccy);
unsigned char roomExitsFor(unsigned int seed, int gw, int gh, int rx, int ry);
unsigned char roomFinalExitsFor(unsigned int seed, int gw, int gh, int rx, int ry);
unsigned char worldRoomFinalExits(int rx, int ry);
RoomManifest roomManifestFor(int rx, int ry);
int worldRoomVerifyManifest(int rx, int ry);

/* Sprint 024: themes, roles, clusters, landmarks and doorway/bridge dressing queries. */
int  worldRoomRole(int rx, int ry);
int  worldRoomTheme(int rx, int ry);
int  worldLevelTheme(void);
const char *worldThemeName(int theme);
const char *worldRoleName(int role);
int  worldThemeTint(int theme, unsigned char *r, unsigned char *g, unsigned char *b);
int  worldThemeLight(int theme, unsigned char *r, unsigned char *g, unsigned char *b);
int  worldRoomMergedSeam(int rx, int ry, int dir);
int  worldRoomClusterBits(int ccx, int ccy);
unsigned int edgeDressingFor(unsigned int seed, int axis, int ex, int ey);
int  worldRoomEdgeStyle(int rx, int ry, int dir);
int  worldRoomConnectorKind(int rx, int ry, int dir);   /* 0 timber frame, 1 top iron bar */
const LevelPlan *worldLevelPlan(void);

int  worldTileAt(int c, int r);
void worldSetTile(int c, int r, unsigned char t);
CaveChunk *worldChunkForTile(int c, int r, int *lx, int *ly);

int  worldRoomCellOf(int c, int r, int *roomIdx, int *cellIdx);
int  roomDeltaGet(const unsigned char *mask, int cellIdx);
void roomDeltaSet(unsigned char *mask, int cellIdx);
void worldMarkPotBroken(int roomIdx, int cellIdx);
void worldMarkPickupTaken(const Pickup *p, int isPotion);
void worldForceCollectAllChicks(void);
int  worldPotDropRule(int c, int r);

CaveChunk *worldChunkForRoom(int roomIdx);
void worldChunkAddPotion(CaveChunk *ch, float x, float y, unsigned int roomIdx, unsigned char cell);
void worldDeltaFlushStep(void);
DeltaSlot *worldDeltaSlotPeek(unsigned int roomIdx);

#endif /* CAVE_CHUNK_H */

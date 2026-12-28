#ifndef CAVE_GAME_H
#define CAVE_GAME_H

#include "core.h"
#include "state.h"

void startNewRun(void);
void updateGame(float dt, const CaveInput *in);
#endif /* CAVE_GAME_H */

#ifndef CAVE_UI_PAUSE_H
#define CAVE_UI_PAUSE_H

#include "core.h"

void openPauseMenu(const CaveInput *in);
void updatePauseMenu(float dt, const CaveInput *in);
void drawPauseMenu(float t);

#endif /* CAVE_UI_PAUSE_H */

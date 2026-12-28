#ifndef CAVE_INPUT_H
#define CAVE_INPUT_H

#include "core.h"

CaveInput readInput(void);
CaveInput readInputLatched(int jumpP, int nextP, int backP, int zoomOutP, int zoomInP);
#endif /* CAVE_INPUT_H */

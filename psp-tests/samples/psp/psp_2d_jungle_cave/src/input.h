#ifndef CAVE_INPUT_H
#define CAVE_INPUT_H

#include "core.h"

CaveInput readInput(void);
CaveInput readInputLatched(int jumpP, int nextP, int backP, int menuP, int zoomOutP, int zoomInP);
int inputAny(const CaveInput *in);
#endif /* CAVE_INPUT_H */

#ifndef CAVE_UI_TITLE_H
#define CAVE_UI_TITLE_H

#include "core.h"
#include "state.h"

const char *const *titleGlyph(char ch);
void buildTitleTexture(void);
void render_title_snapshot(void);
void render_title_prepare(float a, int lerpOk);
void updateTitle(float dt, const CaveInput *in, float t);
void drawTitleScreen(float t, int frame);
#endif /* CAVE_UI_TITLE_H */

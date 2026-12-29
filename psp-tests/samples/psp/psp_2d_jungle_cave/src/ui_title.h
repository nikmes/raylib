#ifndef CAVE_UI_TITLE_H
#define CAVE_UI_TITLE_H

#include "core.h"
#include "state.h"

const char *const *titleGlyph(char ch);
void buildTitleTexture(void);
void render_title_snapshot(void);
void render_title_prepare(float a, int lerpOk);
void updateTitle(float dt, const CaveInput *in, float t);
float title_wind_at(float t);
float title_flash_at(float t);
float title_lamp_angle(void);
void title_lamp_pose(float *tx, float *ty, float *ang);
int ui_option_count(void);
void ui_option_label(int idx, char *buf, int n);
void ui_toggle_option(int idx);
void drawTitleScreen(float t, int frame);
void drawTitleUiOverlay(float t, int frame);
#if CAVE_RENDER3D
void drawTitle3DBackdrop2D(float t, int frame);
void drawTitle3DOverlay2D(float t, int frame);
#endif
#endif /* CAVE_UI_TITLE_H */

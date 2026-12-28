#ifndef CAVE_AUDIO_H
#define CAVE_AUDIO_H

#include "core.h"

void audio_init(void);
void audio_close(void);
void audio_apply_settings(void);
void audio_update(void);
void audio_set_active(int active);
void audio_play_jump(void);
void audio_play_coin(void);
void audio_play_thunder(void);

#endif /* CAVE_AUDIO_H */

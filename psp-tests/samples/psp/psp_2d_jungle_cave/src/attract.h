#ifndef CAVE_ATTRACT_H
#define CAVE_ATTRACT_H

#include "core.h"

/* sprint-014: idle title attract/self-play demo (60 s idle -> 30 s demo -> title).
 * Seconds are compile-time overridable (CMake/Make cache vars) and converted to integer
 * 60 Hz logic-tick thresholds so 120 Hz interpolation and float drift cannot skew timing. */
#ifndef CAVE_DEMO_IDLE_SEC
    #define CAVE_DEMO_IDLE_SEC 60.0f
#endif
#ifndef CAVE_DEMO_PLAY_SEC
    #define CAVE_DEMO_PLAY_SEC 30.0f
#endif
#ifndef CAVE_DEMO_SEED
    #define CAVE_DEMO_SEED 0x5EED1234u
#endif
#define CAVE_DEMO_IDLE_TICKS ((int)((CAVE_DEMO_IDLE_SEC)*60.0f + 0.5f))
#define CAVE_DEMO_PLAY_TICKS ((int)((CAVE_DEMO_PLAY_SEC)*60.0f + 0.5f))

#if CAVE_ATTRACT_DEMO
void startAttractDemo(void);
void updateAttractDemo(float dt, const CaveInput *realInput);
void endAttractDemo(const char *reason);
CaveInput demoInput(int tick);
void drawDemoBadge(void);
#endif

#endif /* CAVE_ATTRACT_H */

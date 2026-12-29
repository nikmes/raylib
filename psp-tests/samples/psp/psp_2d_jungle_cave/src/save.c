#include "cave.h"
#include "save.h"
#include "hal/hal.h"

void loadHighScore(void)
{
#if !defined(CAVE_TEST)
    char path[512];
    int v[2] = { 0, 0 };
    if (hal_save_read(v, (int)sizeof(v), path, (int)sizeof(path)) == (int)sizeof(v))
    {
        if (v[0] > highScore) highScore = v[0];
        if ((v[1] > highCave) && (v[1] < 1000)) highCave = v[1];
#if CAVE_SAVE_LOG
        TraceLog(LOG_INFO, "CAVE highscore loaded score=%d cave=%d path=%s", highScore, highCave, path);
#endif
    }
#else
    (void)0;
#endif
}

void saveHighScore(void)
{
#if !defined(CAVE_TEST)
    if (gameState == GS_DEMO) return;
    char path[512];
    int v[2] = { highScore, highCave };
    int n = hal_save_write(v, (int)sizeof(v), path, (int)sizeof(path));
#if CAVE_SAVE_LOG
    if (n == (int)sizeof(v))
        TraceLog(LOG_INFO, "CAVE highscore saved score=%d cave=%d path=%s", highScore, highCave, path);
    else if (path[0] != '\0')
        TraceLog(LOG_WARNING, "CAVE highscore save failed path=%s", path);
#else
    (void)n;
#endif
#else
    (void)0;
#endif
}

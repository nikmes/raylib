#include <pspkernel.h>
#include "raylib.h"
#include "samples.h"
#include "rlgl.h"
#include <string.h>
#include <stdio.h>

PSP_MODULE_INFO("raylib_samples_launcher", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef LAUNCHER_AUTO_INDEX
    #define LAUNCHER_AUTO_INDEX 0
#endif

#ifdef LAUNCHER_SWEEP
static int launcherSweepActive = 0;
static int launcherSweepCalls = 0;
static int launcherSweepStart = -1;
static int launcherSweepEnd = -1;
extern bool __real_WindowShouldClose(void);
extern bool __real_IsGamepadButtonPressed(int gamepad, int button);
extern void __real_SetTargetFPS(int fps);
bool __wrap_WindowShouldClose(void)
{
    if (launcherSweepActive)
    {
        launcherSweepCalls++;
        if (launcherSweepCalls > 12) return true;
    }
    return __real_WindowShouldClose();
}
bool __wrap_IsGamepadButtonPressed(int gamepad, int button)
{
    if (launcherSweepActive && (button == GAMEPAD_BUTTON_MIDDLE_RIGHT) && (launcherSweepCalls > 4))
        return true;
    return __real_IsGamepadButtonPressed(gamepad, button);
}
void __wrap_SetTargetFPS(int fps)
{
    if (!launcherSweepActive) __real_SetTargetFPS(fps);
}
#endif

static const char *categoryLabels[] = { "core", "shapes", "textures", "text", "models", "shaders", "audio", "others", "bench" };

static void LauncherRestoreCwd(const char *dir)
{
    if ((dir != NULL) && (dir[0] != 0)) ChangeDirectory(dir);
}

int main(void)
{
    const char *appDir = GetApplicationDirectory();
    if ((appDir != NULL) && (appDir[0] != 0)) ChangeDirectory(appDir);
    char launcherDir[512] = { 0 };
    {
        const char *cw = GetWorkingDirectory();
        if (cw != NULL)
        {
            size_t n = strlen(cw);
            if (n >= sizeof(launcherDir) - 2) n = sizeof(launcherDir) - 2;
            memcpy(launcherDir, cw, n);
            launcherDir[n] = 0;
            if ((n > 0) && (launcherDir[n - 1] == ':')) launcherDir[n++] = '/';
            launcherDir[n] = 0;
        }
    }

    InitWindow(480, 272, "raylib PSP samples");

    TraceLog(LOG_INFO, "LAUNCHER CWD %s", GetWorkingDirectory());

    int category = 0;
    int selected = 0;
    int top = 0;
    int autoDone = 0;
    int frame = 0;
    int vsyncOn = 1;

    SetTargetFPS(60);
    PSP_SetVsync(1);

    TraceLog(LOG_INFO, "LAUNCHER READY samples=%i", SAMPLE_COUNT);
#ifdef LAUNCHER_SWEEP
    {
        FILE *sf = fopen("sweep_index.txt", "r");
        if (sf != NULL)
        {
            char line[64] = { 0 };
            if (fgets(line, sizeof(line), sf) != NULL)
            {
                int a = -1, b = -1;
                if (sscanf(line, "%d %d", &a, &b) >= 1)
                {
                    launcherSweepStart = a;
                    launcherSweepEnd = (b >= a) ? b : a;
                }
            }
            fclose(sf);
        }
        TraceLog(LOG_INFO, "SWEEP RANGE FILE %i-%i", launcherSweepStart, launcherSweepEnd);
    }
#endif

    for (;;)
    {
        frame++;

#ifdef LAUNCHER_SWEEP
        if (!autoDone && (launcherSweepStart >= 0) && (frame == 1))
        {
            int first = launcherSweepStart, last = launcherSweepEnd;
            if (first < 0) first = 0;
            if (last >= SAMPLE_COUNT) last = SAMPLE_COUNT - 1;
            autoDone = 1;
            PSP_SetVsync(0);
            for (int i = first; i <= last; i++)
            {
                launcherSweepActive = 1;
                launcherSweepCalls = 0;
                TraceLog(LOG_INFO, "SWEEP %i/%i %s/%s", i, SAMPLE_COUNT, samples[i].category, samples[i].name);
                LauncherRestoreCwd(launcherDir);
                samples[i].run();
                LauncherRestoreCwd(launcherDir);
                launcherSweepActive = 0;
                rlpsp.boundTex = 0xFFFFFFFFu;
                TraceLog(LOG_INFO, "SWEEP RETURN %i/%i %s/%s", i, SAMPLE_COUNT, samples[i].category, samples[i].name);
            }
            TraceLog(LOG_INFO, "SWEEP DONE %i", last - first + 1);
            PSP_SetVsync(1);
            SetTargetFPS(60);
            autoDone = 2;
        }
        if (!autoDone && (launcherSweepStart < 0) && (frame == 120))
        {
            autoDone = 1;
            PSP_SetVsync(0);
            for (int i = 0; i < SAMPLE_COUNT; i++)
            {
                launcherSweepActive = 1;
                launcherSweepCalls = 0;
                TraceLog(LOG_INFO, "SWEEP %i/%i %s/%s", i, SAMPLE_COUNT, samples[i].category, samples[i].name);
                LauncherRestoreCwd(launcherDir);
                samples[i].run();
                LauncherRestoreCwd(launcherDir);
                launcherSweepActive = 0;
                rlpsp.boundTex = 0xFFFFFFFFu;
                TraceLog(LOG_INFO, "SWEEP RETURN %i/%i %s/%s", i, SAMPLE_COUNT, samples[i].category, samples[i].name);
            }
            TraceLog(LOG_INFO, "SWEEP DONE %i", SAMPLE_COUNT);
            PSP_SetVsync(1);
            SetTargetFPS(60);
            autoDone = 2;
        }
#endif
#ifdef LAUNCHER_AUTOLAUNCH
        if (!autoDone && (frame == 120))
        {
            autoDone = 1;
            TraceLog(LOG_INFO, "LAUNCH %s/%s (auto)", samples[LAUNCHER_AUTO_INDEX].category,
                     samples[LAUNCHER_AUTO_INDEX].name);
            LauncherRestoreCwd(launcherDir);
            samples[LAUNCHER_AUTO_INDEX].run();
            rlpsp.boundTex = 0xFFFFFFFFu;
            TraceLog(LOG_INFO, "SAMPLE RETURN %s/%s (auto)", samples[LAUNCHER_AUTO_INDEX].category,
                     samples[LAUNCHER_AUTO_INDEX].name);
            SetTargetFPS(60);
        }
#endif

        int list[128];
        int count = 0;
        for (int i = 0; i < SAMPLE_COUNT; i++)
        {
            if (strcmp(samples[i].category, categories[category]) == 0) list[count++] = i;
        }

        if (count == 0) selected = 0;
        else if (selected >= count) selected = count - 1;

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT))
        {
            vsyncOn = !vsyncOn;
            PSP_SetVsync(vsyncOn);
        }

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1))
        {
            category = (category + CATEGORY_COUNT - 1)%CATEGORY_COUNT;
            selected = 0;
            top = 0;
        }
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1))
        {
            category = (category + 1)%CATEGORY_COUNT;
            selected = 0;
            top = 0;
        }

        if (count > 0)
        {
            if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_UP) && (selected > 0)) selected--;
            if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN) && (selected < count - 1)) selected++;

            if (selected < top) top = selected;
            if (selected >= top + 8) top = selected - 7;

            if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN))
            {
                TraceLog(LOG_INFO, "LAUNCH %s/%s", samples[list[selected]].category, samples[list[selected]].name);
                LauncherRestoreCwd(launcherDir);
                samples[list[selected]].run();
                LauncherRestoreCwd(launcherDir);
                rlpsp.boundTex = 0xFFFFFFFFu;
                TraceLog(LOG_INFO, "SAMPLE RETURN %s/%s", samples[list[selected]].category, samples[list[selected]].name);
                SetTargetFPS(60);
            }
        }

        BeginDrawing();

            ClearBackground((Color){ 18, 18, 24, 255 });

            DrawRectangle(0, 0, 480, 42, (Color){ 30, 30, 44, 255 });
            for (int i = 0; i < CATEGORY_COUNT; i++)
            {
                int col = i % 5, row = i / 5;
                int x = 4 + col*94, y = 2 + row*19;
                if (i == category)
                {
                    DrawRectangle(x, y, 90, 16, (Color){ 52, 62, 96, 255 });
                    DrawRectangle(x, y + 14, 90, 2, (Color){ 80, 160, 255, 255 });
                }
                DrawText(categoryLabels[i], x + 4, y + 2, 12, (i == category)? WHITE : GRAY);
            }

            for (int r = 0; (r < 8) && ((top + r) < count); r++)
            {
                int index = list[top + r];
                int y = 48 + r*21;
                if ((top + r) == selected)
                {
                    DrawRectangle(6, y - 2, 468, 19, (Color){ 52, 62, 96, 255 });
                    DrawRectangle(6, y - 2, 3, 19, (Color){ 80, 160, 255, 255 });
                }
                DrawText(samples[index].name, 18, y, 16, RAYWHITE);
            }

            if (count == 0) DrawText("no samples in this category", 18, 50, 16, GRAY);

            DrawText(TextFormat("X launch   START menu   L/R category   SELECT vsync: %s", vsyncOn? "on" : "off"), 10, 238, 11, LIGHTGRAY);
            DrawText(TextFormat("raylib PSP samples   %i ported", SAMPLE_COUNT), 10, 254, 10, DARKGRAY);

        EndDrawing();

        if (WindowShouldClose()) break;
    }

    CloseWindow();

    return 0;
}

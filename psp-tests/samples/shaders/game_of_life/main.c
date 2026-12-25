/*******************************************************************************************
*
*   raylib [shaders] example - game of life — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_game_of_life.c (Ramon Santamaria).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): game_of_life.fs reads
*   the previous world texture (alive = red < 0.1) and writes black for a live
*   cell or RAYWHITE for a dead one, with the shader's exact rule
*   ((orig && sum == 2) || sum == 3) and wrapped neighbours. The rewrite keeps
*   a 320x180 world on the CPU, steps it every 4 frames with that rule, and
*   uploads a 320x180 image (5650, 512x256 padded = 262,144 B) drawn at
*   480x270 (y=1). Presets cycle with LEFT/RIGHT, X pauses; the deterministic
*   schedule also switches to the glider gun at frame 300. A black top bar
*   carries the status text (upstream has a left-hand menu panel).
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

PSP_MODULE_INFO("game_of_life", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define WORLD_W 320
#define WORLD_H 180
#define DISP_W 480
#define DISP_H 270
#define NUM_PRESETS 4

static const char *presetFiles[NUM_PRESETS] = {
    "resources/game_of_life/r_pentomino.png",
    "resources/game_of_life/glider.png",
    "resources/game_of_life/acorn.png",
    "resources/game_of_life/glider_gun.png"
};

static const char *presetNames[NUM_PRESETS] = {
    "R-pentomino", "Glider", "Acorn", "Glider Gun"
};

static const float presetPos[NUM_PRESETS][2] = {
    { 0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.2f, 0.2f }
};

static unsigned char worldCur[WORLD_W*WORLD_H];
static unsigned char worldNext[WORLD_W*WORLD_H];
static unsigned short pixels[WORLD_W*WORLD_H];

static inline unsigned short Pack565(int r, int g, int b)
{
    return (unsigned short)(((r >> 3) & 0x1F) | (((g >> 2) & 0x3F) << 5) | (((b >> 3) & 0x1F) << 11));
}

static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}

static int aliveCount = 0;

static void UploadWorld(Texture2D texture)
{
    aliveCount = 0;
    for (int i = 0; i < WORLD_W*WORLD_H; i++)
    {
        if (worldCur[i]) { pixels[i] = Pack565(0, 0, 0); aliveCount++; }
        else pixels[i] = Pack565(245, 245, 245);            // RAYWHITE
    }
    UpdateTexture(texture, pixels);
}

static void SetPreset(int preset)
{
    for (int i = 0; i < WORLD_W*WORLD_H; i++) worldCur[i] = 0;

    Image pattern = LoadImage(presetFiles[preset]);
    if (pattern.data != 0)
    {
        Color *cols = LoadImageColors(pattern);
        const int px = (int)(WORLD_W*presetPos[preset][0]) - pattern.width/2;
        const int py = (int)(WORLD_H*presetPos[preset][1]) - pattern.height/2;
        for (int y = 0; y < pattern.height; y++)
        {
            for (int x = 0; x < pattern.width; x++)
            {
                const Color c = cols[y*pattern.width + x];
                if (c.r < 128)
                {
                    const int wx = px + x;
                    const int wy = py + y;
                    if ((wx >= 0) && (wx < WORLD_W) && (wy >= 0) && (wy < WORLD_H)) worldCur[wy*WORLD_W + wx] = 1;
                }
            }
        }
        UnloadImageColors(cols);
        UnloadImage(pattern);
        TraceLog(LOG_INFO, "PRESET %i %s %ix%i", preset, presetNames[preset], pattern.width, pattern.height);
    }
    else TraceLog(LOG_WARNING, "PRESET %i load failed %s", preset, presetFiles[preset]);
}

static void StepWorld(void)
{
    for (int y = 0; y < WORLD_H; y++)
    {
        const int ym = (y + WORLD_H - 1)%WORLD_H;
        const int yp = (y + 1)%WORLD_H;
        for (int x = 0; x < WORLD_W; x++)
        {
            const int xm = (x + WORLD_W - 1)%WORLD_W;
            const int xp = (x + 1)%WORLD_W;

            const int orig = worldCur[y*WORLD_W + x];
            int sum = worldCur[ym*WORLD_W + xm] + worldCur[ym*WORLD_W + x] + worldCur[ym*WORLD_W + xp] +
                      worldCur[y*WORLD_W + xm]                        + worldCur[y*WORLD_W + xp] +
                      worldCur[yp*WORLD_W + xm] + worldCur[yp*WORLD_W + x] + worldCur[yp*WORLD_W + xp];

            worldNext[y*WORLD_W + x] = ((orig == 1) && (sum == 2)) || (sum == 3);
        }
    }
    for (int i = 0; i < WORLD_W*WORLD_H; i++) worldCur[i] = worldNext[i];
}

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - game of life");

    PSP_SetTextureFormat(PSP_TEXTURE_5650);

    int preset = 0;
    SetPreset(preset);
    aliveCount = 0;
    for (int i = 0; i < WORLD_W*WORLD_H; i++) if (worldCur[i]) aliveCount++;

    for (int i = 0; i < WORLD_W*WORLD_H; i++)
        pixels[i] = worldCur[i]? Pack565(0, 0, 0) : Pack565(245, 245, 245);

    Image image = {
        .data = pixels,
        .width = WORLD_W,
        .height = WORLD_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R5G6B5
    };
    Texture2D texture = LoadTextureFromImage(image);
    TraceLog(LOG_INFO, "TEX world %ix%i", texture.width, texture.height);

    int framesPerStep = 4;
    bool paused = false;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN)) paused = !paused;

        int newPreset = preset;
        if (frame == 300) newPreset = 3;
        else if (PspKeyPressed(KEY_LEFT)) newPreset = (preset + NUM_PRESETS - 1)%NUM_PRESETS;
        else if (PspKeyPressed(KEY_RIGHT)) newPreset = (preset + 1)%NUM_PRESETS;

        if (newPreset != preset)
        {
            preset = newPreset;
            SetPreset(preset);
            UploadWorld(texture);
        }

        if (!paused && ((frame%framesPerStep) == 0))
        {
            StepWorld();
            UploadWorld(texture);
        }

        BeginDrawing();

            ClearBackground(RAYWHITE);

            DrawTexturePro(texture, (Rectangle){ 0, 0, (float)WORLD_W, (float)WORLD_H },
                           (Rectangle){ 0, 1, (float)DISP_W, (float)DISP_H },
                           (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawRectangle(0, 0, 480, 30, BLACK);
            DrawText(TextFormat("Game of Life - %s - %s - step 1/%i", presetNames[preset], paused? "PAUSED" : "RUN", framesPerStep), 8, 10, 10, RAYWHITE);
            DrawText("[LEFT/RIGHT] preset  [X] pause", 250, 10, 10, LIGHTGRAY);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i preset %s alive %i fps %i", frame + 1, presetNames[preset], aliveCount, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

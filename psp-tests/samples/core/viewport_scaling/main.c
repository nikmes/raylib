/*******************************************************************************************
*
*   raylib [core] example - viewport scaling (PSP port, P13-S9)
*
*   Ported from examples/core/core_viewport_scaling.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The window cannot be resized on PSP; the viewport-type and resolution buttons
*   are driven by the nub mouse plus a deterministic event schedule.
*   Targets are created in 5650: 64x64 (43,008 B), 256x240 (pad 256x256, 270,336 B),
*   320x180 (pad 512x256, 540,672 B) and 160x120 (pad 256x128, 204,800 B). The
*   upstream 3840x2160 entry exceeds the GE 1024-pixel limit and is replaced by
*   160x120. Source rectangles are POSITIVE height (PSP targets are top-down).
*   No DrawFPS; bounded 600-frame run.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include "raylib.h"
#include "psp_input.h"

#define RESOLUTION_COUNT    4
#define VIEWPORT_ACTIONS    8

PSP_MODULE_INFO("viewport_scaling", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

typedef enum {
    KEEP_ASPECT_INTEGER,
    KEEP_HEIGHT_INTEGER,
    KEEP_WIDTH_INTEGER,
    KEEP_ASPECT,
    KEEP_HEIGHT,
    KEEP_WIDTH,
    VIEWPORT_TYPE_COUNT,
} ViewportType;

static const char *ViewportTypeNames[VIEWPORT_TYPE_COUNT] = {
    "KEEP_ASPECT_INTEGER",
    "KEEP_HEIGHT_INTEGER",
    "KEEP_WIDTH_INTEGER",
    "KEEP_ASPECT",
    "KEEP_HEIGHT",
    "KEEP_WIDTH",
};

typedef struct ActionEvent {
    int frame;
    int x, y;
} ActionEvent;

static void KeepAspectCenteredInteger(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)gameWidth;
    sourceRect->height = (float)gameHeight;

    const int ratio_x = (screenWidth/gameWidth);
    const int ratio_y = (screenHeight/gameHeight);
    const float resizeRatio = (float)((ratio_x < ratio_y)? ratio_x : ratio_y);

    destRect->x = (float)(int)((screenWidth - (gameWidth*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (gameHeight*resizeRatio))*0.5f);
    destRect->width = (float)(int)(gameWidth*resizeRatio);
    destRect->height = (float)(int)(gameHeight*resizeRatio);
}

static void KeepHeightCenteredInteger(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    const float resizeRatio = (float)screenHeight/gameHeight;
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)(int)(screenWidth/resizeRatio);
    sourceRect->height = (float)gameHeight;

    destRect->x = (float)(int)((screenWidth - (sourceRect->width*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (gameHeight*resizeRatio))*0.5f);
    destRect->width = (float)(int)(sourceRect->width*resizeRatio);
    destRect->height = (float)(int)(gameHeight*resizeRatio);
}

static void KeepWidthCenteredInteger(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    const float resizeRatio = (float)screenWidth/gameWidth;
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)gameWidth;
    sourceRect->height = (float)(int)(screenHeight/resizeRatio);

    destRect->x = (float)(int)((screenWidth - (gameWidth*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (sourceRect->height*resizeRatio))*0.5f);
    destRect->width = (float)(int)(gameWidth*resizeRatio);
    destRect->height = (float)(int)(sourceRect->height*resizeRatio);
}

static void KeepAspectCentered(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)gameWidth;
    sourceRect->height = (float)gameHeight;

    const float ratio_x = ((float)screenWidth/(float)gameWidth);
    const float ratio_y = ((float)screenHeight/(float)gameHeight);
    const float resizeRatio = (ratio_x < ratio_y ? ratio_x : ratio_y);

    destRect->x = (float)(int)((screenWidth - (gameWidth*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (gameHeight*resizeRatio))*0.5f);
    destRect->width = (float)(int)(gameWidth*resizeRatio);
    destRect->height = (float)(int)(gameHeight*resizeRatio);
}

static void KeepHeightCentered(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    const float resizeRatio = ((float)screenHeight/(float)gameHeight);
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)(int)((float)screenWidth/resizeRatio);
    sourceRect->height = (float)gameHeight;

    destRect->x = (float)(int)((screenWidth - (sourceRect->width*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (gameHeight*resizeRatio))*0.5f);
    destRect->width = (float)(int)(sourceRect->width*resizeRatio);
    destRect->height = (float)(int)(gameHeight*resizeRatio);
}

static void KeepWidthCentered(int screenWidth, int screenHeight, int gameWidth, int gameHeight, Rectangle *sourceRect, Rectangle *destRect)
{
    const float resizeRatio = ((float)screenWidth/(float)gameWidth);
    sourceRect->x = 0.0f;
    sourceRect->y = 0.0f;
    sourceRect->width = (float)gameWidth;
    sourceRect->height = (float)(int)((float)screenHeight/resizeRatio);

    destRect->x = (float)(int)((screenWidth - (gameWidth*resizeRatio))*0.5f);
    destRect->y = (float)(int)((screenHeight - (sourceRect->height*resizeRatio))*0.5f);
    destRect->width = (float)(int)(gameWidth*resizeRatio);
    destRect->height = (float)(int)(sourceRect->height*resizeRatio);
}

static void ResizeRenderSize(ViewportType viewportType, int *screenWidth, int *screenHeight, int gameWidth, int gameHeight,
                             Rectangle *sourceRect, Rectangle *destRect, RenderTexture2D *target)
{
    *screenWidth = GetScreenWidth();
    *screenHeight = GetScreenHeight();

    switch (viewportType)
    {
        case KEEP_ASPECT_INTEGER: KeepAspectCenteredInteger(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        case KEEP_HEIGHT_INTEGER: KeepHeightCenteredInteger(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        case KEEP_WIDTH_INTEGER: KeepWidthCenteredInteger(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        case KEEP_ASPECT: KeepAspectCentered(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        case KEEP_HEIGHT: KeepHeightCentered(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        case KEEP_WIDTH: KeepWidthCentered(*screenWidth, *screenHeight, gameWidth, gameHeight, sourceRect, destRect); break;
        default: break;
    }

    if (target->id != 0) UnloadRenderTexture(*target);
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    *target = LoadRenderTextureEx((int)sourceRect->width, (int)sourceRect->height, PIXELFORMAT_UNCOMPRESSED_R5G6B5);
    PSP_SetTextureFormat(prevFormat);
}

static Vector2 Screen2RenderTexturePosition(Vector2 point, Rectangle *textureRect, Rectangle *scaledRect)
{
    Vector2 relativePosition = { point.x - scaledRect->x, point.y - scaledRect->y };
    Vector2 ratio = { textureRect->width/scaledRect->width, textureRect->height/scaledRect->height };

    return (Vector2){ relativePosition.x*ratio.x, relativePosition.y*ratio.y };
}

int main(void)
{
    int screenWidth = 800;
    int screenHeight = 450;

    InitWindow(480, 272, "raylib [core] example - viewport scaling");

    // Preset resolutions; upstream 3840x2160 exceeds the GE 1024 limit -> 160x120
    Vector2 resolutionList[RESOLUTION_COUNT] = {
        (Vector2){ 64, 64 },
        (Vector2){ 256, 240 },
        (Vector2){ 320, 180 },
        (Vector2){ 160, 120 },
    };

    int resolutionIndex = 0;
    int gameWidth = 64;
    int gameHeight = 64;

    RenderTexture2D target = (RenderTexture2D){ 0 };
    Rectangle sourceRect = (Rectangle){ 0 };
    Rectangle destRect = (Rectangle){ 0 };

    ViewportType viewportType = KEEP_ASPECT_INTEGER;
    {
        int sw = screenWidth, sh = screenHeight;
        ResizeRenderSize(viewportType, &sw, &sh, gameWidth, gameHeight, &sourceRect, &destRect, &target);
    }
    TraceLog(LOG_INFO, "TARGET init %ix%i type %i res %i id=%u tex=%u depth=%u",
             target.texture.width, target.texture.height, (int)viewportType, resolutionIndex, target.id, target.texture.id, target.depth.id);

    // Button rectangles (upstream virtual coordinates)
    Rectangle decreaseResolutionButton = (Rectangle){ 200, 30, 10, 10 };
    Rectangle increaseResolutionButton = (Rectangle){ 215, 30, 10, 10 };
    Rectangle decreaseTypeButton = (Rectangle){ 200, 45, 10, 10 };
    Rectangle increaseTypeButton = (Rectangle){ 215, 45, 10, 10 };

    // Deterministic click schedule: inc resolution x2, then cycle the viewport type once back to KEEP_ASPECT_INTEGER
    static const ActionEvent events[VIEWPORT_ACTIONS] = {
        { 65, 218, 34 }, { 125, 218, 34 },
        { 185, 218, 49 }, { 245, 218, 49 }, { 305, 218, 49 }, { 365, 218, 49 }, { 425, 218, 49 }, { 485, 218, 49 },
    };

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        Vector2 mousePosition = PspMousePosition();
        bool mousePressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
        for (int e = 0; e < VIEWPORT_ACTIONS; e++)
        {
            if ((frame >= events[e].frame - 4) && (frame <= events[e].frame + 4))
            {
                mousePosition = (Vector2){ (float)events[e].x, (float)events[e].y };
                if (frame == events[e].frame) mousePressed = true;
            }
        }

        if (CheckCollisionPointRec(mousePosition, decreaseResolutionButton) && mousePressed)
        {
            resolutionIndex = (resolutionIndex + RESOLUTION_COUNT - 1)%RESOLUTION_COUNT;
            gameWidth = (int)resolutionList[resolutionIndex].x;
            gameHeight = (int)resolutionList[resolutionIndex].y;
            ResizeRenderSize(viewportType, &screenWidth, &screenHeight, gameWidth, gameHeight, &sourceRect, &destRect, &target);
            TraceLog(LOG_INFO, "TARGET res %i %ix%i type %i", resolutionIndex, gameWidth, gameHeight, (int)viewportType);
        }

        if (CheckCollisionPointRec(mousePosition, increaseResolutionButton) && mousePressed)
        {
            resolutionIndex = (resolutionIndex + 1)%RESOLUTION_COUNT;
            gameWidth = (int)resolutionList[resolutionIndex].x;
            gameHeight = (int)resolutionList[resolutionIndex].y;
            ResizeRenderSize(viewportType, &screenWidth, &screenHeight, gameWidth, gameHeight, &sourceRect, &destRect, &target);
            TraceLog(LOG_INFO, "TARGET res %i %ix%i type %i", resolutionIndex, gameWidth, gameHeight, (int)viewportType);
        }

        if (CheckCollisionPointRec(mousePosition, decreaseTypeButton) && mousePressed)
        {
            viewportType = (viewportType + VIEWPORT_TYPE_COUNT - 1)%VIEWPORT_TYPE_COUNT;
            ResizeRenderSize(viewportType, &screenWidth, &screenHeight, gameWidth, gameHeight, &sourceRect, &destRect, &target);
            TraceLog(LOG_INFO, "TARGET type %i res %i", (int)viewportType, resolutionIndex);
        }

        if (CheckCollisionPointRec(mousePosition, increaseTypeButton) && mousePressed)
        {
            viewportType = (viewportType + 1)%VIEWPORT_TYPE_COUNT;
            ResizeRenderSize(viewportType, &screenWidth, &screenHeight, gameWidth, gameHeight, &sourceRect, &destRect, &target);
            TraceLog(LOG_INFO, "TARGET type %i res %i", (int)viewportType, resolutionIndex);
        }

        Vector2 textureMousePosition = Screen2RenderTexturePosition(mousePosition, &sourceRect, &destRect);

        BeginTextureMode(target);
            ClearBackground(WHITE);
            DrawCircleV(textureMousePosition, 20.0f, LIME);
        EndTextureMode();

        BeginDrawing();
            BeginMode2D(PspSceneCamera());

            ClearBackground(BLACK);

            DrawTexturePro(target.texture, sourceRect, destRect, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);

            // Draw info box
            Rectangle infoRect = (Rectangle){ 5, 5, 330, 105 };
            DrawRectangleRec(infoRect, Fade(LIGHTGRAY, 0.7f));
            DrawRectangleLinesEx(infoRect, 1, BLUE);

            DrawText(TextFormat("Window Resolution: %d x %d", screenWidth, screenHeight), 15, 15, 10, BLACK);
            DrawText(TextFormat("Game Resolution: %d x %d", gameWidth, gameHeight), 15, 30, 10, BLACK);
            DrawText(TextFormat("Type: %s", ViewportTypeNames[viewportType]), 15, 45, 10, BLACK);
            Vector2 scaleRatio = (Vector2){ sourceRect.width ? destRect.width/sourceRect.width : 0.0f,
                                            sourceRect.height ? destRect.height/sourceRect.height : 0.0f };
            if (scaleRatio.x < 0.001f || scaleRatio.y < 0.001f) DrawText("Scale ratio: INVALID", 15, 60, 10, BLACK);
            else DrawText(TextFormat("Scale ratio: %.2f x %.2f", scaleRatio.x, scaleRatio.y), 15, 60, 10, BLACK);
            DrawText(TextFormat("Source size: %.0f x %.0f", sourceRect.width, sourceRect.height), 15, 75, 10, BLACK);
            DrawText(TextFormat("Destination size: %.0f x %.0f", destRect.width, destRect.height), 15, 90, 10, BLACK);

            // Draw buttons
            DrawRectangleRec(decreaseTypeButton, SKYBLUE);
            DrawRectangleRec(increaseTypeButton, SKYBLUE);
            DrawRectangleRec(decreaseResolutionButton, SKYBLUE);
            DrawRectangleRec(increaseResolutionButton, SKYBLUE);
            DrawText("<", (int)decreaseTypeButton.x + 3, (int)decreaseTypeButton.y + 1, 10, BLACK);
            DrawText(">", (int)increaseTypeButton.x + 3, (int)increaseTypeButton.y + 1, 10, BLACK);
            DrawText("<", (int)decreaseResolutionButton.x + 3, (int)decreaseResolutionButton.y + 1, 10, BLACK);
            DrawText(">", (int)increaseResolutionButton.x + 3, (int)increaseResolutionButton.y + 1, 10, BLACK);

            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i res %i %ix%i type %i fps %i", frame + 1, resolutionIndex, gameWidth, gameHeight, (int)viewportType, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

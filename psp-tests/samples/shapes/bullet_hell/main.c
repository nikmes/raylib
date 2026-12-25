/*******************************************************************************************
*
*   raylib [shapes] example - bullet hell (PSP port, P13-S9)
*
*   Ported from examples/shapes/shapes_bullet_hell.c.
*   Screen adapted to 480x272 (direct coordinates, 0.6 of the upstream 800x450).
*   The upstream 24x24 render target cached the bullet circle with a transparent
*   background; PSP render targets sample as opaque RGB (no alpha in the GE draw
*   buffer), so the bullet sprite is built once as a CPU 24x24 RGBA image and
*   uploaded as a texture instead (same DrawTexture render path). MAX_BULLETS is
*   reduced from 500000 (~12 MB heap) to 20000 in static BSS, far above the
*   spawn rate of a 600-frame run. No DrawFPS; bounded 600-frame run.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "psp_input.h"

#define MAX_BULLETS 20000

PSP_MODULE_INFO("bullet_hell", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

typedef struct Bullet {
    Vector2 position;
    Vector2 acceleration;
    bool disabled;
    Color color;
} Bullet;

static Bullet bullets[MAX_BULLETS];

static Texture2D MakeBulletTexture(void)
{
    Image img = GenImageColor(24, 24, BLANK);
    for (int y = 0; y < 24; y++)
    {
        for (int x = 0; x < 24; x++)
        {
            const float dx = (float)x + 0.5f - 12.0f;
            const float dy = (float)y + 0.5f - 12.0f;
            const float d = sqrtf(dx*dx + dy*dy);
            Color c = BLANK;
            if (d <= 10.5f)
            {
                if (d > 9.5f) c = BLACK;    // circle outline (DrawCircleLines)
                else c = WHITE;             // circle fill
            }
            ImageDrawPixel(&img, x, y, c);
        }
    }
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    return tex;
}

int main(void)
{
    const int screenWidth = 480;
    const int screenHeight = 272;

    InitWindow(screenWidth, screenHeight, "raylib [shapes] example - bullet hell");

    int bulletCount = 0;
    int bulletDisabledCount = 0;
    int bulletRadius = 6;           // upstream 10 at 0.6 scale
    float bulletSpeed = 1.8f;       // upstream 3.0 at 0.6 scale
    int bulletRows = 6;
    Color bulletColor[2] = { RED, BLUE };

    float baseDirection = 0;
    int angleIncrement = 5;
    float spawnCooldown = 2;
    float spawnCooldownTimer = spawnCooldown;

    float magicCircleRotation = 0;

    Texture2D texBullet = MakeBulletTexture();
    TraceLog(LOG_INFO, "TEX bullet %ix%i", texBullet.width, texBullet.height);

    bool drawInPerformanceMode = true;

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        // Reset the bullet index
        if (bulletCount >= MAX_BULLETS)
        {
            bulletCount = 0;
            bulletDisabledCount = 0;
        }

        spawnCooldownTimer--;
        if (spawnCooldownTimer < 0)
        {
            spawnCooldownTimer = spawnCooldown;

            float degreesPerRow = 360.0f/bulletRows;
            for (int row = 0; row < bulletRows; row++)
            {
                if (bulletCount < MAX_BULLETS)
                {
                    bullets[bulletCount].position = (Vector2){(float)screenWidth/2, (float)screenHeight/2};
                    bullets[bulletCount].disabled = false;
                    bullets[bulletCount].color = bulletColor[row%2];

                    float bulletDirection = baseDirection + (degreesPerRow*row);
                    bullets[bulletCount].acceleration = (Vector2){
                        bulletSpeed*cosf(bulletDirection*DEG2RAD),
                        bulletSpeed*sinf(bulletDirection*DEG2RAD)
                    };
                    bulletCount++;
                }
            }
            baseDirection += angleIncrement;
        }

        for (int i = 0; i < bulletCount; i++)
        {
            if (!bullets[i].disabled)
            {
                bullets[i].position.x += bullets[i].acceleration.x;
                bullets[i].position.y += bullets[i].acceleration.y;

                if ((bullets[i].position.x < -bulletRadius*2) ||
                    (bullets[i].position.x > screenWidth + bulletRadius*2) ||
                    (bullets[i].position.y < -bulletRadius*2) ||
                    (bullets[i].position.y > screenHeight + bulletRadius*2))
                {
                    bullets[i].disabled = true;
                    bulletDisabledCount++;
                }
            }
        }

        // Input logic: psp_input schedules the pressed events for the headless run
        if ((IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) && (bulletRows < 359)) bulletRows++;
        if ((IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) && (bulletRows > 1)) bulletRows--;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) bulletSpeed += 0.15f;
        if ((IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) && (bulletSpeed > 0.30f)) bulletSpeed -= 0.15f;
        if (frame == 240 && spawnCooldown > 1) spawnCooldown--;
        if (frame == 360) spawnCooldown++;
        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT) || (frame == 90) || (frame == 300))
            drawInPerformanceMode = !drawInPerformanceMode;

        if (IsKeyDown(KEY_SPACE) || (frame >= 400 && frame < 430))
        {
            angleIncrement += 1;
            angleIncrement %= 360;
        }

        if (IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) || (frame == 480))
        {
            bulletCount = 0;
            bulletDisabledCount = 0;
        }

        BeginDrawing();
            ClearBackground(RAYWHITE);

            // Draw magic circle
            magicCircleRotation++;
            DrawRectanglePro((Rectangle){ (float)screenWidth/2, (float)screenHeight/2, 72, 72 },
                (Vector2){ 36.0f, 36.0f }, magicCircleRotation, PURPLE);
            DrawRectanglePro((Rectangle){ (float)screenWidth/2, (float)screenHeight/2, 72, 72 },
                (Vector2){ 36.0f, 36.0f }, magicCircleRotation + 45, PURPLE);
            DrawCircleLines(screenWidth/2, screenHeight/2, 42, BLACK);
            DrawCircleLines(screenWidth/2, screenHeight/2, 30, BLACK);
            DrawCircleLines(screenWidth/2, screenHeight/2, 18, BLACK);

            if (drawInPerformanceMode)
            {
                for (int i = 0; i < bulletCount; i++)
                {
                    if (!bullets[i].disabled)
                    {
                        DrawTexture(texBullet,
                            (int)(bullets[i].position.x - texBullet.width*0.5f),
                            (int)(bullets[i].position.y - texBullet.height*0.5f),
                            bullets[i].color);
                    }
                }
            }
            else
            {
                for (int i = 0; i < bulletCount; i++)
                {
                    if (!bullets[i].disabled)
                    {
                        DrawCircleV(bullets[i].position, (float)bulletRadius, bullets[i].color);
                        DrawCircleLinesV(bullets[i].position, (float)bulletRadius, BLACK);
                    }
                }
            }

            // Draw UI (scaled 0.6)
            DrawRectangle(6, 6, 176, 92, (Color){ 0, 0, 0, 200 });
            DrawText("Controls:", 12, 10, 7, LIGHTGRAY);
            DrawText("- Right/Left or A/D: Change rows number", 24, 20, 6, LIGHTGRAY);
            DrawText("- Up/Down or W/S: Change bullet speed", 24, 30, 6, LIGHTGRAY);
            DrawText("- Z or X: Change spawn cooldown", 24, 40, 6, LIGHTGRAY);
            DrawText("- Space (Hold): Change the angle increment", 24, 50, 6, LIGHTGRAY);
            DrawText("- Enter: Switch draw method (Performance)", 24, 60, 6, LIGHTGRAY);
            DrawText("- C: Clear bullets", 24, 70, 6, LIGHTGRAY);

            DrawRectangle(366, 6, 108, 18, (Color){ 0, 0, 0, 200 });
            if (drawInPerformanceMode) DrawText("Draw method: DrawTexture(*)", 370, 10, 6, GREEN);
            else DrawText("Draw method: DrawCircle(*)", 370, 10, 6, RED);

            DrawRectangle(81, 246, 318, 18, (Color){ 0, 0, 0, 200 });
            DrawText(TextFormat("[ Bullets: %d, Rows: %d, Speed: %.2f, Angle: %d, Cooldown: %.0f ]",
                    bulletCount - bulletDisabledCount, bulletRows, bulletSpeed, angleIncrement, spawnCooldown),
                86, 252, 7, GREEN);
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i bullets %i rows %i speed %.2f angle %i cooldown %.0f perf %i fps %i",
                                           frame + 1, bulletCount - bulletDisabledCount, bulletRows, bulletSpeed, angleIncrement, spawnCooldown, drawInPerformanceMode? 1 : 0, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

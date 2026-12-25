/*******************************************************************************************
*
*   raylib [shaders] example - spotlight rendering — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_spotlight_rendering.c (Chris Camacho).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): spotlight.fs computes
*   a black overlay whose alpha is 0 inside the spotlights, ramps to 1 at each
*   radius and caps the right half of the screen at 0.9. The rewrite evaluates
*   that exact algorithm on the CPU into a 120x68 RGBA image (8888, 128x128
*   padded = 65,536 B) every frame and draws it scaled 4x (240x136 at 15 fps
*   was the CPU ceiling). The shader's i/j search always selects spot 0 here
*   (its radius is the smallest, so d = min_j(dist_j - radius_j) + radius_0),
*   which the rewrite keeps. Stars, rays and the three moving spotlights
*   follow the upstream code with a fixed SetRandomSeed(1234) and fixed
*   1-frame steps; the text is kept.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#define PSP_INPUT_SCREEN_WIDTH 480
#define PSP_INPUT_SCREEN_HEIGHT 272
#include "raylib.h"
#include "raymath.h"
#include "psp_input.h"

PSP_MODULE_INFO("spotlight_rendering", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define MAX_SPOTS 3
#define MAX_STARS 400
#define OVL_W 120
#define OVL_H 68

typedef struct Spot {
    Vector2 position;
    Vector2 speed;
    float inner;
    float radius;
} Spot;

typedef struct Star {
    Vector2 position;
    Vector2 speed;
} Star;

static Star stars[MAX_STARS];
static Spot spots[MAX_SPOTS];
static Color overlay[OVL_W*OVL_H];

static void ResetStar(Star *star)
{
    star->position = (Vector2){ 480.0f/2.0f, 272.0f/2.0f };
    star->speed.x = (float)GetRandomValue(-1000, 1000)/100.0f;
    star->speed.y = (float)GetRandomValue(-1000, 1000)/100.0f;

    // Upstream condition, precedence included
    while (!(fabsf(star->speed.x) + (fabsf(star->speed.y) > 1.0f)))
    {
        star->speed.x = (float)GetRandomValue(-1000, 1000)/100.0f;
        star->speed.y = (float)GetRandomValue(-1000, 1000)/100.0f;
    }

    star->position = Vector2Add(star->position, Vector2Multiply(star->speed, (Vector2){ 8.0f, 8.0f }));
}

static void UpdateStar(Star *star)
{
    star->position = Vector2Add(star->position, star->speed);

    if ((star->position.x < 0) || (star->position.x > 480.0f) ||
        (star->position.y < 0) || (star->position.y > 272.0f)) ResetStar(star);
}

static void RenderOverlay(const Spot *s)
{
    const float spX[3] = { s[0].position.x, s[1].position.x, s[2].position.x };
    const float spY[3] = { s[0].position.y, s[1].position.y, s[2].position.y };
    const float inner[3] = { s[0].inner, s[1].inner, s[2].inner };
    const float radius[3] = { s[0].radius, s[1].radius, s[2].radius };

    for (int y = 0; y < OVL_H; y++)
    {
        for (int x = 0; x < OVL_W; x++)
        {
            // gl_FragCoord: bottom-left origin, screen coordinates at 4x scale
            const float px = (x + 0.5f)*4.0f;
            const float py = 272.0f - (y + 0.5f)*4.0f;

            float d = 65000.0f;
            for (int j = 0; j < 3; j++)
            {
                const float dx = px - spX[j];
                const float dy = py - spY[j];
                const float dj = sqrtf(dx*dx + dy*dy) - radius[j];
                if (d > dj) d = dj;
            }
            // The shader's i/j loop always picks spot 0: d + radius_0 is the
            // smallest of the three (radius_0 < radius_1 < radius_2).
            d += radius[0];

            float alpha = 1.0f;
            if (d > radius[0]) alpha = 1.0f;
            else if (d < inner[0]) alpha = 0.0f;
            else alpha = (d - inner[0])/(radius[0] - inner[0]);

            // Right hand side of screen is dimly lit
            if ((px > 240.0f) && (alpha > 0.9f)) alpha = 0.9f;

            Color c = { 0, 0, 0, (unsigned char)(alpha*255.0f + 0.5f) };
            overlay[y*OVL_W + x] = c;
        }
    }
}

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - spotlight rendering");

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    Texture2D texRay = LoadTexture("resources/raysan.png");

    SetRandomSeed(1234);

    for (int n = 0; n < MAX_STARS; n++) ResetStar(&stars[n]);

    // Progress all the stars on, so they don't all start in the centre
    for (int m = 0; m < 480/2; m++)
    {
        for (int n = 0; n < MAX_STARS; n++) UpdateStar(&stars[n]);
    }

    for (int i = 0; i < MAX_SPOTS; i++)
    {
        spots[i].position.x = (float)GetRandomValue(64, 480 - 64);
        spots[i].position.y = (float)GetRandomValue(64, 272 - 64);
        spots[i].speed = (Vector2){ 0, 0 };

        while ((fabsf(spots[i].speed.x) + fabsf(spots[i].speed.y)) < 2)
        {
            spots[i].speed.x = (float)GetRandomValue(-400, 40)/25.0f;
            spots[i].speed.y = (float)GetRandomValue(-400, 40)/25.0f;
        }

        spots[i].inner = 28.0f*(i + 1);
        spots[i].radius = 48.0f*(i + 1);
    }

    RenderOverlay(spots);

    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    Image ovlImage = {
        .data = overlay,
        .width = OVL_W,
        .height = OVL_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };
    Texture2D ovlTex = LoadTextureFromImage(ovlImage);
    TraceLog(LOG_INFO, "TEX raysan %ix%i overlay %ix%i", texRay.width, texRay.height, ovlTex.width, ovlTex.height);

    int frameCounter = 0;
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        frameCounter++;

        for (int n = 0; n < MAX_STARS; n++) UpdateStar(&stars[n]);

        for (int i = 0; i < MAX_SPOTS; i++)
        {
            if (i == 0)
            {
                const Vector2 mp = PspMousePosition();
                spots[i].position.x = mp.x;
                spots[i].position.y = 272.0f - mp.y;
            }
            else
            {
                spots[i].position.x += spots[i].speed.x;
                spots[i].position.y += spots[i].speed.y;

                if (spots[i].position.x < 64) spots[i].speed.x = -spots[i].speed.x;
                if (spots[i].position.x > (480 - 64)) spots[i].speed.x = -spots[i].speed.x;
                if (spots[i].position.y < 64) spots[i].speed.y = -spots[i].speed.y;
                if (spots[i].position.y > (272 - 64)) spots[i].speed.y = -spots[i].speed.y;
            }
        }

        RenderOverlay(spots);
        UpdateTexture(ovlTex, overlay);

        BeginDrawing();

            ClearBackground(DARKBLUE);

            for (int n = 0; n < MAX_STARS; n++)
            {
                DrawRectangle((int)stars[n].position.x, (int)stars[n].position.y, 2, 2, WHITE);
            }

            for (int i = 0; i < 16; i++)
            {
                DrawTexture(texRay,
                    (int)((480/2.0f) + cosf((frameCounter + i*8)/51.45f)*(480/2.2f) - 32),
                    (int)((272/2.0f) + sinf((frameCounter + i*8)/17.87f)*(272/4.2f)), WHITE);
            }

            DrawTexturePro(ovlTex, (Rectangle){ 0, 0, (float)OVL_W, (float)OVL_H },
                           (Rectangle){ 0, 0, 480, 272 }, (Vector2){ 0, 0 }, 0.0f, WHITE);

            DrawText("Move the mouse!", 10, 30, 20, GREEN);
            DrawText("Pitch Black", (int)(480*0.2f), 272/2, 20, GREEN);
            DrawText("Dark", (int)(480*0.66f), 272/2, 20, GREEN);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i spot0 %.0f,%.0f fps %i", frame + 1, spots[0].position.x, spots[0].position.y, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

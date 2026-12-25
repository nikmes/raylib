/*******************************************************************************************
*
*   raylib [shaders] example - simple mask — PSP rewrite (Phase 13, G9)
*
*   Upstream: examples/shaders/shaders_simple_mask.c (Chris Camacho).
*   PSP adaptation: 480x272 window, bounded 600-frame run, DONE + sleep.
*
*   G9 policy (PSP has no programmable shader pipeline): mask.fs discards where
*   the mask's red < 0.25 and otherwise multiplies the plasma texel by the mask
*   colour, both sampled with per-frame animated offsets. The rewrite applies
*   that to a 128x128 packed RGBA4444 texture (32,768 B) on the CPU each frame
*   and maps it onto a torus/cube; the sphere is the untextured model behind
*   them. plasma is staged as 256x256 (plasma_256.png) because the 512x512
*   decode does not fit the 4 MB newlib heap next to mask.png; the torus and
*   sphere are built by mesh_local.h (par_shapes traps on PSP). Fixed-function alpha blending (RL_BLEND_ALPHA) lets the
*   alpha-0 mask holes show the background/sphere where the shader discarded.
*   Camera and model placement match upstream; the torus rotation is
*   deterministic per frame.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <math.h>
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include "mesh_local.h"

PSP_MODULE_INFO("simple_mask", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

#define MASK_W 128
#define MASK_H 128

static Color *plasmaColors;
static Color *maskColors;
static unsigned short outPixels[MASK_W*MASK_H];

static inline unsigned short Pack565(int r, int g, int b)
{
    return (unsigned short)(((r >> 3) & 0x1F) | (((g >> 2) & 0x3F) << 5) | (((b >> 3) & 0x1F) << 11));
}

static inline unsigned short Pack4444(int r, int g, int b, int a)
{
    return (unsigned short)(((r >> 4) & 0xF) | (((g >> 4) & 0xF) << 4) |
                            (((b >> 4) & 0xF) << 8) | (((a >> 4) & 0xF) << 12));
}

static int plasmaW, plasmaH, maskW, maskH;

static float Fract(float v) { return v - floorf(v); }

static inline Color SampleRepeat(const Color *img, int w, int h, float u, float v)
{
    int x = (int)(Fract(u)*(float)w);
    int y = (int)(Fract(v)*(float)h);
    if (x < 0) x = 0;
    if (x >= w) x = w - 1;
    if (y < 0) y = 0;
    if (y >= h) y = h - 1;
    return img[y*w + x];
}

static void RenderMask(int frame)
{
    const float mOffX = sinf(-(float)frame/150.0f)/10.0f;
    const float mOffY = cosf(-(float)frame/170.0f)/10.0f;
    const float pOffX = sinf((float)frame/90.0f)/8.0f;
    const float pOffY = cosf((float)frame/60.0f)/8.0f;

    for (int y = 0; y < MASK_H; y++)
    {
        for (int x = 0; x < MASK_W; x++)
        {
            const float u = (x + 0.5f)/(float)MASK_W;
            const float v = (y + 0.5f)/(float)MASK_H;

            const Color maskColour = SampleRepeat(maskColors, maskW, maskH, u + mOffX, v + mOffY);
            unsigned short p = 0;

            if (maskColour.r >= 64)     // 0.25 * 255
            {
                const Color texel = SampleRepeat(plasmaColors, plasmaW, plasmaH, u + pOffX, v + pOffY);
                p = Pack4444((texel.r*maskColour.r)/255, (texel.g*maskColour.g)/255,
                             (texel.b*maskColour.b)/255, maskColour.a);
            }
            outPixels[y*MASK_W + x] = p;
        }
    }
}

int main(void)
{
    InitWindow(480, 272, "raylib [shaders] example - simple mask");

    Camera camera = { 0 };
    camera.position = (Vector3){ 0.0f, 1.0f, 2.0f };
    camera.target = (Vector3){ 0.0f, 0.0f, 0.0f };
    camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };
    camera.fovy = 45.0f;
    camera.projection = CAMERA_PERSPECTIVE;

    // Local torus/sphere instead of GenMeshTorus/GenMeshSphere: the par_shapes
    // generators trap with FPU IUV on PSP (uninitialised normals normalised
    // during welding, see mesh_local.h).
    Mesh meshTorus = LocalMeshTorus(0.3f, 1, 16, 32);
    Model modelTorus = LoadModelFromMesh(meshTorus);
    Mesh meshCube = GenMeshCube(0.8f, 0.8f, 0.8f);
    Model modelCube = LoadModelFromMesh(meshCube);
    Mesh meshSphere = LocalMeshSphere(1, 16, 16);
    Model modelSphere = LoadModelFromMesh(meshSphere);

    Image imgPlasma = LoadImage("resources/plasma_256.png");
    plasmaW = imgPlasma.width; plasmaH = imgPlasma.height;
    plasmaColors = LoadImageColors(imgPlasma);
    UnloadImage(imgPlasma);
    Image imgMask = LoadImage("resources/mask.png");
    maskW = imgMask.width; maskH = imgMask.height;
    maskColors = LoadImageColors(imgMask);
    UnloadImage(imgMask);
    TraceLog(LOG_INFO, "IMG plasma %ix%i mask %ix%i", plasmaW, plasmaH, maskW, maskH);

    PSP_SetTextureFormat(PSP_TEXTURE_4444);
    RenderMask(0);

    Image outImage = {
        .data = outPixels,
        .width = MASK_W,
        .height = MASK_H,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R4G4B4A4
    };
    Texture2D texMasked = LoadTextureFromImage(outImage);
    TraceLog(LOG_INFO, "TEX masked %ix%i", texMasked.width, texMasked.height);

    modelTorus.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texMasked;
    modelCube.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = texMasked;

    Vector3 rotation = { 0 };
    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        scePowerTick(PSP_POWER_TICK_ALL);

        rotation.x += 0.01f;
        rotation.y += 0.005f;
        rotation.z -= 0.0025f;

        RenderMask(frame);
        UpdateTexture(texMasked, outPixels);

        modelTorus.transform = MatrixRotateXYZ(rotation);

        BeginDrawing();

            ClearBackground(DARKBLUE);

            BeginMode3D(camera);

                BeginBlendMode(BLEND_ALPHA);
                DrawModel(modelTorus, (Vector3){ 0.5f, 0.0f, 0.0f }, 1, WHITE);
                DrawModelEx(modelCube, (Vector3){ -0.5f, 0.0f, 0.0f }, (Vector3){ 1.0f, 1.0f, 0.0f }, 50, (Vector3){ 1.0f, 1.0f, 1.0f }, WHITE);
                DrawModel(modelSphere, (Vector3){ 0.0f, 0.0f, -1.5f }, 1, WHITE);
                DrawGrid(10, 1.0f);

            EndMode3D();

            DrawRectangle(10, 244, MeasureText(TextFormat("Frame: %i", frame + 1), 10) + 8, 20, BLUE);
            DrawText(TextFormat("Frame: %i", frame + 1), 14, 249, 10, WHITE);

        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

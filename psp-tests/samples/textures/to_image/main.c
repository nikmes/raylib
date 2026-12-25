/*******************************************************************************************
*
*   raylib [textures] example - to image (PSP port, P13-S11)
*
*   Ported from examples/textures/textures_to_image.c.
*   Screen adapted to 480x272 with the upstream 800x450 virtual frame (0.6 camera).
*   The upstream round trip is image -> texture -> LoadImageFromTexture -> texture.
*   raylib's LoadImageFromTexture / rlReadTexturePixels is blank on PSP (G7 open:
*   src/platforms/rl_native.c:259 allocates a zeroed buffer and warns), but the
*   framebuffer readback works. The sample-local equivalent renders the texture
*   1:1 into a 256x256 8888 render target (colour 262,144 + depth 139,264 =
*   401,408 B, free 515,584 B), reads it back with glReadPixels while bound
*   (rtt_probe MODE=readback / P13-S10 mouse_painting pattern), flips the GL
*   rows top-down, and recreates the texture from the recovered image.
*   raylib_logo.png is 256x256 RGB (no alpha), so the opaque-target rule does
*   not lose anything; the logo is uploaded and re-uploaded at 5650 (131,072 B).
*   Bounded 600-frame run. No DrawFPS.
*
********************************************************************************************/

#include <pspkernel.h>
#include <psppower.h>
#include <string.h>
#include "raylib.h"
#include "psp_input.h"
#if defined(RLPSP_NATIVE)
    #include "platforms/rlpsp_native_gl.h"   // glReadPixels for the readback
#endif
void rlDrawRenderBatchActive(void);           // rlgl.h: flush the pending batch before readback

PSP_MODULE_INFO("textures_to_image", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(4096);

// LoadImageFromTexture replacement: render the texture into a 256x256 8888 target
// and read the bound framebuffer back (GL rows are bottom-up -> flip to top-down).
static Image ReadTextureViaTarget(Texture2D texture)
{
    const int w = texture.width;
    const int h = texture.height;
    static unsigned char readback[256*256*4];   // 262,144 B (BSS)

    Image image = { 0 };
    if ((w*h*4) > (int)sizeof(readback)) return image;

    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    RenderTexture2D target = LoadRenderTextureEx(w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    PSP_SetTextureFormat(prevFormat);
    TraceLog(LOG_INFO, "TOIMAGE target %ix%i id=%u tex=%u depth=%u (8888)",
             target.texture.width, target.texture.height, target.id, target.texture.id, target.depth.id);

    BeginTextureMode(target);
        ClearBackground(BLACK);
        DrawTexture(texture, 0, 0, WHITE);
        rlDrawRenderBatchActive();
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, readback);
    EndTextureMode();
    UnloadRenderTexture(target);

    image.data = MemAlloc((unsigned int)(w*h*4));
    memcpy(image.data, readback, (size_t)w*h*4);
    image.width = w;
    image.height = h;
    image.mipmaps = 1;
    image.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    ImageFlipVertical(&image);
    return image;
}

//------------------------------------------------------------------------------------
// Program main entry point
//------------------------------------------------------------------------------------
int main(void)
{
    const int screenWidth = 800;    // upstream virtual frame
    const int screenHeight = 450;

    InitWindow(480, 272, "raylib [textures] example - to image");

    // NOTE: Textures MUST be loaded after Window initialization (OpenGL context is required)

    Image image = LoadImage("resources/raylib_logo.png");  // Load image data into CPU memory (RAM)
    int prevFormat = PSP_GetTextureFormat();
    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    Texture2D texture = LoadTextureFromImage(image);       // Image converted to texture, GPU memory (RAM -> VRAM)
    PSP_SetTextureFormat(prevFormat);
    UnloadImage(image);                                    // Unload image data from CPU memory (RAM)
    TraceLog(LOG_INFO, "TOIMAGE source tex=%u %ix%i", texture.id, texture.width, texture.height);

    image = ReadTextureViaTarget(texture);                 // Load image from GPU texture (VRAM -> RAM)
    UnloadTexture(texture);                                // Unload texture from GPU memory (VRAM)

    if (image.data != NULL)
    {
        unsigned int sum = 0;
        int nonzero = 0;
        const unsigned char *px = (const unsigned char *)image.data;
        for (int i = 0; i < image.width*image.height; i++)
        {
            sum += (unsigned int)(px[i*4 + 0] + px[i*4 + 1] + px[i*4 + 2]);
            if (px[i*4 + 0] | px[i*4 + 1] | px[i*4 + 2]) nonzero++;
        }
        TraceLog(LOG_INFO, "TOIMAGE readback %ix%i nonzero=%i sum=%u", image.width, image.height, nonzero, sum);
    }
    else TraceLog(LOG_WARNING, "TOIMAGE readback failed");

    PSP_SetTextureFormat(PSP_TEXTURE_5650);
    texture = LoadTextureFromImage(image);                 // Recreate texture from retrieved image data (RAM -> VRAM)
    PSP_SetTextureFormat(prevFormat);
    UnloadImage(image);                                    // Unload retrieved image data from CPU memory (RAM)
    TraceLog(LOG_INFO, "TOIMAGE recreated tex=%u %ix%i", texture.id, texture.width, texture.height);

    SetTargetFPS(60);

    for (int frame = 0; frame < 600; frame++)
    {
        pspFrame = frame;
        scePowerTick(PSP_POWER_TICK_ALL);

        BeginDrawing();
            ClearBackground(RAYWHITE);

            BeginMode2D(PspSceneCamera());
                DrawTexture(texture, screenWidth/2 - texture.width/2, screenHeight/2 - texture.height/2, WHITE);
                DrawText("this IS a texture loaded from an image!", 300, 370, 10, GRAY);
            EndMode2D();
        EndDrawing();

        if (((frame + 1)%60) == 0) TraceLog(LOG_INFO, "FRAME %i fps %i", frame + 1, GetFPS());
    }

    // De-Initialization
    UnloadTexture(texture);       // Texture unloading

    TraceLog(LOG_INFO, "DONE frames %i", 600);
    sceKernelSleepThread();

    return 0;
}

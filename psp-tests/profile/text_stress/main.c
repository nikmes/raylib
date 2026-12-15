/*
 * text_stress - P10-S55 T1 guarded sampling fixture.
 *
 * Draws many default-font text lines at several sizes plus a live HUD so the sampler sees
 * DrawTextEx, the glyph cache path and the text batch. No external asset is required.
 * PSP_PROFILE_SELF=1 adds the Studio self-report; the default build is a plain probe.
 */

#include <pspkernel.h>
#include <stdio.h>

#include "raylib.h"
#include "psp_selfreport.h"

PSP_MODULE_INFO("text_stress", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef STRESS_VSYNC
    #define STRESS_VSYNC 1
#endif

static const char *lines[] = {
    "The quick brown fox jumps over the lazy dog 0123456789",
    "PSP Performance Studio whole-library profiling survey",
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz",
    "Pack my box with five dozen liquor jugs !@#$%^&*()",
    "How vexingly quick daft zebras jump; 3.1415926 ms",
    "Sphinx of black quartz, judge my vow - 60 fps target",
    "Jackdaws love my big sphinx of quartz 480x272",
    "Waltz, bad nymph, for quick jigs vex? 16.666 ms",
    "Glib jocks quiz nymph to vex dwarf 7000 sprites",
    "By Jove, my quick study of lexicography won a prize",
    "Two driven jocks help fax my big quiz 12288 quads",
    "The five boxing wizards jump quickly 0x1234ABCD",
};
#define LINE_COUNT ((int)(sizeof(lines)/sizeof(lines[0])))

int main(void)
{
    InitWindow(480, 272, "text stress");
    PSP_PROFILE_SELF_REPORT("text_stress");
    PSP_SetVsync(STRESS_VSYNC);
    SetTargetFPS(0);

    Font font = GetFontDefault();
    double sum = 0.0;
    int frames = 0;

    while (frames < FRAMES)
    {
        int size = 8 + (frames % 6)*2;
        int spacing = 1 + (frames % 3);

        BeginDrawing();
            ClearBackground((Color){ 10, 14, 28, 255 });

            for (int i = 0; i < LINE_COUNT; i++)
            {
                const char *text = lines[(i + frames/30) % LINE_COUNT];
                int y = 6 + i*15;
                Color c = (Color){
                    (unsigned char)(140 + ((i*37 + frames) % 100)),
                    (unsigned char)(160 + ((i*53) % 80)),
                    (unsigned char)(190 + ((i*29) % 60)),
                    255
                };
                DrawTextEx(font, text, (Vector2){ (float)(6 + (frames % 8)), (float)y },
                           (float)size, (float)spacing, c);
            }

            DrawRectangle(8, 222, 464, 40, (Color){ 2, 4, 10, 210 });
            DrawRectangleLines(8, 222, 464, 40, (Color){ 70, 120, 190, 255 });
            DrawText(TextFormat("text_stress frame %d  fps %d  size %d", frames, GetFPS(), size),
                     14, 226, 12, RAYWHITE);
            DrawTextEx(font,
                       TextFormat("glyphs %d  texture %u  spacing %d",
                                  font.glyphCount, font.texture.id, spacing),
                       (Vector2){ 14.0f, 242.0f }, 12.0f, 1.0f,
                       (Color){ 150, 190, 240, 255 });
        EndDrawing();

        sum += GetFrameTime();
        frames++;
    }

    double avg = (frames > 0)? (sum/frames)*1000.0 : 0.0;
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frames, avg, (avg > 0.0)? 1000.0/avg : 0.0);
    TraceLog(LOG_INFO, "DONE frames %d", frames);
    sceKernelSleepThread();
    return 0;
}

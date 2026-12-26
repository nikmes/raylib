/**********************************************************************************************
*
*   rtext - Basic functions to load fonts and draw text
*
*   CONFIGURATION:
*       #define SUPPORT_MODULE_RTEXT        1
*           rtext module is included in the build
*
*       #define SUPPORT_FILEFORMAT_FNT      1
*       #define SUPPORT_FILEFORMAT_TTF      1
*       #define SUPPORT_FILEFORMAT_BDF      0
*           Selected desired fileformats to be supported for loading. Some of those formats are
*           supported by default, to remove support, #define as 0 in this module or your build system
*
*       #define MAX_TEXT_BUFFER_LENGTH   1024
*           Text functions using static buffer max size
*
*       #define MAX_TEXTSPLIT_COUNT       128
*           TextSplit() function static substrings pointers array (pointing to static buffer)
*
*       #define FONT_ATLAS_CORNER_REC_SIZE  3
*           On font atlas image generation [GenImageFontAtlas()], add a NxN pixels white rectangle
*           at the bottom-right corner of the atlas. It can be useful to for shapes drawing, to allow
*           drawing text and shapes with a single draw call [SetShapesTexture()]
*
*   DEPENDENCIES:
*       stb_truetype  - Load TTF file and rasterize characters data
*       stb_rect_pack - Rectangles packing algorithms, required for font atlas generation
*
*
*   LICENSE: zlib/libpng
*
*   Copyright (c) 2013-2026 Ramon Santamaria (@raysan5)
*
*   This software is provided "as-is", without any express or implied warranty. In no event
*   will the authors be held liable for any damages arising from the use of this software.
*
*   Permission is granted to anyone to use this software for any purpose, including commercial
*   applications, and to alter it and redistribute it freely, subject to the following restrictions:
*
*     1. The origin of this software must not be misrepresented; you must not claim that you
*     wrote the original software. If you use this software in a product, an acknowledgment
*     in the product documentation would be appreciated but is not required.
*
*     2. Altered source versions must be plainly marked as such, and must not be misrepresented
*     as being the original software.
*
*     3. This notice may not be removed or altered from any source distribution.
*
**********************************************************************************************/

#include "raylib.h"         // Declares module functions

#include "config.h"         // Defines module configuration flags

#if SUPPORT_MODULE_RTEXT

#include "rlgl.h"           // OpenGL abstraction layer to OpenGL 1.1, 2.1, 3.3+ or ES2 -> Only DrawTextPro()
#if defined(PLATFORM_PSP)
    #include "platforms/rlpsp_asset.h"
#endif

#include <stdlib.h>         // Required for: malloc(), free()
#include <stdio.h>          // Required for: vsprintf(), snprintf()
#include <string.h>         // Required for: strcmp(), strstr(), strncpy(), sscanf() [Used in LoadBMFont()]
#include <stdarg.h>         // Required for: va_list, va_start(), vsprintf(), va_end() [Used in TextFormat()]
#include <ctype.h>          // Required for: toupper(), tolower() [Used in TextToUpper(), TextToLower()]

#if SUPPORT_FILEFORMAT_TTF || SUPPORT_FILEFORMAT_BDF
    #if defined(__GNUC__) // GCC and Clang
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wunused-function"
    #endif

    #define STB_RECT_PACK_IMPLEMENTATION
    #include "external/stb_rect_pack.h"     // Required for: ttf/bdf font rectangles packaging

    #include <math.h>   // Required for: ttf/bdf font rectangles packaging

    #if defined(__GNUC__) // GCC and Clang
        #pragma GCC diagnostic pop
    #endif
#endif

#if SUPPORT_FILEFORMAT_TTF
    #if defined(__GNUC__) // GCC and Clang
        #pragma GCC diagnostic push
        #pragma GCC diagnostic ignored "-Wunused-function"
    #endif

    #define STBTT_malloc(x,u) ((void)(u),RL_MALLOC(x))
    #define STBTT_free(x,u) ((void)(u),RL_FREE(x))

    #define STBTT_STATIC
    #define STB_TRUETYPE_IMPLEMENTATION
    #include "external/stb_truetype.h"      // Required for: ttf font data reading

    #if defined(__GNUC__) // GCC and Clang
        #pragma GCC diagnostic pop
    #endif
#endif

//----------------------------------------------------------------------------------
// Defines and Macros
//----------------------------------------------------------------------------------
#ifndef MAX_TEXT_BUFFER_LENGTH
    #define MAX_TEXT_BUFFER_LENGTH     1024         // Size of internal static buffers used on some functions:
                                                    // TextFormat(), TextSubtext(), TextToUpper(), TextToLower(), TextToPascal(), TextSplit()
#endif
#ifndef MAX_TEXTSPLIT_COUNT
    #define MAX_TEXTSPLIT_COUNT         128         // Maximum number of substrings to split: TextSplit()
#endif

#ifndef FONT_ATLAS_CORNER_REC_SIZE
    // On font atlas image generation [GenImageFontAtlas()], add a 3x3 pixels white rectangle
    // at the bottom-right corner of the atlas. It can be useful for shapes drawing, to allow
    // drawing text and shapes with a single draw call [SetShapesTexture()]
    #define FONT_ATLAS_CORNER_REC_SIZE    3         // Size of white rectangle drawn on font atlas on font loading
#endif

//----------------------------------------------------------------------------------
// Types and Structures Definition
//----------------------------------------------------------------------------------
//...

//----------------------------------------------------------------------------------
// Global variables
//----------------------------------------------------------------------------------
// Default font provided by raylib
// NOTE: Default font is loaded on InitWindow() and disposed on CloseWindow() [module: core]
static Font defaultFont = { 0 };

// Text vertical line spacing in pixels (between lines)
static int textLineSpacing = 2;

//----------------------------------------------------------------------------------
// Other Modules Functions Declaration (required by text)
//----------------------------------------------------------------------------------
//...

//----------------------------------------------------------------------------------
// Module Internal Functions Declaration
//----------------------------------------------------------------------------------
#if SUPPORT_FILEFORMAT_FNT
static Font LoadBMFont(const char *fileName);   // Load a BMFont file (AngelCode font file)
#endif
#if SUPPORT_FILEFORMAT_BDF
static GlyphInfo *LoadFontDataBDF(const unsigned char *fileData, int dataSize, const int *codepoints, int codepointCount, int *outFontSize);
#endif

static const unsigned int defaultFontData[512] = {
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00200020, 0x0001b000, 0x00000000, 0x00000000, 0x8ef92520, 0x00020a00, 0x7dbe8000, 0x1f7df45f,
    0x4a2bf2a0, 0x0852091e, 0x41224000, 0x10041450, 0x2e292020, 0x08220812, 0x41222000, 0x10041450, 0x10f92020, 0x3efa084c, 0x7d22103c, 0x107df7de,
    0xe8a12020, 0x08220832, 0x05220800, 0x10450410, 0xa4a3f000, 0x08520832, 0x05220400, 0x10450410, 0xe2f92020, 0x0002085e, 0x7d3e0281, 0x107df41f,
    0x00200000, 0x8001b000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0xc0000fbe, 0xfbf7e00f, 0x5fbf7e7d, 0x0050bee8, 0x440808a2, 0x0a142fe8, 0x50810285, 0x0050a048,
    0x49e428a2, 0x0a142828, 0x40810284, 0x0048a048, 0x10020fbe, 0x09f7ebaf, 0xd89f3e84, 0x0047a04f, 0x09e48822, 0x0a142aa1, 0x50810284, 0x0048a048,
    0x04082822, 0x0a142fa0, 0x50810285, 0x0050a248, 0x00008fbe, 0xfbf42021, 0x5f817e7d, 0x07d09ce8, 0x00008000, 0x00000fe0, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x000c0180,
    0xdfbf4282, 0x0bfbf7ef, 0x42850505, 0x004804bf, 0x50a142c6, 0x08401428, 0x42852505, 0x00a808a0, 0x50a146aa, 0x08401428, 0x42852505, 0x00081090,
    0x5fa14a92, 0x0843f7e8, 0x7e792505, 0x00082088, 0x40a15282, 0x08420128, 0x40852489, 0x00084084, 0x40a16282, 0x0842022a, 0x40852451, 0x00088082,
    0xc0bf4282, 0xf843f42f, 0x7e85fc21, 0x3e0900bf, 0x00000000, 0x00000004, 0x00000000, 0x000c0180, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x04000402, 0x41482000, 0x00000000, 0x00000800,
    0x04000404, 0x4100203c, 0x00000000, 0x00000800, 0xf7df7df0, 0x514bef85, 0xbefbefbe, 0x04513bef, 0x14414500, 0x494a2885, 0xa28a28aa, 0x04510820,
    0xf44145f0, 0x474a289d, 0xa28a28aa, 0x04510be0, 0x14414510, 0x494a2884, 0xa28a28aa, 0x02910a00, 0xf7df7df0, 0xd14a2f85, 0xbefbe8aa, 0x011f7be0,
    0x00000000, 0x00400804, 0x20080000, 0x00000000, 0x00000000, 0x00600f84, 0x20080000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0xac000000, 0x00000f01, 0x00000000, 0x00000000, 0x24000000, 0x00000f01, 0x00000000, 0x06000000, 0x24000000, 0x00000f01, 0x00000000, 0x09108000,
    0x24fa28a2, 0x00000f01, 0x00000000, 0x013e0000, 0x2242252a, 0x00000f52, 0x00000000, 0x038a8000, 0x2422222a, 0x00000f29, 0x00000000, 0x010a8000,
    0x2412252a, 0x00000f01, 0x00000000, 0x010a8000, 0x24fbe8be, 0x00000f01, 0x00000000, 0x0ebe8000, 0xac020000, 0x00000f01, 0x00000000, 0x00048000,
    0x0003e000, 0x00000f00, 0x00000000, 0x00008000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000038, 0x8443b80e, 0x00203a03,
    0x02bea080, 0xf0000020, 0xc452208a, 0x04202b02, 0xf8029122, 0x07f0003b, 0xe44b388e, 0x02203a02, 0x081e8a1c, 0x0411e92a, 0xf4420be0, 0x01248202,
    0xe8140414, 0x05d104ba, 0xe7c3b880, 0x00893a0a, 0x283c0e1c, 0x04500902, 0xc4400080, 0x00448002, 0xe8208422, 0x04500002, 0x80400000, 0x05200002,
    0x083e8e00, 0x04100002, 0x804003e0, 0x07000042, 0xf8008400, 0x07f00003, 0x80400000, 0x04000022, 0x00000000, 0x00000000, 0x80400000, 0x04000002,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00800702, 0x1848a0c2, 0x84010000, 0x02920921, 0x01042642, 0x00005121, 0x42023f7f, 0x00291002,
    0xefc01422, 0x7efdfbf7, 0xefdfa109, 0x03bbbbf7, 0x28440f12, 0x42850a14, 0x20408109, 0x01111010, 0x28440408, 0x42850a14, 0x2040817f, 0x01111010,
    0xefc78204, 0x7efdfbf7, 0xe7cf8109, 0x011111f3, 0x2850a932, 0x42850a14, 0x2040a109, 0x01111010, 0x2850b840, 0x42850a14, 0xefdfbf79, 0x03bbbbf7,
    0x001fa020, 0x00000000, 0x00001000, 0x00000000, 0x00002070, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x08022800, 0x00012283, 0x02430802, 0x01010001, 0x8404147c, 0x20000144, 0x80048404, 0x00823f08, 0xdfbf4284, 0x7e03f7ef, 0x142850a1, 0x0000210a,
    0x50a14684, 0x528a1428, 0x142850a1, 0x03efa17a, 0x50a14a9e, 0x52521428, 0x142850a1, 0x02081f4a, 0x50a15284, 0x4a221428, 0xf42850a1, 0x03efa14b,
    0x50a16284, 0x4a521428, 0x042850a1, 0x0228a17a, 0xdfbf427c, 0x7e8bf7ef, 0xf7efdfbf, 0x03efbd0b, 0x00000000, 0x04000000, 0x00000000, 0x00000008,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00200508, 0x00840400, 0x11458122, 0x00014210,
    0x00514294, 0x51420800, 0x20a22a94, 0x0050a508, 0x00200000, 0x00000000, 0x00050000, 0x08000000, 0xfefbefbe, 0xfbefbefb, 0xfbeb9114, 0x00fbefbe,
    0x20820820, 0x8a28a20a, 0x8a289114, 0x3e8a28a2, 0xfefbefbe, 0xfbefbe0b, 0x8a289114, 0x008a28a2, 0x228a28a2, 0x08208208, 0x8a289114, 0x088a28a2,
    0xfefbefbe, 0xfbefbefb, 0xfa2f9114, 0x00fbefbe, 0x00000000, 0x00000040, 0x00000000, 0x00000000, 0x00000000, 0x00000020, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00210100, 0x00000004, 0x00000000, 0x00000000, 0x14508200, 0x00001402, 0x00000000, 0x00000000,
    0x00000010, 0x00000020, 0x00000000, 0x00000000, 0xa28a28be, 0x00002228, 0x00000000, 0x00000000, 0xa28a28aa, 0x000022e8, 0x00000000, 0x00000000,
    0xa28a28aa, 0x000022a8, 0x00000000, 0x00000000, 0xa28a28aa, 0x000022e8, 0x00000000, 0x00000000, 0xbefbefbe, 0x00003e2f, 0x00000000, 0x00000000,
    0x00000004, 0x00002028, 0x00000000, 0x00000000, 0x80000000, 0x00003e0f, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000,
    0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000 };

// P18-S2: build the 128x128 gray+alpha default-font atlas from the packed bits.
static Image pspBuildDefaultFontAtlas(void)
{
    Image imFont = {
        .data = RL_CALLOC(128*128, 2),  // 2 bytes per pixel (gray + alpha)
        .width = 128,
        .height = 128,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA
    };

    for (int i = 0, counter = 0; i < imFont.width*imFont.height; i += 32)
    {
        for (int j = 31; j >= 0; j--)
        {
            if (defaultFontData[counter] & (1u << j))
            {
                // NOTE: Unreferencing data as short, so,
                // considering data as little-endian (alpha + gray)
                ((unsigned short *)imFont.data)[i + j] = 0xffff;
            }
            else
            {
                ((unsigned char *)imFont.data)[(i + j)*sizeof(short)] = 0xff;
                ((unsigned char *)imFont.data)[(i + j)*sizeof(short) + 1] = 0x00;
            }
        }
        counter++;
    }

    return imFont;
}

#if defined(PLATFORM_PSP)
static int defaultFontImagesReady = 0;
#endif

extern void LoadFontDefault(void);
extern void UnloadFontDefault(void);

//----------------------------------------------------------------------------------
// Module Functions Definition
//----------------------------------------------------------------------------------
// Load raylib default font
extern void LoadFontDefault(void)
{
    // Check to see if the font for an image has already been allocated,
    // and if no need to upload, then return
    if (defaultFont.glyphs != NULL) return;

    // NOTE: Using UTF-8 encoding table for Unicode U+0000..U+00FF Basic Latin + Latin-1 Supplement
    // REF: http://www.utf8-chartable.de/unicode-utf8-table.pl

    defaultFont.glyphCount = 224; // Number of glyphs included in our default font
    defaultFont.glyphPadding = 0; // Characters padding
#if defined(PLATFORM_PSP)
    defaultFontImagesReady = 0;
#endif
    int charsHeight = 10;
    int charsDivisor = 1; // Every char is separated from the consecutive by a 1 pixel divisor, horizontally and vertically

    int charsWidth[224] = { 3, 1, 4, 6, 5, 7, 6, 2, 3, 3, 5, 5, 2, 4, 1, 7, 5, 2, 5, 5, 5, 5, 5, 5, 5, 5, 1, 1, 3, 4, 3, 6,
                            7, 6, 6, 6, 6, 6, 6, 6, 6, 3, 5, 6, 5, 7, 6, 6, 6, 6, 6, 6, 7, 6, 7, 7, 6, 6, 6, 2, 7, 2, 3, 5,
                            2, 5, 5, 5, 5, 5, 4, 5, 5, 1, 2, 5, 2, 5, 5, 5, 5, 5, 5, 5, 4, 5, 5, 5, 5, 5, 5, 3, 1, 3, 4, 4,
                            1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                            1, 1, 5, 5, 5, 7, 1, 5, 3, 7, 3, 5, 4, 1, 7, 4, 3, 5, 3, 3, 2, 5, 6, 1, 2, 2, 3, 5, 6, 6, 6, 6,
                            6, 6, 6, 6, 6, 6, 7, 6, 6, 6, 6, 6, 3, 3, 3, 3, 7, 6, 6, 6, 6, 6, 6, 5, 6, 6, 6, 6, 6, 6, 4, 6,
                            5, 5, 5, 5, 5, 5, 9, 5, 5, 5, 5, 5, 2, 2, 3, 3, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 3, 5 };

    // Re-construct image from defaultFontData and generate OpenGL texture
    //----------------------------------------------------------------------
    Image imFont = pspBuildDefaultFontAtlas();

    defaultFont.texture = LoadTextureFromImage(imFont);

    // Check again if font glyph data has been already loaded
    // to avoid reallocating the glyphs and rects
    if (defaultFont.glyphs != NULL)
    {
        UnloadImage(imFont);
        return;
    }

    // Reconstruct charSet using charsWidth[], charsHeight, charsDivisor, glyphCount
    //------------------------------------------------------------------------------
    // Allocate space for our characters info data
    // NOTE: This memory must be freed at end! --> Done by CloseWindow()
    defaultFont.glyphs = (GlyphInfo *)RL_CALLOC(defaultFont.glyphCount, sizeof(GlyphInfo));
    defaultFont.recs = (Rectangle *)RL_CALLOC(defaultFont.glyphCount, sizeof(Rectangle));

    int currentLine = 0;
    int currentPosX = charsDivisor;
    int testPosX = charsDivisor;

    for (int i = 0; i < defaultFont.glyphCount; i++)
    {
        defaultFont.glyphs[i].value = 32 + i;  // First char is 32

        defaultFont.recs[i].x = (float)currentPosX;
        defaultFont.recs[i].y = (float)(charsDivisor + currentLine*(charsHeight + charsDivisor));
        defaultFont.recs[i].width = (float)charsWidth[i];
        defaultFont.recs[i].height = (float)charsHeight;

        testPosX += (int)(defaultFont.recs[i].width + (float)charsDivisor);

        if (testPosX >= imFont.width)
        {
            currentLine++;
            currentPosX = 2*charsDivisor + charsWidth[i];
            testPosX = currentPosX;

            defaultFont.recs[i].x = (float)charsDivisor;
            defaultFont.recs[i].y = (float)(charsDivisor + currentLine*(charsHeight + charsDivisor));
        }
        else currentPosX = testPosX;

        // NOTE: On default font character offsets and xAdvance are not required
        defaultFont.glyphs[i].offsetX = 0;
        defaultFont.glyphs[i].offsetY = 0;
        defaultFont.glyphs[i].advanceX = 0;

        // P18-S2: glyph images are only needed by ImageTextEx/ImageDrawText; on PSP
        // materialise them lazily on first image-text use instead of 224 allocations at boot.
#if defined(PLATFORM_PSP)
        defaultFont.glyphs[i].image = (Image){ 0 };
#else
        defaultFont.glyphs[i].image = ImageFromImage(imFont, defaultFont.recs[i]);
#endif
    }

    UnloadImage(imFont);

    defaultFont.baseSize = (int)defaultFont.recs[0].height;

#if defined(PLATFORM_PSP)
    // InitWindow leaves shapes on the 1x1 white texel so it can skip the font. Once the
    // default font is loaded on demand, restore the standard font white rectangle so
    // shape/text batching and pixels match the eager build.
    #if SUPPORT_MODULE_RSHAPES
    if ((GetShapesTexture().id == 0) || (GetShapesTexture().id == 1))
    {
        Rectangle rec = defaultFont.recs[95];
        if (IsWindowState(FLAG_MSAA_4X_HINT))
            SetShapesTexture(defaultFont.texture, (Rectangle){ rec.x + 2, rec.y + 2, 1, 1 });
        else
            SetShapesTexture(defaultFont.texture, (Rectangle){ rec.x + 1, rec.y + 1, rec.width - 2, rec.height - 2 });
    }
    #endif
#endif

    TRACELOG(LOG_INFO, "FONT: Default font loaded successfully (%i glyphs)", defaultFont.glyphCount);
}

#if defined(PLATFORM_PSP)
// P18-S2: materialise the default font's glyph images on first ImageTextEx/ImageDrawText use.
extern void LoadFontDefaultGlyphImages(Font font)
{
    if (defaultFontImagesReady || (defaultFont.glyphs == NULL)) return;
    if ((font.glyphs != defaultFont.glyphs) || (font.recs != defaultFont.recs)) return;

    Image imFont = pspBuildDefaultFontAtlas();
    for (int i = 0; i < defaultFont.glyphCount; i++)
    {
        if (defaultFont.glyphs[i].image.data == NULL)
            defaultFont.glyphs[i].image = ImageFromImage(imFont, defaultFont.recs[i]);
    }
    UnloadImage(imFont);
    defaultFontImagesReady = 1;
}
#endif

// Unload raylib default font
extern void UnloadFontDefault(void)
{
#if defined(PLATFORM_PSP)
    PSP_TextCacheInvalidate();
    defaultFontImagesReady = 0;
#endif
    for (int i = 0; i < defaultFont.glyphCount; i++) UnloadImage(defaultFont.glyphs[i].image);
    UnloadTexture(defaultFont.texture);
    RL_FREE(defaultFont.glyphs);
    RL_FREE(defaultFont.recs);
    defaultFont.glyphCount = 0;
    defaultFont.glyphs = NULL;
    defaultFont.recs = NULL;
}

// Get the default font
Font GetFontDefault()
{
#if defined(PLATFORM_PSP)
    // P18-S2: default font is lazy for all PSP builds; InitWindow does not pay its upload
    // when the app supplies its own font or draws no text.
    if ((defaultFont.glyphs == NULL) && IsWindowReady()) LoadFontDefault();
#endif
    return defaultFont;
}

#if defined(PLATFORM_PSP)
// P18-S2 follow-up: identity checks must not trigger the lazy default-font load.
unsigned int rlpspDefaultFontTextureId(void)
{
    return defaultFont.texture.id;
}
#endif

// Load Font from file into GPU memory (VRAM)
// NOTE: Dependant on [rcore]: IsFileExtension()
Font LoadFont(const char *fileName)
{
    // Default values for ttf font generation
#ifndef FONT_TTF_DEFAULT_SIZE
    #define FONT_TTF_DEFAULT_SIZE           32      // TTF font generation default char size (char-height)
#endif
#ifndef FONT_TTF_DEFAULT_NUMCHARS
    #define FONT_TTF_DEFAULT_NUMCHARS       95      // TTF font generation default charset: 95 glyphs (ASCII 32..126)
#endif
#ifndef FONT_TTF_DEFAULT_FIRST_CHAR
    #define FONT_TTF_DEFAULT_FIRST_CHAR     32      // TTF font generation default first char for image sprite font (32-Space)
#endif
#ifndef FONT_TTF_DEFAULT_CHARS_PADDING
    #define FONT_TTF_DEFAULT_CHARS_PADDING   4      // TTF font generation default glyphs padding
#endif

    Font font = { 0 };

#if defined(PLATFORM_PSP) && defined(PSP_COOKED_ONLY) && (PSP_COOKED_ONLY == 1)
    font = LoadFontEx(fileName, FONT_TTF_DEFAULT_SIZE, NULL, FONT_TTF_DEFAULT_NUMCHARS);
    if (font.texture.id != 0) SetTextureFilter(font.texture, TEXTURE_FILTER_POINT);
    return font;
#else
#if SUPPORT_FILEFORMAT_TTF
    if (IsFileExtension(fileName, ".ttf") || IsFileExtension(fileName, ".otf")) font = LoadFontEx(fileName, FONT_TTF_DEFAULT_SIZE, NULL, FONT_TTF_DEFAULT_NUMCHARS);
    else
#endif
#if SUPPORT_FILEFORMAT_FNT
    if (IsFileExtension(fileName, ".fnt")) font = LoadBMFont(fileName);
    else
#endif
#if SUPPORT_FILEFORMAT_BDF
    if (IsFileExtension(fileName, ".bdf")) font = LoadFontEx(fileName, FONT_TTF_DEFAULT_SIZE, NULL, FONT_TTF_DEFAULT_NUMCHARS);
    else
#endif
    {
        Image image = LoadImage(fileName);
        if (image.data != NULL) font = LoadFontFromImage(image, MAGENTA, FONT_TTF_DEFAULT_FIRST_CHAR);
        else font = GetFontDefault();
        UnloadImage(image);
    }
#endif // PSP_COOKED_ONLY

    if (font.texture.id == 0) TRACELOG(LOG_WARNING, "FONT: [%s] Failed to load font texture -> Using default font", fileName);
    else
    {
        SetTextureFilter(font.texture, TEXTURE_FILTER_POINT); // By default, set point filter (the best performance)
        TRACELOG(LOG_INFO, "FONT: Data loaded successfully (%i pixel size | %i glyphs)", font.baseSize, font.glyphCount);
    }

    return font;
}

// Load font from file with defined codepoints and generation size
// WARNING: fontSize must be provided in pixels and represents maximum glyph height
// NOTE: codepoints + codepointCount define array of requested glyphs, use NULL and 0 to load the default character set (32..126)
// NOTE: Dependant on [rcore]: LoadFileData(), UnloadFileData(), GetFileExtension()
Font LoadFontEx(const char *fileName, int fontSize, const int *codepoints, int codepointCount)
{
    Font font = { 0 };

#if defined(PLATFORM_PSP) && ((defined(PSP_COOKED_ASSETS) && (PSP_COOKED_ASSETS == 1)) || (defined(PSP_COOKED_ONLY) && (PSP_COOKED_ONLY == 1)))
    {
        int r = PSP_TryLoadCookedFont(fileName, fontSize, codepoints, codepointCount, &font);
        if (r > 0) return font;
#if defined(PSP_COOKED_ONLY) && (PSP_COOKED_ONLY == 1)
        if (r == 0) TRACELOG(LOG_WARNING, "ASSET: cooked-only font unavailable [%s]", fileName);
        return font;
#else
        if (r != 0) return font;
#endif
    }
#endif

    // Loading file to memory
    int dataSize = 0;
    unsigned char *fileData = LoadFileData(fileName, &dataSize);

    if (fileData != NULL)
    {
        // Loading font from memory data
        font = LoadFontFromMemory(GetFileExtension(fileName), fileData, dataSize, fontSize, codepoints, codepointCount);

        UnloadFileData(fileData);
    }

    return font;
}

// Load an Image font file (XNA style)
Font LoadFontFromImage(Image image, Color key, int firstChar)
{
#ifndef MAX_GLYPHS_FROM_IMAGE
    #define MAX_GLYPHS_FROM_IMAGE   256     // Maximum number of glyphs supported on image scan
#endif

    #define COLOR_EQUAL(col1, col2) ((col1.r == col2.r) && (col1.g == col2.g) && (col1.b == col2.b) && (col1.a == col2.a))

    Font font = GetFontDefault();

    int charSpacing = 0;
    int lineSpacing = 0;

    // Allocate a temporal arrays for glyphs data measures,
    // once the actual number of glyphs is obtained, copy data to a sized array
    int tempCharValues[MAX_GLYPHS_FROM_IMAGE] = { 0 };
    Rectangle tempCharRecs[MAX_GLYPHS_FROM_IMAGE] = { 0 };

    Color *pixels = LoadImageColors(image);

    // Parse image data to get charSpacing and lineSpacing
    int x = 0;
    int y = 0;
    for (y = 0; y < image.height; y++)
    {
        for (x = 0; x < image.width; x++)
        {
            if (!COLOR_EQUAL(pixels[y*image.width + x], key)) break;
        }

        if (!COLOR_EQUAL(pixels[y*image.width + x], key)) break;
    }

    // Security check
    if ((x == 0) || (y == 0))
    {
        UnloadImageColors(pixels);
        return font;
    }

    charSpacing = x;
    lineSpacing = y;

    int charHeight = 0;
    int j = 0;

    while (((lineSpacing + j) < image.height) &&
        !COLOR_EQUAL(pixels[(lineSpacing + j)*image.width + charSpacing], key)) j++;

    charHeight = j;

    // Check array values to get characters: value, x, y, w, h
    int index = 0;
    int lineToRead = 0;
    int xPosToRead = charSpacing;

    // Parse image data to get rectangle sizes
    while ((lineSpacing + lineToRead*(charHeight + lineSpacing)) < image.height)
    {
        while ((xPosToRead < image.width) &&
              !COLOR_EQUAL((pixels[(lineSpacing + (charHeight+lineSpacing)*lineToRead)*image.width + xPosToRead]), key))
        {
            tempCharValues[index] = firstChar + index;

            tempCharRecs[index].x = (float)xPosToRead;
            tempCharRecs[index].y = (float)(lineSpacing + lineToRead*(charHeight + lineSpacing));
            tempCharRecs[index].height = (float)charHeight;

            int charWidth = 0;

            while (((xPosToRead + charWidth) < image.width) &&
                  !COLOR_EQUAL(pixels[(lineSpacing + (charHeight + lineSpacing)*lineToRead)*image.width + xPosToRead + charWidth], key)) charWidth++;

            tempCharRecs[index].width = (float)charWidth;

            index++;

            xPosToRead += (charWidth + charSpacing);
        }

        lineToRead++;
        xPosToRead = charSpacing;
    }

    // NOTE: Key color borders need to be removed from image to avoid weird
    // artifacts on texture scaling when using TEXTURE_FILTER_BILINEAR or TEXTURE_FILTER_TRILINEAR
    for (int i = 0; i < image.height*image.width; i++) if (COLOR_EQUAL(pixels[i], key)) pixels[i] = BLANK;

    // Create a new image with the processed color data (key color replaced by BLANK)
    Image imFontClear = {
        .data = pixels,
        .width = image.width,
        .height = image.height,
        .mipmaps = 1,
        .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8
    };

    // Set font with all data parsed from image
    font.texture = LoadTextureFromImage(imFontClear); // Convert processed image to OpenGL texture
    font.glyphCount = index;
    font.glyphPadding = 0;

    // Populate tempCharValues and tempCharsRecs with glyphs data
    // Move temp data to sized charValues and charRecs arrays
    font.glyphs = (GlyphInfo *)RL_CALLOC(font.glyphCount, sizeof(GlyphInfo));
    font.recs = (Rectangle *)RL_CALLOC(font.glyphCount, sizeof(Rectangle));

    for (int i = 0; i < font.glyphCount; i++)
    {
        font.glyphs[i].value = tempCharValues[i];

        // Get character rectangle in the font atlas texture
        font.recs[i] = tempCharRecs[i];

        // NOTE: On image based fonts (XNA style), character offsets and xAdvance are not required (set to 0)
        font.glyphs[i].offsetX = 0;
        font.glyphs[i].offsetY = 0;
        font.glyphs[i].advanceX = 0;

        // Fill character image data from imFontClear data
        font.glyphs[i].image = ImageFromImage(imFontClear, tempCharRecs[i]);
    }

    UnloadImage(imFontClear);     // Unload processed image once converted to texture

    font.baseSize = (int)font.recs[0].height;

    return font;
}

// Load font from memory buffer, fileType refers to extension: i.e. ".ttf"
Font LoadFontFromMemory(const char *fileType, const unsigned char *fileData, int dataSize, int fontSize, const int *codepoints, int codepointCount)
{
    Font font = { 0 };

    char fileExtLower[16] = { 0 };
    snprintf(fileExtLower, 16, "%s", TextToLower(fileType));

    font.baseSize = fontSize;
    font.glyphPadding = 0;

#if SUPPORT_FILEFORMAT_TTF
    if (TextIsEqual(fileExtLower, ".ttf") ||
        TextIsEqual(fileExtLower, ".otf"))
    {
        font.glyphs = LoadFontData(fileData, dataSize, font.baseSize, codepoints, (codepointCount > 0)? codepointCount : 95, FONT_DEFAULT, &font.glyphCount);
    }
    else
#endif
#if SUPPORT_FILEFORMAT_BDF
    if (TextIsEqual(fileExtLower, ".bdf"))
    {
        font.glyphs = LoadFontDataBDF(fileData, dataSize, codepoints, (codepointCount > 0)? codepointCount : 95, &font.baseSize);
        font.glyphCount = (codepointCount > 0)? codepointCount : 95;
    }
    else
#endif
    {
        font.glyphs = NULL;
    }

#if SUPPORT_FILEFORMAT_TTF || SUPPORT_FILEFORMAT_BDF
    if (font.glyphs != NULL)
    {
        font.glyphPadding = FONT_TTF_DEFAULT_CHARS_PADDING;

        Image imAtlas = GenImageFontAtlas(font.glyphs, &font.recs, font.glyphCount, font.baseSize, font.glyphPadding, 0);

#if defined(PLATFORM_PSP)
        // Sprint 019 T5: the GE samples at most 512x512, and pspgu silently skips the
        // swizzled upload above that width. A font that cannot fit must fail here, with
        // its glyph data released, rather than produce an uninitialised texture.
        if ((imAtlas.width > 512) || (imAtlas.height > 512))
        {
            TRACELOG(LOG_ERROR, "FONT: atlas %ix%i exceeds the PSP 512x512 limit; use fewer glyphs or a smaller size",
                     imAtlas.width, imAtlas.height);
            UnloadImage(imAtlas);
            UnloadFontData(font.glyphs, font.glyphCount);
            RL_FREE(font.recs);
            return GetFontDefault();
        }
#endif

        font.texture = LoadTextureFromImage(imAtlas);

        // Update glyphs[i].image to use alpha, required to be used on ImageDrawText()
        for (int i = 0; i < font.glyphCount; i++)
        {
            UnloadImage(font.glyphs[i].image);
            font.glyphs[i].image = ImageFromImage(imAtlas, font.recs[i]);
        }

        UnloadImage(imAtlas);

        TRACELOG(LOG_INFO, "FONT: Data loaded successfully (%i pixel size | %i glyphs)", font.baseSize, font.glyphCount);
    }
    else
    {
        TRACELOG(LOG_WARNING, "FONT: Font is not supported by LoadFontEx/LoadFontFromMemory or no glyphs found, reverted to default font");
        font = GetFontDefault();
    }
#else
    TRACELOG(LOG_WARNING, "FONT: Font is not supported by LoadFontEx/LoadFontFromMemory or no glyphs found, reverted to default font");
    font = GetFontDefault();
#endif

    return font;
}

// Check if font is valid (font data loaded)
// WARNING: GPU texture not checked
bool IsFontValid(Font font)
{
    return ((font.baseSize > 0) &&      // Validate font size
            (font.glyphCount > 0) &&    // Validate font contains some glyph
            (font.recs != NULL) &&      // Validate font recs defining glyphs on texture atlas
            (font.glyphs != NULL));     // Validate glyph data is loaded

    // NOTE: Further validations could be done to verify if recs and glyphs contain valid data (glyphs values, metrics...)
}

// Load font data for further use
// NOTE: Requires TTF font memory data and can generate SDF data
GlyphInfo *LoadFontData(const unsigned char *fileData, int dataSize, int fontSize, const int *codepoints, int codepointCount, int type, int *glyphCount)
{
    // NOTE: Using some SDF generation default values,
    // trades off precision with ability to handle *smaller* sizes
#ifndef FONT_SDF_CHAR_PADDING
    #define FONT_SDF_CHAR_PADDING            4      // SDF font generation char padding
#endif
#ifndef FONT_SDF_ON_EDGE_VALUE
    #define FONT_SDF_ON_EDGE_VALUE         128      // SDF font generation on edge value
#endif
#ifndef FONT_SDF_PIXEL_DIST_SCALE
    #define FONT_SDF_PIXEL_DIST_SCALE     64.0f     // SDF font generation pixel distance scale
#endif
#ifndef FONT_BITMAP_ALPHA_THRESHOLD
    #define FONT_BITMAP_ALPHA_THRESHOLD     80      // Bitmap (B&W) font generation alpha threshold
#endif

    GlyphInfo *glyphs = NULL;
    int glyphCounter = 0;

#if SUPPORT_FILEFORMAT_TTF
    // Load font data (including pixel data) from TTF memory file
    // NOTE: Loaded information should be enough to generate font image atlas, using any packaging method
    if (fileData != NULL)
    {
        bool genFontChars = false;
        stbtt_fontinfo fontInfo = { 0 };
        int *requiredCodepoints = (int *)codepoints;

        if (stbtt_InitFont(&fontInfo, (unsigned char *)fileData, 0)) // Initialize font for data reading
        {
            // Calculate font scale factor
            float scaleFactor = stbtt_ScaleForPixelHeight(&fontInfo, (float)fontSize);

            // Calculate font basic metrics
            // NOTE: ascent is equivalent to font baseline
            int ascent = 0;
            int descent = 0;
            int lineGap = 0;
            stbtt_GetFontVMetrics(&fontInfo, &ascent, &descent, &lineGap);

            // In case no chars count provided, default to 95
            codepointCount = (codepointCount > 0)? codepointCount : 95;

            // Fill fontChars in case not provided externally
            // NOTE: By default filling glyphCount consecutively, starting at 32 (Space)
            if (requiredCodepoints == NULL)
            {
                requiredCodepoints = (int *)RL_CALLOC(codepointCount, sizeof(int));
                for (int i = 0; i < codepointCount; i++) requiredCodepoints[i] = i + 32;
                genFontChars = true;
            }

            // Check available glyphs on provided font before loading them
            for (int i = 0, index; i < codepointCount; i++)
            {
                index = stbtt_FindGlyphIndex(&fontInfo, requiredCodepoints[i]);
                if (index > 0) glyphCounter++;
            }

            // WARNING: Allocating space for maximum number of codepoints
            glyphs = (GlyphInfo *)RL_CALLOC(glyphCounter, sizeof(GlyphInfo));
            glyphCounter = 0; // Reset to reuse

            int k = 0;
            for (int i = 0; i < codepointCount; i++)
            {
                int cpWidth = 0, cpHeight = 0;   // Codepoint width and height (on generation)
                int cp = requiredCodepoints[i];  // Codepoint value to get info for

                //  Render a unicode codepoint to a bitmap
                //      stbtt_GetCodepointBitmap()           -- allocates and returns a bitmap
                //      stbtt_GetCodepointBitmapBox()        -- how big the bitmap must be
                //      stbtt_MakeCodepointBitmap()          -- renders into a provided bitmap

                // Check if glyph is available in the font
                // WARNING: if (index == 0), glyph not found, it could fallback to default .notdef glyph (if defined in font)
                int index = stbtt_FindGlyphIndex(&fontInfo, cp);

                if (index > 0)
                {
                    // NOTE: Only storing glyphs for codepoints found in the font
                    glyphs[k].value = cp;

                    switch (type)
                    {
                        case FONT_DEFAULT:
                        case FONT_BITMAP:
                        {
                            glyphs[k].image.data = stbtt_GetCodepointBitmap(&fontInfo, scaleFactor, scaleFactor, cp,
                                &cpWidth, &cpHeight, &glyphs[k].offsetX, &glyphs[k].offsetY);
                        } break;
                        case FONT_SDF:
                        {
                            if (cp != 32)
                            {
                                glyphs[k].image.data = stbtt_GetCodepointSDF(&fontInfo, scaleFactor, cp,
                                    FONT_SDF_CHAR_PADDING, FONT_SDF_ON_EDGE_VALUE, FONT_SDF_PIXEL_DIST_SCALE,
                                    &cpWidth, &cpHeight, &glyphs[k].offsetX, &glyphs[k].offsetY);
                            }
                        } break;
                        //case FONT_MSDF:
                        default: break;
                    }

                    if (glyphs[k].image.data != NULL) // Glyph data has been found in the font
                    {
                        stbtt_GetCodepointHMetrics(&fontInfo, cp, &glyphs[k].advanceX, NULL);
                        glyphs[k].advanceX = (int)((float)glyphs[k].advanceX*scaleFactor);

                        // WARNING: If requested SDF font, sdf-glyph height is definitely bigger than fontSize due to FONT_SDF_CHAR_PADDING
                        if ((type != FONT_SDF) && (cpHeight > fontSize)) TRACELOG(LOG_WARNING, "FONT: [0x%04x] Glyph height is bigger than requested font size: %i > %i", cp, cpHeight, (int)fontSize);

                        // Load glyph image
                        glyphs[k].image.width = cpWidth;
                        glyphs[k].image.height = cpHeight;
                        glyphs[k].image.mipmaps = 1;
                        glyphs[k].image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;

                        glyphs[k].offsetY += (int)((float)ascent*scaleFactor);
                    }
                    //else TRACELOG(LOG_WARNING, "FONT: Glyph [0x%08x] has no image data available", cp); // Only reported for 0x20 and 0x3000

                    // Create an empty image for Unicode space characters, useful for sprite font generation
                    if ((cp == 0x20) ||   // ASCII space
                        (cp == 0xA0) ||   // No-break space
                        (cp == 0x1680) || // Ogham Space Mark
                        (cp == 0x2000) || // En Quad
                        (cp == 0x2001) || // Em Quad
                        (cp == 0x2002) || // En Space
                        (cp == 0x2003) || // Em Space
                        (cp == 0x2004) || // Three-per-em Space
                        (cp == 0x2005) || // Four-per-em Space
                        (cp == 0x2006) || // Six-per-em Space
                        (cp == 0x2007) || // Figure Space
                        (cp == 0x2008) || // Punctuation Space
                        (cp == 0x2009) || // Thin Space
                        (cp == 0x200A) || // Hair Space
                        (cp == 0x202F) || // Narrow No-break Space
                        (cp == 0x205F) || // Medium Mathematical Space
                        (cp == 0x3000))   // Ideographic Space
                    {
                        stbtt_GetCodepointHMetrics(&fontInfo, cp, &glyphs[k].advanceX, NULL);
                        glyphs[k].advanceX = (int)((float)glyphs[k].advanceX*scaleFactor);

                        Image imSpace = {
                            .data = NULL,
                            .width = glyphs[k].advanceX,
                            .height = fontSize,
                            .mipmaps = 1,
                            .format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE
                        };

                        // Only allocate space image if required
                        if (glyphs[k].advanceX > 0) imSpace.data = RL_CALLOC(glyphs[k].advanceX*fontSize, 1);
                        else glyphs[k].advanceX = 0;

                        glyphs[k].image = imSpace;
                    }

                    if (type == FONT_BITMAP)
                    {
                        // Aliased bitmap (black & white) font generation, avoiding anti-aliasing
                        // NOTE: For optimum results, bitmap font should be generated at base pixel size
                        for (int p = 0; p < cpWidth*cpHeight; p++)
                        {
                            if (((unsigned char *)glyphs[k].image.data)[p] < FONT_BITMAP_ALPHA_THRESHOLD)
                                ((unsigned char *)glyphs[k].image.data)[p] = 0;
                            else ((unsigned char *)glyphs[k].image.data)[p] = 255;
                        }
                    }

                    k++;
                    glyphCounter++;
                }
                else
                {
                    // WARNING: Glyph not found on font, optionally use a fallback glyph
                }
            }

            if (glyphCounter < codepointCount) TRACELOG(LOG_WARNING, "FONT: Requested codepoints glyphs found: [%i/%i]", k, codepointCount);
        }
        else TRACELOG(LOG_WARNING, "FONT: Failed to process TTF font data");

        if (genFontChars) RL_FREE(requiredCodepoints);
    }
#endif

    *glyphCount = glyphCounter;
    return glyphs;
}

// Generate image font atlas using chars info
// NOTE: Packing method: 0-Default, 1-Skyline
#if SUPPORT_FILEFORMAT_TTF || SUPPORT_FILEFORMAT_BDF
Image GenImageFontAtlas(const GlyphInfo *glyphs, Rectangle **glyphRecs, int glyphCount, int fontSize, int padding, int packMethod)
{
    Image imAtlas = { 0 };

    if (glyphs == NULL)
    {
        TRACELOG(LOG_WARNING, "FONT: Provided glyphs info not valid, returning empty image atlas");
        return imAtlas;
    }

    *glyphRecs = NULL;

    // In case no chars count provided, suppose default of 95
    glyphCount = (glyphCount > 0)? glyphCount : 95;

    // NOTE: Rectangles memory is loaded here!
    Rectangle *recs = (Rectangle *)RL_MALLOC(glyphCount * sizeof(Rectangle));

    // Calculate image size based on total glyph width and glyph row count
    int totalWidth = 0;
    //int maxGlyphWidth = 0; // Not currently used

    for (int i = 0; i < glyphCount; i++)
    {
        //if (glyphs[i].image.width > maxGlyphWidth) maxGlyphWidth = glyphs[i].image.width;
        totalWidth += glyphs[i].image.width + 2*padding;
    }

    int paddedFontSize = fontSize + 2*padding;

    // Estimate image atlas size from available data
    // NOTE: Multiplying total expected area by 1.2f scale factor but in case
    // some glyphs do not fit, the atlas height is scaled x2 to fit them
    float totalArea = totalWidth*paddedFontSize*1.2f;
    float imageMinSize = sqrtf(totalArea);
    int imageSize = (int)powf(2, ceilf(logf(imageMinSize)/logf(2)));

    if (totalArea < ((imageSize*imageSize)/2))
    {
        imAtlas.width = imageSize;    // Atlas bitmap width
        imAtlas.height = imageSize/2; // Atlas bitmap height
    }
    else
    {
        imAtlas.width = imageSize;   // Atlas bitmap width
        imAtlas.height = imageSize;  // Atlas bitmap height
    }

    int atlasDataSize = imAtlas.width*imAtlas.height; // Save total size for bounds checking
    imAtlas.data = (unsigned char *)RL_CALLOC(atlasDataSize, 1); // Create a bitmap to store characters (8 bpp)
    imAtlas.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
    imAtlas.mipmaps = 1;

    // DEBUG: View padding in the generated image setting a gray background...
    //for (int i = 0; i < imAtlas.width*imAtlas.height; i++) ((unsigned char *)imAtlas.data)[i] = 100;

    if (packMethod == 0) // Use basic packing algorithm
    {
        int offsetX = padding;
        int offsetY = padding;

        // NOTE: Using simple packaging, one char after another
        for (int i = 0; i < glyphCount; i++)
        {
            // Check remaining space for glyph
            if (offsetX >= (imAtlas.width - glyphs[i].image.width - 2*padding))
            {
                offsetX = padding;

                // NOTE: Be careful on offsetY for SDF fonts, by default SDF
                // use an internal padding of 4 pixels, it means char rectangle
                // height is bigger than fontSize, it could be up to (fontSize + 8)
                offsetY += (fontSize + 2*padding);

                if (offsetY > (imAtlas.height - fontSize - padding))
                {
                    TRACELOG(LOG_WARNING, "FONT: Updating atlas size to fit all characters");

                    // Update atlas size to fit all characters
                    int updatedAtlasHeight = imAtlas.height*2;
                    int updatedAtlasDataSize = imAtlas.width*updatedAtlasHeight;
                    unsigned char *updatedAtlasData = (unsigned char *)RL_CALLOC(updatedAtlasDataSize, 1);

                    memcpy(updatedAtlasData, imAtlas.data, atlasDataSize);
                    RL_FREE(imAtlas.data);
                    imAtlas.data = updatedAtlasData;
                    imAtlas.height = updatedAtlasHeight;
                    atlasDataSize = updatedAtlasDataSize;
                }
            }

            // Copy pixel data from glyph image to atlas
            if ((glyphs[i].image.data != NULL) &&
                (offsetX >= 0) && (offsetY >= 0) &&
                (offsetX + glyphs[i].image.width <= imAtlas.width) &&
                (offsetY + glyphs[i].image.height <= imAtlas.height))
            {
                for (int y = 0; y < glyphs[i].image.height; y++)
                {
                    memcpy((unsigned char *)imAtlas.data + (offsetY + y)*imAtlas.width + offsetX,
                           (const unsigned char *)glyphs[i].image.data + y*glyphs[i].image.width,
                           (size_t)glyphs[i].image.width);
                }
            }
            else
            {
                for (int y = 0; y < glyphs[i].image.height; y++)
                {
                    for (int x = 0; x < glyphs[i].image.width; x++)
                    {
                        int destX = offsetX + x;
                        int destY = offsetY + y;

                        // Security: check both lower and upper bounds
                        if ((destX >= 0) && (destX < imAtlas.width) && (destY >= 0) && (destY < imAtlas.height))
                        {
                            ((unsigned char *)imAtlas.data)[destY*imAtlas.width + destX] =
                                ((unsigned char *)glyphs[i].image.data)[y*glyphs[i].image.width + x];
                        }
                    }
                }
            }

            // Fill chars rectangles in atlas info
            recs[i].x = (float)offsetX;
            recs[i].y = (float)offsetY;
            recs[i].width = (float)glyphs[i].image.width;
            recs[i].height = (float)glyphs[i].image.height;

            // Move atlas position X for next character drawing
            offsetX += (glyphs[i].image.width + 2*padding);
        }
    }
    else if (packMethod == 1) // Use Skyline rect packing algorithm (stb_pack_rect)
    {
        stbrp_context *context = (stbrp_context *)RL_CALLOC(1, sizeof(stbrp_context));
        stbrp_node *nodes = (stbrp_node *)RL_CALLOC(glyphCount, sizeof(stbrp_node));

        stbrp_init_target(context, imAtlas.width, imAtlas.height, nodes, glyphCount);
        stbrp_rect *rects = (stbrp_rect *)RL_CALLOC(glyphCount, sizeof(stbrp_rect));

        // Fill rectangles for packaging
        for (int i = 0; i < glyphCount; i++)
        {
            rects[i].id = i;
            rects[i].w = glyphs[i].image.width + 2*padding;
            rects[i].h = glyphs[i].image.height + 2*padding;
        }

        // Package rectangles into atlas
        stbrp_pack_rects(context, rects, glyphCount);

        for (int i = 0; i < glyphCount; i++)
        {
            // It returns char rectangles in atlas
            recs[i].x = rects[i].x + (float)padding;
            recs[i].y = rects[i].y + (float)padding;
            recs[i].width = (float)glyphs[i].image.width;
            recs[i].height = (float)glyphs[i].image.height;

            if (rects[i].was_packed)
            {
                // Copy pixel data from fc.data to atlas
                for (int y = 0; y < glyphs[i].image.height; y++)
                {
                    for (int x = 0; x < glyphs[i].image.width; x++)
                    {
                        int destX = rects[i].x + padding + x;
                        int destY = rects[i].y + padding + y;

                        // Security fix: check both lower and upper bounds
                        if (destX >= 0 && destX < imAtlas.width && destY >= 0 && destY < imAtlas.height)
                        {
                            ((unsigned char *)imAtlas.data)[destY*imAtlas.width + destX] =
                                ((unsigned char *)glyphs[i].image.data)[y*glyphs[i].image.width + x];
                        }
                    }
                }
            }
            else TRACELOG(LOG_WARNING, "FONT: Failed to package glyph (0x%02x)", glyphs[i].value);
        }

        RL_FREE(rects);
        RL_FREE(nodes);
        RL_FREE(context);
    }

    // Add a 3x3 white rectangle at the bottom-right corner of the generated atlas,
    // useful to use as the white texture to draw shapes with raylib
    // Security: ensure the atlas is large enough to hold a 3x3 rectangle
    if ((FONT_ATLAS_CORNER_REC_SIZE > 0) && (imAtlas.width >= 3) && (imAtlas.height >= 3))
    {
        for (int i = 0, k = imAtlas.width*imAtlas.height - 1; i < FONT_ATLAS_CORNER_REC_SIZE; i++)
        {
            ((unsigned char *)imAtlas.data)[k - 0] = 255;
            ((unsigned char *)imAtlas.data)[k - 1] = 255;
            ((unsigned char *)imAtlas.data)[k - 2] = 255;
            k -= imAtlas.width;
        }
    }

    // Convert image data from GRAYSCALE to GRAY_ALPHA (two pixels per 32-bit store)
    int atlasPixels = imAtlas.width*imAtlas.height;
    unsigned char *atlasGray = (unsigned char *)imAtlas.data;
    unsigned char *dataGrayAlpha = (unsigned char *)RL_MALLOC((size_t)atlasPixels*2);
    if (dataGrayAlpha != NULL)
    {
        unsigned int *dst32 = (unsigned int *)dataGrayAlpha;
        int i = 0;
        for (; i + 1 < atlasPixels; i += 2)
            *dst32++ = 0x00FF00FFu | ((unsigned int)atlasGray[i] << 8) |
                       ((unsigned int)atlasGray[i + 1] << 24);
        if (i < atlasPixels)
        {
            dataGrayAlpha[i*2] = 255;
            dataGrayAlpha[i*2 + 1] = atlasGray[i];
        }
    }

    RL_FREE(imAtlas.data);
    imAtlas.data = dataGrayAlpha;
    imAtlas.format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA;

    *glyphRecs = recs;

    return imAtlas;
}
#endif

// Unload font glyphs info data (RAM)
void UnloadFontData(GlyphInfo *glyphs, int glyphCount)
{
    if (glyphs != NULL)
    {
        for (int i = 0; i < glyphCount; i++) UnloadImage(glyphs[i].image);

        RL_FREE(glyphs);
    }
}

// Unload Font from GPU memory (VRAM)
void UnloadFont(Font font)
{
    // NOTE: Make sure font is not default font (fallback)
#if defined(PLATFORM_PSP)
    if (font.texture.id != defaultFont.texture.id)
#else
    if (font.texture.id != GetFontDefault().texture.id)
#endif
    {
#if defined(PLATFORM_PSP)
        PSP_TextCacheInvalidate();
#endif
        UnloadFontData(font.glyphs, font.glyphCount);
        UnloadTexture(font.texture);
        RL_FREE(font.recs);

        TRACELOG(LOG_DEBUG, "FONT: Unloaded font data from RAM and VRAM");
    }
}

// Export font as code file, returns true on success
// NOTE: Dependant on [rcore]: SaveFileText(), GetFileNameWithoutExt()
bool ExportFontAsCode(Font font, const char *fileName)
{
    bool result = false;

#ifndef TEXT_BYTES_PER_LINE
    #define TEXT_BYTES_PER_LINE     20
#endif

    // Get file name from path
    char fileNamePascal[256] = { 0 };
    snprintf(fileNamePascal, 256, "%s", TextToPascal(GetFileNameWithoutExt(fileName)));

    // Get font atlas image and size, required to estimate code file size
    // NOTE: This mechanism is highly coupled to raylib
    Image image = LoadImageFromTexture(font.texture);
    if (image.format != PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA) TRACELOG(LOG_WARNING, "Font export as code: Font image format is not GRAY+ALPHA!");
    int imageDataSize = GetPixelDataSize(image.width, image.height, image.format);

    // Image data is usually GRAYSCALE + ALPHA and can be reduced to GRAYSCALE
    //ImageFormat(&image, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);

    // Estimate text code size
    //  - Image data is stored as "0x%02x", so it requires at least 4 char per byte, let's use 6
    //  - font.recs[] data is stored as "{ %1.0f, %1.0f, %1.0f , %1.0f }", let's reserve 64 per rec
    //  - font.glyphs[] data is stored as "{ %i, %i, %i, %i, { 0 }},\n", let's reserve 64 per glyph
    //  - Comments and additional code, let's reserve 32KB
    int txtDataSize = imageDataSize*6 + font.glyphCount*64 + font.glyphCount*64 + 32768;
    char *txtData = (char *)RL_CALLOC(txtDataSize, sizeof(char));

    int byteCount = 0;
    byteCount += sprintf(txtData + byteCount, "////////////////////////////////////////////////////////////////////////////////////////\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// FontAsCode exporter v1.0 - Font data exported as an array of bytes                 //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// more info and bugs-report:  github.com/raysan5/raylib                              //\n");
    byteCount += sprintf(txtData + byteCount, "// feedback and support:       ray[at]raylib.com                                      //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// Copyright (c) 2018-2026 Ramon Santamaria (@raysan5)                                //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// ---------------------------------------------------------------------------------- //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// TODO: Fill the information and license of the exported font here:                  //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "// Font name:    ....                                                                 //\n");
    byteCount += sprintf(txtData + byteCount, "// Font creator: ....                                                                 //\n");
    byteCount += sprintf(txtData + byteCount, "// Font LICENSE: ....                                                                 //\n");
    byteCount += sprintf(txtData + byteCount, "//                                                                                    //\n");
    byteCount += sprintf(txtData + byteCount, "////////////////////////////////////////////////////////////////////////////////////////\n\n");

#define SUPPORT_COMPRESSED_FONT_ATLAS
#if defined(SUPPORT_COMPRESSED_FONT_ATLAS)
    // WARNING: Data is compressed using raylib CompressData() DEFLATE,
    // it requires to be decompressed with raylib DecompressData(), that requires
    // compiling raylib with SUPPORT_COMPRESSION_API config flag enabled

    // Compress font image data
    int compDataSize = 0;
    unsigned char *compData = CompressData((const unsigned char *)image.data, imageDataSize, &compDataSize);

    // Save font image data (compressed)
    byteCount += sprintf(txtData + byteCount, "#define COMPRESSED_DATA_SIZE_FONT_%s %i\n\n", TextToUpper(fileNamePascal), compDataSize);
    byteCount += sprintf(txtData + byteCount, "// Font image pixels data compressed (DEFLATE)\n");
    byteCount += sprintf(txtData + byteCount, "// NOTE: Original pixel data simplified to GRAYSCALE\n");
    byteCount += sprintf(txtData + byteCount, "static unsigned char fontData_%s[COMPRESSED_DATA_SIZE_FONT_%s] = { ", fileNamePascal, TextToUpper(fileNamePascal));
    for (int i = 0; i < compDataSize - 1; i++) byteCount += sprintf(txtData + byteCount, ((i%TEXT_BYTES_PER_LINE == 0)? "0x%02x,\n    " : "0x%02x, "), compData[i]);
    byteCount += sprintf(txtData + byteCount, "0x%02x };\n\n", compData[compDataSize - 1]);
    RL_FREE(compData);
#else
    // Save font image data (uncompressed)
    byteCount += sprintf(txtData + byteCount, "// Font image pixels data\n");
    byteCount += sprintf(txtData + byteCount, "// NOTE: 2 bytes per pixel, GRAY + ALPHA channels\n");
    byteCount += sprintf(txtData + byteCount, "static unsigned char fontImageData_%s[%i] = { ", fileNamePascal, imageDataSize);
    for (int i = 0; i < imageDataSize - 1; i++) byteCount += sprintf(txtData + byteCount, ((i%TEXT_BYTES_PER_LINE == 0)? "0x%02x,\n    " : "0x%02x, "), ((unsigned char *)imFont.data)[i]);
    byteCount += sprintf(txtData + byteCount, "0x%02x };\n\n", ((unsigned char *)imFont.data)[imageDataSize - 1]);
#endif

    // Save font recs data
    byteCount += sprintf(txtData + byteCount, "// Font characters rectangles data\n");
    byteCount += sprintf(txtData + byteCount, "static Rectangle fontRecs_%s[%i] = {\n", fileNamePascal, font.glyphCount);
    for (int i = 0; i < font.glyphCount; i++)
    {
        byteCount += sprintf(txtData + byteCount, "    { %1.0f, %1.0f, %1.0f , %1.0f },\n", font.recs[i].x, font.recs[i].y, font.recs[i].width, font.recs[i].height);
    }
    byteCount += sprintf(txtData + byteCount, "};\n\n");

    // Save font glyphs data
    // NOTE: Glyphs image data not saved (grayscale pixels), it could be generated from image and recs
    byteCount += sprintf(txtData + byteCount, "// Font glyphs info data\n");
    byteCount += sprintf(txtData + byteCount, "// NOTE: No glyphs.image data provided\n");
    byteCount += sprintf(txtData + byteCount, "static GlyphInfo fontGlyphs_%s[%i] = {\n", fileNamePascal, font.glyphCount);
    for (int i = 0; i < font.glyphCount; i++)
    {
        byteCount += sprintf(txtData + byteCount, "    { %i, %i, %i, %i, { 0 }},\n", font.glyphs[i].value, font.glyphs[i].offsetX, font.glyphs[i].offsetY, font.glyphs[i].advanceX);
    }
    byteCount += sprintf(txtData + byteCount, "};\n\n");

    // Custom font loading function
    byteCount += sprintf(txtData + byteCount, "// Font loading function: %s\n", fileNamePascal);
    byteCount += sprintf(txtData + byteCount, "static Font LoadFont_%s(void)\n{\n", fileNamePascal);
    byteCount += sprintf(txtData + byteCount, "    Font font = { 0 };\n\n");
    byteCount += sprintf(txtData + byteCount, "    font.baseSize = %i;\n", font.baseSize);
    byteCount += sprintf(txtData + byteCount, "    font.glyphCount = %i;\n", font.glyphCount);
    byteCount += sprintf(txtData + byteCount, "    font.glyphPadding = %i;\n\n", font.glyphPadding);
    byteCount += sprintf(txtData + byteCount, "    // Custom font loading\n");
#if defined(SUPPORT_COMPRESSED_FONT_ATLAS)
    byteCount += sprintf(txtData + byteCount, "    // NOTE: Compressed font image data (DEFLATE), it requires DecompressData() function\n");
    byteCount += sprintf(txtData + byteCount, "    int fontDataSize_%s = 0;\n", fileNamePascal);
    byteCount += sprintf(txtData + byteCount, "    unsigned char *data = DecompressData(fontData_%s, COMPRESSED_DATA_SIZE_FONT_%s, &fontDataSize_%s);\n", fileNamePascal, TextToUpper(fileNamePascal), fileNamePascal);
    byteCount += sprintf(txtData + byteCount, "    Image imFont = { data, %i, %i, 1, %i };\n\n", image.width, image.height, image.format);
#else
    byteCount += sprintf(txtData + byteCount, "    Image imFont = { fontImageData_%s, %i, %i, 1, %i };\n\n", styleName, image.width, image.height, image.format);
#endif
    byteCount += sprintf(txtData + byteCount, "    // Load texture from image\n");
    byteCount += sprintf(txtData + byteCount, "    font.texture = LoadTextureFromImage(imFont);\n");
#if defined(SUPPORT_COMPRESSED_FONT_ATLAS)
    byteCount += sprintf(txtData + byteCount, "    UnloadImage(imFont);  // Uncompressed data can be unloaded from memory\n\n");
#endif
    // There are two possible mechanisms to assign font.recs and font.glyphs data,
    // that data is already available as global arrays, two options to assign that data:
    //  - 1. Data copy. This option consumes more memory and Font MUST be unloaded by user, requiring additional code
    //  - 2. Data assignment. This option consumes less memory and Font MUST NOT be unloaded by user because data is on protected DATA segment
//#define SUPPORT_FONT_DATA_COPY
#if defined(SUPPORT_FONT_DATA_COPY)
    byteCount += sprintf(txtData + byteCount, "    // Copy glyph recs data from global fontRecs\n");
    byteCount += sprintf(txtData + byteCount, "    // NOTE: Required to avoid issues if trying to free font\n");
    byteCount += sprintf(txtData + byteCount, "    font.recs = (Rectangle *)malloc(font.glyphCount*sizeof(Rectangle));\n");
    byteCount += sprintf(txtData + byteCount, "    memcpy(font.recs, fontRecs_%s, font.glyphCount*sizeof(Rectangle));\n\n", fileNamePascal);

    byteCount += sprintf(txtData + byteCount, "    // Copy font glyph info data from global fontChars\n");
    byteCount += sprintf(txtData + byteCount, "    // NOTE: Required to avoid issues if trying to free font\n");
    byteCount += sprintf(txtData + byteCount, "    font.glyphs = (GlyphInfo *)malloc(font.glyphCount*sizeof(GlyphInfo));\n");
    byteCount += sprintf(txtData + byteCount, "    memcpy(font.glyphs, fontGlyphs_%s, font.glyphCount*sizeof(GlyphInfo));\n\n", fileNamePascal);
#else
    byteCount += sprintf(txtData + byteCount, "    // Assign glyph recs and info data directly\n");
    byteCount += sprintf(txtData + byteCount, "    // WARNING: This font data must not be unloaded\n");
    byteCount += sprintf(txtData + byteCount, "    font.recs = fontRecs_%s;\n", fileNamePascal);
    byteCount += sprintf(txtData + byteCount, "    font.glyphs = fontGlyphs_%s;\n\n", fileNamePascal);
#endif
    byteCount += sprintf(txtData + byteCount, "    return font;\n");
    byteCount += sprintf(txtData + byteCount, "}\n");

    UnloadImage(image);

    // NOTE: Text data size exported is determined by '\0' (NULL) character
    result = SaveFileText(fileName, txtData);

    RL_FREE(txtData);

    if (result != 0) TRACELOG(LOG_INFO, "FILEIO: [%s] Font as code exported successfully", fileName);
    else TRACELOG(LOG_WARNING, "FILEIO: [%s] Failed to export font as code", fileName);

    return result;
}

// P18-S2: bounded formatting helpers shared by DrawFPS and the TextFormat fast path.
typedef struct {
    char *buf;
    int cap;
    int len;
} PspTextOut;

static inline void pspTextOutChar(PspTextOut *o, char c)
{
    if (o->len < (o->cap - 1)) o->buf[o->len] = c;
    o->len++;
}

static inline void pspTextOutRepeat(PspTextOut *o, char c, int count)
{
    for (int i = 0; i < count; i++) pspTextOutChar(o, c);
}

static inline void pspTextOutWrite(PspTextOut *o, const char *s, int count)
{
    for (int i = 0; i < count; i++) pspTextOutChar(o, s[i]);
}

static int pspTextFmtUInt10(char *out, unsigned int value)
{
    char tmp[12];
    int n = 0;

    do { tmp[n++] = (char)('0' + value % 10u); value /= 10u; } while (value != 0);
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    return n;
}

static int pspTextFmtHex(char *out, unsigned int value, int upper)
{
    const char *digits = upper? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[10];
    int n = 0;

    do { tmp[n++] = digits[value & 0xFu]; value >>= 4; } while (value != 0);
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    return n;
}

// Small printf subset: literals, %%, d/i/u/x/X/c/s, flags -+ 0(space), width and
// %s precision. Anything else falls back to vsnprintf in TextFormat().
static int pspTextFormatSupported(const char *format)
{
    for (const char *p = format; *p != '\0'; p++)
    {
        if (*p != '%') continue;
        p++;
        if (*p == '%') continue;

        int flags = 0;
        while ((*p == '-') || (*p == '+') || (*p == ' ') || (*p == '0'))
        {
            if (*p == '-') flags |= 1;
            else if (*p == '0') flags |= 2;
            else if (*p == '+') flags |= 4;
            else flags |= 8;
            p++;
        }

        if (*p == '*') return 0;
        int width = 0;
        while ((*p >= '0') && (*p <= '9'))
        {
            width = width*10 + (*p - '0');
            if (width > 100000) return 0;
            p++;
        }

        int hasPrec = 0;
        int prec = 0;
        if (*p == '.')
        {
            p++;
            if ((*p < '0') || (*p > '9')) return 0;
            hasPrec = 1;
            while ((*p >= '0') && (*p <= '9'))
            {
                prec = prec*10 + (*p - '0');
                if (prec > 100000) return 0;
                p++;
            }
        }
        (void)width;
        (void)prec;

        switch (*p)
        {
            case 'd':
            case 'i':
                if (hasPrec) return 0;
                break;
            case 'u':
            case 'x':
            case 'X':
                if (hasPrec || (flags & (4 | 8))) return 0;
                break;
            case 's':
                if (flags & (2 | 4 | 8)) return 0;
                break;
            case 'c':
                if (hasPrec || (flags & (2 | 4 | 8))) return 0;
                break;
            default:
                return 0;
        }
        if (*p == '\0') return 0;
    }
    return 1;
}

static int pspTextFormatFast(char *buf, int cap, const char *format, va_list args, int *outLen)
{
    PspTextOut o = { buf, cap, 0 };
    const char *p = format;

    while (*p != '\0')
    {
        if (*p != '%')
        {
            pspTextOutChar(&o, *p++);
            continue;
        }

        p++;
        if (*p == '%')
        {
            pspTextOutChar(&o, '%');
            p++;
            continue;
        }

        int left = 0, zero = 0, plus = 0, space = 0;
        for (;;)
        {
            if (*p == '-') left = 1;
            else if (*p == '0') zero = 1;
            else if (*p == '+') plus = 1;
            else if (*p == ' ') space = 1;
            else break;
            p++;
        }

        int width = 0;
        while ((*p >= '0') && (*p <= '9')) { width = width*10 + (*p - '0'); p++; }

        int prec = -1;
        if (*p == '.')
        {
            p++;
            prec = 0;
            while ((*p >= '0') && (*p <= '9')) { prec = prec*10 + (*p - '0'); p++; }
        }

        char spec = *p++;
        if (spec == 'd' || spec == 'i')
        {
            int v = va_arg(args, int);
            unsigned int mag;
            char sign = 0;
            char digits[12];

            if (v < 0) { sign = '-'; mag = (unsigned int)(-(v + 1)) + 1u; }
            else
            {
                if (plus) sign = '+';
                else if (space) sign = ' ';
                mag = (unsigned int)v;
            }

            int dn = pspTextFmtUInt10(digits, mag);
            int fieldLen = dn + (sign? 1 : 0);
            int pad = (width > fieldLen)? (width - fieldLen) : 0;

            if (left)
            {
                if (sign) pspTextOutChar(&o, sign);
                pspTextOutWrite(&o, digits, dn);
                pspTextOutRepeat(&o, ' ', pad);
            }
            else if (zero)
            {
                if (sign) pspTextOutChar(&o, sign);
                pspTextOutRepeat(&o, '0', pad);
                pspTextOutWrite(&o, digits, dn);
            }
            else
            {
                pspTextOutRepeat(&o, ' ', pad);
                if (sign) pspTextOutChar(&o, sign);
                pspTextOutWrite(&o, digits, dn);
            }
        }
        else if (spec == 'u' || spec == 'x' || spec == 'X')
        {
            unsigned int v = va_arg(args, unsigned int);
            char digits[12];
            int dn = (spec == 'u')? pspTextFmtUInt10(digits, v)
                                  : pspTextFmtHex(digits, v, spec == 'X');
            int pad = (width > dn)? (width - dn) : 0;

            if (left)
            {
                pspTextOutWrite(&o, digits, dn);
                pspTextOutRepeat(&o, ' ', pad);
            }
            else
            {
                pspTextOutRepeat(&o, zero? '0' : ' ', pad);
                pspTextOutWrite(&o, digits, dn);
            }
        }
        else if (spec == 'c')
        {
            int v = va_arg(args, int);
            int pad = (width > 1)? (width - 1) : 0;

            if (left)
            {
                pspTextOutChar(&o, (char)(unsigned char)v);
                pspTextOutRepeat(&o, ' ', pad);
            }
            else
            {
                pspTextOutRepeat(&o, ' ', pad);
                pspTextOutChar(&o, (char)(unsigned char)v);
            }
        }
        else if (spec == 's')
        {
            const char *s = va_arg(args, const char*);
            if (s == NULL) return 0;    // Let vsnprintf decide the null-string spelling
            int n = 0;
            while ((s[n] != '\0') && ((prec < 0) || (n < prec))) n++;
            int pad = (width > n)? (width - n) : 0;

            if (left)
            {
                pspTextOutWrite(&o, s, n);
                pspTextOutRepeat(&o, ' ', pad);
            }
            else
            {
                pspTextOutRepeat(&o, ' ', pad);
                pspTextOutWrite(&o, s, n);
            }
        }
        else return 0;
    }

    if (o.len < cap) buf[o.len] = '\0';
    else buf[cap - 1] = '\0';
    *outLen = o.len;
    return 1;
}

// Draw current FPS
// NOTE: Uses default font
void DrawFPS(int posX, int posY)
{
    Color color = LIME;                         // Good FPS
    int fps = GetFPS();

    if ((fps < 30) && (fps >= 15)) color = ORANGE;  // Warning FPS
    else if (fps < 15) color = RED;             // Low FPS

    char text[24];
    char digits[12];
    unsigned int mag = (fps < 0)? ((unsigned int)(-(fps + 1)) + 1u) : (unsigned int)fps;
    int dn = pspTextFmtUInt10(digits, mag);
    int fieldLen = dn + ((fps < 0)? 1 : 0);
    int n = 0;

    if (fieldLen < 2) text[n++] = ' ';
    if (fps < 0) text[n++] = '-';
    for (int i = 0; i < dn; i++) text[n++] = digits[i];
    text[n++] = ' '; text[n++] = 'F'; text[n++] = 'P'; text[n++] = 'S';
    text[n] = '\0';

    DrawText(text, posX, posY, 20, color);
}

// Draw text (using default font)
// NOTE: fontSize work like in any drawing program but if fontSize is lower than font-base-size, then font-base-size is used
// NOTE: chars spacing is proportional to fontSize
void DrawText(const char *text, int posX, int posY, int fontSize, Color color)
{
    // Check if default font has been loaded
    if (GetFontDefault().texture.id != 0)
    {
        Vector2 position = { (float)posX, (float)posY };

        int defaultFontSize = 10;   // Default Font chars height in pixel
        if (fontSize < defaultFontSize) fontSize = defaultFontSize;
        int spacing = fontSize/defaultFontSize;

        DrawTextEx(GetFontDefault(), text, position, (float)fontSize, (float)spacing, color);
    }
}

// Sprint 019 T3/T4: one run per DrawTextEx/DrawTextCodepoints call, with the per-glyph
// source UVs and base-size metrics cached. The cache is invalidated by every field that
// changes the mapping, including a font reload.
typedef struct {
    float u0, v0, u1, v1;       // Normalized source rectangle
    float offX, offY;           // Glyph offset at font.baseSize
    float recW, recH;           // Source width/height without padding
    float recWPad, recHPad;     // recW/recH plus 2*glyphPadding (precomputed at base size)
    float advance;              // advanceX, or rec.width when advanceX == 0
    unsigned char uvValid;      // u0 <= u1 && v0 <= v1
} RlTextGlyph;

// Several fonts are normally live at once (a loaded UI font plus the default HUD font),
// so keep a small keyed set rather than one global slot. A slot is reused only when its
// full font identity changes; the common alternating-font frame keeps both entries hot.
#define RL_TEXT_GLYPH_CACHE_SLOTS 4

typedef struct {
    RlTextGlyph *glyphs;
    int count;
    const GlyphInfo *fontGlyphs;
    const Rectangle *fontRecs;
    int glyphCount;
    int baseSize;
    int padding;
    unsigned int texture;
    int texW;
    int texH;
    unsigned int lastUse;
    int used;
} RlTextGlyphCache;

static RlTextGlyphCache textGlyphCaches[RL_TEXT_GLYPH_CACHE_SLOTS];
static RlTextGlyphCache *textGlyphCacheLast = NULL;
static unsigned int textGlyphCacheClock = 0;

#define RL_GLYPH_INDEX_CACHE_SLOTS 4
typedef struct {
    const GlyphInfo *glyphs;
    const Rectangle *recs;
    int glyphCount;
    int baseSize;
    unsigned int textureId;
    int sequential;
    int firstValue;
    int fallbackIndex;
    int directIndex[256];       // codepoint 0..255 -> glyph index (P7-S12 T2 flat table)
    int mapCodepoint[256];
    int mapIndex[256];
    unsigned int lastUse;
    int used;
} RlGlyphIndexCache;

static RlGlyphIndexCache *glyphIndexCacheEnsure(Font font);
static int glyphIndexLookup(RlGlyphIndexCache *c, Font font, int codepoint);

static RlTextGlyphCache *textGlyphCacheEnsure(Font font)
{
    RlTextGlyphCache *entry = NULL;

    // P18-S2: the same font is used for most calls; check the last entry before the scan.
    if ((textGlyphCacheLast != NULL) && textGlyphCacheLast->used &&
        (textGlyphCacheLast->fontGlyphs == font.glyphs) && (textGlyphCacheLast->fontRecs == font.recs) &&
        (textGlyphCacheLast->glyphCount == font.glyphCount) && (textGlyphCacheLast->baseSize == font.baseSize) &&
        (textGlyphCacheLast->padding == font.glyphPadding) && (textGlyphCacheLast->texture == font.texture.id) &&
        (textGlyphCacheLast->texW == font.texture.width) && (textGlyphCacheLast->texH == font.texture.height))
    {
        textGlyphCacheLast->lastUse = ++textGlyphCacheClock;
        return textGlyphCacheLast;
    }

    for (int i = 0; i < RL_TEXT_GLYPH_CACHE_SLOTS; i++)
    {
        RlTextGlyphCache *c = &textGlyphCaches[i];
        if (!c->used) continue;
        if ((c->fontGlyphs == font.glyphs) && (c->fontRecs == font.recs) &&
            (c->glyphCount == font.glyphCount) && (c->baseSize == font.baseSize) &&
            (c->padding == font.glyphPadding) && (c->texture == font.texture.id) &&
            (c->texW == font.texture.width) && (c->texH == font.texture.height))
        {
            c->lastUse = ++textGlyphCacheClock;
            textGlyphCacheLast = c;
            return c;
        }
    }

    for (int i = 0; i < RL_TEXT_GLYPH_CACHE_SLOTS; i++)
    {
        if (!textGlyphCaches[i].used) { entry = &textGlyphCaches[i]; break; }
    }
    if (entry == NULL)
    {
        entry = &textGlyphCaches[0];
        for (int i = 1; i < RL_TEXT_GLYPH_CACHE_SLOTS; i++)
        {
            if (textGlyphCaches[i].lastUse < entry->lastUse) entry = &textGlyphCaches[i];
        }
    }

    if (entry->glyphs != NULL)
    {
        RL_FREE(entry->glyphs);
        entry->glyphs = NULL;
    }

    textGlyphCacheLast = entry;
    entry->used = 1;
    entry->lastUse = ++textGlyphCacheClock;
    entry->count = 0;
    entry->fontGlyphs = font.glyphs;
    entry->fontRecs = font.recs;
    entry->glyphCount = font.glyphCount;
    entry->baseSize = font.baseSize;
    entry->padding = font.glyphPadding;
    entry->texture = font.texture.id;
    entry->texW = font.texture.width;
    entry->texH = font.texture.height;

    if ((font.glyphCount <= 0) || (font.texture.width <= 0) || (font.texture.height <= 0))
    {
        return entry;
    }

    entry->glyphs = (RlTextGlyph *)RL_MALLOC((size_t)font.glyphCount*sizeof(RlTextGlyph));
    if (entry->glyphs == NULL)
    {
        entry->count = 0;
        return entry;
    }

    float pad = (float)font.glyphPadding;
    float texW = (float)font.texture.width;
    float texH = (float)font.texture.height;

    for (int i = 0; i < font.glyphCount; i++)
    {
        Rectangle rec = font.recs[i];

        entry->glyphs[i].u0 = (rec.x - pad)/texW;
        entry->glyphs[i].v0 = (rec.y - pad)/texH;
        entry->glyphs[i].u1 = (rec.x + rec.width + pad)/texW;
        entry->glyphs[i].v1 = (rec.y + rec.height + pad)/texH;
        entry->glyphs[i].offX = font.glyphs[i].offsetX;
        entry->glyphs[i].offY = font.glyphs[i].offsetY;
        entry->glyphs[i].recW = rec.width;
        entry->glyphs[i].recH = rec.height;
        entry->glyphs[i].recWPad = rec.width + 2.0f*pad;
        entry->glyphs[i].recHPad = rec.height + 2.0f*pad;
        entry->glyphs[i].advance = (font.glyphs[i].advanceX != 0)? (float)font.glyphs[i].advanceX : rec.width;
        entry->glyphs[i].uvValid = (entry->glyphs[i].u0 <= entry->glyphs[i].u1) &&
                                   (entry->glyphs[i].v0 <= entry->glyphs[i].v1);
    }
    entry->count = font.glyphCount;

    return entry;
}

// P7-S12 T2: per-(font,fontSize) scaled metrics. The glyph table stores base-size
// values; this small bounded LRU precomputes the exact products DrawTextEx uses so
// the hot loop does only adds and a spacing add. Arithmetic order is preserved:
// x = (px + offX*scale) - pad*scale, w = recWPad*scale, adv = advance*scale + spacing.
#define RL_TEXT_SCALED_CACHE_SLOTS 8
typedef struct {
    float offX, offY;          // offX*scale, offY*scale
    float w, h;                // recWPad*scale, recHPad*scale
    float advance;             // advance*scale
    unsigned char valid;       // uvValid and non-degenerate scaled size
} RlTextGlyphScaled;

typedef struct {
    RlTextGlyphScaled *glyphs;
    int count;
    const GlyphInfo *fontGlyphs;
    const Rectangle *fontRecs;
    int glyphCount;
    int baseSize;
    int padding;
    unsigned int texture;
    int texW;
    int texH;
    float fontSize;
    unsigned int lastUse;
    int used;
} RlTextScaledCache;

static RlTextScaledCache textScaledCaches[RL_TEXT_SCALED_CACHE_SLOTS];
static RlTextScaledCache *textScaledCacheLast = NULL;
static unsigned int textScaledCacheClock = 0;

static RlTextScaledCache *textScaledCacheEnsure(Font font, RlTextGlyphCache *glyphCache, float fontSize)
{
    if ((glyphCache == NULL) || (glyphCache->glyphs == NULL) || (glyphCache->count <= 0)) return NULL;

    RlTextScaledCache *entry = NULL;

    // P18-S2: last-used fast path; same key fields as the scan below.
    if ((textScaledCacheLast != NULL) && textScaledCacheLast->used &&
        (textScaledCacheLast->fontGlyphs == font.glyphs) && (textScaledCacheLast->fontRecs == font.recs) &&
        (textScaledCacheLast->glyphCount == font.glyphCount) && (textScaledCacheLast->baseSize == font.baseSize) &&
        (textScaledCacheLast->padding == font.glyphPadding) && (textScaledCacheLast->texture == font.texture.id) &&
        (textScaledCacheLast->texW == font.texture.width) && (textScaledCacheLast->texH == font.texture.height) &&
        (textScaledCacheLast->fontSize == fontSize))
    {
        textScaledCacheLast->lastUse = ++textScaledCacheClock;
        return textScaledCacheLast;
    }

    for (int i = 0; i < RL_TEXT_SCALED_CACHE_SLOTS; i++)
    {
        RlTextScaledCache *c = &textScaledCaches[i];
        if (!c->used) continue;
        if ((c->fontGlyphs == font.glyphs) && (c->fontRecs == font.recs) &&
            (c->glyphCount == font.glyphCount) && (c->baseSize == font.baseSize) &&
            (c->padding == font.glyphPadding) && (c->texture == font.texture.id) &&
            (c->texW == font.texture.width) && (c->texH == font.texture.height) &&
            (c->fontSize == fontSize))
        {
            c->lastUse = ++textScaledCacheClock;
            textScaledCacheLast = c;
            return c;
        }
    }

    for (int i = 0; i < RL_TEXT_SCALED_CACHE_SLOTS; i++)
    {
        if (!textScaledCaches[i].used) { entry = &textScaledCaches[i]; break; }
    }
    if (entry == NULL)
    {
        entry = &textScaledCaches[0];
        for (int i = 1; i < RL_TEXT_SCALED_CACHE_SLOTS; i++)
        {
            if (textScaledCaches[i].lastUse < entry->lastUse) entry = &textScaledCaches[i];
        }
    }

    if (entry->glyphs != NULL)
    {
        RL_FREE(entry->glyphs);
        entry->glyphs = NULL;
    }

    textScaledCacheLast = entry;
    entry->used = 1;
    entry->lastUse = ++textScaledCacheClock;
    entry->count = 0;
    entry->fontGlyphs = font.glyphs;
    entry->fontRecs = font.recs;
    entry->glyphCount = font.glyphCount;
    entry->baseSize = font.baseSize;
    entry->padding = font.glyphPadding;
    entry->texture = font.texture.id;
    entry->texW = font.texture.width;
    entry->texH = font.texture.height;
    entry->fontSize = fontSize;

    entry->glyphs = (RlTextGlyphScaled *)RL_MALLOC((size_t)glyphCache->count * sizeof(RlTextGlyphScaled));
    if (entry->glyphs == NULL) return NULL;

    float scale = fontSize/(float)font.baseSize;
    for (int i = 0; i < glyphCache->count; i++)
    {
        const RlTextGlyph *g = &glyphCache->glyphs[i];
        entry->glyphs[i].offX = g->offX*scale;
        entry->glyphs[i].offY = g->offY*scale;
        entry->glyphs[i].w = g->recWPad*scale;
        entry->glyphs[i].h = g->recHPad*scale;
        entry->glyphs[i].advance = g->advance*scale;
        entry->glyphs[i].valid = g->uvValid && (entry->glyphs[i].w != 0.0f) && (entry->glyphs[i].h != 0.0f);
    }
    entry->count = glyphCache->count;
    return entry;
}

// Emit one glyph quad in DrawTexturePro's corner order (TL, BL, BR, TR). The arithmetic
// order matches the old DrawTexturePro path so the pixels do not move.
static void drawGlyphQuad(Font font, int index, Vector2 position, float fontSize, Color tint,
                          RlTextGlyphCache *cache)
{
    float scale = fontSize/(float)font.baseSize;
    float pad = (float)font.glyphPadding;
    float x, y, w, h, u0, v0, u1, v1;

    if ((cache != NULL) && (cache->glyphs != NULL) && (index >= 0) && (index < cache->count))
    {
        RlTextGlyph *g = &cache->glyphs[index];

        x = position.x + g->offX*scale - pad*scale;
        y = position.y + g->offY*scale - pad*scale;
        w = (g->recW + 2.0f*pad)*scale;
        h = (g->recH + 2.0f*pad)*scale;
        u0 = g->u0;
        v0 = g->v0;
        u1 = g->u1;
        v1 = g->v1;
    }
    else
    {
        Rectangle rec = font.recs[index];
        float texW = (float)font.texture.width;
        float texH = (float)font.texture.height;

        x = position.x + font.glyphs[index].offsetX*scale - pad*scale;
        y = position.y + font.glyphs[index].offsetY*scale - pad*scale;
        w = (rec.width + 2.0f*pad)*scale;
        h = (rec.height + 2.0f*pad)*scale;
        u0 = (rec.x - pad)/texW;
        v0 = (rec.y - pad)/texH;
        u1 = (rec.x + rec.width + pad)/texW;
        v1 = (rec.y + rec.height + pad)/texH;
    }

#if defined(RLPSP_BATCH_ENABLED)
    rlpspPushGlyphQuad(x, y, x + w, y + h, u0, v0, u1, v1, tint.r, tint.g, tint.b, tint.a);
#else
    rlColor4ub(tint.r, tint.g, tint.b, tint.a);

    rlTexCoord2f(u0, v0); rlVertex2f(x, y);
    rlTexCoord2f(u0, v1); rlVertex2f(x, y + h);
    rlTexCoord2f(u1, v1); rlVertex2f(x + w, y + h);
    rlTexCoord2f(u1, v0); rlVertex2f(x + w, y);
#endif
}

#if defined(RLPSP_BATCH_ENABLED)
// P7-S12 T1: hoisted state test for a direct glyph run; per-glyph checks stay
// only for degenerate/fallback cases, so a whole string writes the same sprite
// vertices without re-testing the batch mode/tex/budget on every glyph.
static inline int pspTextBatchReady(void)
{
    return (rlpsp.quads == 1) && (rlpsp.tex == rlpsp.pendTex) &&
           (rlpsp.mode == RLPSP_GL_SPRITES) &&
           (rlpsp.alternations < RLPSP_ALTERNATION_BUDGET);
}

static inline RLPspVertex *pspTextWriteGlyph(RLPspVertex *v,
                                             float x0, float y0, float x1, float y1,
                                             float u0, float v0, float u1, float v1,
                                             Color tint)
{
    rlpsp.r = tint.r; rlpsp.g = tint.g; rlpsp.b = tint.b; rlpsp.a = tint.a;
    v[0].u = u0; v[0].v = v0;
    v[0].r = tint.r; v[0].g = tint.g; v[0].b = tint.b; v[0].a = tint.a;
    v[0].x = x0; v[0].y = y0; v[0].z = 0.0f;
    v[1].u = u1; v[1].v = v1;
    v[1].r = tint.r; v[1].g = tint.g; v[1].b = tint.b; v[1].a = tint.a;
    v[1].x = x1; v[1].y = y1; v[1].z = 0.0f;
    return v + 2;
}
#endif

// Draw text using Font
// NOTE: chars spacing is NOT proportional to fontSize
void DrawTextEx(Font font, const char *text, Vector2 position, float fontSize, float spacing, Color tint)
{
    if (font.texture.id == 0) font = GetFontDefault();  // Security check in case of not valid font

    float textOffsetY = 0;          // Offset between lines (on linebreak '\n')
    float textOffsetX = 0.0f;       // Offset X to next character to draw

    float scale = fontSize/(float)font.baseSize;
    float scaleFactor = scale;
    float pad = (float)font.glyphPadding;
    float padScaled = pad*scale;

    RlTextGlyphCache *cache = textGlyphCacheEnsure(font);
    RlGlyphIndexCache *indexCache = glyphIndexCacheEnsure(font);
    const int hasCache = (cache != NULL) && (cache->glyphs != NULL);
    const int cacheCount = hasCache? cache->count : 0;
    RlTextScaledCache *scaled = hasCache? textScaledCacheEnsure(font, cache, fontSize) : NULL;
    const int hasScaled = (scaled != NULL) && (scaled->glyphs != NULL);
    const int seqIndex = (indexCache != NULL) && indexCache->sequential;
    const int firstValue = seqIndex? indexCache->firstValue : 0;
    const int fallbackIndex = seqIndex? indexCache->fallbackIndex : 0;
    const int glyphCount = font.glyphCount;

    rlSetTexture(font.texture.id);
    rlBegin(RL_QUADS);

#if defined(RLPSP_BATCH_ENABLED)
    int fastRun = pspTextBatchReady();
    RLPspVertex *fastV = NULL;
#endif

    const char *cursor = (text != NULL)? text : "";
    while (*cursor != '\0')
    {
#if defined(RLPSP_BATCH_ENABLED)
        // P7-S12 T1: tight printable-ASCII run. The batch/tex/mode/budget tests
        // are hoisted into fastRun; the scaled table has already applied scale.
        if (fastRun && hasCache && hasScaled && (indexCache != NULL))
        {
            const int *direct = indexCache->directIndex;
            const RlTextGlyph *gbase = cache->glyphs;
            const RlTextGlyphScaled *sbase = scaled->glyphs;
            int count = rlpsp.count;
            RLPspVertex *v = fastV;
            float py = position.y + textOffsetY;
            while (*cursor != '\0')
            {
                unsigned char c = (unsigned char)*cursor;
                if ((c < 32) || (c >= 127)) break;

                int gi = direct[c];
                const RlTextGlyph *g = &gbase[gi];
                const RlTextGlyphScaled *sg = &sbase[gi];
                int draws = (c != ' ');
                if (draws && (!sg->valid || (count + 2 > RLPSP_BATCH_CAP))) break;

                if (draws)
                {
                    float px = position.x + textOffsetX;
                    float x = (px + sg->offX) - padScaled;
                    float y = (py + sg->offY) - padScaled;
                    float x1 = x + sg->w;
                    float y1 = y + sg->h;
                    if (v == NULL) v = &rlPspActiveBuf()[count];
                    v = pspTextWriteGlyph(v, x, y, x1, y1,
                                          g->u0, g->v0, g->u1, g->v1, tint);
                    count += 2;
                }

                textOffsetX += (sg->advance + spacing);
                cursor++;
            }
            rlpsp.count = count;
            fastV = v;
            if (*cursor == '\0') break;
        }
#endif
        // P10-S61: ASCII fast path (1 byte, codepoint == byte); non-ASCII uses the exact
        // UTF-8 decoder. P7-S12 T2: direct ASCII/Latin-1 glyph table for cp < 256.
        unsigned char ch = (unsigned char)*cursor;
        int codepoint;
        int codepointByteCount;
        if (ch < 0x80) { codepoint = (int)ch; codepointByteCount = 1; }
        else codepoint = GetCodepointNext(cursor, &codepointByteCount);

        int index;
        if (indexCache == NULL) index = 0;
        else if ((unsigned int)codepoint < 256u) index = indexCache->directIndex[codepoint];
        else if (seqIndex)
        {
            index = codepoint - firstValue;
            if ((index < 0) || (index >= glyphCount)) index = fallbackIndex;
        }
        else index = glyphIndexLookup(indexCache, font, codepoint);

        if (codepoint == '\n')
        {
            // NOTE: Line spacing is a global variable, use SetTextLineSpacing() to setup
            textOffsetY += (fontSize + textLineSpacing);
            textOffsetX = 0.0f;
        }
        else
        {
            float px = position.x + textOffsetX;
            float py = position.y + textOffsetY;

            if ((codepoint != ' ') && (codepoint != '\t'))
            {
                if (hasCache && (index >= 0) && (index < cacheCount))
                {
                    const RlTextGlyph *g = &cache->glyphs[index];
                    float x, y, w, h;
                    if (hasScaled)
                    {
                        const RlTextGlyphScaled *sg = &scaled->glyphs[index];
                        x = (px + sg->offX) - padScaled;
                        y = (py + sg->offY) - padScaled;
                        w = sg->w;
                        h = sg->h;
                    }
                    else
                    {
                        x = px + g->offX*scale - padScaled;
                        y = py + g->offY*scale - padScaled;
                        w = g->recWPad*scale;
                        h = g->recHPad*scale;
                    }
#if defined(RLPSP_BATCH_ENABLED)
                    float x1 = x + w;
                    float y1 = y + h;
                    if (fastRun && (x != x1) && (y != y1) && g->uvValid &&
                        (rlpsp.count + 2 <= RLPSP_BATCH_CAP))
                    {
                        if (fastV == NULL) fastV = &rlPspActiveBuf()[rlpsp.count];
                        fastV = pspTextWriteGlyph(fastV, x, y, x1, y1,
                                                  g->u0, g->v0, g->u1, g->v1, tint);
                        rlpsp.count += 2;
                    }
                    else
                    {
                        rlpspPushGlyphQuad(x, y, x1, y1, g->u0, g->v0, g->u1, g->v1,
                                           tint.r, tint.g, tint.b, tint.a);
                        fastRun = pspTextBatchReady();
                        fastV = fastRun? &rlPspActiveBuf()[rlpsp.count] : NULL;
                    }
#else
                    (void)pad; (void)padScaled; (void)scale;
                    drawGlyphQuad(font, index, (Vector2){ px, py }, fontSize, tint, cache);
#endif
                }
                else drawGlyphQuad(font, index, (Vector2){ px, py }, fontSize, tint, cache);
            }

            if (hasCache && (index >= 0) && (index < cacheCount))
            {
                if (hasScaled) textOffsetX += (scaled->glyphs[index].advance + spacing);
                else textOffsetX += (cache->glyphs[index].advance*scaleFactor + spacing);
            }
            else if (font.glyphs[index].advanceX == 0) textOffsetX += (font.recs[index].width*scaleFactor + spacing);
            else textOffsetX += ((float)font.glyphs[index].advanceX*scaleFactor + spacing);
        }

        cursor += codepointByteCount;
    }

    rlEnd();
    rlSetTexture(0);
}

// Draw text using Font and pro parameters (rotation)
void DrawTextPro(Font font, const char *text, Vector2 position, Vector2 origin, float rotation, float fontSize, float spacing, Color tint)
{
    rlPushMatrix();

        rlTranslatef(position.x, position.y, 0.0f);
        rlRotatef(rotation, 0.0f, 0.0f, 1.0f);
        rlTranslatef(-origin.x, -origin.y, 0.0f);

        DrawTextEx(font, text, (Vector2){ 0.0f, 0.0f }, fontSize, spacing, tint);

    rlPopMatrix();
}

// Draw one character (codepoint)
void DrawTextCodepoint(Font font, int codepoint, Vector2 position, float fontSize, Color tint)
{
    if (font.texture.id == 0) font = GetFontDefault();  // Security check in case of not valid font
    if ((font.texture.id == 0) || (font.texture.width <= 0) || (font.texture.height <= 0)) return;

    // Character index position in sprite font
    // NOTE: In case a codepoint is not available in the font, index returned points to '?'
    int index = GetGlyphIndex(font, codepoint);

    RlTextGlyphCache *cache = textGlyphCacheEnsure(font);
    rlSetTexture(font.texture.id);
    rlBegin(RL_QUADS);
        drawGlyphQuad(font, index, position, fontSize, tint, cache);
    rlEnd();
    rlSetTexture(0);
}

// Draw multiple characters (codepoints)
void DrawTextCodepoints(Font font, const int *codepoints, int codepointCount, Vector2 position, float fontSize, float spacing, Color tint)
{
    if (font.texture.id == 0) font = GetFontDefault();  // Security check in case of not valid font
    if ((font.texture.id == 0) || (font.texture.width <= 0) || (font.texture.height <= 0)) return;

    float textOffsetY = 0;          // Offset between lines (on linebreak '\n')
    float textOffsetX = 0.0f;       // Offset X to next character to draw

    float scaleFactor = fontSize/font.baseSize;         // Character quad scaling factor

    RlTextGlyphCache *cache = textGlyphCacheEnsure(font);
    RlGlyphIndexCache *indexCache = glyphIndexCacheEnsure(font);
    rlSetTexture(font.texture.id);
    rlBegin(RL_QUADS);

    for (int i = 0; i < codepointCount; i++)
    {
        int index = glyphIndexLookup(indexCache, font, codepoints[i]);

        if (codepoints[i] == '\n')
        {
            // NOTE: Line spacing is a global variable, use SetTextLineSpacing() to setup
            textOffsetY += (fontSize + textLineSpacing);
            textOffsetX = 0.0f;
        }
        else
        {
            if ((codepoints[i] != ' ') && (codepoints[i] != '\t'))
            {
                drawGlyphQuad(font, index,
                              (Vector2){ position.x + textOffsetX, position.y + textOffsetY },
                              fontSize, tint, cache);
            }

            if ((cache != NULL) && (cache->glyphs != NULL) && (index >= 0) && (index < cache->count))
                textOffsetX += (cache->glyphs[index].advance*scaleFactor + spacing);
            else if (font.glyphs[index].advanceX == 0) textOffsetX += (font.recs[index].width*scaleFactor + spacing);
            else textOffsetX += ((float)font.glyphs[index].advanceX*scaleFactor + spacing);
        }
    }

    rlEnd();
    rlSetTexture(0);
}

#if defined(PLATFORM_PSP)
// P7-S12 T4: bounded retained UI text cache. Static strings/UI labels are
// prepared once into replayable vertices (or quads on a non-batch build) and
// replayed without parsing text again. The key covers font identity, text
// bytes, size, spacing, tint and position; Reset/Invalidate are explicit, and
// UnloadFont invalidates automatically. Static storage caps entries/quads/text.
#ifndef PSP_TEXT_CACHE_MAX_ENTRIES
    #define PSP_TEXT_CACHE_MAX_ENTRIES 12
#endif
#ifndef PSP_TEXT_CACHE_MAX_QUADS
    #define PSP_TEXT_CACHE_MAX_QUADS 48
#endif
#ifndef PSP_TEXT_CACHE_MAX_TEXT
    #define PSP_TEXT_CACHE_MAX_TEXT 96
#endif

typedef struct {
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
} PspTextCacheQuad;

typedef struct {
    int used;
    const GlyphInfo *fontGlyphs;
    const Rectangle *fontRecs;
    int glyphCount;
    int baseSize;
    int padding;
    unsigned int textureId;
    int texW, texH;
    float fontSize;
    float spacing;
    float posX, posY;
    Color tint;
    char text[PSP_TEXT_CACHE_MAX_TEXT];
    int quadCount;
    int fastValid;
    unsigned int lastUse;
#if !defined(RLPSP_BATCH_ENABLED)
    PspTextCacheQuad quads[PSP_TEXT_CACHE_MAX_QUADS];
#endif
} PspTextCacheEntry;

static PspTextCacheEntry pspTextCache[PSP_TEXT_CACHE_MAX_ENTRIES] __attribute__((aligned(16)));
#if defined(RLPSP_BATCH_ENABLED)
static RLPspVertex pspTextCacheVerts[PSP_TEXT_CACHE_MAX_ENTRIES][PSP_TEXT_CACHE_MAX_QUADS*2] __attribute__((aligned(16)));
#endif
static int pspTextCacheHits = 0;
static int pspTextCacheMisses = 0;
static unsigned int pspTextCacheClock = 0;

static int pspTextCacheTextEqual(const char *a, const char *b)
{
    for (;;)
    {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca != cb) return 0;
        if (ca == 0) return 1;
    }
}

static int pspTextCacheKeyMatches(const PspTextCacheEntry *e, Font font, const char *text,
                                  Vector2 position, float fontSize, float spacing, Color tint)
{
    if (!e->used) return 0;
    if ((e->fontGlyphs != font.glyphs) || (e->fontSize != fontSize) ||
        (e->spacing != spacing) || (e->posX != position.x) || (e->posY != position.y) ||
        (e->tint.r != tint.r) || (e->tint.g != tint.g) ||
        (e->tint.b != tint.b) || (e->tint.a != tint.a)) return 0;
    if ((e->fontRecs != font.recs) || (e->glyphCount != font.glyphCount) ||
        (e->baseSize != font.baseSize) || (e->padding != font.glyphPadding) ||
        (e->textureId != font.texture.id) || (e->texW != font.texture.width) ||
        (e->texH != font.texture.height)) return 0;
    return pspTextCacheTextEqual(e->text, text);
}

static int pspTextCachePrepare(Font font, const char *text, Vector2 position,
                               float fontSize, float spacing, Color tint, PspTextCacheEntry *entry)
{
    RlTextGlyphCache *cache = textGlyphCacheEnsure(font);
    if ((cache == NULL) || (cache->glyphs == NULL)) return 0;
    RlGlyphIndexCache *indexCache = glyphIndexCacheEnsure(font);
    RlTextScaledCache *scaled = textScaledCacheEnsure(font, cache, fontSize);
    const int hasScaled = (scaled != NULL) && (scaled->glyphs != NULL);
    const int cacheCount = cache->count;
    const int seqIndex = (indexCache != NULL) && indexCache->sequential;
    const int firstValue = seqIndex? indexCache->firstValue : 0;
    const int fallbackIndex = seqIndex? indexCache->fallbackIndex : 0;
    const int glyphCount = font.glyphCount;
#if defined(RLPSP_BATCH_ENABLED)
    RLPspVertex *verts = pspTextCacheVerts[entry - pspTextCache];
#endif

    float scale = fontSize/(float)font.baseSize;
    float scaleFactor = scale;
    float padScaled = (float)font.glyphPadding*scale;
    float textOffsetY = 0.0f;
    float textOffsetX = 0.0f;
    int qCount = 0;
    int fastValid = 1;
    const char *cursor = text;

    // Tight printable-ASCII run: same arithmetic order as DrawTextEx so the cached
    // vertices are bit-identical. Anything else falls through to the generic loop.
    if (hasScaled && (indexCache != NULL))
    {
        const int *direct = indexCache->directIndex;
        const RlTextGlyph *gbase = cache->glyphs;
        const RlTextGlyphScaled *sbase = scaled->glyphs;
        const float py = position.y + textOffsetY;
        const char *fcursor = text;
        float tx = 0.0f;
        int qn = 0;
        int len = 0;
        int ok = 1;
        while (*fcursor != '\0')
        {
            unsigned char c = (unsigned char)*fcursor;
            if ((c < 32) || (c >= 127) || (++len >= PSP_TEXT_CACHE_MAX_TEXT)) { ok = 0; break; }
            int gi = direct[c];
            if ((gi < 0) || (gi >= cacheCount)) { ok = 0; break; }
            const RlTextGlyph *g = &gbase[gi];
            const RlTextGlyphScaled *sg = &sbase[gi];
            if (c == ' ')
            {
                tx += (sg->advance + spacing);
                fcursor++;
                continue;
            }
            if (!sg->valid || (qn >= PSP_TEXT_CACHE_MAX_QUADS)) { ok = 0; break; }
            float px = position.x + tx;
            float x = (px + sg->offX) - padScaled;
            float y = (py + sg->offY) - padScaled;
            float x1 = x + sg->w;
            float y1 = y + sg->h;
#if defined(RLPSP_BATCH_ENABLED)
            RLPspVertex *a = &verts[qn*2];
            RLPspVertex *b = a + 1;
            a->u = g->u0; a->v = g->v0;
            a->r = tint.r; a->g = tint.g; a->b = tint.b; a->a = tint.a;
            a->x = x; a->y = y; a->z = 0.0f;
            b->u = g->u1; b->v = g->v1;
            b->r = tint.r; b->g = tint.g; b->b = tint.b; b->a = tint.a;
            b->x = x1; b->y = y1; b->z = 0.0f;
#else
            PspTextCacheQuad *q = &entry->quads[qn];
            q->x0 = x; q->y0 = y; q->x1 = x1; q->y1 = y1;
            q->u0 = g->u0; q->v0 = g->v0; q->u1 = g->u1; q->v1 = g->v1;
#endif
            qn++;
            tx += (sg->advance + spacing);
            fcursor++;
        }
        if (ok && (*fcursor == '\0'))
        {
            entry->quadCount = qn;
            entry->fastValid = 1;
            return 1;
        }
    }

    int glen = 0;
    while (*cursor != '\0')
    {
        if (++glen >= PSP_TEXT_CACHE_MAX_TEXT) return 0;
        unsigned char ch = (unsigned char)*cursor;
        int codepoint;
        int codepointByteCount;
        if (ch < 0x80) { codepoint = (int)ch; codepointByteCount = 1; }
        else codepoint = GetCodepointNext(cursor, &codepointByteCount);

        int index;
        if (indexCache == NULL) index = 0;
        else if ((unsigned int)codepoint < 256u) index = indexCache->directIndex[codepoint];
        else if (seqIndex)
        {
            index = codepoint - firstValue;
            if ((index < 0) || (index >= glyphCount)) index = fallbackIndex;
        }
        else index = glyphIndexLookup(indexCache, font, codepoint);

        if (codepoint == '\n')
        {
            textOffsetY += (fontSize + textLineSpacing);
            textOffsetX = 0.0f;
        }
        else
        {
            float px = position.x + textOffsetX;
            float py = position.y + textOffsetY;
            if ((codepoint != ' ') && (codepoint != '\t'))
            {
                if ((index < 0) || (index >= cacheCount)) return 0;
                const RlTextGlyph *g = &cache->glyphs[index];
                float x, y, w, h;
                if (hasScaled)
                {
                    const RlTextGlyphScaled *sg = &scaled->glyphs[index];
                    x = (px + sg->offX) - padScaled;
                    y = (py + sg->offY) - padScaled;
                    w = sg->w;
                    h = sg->h;
                }
                else
                {
                    x = px + g->offX*scale - padScaled;
                    y = py + g->offY*scale - padScaled;
                    w = g->recWPad*scale;
                    h = g->recHPad*scale;
                }
                if (qCount >= PSP_TEXT_CACHE_MAX_QUADS) return 0;
                float x1 = x + w;
                float y1 = y + h;
                if ((x == x1) || (y == y1) || (g->u0 > g->u1) || (g->v0 > g->v1)) fastValid = 0;
#if defined(RLPSP_BATCH_ENABLED)
                RLPspVertex *a = &verts[qCount*2];
                RLPspVertex *b = a + 1;
                a->u = g->u0; a->v = g->v0;
                a->r = tint.r; a->g = tint.g; a->b = tint.b; a->a = tint.a;
                a->x = x; a->y = y; a->z = 0.0f;
                b->u = g->u1; b->v = g->v1;
                b->r = tint.r; b->g = tint.g; b->b = tint.b; b->a = tint.a;
                b->x = x1; b->y = y1; b->z = 0.0f;
#else
                PspTextCacheQuad *q = &entry->quads[qCount];
                q->x0 = x; q->y0 = y; q->x1 = x1; q->y1 = y1;
                q->u0 = g->u0; q->v0 = g->v0; q->u1 = g->u1; q->v1 = g->v1;
#endif
                qCount++;
            }
            if ((index >= 0) && (index < cacheCount))
            {
                if (hasScaled) textOffsetX += (scaled->glyphs[index].advance + spacing);
                else textOffsetX += (cache->glyphs[index].advance*scaleFactor + spacing);
            }
            else return 0;
        }
        cursor += codepointByteCount;
    }

    entry->quadCount = qCount;
    entry->fastValid = fastValid;
    return 1;
}

#if defined(RLPSP_BATCH_ENABLED)
static void pspTextCacheCopyVerts(RLPspVertex *dst, const RLPspVertex *src, int qCount)
{
    const unsigned int *s = (const unsigned int *)src;
    unsigned int *d = (unsigned int *)dst;
    for (int i = 0; i < qCount; i++)
    {
        unsigned int w0 = s[0], w1 = s[1], w2 = s[2], w3 = s[3];
        unsigned int w4 = s[4], w5 = s[5], w6 = s[6], w7 = s[7];
        unsigned int w8 = s[8], w9 = s[9], w10 = s[10], w11 = s[11];
        d[0] = w0; d[1] = w1; d[2] = w2; d[3] = w3;
        d[4] = w4; d[5] = w5; d[6] = w6; d[7] = w7;
        d[8] = w8; d[9] = w9; d[10] = w10; d[11] = w11;
        s += 12; d += 12;
    }
}
#endif

static void pspTextCacheEmit(const PspTextCacheEntry *entry)
{
    int qCount = entry->quadCount;
#if defined(RLPSP_BATCH_ENABLED)
    const RLPspVertex *cached = pspTextCacheVerts[entry - pspTextCache];
#endif
    rlSetTexture(entry->textureId);
    rlBegin(RL_QUADS);
#if defined(RLPSP_BATCH_ENABLED)
    if ((qCount > 0) && entry->fastValid && pspTextBatchReady() &&
        (rlpsp.count + 2*qCount <= RLPSP_BATCH_CAP))
    {
        RLPspVertex *dst = &rlPspActiveBuf()[rlpsp.count];
        pspTextCacheCopyVerts(dst, cached, qCount);
        rlpsp.count += 2*qCount;
        rlpsp.r = entry->tint.r; rlpsp.g = entry->tint.g;
        rlpsp.b = entry->tint.b; rlpsp.a = entry->tint.a;
    }
    else
    {
        for (int i = 0; i < qCount; i++)
        {
            const RLPspVertex *a = &cached[i*2];
            const RLPspVertex *b = a + 1;
            rlpspPushGlyphQuad(a->x, a->y, b->x, b->y, a->u, a->v, b->u, b->v,
                               a->r, a->g, a->b, a->a);
        }
    }
#else
    for (int i = 0; i < qCount; i++)
    {
        const PspTextCacheQuad *q = &entry->quads[i];
        rlColor4ub(entry->tint.r, entry->tint.g, entry->tint.b, entry->tint.a);
        rlTexCoord2f(q->u0, q->v0); rlVertex2f(q->x0, q->y0);
        rlTexCoord2f(q->u0, q->v1); rlVertex2f(q->x0, q->y1);
        rlTexCoord2f(q->u1, q->v1); rlVertex2f(q->x1, q->y1);
        rlTexCoord2f(q->u1, q->v0); rlVertex2f(q->x1, q->y0);
    }
#endif
    rlEnd();
    rlSetTexture(0);
}

void PSP_TextCacheInvalidate(void)
{
    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++) pspTextCache[i].used = 0;
    pspTextCacheClock = 0;
}

void PSP_TextCacheReset(void)
{
    PSP_TextCacheInvalidate();
    pspTextCacheHits = 0;
    pspTextCacheMisses = 0;
}

void PSP_TextCacheStats(int *entries, int *hits, int *misses, int *bytes)
{
    int used = 0;
    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++) if (pspTextCache[i].used) used++;
    if (entries != NULL) *entries = used;
    if (hits != NULL) *hits = pspTextCacheHits;
    if (misses != NULL) *misses = pspTextCacheMisses;
    if (bytes != NULL)
    {
#if defined(RLPSP_BATCH_ENABLED)
        *bytes = used * (int)(sizeof(PspTextCacheEntry) + sizeof(pspTextCacheVerts[0]));
#else
        *bytes = used * (int)sizeof(PspTextCacheEntry);
#endif
    }
}

static int pspTextCacheStoreKey(PspTextCacheEntry *entry, Font font, const char *text,
                                Vector2 position, float fontSize, float spacing, Color tint)
{
    int i = 0;
    while (text[i] != '\0')
    {
        if (i >= PSP_TEXT_CACHE_MAX_TEXT - 1) return 0;
        entry->text[i] = text[i];
        i++;
    }
    entry->text[i] = '\0';
    entry->fontGlyphs = font.glyphs;
    entry->fontRecs = font.recs;
    entry->glyphCount = font.glyphCount;
    entry->baseSize = font.baseSize;
    entry->padding = font.glyphPadding;
    entry->textureId = font.texture.id;
    entry->texW = font.texture.width;
    entry->texH = font.texture.height;
    entry->fontSize = fontSize;
    entry->spacing = spacing;
    entry->posX = position.x;
    entry->posY = position.y;
    entry->tint = tint;
    return 1;
}

// used: 0 = empty, 1 = prepared (vertices ready), 2 = seen once (key only, no vertices).
// A key seen once is drawn through DrawTextEx and only prepared when it repeats, so
// text that changes every frame (a timer, score, FPS) never pays the vertex build or
// the replay copy just to be evicted on the next frame.
int PSP_TextCacheDraw(Font font, const char *text, Vector2 position, float fontSize, float spacing, Color tint)
{
    if (font.texture.id == 0) font = GetFontDefault();
    if ((text == NULL) || (text[0] == '\0'))
    {
        DrawTextEx(font, text, position, fontSize, spacing, tint);
        pspTextCacheMisses++;
        return 0;
    }

    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++)
    {
        PspTextCacheEntry *e = &pspTextCache[i];
        if (!pspTextCacheKeyMatches(e, font, text, position, fontSize, spacing, tint)) continue;
        e->lastUse = ++pspTextCacheClock;
        if (e->used == 2)
        {
            if (!pspTextCachePrepare(font, text, position, fontSize, spacing, tint, e))
            {
                e->used = 0;
                DrawTextEx(font, text, position, fontSize, spacing, tint);
                pspTextCacheMisses++;
                return 0;
            }
            e->used = 1;
            pspTextCacheEmit(e);
            pspTextCacheMisses++;
            return 0;
        }
        pspTextCacheEmit(e);
        pspTextCacheHits++;
        return 1;
    }

    PspTextCacheEntry *entry = NULL;
    PspTextCacheEntry *seen = NULL;
    PspTextCacheEntry *lru = NULL;
    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++)
    {
        PspTextCacheEntry *e = &pspTextCache[i];
        if (!e->used) { entry = e; break; }
        if ((e->used == 2) && (seen == NULL)) seen = e;
        if ((lru == NULL) || (e->lastUse < lru->lastUse)) lru = e;
    }
    if (entry == NULL) entry = (seen != NULL)? seen : lru;

    entry->used = 0;
    if (!pspTextCacheStoreKey(entry, font, text, position, fontSize, spacing, tint))
    {
        DrawTextEx(font, text, position, fontSize, spacing, tint);
        pspTextCacheMisses++;
        return 0;
    }
    entry->lastUse = ++pspTextCacheClock;
    entry->used = 2;

    DrawTextEx(font, text, position, fontSize, spacing, tint);
    pspTextCacheMisses++;
    return 0;
}
int PSP_TextCacheCreate(Font font, const char *text, Vector2 position, float fontSize, float spacing, Color tint)
{
    if (font.texture.id == 0) font = GetFontDefault();
    if ((text == NULL) || (text[0] == '\0') || (font.texture.id == 0)) return -1;

    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++)
    {
        PspTextCacheEntry *e = &pspTextCache[i];
        if (!pspTextCacheKeyMatches(e, font, text, position, fontSize, spacing, tint)) continue;
        if (e->used == 1)
        {
            e->lastUse = ++pspTextCacheClock;
            return i;
        }
        if (!pspTextCachePrepare(font, text, position, fontSize, spacing, tint, e)) return -1;
        e->used = 1;
        e->lastUse = ++pspTextCacheClock;
        pspTextCacheMisses++;
        return i;
    }

    PspTextCacheEntry *entry = NULL;
    for (int i = 0; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++)
    {
        if (!pspTextCache[i].used) { entry = &pspTextCache[i]; break; }
    }
    if (entry == NULL)
    {
        entry = &pspTextCache[0];
        for (int i = 1; i < PSP_TEXT_CACHE_MAX_ENTRIES; i++)
        {
            if (pspTextCache[i].lastUse < entry->lastUse) entry = &pspTextCache[i];
        }
    }

    int idx = (int)(entry - pspTextCache);
    entry->used = 0;
    if (!pspTextCachePrepare(font, text, position, fontSize, spacing, tint, entry)) return -1;
    if (!pspTextCacheStoreKey(entry, font, text, position, fontSize, spacing, tint)) return -1;
    entry->used = 1;
    entry->lastUse = ++pspTextCacheClock;
    pspTextCacheMisses++;
    return idx;
}

int PSP_TextCacheReplay(int id)
{
    if ((id < 0) || (id >= PSP_TEXT_CACHE_MAX_ENTRIES)) return 0;
    PspTextCacheEntry *e = &pspTextCache[id];
    if (e->used != 1) return 0;
    e->lastUse = ++pspTextCacheClock;
    pspTextCacheEmit(e);
    pspTextCacheHits++;
    return 1;
}

#endif // PLATFORM_PSP

// Set vertical line spacing when drawing with line-breaks
void SetTextLineSpacing(int spacing)
{
    textLineSpacing = spacing;
}

// Measure string width for default font
int MeasureText(const char *text, int fontSize)
{
    Vector2 textSize = { 0.0f, 0.0f };

    // Check if default font has been loaded
    if (GetFontDefault().texture.id != 0)
    {
        int defaultFontSize = 10;   // Default Font glyphs height in pixel
        if (fontSize < defaultFontSize) fontSize = defaultFontSize;
        int spacing = fontSize/defaultFontSize;

        textSize = MeasureTextEx(GetFontDefault(), text, (float)fontSize, (float)spacing);
    }

    return (int)textSize.x;
}

// Measure string size for Font
Vector2 MeasureTextEx(Font font, const char *text, float fontSize, float spacing)
{
    Vector2 textSize = { 0 };

    if ((font.texture.id == 0) || (text == NULL) || (text[0] == '\0')) return textSize; // Security check

    int tempByteCounter = 0;        // Used to count longer text line num chars
    int byteCounter = 0;

    float textWidth = 0.0f;
    float tempTextWidth = 0.0f;     // Used to count longer text line width

    float textHeight = fontSize;
    float scaleFactor = fontSize/(float)font.baseSize;

    int letter = 0;                 // Current character
    int index = 0;                  // Index position in sprite font

    RlGlyphIndexCache *indexCache = glyphIndexCacheEnsure(font);
    const char *cursor = text;

    while (*cursor != '\0')
    {
        byteCounter++;

        int codepointByteCount = 0;
        letter = GetCodepointNext(cursor, &codepointByteCount);
        if (indexCache == NULL) index = 0;
        else if ((unsigned int)letter < 256u) index = indexCache->directIndex[letter];
        else index = glyphIndexLookup(indexCache, font, letter);

        cursor += codepointByteCount;

        if (letter != '\n')
        {
            if (font.glyphs[index].advanceX > 0) textWidth += font.glyphs[index].advanceX;
            else textWidth += (font.recs[index].width + font.glyphs[index].offsetX);
        }
        else
        {
            if (tempTextWidth < textWidth) tempTextWidth = textWidth;
            byteCounter = 0;
            textWidth = 0;

            // NOTE: Line spacing is a global variable, use SetTextLineSpacing() to setup
            textHeight += (fontSize + textLineSpacing);
        }

        if (tempByteCounter < byteCounter) tempByteCounter = byteCounter;
    }

    if (tempTextWidth < textWidth) tempTextWidth = textWidth;

    textSize.x = tempTextWidth*scaleFactor + (float)((tempByteCounter - 1)*spacing);
    textSize.y = textHeight;

    return textSize;
}

// Measure string size for an existing array of codepoints for Font
Vector2 MeasureTextCodepoints(Font font, const int *codepoints, int length, float fontSize, float spacing)
{
    Vector2 textSize = { 0 };

    if ((font.texture.id == 0) || (codepoints == NULL) || (length == 0)) return textSize; // Security check

    float textWidth = 0.0f;
    // Used to count longer text line width
    float tempTextWidth = 0.0f;

    // Used to count longer text line num chars
    int tempGlyphCounter = 0;
    int glyphCounter = 0;

    float textHeight = fontSize;
    float scaleFactor = fontSize/(float)font.baseSize;

    // Current character
    int letter = 0;
    // Index position in sprite font
    int index = 0;

    for (int i = 0; i < length; i++)
    {
        letter = codepoints[i];
        index = GetGlyphIndex(font, letter);

        if (letter != '\n')
        {
            glyphCounter++;

            if (font.glyphs[index].advanceX > 0) textWidth += font.glyphs[index].advanceX;
            else textWidth += (font.recs[index].width + font.glyphs[index].offsetX);
        }
        else
        {
            if (tempTextWidth < textWidth) tempTextWidth = textWidth;

            textWidth = 0;
            glyphCounter = 0;

            // NOTE: Line spacing is a global variable, use SetTextLineSpacing() to setup
            textHeight += (fontSize + textLineSpacing);
        }

        if (tempGlyphCounter < glyphCounter) tempGlyphCounter = glyphCounter;
    }

    if (tempTextWidth < textWidth) tempTextWidth = textWidth;

    textSize.x = tempTextWidth*scaleFactor + (float)((tempGlyphCounter - 1)*spacing);
    textSize.y = textHeight;

    return textSize;
}

// Sprint 019 T2: the draw path looks a glyph up per character, and the original
// unordered-charset scan is O(glyphCount). Most fonts are sequential ASCII/Latin-1;
// the rest get a direct-mapped codepoint->index cache. A miss still runs the original
// scan, so the returned index (including the '?' fallback) is unchanged.
static RlGlyphIndexCache glyphIndexCaches[RL_GLYPH_INDEX_CACHE_SLOTS];
static unsigned int glyphIndexCacheClock = 0;

static void glyphIndexCacheBuild(RlGlyphIndexCache *c, Font font)
{
    c->glyphs = font.glyphs;
    c->recs = font.recs;
    c->glyphCount = font.glyphCount;
    c->baseSize = font.baseSize;
    c->textureId = font.texture.id;

    c->sequential = 1;
    c->firstValue = font.glyphs[0].value;
    c->fallbackIndex = 0;

    for (int i = 0; i < font.glyphCount; i++)
    {
        if (font.glyphs[i].value == 63) c->fallbackIndex = i;   // last '?' wins, as before
        if (font.glyphs[i].value != (c->firstValue + i)) c->sequential = 0;
    }

    for (int i = 0; i < 256; i++)
    {
        c->mapCodepoint[i] = -1;
        c->mapIndex[i] = 0;
        c->directIndex[i] = c->fallbackIndex;
    }
    // Flat ASCII/Latin-1 table: first occurrence wins, matching the linear scan.
    for (int i = font.glyphCount - 1; i >= 0; i--)
    {
        int value = font.glyphs[i].value;
        if ((value >= 0) && (value < 256)) c->directIndex[value] = i;
    }
}

static RlGlyphIndexCache *glyphIndexCacheLast = NULL;

static RlGlyphIndexCache *glyphIndexCacheEnsure(Font font)
{
    if (!IsFontValid(font)) return NULL;

    // P18-S2: last-used fast path; same key fields as the scan below.
    if ((glyphIndexCacheLast != NULL) && glyphIndexCacheLast->used &&
        (glyphIndexCacheLast->glyphs == font.glyphs) && (glyphIndexCacheLast->recs == font.recs) &&
        (glyphIndexCacheLast->glyphCount == font.glyphCount) && (glyphIndexCacheLast->baseSize == font.baseSize) &&
        (glyphIndexCacheLast->textureId == font.texture.id))
    {
        glyphIndexCacheLast->lastUse = ++glyphIndexCacheClock;
        return glyphIndexCacheLast;
    }

    for (int i = 0; i < RL_GLYPH_INDEX_CACHE_SLOTS; i++)
    {
        RlGlyphIndexCache *c = &glyphIndexCaches[i];
        if (!c->used) continue;
        if ((c->glyphs == font.glyphs) && (c->recs == font.recs) &&
            (c->glyphCount == font.glyphCount) && (c->baseSize == font.baseSize) &&
            (c->textureId == font.texture.id))
        {
            c->lastUse = ++glyphIndexCacheClock;
            glyphIndexCacheLast = c;
            return c;
        }
    }

    RlGlyphIndexCache *entry = NULL;
    for (int i = 0; i < RL_GLYPH_INDEX_CACHE_SLOTS; i++)
    {
        if (!glyphIndexCaches[i].used) { entry = &glyphIndexCaches[i]; break; }
    }
    if (entry == NULL)
    {
        entry = &glyphIndexCaches[0];
        for (int i = 1; i < RL_GLYPH_INDEX_CACHE_SLOTS; i++)
        {
            if (glyphIndexCaches[i].lastUse < entry->lastUse) entry = &glyphIndexCaches[i];
        }
    }

    entry->used = 1;
    entry->lastUse = ++glyphIndexCacheClock;
    glyphIndexCacheBuild(entry, font);
    glyphIndexCacheLast = entry;
    return entry;
}

static int glyphIndexLookup(RlGlyphIndexCache *c, Font font, int codepoint)
{
    if (c == NULL) return 0;

    if ((unsigned int)codepoint < 256u) return c->directIndex[codepoint];

    if (c->sequential)
    {
        int index = codepoint - c->firstValue;
        if ((index >= 0) && (index < font.glyphCount)) return index;
        return c->fallbackIndex;
    }

    unsigned int slot = (((unsigned int)codepoint)*2654435761u) >> 24;
    if (c->mapCodepoint[slot] == codepoint) return c->mapIndex[slot];

    int index = 0;
    int fallbackIndex = 0;

    for (int i = 0; i < font.glyphCount; i++)
    {
        if (font.glyphs[i].value == 63) fallbackIndex = i;

        if (font.glyphs[i].value == codepoint)
        {
            index = i;
            break;
        }
    }

    if ((index == 0) && (font.glyphs[0].value != codepoint)) index = fallbackIndex;

    c->mapCodepoint[slot] = codepoint;
    c->mapIndex[slot] = index;

    return index;
}

static int getGlyphIndexFast(Font font, int codepoint)
{
    return glyphIndexLookup(glyphIndexCacheEnsure(font), font, codepoint);
}

// Get index position for a unicode character on font
// NOTE: If codepoint is not found in the font it fallbacks to '?'
int GetGlyphIndex(Font font, int codepoint)
{
    return getGlyphIndexFast(font, codepoint);
}

// Get glyph font info data for a codepoint (unicode character)
// NOTE: If codepoint is not found in the font it fallbacks to '?'
GlyphInfo GetGlyphInfo(Font font, int codepoint)
{
    GlyphInfo info = { 0 };

    info = font.glyphs[GetGlyphIndex(font, codepoint)];

    return info;
}

// Get glyph rectangle in font atlas for a codepoint (unicode character)
// NOTE: If codepoint is not found in the font it fallbacks to '?'
Rectangle GetGlyphAtlasRec(Font font, int codepoint)
{
    Rectangle rec = { 0 };

    rec = font.recs[GetGlyphIndex(font, codepoint)];

    return rec;
}

//----------------------------------------------------------------------------------
// Text strings management functions
//----------------------------------------------------------------------------------
// Load text as separate lines ('\n')
// NOTE: Returned lines end with null terminator '\0'
char **LoadTextLines(const char *text, int *count)
{
    char **lines = NULL;
    int lineCount = 0;

    if (text != NULL)
    {
        int textLength = TextLength(text);
        lineCount = 1;

        // First text scan pass to get required line count
        for (int i = 0; i < textLength; i++)
        {
            if (text[i] == '\n') lineCount++;
        }

        lines = (char **)RL_CALLOC(lineCount, sizeof(char *));
        for (int i = 0, l = 0, lineLen = 0; i <= textLength; i++)
        {
            if ((text[i] == '\n') || (text[i] == '\0'))
            {
                lines[l] = (char *)RL_CALLOC(lineLen + 1, 1);
                memcpy(lines[l], &text[i - lineLen], lineLen);
                lineLen = 0;
                l++;
            }
            else lineLen++;
        }
    }

    *count = lineCount;
    return lines;
}

// Unload text lines
void UnloadTextLines(char **lines, int lineCount)
{
    for (int i = 0; i < lineCount; i++) RL_FREE(lines[i]);
    RL_FREE(lines);
}

// Get text length in bytes, check for \0 character
// NOTE: Alternative: use strlen(text)
unsigned int TextLength(const char *text)
{
    unsigned int length = 0;

    if (text != NULL)
    {
        while (text[length] != '\0') length++;
    }

    return length;
}

// Formatting of text with variables to 'embed'
// WARNING: String returned will expire after this function is called MAX_TEXTFORMAT_BUFFERS times
const char *TextFormat(const char *text, ...)
{
#ifndef MAX_TEXTFORMAT_BUFFERS
    #define MAX_TEXTFORMAT_BUFFERS 4        // Maximum number of static buffers for text formatting
#endif

    // Create an array of buffers so strings don't expire until MAX_TEXTFORMAT_BUFFERS invocations
    static char buffers[MAX_TEXTFORMAT_BUFFERS][MAX_TEXT_BUFFER_LENGTH] = { 0 };
    static int index = 0;

    char *currentBuffer = buffers[index];

    if (text == NULL)
    {
        currentBuffer[0] = '\0';
        return currentBuffer;
    }

    if (pspTextFormatSupported(text))
    {
        va_list args, argsCopy;
        va_start(args, text);
        va_copy(argsCopy, args);
        int outLen = 0;
        int fast = pspTextFormatFast(currentBuffer, MAX_TEXT_BUFFER_LENGTH, text, args, &outLen);
        va_end(args);

        if (fast)
        {
            if (outLen >= MAX_TEXT_BUFFER_LENGTH)
            {
                char *truncBuffer = currentBuffer + MAX_TEXT_BUFFER_LENGTH - 4;
                snprintf(truncBuffer, 4, "...");
            }
        }
        else
        {
            currentBuffer[0] = '\0';
            int requiredByteCount = vsnprintf(currentBuffer, MAX_TEXT_BUFFER_LENGTH, text, argsCopy);
            if (requiredByteCount >= MAX_TEXT_BUFFER_LENGTH)
            {
                char *truncBuffer = currentBuffer + MAX_TEXT_BUFFER_LENGTH - 4;
                snprintf(truncBuffer, 4, "...");
            }
        }
        va_end(argsCopy);
    }
    else
    {
        currentBuffer[0] = '\0';
        va_list args;
        va_start(args, text);
        int requiredByteCount = vsnprintf(currentBuffer, MAX_TEXT_BUFFER_LENGTH, text, args);
        va_end(args);

        // If requiredByteCount is larger than the MAX_TEXT_BUFFER_LENGTH, then overflow occurred
        if (requiredByteCount >= MAX_TEXT_BUFFER_LENGTH)
        {
            // Inserting "..." at the end of the string to mark as truncated
            char *truncBuffer = currentBuffer + MAX_TEXT_BUFFER_LENGTH - 4; // Adding 4 bytes = "...\0"
            snprintf(truncBuffer, 4, "...");
        }
    }

    index += 1;     // Move to next buffer for next function call
    if (index >= MAX_TEXTFORMAT_BUFFERS) index = 0;

    return currentBuffer;
}

// Get integer value from text
// NOTE: This function replaces atoi() [stdlib.h]
int TextToInteger(const char *text)
{
    int value = 0;
    int sign = 1;

    if (text != NULL)
    {
        if ((text[0] == '+') || (text[0] == '-'))
        {
            if (text[0] == '-') sign = -1;
            text++;
        }

        for (int i = 0; ((text[i] >= '0') && (text[i] <= '9')); i++) value = value*10 + (int)(text[i] - '0');
    }

    return value*sign;
}

// Get float value from text
// NOTE: This function replaces atof() [stdlib.h]
// WARNING: Only '.' character is understood as decimal point
float TextToFloat(const char *text)
{
    // Up to 9 significant digits are read as an integer and scaled once at the end,
    // later digits only move the decimal point
    unsigned int digits = 0;
    int digitCount = 0;
    int exponent = 0;
    float sign = 1.0f;

    if (text != NULL)
    {
        if ((text[0] == '+') || (text[0] == '-'))
        {
            if (text[0] == '-') sign = -1.0f;
            text++;
        }

        int i = 0;
        for (; ((text[i] >= '0') && (text[i] <= '9')); i++)
        {
            if (digitCount < 9)
            {
                digits = digits*10 + (unsigned int)(text[i] - '0');
                if (digits > 0) digitCount++;
            }
            else exponent++;
        }

        if (text[i] == '.')
        {
            i++;
            for (; ((text[i] >= '0') && (text[i] <= '9')); i++)
            {
                if (digitCount < 9)
                {
                    digits = digits*10 + (unsigned int)(text[i] - '0');
                    if (digits > 0) digitCount++;
                    exponent--;
                }
            }
        }

        if (((text[i] == 'e') || (text[i] == 'E')) && (i > 0))
        {
            int j = i + 1;
            int exponentSign = 1;
            int exponentValue = 0;

            if ((text[j] == '+') || (text[j] == '-'))
            {
                if (text[j] == '-') exponentSign = -1;
                j++;
            }

            if ((text[j] >= '0') && (text[j] <= '9'))
            {
                for (; ((text[j] >= '0') && (text[j] <= '9')); j++) if (exponentValue < 1000) exponentValue = exponentValue*10 + (text[j] - '0');
                exponent += exponentSign*exponentValue;
            }
        }
    }

    float value = (float)digits;

    if (value != 0.0f)
    {
        // Scale in exact steps of 1e10, stopping once the value overflows or underflows
        while ((exponent > 10) && (value < 3.4e38f)) { value *= 1e10f; exponent -= 10; }
        while ((exponent < -10) && (value > 0.0f)) { value /= 1e10f; exponent += 10; }

        // Powers of ten up to 1e10 are exact in a float
        int powerCount = (exponent < 0)? -exponent : exponent;
        float power = 1.0f;
        if (powerCount <= 10) for (int k = 0; k < powerCount; k++) power *= 10.0f;

        if (exponent > 0) value *= power;
        else if (exponent < 0) value /= power;
    }

    return value*sign;
}

// Copy one string to another, returns bytes copied
// NOTE: Alternative implementation to strcpy(dst, src) from C standard library
int TextCopy(char *dst, const char *src)
{
    int bytes = 0;

    if ((src != NULL) && (dst != NULL))
    {
        while (*src != '\0')
        {
            *dst = *src;
            dst++;
            src++;

            bytes++;
        }

        *dst = '\0';
    }

    return bytes;
}

// Check if two text strings are equal
// REQUIRES: strcmp()
bool TextIsEqual(const char *text1, const char *text2)
{
    bool result = false;

    if ((text1 != NULL) && (text2 != NULL))
    {
        if (strcmp(text1, text2) == 0) result = true;
    }

    return result;
}

// Get a piece of a text string
const char *TextSubtext(const char *text, int position, int length)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if ((text != NULL) && (position >= 0) && (length > 0))
    {
        int textLength = TextLength(text);

        if (position < textLength)
        {
            int maxLength = textLength - position;
            if (length > maxLength) length = maxLength;
            if (length >= MAX_TEXT_BUFFER_LENGTH) length = MAX_TEXT_BUFFER_LENGTH - 1;

            // NOTE: Alternative: memcpy(buffer, text + position, length)

            for (int c = 0; c < length; c++) buffer[c] = text[position + c];

            buffer[length] = '\0';
        }
    }

    return buffer;
}

// Remove text spaces, concat words
const char *TextRemoveSpaces(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if (text != NULL)
    {
        // Avoid copying the ' ' characters
        for (int i = 0, j = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[i] != '\0'); i++)
        {
            if (text[i] != ' ') { buffer[j] = text[i]; j++; }
        }
    }

    return buffer;
}

// Get text between two strings
char *GetTextBetween(const char *text, const char *begin, const char *end)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    int beginIndex = TextFindIndex(text, begin);

    if (beginIndex > -1)
    {
        int beginLen = TextLength(begin);
        int endIndex = TextFindIndex(text + beginIndex + beginLen, end);

        if (endIndex > -1)
        {
            endIndex += (beginIndex + beginLen);
            int len = (endIndex - beginIndex - beginLen);
            if (len < (MAX_TEXT_BUFFER_LENGTH - 1)) memcpy(buffer, text + beginIndex + beginLen, len);
            else snprintf(buffer, MAX_TEXT_BUFFER_LENGTH, "%s", text + beginIndex + beginLen);
        }
    }

    return buffer;
}

// Replace text string
// REQUIRES: strstr(), memcpy()
// NOTE: Limited text replace functionality, using static string
char *TextReplace(const char *text, const char *search, const char *replacement)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if ((text != NULL) && (search != NULL) && (search[0] != '\0'))
    {
        if (replacement == NULL) replacement = "";

        char *insertPoint = NULL;   // Next insert point
        char *tempPtr = NULL;       // Temp pointer
        int textLen = 0;            // Text string length
        int searchLen = 0;          // Search string length of (the string to remove)
        int replaceLen = 0;         // Replacement length (the string to replace by)
        int lastReplacePos = 0;     // Distance between next search and end of last replace
        int count = 0;              // Number of replacements

        textLen = TextLength(text);
        searchLen = TextLength(search);
        replaceLen = TextLength(replacement);

        // Count the number of replacements needed
        insertPoint = (char *)text;
        for (count = 0; (tempPtr = strstr(insertPoint, search)); count++) insertPoint = tempPtr + searchLen;

        if ((textLen + count*(replaceLen - searchLen)) < (MAX_TEXT_BUFFER_LENGTH - 1))
        {
            tempPtr = buffer; // Point to result start

            // First time through the loop, all the variable are set correctly from here on,
            //  - 'temp' points to the end of the result string
            //  - 'insertPoint' points to the next occurrence of replace in text
            //  - 'text' points to the remainder of text after "end of replace"
            while (count > 0)
            {
                insertPoint = strstr(text, search);
                lastReplacePos = (int)(insertPoint - text);

                memcpy(tempPtr, text, lastReplacePos);
                tempPtr += lastReplacePos;

                if (replaceLen > 0)
                {
                    memcpy(tempPtr, replacement, replaceLen);
                    tempPtr += replaceLen;
                }

                text += (lastReplacePos + searchLen); // Move to next "end of replace"
                count--;
            }

            // Copy remaind text part after replacement to result (pointed by moving temp)
            // NOTE: Text pointer internal copy has been updated along the process
            memcpy(tempPtr, text, TextLength(text));
        }
        else TRACELOG(LOG_WARNING, "Text with replacement is longer than internal buffer, use TextReplaceAlloc()");
    }

    return buffer;
}

// Replace text string
// REQUIRES: strstr(), memcpy()
// WARNING: Allocated memory must be manually freed
char *TextReplaceAlloc(const char *text, const char *search, const char *replacement)
{
    char *result = NULL;

    if ((text != NULL) && (search != NULL) && (search[0] != '\0'))
    {
        if (replacement == NULL) replacement = "";

        char *insertPoint = NULL;   // Next insert point
        char *temp = NULL;          // Temp pointer
        int textLen = 0;            // Text string length
        int searchLen = 0;          // Search string length of (the string to remove)
        int replaceLen = 0;         // Replacement length (the string to replace by)
        int lastReplacePos = 0;     // Distance between next search and end of last replace
        int count = 0;              // Number of replacements

        textLen = TextLength(text);
        searchLen = TextLength(search);
        replaceLen = TextLength(replacement);

        // Count the number of replacements needed
        insertPoint = (char *)text;
        for (count = 0; (temp = strstr(insertPoint, search)); count++) insertPoint = temp + searchLen;

        // Allocate returning string and point temp to it
        int tempLen = textLen + count*(replaceLen - searchLen) + 1;

        temp = result = (char *)RL_CALLOC(tempLen, sizeof(char));

        // First time through the loop, all the variable are set correctly from here on,
        //  - 'temp' points to the end of the result string
        //  - 'insertPoint' points to the next occurrence of replace in text
        //  - 'text' points to the remainder of text after "end of replace"
        while (count > 0)
        {
            insertPoint = strstr(text, search);
            lastReplacePos = (int)(insertPoint - text);

            memcpy(temp, text, lastReplacePos);
            temp += lastReplacePos;

            if (replaceLen > 0)
            {
                memcpy(temp, replacement, replaceLen);
                temp += replaceLen;
            }

            text += (lastReplacePos + searchLen); // Move to next "end of replace"

            count--;
        }

        // Copy remaind text part after replacement to result (pointed by moving temp)
        // NOTE: Text pointer internal copy has been updated along the process
        memcpy(temp, text, TextLength(text));
    }

    return result;
}

// Replace text between two specific strings
// REQUIRES: strncpy()
// NOTE: If (replacement == NULL) removes "begin"[ ]"end" text
char *TextReplaceBetween(const char *text, const char *begin, const char *end, const char *replacement)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if ((text != NULL) && (begin != NULL) && (end != NULL))
    {
        int beginIndex = TextFindIndex(text, begin);

        if (beginIndex > -1)
        {
            int beginLen = TextLength(begin);
            int endIndex = TextFindIndex(text + beginIndex + beginLen, end);

            if (endIndex > -1)
            {
                endIndex += (beginIndex + beginLen);

                int textLen = TextLength(text);
                int replaceLen = (replacement == NULL)? 0 : TextLength(replacement);
                //int toreplaceLen = endIndex - beginIndex - beginLen;

                if ((beginIndex + beginLen + replaceLen + (textLen - endIndex)) < (MAX_TEXT_BUFFER_LENGTH - 1))
                {
                    strncpy(buffer, text, beginIndex + beginLen); // Copy first text part
                    if (replacement != NULL) strncpy(buffer + beginIndex + beginLen, replacement, replaceLen); // Copy replacement (if provided)
                    strncpy(buffer + beginIndex + beginLen + replaceLen, text + endIndex, textLen - endIndex); // Copy end text part
                }
                else TRACELOG(LOG_WARNING, "TEXT: Text with replaced string is longer than internal buffer (MAX_TEXT_BUFFER_LENGTH)");
            }
        }
    }

    return buffer;
}

// Replace text between two specific strings
// REQUIRES: strncpy()
// NOTE: If (replacement == NULL) remove "begin"[ ]"end" text
// WARNING: Returned string must be freed by user
char *TextReplaceBetweenAlloc(const char *text, const char *begin, const char *end, const char *replacement)
{
    char *result = NULL;

    if ((text != NULL) && (begin != NULL) && (end != NULL))
    {
        int beginIndex = TextFindIndex(text, begin);

        if (beginIndex > -1)
        {
            int beginLen = TextLength(begin);
            int endIndex = TextFindIndex(text + beginIndex + beginLen, end);

            if (endIndex > -1)
            {
                endIndex += (beginIndex + beginLen);

                int textLen = TextLength(text);
                int replaceLen = (replacement == NULL)? 0 : TextLength(replacement);
                int toreplaceLen = endIndex - beginIndex - beginLen;
                result = (char *)RL_CALLOC(textLen + replaceLen - toreplaceLen + 1, sizeof(char));

                strncpy(result, text, beginIndex + beginLen); // Copy first text part
                if (replacement != NULL) strncpy(result + beginIndex + beginLen, replacement, replaceLen); // Copy replacement (if provided)
                strncpy(result + beginIndex + beginLen + replaceLen, text + endIndex, textLen - endIndex); // Copy end text part
            }
        }
    }

    return result;
}

// Insert text in a specific position, moves all text forward
// WARNING: Allocated memory must be manually freed
char *TextInsert(const char *text, const char *insert, int position)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);
    int textLen = TextLength(text);

    if ((text != NULL) && (insert != NULL) && (position >= 0))
    {
        if (position > textLen) position = textLen; // End of text string
        int insertLen = TextLength(insert);

        if ((textLen + insertLen) < (MAX_TEXT_BUFFER_LENGTH - 1))
        {
            for (int i = 0; i < position; i++) buffer[i] = text[i];
            for (int i = 0; i < insertLen; i++) buffer[i+position] = insert[i];
            for (int i = position; i < textLen; i++) buffer[i+insertLen] = text[i];

            buffer[textLen + insertLen] = '\0'; // Add EOL
        }
        else TRACELOG(LOG_WARNING, "Text with inserted string is longer than internal buffer, use TextInserExt()");
    }

    return buffer;
}

// Insert text in a specific position, moves all text forward
// WARNING: Allocated memory must be manually freed
char *TextInsertAlloc(const char *text, const char *insert, int position)
{
    char *result = NULL;
    int textLen = TextLength(text);

    if ((text != NULL) && (insert != NULL) && (position >= 0))
    {
        if (position > textLen) position = textLen; // End of text string
        int insertLen = TextLength(insert);

        result = (char *)RL_CALLOC(textLen + insertLen + 1, 1);

        for (int i = 0; i < position; i++) result[i] = text[i];
        for (int i = 0; i < insertLen; i++) result[i + position] = insert[i];
        for (int i = position; i < textLen; i++) result[i + insertLen] = text[i];

        result[textLen + insertLen] = '\0'; // Add EOL
    }

    return result;
}

// Join text strings with delimiter
// REQUIRES: memset(), memcpy()
char *TextJoin(char **textList, int count, const char *delimiter)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);
    char *textPtr = buffer;

    int totalLength = 0;
    int delimiterLen = TextLength(delimiter);

    for (int i = 0; i < count; i++)
    {
        int textLength = TextLength(textList[i]);

        // Make sure joined text could fit inside MAX_TEXT_BUFFER_LENGTH
        if ((totalLength + textLength + ((i < (count - 1))? delimiterLen : 0)) < MAX_TEXT_BUFFER_LENGTH)
        {
            memcpy(textPtr, textList[i], textLength);
            totalLength += textLength;
            textPtr += textLength;

            if ((delimiterLen > 0) && (i < (count - 1)))
            {
                memcpy(textPtr, delimiter, delimiterLen);
                totalLength += delimiterLen;
                textPtr += delimiterLen;
            }
        }
    }

    return buffer;
}

// Split string into multiple strings
// REQUIRES: memset()
char **TextSplit(const char *text, char delimiter, int *count)
{
    // NOTE: Current implementation returns a copy of the provided string with '\0' (string end delimiter)
    // inserted between strings defined by "delimiter" parameter. No memory is dynamically allocated,
    // all used memory is static... it has some limitations:
    //      1. Maximum number of possible split strings is set by MAX_TEXTSPLIT_COUNT
    //      2. Maximum size of text to split is MAX_TEXT_BUFFER_LENGTH

    static char *buffers[MAX_TEXTSPLIT_COUNT] = { NULL }; // Pointers to buffer[] text data
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 }; // Text data with '\0' separators
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    buffers[0] = buffer;
    int counter = 0;

    if (text != NULL)
    {
        counter = 1;

        // Count how many substrings ar found on text and set pointers to every one
        // NOTE: Last buffer byte is reserved to terminate the last substring
        for (int i = 0; i < MAX_TEXT_BUFFER_LENGTH - 1; i++)
        {
            buffer[i] = text[i];
            if (buffer[i] == '\0') break;
            else if (buffer[i] == delimiter)
            {
                buffer[i] = '\0';   // Set an end of string at this point
                if (counter == MAX_TEXTSPLIT_COUNT) break;  // No room for more substrings, keep the last one complete

                buffers[counter] = buffer + i + 1;
                counter++;
            }
        }
    }

    *count = counter;
    return buffers;
}

// Append text at specific position and move cursor
// WARNING: It's up to the user to make sure appended text does not overflow the buffer!
void TextAppend(char *text, const char *append, int *position)
{
    if ((text != NULL) && (append != NULL))
    {
        TextCopy(text + *position, append);
        *position += TextLength(append);
    }
}

// Find first text occurrence within a string
// REQUIRES: strstr()
int TextFindIndex(const char *text, const char *search)
{
    int position = -1;

    if (text != NULL)
    {
        char *ptr = strstr(text, search);

        if (ptr != NULL) position = (int)(ptr - text);
    }

    return position;
}

// Get upper case version of provided string
// WARNING: Limited functionality, only basic characters set
// TODO: Support UTF-8 diacritics (á, ñ, ü...) to upper-case, check codepoints
char *TextToUpper(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if (text != NULL)
    {
        for (int i = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[i] != '\0'); i++)
        {
            if ((text[i] >= 'a') && (text[i] <= 'z')) buffer[i] = text[i] - 32;
            else buffer[i] = text[i];
        }
    }

    return buffer;
}

// Get lower case version of provided string
// WARNING: Limited functionality, only basic characters set
char *TextToLower(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if (text != NULL)
    {
        for (int i = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[i] != '\0'); i++)
        {
            if ((text[i] >= 'A') && (text[i] <= 'Z')) buffer[i] = text[i] + 32;
            else buffer[i] = text[i];
        }
    }

    return buffer;
}

// Get Pascal case notation version of provided string
// WARNING: Limited functionality, only basic characters set
char *TextToPascal(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if ((text != NULL) && (text[0] != '\0'))
    {
        // Upper case first character
        if ((text[0] >= 'a') && (text[0] <= 'z')) buffer[0] = text[0] - 32;
        else buffer[0] = text[0];

        // Check for next separator to upper case another character
        for (int i = 1, j = 1; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[j] != '\0'); i++, j++)
        {
            if (text[j] != '_') buffer[i] = text[j];
            else
            {
                while (text[j] == '_') j++;     // Skip one or more separators
                if (text[j] == '\0') break;     // Text ends on a separator, nothing left to copy

                if ((text[j] >= 'a') && (text[j] <= 'z')) buffer[i] = text[j] - 32;
                else buffer[i] = text[j];       // Character can not be upper-cased, copy it as is
            }
        }
    }

    return buffer;
}

// Get snake case notation version of provided string
// WARNING: Limited functionality, only basic characters set
char *TextToSnake(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if (text != NULL)
    {
        // Check for next separator to upper case another character
        for (int i = 0, j = 0; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[j] != '\0'); j++)
        {
            if (text[j] == ' ')
            {
                if ((i > 0) && (buffer[i - 1] != '_'))
                {
                    buffer[i] = '_';
                    i++;
                }
            }
            else if ((text[j] >= 'A') && (text[j] <= 'Z'))
            {
                if ((i > 0) && (buffer[i - 1] != '_'))
                {
                    char prev = text[j - 1];
                    char next = text[j + 1];

                    // Considering multiple cap leters to be on single word (HTTPRequest --> http_request)
                    if (((prev >= 'a') && (prev <= 'z')) ||
                        (((prev >= 'A') && (prev <= 'Z')) && ((next >= 'a') && (next <= 'z'))))
                    {
                        if (i < MAX_TEXT_BUFFER_LENGTH - 2)
                        {
                            buffer[i] = '_';
                            i++;
                        }
                    }
                }

                buffer[i] = text[j] + 32;
                i++;
            }
            else
            {
                buffer[i] = text[j];
                i++;
            }
        }
    }

    return buffer;
}

// Get Camel case notation version of provided string
// WARNING: Limited functionality, only basic characters set
char *TextToCamel(const char *text)
{
    static char buffer[MAX_TEXT_BUFFER_LENGTH] = { 0 };
    memset(buffer, 0, MAX_TEXT_BUFFER_LENGTH);

    if ((text != NULL) && (text[0] != '\0'))
    {
        // Lower case first character
        if ((text[0] >= 'A') && (text[0] <= 'Z')) buffer[0] = text[0] + 32;
        else buffer[0] = text[0];

        // Check for next separator to upper case another character
        for (int i = 1, j = 1; (i < MAX_TEXT_BUFFER_LENGTH - 1) && (text[j] != '\0'); i++, j++)
        {
            if (text[j] != '_') buffer[i] = text[j];
            else
            {
                while (text[j] == '_') j++;     // Skip one or more separators
                if (text[j] == '\0') break;     // Text ends on a separator, nothing left to copy

                if ((text[j] >= 'a') && (text[j] <= 'z')) buffer[i] = text[j] - 32;
                else buffer[i] = text[j];       // Character can not be upper-cased, copy it as is
            }
        }
    }

    return buffer;
}

// Encode text codepoint into UTF-8 text
// REQUIRES: memcpy()
// WARNING: Allocated memory must be manually freed
char *LoadUTF8(const int *codepoints, int length)
{
    char *text = NULL;

    if ((codepoints != NULL) && (length > 0))
    {
        // Allocate enough memory to fit all possible codepoints
        // NOTE: 5 bytes for every codepoint should be enough
        text = (char *)RL_CALLOC(length*5, 1);
        const char *utf8 = NULL;
        int size = 0;

        for (int i = 0, bytes = 0; i < length; i++)
        {
            utf8 = CodepointToUTF8(codepoints[i], &bytes);
            memcpy(text + size, utf8, bytes);
            size += bytes;
        }

        // Create second buffer and copy data manually to it
        char *temp = (char *)RL_CALLOC(size + 1, 1);
        memcpy(temp, text, size);
        RL_FREE(text);
        text = temp;
    }

    return text;
}

// Unload UTF-8 text encoded from codepoints array
void UnloadUTF8(char *text)
{
    RL_FREE(text);
}

// Load all codepoints from a UTF-8 text string, codepoints count returned by parameter
int *LoadCodepoints(const char *text, int *count)
{
    int *codepoints = NULL;
    int codepointCount = 0;

    if (text != NULL)
    {
        int textLength = TextLength(text);

        // Allocate a big enough buffer to store as many codepoints as text bytes
        codepoints = (int *)RL_CALLOC(textLength, sizeof(int));

        int codepointSize = 0;
        for (int i = 0; i < textLength; codepointCount++)
        {
            codepoints[codepointCount] = GetCodepointNext(text + i, &codepointSize);
            i += codepointSize;
        }

        // Create second buffer and copy data manually to it
        int *temp = (int *)RL_CALLOC(codepointCount, sizeof(int));
        for (int i = 0; i < codepointCount; i++) temp[i] = codepoints[i];
        RL_FREE(codepoints);
        codepoints = temp;
    }

    *count = codepointCount;
    return codepoints;
}

// Unload codepoints data from memory
void UnloadCodepoints(int *codepoints)
{
    RL_FREE(codepoints);
}

// Get total number of characters(codepoints) in a UTF-8 encoded text, until '\0' is found
// NOTE: If an invalid UTF-8 sequence is encountered a '?'(0x3f) codepoint is counted instead
int GetCodepointCount(const char *text)
{
    unsigned int length = 0;
    const char *ptr = text;

    if (ptr != NULL)
    {
        while (*ptr != '\0')
        {
            int next = 0;
            GetCodepointNext(ptr, &next);
            ptr += next;
            length++;
        }
    }

    return length;
}

// Encode codepoint into utf8 text (char array length returned as parameter)
// NOTE: It uses a static array to store UTF-8 bytes
const char *CodepointToUTF8(int codepoint, int *utf8Size)
{
    static char utf8[6] = { 0 };
    memset(utf8, 0, 6); // Clear static array
    int size = 0;       // Byte size of codepoint

    if (codepoint <= 0x7f)
    {
        utf8[0] = (char)codepoint;
        size = 1;
    }
    else if (codepoint <= 0x7ff)
    {
        utf8[0] = (char)(((codepoint >> 6) & 0x1f) | 0xc0);
        utf8[1] = (char)((codepoint & 0x3f) | 0x80);
        size = 2;
    }
    else if (codepoint <= 0xffff)
    {
        utf8[0] = (char)(((codepoint >> 12) & 0x0f) | 0xe0);
        utf8[1] = (char)(((codepoint >>  6) & 0x3f) | 0x80);
        utf8[2] = (char)((codepoint & 0x3f) | 0x80);
        size = 3;
    }
    else if (codepoint <= 0x10ffff)
    {
        utf8[0] = (char)(((codepoint >> 18) & 0x07) | 0xf0);
        utf8[1] = (char)(((codepoint >> 12) & 0x3f) | 0x80);
        utf8[2] = (char)(((codepoint >>  6) & 0x3f) | 0x80);
        utf8[3] = (char)((codepoint & 0x3f) | 0x80);
        size = 4;
    }

    *utf8Size = size;

    return utf8;
}

// Get next codepoint in a UTF-8 encoded text, scanning until '\0' is found
// When an invalid UTF-8 byte is encountered, exit as soon as possible and a '?'(0x3f) codepoint is returned
// Total number of bytes processed are returned as a parameter
// NOTE: The standard says U+FFFD should be returned in case of errors
// but that character is not supported by the default font in raylib
int GetCodepoint(const char *text, int *codepointSize)
{
/*
    UTF-8 specs from https://www.ietf.org/rfc/rfc3629.txt

    Char. number range  |        UTF-8 octet sequence
      (hexadecimal)    |              (binary)
    --------------------+---------------------------------------------
    0000 0000-0000 007F | 0xxxxxxx
    0000 0080-0000 07FF | 110xxxxx 10xxxxxx
    0000 0800-0000 FFFF | 1110xxxx 10xxxxxx 10xxxxxx
    0001 0000-0010 FFFF | 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
*/

    int codepoint = 0x3f;   // Codepoint (defaults to '?')
    *codepointSize = 1;
    if (text == NULL) return codepoint;

    // NOTE: On decoding errors, return as soon as possible
    int octet = (unsigned char)(text[0]); // The first UTF8 octet

    if (octet <= 0x7f)
    {
        // Only one octet (ASCII range x00-7F)
        codepoint = text[0];
    }
    else if ((octet & 0xe0) == 0xc0)
    {
        // Two octets

        // [0]xC2-DF    [1]UTF8-tail(x80-BF)
        unsigned char octet1 = text[1];

        if ((octet1 == '\0') || ((octet1 >> 6) != 2)) return codepoint; // Unexpected sequence

        if ((octet >= 0xc2) && (octet <= 0xdf))
        {
            codepoint = ((octet & 0x1f) << 6) | (octet1 & 0x3f);
            *codepointSize = 2;
        }
    }
    else if ((octet & 0xf0) == 0xe0)
    {
        // Three octets
        unsigned char octet1 = text[1];
        unsigned char octet2 = '\0';

        if ((octet1 == '\0') || ((octet1 >> 6) != 2)) return codepoint; // Unexpected sequence

        octet2 = text[2];

        if ((octet2 == '\0') || ((octet2 >> 6) != 2)) { *codepointSize = 2; return codepoint; } // Unexpected sequence

        // [0]xE0    [1]xA0-BF       [2]UTF8-tail(x80-BF)
        // [0]xE1-EC [1]UTF8-tail    [2]UTF8-tail(x80-BF)
        // [0]xED    [1]x80-9F       [2]UTF8-tail(x80-BF)
        // [0]xEE-EF [1]UTF8-tail    [2]UTF8-tail(x80-BF)

        if (((octet == 0xe0) && !((octet1 >= 0xa0) && (octet1 <= 0xbf))) ||
            ((octet == 0xed) && !((octet1 >= 0x80) && (octet1 <= 0x9f)))) return codepoint;

        if ((octet >= 0xe0) && (octet <= 0xef))
        {
            codepoint = ((octet & 0xf) << 12) | ((octet1 & 0x3f) << 6) | (octet2 & 0x3f);
            *codepointSize = 3;
        }
    }
    else if ((octet & 0xf8) == 0xf0)
    {
        // Four octets
        if (octet > 0xf4) return codepoint;

        unsigned char octet1 = text[1];
        unsigned char octet2 = '\0';
        unsigned char octet3 = '\0';

        if ((octet1 == '\0') || ((octet1 >> 6) != 2)) return codepoint;  // Unexpected sequence

        octet2 = text[2];

        if ((octet2 == '\0') || ((octet2 >> 6) != 2)) { *codepointSize = 2; return codepoint; }  // Unexpected sequence

        octet3 = text[3];

        if ((octet3 == '\0') || ((octet3 >> 6) != 2)) { *codepointSize = 3; return codepoint; }  // Unexpected sequence

        // [0]xF0       [1]x90-BF       [2]UTF8-tail  [3]UTF8-tail
        // [0]xF1-F3    [1]UTF8-tail    [2]UTF8-tail  [3]UTF8-tail
        // [0]xF4       [1]x80-8F       [2]UTF8-tail  [3]UTF8-tail

        if (((octet == 0xf0) && !((octet1 >= 0x90) && (octet1 <= 0xbf))) ||
            ((octet == 0xf4) && !((octet1 >= 0x80) && (octet1 <= 0x8f)))) return codepoint; // Unexpected sequence

        if (octet >= 0xf0)
        {
            codepoint = ((octet & 0x7) << 18) | ((octet1 & 0x3f) << 12) | ((octet2 & 0x3f) << 6) | (octet3 & 0x3f);
            *codepointSize = 4;
        }
    }

    if (codepoint > 0x10ffff) codepoint = 0x3f;     // Codepoints after U+10ffff are invalid

    return codepoint;
}

// Get next codepoint in a byte sequence and bytes processed
int GetCodepointNext(const char *text, int *codepointSize)
{
    const char *ptr = text;
    int codepoint = 0x3f;       // Codepoint (defaults to '?')
    *codepointSize = 1;
    if (text == NULL) return codepoint;

    // Get current codepoint and bytes processed
    if (0xf0 == (0xf8 & ptr[0]))
    {
        // 4 byte UTF-8 codepoint
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80) || ((ptr[3] & 0xC0) ^ 0x80)) { return codepoint; } // 10xxxxxx checks
        codepoint = ((0x07 & ptr[0]) << 18) | ((0x3f & ptr[1]) << 12) | ((0x3f & ptr[2]) << 6) | (0x3f & ptr[3]);
        *codepointSize = 4;
    }
    else if (0xe0 == (0xf0 & ptr[0]))
    {
        // 3 byte UTF-8 codepoint */
        if (((ptr[1] & 0xC0) ^ 0x80) || ((ptr[2] & 0xC0) ^ 0x80)) { return codepoint; } // 10xxxxxx checks
        codepoint = ((0x0f & ptr[0]) << 12) | ((0x3f & ptr[1]) << 6) | (0x3f & ptr[2]);
        *codepointSize = 3;
    }
    else if (0xc0 == (0xe0 & ptr[0]))
    {
        // 2 byte UTF-8 codepoint
        if ((ptr[1] & 0xC0) ^ 0x80) { return codepoint; } // 10xxxxxx checks
        codepoint = ((0x1f & ptr[0]) << 6) | (0x3f & ptr[1]);
        *codepointSize = 2;
    }
    else if (0x00 == (0x80 & ptr[0]))
    {
        // 1 byte UTF-8 codepoint
        codepoint = ptr[0];
        *codepointSize = 1;
    }

    return codepoint;
}

// Get previous codepoint in a byte sequence and bytes processed
int GetCodepointPrevious(const char *text, int *codepointSize)
{
    const char *ptr = text;
    int codepoint = 0x3f;       // Codepoint (defaults to '?')
    *codepointSize = 1;
    if (text == NULL) return codepoint;

    // Move to previous codepoint
    do ptr--;
    while (((0x80 & ptr[0]) != 0) && ((0xc0 & ptr[0]) ==  0x80));

    int cpSize = 0;
    codepoint = GetCodepointNext(ptr, &cpSize);
    if (codepoint != 0) *codepointSize = cpSize;

    return codepoint;
}

//----------------------------------------------------------------------------------
// Module Internal Functions Definition
//----------------------------------------------------------------------------------
#if SUPPORT_FILEFORMAT_FNT || SUPPORT_FILEFORMAT_BDF
// Read a line from memory
// REQUIRES: memcpy()
// NOTE: Returns the number of bytes read
static int GetLine(const char *origin, char *buffer, int maxLength)
{
    int count = 0;
    for (; count < maxLength - 1; count++) if (origin[count] == '\n') break;
    memcpy(buffer, origin, count);
    buffer[count] = '\0';
    return count;
}
#endif

#if SUPPORT_FILEFORMAT_FNT
// Load a BMFont file (AngelCode font file)
// REQUIRES: strstr(), sscanf(), strrchr(), memcpy()
static Font LoadBMFont(const char *fileName)
{
    #define MAX_BUFFER_SIZE       256
    #define MAX_FONT_IMAGE_PAGES    8

    Font font = { 0 };

    char buffer[MAX_BUFFER_SIZE] = { 0 };
    char *searchPoint = NULL;

    int fontSize = 0;
    int glyphCount = 0;

    int imWidth = 0;
    int imHeight = 0;
    int pageCount = 1;
    char imFileName[MAX_FONT_IMAGE_PAGES][129] = { 0 };

    int base = 0;       // Useless data
    int readBytes = 0;  // Data bytes read
    int readVars = 0;   // Variables filled by sscanf()

    char *fileText = LoadFileText(fileName);

    if (fileText == NULL) return font;

    char *fileTextPtr = fileText;

    // NOTE: Skip first line, it contains no useful information
    readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
    fileTextPtr += (readBytes + 1);

    // Read line data
    readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
    searchPoint = strstr(buffer, "lineHeight");
    readVars = sscanf(searchPoint, "lineHeight=%i base=%i scaleW=%i scaleH=%i pages=%i", &fontSize, &base, &imWidth, &imHeight, &pageCount);
    fileTextPtr += (readBytes + 1);

    if (readVars < 4) { UnloadFileText(fileText); return font; } // Some data not available, file malformed

    if (pageCount > MAX_FONT_IMAGE_PAGES)
    {
        TRACELOG(LOG_WARNING, "FONT: [%s] Font defines more pages than supported: %i/%i", fileName, pageCount, MAX_FONT_IMAGE_PAGES);
        pageCount = MAX_FONT_IMAGE_PAGES;
    }

    for (int i = 0; i < pageCount; i++)
    {
        readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
        searchPoint = strstr(buffer, "file");
        readVars = sscanf(searchPoint, "file=\"%128[^\"]\"", imFileName[i]);
        fileTextPtr += (readBytes + 1);

        if (readVars < 1) { UnloadFileText(fileText); return font; } // No fileName read
    }

    readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
    searchPoint = strstr(buffer, "count");
    readVars = sscanf(searchPoint, "count=%i", &glyphCount);
    fileTextPtr += (readBytes + 1);

    if (readVars < 1) { UnloadFileText(fileText); return font; } // No glyphCount read

    // Load all required images for further compose
    Image *imFonts = (Image *)RL_CALLOC(pageCount, sizeof(Image)); // Font atlases, multiple images

    for (int i = 0; i < pageCount; i++)
    {
        imFonts[i] = LoadImage(TextFormat("%s/%s", GetDirectoryPath(fileName), imFileName[i]));

        if (imFonts[i].format == PIXELFORMAT_UNCOMPRESSED_GRAYSCALE)
        {
            // Convert image to GRAYSCALE + ALPHA, using the mask as the alpha channel
            Image imFontAlpha = {
                .data = RL_CALLOC(imFonts[i].width*imFonts[i].height, 2),
                .width = imFonts[i].width,
                .height = imFonts[i].height,
                .mipmaps = 1,
                .format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA
            };

            for (int p = 0, pi = 0; p < (imFonts[i].width*imFonts[i].height*2); p += 2, pi++)
            {
                ((unsigned char *)(imFontAlpha.data))[p] = 0xff;
                ((unsigned char *)(imFontAlpha.data))[p + 1] = ((unsigned char *)imFonts[i].data)[pi];
            }

            UnloadImage(imFonts[i]);
            imFonts[i] = imFontAlpha;
        }
    }

    Image imFullFont = imFonts[0];
    for (int i = 1; i < pageCount; i++) UnloadImage(imFonts[i]);

    // If multiple atlas, then merge atlas
    // NOTE: WARNING: This process could be really slow!
    if (pageCount > 1)
    {
        // Resize font atlas to draw additional images
        ImageResizeCanvas(&imFullFont, imWidth, imHeight*pageCount, 0, 0, BLACK);

        for (int i = 1; i < pageCount; i++)
        {
            Rectangle srcRec = { 0.0f, 0.0f, (float)imWidth, (float)imHeight };
            Rectangle dstRec = { 0.0f, (float)imHeight*(float)i, (float)imWidth, (float)imHeight };
            ImageDrawImagePro(&imFullFont, imFonts[i], srcRec, dstRec, (Vector2){ 0 }, 0.0f, WHITE);
        }
    }

    RL_FREE(imFonts);

    font.texture = LoadTextureFromImage(imFullFont);

    // Fill font characters info data
    font.baseSize = fontSize;
    font.glyphCount = glyphCount;
    font.glyphPadding = 0;
    font.glyphs = (GlyphInfo *)RL_CALLOC(glyphCount, sizeof(GlyphInfo));
    font.recs = (Rectangle *)RL_CALLOC(glyphCount, sizeof(Rectangle));

    int charId = 0;
    int charX = 0;
    int charY = 0;
    int charWidth = 0;
    int charHeight = 0;
    int charOffsetX = 0;
    int charOffsetY = 0;
    int charAdvanceX = 0;
    int pageID = 0;

    for (int i = 0; i < glyphCount; i++)
    {
        readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
        readVars = sscanf(buffer, "char id=%i x=%i y=%i width=%i height=%i xoffset=%i yoffset=%i xadvance=%i page=%i",
                       &charId, &charX, &charY, &charWidth, &charHeight, &charOffsetX, &charOffsetY, &charAdvanceX, &pageID);
        fileTextPtr += (readBytes + 1);

        if (readVars == 9) // Make sure all char data has been properly read
        {
            // Get character rectangle in the font atlas texture
            font.recs[i] = (Rectangle){ (float)charX, (float)charY + (float)imHeight*pageID, (float)charWidth, (float)charHeight };

            // Save data properly in sprite font
            font.glyphs[i].value = charId;
            font.glyphs[i].offsetX = charOffsetX;
            font.glyphs[i].offsetY = charOffsetY;
            font.glyphs[i].advanceX = charAdvanceX;

            // Fill character image data from full font data
            font.glyphs[i].image = ImageFromImage(imFullFont, font.recs[i]);
        }
        else
        {
            font.glyphs[i].image = GenImageColor((int)font.recs[i].width, (int)font.recs[i].height, BLACK);
            TRACELOG(LOG_WARNING, "FONT: [%s] Some characters data not correctly provided", fileName);
        }
    }

    UnloadImage(imFullFont);
    UnloadFileText(fileText);

    if (font.texture.id == 0)
    {
        UnloadFont(font);
        font = GetFontDefault();
        TRACELOG(LOG_WARNING, "FONT: [%s] Failed to load texture, reverted to default font", fileName);
    }
    else TRACELOG(LOG_INFO, "FONT: [%s] Font loaded successfully (%i glyphs)", fileName, font.glyphCount);

    return font;
}
#endif

#if SUPPORT_FILEFORMAT_BDF
// Convert hexadecimal to decimal (single digit)
static unsigned char HexToInt(char hex)
{
    if ((hex >= '0') && (hex <= '9')) return hex - '0';
    else if ((hex >= 'a') && (hex <= 'f')) return hex - 'a' + 10;
    else if ((hex >= 'A') && (hex <= 'F')) return hex - 'A' + 10;
    else return 0;
}

// Load font data for further use
// NOTE: Requires BDF font memory data
static GlyphInfo *LoadFontDataBDF(const unsigned char *fileData, int dataSize, const int *codepoints, int codepointCount, int *outFontSize)
{
    #define MAX_BUFFER_SIZE 256

    char buffer[MAX_BUFFER_SIZE] = { 0 };

    GlyphInfo *glyphs = NULL;
    GlyphInfo *outGlyphPtr = NULL;  // Pointer to output glyph info (NULL if not set)
    bool internalCodepoints = false;

    int totalReadBytes = 0;         // Data bytes read (total)
    int readBytes = 0;              // Data bytes read (line)
    int readVars = 0;               // Variables filled by sscanf()

    const char *fileText = (const char *)fileData;
    const char *fileTextPtr = fileText;

    bool fontMalformed = false;     // Is the font malformed
    bool fontStarted = false;       // Has font started (STARTFONT)
    int fontBBw = 0;                // Font base character bounding box width
    int fontBBh = 0;                // Font base character bounding box height
    int fontBBxoff0 = 0;            // Font base character bounding box X0 offset
    int fontBByoff0 = 0;            // Font base character bounding box Y0 offset
    int fontAscent = 0;             // Font ascent

    bool charStarted = false;       // Has character started (STARTCHAR)
    bool charBitmapStarted = false; // Has bitmap data started (BITMAP)
    int charBitmapNextRow = 0;      // Y position for the next row of bitmap data
    int charEncoding = -1;          // The unicode value of the character (-1 if not set)
    int charBBw = 0;                // Character bounding box width
    int charBBh = 0;                // Character bounding box height
    int charBBxoff0 = 0;            // Character bounding box X0 offset
    int charBByoff0 = 0;            // Character bounding box Y0 offset
    int charDWidthX = 0;            // Character advance X
    int charDWidthY = 0;            // Character advance Y (unused)

    if (fileData == NULL) return glyphs;

    // In case no chars count provided, default to 95
    codepointCount = (codepointCount > 0)? codepointCount : 95;
    int *requiredCodepoints = (int *)RL_CALLOC(codepointCount, sizeof(int));

    if (codepoints == NULL)
    {
        // Fill internal codepoints array in case not provided externally
        // NOTE: By default, filling glyph count consecutively, starting at 32 (Space)
        for (int i = 0; i < codepointCount; i++) requiredCodepoints[i] = i + 32;
        internalCodepoints = true;
    }
    else
    {
        for (int i = 0; i < codepointCount; i++) requiredCodepoints[i] = codepoints[i];
    }

    glyphs = (GlyphInfo *)RL_CALLOC(codepointCount, sizeof(GlyphInfo));

    while (totalReadBytes <= dataSize)
    {
        readBytes = GetLine(fileTextPtr, buffer, MAX_BUFFER_SIZE);
        totalReadBytes += (readBytes + 1);
        fileTextPtr += (readBytes + 1);

        // Line: COMMENT
        if (strstr(buffer, "COMMENT") != NULL) continue; // Ignore line

        if (charStarted)
        {
            // Line: ENDCHAR
            if (strstr(buffer, "ENDCHAR") != NULL)
            {
                charStarted = false;
                continue;
            }

            if (charBitmapStarted)
            {
                if (outGlyphPtr != NULL)
                {
                    int pixelY = charBitmapNextRow++;

                    if (pixelY >= outGlyphPtr->image.height) break;

                    for (int x = 0; x < readBytes; x++)
                    {
                        unsigned char byte = HexToInt(buffer[x]);

                        for (int bitX = 0; bitX < 4; bitX++)
                        {
                            int pixelX = ((x*4) + bitX);

                            if (pixelX >= outGlyphPtr->image.width) break;

                            if ((byte & (8 >> bitX)) > 0) ((unsigned char *)outGlyphPtr->image.data)[(pixelY*outGlyphPtr->image.width) + pixelX] = 255;
                        }
                    }
                }
                continue;
            }

            // Line: ENCODING
            if (strstr(buffer, "ENCODING") != NULL)
            {
                readVars = sscanf(buffer, "ENCODING %i", &charEncoding);
                continue;
            }

            // Line: BBX
            if (strstr(buffer, "BBX") != NULL)
            {
                readVars = sscanf(buffer, "BBX %i %i %i %i", &charBBw, &charBBh, &charBBxoff0, &charBByoff0);
                continue;
            }

            // Line: DWIDTH
            if (strstr(buffer, "DWIDTH") != NULL)
            {
                readVars = sscanf(buffer, "DWIDTH %i %i", &charDWidthX, &charDWidthY);
                continue;
            }

            // Line: BITMAP
            if (strstr(buffer, "BITMAP") != NULL)
            {
                // Search for glyph index in codepoints
                outGlyphPtr = NULL;

                for (int index = 0; index < codepointCount; index++)
                {
                    if (requiredCodepoints[index] == charEncoding)
                    {
                        outGlyphPtr = &glyphs[index];
                        break;
                    }
                }

                // Init glyph info
                if (outGlyphPtr != NULL)
                {
                    outGlyphPtr->value = charEncoding;
                    // BBX offsets place the glyph bitmap relative to the pen position on the baseline,
                    // raylib offsets are measured from the top of the line, fontAscent above the baseline
                    outGlyphPtr->offsetX = charBBxoff0;
                    outGlyphPtr->offsetY = fontAscent - (charBBh + charBByoff0);
                    outGlyphPtr->advanceX = charDWidthX;

                    outGlyphPtr->image.data = RL_CALLOC(charBBw*charBBh, 1);
                    outGlyphPtr->image.width = charBBw;
                    outGlyphPtr->image.height = charBBh;
                    outGlyphPtr->image.mipmaps = 1;
                    outGlyphPtr->image.format = PIXELFORMAT_UNCOMPRESSED_GRAYSCALE;
                }

                charBitmapStarted = true;
                charBitmapNextRow = 0;

                continue;
            }
        }
        else if (fontStarted)
        {
            // Line: ENDFONT
            if (strstr(buffer, "ENDFONT") != NULL)
            {
                fontStarted = false;
                break;
            }

            // Line: SIZE
            if (strstr(buffer, "SIZE") != NULL)
            {
                if (outFontSize != NULL) readVars = sscanf(buffer, "SIZE %i", outFontSize);
                continue;
            }

            // PIXEL_SIZE
            if (strstr(buffer, "PIXEL_SIZE") != NULL)
            {
                if (outFontSize != NULL) readVars = sscanf(buffer, "PIXEL_SIZE %i", outFontSize);
                continue;
            }

            // FONTBOUNDINGBOX
            if (strstr(buffer, "FONTBOUNDINGBOX") != NULL)
            {
                readVars = sscanf(buffer, "FONTBOUNDINGBOX %i %i %i %i", &fontBBw, &fontBBh, &fontBBxoff0, &fontBByoff0);
                fontAscent = fontBBh + fontBByoff0; // Default if FONT_ASCENT property is not provided
                continue;
            }

            // FONT_ASCENT
            if (strstr(buffer, "FONT_ASCENT") != NULL)
            {
                readVars = sscanf(buffer, "FONT_ASCENT %i", &fontAscent);
                continue;
            }

            // STARTCHAR
            if (strstr(buffer, "STARTCHAR") != NULL)
            {
                charStarted = true;
                charEncoding = -1;
                outGlyphPtr = NULL;
                charBBw = 0;
                charBBh = 0;
                charBBxoff0 = 0;
                charBByoff0 = 0;
                charDWidthX = 0;
                charDWidthY = 0;
                outGlyphPtr = NULL;
                charBitmapStarted = false;
                charBitmapNextRow = 0;
                continue;
            }
        }
        else
        {
            // STARTFONT
            if (strstr(buffer, "STARTFONT") != NULL)
            {
                if (fontStarted)
                {
                    fontMalformed = true;
                    break;
                }
                else
                {
                    fontStarted = true;
                    continue;
                }
            }
        }
    }

    RL_FREE(requiredCodepoints);

    if (fontMalformed)
    {
        RL_FREE(glyphs);
        glyphs = NULL;
    }

    return glyphs;
}
#endif      // SUPPORT_FILEFORMAT_BDF

#endif      // SUPPORT_MODULE_RTEXT

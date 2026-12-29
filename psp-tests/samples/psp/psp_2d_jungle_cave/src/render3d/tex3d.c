#include "cave.h"
#include "tex3d.h"
#include "model3d.h"
#include "hal/hal3d.h"

#if CAVE_RENDER3D

/* Shared 64x64 material atlas: 8 tiles of 16x16 (4 per row) with subtle near-white
 * pixel-art detail so vertex colours/palette stay unchanged. Mirrors the existing
 * cave palette: cobbled stone, rock cracks, wood grain, riveted metal, woven cloth,
 * hot flame streaks, skin/beard mottle and dark leather. */
static int r3d_texel(int mat, int x, int y)
{
    unsigned int h = hash32((unsigned)(x*131 + y*977 + mat*7919 + 17));
    int v;
    switch (mat)
    {
        case R3D_MAT_ROCK:
        {
            int row = (y >= 8)? 1 : 0;
            int mortar = ((y & 7) == 0) || (row? (x == 8) : (x == 0));
            if (mortar) v = 196 + (int)(h % 12u);
            else
            {
                v = 232 + (int)(h % 16u);
                if (((y & 7) == 1) || (row? (x == 9) : (x == 1))) v += 6;
                if (((y & 7) == 7) || (x == 7) || (row && (x == 15))) v -= 9;
            }
            break;
        }
        case R3D_MAT_CLIFF:
        {
            v = 212 + (int)(h % 20u);
            if (((x*3 + y*5) % 11) == 0) v -= 24;
            if (((x + y*2) % 13) == 0) v -= 18;
            if (((x + y) % 7) == 0) v += 6;
            break;
        }
        case R3D_MAT_WOOD:
        {
            v = 222 + (int)(h % 16u);
            if ((y & 3) == 0) v -= 24;
            else if ((y & 3) == 2) v -= 8;
            if ((h % 37u) == 0) v -= 26;
            break;
        }
        case R3D_MAT_METAL:
        {
            v = 232 + (int)(h % 14u);
            if ((x % 6) == 0) v -= 16;
            else if ((x % 6) == 1) v += 6;
            if ((y == 2 || y == 13) && (((x % 5) == 2) || ((x % 5) == 4))) v -= 30;
            if (y == 0 || y == 15) v -= 18;
            break;
        }
        case R3D_MAT_CLOTH:
        {
            v = 224 + (int)(h % 16u);
            v += (((x + y) & 1) == 0)? 6 : -6;
            if ((x % 4) == 0 || (y % 4) == 0) v -= 12;
            break;
        }
        case R3D_MAT_FLAME:
        {
            v = 240 + (int)(h % 14u);
            int core = (x + (y / 3)) % 5;
            if (core == 0) v = 255;
            else if (core == 1) v -= 10;
            if ((h & 15u) == 0u) v -= 8;
            break;
        }
        case R3D_MAT_SKIN:
        {
            v = 244 + (int)(h % 10u);
            if ((h & 31u) == 0u) v -= 10;
            break;
        }
        default: /* R3D_MAT_DARK: leather / felt / pack */
        {
            v = 214 + (int)(h % 18u);
            if (((x % 5) == 0) && ((y % 3) == 0)) v -= 22;
            if ((y % 6) == 0) v -= 12;
            break;
        }
    }
    if (v < 140) v = 140;
    if (v > 255) v = 255;
    return v;
}

int r3d_make_title_texture(void)
{
    enum { TW = 64, TH = 64 };
    static unsigned char px[TW*TH*4];
    for (int mat = 0; mat < 8; mat++)
    {
        int ox = (mat & 3)*16;
        int oy = (mat >> 2)*16;
        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 16; x++)
            {
                int v = r3d_texel(mat, x, y);
                int i = ((oy + y)*TW + (ox + x))*4;
                px[i + 0] = (unsigned char)v;
                px[i + 1] = (unsigned char)v;
                px[i + 2] = (unsigned char)((v < 250)? (v + 2) : v);
                px[i + 3] = 255;
            }
        }
    }
    return hal3d_texture_create(TW, TH, px, 1);
}

#endif /* CAVE_RENDER3D */

/*
 * upload_split - P10-S42 T1: where a texture upload's time goes, phase by phase.
 *
 * Replicates the driver's two loops for a 256x256 8888 texture:
 *   decode   per-texel RGBA read + pack into the shadow (a 4-byte copy here)
 *   swizzle  8-row bands -> 16-byte block memcpys into EDRAM
 *   wb       one sceKernelDcacheWritebackRange over the image
 *   flat     the same bytes as one contiguous EDRAM memcpy, for the floor
 *
 * It is a copy of the driver's loops, so it bounds them from below: the driver's
 * per-texel readSourceRGBA/packRGBA calls are what the difference is.
 */
#include <pspkernel.h>
#include <pspgu.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

PSP_MODULE_INFO("upload_split", 0, 1, 1);

#define W 256
#define H 256
#define BPP 4
#define BYTES (W*H*BPP)

static unsigned char src[BYTES]  __attribute__((aligned(64)));
static unsigned char shad[BYTES] __attribute__((aligned(64)));
static unsigned char *edram = (unsigned char *)0x44000000 + 0x180000;   /* past 3 fb + depth */

static int cmpu(const void *a, const void *b)
{ unsigned x = *(const unsigned *)a, y = *(const unsigned *)b; return (x > y) - (x < y); }
static unsigned med(unsigned *t, int n) { qsort(t, n, 4, cmpu); return t[n/2]; }

/* A: the driver's per-texel decode into the shadow (8888 -> 8888 here) */
static unsigned phase_decode(void)
{
    unsigned a = sceKernelGetSystemTimeLow();
    for (int i = 0; i < W*H; i++) memcpy(shad + i*4, src + i*4, 4);
    unsigned b = sceKernelGetSystemTimeLow();
    return b - a;
}

/* B: the driver's banded swizzle copy shadow -> EDRAM (tbw = 256, 8-row bands, 16-byte blocks) */
static unsigned phase_swizzle(void)
{
    unsigned widthBytes = W*BPP, texelsPerBlock = 16/BPP, bandRow = widthBytes;
    unsigned copyW = W, copyH = H;
    unsigned char band[8*512*4];
    unsigned a = sceKernelGetSystemTimeLow();

    for (unsigned by = 0; by < copyH; by += 8)
    {
        unsigned rows = (copyH - by > 8)? 8 : copyH - by;
        for (unsigned cx = 0; cx < copyW; cx += 512)
        {
            unsigned chunk = (copyW - cx > 512)? 512 : copyW - cx;
            unsigned chunkRow = chunk*BPP;
            for (unsigned row = 0; row < rows; row++)
                memcpy(band + row*chunkRow, shad + (size_t)(by + row)*bandRow + cx*BPP, chunkRow);
            for (unsigned bx = 0; bx < chunk; bx += texelsPerBlock)
            {
                unsigned block = (by/8)*(widthBytes/16) + (cx + bx)/texelsPerBlock;
                for (unsigned row = 0; row < rows; row++)
                    memcpy(edram + (size_t)block*128 + row*16, band + row*chunkRow + bx*BPP, 16);
            }
        }
    }
    unsigned b = sceKernelGetSystemTimeLow();
    return b - a;
}

/* C: the final writeback over the whole image */
static unsigned phase_wb(void)
{
    unsigned a = sceKernelGetSystemTimeLow();
    sceKernelDcacheWritebackRange(edram, BYTES);
    unsigned b = sceKernelGetSystemTimeLow();
    return b - a;
}

/* D: one contiguous uncached copy of the same bytes */
static unsigned phase_flat(void)
{
    unsigned a = sceKernelGetSystemTimeLow();
    memcpy(edram, shad, BYTES);
    unsigned b = sceKernelGetSystemTimeLow();
    return b - a;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    for (int i = 0; i < BYTES; i++) src[i] = (unsigned char)i;

    unsigned d[30], s[30], w[30], f[30];
    for (int i = 0; i < 30; i++)
    {
        d[i] = phase_decode();
        s[i] = phase_swizzle();
        w[i] = phase_wb();
        f[i] = phase_flat();
    }

    printf("SPLIT 256x256 8888: decode=%u swizzle=%u wb=%u flatmemcpy=%u us (median)\n",
           med(d,30), med(s,30), med(w,30), med(f,30));
    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

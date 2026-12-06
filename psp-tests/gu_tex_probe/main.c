/*
 * gu_tex_probe - P10-S40 T2 (WORK IN PROGRESS): texture fetch cost by format, raw GU.
 *
 * State 2026-12-06: all four arms draw (GE 68-75 us, solid control 34 us) but the
 * 2D quad covers ~970 of 130,560 pixels, so the numbers are not fetch cost yet.
 * The 2D textured vertex layout is the open problem; ge_probe's 32x32 GU_SPRITES
 * path is the known-good reference to copy verbatim.
 *
 * One 256x256 texture filled with the same gradient, quantised to 8888, 5650
 * and T8+CLUT, swizzled on the CPU with pspGL's block formula, uploaded to
 * EDRAM once, then drawn as one full-screen 2D quad (4x4 UV repeat) so the
 * measurement is texture fetch, not vertex work.
 *
 * GE time is serial-replay (GU_SEND -> sceGeListEnQueue -> sceGeListSync).
 * A pixel diff against the 8888 arm reports the quantisation cost.
 */
#include <pspkernel.h>
#include <pspgu.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

PSP_MODULE_INFO("gu_tex_probe", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define TEX_W 256
#define TEX_H 256
#define FB_W  512
#define SCR_W 480
#define SCR_H 272
#define FB_BYTES (FB_W * SCR_H * 2)
#define TEX_VRAM_OFF 0x00100000u     /* 1 MiB: above 3 framebuffers, inside 2 MiB */

#define SAMPLES 40
#define ARMS 4
#define LIST_WORDS 4096

static unsigned int list[LIST_WORDS] __attribute__((aligned(16)));

static unsigned char src_rgba[TEX_W * TEX_H * 4] __attribute__((aligned(64)));
static unsigned char swz_buf[TEX_W * TEX_H * 4] __attribute__((aligned(64)));
static unsigned int clut[256] __attribute__((aligned(64)));

static unsigned short shot[ARMS][SCR_W * SCR_H] __attribute__((aligned(64)));
static unsigned int ge_us[ARMS][SAMPLES];
static int counts[ARMS];

/* 2D textured quad in ge_probe's working layout: uv f32 x2, colour u32, xyz f32. */
typedef struct { float u, v; unsigned int color; float x, y, z; } TexV2;
static TexV2 quad[6] __attribute__((aligned(64)));

static unsigned swizzle_off(unsigned offset, unsigned log2_w)
{
    unsigned fixed = offset & ((~7u << log2_w) | 0xfu);
    unsigned w_mask = (1u << log2_w) - 1;
    unsigned bx = offset & w_mask & ~0xfu;
    unsigned my = offset & (7u << log2_w);
    return fixed | (bx << 3) | (my >> (log2_w - 4));
}

static unsigned log2u(unsigned v)
{
    unsigned l = 0;
    while (v > 1) { v >>= 1; l++; }
    return l;
}

static void fill_source(void)
{
    for (int y = 0; y < TEX_H; y++)
    {
        for (int x = 0; x < TEX_W; x++)
        {
            unsigned char *p = &src_rgba[(y*TEX_W + x) * 4];
            p[0] = (unsigned char)(x & 0xFF);
            p[1] = (unsigned char)(y & 0xFF);
            p[2] = (unsigned char)((x ^ y) & 0xFF);
            p[3] = 255;
        }
    }
}

/* Swizzle from src_rgba (4 B/px) to dst for the target format. */
static unsigned cook(int arm, unsigned char *dst)
{
    unsigned pixsize = (arm == 0)? 4 : (arm == 1)? 2 : 1;
    unsigned bytewidth = TEX_W * pixsize;
    unsigned log2_w = log2u(bytewidth);
    unsigned bytes = bytewidth * TEX_H;

    memset(dst, 0, bytes);

    if (arm == 0)
    {
        unsigned off = 0;
        for (unsigned y = 0; y < TEX_H; y++)
        {
            for (unsigned xb = 0; xb < bytewidth; xb += 16, off += 16)
            {
                memcpy(dst + swizzle_off(off, log2_w), &src_rgba[y*TEX_W*4 + xb], 16);
            }
        }
    }
    else if (arm == 1)
    {
        unsigned off = 0;
        for (unsigned y = 0; y < TEX_H; y++)
        {
            for (unsigned xb = 0; xb < bytewidth; xb += 16, off += 16)
            {
                unsigned short tmp[8];
                for (unsigned i = 0; i < 8; i++)
                {
                    unsigned char *p = &src_rgba[((y*TEX_W + xb/2 + i) * 4)];
                    tmp[i] = (unsigned short)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
                }
                memcpy(dst + swizzle_off(off, log2_w), tmp, 16);
            }
        }
    }
    else
    {
        unsigned off = 0;
        for (unsigned y = 0; y < TEX_H; y++)
        {
            for (unsigned xb = 0; xb < bytewidth; xb += 16, off += 16)
            {
                unsigned char tmp[16];
                for (unsigned i = 0; i < 16; i++)
                {
                    unsigned char *p = &src_rgba[((y*TEX_W + xb + i) * 4)];
                    tmp[i] = (unsigned char)(((p[0] >> 5) << 5) | ((p[1] >> 5) << 2) | (p[2] >> 6));
                }
                memcpy(dst + swizzle_off(off, log2_w), tmp, 16);
            }
        }
    }

    return bytes;
}

static void cook_palette(void)
{
    for (int i = 0; i < 256; i++)
    {
        unsigned r = ((i >> 5) & 7) * 255 / 7;
        unsigned g = ((i >> 2) & 7) * 255 / 7;
        unsigned b = (i & 3) * 255 / 3;
        clut[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
}

static void make_quad(void)
{
    const float xs[6] = { 0, SCR_W, SCR_W, 0, SCR_W, 0 };
    const float ys[6] = { 0, 0, SCR_H, 0, SCR_H, SCR_H };
    const float us[6] = { 0, 3, 3, 0, 3, 0 };
    const float vs[6] = { 0, 0, 3, 0, 3, 3 };

    for (int v = 0; v < 6; v++)
    {
        quad[v].u = us[v]; quad[v].v = vs[v];
        quad[v].color = 0xFFFFFFFFu;
        quad[v].x = xs[v]; quad[v].y = ys[v]; quad[v].z = 0.0f;
    }
    sceKernelDcacheWritebackRange(quad, sizeof(quad));
    sceKernelDcacheWritebackRange(clut, sizeof(clut));
}

static unsigned build_arm(int arm)
{
    unsigned char *vram = (unsigned char *)sceGeEdramGetAddr();
    void *tex = vram + TEX_VRAM_OFF;

    sceGuStart(GU_SEND, list);

    sceGuDisable(GU_LIGHTING);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);

    if (arm == 3)
    {
        /* control: same 2D quad, no texture, vertex colour */
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_SPRITES,
                       GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       2, NULL, quad);
        return (unsigned)sceGuFinish();
    }

    sceGuEnable(GU_TEXTURE_2D);

    if (arm == 0)
    {
        sceGuTexMode(GU_PSM_8888, 0, 0, GU_TRUE);
        sceGuTexImage(0, TEX_W, TEX_H, TEX_W, tex);
    }
    else if (arm == 1)
    {
        sceGuTexMode(GU_PSM_5650, 0, 0, GU_TRUE);
        sceGuTexImage(0, TEX_W, TEX_H, TEX_W, tex);
    }
    else
    {
        sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
        sceGuClutLoad(32, clut);
        sceGuTexMode(GU_PSM_T8, 0, 0, GU_TRUE);
        sceGuTexImage(0, TEX_W, TEX_H, TEX_W, tex);
    }

    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    // CPU-written EDRAM is not visible to the GE's texture cache until this.
    sceGuTexFlush();
    sceGuTexSync();

    sceGuDrawArray(GU_SPRITES,
                   GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                   2, NULL, quad);

    return (unsigned)sceGuFinish();
}

static void send_and_wait(unsigned int bytes)
{
    PspGeListArgs args;
    memset(&args, 0, sizeof(args));
    args.size = sizeof(args);

    sceKernelDcacheWritebackRange(list, bytes);
    int id = sceGeListEnQueue(list, NULL, -1, &args);
    if (id >= 0)
    {
        sceGeListSync(id, PSP_GE_LIST_DONE);
        sceGeListDeQueue(id);
    }
}

static void read_back(int arm)
{
    const unsigned short *vram = (const unsigned short *)0x44000000;
    for (int y = 0; y < SCR_H; y++)
    {
        memcpy(&shot[arm][y * SCR_W], &vram[y * FB_W], SCR_W * 2);
    }
}

static int pixel_diff(int a, int b)
{
    int maxdiff = 0;
    for (int i = 0; i < SCR_W * SCR_H; i++)
    {
        int r0 = (shot[a][i] & 0x1F) << 3, g0 = ((shot[a][i] >> 5) & 0x3F) << 2, b0 = ((shot[a][i] >> 11) & 0x1F) << 3;
        int r1 = (shot[b][i] & 0x1F) << 3, g1 = ((shot[b][i] >> 5) & 0x3F) << 2, b1 = ((shot[b][i] >> 11) & 0x1F) << 3;
        int d = abs(r0 - r1);
        if (abs(g0 - g1) > d) d = abs(g0 - g1);
        if (abs(b0 - b1) > d) d = abs(b0 - b1);
        if (d > maxdiff) maxdiff = d;
    }
    return maxdiff;
}

static int cmp_u32(const void *a, const void *b)
{
    unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
    return (x < y) ? -1 : (x > y);
}

int main(void)
{
    static const char *names[ARMS] = { "8888", "5650", "T8+clut", "solid" };
    static const unsigned int psms[ARMS] = { GU_PSM_8888, GU_PSM_5650, GU_PSM_T8, 0 };
    unsigned char *vram = (unsigned char *)sceGeEdramGetAddr();

    setvbuf(stdout, NULL, _IONBF, 0);

    fill_source();
    make_quad();
    cook_palette();

    for (int a = 0; a < ARMS; a++)
    {
        unsigned bytes = cook(a, swz_buf);
        memcpy(vram + TEX_VRAM_OFF, swz_buf, bytes);
        cook(a, swz_buf);          /* re-cook after the copy for the next arm's size check */
    }

    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_5650, (void *)0, FB_W);
    sceGuDispBuffer(SCR_W, SCR_H, (void *)(FB_BYTES), FB_W);
    sceGuDepthBuffer((void *)(2 * FB_BYTES), FB_W);
    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    printf("GU_TEX %dx%d arms=3 samples=%d\n", TEX_W, TEX_H, SAMPLES);

    for (int rep = 0; rep < SAMPLES; rep++)
    {
        for (int a = 0; a < ARMS; a++)
        {
            if (a < 3)
            {
                unsigned bytes = cook(a, swz_buf);
                memcpy(vram + TEX_VRAM_OFF, swz_buf, bytes);
            }

            unsigned t0 = sceKernelGetSystemTimeLow();
            unsigned list_bytes = build_arm(a);
            send_and_wait(list_bytes);
            unsigned t1 = sceKernelGetSystemTimeLow();

            if (counts[a] < SAMPLES) { ge_us[a][counts[a]] = t1 - t0; counts[a]++; }
        }
    }

    for (int a = 0; a < ARMS; a++)
    {
        if (a < 3)
        {
            unsigned bytes = cook(a, swz_buf);
            memcpy(vram + TEX_VRAM_OFF, swz_buf, bytes);
        }
        send_and_wait(build_arm(a));
        read_back(a);
    }

    for (int a = 0; a < ARMS; a++)
    {
        qsort(ge_us[a], counts[a], sizeof(unsigned int), cmp_u32);
        unsigned long long sum = 0;
        for (int i = 0; i < counts[a]; i++) sum += ge_us[a][i];
        int nonbg = 0;
        for (int i = 0; i < SCR_W * SCR_H; i++) if (shot[a][i]) nonbg++;
        printf("arm=%s psm=0x%x ge_p50=%u ge_min=%u ge_mean=%llu nonbg=%d diff_vs_8888=%d\n",
               names[a], psms[a], ge_us[a][counts[a]/2], ge_us[a][0],
               (unsigned long long)(sum/counts[a]), nonbg, (a == 0)? 0 : pixel_diff(0, a));
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

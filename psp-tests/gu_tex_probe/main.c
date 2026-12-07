/*
 * gu_tex_probe - P10-S40 T2: texture fetch cost by format, raw GU.
 *
 * One full-screen 2D sprite (two vertices, UV in texels) from a 256x256 texture
 * cooked per format, swizzled on the CPU with pspGL's 16-byte block formula.
 * Measured 2026-12-06: 8888 15,760 us, 5650 8,237 us, T8+CLUT 973 us, no-texture
 * floor 41 us. A solid arm catches a broken draw (non-background pixel count).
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

static unsigned cook(int arm, unsigned char *dst)
{
    unsigned pixsize = (arm == 0)? 4 : (arm == 1)? 2 : 1;
    unsigned bytewidth = TEX_W * pixsize;
    unsigned log2_w = log2u(bytewidth);
    unsigned bytes = bytewidth * TEX_H;

    memset(dst, 0, bytes);

    for (unsigned y = 0; y < TEX_H; y++)
    {
        for (unsigned xb = 0; xb < bytewidth; xb += 16)
        {
            unsigned char chunk[16];
            unsigned texels = 16 / pixsize;

            for (unsigned i = 0; i < texels; i++)
            {
                unsigned tx = xb / pixsize + i;
                const unsigned char *p = &src_rgba[(y*TEX_W + tx) * 4];

                if (arm == 0) { chunk[i*4+0]=p[0]; chunk[i*4+1]=p[1]; chunk[i*4+2]=p[2]; chunk[i*4+3]=p[3]; }
                else if (arm == 1)
                {
                    unsigned short v = (unsigned short)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
                    chunk[i*2] = (unsigned char)(v & 0xFF); chunk[i*2+1] = (unsigned char)(v >> 8);
                }
                else chunk[i] = (unsigned char)(((p[0] >> 5) << 5) | ((p[1] >> 5) << 2) | (p[2] >> 6));
            }

            memcpy(dst + swizzle_off(y*bytewidth + xb, log2_w), chunk, 16);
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
    /* ge_probe's sprite form: two vertices, UV in texels, absolute corners. */
    quad[0] = (TexV2){ 0.0f, 0.0f, 0xFFFFFFFFu, 0.0f, 0.0f, 0.0f };
    quad[1] = (TexV2){ (float)(TEX_W * 3), (float)(TEX_H * 3), 0xFFFFFFFFu,
                       (float)SCR_W, (float)SCR_H, 0.0f };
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

    /* T3 chain addressing: 64x64 T8, 7 levels, each level a distinct palette colour.
       Minified 4x -> which level is sampled; magnified 4x -> level 0 must be red.
       Arm A: per-level TexImage. Arm B: one base TexImage like the references. */
    {
        static unsigned char chain[7][4096] __attribute__((aligned(64)));
        unsigned int offs[7];
        unsigned char *vram2 = (unsigned char *)sceGeEdramGetAddr();
        unsigned int base = TEX_VRAM_OFF;
        unsigned int at = 0;

        /* palette: index 0 black, 1 red, 2 green, 3 blue, 4 yellow, 5 cyan, 6 magenta, 7 white */
        unsigned int pal8[8] = { 0xFF000000u, 0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u,
                                 0xFF00FFFFu, 0xFFFFFF00u, 0xFFFF00FFu, 0xFFFFFFFFu };
        memcpy(clut, pal8, sizeof(pal8));

        for (int lv = 0; lv < 7; lv++)
        {
            int w = 64 >> lv; if (w < 1) w = 1;
            unsigned char *q = chain[lv];
            memset(q, (unsigned char)(lv + 1), 4096);
            for (int y = 0; y < 64; y += w)
            {
                for (int x = 0; x < 64; x += w)
                {
                    if (w < 16)
                    {
                        /* linear, as the cooker stores small levels */
                        for (int yy = 0; yy < w; yy++)
                            for (int xx = 0; xx < w; xx++)
                                q[(y+yy)*64 + x+xx] = (unsigned char)(lv + 1);
                    }
                }
            }
            if (w >= 16)
            {
                unsigned char tmp[4096];
                memcpy(tmp, chain[lv], sizeof(tmp));
                unsigned log2w = 0; unsigned t = (unsigned)w; while (t > 1) { t >>= 1; log2w++; }
                for (int y = 0; y < 64/w; y++)
                {
                    const unsigned char *row = tmp + y*w;
                    for (int xb = 0; xb < w; xb += 16)
                    {
                        unsigned fixed = (unsigned)(y*w + xb) & ((~7 << log2w) | 0xF);
                        unsigned wm = (1u << log2w) - 1;
                        unsigned bx = (unsigned)(y*w + xb) & wm & ~0xF;
                        unsigned my = (unsigned)(y*w + xb) & (7 << log2w);
                        memcpy(q + (fixed | (bx << 3) | (my >> (log2w - 4))), row + xb, 16);
                    }
                }
            }
            {
                int sz = w*w; if (sz < 16) sz = 16; sz = (sz + 15) & ~15;
                offs[lv] = at;
                memcpy(vram2 + base + at, chain[lv], sz);
                at += (unsigned)sz;
            }
        }

        int arms2[2] = { 0, 1 };
        for (int ai = 0; ai < 2; ai++)
        {
            printf("mip arm=%s start\n", arms2[ai] ? "single-base" : "per-level");

            sceGuStart(GU_SEND, list);
            sceGuDisable(GU_LIGHTING);
            sceGuDisable(GU_BLEND);
            sceGuDisable(GU_DEPTH_TEST);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuClearColor(0xFF000000u);
            sceGuClear(GU_COLOR_BUFFER_BIT);
            sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0);
            sceGuClutLoad(1, clut);
            sceGuTexMode(GU_PSM_T8, 6, 0, GU_TRUE);
            if (arms2[ai])
            {
                sceGuTexImage(0, 64, 64, 64, vram2 + base);
            }
            else
            {
                int lw = 64;
                for (int lv = 0; lv < 7; lv++)
                {
                    sceGuTexImage(lv, lw, lw, lw, vram2 + base + offs[lv]);
                    lw = (lw > 1)? lw/2 : 1;
                }
            }
            sceGuTexFilter(GU_LINEAR_MIPMAP_LINEAR, GU_LINEAR);
            sceGuTexWrap(GU_CLAMP, GU_CLAMP);
            sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
            {
                static TexV2 mq[4] __attribute__((aligned(64)));
                mq[0] = (TexV2){ 0,  0,  0xFFFFFFFFu, 40, 40, 0 };
                mq[1] = (TexV2){ 64, 64, 0xFFFFFFFFu, 56, 56, 0 };     /* 4x minified */
                mq[2] = (TexV2){ 0,  0,  0xFFFFFFFFu, 100, 100, 0 };
                mq[3] = (TexV2){ 64, 64, 0xFFFFFFFFu, 300, 300, 0 };   /* 4x magnified */
                sceKernelDcacheWritebackRange(mq, sizeof(mq));
                sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, NULL, mq);
                sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, NULL, mq + 2);
            }
            {
                unsigned int bytes = (unsigned int)sceGuFinish();
                send_and_wait(bytes);
            }
            read_back(0);

            {
                unsigned short mini = shot[0][48*SCR_W + 48];
                unsigned short mag  = shot[0][200*SCR_W + 200];
                printf("mip arm=%s mini=%04x mag=%04x\n", arms2[ai] ? "single-base" : "per-level", mini, mag);
            }
        }
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

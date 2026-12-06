/*
 * normal8_gu - P10-S34: the GE's cost of a 20-byte vertex with an 8-bit normal,
 * measured without raylib.
 *
 * One height-field mesh (40x40 quads, 3,200 triangles, 9,600 vertices) is built
 * twice with identical world-space data:
 *
 *   f32: uv 8 B @0, normal f32x3 12 B @8, position s16x3 6 B @20, stride 28
 *   s8 : uv 8 B @0, normal s8x3  4 B @8, position s16x3 6 B @12, stride 20
 *
 * Both draw through sceGuDrawArray, alternating arm every frame, with a sync so
 * the GE time is in the measurement rather than hidden behind the swap. The
 * world matrix carries Scale(1/K) so the quantised positions land in world
 * units; the GE's normal transform is the WORLD matrix and the lighting dots
 * are divided by |N|, so the uniform scale cancels for both arms.
 *
 * Output: per-arm build/sync p50 and min over 280 frames each, then a pixel
 * diff between the two arms' settled frames (565 expanded to 8-bit channels).
 */
#include <pspkernel.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("normal8_gu", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define BUF_WIDTH   512
#define SCR_WIDTH   480
#define SCR_HEIGHT  272
#define FB_BYTES    (BUF_WIDTH * SCR_HEIGHT * 2)

#define GRID        40
#define CELLS       (GRID * GRID)
#define TRIS        (CELLS * 2)
#define VERTS       (TRIS * 3)

#define FRAMES      600
#define WARMUP      40
#define LIST_WORDS  16384

static unsigned int list[LIST_WORDS] __attribute__((aligned(16)));

/* uv 8 + normal 12 + pos 6 + pad 2 */
static unsigned char mesh28[VERTS * 28] __attribute__((aligned(64)));
/* uv 8 + normal 4 + pos 6 + pad 2 */
static unsigned char mesh20[VERTS * 20] __attribute__((aligned(64)));

static unsigned char tiny[6 * 16] __attribute__((aligned(64)));   /* probe layout: n8 + f32 pos, stride 16 */
static unsigned short framebuffer[SCR_WIDTH * SCR_HEIGHT] __attribute__((aligned(64)));
static unsigned short reference[SCR_WIDTH * SCR_HEIGHT] __attribute__((aligned(64)));

static const float K = 32767.0f / 4.0f;         /* world half-extent 4.0 */
static const float invK = 4.0f / 32767.0f;

static unsigned int times_build[2][FRAMES];
static unsigned int times_sync[2][FRAMES];
static int counts[2];

static float height(float x, float y)
{
    return 0.35f * sinf(x * 1.3f) * cosf(y * 1.1f);
}

static void emit_vertex(int v, float x, float y)
{
    float z = height(x, y);
    float dzdx = 0.35f * 1.3f * cosf(x * 1.3f) * cosf(y * 1.1f);
    float dzdy = -0.35f * 1.1f * sinf(x * 1.3f) * sinf(y * 1.1f);
    float nx = -dzdx, ny = -dzdy, nz = 1.0f;
    float len = sqrtf(nx*nx + ny*ny + nz*nz);
    float u = (x + 4.0f) / 8.0f;
    float w = (y + 2.5f) / 5.0f;

    nx /= len; ny /= len; nz /= len;

    short px = (short)lrintf(x * K);
    short py = (short)lrintf(y * K);
    short pz = (short)lrintf(z * K);

    unsigned char *o = mesh28 + (size_t)v * 28;
    float *uv = (float *)(o + 0);
    float *n = (float *)(o + 8);
    short *p = (short *)(o + 20);
    uv[0] = u; uv[1] = w;
    n[0] = nx; n[1] = ny; n[2] = nz;
    p[0] = px; p[1] = py; p[2] = pz;

    o = mesh20 + (size_t)v * 20;
    uv = (float *)(o + 0);
    signed char *n8 = (signed char *)(o + 8);
    p = (short *)(o + 12);
    uv[0] = u; uv[1] = w;
    n8[0] = (signed char)lrintf(nx * 127.0f);
    n8[1] = (signed char)lrintf(ny * 127.0f);
    n8[2] = (signed char)lrintf(nz * 127.0f);
    p[0] = px; p[1] = py; p[2] = pz;
}

static void build_mesh(void)
{
    int v = 0;

    for (int j = 0; j < GRID; j++)
    {
        for (int i = 0; i < GRID; i++)
        {
            float x0 = -4.0f + 8.0f * (float)i / GRID;
            float x1 = -4.0f + 8.0f * (float)(i + 1) / GRID;
            float y0 = -2.5f + 5.0f * (float)j / GRID;
            float y1 = -2.5f + 5.0f * (float)(j + 1) / GRID;

            emit_vertex(v++, x0, y0);
            emit_vertex(v++, x1, y0);
            emit_vertex(v++, x1, y1);

            emit_vertex(v++, x0, y0);
            emit_vertex(v++, x1, y1);
            emit_vertex(v++, x0, y1);
        }
    }
}

static void apply_common(void)
{
    sceGuEnable(GU_LIGHTING);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_BLEND);
    sceGuDisable(GU_TEXTURE_2D);

    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE_AND_SPECULAR, &(ScePspFVector3){ -0.45f, 0.85f, 0.30f });
    sceGuLightColor(0, GU_DIFFUSE, 0xFFFFFFFF);
    sceGuLightColor(0, GU_AMBIENT, 0xFF202020);
    sceGuLightAtt(0, 0.0f, 0.0f, 0.0f);

    sceGuMaterial(GU_AMBIENT, 0xFF404040);
    sceGuMaterial(GU_DIFFUSE, 0xFFFFFFFF);
    sceGuMaterial(GU_SPECULAR, 0xFF000000);
    sceGuModelColor(0xFF000000, 0x00000000, 0xFFFFFFFF, 0x00000000);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(50.0f, (float)SCR_WIDTH / SCR_HEIGHT, 0.5f, 100.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumTranslate(&(ScePspFVector3){ 0.0f, 0.0f, -10.0f });

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumScale(&(ScePspFVector3){ invK, invK, invK });

    sceGumUpdateMatrix();
}

static void draw_arm(int arm)
{
    sceGuStart(GU_DIRECT, list);
    sceGuClearColor(0xFF102030);
    sceGuClear(GU_COLOR_BUFFER_BIT);

    apply_common();

    if (arm == 0)
    {
        unsigned int fmt = GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT;
        sceGuDrawArray(GU_TRIANGLES, fmt, VERTS, NULL, mesh28);
    }
    else
    {
        unsigned int fmt = GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_16BIT;
        sceGuDrawArray(GU_TRIANGLES, fmt, VERTS, NULL, mesh20);
    }

    sceGuFinish();
}

static int cmp_u32(const void *a, const void *b)
{
    unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
    return (x < y) ? -1 : (x > y);
}

static void read_back(void)
{
    const unsigned short *vram = (const unsigned short *)0x44000000;
    for (int y = 0; y < SCR_HEIGHT; y++)
    {
        memcpy(&framebuffer[y * SCR_WIDTH], &vram[y * BUF_WIDTH], SCR_WIDTH * 2);
    }
}

static unsigned int checksum(const unsigned short *fb)
{
    unsigned int h = 2166136261u;
    for (int i = 0; i < SCR_WIDTH * SCR_HEIGHT; i++)
    {
        h ^= fb[i];
        h *= 16777619u;
    }
    return h;
}

static void expand565(unsigned short c, int *r, int *g, int *b)
{
    *r = (c & 0x1F) << 3;
    *g = ((c >> 5) & 0x3F) << 2;
    *b = ((c >> 11) & 0x1F) << 3;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("boot\n");

    build_mesh();
    printf("mesh built\n");
    sceKernelDcacheWritebackRange(mesh28, sizeof(mesh28));
    sceKernelDcacheWritebackRange(mesh20, sizeof(mesh20));

    sceGuInit();
    printf("gu init\n");
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_5650, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void *)(FB_BYTES), BUF_WIDTH);
    sceGuDepthBuffer((void *)(2 * FB_BYTES), BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    printf("first list done\n");
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    printf("display on\n");

    printf("NORMAL8-GU verts=%d tris=%d fmt f32=0x%x s8=0x%x\n", VERTS, TRIS,
           GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT,
           GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_16BIT);

    for (int frame = 0; frame < FRAMES; frame++)
    {
        int arm = frame & 1;

        unsigned int t0 = sceKernelGetSystemTimeLow();
        draw_arm(arm);
        unsigned int t1 = sceKernelGetSystemTimeLow();
        sceGuSync(0, 0);
        unsigned int t2 = sceKernelGetSystemTimeLow();

        if (frame >= WARMUP && counts[arm] < FRAMES)
        {
            times_build[arm][counts[arm]] = t1 - t0;
            times_sync[arm][counts[arm]] = t2 - t1;
            counts[arm]++;
        }
    }

    for (int arm = 0; arm < 2; arm++)
    {
        int n = counts[arm];
        qsort(times_build[arm], n, sizeof(unsigned int), cmp_u32);
        qsort(times_sync[arm], n, sizeof(unsigned int), cmp_u32);

        unsigned long long sum_b = 0, sum_s = 0;
        for (int i = 0; i < n; i++) { sum_b += times_build[arm][i]; sum_s += times_sync[arm][i]; }

        printf("arm=%s n=%d build_p50=%u build_min=%u build_mean=%llu ge_p50=%u ge_min=%u ge_mean=%llu\n",
               arm ? "s8" : "f32", n,
               times_build[arm][n / 2], times_build[arm][0], (unsigned long long)(sum_b / n),
               times_sync[arm][n / 2], times_sync[arm][0], (unsigned long long)(sum_s / n));
    }

    /* Settled frames: f32 first, save; then s8, diff. */
    draw_arm(0);
    sceGuSync(0, 0);
    read_back();
    memcpy(reference, framebuffer, sizeof(reference));
    unsigned int hash_f32 = checksum(reference);

    draw_arm(1);
    sceGuSync(0, 0);
    read_back();
    unsigned int hash_s8 = checksum(framebuffer);

    {
        int maxdiff = 0;
        long long total = 0;
        int over2 = 0, differing = 0;

        for (int i = 0; i < SCR_WIDTH * SCR_HEIGHT; i++)
        {
            int r0, g0, b0, r1, g1, b1;
            expand565(reference[i], &r0, &g0, &b0);
            expand565(framebuffer[i], &r1, &g1, &b1);
            int d = abs(r0 - r1);
            if (abs(g0 - g1) > d) d = abs(g0 - g1);
            if (abs(b0 - b1) > d) d = abs(b0 - b1);
            if (d) differing++;
            if (d > 2) over2++;
            total += d;
            if (d > maxdiff) maxdiff = d;
        }

        printf("diff max=%d over2=%d differing=%d total=%lld hash_f32=%08x hash_s8=%08x\n",
               maxdiff, over2, differing, total, hash_f32, hash_s8);
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

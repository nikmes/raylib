/*
 * gu_bed - P10-S40 T0: the raw-GU measurement bed, no raylib.
 *
 * One app, an arm table, serial-replay GE timing and a pixel diff. The first two
 * arms are sprint 108's pair (20-byte s8 normals vs 28-byte f32) so the bed
 * self-tests against 1,495 / 1,184 us; later candidates (114 T1-T5) add rows to
 * the table and their buffers in make_arm_buffers().
 *
 * Timing follows psp-tests/ge_probe: build a GU_SEND list (CPU time around
 * sceGuStart/sceGuFinish), write it back, enqueue with sceGeListEnQueue and wait
 * with sceGeListSync(PSP_GE_LIST_DONE) so the CPU is idle while the GE runs.
 *
 * Output is CSV, one row per arm, plus a control-last row so a drift over the
 * run is visible (108 measured the same build 4 ms apart in two sessions).
 */
#include <pspkernel.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

PSP_MODULE_INFO("gu_bed", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#define BUF_WIDTH   512
#define SCR_WIDTH   480
#define SCR_HEIGHT  272
#define FB_BYTES    (BUF_WIDTH * SCR_HEIGHT * 2)

#define GRID        40
#define TRIS        (GRID * GRID * 2)
#define VERTS       (TRIS * 3)

#define SAMPLES     40
#define BLOCKS      2
#define LIST_WORDS  16384

static unsigned int sendList[LIST_WORDS] __attribute__((aligned(16)));

/* 108's two layouts: uv 8, normal 12/4, position 6, pad to 28/20. */
static unsigned char mesh28[VERTS * 28] __attribute__((aligned(64)));
static unsigned char mesh20[VERTS * 20] __attribute__((aligned(64)));

static unsigned short shot[2][SCR_WIDTH * SCR_HEIGHT] __attribute__((aligned(64)));

static unsigned int ge_us[3][BLOCKS * SAMPLES];
static unsigned int cpu_us[3][BLOCKS * SAMPLES];
static int sample_count[3];

typedef struct
{
    const char *name;
    unsigned int fmt;
    const unsigned char *buf;
    int vertices;
} Arm;

static Arm arms[3] =
{
    { "f32n_28", GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT, mesh28, VERTS },
    { "s8n_20",  GU_TEXTURE_32BITF | GU_NORMAL_8BIT  | GU_VERTEX_16BIT, mesh20, VERTS },
    { "control_last", GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT, mesh28, VERTS },
};

static const float K = 32767.0f / 4.0f;
static const float invK = 4.0f / 32767.0f;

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

static void make_arm_buffers(void)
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

    sceKernelDcacheWritebackRange(mesh28, sizeof(mesh28));
    sceKernelDcacheWritebackRange(mesh20, sizeof(mesh20));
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

static unsigned int build_arm(int a)
{
    sceGuStart(GU_SEND, sendList);
    sceGuClearColor(0xFF102030);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    apply_common();
    sceGuDrawArray(GU_TRIANGLES, arms[a].fmt, arms[a].vertices, NULL, arms[a].buf);
    return (unsigned int)sceGuFinish();
}

static void send_and_wait(unsigned int bytes)
{
    PspGeListArgs args;

    memset(&args, 0, sizeof(args));
    args.size = sizeof(args);

    sceKernelDcacheWritebackRange(sendList, bytes);

    int id = sceGeListEnQueue(sendList, NULL, -1, &args);
    if (id >= 0)
    {
        sceGeListSync(id, PSP_GE_LIST_DONE);
        sceGeListDeQueue(id);
    }
}

static void read_back(int a)
{
    const unsigned short *vram = (const unsigned short *)0x44000000;
    for (int y = 0; y < SCR_HEIGHT; y++)
    {
        memcpy(&shot[a][y * SCR_WIDTH], &vram[y * BUF_WIDTH], SCR_WIDTH * 2);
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

static int cmp_u32(const void *a, const void *b)
{
    unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;
    return (x < y) ? -1 : (x > y);
}

static void run_arm(int a)
{
    unsigned int t0 = sceKernelGetSystemTimeLow();
    unsigned int bytes = build_arm(a);
    unsigned int t1 = sceKernelGetSystemTimeLow();

    unsigned int t2 = sceKernelGetSystemTimeLow();
    send_and_wait(bytes);
    unsigned int t3 = sceKernelGetSystemTimeLow();

    if (sample_count[a] >= BLOCKS * SAMPLES) return;
    cpu_us[a][sample_count[a]] = t1 - t0;
    ge_us[a][sample_count[a]] = t3 - t2;
    sample_count[a]++;
}

static void report(int a, int n, unsigned int hash, int diff)
{
    qsort(ge_us[a], n, sizeof(unsigned int), cmp_u32);
    qsort(cpu_us[a], n, sizeof(unsigned int), cmp_u32);

    unsigned long long sum = 0;
    for (int i = 0; i < n; i++) sum += ge_us[a][i];

    printf("arm=%s n=%d ge_p50=%u ge_min=%u ge_mean=%llu cpu_p50=%u hash=%08x diff=%d\n",
           arms[a].name, n, ge_us[a][n / 2], ge_us[a][0],
           (unsigned long long)(sum / n), cpu_us[a][n / 2], hash, diff);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    make_arm_buffers();

    sceGuInit();
    sceGuStart(GU_DIRECT, sendList);
    sceGuDrawBuffer(GU_PSM_5650, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void *)(FB_BYTES), BUF_WIDTH);
    sceGuDepthBuffer((void *)(2 * FB_BYTES), BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    printf("GU_BED verts=%d arms=%d samples=%d\n", VERTS, 2, BLOCKS * SAMPLES);

    /* Blocks: control, test, control again - within one session. */
    for (int block = 0; block < BLOCKS; block++)
    {
        for (int i = 0; i < SAMPLES; i++)
        {
            run_arm(0);
            run_arm(1);
        }
    }
    for (int i = 0; i < SAMPLES; i++) run_arm(2);

    /* Settled frames for the pixel comparison: f32 then s8. */
    {
        unsigned int bytes = build_arm(0);
        send_and_wait(bytes);
        read_back(0);

        bytes = build_arm(1);
        send_and_wait(bytes);
        read_back(1);
    }

    {
        unsigned int h0 = checksum(shot[0]);
        unsigned int h1 = checksum(shot[1]);
        int maxdiff = 0, differing = 0;

        for (int i = 0; i < SCR_WIDTH * SCR_HEIGHT; i++)
        {
            int r0 = (shot[0][i] & 0x1F) << 3, g0 = ((shot[0][i] >> 5) & 0x3F) << 2, b0 = ((shot[0][i] >> 11) & 0x1F) << 3;
            int r1 = (shot[1][i] & 0x1F) << 3, g1 = ((shot[1][i] >> 5) & 0x3F) << 2, b1 = ((shot[1][i] >> 11) & 0x1F) << 3;
            int d = abs(r0 - r1);
            if (abs(g0 - g1) > d) d = abs(g0 - g1);
            if (abs(b0 - b1) > d) d = abs(b0 - b1);
            if (d) differing++;
            if (d > maxdiff) maxdiff = d;
        }

        report(0, sample_count[0], h0, 0);
        report(1, sample_count[1], h1, maxdiff);
        report(2, sample_count[2], 0, -1);
        printf("pixel maxdiff=%d differing=%d of %d\n", maxdiff, differing, SCR_WIDTH * SCR_HEIGHT);
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

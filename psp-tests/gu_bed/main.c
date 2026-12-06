/*
 * gu_bed - P10-S40: the raw-GU measurement bed, no raylib.
 *
 * Serial-replay GE timing (GU_SEND list -> sceGeListEnQueue -> sceGeListSync),
 * CPU list time separately, pixel hash/diff, and a control arm first and last.
 *
 * Arms now carry a model scale and a camera distance, so the position-format
 * sweep of T1 shares one mesh and changes only the quantisation extent on screen:
 *
 *   s16+20B @10, @20, @40   reference at each size
 *   s8n+20B @10             108's self-test arm
 *   s8 pos+16B @20, @40     the 085 T2 candidate, measured where it is small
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
#define MAX_ARMS    10

static unsigned int sendList[LIST_WORDS] __attribute__((aligned(16)));

/* uv 8 + normal 12 + s16 pos 6, pad 2: 108's control */
static unsigned char mesh28[VERTS * 28] __attribute__((aligned(64)));
/* uv 8 + normal 4 + s16 pos 6, pad 2: 108's adopted arm */
static unsigned char mesh20[VERTS * 20] __attribute__((aligned(64)));
/* uv 8 + normal 4 + s8 pos 3, pad 1: the T1 candidate */
static unsigned char mesh16[VERTS * 16] __attribute__((aligned(64)));
/* uv 8 + normal 12 + s8 pos 3, pad 1: same positions, 32-bit normals */
static unsigned char mesh24[VERTS * 24] __attribute__((aligned(64)));

static unsigned short shot[MAX_ARMS][SCR_WIDTH * SCR_HEIGHT] __attribute__((aligned(64)));

static unsigned int ge_us[MAX_ARMS][BLOCKS * SAMPLES];
static unsigned int cpu_us[MAX_ARMS][BLOCKS * SAMPLES];
static int sample_count[MAX_ARMS];

typedef struct
{
    const char *name;
    unsigned int fmt;
    const unsigned char *buf;
    int vertices;
    float scale;        /* model scale: 32768/K for s16, 128*4/127.5 for s8 */
    float cam_z;
} Arm;

static const float K = 32767.0f / 4.0f;               /* s16 quantisation about 4.0 */
static const float S16_SCALE = 32768.0f / K;
static const float K8 = 127.0f / 4.0f;                /* s8 quantisation about 4.0 */
static const float S8_SCALE = 128.0f / K8;      /* the GE normalises s8 positions by 128 */

static Arm arms[MAX_ARMS];
static int arm_count;

static void add_arm(const char *name, unsigned int fmt, const unsigned char *buf, float scale, float cam_z)
{
    arms[arm_count++] = (Arm){ name, fmt, buf, VERTS, scale, cam_z };
}

static void build_arm_table(void)
{
    const unsigned int f32n = GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT;
    const unsigned int f16  = GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_16BIT;
    const unsigned int f8   = GU_TEXTURE_32BITF | GU_NORMAL_8BIT | GU_VERTEX_8BIT;
    const unsigned int f8b  = GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_8BIT;

    add_arm("f32n_28B_z10", f32n, mesh28, S16_SCALE, 10.0f);  /* 108 control */
    add_arm("s8n_20B_z10", f16, mesh20, S16_SCALE, 10.0f);    /* 108 adopted arm */
    add_arm("s16_20B_z20", f16, mesh20, S16_SCALE, 20.0f);
    add_arm("s8p_16B_z20", f8,  mesh16, S8_SCALE,  20.0f);
    add_arm("s16_20B_z40", f16, mesh20, S16_SCALE, 40.0f);
    add_arm("s8p_16B_z40", f8,  mesh16, S8_SCALE,  40.0f);
    add_arm("s8p_24B_z20", f8b, mesh24, S8_SCALE,  20.0f);
    add_arm("s8p_24B_z40", f8b, mesh24, S8_SCALE,  40.0f);
    add_arm("control_last", f16, mesh20, S16_SCALE, 10.0f);
}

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
    float fx = lrintf(x * K8), fy = lrintf(y * K8), fz = lrintf(z * K8);
    if (fx > 127.0f) fx = 127.0f;
    if (fx < -127.0f) fx = -127.0f;
    if (fy > 127.0f) fy = 127.0f;
    if (fy < -127.0f) fy = -127.0f;
    if (fz > 127.0f) fz = 127.0f;
    if (fz < -127.0f) fz = -127.0f;
    signed char qx = (signed char)fx, qy = (signed char)fy, qz = (signed char)fz;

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

    o = mesh16 + (size_t)v * 16;
    uv = (float *)(o + 0);
    n8 = (signed char *)(o + 8);
    signed char *p8 = (signed char *)(o + 12);
    uv[0] = u; uv[1] = w;
    n8[0] = (signed char)lrintf(nx * 127.0f);
    n8[1] = (signed char)lrintf(ny * 127.0f);
    n8[2] = (signed char)lrintf(nz * 127.0f);
    p8[0] = qx; p8[1] = qy; p8[2] = qz;
    o[15] = 0;

    o = mesh24 + (size_t)v * 24;
    uv = (float *)(o + 0);
    n = (float *)(o + 8);
    p8 = (signed char *)(o + 20);
    uv[0] = u; uv[1] = w;
    n[0] = nx; n[1] = ny; n[2] = nz;
    p8[0] = qx; p8[1] = qy; p8[2] = qz;
    o[23] = 0;
}

static void make_buffers(void)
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
    sceKernelDcacheWritebackRange(mesh16, sizeof(mesh16));
    sceKernelDcacheWritebackRange(mesh24, sizeof(mesh24));
}

static void apply_common(float scale, float cam_z)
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
    sceGumPerspective(50.0f, (float)SCR_WIDTH / SCR_HEIGHT, 0.5f, 200.0f);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumTranslate(&(ScePspFVector3){ 0.0f, 0.0f, -cam_z });

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumScale(&(ScePspFVector3){ scale, scale, scale });
    sceGumUpdateMatrix();
}

static unsigned int build_arm(int a)
{
    sceGuStart(GU_SEND, sendList);
    sceGuClearColor(0xFF102030);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    apply_common(arms[a].scale, arms[a].cam_z);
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

static void report(int a, int diff)
{
    int n = sample_count[a];
    qsort(ge_us[a], n, sizeof(unsigned int), cmp_u32);
    qsort(cpu_us[a], n, sizeof(unsigned int), cmp_u32);

    unsigned long long sum = 0;
    for (int i = 0; i < n; i++) sum += ge_us[a][i];

    int nonbg = 0;
    for (int i = 0; i < SCR_WIDTH * SCR_HEIGHT; i++)
    {
        int r = (shot[a][i] & 0x1F) << 3, g = ((shot[a][i] >> 5) & 0x3F) << 2, b = ((shot[a][i] >> 11) & 0x1F) << 3;
        if (abs(r - 0x30) > 8 || abs(g - 0x20) > 8 || abs(b - 0x10) > 8) nonbg++;
    }

    printf("arm=%s n=%d ge_p50=%u ge_min=%u ge_mean=%llu cpu_p50=%u hash=%08x nonbg=%d diff=%d\n",
           arms[a].name, n, ge_us[a][n / 2], ge_us[a][0],
           (unsigned long long)(sum / n), cpu_us[a][n / 2], checksum(shot[a]), nonbg, diff);
}

static int pixel_diff(int ref, int test)
{
    int maxdiff = 0;
    for (int i = 0; i < SCR_WIDTH * SCR_HEIGHT; i++)
    {
        int r0 = (shot[ref][i] & 0x1F) << 3, g0 = ((shot[ref][i] >> 5) & 0x3F) << 2, b0 = ((shot[ref][i] >> 11) & 0x1F) << 3;
        int r1 = (shot[test][i] & 0x1F) << 3, g1 = ((shot[test][i] >> 5) & 0x3F) << 2, b1 = ((shot[test][i] >> 11) & 0x1F) << 3;
        int d = abs(r0 - r1);
        if (abs(g0 - g1) > d) d = abs(g0 - g1);
        if (abs(b0 - b1) > d) d = abs(b0 - b1);
        if (d > maxdiff) maxdiff = d;
    }
    return maxdiff;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    build_arm_table();
    make_buffers();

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

    printf("GU_BED verts=%d arms=%d samples=%d\n", VERTS, arm_count, BLOCKS * SAMPLES);

    for (int block = 0; block < BLOCKS; block++)
    {
        for (int i = 0; i < SAMPLES; i++)
        {
            for (int a = 0; a < arm_count; a++) run_arm(a);
        }
    }

    /* Settled frame per arm, then the comparisons. */
    for (int a = 0; a < arm_count; a++)
    {
        unsigned int bytes = build_arm(a);
        send_and_wait(bytes);
        read_back(a);
    }

    int d_self = pixel_diff(0, 1);      /* s8 normals, same positions */
    int d_20 = pixel_diff(2, 3);        /* s8 positions at z20 */
    int d_40 = pixel_diff(4, 5);        /* s8 positions at z40 */
    int d_24_20 = pixel_diff(2, 6);     /* s8 positions + 32f normals at z20 */
    int d_24_40 = pixel_diff(4, 7);     /* ... at z40 */

    printf("diff s8n_20B_z10=%d s8p_16B_z20=%d s8p_16B_z40=%d s8p_24B_z20=%d s8p_24B_z40=%d\n",
           d_self, d_20, d_40, d_24_20, d_24_40);

    for (int a = 0; a < arm_count; a++)
    {
        int d = 0;
        if (a == 1) d = d_self;
        else if (a == 3) d = d_20;
        else if (a == 5) d = d_40;
        else if (a == 6) d = d_24_20;
        else if (a == 7) d = d_24_40;
        report(a, d);
    }

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

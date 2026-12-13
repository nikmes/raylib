/*
 * gu_bed - P10-S40: the raw-GU measurement bed, no raylib.
 *
 * Serial-replay GE timing (GU_SEND list -> sceGeListEnQueue -> sceGeListSync),
 * CPU list time separately, pixel hash/diff, and a control arm first and last.
 *
 * Every arm of this sprint lives here, in one table, so a result can be re-run:
 *
 *   n32f+s16 28 B @10          108's self-test reference (f32 normals)
 *   n8+s16   20 B @10          the adopted vertex, and the first/last control
 *   n8+s16   20 B @20, @40     position-extent reference at two screen sizes
 *   n8+s8pos 16 B @20, @40     085 T2 candidate: two 8-bit fields in one vertex
 *   n32f+s8pos 24 B @20, @40   the only s8-position layout that renders
 *   draws_1 / indexed_shared / list_local  T3 and T5 arms
 *
 * `MAX_ARMS` is the table cap; raise it and the shot/ge arrays with it.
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
#define LIST_WORDS  65536
#define MAX_ARMS    14

static unsigned int sendList[LIST_WORDS] __attribute__((aligned(16)));

/* uv 8 + normal 4 + s16 pos 6, pad 2: the adopted 20-byte vertex */
static unsigned char mesh20[VERTS * 20] __attribute__((aligned(64)));
/* uv 8 + normal 12 + s16 pos 6, pad 2: 108's self-test reference */
static unsigned char mesh28[VERTS * 28] __attribute__((aligned(64)));
/* uv 8 + normal 4 + s8 pos 3, pad 1: 085 T2's 16-byte candidate */
static unsigned char mesh16[VERTS * 16] __attribute__((aligned(64)));
/* uv 8 + normal 12 + s8 pos 3, pad 1: the s8-position layout that renders */
static unsigned char mesh24[VERTS * 24] __attribute__((aligned(64)));
/* P10-S46: the same 20-byte mesh in EDRAM. The bed's framebuffer, display and depth
   reservations occupy 0..3*FB_BYTES (816 KiB); the copy sits at 1 MiB, well clear. */
#define EDRAM_BASE     0x04000000u
#define VRAM_MESH_OFF  (1u*1024u*1024u)
static unsigned char *mesh20_vram = (unsigned char *)(EDRAM_BASE + VRAM_MESH_OFF);

/* indexed twin: 41x41 shared vertices + VERTS indices */
static unsigned char mesh_shared[1681 * 20] __attribute__((aligned(64)));
static unsigned short mesh_index[VERTS] __attribute__((aligned(64)));

static unsigned short shot[MAX_ARMS][SCR_WIDTH * SCR_HEIGHT] __attribute__((aligned(64)));

static unsigned int ge_us[MAX_ARMS][BLOCKS * SAMPLES];
static unsigned int cpu_us[MAX_ARMS][BLOCKS * SAMPLES];
static int sample_count[MAX_ARMS];

typedef struct
{
    const char *name;
    unsigned int fmt;
    const unsigned char *buf;
    int vertices;       /* per draw */
    int draw_count;     /* 1 unless the arm splits the mesh */
    int vstride;        /* bytes per vertex, for the draw pointer walk */
    int indexed;        /* 1 = draw with an index buffer */
    const unsigned short *idx;
    int index_count;
    int list_local;     /* 1 = copy the vertices into sceGuGetMemory inside the list */
    float scale;
    float cam_z;
} Arm;

static const float K = 32767.0f / 4.0f;               /* s16 quantisation about 4.0 */
static const float S16_SCALE = 32768.0f / K;
/* The GE divides s8 positions by 128, so 4.0 world units are 128 steps and the
   model scale is 128/32. x = +4 lands on 128, one past s8's range: clamp. */
static const float K8 = 128.0f / 4.0f;
static const float S8_SCALE = 128.0f / K8;

static Arm arms[MAX_ARMS];
static int arm_count;

static void add_list_local_arm(const char *name, unsigned int fmt, const unsigned char *buf,
                               int vertices, int vstride, float scale, float cam_z)
{
    arms[arm_count++] = (Arm){ name, fmt, buf, vertices, 1, vstride, 0, NULL, 0, 1, scale, cam_z };
}

static void add_arm(const char *name, unsigned int fmt, const unsigned char *buf,
                    int draw_count, int vstride, float scale, float cam_z)
{
    arms[arm_count++] = (Arm){ name, fmt, buf, VERTS / draw_count, draw_count, vstride,
                               0, NULL, 0, 0, scale, cam_z };
}

static void add_indexed_arm(const char *name, unsigned int fmt, const unsigned char *buf,
                            int vstride, const unsigned short *idx, int index_count,
                            float scale, float cam_z)
{
    arms[arm_count++] = (Arm){ name, fmt, buf, 0, 1, vstride, 1, idx, index_count, 0, scale, cam_z };
}

static int idx_selfref, idx_selftest;
static int idx_s16_z20, idx_s16_z40;
static int idx_s8_16_z20, idx_s8_16_z40;
static int idx_s8_24_z20, idx_s8_24_z40;
static int idx_draws1, idx_shared, idx_list, idx_control;
static int idx_vram;

static void build_arm_table(void)
{
    const unsigned int f16  = GU_TEXTURE_32BITF | GU_NORMAL_8BIT  | GU_VERTEX_16BIT;
    const unsigned int f32n = GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_16BIT;
    const unsigned int f8   = GU_TEXTURE_32BITF | GU_NORMAL_8BIT  | GU_VERTEX_8BIT;
    const unsigned int f8n  = GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_8BIT;

    idx_selfref = arm_count;
    add_arm("n32f_s16_28_z10", f32n, mesh28, 1, 28, S16_SCALE, 10.0f);
    idx_selftest = arm_count;
    add_arm("n8_s16_20_z10", f16, mesh20, 1, 20, S16_SCALE, 10.0f);
    idx_vram = arm_count;
    add_arm("n8_s16_20_vram", f16, mesh20_vram, 1, 20, S16_SCALE, 10.0f);
    idx_s16_z20 = arm_count;
    add_arm("s16_20_z20", f16, mesh20, 1, 20, S16_SCALE, 20.0f);
    idx_s16_z40 = arm_count;
    add_arm("s16_20_z40", f16, mesh20, 1, 20, S16_SCALE, 40.0f);
    idx_s8_16_z20 = arm_count;
    add_arm("s8pos_16_z20", f8, mesh16, 1, 16, S8_SCALE, 20.0f);
    idx_s8_16_z40 = arm_count;
    add_arm("s8pos_16_z40", f8, mesh16, 1, 16, S8_SCALE, 40.0f);
    idx_s8_24_z20 = arm_count;
    add_arm("s8pos_n32f_24_z20", f8n, mesh24, 1, 24, S8_SCALE, 20.0f);
    idx_s8_24_z40 = arm_count;
    add_arm("s8pos_n32f_24_z40", f8n, mesh24, 1, 24, S8_SCALE, 40.0f);
    idx_draws1 = arm_count;
    add_arm("draws_1", f16, mesh20, 1, 20, S16_SCALE, 10.0f);
    idx_shared = arm_count;
    add_indexed_arm("indexed_shared", f16 | GU_INDEX_16BIT, mesh_shared, 20,
                    mesh_index, VERTS, S16_SCALE, 10.0f);
    idx_list = arm_count;
    add_list_local_arm("list_local", f16, mesh20, VERTS, 20, S16_SCALE, 10.0f);
    idx_control = arm_count;
    add_arm("control_last", f16, mesh20, 1, 20, S16_SCALE, 10.0f);
}

static float height(float x, float y)
{
    return 0.35f * sinf(x * 1.3f) * cosf(y * 1.1f);
}

/* s8 positions are divided by 128 by the GE; x = +4 would be 128, so clamp. */
static signed char q8(float value)
{
    float q = value * K8;
    if (q > 127.0f) q = 127.0f;
    if (q < -128.0f) q = -128.0f;
    return (signed char)lrintf(q);
}

/* One vertex of the height field in a chosen layout:
 *   16  uv 8 | n8 4 | s8 pos 3, pad 1
 *   20  uv 8 | n8 4 | s16 pos 6, pad 2      (adopted)
 *   24  uv 8 | n32f 12 | s8 pos 3, pad 1
 *   28  uv 8 | n32f 12 | s16 pos 6, pad 2   (108's self-test reference)
 */
static void emit_layout(unsigned char *buf, int v, int layout, float x, float y)
{
    float z = height(x, y);
    float dzdx = 0.35f * 1.3f * cosf(x * 1.3f) * cosf(y * 1.1f);
    float dzdy = -0.35f * 1.1f * sinf(x * 1.3f) * sinf(y * 1.1f);
    float nx = -dzdx, ny = -dzdy, nz = 1.0f;
    float len = sqrtf(nx*nx + ny*ny + nz*nz);
    float u = (x + 4.0f) / 8.0f;
    float w = (y + 2.5f) / 5.0f;

    nx /= len; ny /= len; nz /= len;

    unsigned char *o = buf + (size_t)v * layout;
    float *uv = (float *)(o + 0);
    uv[0] = u; uv[1] = w;

    if ((layout == 16) || (layout == 20))
    {
        signed char *n8 = (signed char *)(o + 8);
        n8[0] = (signed char)lrintf(nx * 127.0f);
        n8[1] = (signed char)lrintf(ny * 127.0f);
        n8[2] = (signed char)lrintf(nz * 127.0f);
    }
    else
    {
        float *n = (float *)(o + 8);
        n[0] = nx; n[1] = ny; n[2] = nz;
    }

    if ((layout == 16) || (layout == 24))
    {
        signed char *p = (signed char *)(o + ((layout == 16)? 12 : 20));
        p[0] = q8(x); p[1] = q8(y); p[2] = q8(z);
    }
    else
    {
        short *p = (short *)(o + ((layout == 20)? 12 : 20));
        p[0] = (short)lrintf(x * K);
        p[1] = (short)lrintf(y * K);
        p[2] = (short)lrintf(z * K);
    }
}

/* Same vertex, written into a caller's 20-byte slot (the shared indexed mesh). */
static void emit_shared(int v, float x, float y)
{
    float z = height(x, y);
    float dzdx = 0.35f * 1.3f * cosf(x * 1.3f) * cosf(y * 1.1f);
    float dzdy = -0.35f * 1.1f * sinf(x * 1.3f) * sinf(y * 1.1f);
    float nx = -dzdx, ny = -dzdy, nz = 1.0f;
    float len = sqrtf(nx*nx + ny*ny + nz*nz);
    float u = (x + 4.0f) / 8.0f;
    float w = (y + 2.5f) / 5.0f;

    nx /= len; ny /= len; nz /= len;

    unsigned char *o = mesh_shared + (size_t)v * 20;
    float *uv = (float *)(o + 0);
    signed char *n8 = (signed char *)(o + 8);
    short *p = (short *)(o + 12);

    uv[0] = u; uv[1] = w;
    n8[0] = (signed char)lrintf(nx * 127.0f);
    n8[1] = (signed char)lrintf(ny * 127.0f);
    n8[2] = (signed char)lrintf(nz * 127.0f);
    p[0] = (short)lrintf(x * K);
    p[1] = (short)lrintf(y * K);
    p[2] = (short)lrintf(z * K);
}

/* Indexed twin of the height field: (GRID+1)^2 shared vertices, VERTS indices. */
static void make_shared_mesh(void)
{
    int v = 0;

    for (int j = 0; j <= GRID; j++)
    {
        for (int i = 0; i <= GRID; i++)
        {
            float x = -4.0f + 8.0f * (float)i / GRID;
            float y = -2.5f + 5.0f * (float)j / GRID;
            emit_shared(v, x, y);
            v++;
        }
    }

    v = 0;
    for (int j = 0; j < GRID; j++)
    {
        for (int i = 0; i < GRID; i++)
        {
            unsigned short a = (unsigned short)(j*(GRID+1) + i);
            unsigned short b = (unsigned short)(a + 1);
            unsigned short c = (unsigned short)(a + GRID + 1);
            unsigned short d = (unsigned short)(c + 1);

            mesh_index[v++] = a; mesh_index[v++] = b; mesh_index[v++] = d;
            mesh_index[v++] = a; mesh_index[v++] = d; mesh_index[v++] = c;
        }
    }

    sceKernelDcacheWritebackRange(mesh_shared, sizeof(mesh_shared));
    sceKernelDcacheWritebackRange(mesh_index, sizeof(mesh_index));
}

static void make_buffers(void)
{
    unsigned char *bufs[4] = { mesh20, mesh28, mesh16, mesh24 };
    const int strides[4] = { 20, 28, 16, 24 };
    int v = 0;

    for (int j = 0; j < GRID; j++)
    {
        for (int i = 0; i < GRID; i++)
        {
            float x0 = -4.0f + 8.0f * (float)i / GRID;
            float x1 = -4.0f + 8.0f * (float)(i + 1) / GRID;
            float y0 = -2.5f + 5.0f * (float)j / GRID;
            float y1 = -2.5f + 5.0f * (float)(j + 1) / GRID;
            const float tri[6][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 },
                                      { x0, y0 }, { x1, y1 }, { x0, y1 } };

            for (int k = 0; k < 6; k++)
            {
                for (int f = 0; f < 4; f++) emit_layout(bufs[f], v, strides[f], tri[k][0], tri[k][1]);
                v++;
            }
        }
    }

    sceKernelDcacheWritebackRange(mesh20, sizeof(mesh20));
    sceKernelDcacheWritebackRange(mesh28, sizeof(mesh28));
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
    const Arm *arm = &arms[a];

    sceGuStart(GU_SEND, sendList);
    sceGuClearColor(0xFF102030);
    sceGuClear(GU_COLOR_BUFFER_BIT);
    apply_common(arm->scale, arm->cam_z);

    if (arm->indexed)
    {
        sceGuDrawArray(GU_TRIANGLES, arm->fmt, arm->index_count, arm->idx, arm->buf);
    }
    else if (arm->list_local)
    {
        // The list's own memory: no cache writeback, the GE reads it directly.
        unsigned bytes = (unsigned)arm->vertices * (unsigned)arm->vstride;
        void *v = sceGuGetMemory(bytes);
        memcpy(v, arm->buf, bytes);
        sceGuDrawArray(GU_TRIANGLES, arm->fmt, arm->vertices, NULL, v);
    }
    else
    {
        for (int d = 0; d < arm->draw_count; d++)
        {
            const unsigned char *p = arm->buf + (size_t)d * arm->vertices * arm->vstride;
            sceGuDrawArray(GU_TRIANGLES, arm->fmt, arm->vertices, NULL, p);
        }
    }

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

static void report(int a, int diff, FILE *csv)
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

    unsigned int hash = checksum(shot[a]);

    printf("arm=%s n=%d ge_p50=%u ge_min=%u ge_mean=%llu cpu_p50=%u hash=%08x nonbg=%d diff=%d\n",
           arms[a].name, n, ge_us[a][n / 2], ge_us[a][0],
           (unsigned long long)(sum / n), cpu_us[a][n / 2], hash, nonbg, diff);

    if (csv != NULL)
        fprintf(csv, "%s,%d,%u,%u,%llu,%u,%08x,%d,%d\n", arms[a].name, n,
                ge_us[a][n / 2], ge_us[a][0], (unsigned long long)(sum / n),
                cpu_us[a][n / 2], hash, nonbg, diff);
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
    make_shared_mesh();

    // P10-S46: one copy, one writeback; from here the GE reads the mesh from EDRAM.
    memcpy(mesh20_vram, mesh20, sizeof(mesh20));
    sceKernelDcacheWritebackRange(mesh20_vram, sizeof(mesh20));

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

    printf("GU_BED verts=%d arms=%d samples=%d vram_off=%u vram_bytes=%u\n",
           VERTS, arm_count, BLOCKS * SAMPLES, VRAM_MESH_OFF, (unsigned)sizeof(mesh20));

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

    /* every comparison the sprint records, in one table */
    typedef struct { const char *name; int ref; int test; } Pair;
    const Pair pairs[] = {
        { "selftest_s8normals",   idx_selfref,  idx_selftest  },
        { "s8pos_16_z20",         idx_s16_z20,  idx_s8_16_z20 },
        { "s8pos_16_z40",         idx_s16_z40,  idx_s8_16_z40 },
        { "s8pos_n32f_24_z20",    idx_s16_z20,  idx_s8_24_z20 },
        { "s8pos_n32f_24_z40",    idx_s16_z40,  idx_s8_24_z40 },
        { "indexed_shared",       idx_draws1,   idx_shared    },
        { "list_local",           idx_draws1,   idx_list      },
        { "vertex_source_vram",   idx_selftest, idx_vram      },
        { "control_last",         idx_selftest, idx_control   },
    };

    int diffs[MAX_ARMS];
    memset(diffs, 0, sizeof(diffs));
    for (unsigned i = 0; i < sizeof(pairs)/sizeof(pairs[0]); i++)
    {
        diffs[pairs[i].test] = pixel_diff(pairs[i].ref, pairs[i].test);
        printf("diff %s=%d\n", pairs[i].name, diffs[pairs[i].test]);
    }

    FILE *csv = fopen("host0:/gu_bed.csv", "w");
    if (csv != NULL)
        fprintf(csv, "arm,n,ge_p50,ge_min,ge_mean,cpu_p50,hash,nonbg,diff\n");
    else
        printf("NOTE csv: host0:/gu_bed.csv not writable, rows go to stdout only\n");

    for (int a = 0; a < arm_count; a++) report(a, diffs[a], csv);

    if (csv != NULL) fclose(csv);

    int n_ref = sample_count[idx_selfref];
    int n_t = sample_count[idx_selftest];
    printf("RATIO selftest=%.3f s8pos16_z20=%.3f s8pos16_z40=%.3f\n",
           (double)ge_us[idx_selftest][n_t/2] / (double)ge_us[idx_selfref][n_ref/2],
           (double)ge_us[idx_s8_16_z20][sample_count[idx_s8_16_z20]/2] /
               (double)ge_us[idx_s16_z20][sample_count[idx_s16_z20]/2],
           (double)ge_us[idx_s8_16_z40][sample_count[idx_s8_16_z40]/2] /
               (double)ge_us[idx_s16_z40][sample_count[idx_s16_z40]/2]);

    printf("DONE\n");
    sceKernelSleepThread();
    return 0;
}

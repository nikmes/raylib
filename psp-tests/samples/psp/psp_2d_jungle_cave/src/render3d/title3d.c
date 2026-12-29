#include "cave.h"
#include "title3d.h"
#include "model3d.h"
#include "tex3d.h"

#if CAVE_RENDER3D

/* 3D title/credits diorama (sprint-016): rock logo blocks, cave/ledges, campfire, hanging
 * lamp, 3D hero rig, a perspective diorama camera and 3D parallax planes built from the
 * existing 2D backdrop textures; the existing 2D pixel-art weather/decor/glow/UI overlay is
 * drawn in screen space afterwards. */

#define T3_YAW   0.1745329f   /* ~10 degrees */
#define T3_PITCH 0.0872665f   /* ~5 degrees */
#define T3_FOV   25.5f        /* perspective vertical FOV (degrees) */
#define T3_DIST  620.0f
#define T3_FRAME_DX -16.82f   /* recentre the perspective-projected layout plane */
#define T3_FRAME_DY   0.65f
#define T3_TITLE_W 256

static int s_tex = 0;
static int s_meshBg = 0, s_meshLogo = 0, s_meshFlame = 0, s_meshLamp = 0, s_meshHero = 0, s_meshArm = 0;
static int s_bgQuad[BG_LAYERS] = { 0, 0, 0 };
static int s_bgTex[BG_LAYERS] = { 0, 0, 0 };
static int s_ready = 0;
static int s_meshCount = 0, s_vertCount = 0, s_texCount = 0;
static Matrix s_sceneM;

static const char *const T3_LINES[2] = { "CREEPERS", "CRAWL" };
static const int T3_BS[2] = { 4, 4 };
static const int T3_ADV[2] = { 21, 21 };
static const int T3_GY[2] = { 1, 31 };
static const int T3_SY[2] = { 0, 30 };
static const int T3_SH[2] = { 30, 30 };
static const int T3_SW[2] = { 22, 22 };

typedef struct { float cx, cy, rot; } T3LetterXf;

static T3LetterXf t3_letter_xf(int li, int ci)
{
    const int BS = T3_BS[li], ADV = T3_ADV[li];
    int len = (int)strlen(T3_LINES[li]);
    int totalW = (len - 1)*ADV + 5*BS;
    int startX = (T3_TITLE_W - totalW)/2;
    int gx = startX + ci*ADV;
    int sy = T3_SY[li], sw = T3_SW[li], sh = T3_SH[li];
    float w = (float)sw*2.0f, h = (float)sh*2.0f;
    float dx = -16.0f + (float)(gx - 1)*2.0f;
    float dy = ((li == 0)? (40.0f + (float)sy*2.0f) : (98.0f + (float)(sy - 30)*2.0f));
    unsigned int n = hash32((unsigned)(li*97 + ci*31 + 0x4u));
    float mag = 2.0f + 3.5f*((float)((n >> 16) & 255u)/255.0f);
    float tilt = ((n & 1u)? mag : -mag);
    float k = (float)sw/22.0f;
    float ox = (((float)((n >> 8) & 255u)/255.0f) - 0.5f)*2.6f*k;
    float om = (1.0f + 1.5f*((float)((n >> 8) & 255u)/255.0f))*k;
    float oy = (((n >> 24) & 1u)? om : -om);
    T3LetterXf xf;
    xf.cx = dx + ox + w*0.5f;
    xf.cy = dy + oy + h*0.5f;
    xf.rot = tilt;
    return xf;
}

static void build_logo(R3DBuf *b)
{
    for (int li = 0; li < 2; li++)
    {
        const int BS = T3_BS[li], ADV = T3_ADV[li];
        int len = (int)strlen(T3_LINES[li]);
        int totalW = (len - 1)*ADV + 5*BS;
        int startX = (T3_TITLE_W - totalW)/2;
        int sy = T3_SY[li], sw = T3_SW[li], sh = T3_SH[li];
        for (int ci = 0; ci < len; ci++)
        {
            const char *const *g = titleGlyph(T3_LINES[li][ci]);
            if (g == NULL) continue;
            T3LetterXf xf = t3_letter_xf(li, ci);
            int gx = startX + ci*ADV;
            float a = xf.rot*DEG2RAD;
            float cs = cosf(a), sn = sinf(a);
            for (int r = 0; r < 7; r++)
            {
                for (int c = 0; c < 5; c++)
                {
                    if (g[r][c] != '#') continue;
                    float tx = (float)(gx + c*BS) + (float)BS*0.5f;
                    float ty = (float)(T3_GY[li] + r*BS) + (float)BS*0.5f;
                    float lx = (tx - ((float)(gx - 1) + (float)sw*0.5f))*2.0f;
                    float ly = (ty - ((float)sy + (float)sh*0.5f))*2.0f;
                    float sx = xf.cx + lx*cs - ly*sn;
                    float sy2 = xf.cy + lx*sn + ly*cs;
                    unsigned int hb = hash32((unsigned)(li*211 + ci*73 + r*151 + c*37 + 11));
                    float vary = (float)(hb & 15u) - 7.5f;
                    Color col = {
                        (unsigned char)clampf(166.0f + vary, 0.0f, 255.0f),
                        (unsigned char)clampf(173.0f + vary, 0.0f, 255.0f),
                        (unsigned char)clampf(195.0f + vary, 0.0f, 255.0f), 255
                    };
                    float size = (float)BS*2.0f * (0.88f + 0.10f*((float)((hb >> 8) & 255u)/255.0f));
                    float depth = 5.0f + 4.0f*((float)((hb >> 16) & 255u)/255.0f);
                    float zc = -depth*0.5f + 0.35f*((float)((hb >> 24) & 3u));
                    r3d_box_screen_vis_m(b, sx, sy2, zc, size, size, depth, xf.rot, R3D_MAT_ROCK, col, 1.0f);
                }
            }
        }
    }
}

static void build_background(R3DBuf *b)
{
    /* The backdrop is supplied by the 2D painterly layer planes in 3D (borrowed textures);
     * build_background keeps only the foreground diorama pieces that should read as solid
     * 3D geometry: ceiling ledges, floor ledge and the campfire logs/stones. */

    /* top-left + top-right ceiling ledges (3 blocks each, matching 2D anchors) */
    static const float ceilL[3] = { 18.0f, 54.0f, 90.0f };
    static const float ceilR[3] = { 390.0f, 426.0f, 462.0f };
    for (int i = 0; i < 3; i++)
    {
        unsigned int h1 = hash32((unsigned)(i*67 + 5));
        Color c1 = { (unsigned char)(76 + (h1 & 15u)), (unsigned char)(74 + (h1 & 15u)), (unsigned char)(96 + (h1 & 15u)), 255 };
        r3d_box_screen_vis_m(b, ceilL[i], 2.0f, -5.0f, 36.0f, 36.0f, 16.0f, 0, R3D_MAT_ROCK, c1, 1.0f);
        unsigned int h2 = hash32((unsigned)(i*113 + 91));
        Color c2 = { (unsigned char)(78 + (h2 & 15u)), (unsigned char)(76 + (h2 & 15u)), (unsigned char)(98 + (h2 & 15u)), 255 };
        r3d_box_screen_vis_m(b, ceilR[i], 2.0f, -5.0f, 36.0f, 36.0f, 16.0f, 0, R3D_MAT_ROCK, c2, 1.0f);
    }

    /* rock floor ledge under the campfire/hero (5 blocks, top surface at y=252) */
    static const float floorX[5] = { 342.0f, 378.0f, 414.0f, 450.0f, 486.0f };
    for (int i = 0; i < 5; i++)
    {
        unsigned int h = hash32((unsigned)(i*149 + 23));
        Color c = { (unsigned char)(88 + (h & 15u)), (unsigned char)(80 + (h & 15u)), (unsigned char)(94 + (h & 15u)), 255 };
        r3d_box_screen_vis_m(b, floorX[i], 263.0f, -3.0f, 36.0f, 24.0f, 16.0f, 0, R3D_MAT_ROCK, c, 1.0f);
    }

    /* campfire logs/stones (static part; flames are a separate animated mesh) */
    static const Color wood1 = { 112, 76, 44, 255 };
    static const Color wood2 = { 132, 90, 50, 255 };
    static const Color wood3 = { 98, 64, 36, 255 };
    static const Color stone = { 96, 94, 102, 255 };
    r3d_box_screen_vis_m(b, 372.0f, 247.0f, 1.0f, 22.0f, 4.0f, 8.0f, 18.0f, R3D_MAT_WOOD, wood1, 1.0f);
    r3d_box_screen_vis_m(b, 372.0f, 247.0f, 1.8f, 22.0f, 4.0f, 8.0f, -18.0f, R3D_MAT_WOOD, wood2, 1.0f);
    r3d_box_screen_vis_m(b, 372.0f, 249.5f, 0.6f, 16.0f, 4.0f, 8.0f, 0.0f, R3D_MAT_WOOD, wood3, 1.0f);
    for (int i = 0; i < 5; i++)
    {
        float ang = (float)i*1.2566371f + 0.4f;
        float x = 372.0f + cosf(ang)*11.0f;
        float sy2 = 251.0f + sinf(ang)*3.0f;
        r3d_box_screen_vis_m(b, x, sy2, 1.0f, 7.0f, 5.0f, 8.0f, 12.0f*(float)(i - 2), R3D_MAT_ROCK, stone, 0.9f + 0.1f*(float)(i & 1));
    }
}

static void build_flame(R3DBuf *b)
{
    static const Color outer = { 198, 84, 36, 255 };
    static const Color mid = { 240, 154, 58, 255 };
    static const Color core = { 255, 226, 132, 255 };
    r3d_box_vis_m(b, 0.0f, 10.0f, 0.0f, 20.0f, 20.0f, 8.0f, 0.10f, R3D_MAT_FLAME, outer, 1.0f);
    r3d_box_vis_m(b, -4.0f, 16.0f, 2.0f, 12.0f, 26.0f, 6.0f, -0.14f, R3D_MAT_FLAME, mid, 1.0f);
    r3d_box_vis_m(b, 4.0f, 13.0f, 1.0f, 10.0f, 18.0f, 6.0f, 0.17f, R3D_MAT_FLAME, mid, 0.96f);
    r3d_box_vis_m(b, 0.0f, 15.0f, 4.0f, 7.0f, 20.0f, 4.0f, 0.07f, R3D_MAT_FLAME, core, 1.0f);
    r3d_box_vis_m(b, -2.0f, 30.0f, 2.0f, 6.0f, 12.0f, 4.0f, -0.10f, R3D_MAT_FLAME, core, 1.0f);
}

static void build_lamp(R3DBuf *b)
{
    static const Color metal = { 112, 118, 134, 255 };
    static const Color dark = { 62, 58, 48, 255 };
    static const Color cap = { 84, 72, 54, 255 };
    static const Color glass = { 255, 218, 120, 255 };
    static const Color glassL = { 255, 244, 180, 255 };
    for (int k = 0; k < 6; k++)
    {
        float y = -2.0f - (float)k*3.4f;
        float x = (k & 1)? 0.8f : -0.8f;
        r3d_box_m(b, x, y, 0.0f, 2.2f, 4.0f, 2.2f, 0.0f, R3D_MAT_METAL, metal, 1.0f);
    }
    r3d_box_m(b, 0.0f, -22.0f, 0.0f, 5.0f, 3.0f, 5.0f, 0.0f, R3D_MAT_METAL, dark, 1.0f);
    r3d_box_m(b, 0.0f, -34.0f, 0.0f, 12.0f, 18.0f, 8.0f, 0.0f, R3D_MAT_FLAME, glass, 1.0f);
    r3d_box_m(b, 0.0f, -34.0f, 4.0f, 6.0f, 10.0f, 3.0f, 0.0f, R3D_MAT_FLAME, glassL, 1.0f);
    r3d_box_m(b, -7.0f, -34.0f, 0.0f, 2.5f, 22.0f, 10.0f, 0.0f, R3D_MAT_METAL, cap, 1.0f);
    r3d_box_m(b, 7.0f, -34.0f, 0.0f, 2.5f, 22.0f, 10.0f, 0.0f, R3D_MAT_METAL, cap, 1.0f);
    r3d_box_m(b, 0.0f, -46.0f, 0.0f, 16.0f, 3.0f, 11.0f, 0.0f, R3D_MAT_METAL, cap, 1.0f);
    r3d_box_m(b, 0.0f, -23.0f, 0.0f, 16.0f, 3.0f, 11.0f, 0.0f, R3D_MAT_METAL, cap, 1.0f);
}

static void build_hero(R3DBuf *b)
{
    static const Color boot = { 72, 46, 28, 255 };
    static const Color pants = { 56, 56, 48, 255 };
    static const Color coat = { 44, 104, 92, 255 };
    static const Color coatD = { 26, 66, 60, 255 };
    static const Color belt = { 82, 54, 34, 255 };
    static const Color skin = { 232, 184, 128, 255 };
    static const Color beard = { 198, 196, 186, 255 };
    static const Color hat = { 118, 78, 50, 255 };
    static const Color hatL = { 162, 112, 70, 255 };
    static const Color pack = { 92, 94, 70, 255 };
    static const Color wood = { 150, 104, 58, 255 };
    static const Color metal = { 138, 142, 150, 255 };
    r3d_box_m(b, -5.0f, 10.0f, 0.0f, 8.0f, 18.0f, 8.0f, 0.0f, R3D_MAT_DARK, pants, 1.0f);
    r3d_box_m(b, 5.0f, 10.0f, 0.0f, 8.0f, 18.0f, 8.0f, 0.0f, R3D_MAT_DARK, pants, 0.94f);
    r3d_box_m(b, -5.0f, 3.0f, 2.0f, 9.0f, 6.0f, 12.0f, 0.0f, R3D_MAT_DARK, boot, 1.0f);
    r3d_box_m(b, 5.0f, 3.0f, 2.0f, 9.0f, 6.0f, 12.0f, 0.0f, R3D_MAT_DARK, boot, 0.94f);
    r3d_box_m(b, 0.0f, 33.0f, 0.0f, 24.0f, 30.0f, 12.0f, 0.0f, R3D_MAT_CLOTH, coat, 1.0f);
    r3d_box_m(b, 0.0f, 26.0f, 5.0f, 24.0f, 4.0f, 4.0f, 0.0f, R3D_MAT_DARK, belt, 1.0f);
    r3d_box_m(b, -13.0f, 37.0f, 0.0f, 6.0f, 18.0f, 7.0f, 0.0f, R3D_MAT_CLOTH, coatD, 1.0f);
    r3d_box_m(b, -8.0f, 35.0f, -8.0f, 11.0f, 20.0f, 7.0f, 0.0f, R3D_MAT_DARK, pack, 1.0f);
    r3d_box_m(b, 1.0f, 54.0f, 1.0f, 16.0f, 12.0f, 11.0f, 0.0f, R3D_MAT_SKIN, skin, 1.0f);
    r3d_box_m(b, 2.0f, 47.0f, 7.0f, 14.0f, 13.0f, 4.0f, 0.0f, R3D_MAT_SKIN, beard, 1.0f);
    r3d_box_m(b, 1.0f, 60.0f, 1.0f, 28.0f, 4.0f, 16.0f, 0.0f, R3D_MAT_CLOTH, hat, 1.0f);
    r3d_box_m(b, 1.0f, 67.0f, 1.0f, 15.0f, 10.0f, 11.0f, 0.0f, R3D_MAT_CLOTH, hatL, 1.0f);
    r3d_box_m(b, 16.0f, 24.0f, 4.0f, 3.0f, 44.0f, 3.0f, 0.0f, R3D_MAT_WOOD, wood, 1.0f);
    r3d_box_m(b, 16.0f, 4.0f, 4.0f, 8.0f, 9.0f, 2.0f, 0.0f, R3D_MAT_METAL, metal, 1.0f);
}

static void build_arm(R3DBuf *b)
{
    static const Color coatL = { 78, 142, 122, 255 };
    static const Color skin = { 232, 184, 128, 255 };
    static const Color frame = { 70, 62, 52, 255 };
    static const Color glow = { 255, 220, 120, 255 };
    static const Color glowL = { 255, 244, 180, 255 };
    r3d_box_m(b, 0.0f, -8.0f, 0.0f, 6.0f, 16.0f, 6.0f, 0.0f, R3D_MAT_CLOTH, coatL, 1.0f);
    r3d_box_m(b, 2.0f, -18.0f, 2.0f, 5.0f, 8.0f, 5.0f, 0.0f, R3D_MAT_SKIN, skin, 1.0f);
    r3d_box_m(b, 6.0f, -25.0f, 2.0f, 7.0f, 9.0f, 6.0f, 0.0f, R3D_MAT_METAL, frame, 1.0f);
    r3d_box_m(b, 6.0f, -25.0f, 4.5f, 4.5f, 6.0f, 3.0f, 0.0f, R3D_MAT_FLAME, glow, 1.0f);
    r3d_box_m(b, 6.0f, -25.0f, 6.0f, 2.5f, 3.5f, 1.5f, 0.0f, R3D_MAT_FLAME, glowL, 1.0f);
}

static int make_bg_quad(int tex)
{
    if (tex <= 0) return 0;
    Hal3DVertex v[6];
    memset(v, 0, sizeof(v));
    static const float px[6] = { -0.5f, 0.5f, 0.5f, -0.5f, 0.5f, -0.5f };
    static const float py[6] = { -0.5f, -0.5f, 0.5f, -0.5f, 0.5f, 0.5f };
    static const float uu[6] = { 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, 0.0f };
    static const float vv[6] = { 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f };
    for (int i = 0; i < 6; i++)
    {
        v[i].x = px[i]; v[i].y = py[i]; v[i].z = 0.0f;
        v[i].nx = 0.0f; v[i].ny = 0.0f; v[i].nz = 1.0f;
        v[i].u = uu[i]; v[i].v = vv[i];
        v[i].color = WHITE;
    }
    Hal3DMeshDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.verts = v;
    desc.vertexCount = 6;
    desc.texture = tex;
    desc.lit = 0;
    return hal3d_mesh_create(&desc);
}

static int make_part(R3DBuf *b, int tex)
{
    if (b->count <= 0) { r3d_buf_free(b); return 0; }
    int mesh = r3d_buf_mesh(b, tex);
    s_vertCount += b->count;
    r3d_buf_free(b);
    if (mesh != 0) s_meshCount++;
    return mesh;
}

int title3d_init(void)
{
    if (s_ready) return 1;
    s_meshCount = s_vertCount = s_texCount = 0;
    s_tex = r3d_make_title_texture();
    if (s_tex == 0) return 0;
    s_texCount = 1;

    s_meshCount = 0; s_vertCount = 0; s_texCount = 1;
    for (int i = 0; i < BG_LAYERS; i++)
    {
        s_bgQuad[i] = 0; s_bgTex[i] = 0;
        if (bgLayer[i].id == 0) continue;
        int tx = hal3d_texture_existing(bgLayer[i].id);
        if (tx == 0) continue;
        int mq = make_bg_quad(tx);
        if (mq == 0) { hal3d_texture_destroy(tx); continue; }
        s_bgTex[i] = tx;
        s_bgQuad[i] = mq;
        s_meshCount++;
        s_vertCount += 6;
    }

    R3DBuf b;
    r3d_buf_init(&b); build_background(&b); s_meshBg = make_part(&b, s_tex);
    r3d_buf_init(&b); build_logo(&b); s_meshLogo = make_part(&b, s_tex);
    r3d_buf_init(&b); build_flame(&b); s_meshFlame = make_part(&b, s_tex);
    r3d_buf_init(&b); build_lamp(&b); s_meshLamp = make_part(&b, s_tex);
    r3d_buf_init(&b); build_hero(&b); s_meshHero = make_part(&b, s_tex);
    r3d_buf_init(&b); build_arm(&b); s_meshArm = make_part(&b, s_tex);
    if ((s_meshBg == 0) || (s_meshLogo == 0) || (s_meshFlame == 0) ||
        (s_meshLamp == 0) || (s_meshHero == 0) || (s_meshArm == 0))
    {
        title3d_shutdown();
        return 0;
    }

    /* keep the z=0 layout plane exactly mapped to 480x272 logical pixels despite yaw/pitch */
    float sx = 1.0f/cosf(T3_YAW);
    float sy = 1.0f/cosf(T3_PITCH);
    Matrix tneg = r3d_mat_translate(-240.0f, -136.0f, 0.0f);
    Matrix sc = r3d_mat_scale(sx, sy, 1.0f);
    Matrix tpos = r3d_mat_translate(240.0f + T3_FRAME_DX, 136.0f + T3_FRAME_DY, 0.0f);
    s_sceneM = r3d_mat_mul(r3d_mat_mul(tneg, sc), tpos);
    s_ready = 1;
    return 1;
}

void title3d_shutdown(void)
{
    for (int i = 0; i < BG_LAYERS; i++)
    {
        if (s_bgQuad[i]) hal3d_mesh_destroy(s_bgQuad[i]);
        if (s_bgTex[i]) hal3d_texture_destroy(s_bgTex[i]);
        s_bgQuad[i] = 0; s_bgTex[i] = 0;
    }
    if (s_meshBg) hal3d_mesh_destroy(s_meshBg);
    if (s_meshLogo) hal3d_mesh_destroy(s_meshLogo);
    if (s_meshFlame) hal3d_mesh_destroy(s_meshFlame);
    if (s_meshLamp) hal3d_mesh_destroy(s_meshLamp);
    if (s_meshHero) hal3d_mesh_destroy(s_meshHero);
    if (s_meshArm) hal3d_mesh_destroy(s_meshArm);
    if (s_tex) hal3d_texture_destroy(s_tex);
    s_meshBg = s_meshLogo = s_meshFlame = s_meshLamp = s_meshHero = s_meshArm = 0;
    s_tex = 0;
    s_meshCount = s_vertCount = s_texCount = 0;
    s_ready = 0;
}

int title3d_mesh_count(void) { return s_meshCount; }
int title3d_vert_count(void) { return s_vertCount; }
int title3d_texture_count(void) { return s_texCount; }

/* Projects a 2D-layout point (lx,ly in 480x272 screen coordinates, y down, depth z)
 * through the same perspective camera + scene matrix used by title3d_render, so 2D pixel
 * art overlays (moss/vine, chains, torch, glows) stay pinned to the 3D diorama. */
int title3d_project(float t, float lx, float ly, float z, float *ox, float *oy, float *scale)
{
    float yaw = T3_YAW + 0.030f*sinf(t*0.13f);
    float pitch = T3_PITCH + 0.012f*sinf(t*0.17f);
    float cp = cosf(pitch), sp = sinf(pitch);
    float cy = cosf(yaw), sy = sinf(yaw);
    float vx = lx, vy = 272.0f - ly, vz = z;
    float wx = vx*s_sceneM.m0 + vy*s_sceneM.m4 + vz*s_sceneM.m8 + s_sceneM.m12;
    float wy = vx*s_sceneM.m1 + vy*s_sceneM.m5 + vz*s_sceneM.m9 + s_sceneM.m13;
    float wz = vx*s_sceneM.m2 + vy*s_sceneM.m6 + vz*s_sceneM.m10 + s_sceneM.m14;
    float cpx = 240.0f + sy*cp*T3_DIST;
    float cpy = 136.0f + sp*T3_DIST;
    float cpz = cy*cp*T3_DIST;
    float fwx = 240.0f - cpx, fwy = 136.0f - cpy, fwz = -cpz;
    float fl = sqrtf(fwx*fwx + fwy*fwy + fwz*fwz);
    if (fl < 0.0001f) return 0;
    fwx /= fl; fwy /= fl; fwz /= fl;
    float rxv = -fwz, rzv = fwx;
    float rl = sqrtf(rxv*rxv + rzv*rzv);
    if (rl < 0.0001f) return 0;
    rxv /= rl; rzv /= rl;
    float uxv = -rzv*fwy;
    float uyv = rzv*fwx - rxv*fwz;
    float uzv = rxv*fwy;
    float dxp = wx - cpx, dyp = wy - cpy, dzp = wz - cpz;
    float xc = dxp*rxv + dzp*rzv;
    float yc = dxp*uxv + dyp*uyv + dzp*uzv;
    float zc = dxp*fwx + dyp*fwy + dzp*fwz;
    if (zc < 1.0f) return 0;
    float tanHalf = tanf(T3_FOV*0.5f*DEG2RAD);
    float aspect = 480.0f/272.0f;
    if (ox != NULL) *ox = 240.0f + (xc/zc)/(tanHalf*aspect)*240.0f;
    if (oy != NULL) *oy = 136.0f - (yc/zc)/tanHalf*136.0f;
    if (scale != NULL)
        *scale = (136.0f/(zc*tanHalf))*((s_sceneM.m0 + s_sceneM.m5)*0.5f);
    return 1;
}

int title3d_render(float t, int frame)
{
    if (!s_ready) return 0;

    float wind = title_wind_at(t);
    float windAbs = fabsf(wind);
    float flash = title_flash_at(t);
    (void)flash;

    int inCredits = (gameState == GS_CREDITS);
#if CAVE_INTERP
    float credIn = rCreditsIntro;
#else
    float credIn = creditsIntro;
#endif
    float introP = clampf(credIn/0.75f, 0.0f, 1.0f);
    float introE = inCredits? (introP*introP*introP) : 0.0f;
    int logoOn = (!inCredits) || (introP < 1.0f);
    float logoSlideY = inCredits? -260.0f*introE : 0.0f;

    float env = 0.78f + 0.22f*sinf(t*0.9f + 0.4f);
    int qx = (int)floorf(env*(1.7f*sinf(t*3.4f) + 0.8f*sinf(t*6.7f + 1.3f)) + 0.5f);
    int qy = (int)floorf(env*(1.2f*sinf(t*4.1f + 0.5f) + 0.55f*sinf(t*7.9f + 2.1f)) + 0.5f);
    float logoFx = (float)qx + wind*2.6f;
    float logoFy = (float)qy + logoSlideY + wind*0.8f +
                   ((windAbs > 0.55f)? 0.8f*sinf(t*24.0f)*(windAbs - 0.55f) : 0.0f);

    float lampAng = title_lamp_angle();

    float cfflick = 0.90f + 0.06f*sinf(t*12.7f) + 0.04f*sinf(t*27.3f + 1.7f) + 0.03f*sinf(t*5.1f + 0.6f);
    float cfk = clampf(cfflick, 0.78f, 1.00f);
    float flameSy = 0.86f + 0.30f*(cfk - 0.78f)/0.22f;
    float flameSx = 0.94f + 0.10f*sinf(t*19.0f + 0.6f);

    float ct = fmodf(t, 11.0f);
    float armAng;
    float bob;
    if (ct < 2.4f)
    {
        armAng = -0.06f + 0.05f*sinf(t*2.0f);
        bob = 0.55f*sinf(t*2.0f);
    }
    else if (ct < 4.8f)
    {
        armAng = -2.25f + 0.14f*sinf(t*24.0f);
        bob = 0.25f*sinf(t*18.0f);
    }
    else if (ct < 6.8f)
    {
        armAng = -0.55f;
        bob = 0.20f;
    }
    else if (ct < 8.8f)
    {
        armAng = 0.22f;
        bob = 0.15f;
    }
    else
    {
        armAng = -0.06f + 0.05f*sinf(t*2.0f);
        bob = 0.55f*sinf(t*2.0f);
    }

    Hal3DCamera cam;
    memset(&cam, 0, sizeof(cam));
    cam.cx = 240.0f; cam.cy = 136.0f; cam.cz = 0.0f;
    cam.fovy = T3_FOV;
    cam.aspect = 480.0f/272.0f;
    cam.yaw = T3_YAW + 0.030f*sinf(t*0.13f);
    cam.pitch = T3_PITCH + 0.012f*sinf(t*0.17f);
    cam.dist = T3_DIST;
    cam.perspective = 1;

    hal_screen_begin();
    drawTitle3DBackdrop2D(t, frame);
    hal_screen_end();

    hal3d_begin(&cam);

    /* 3D parallax planes built from the existing 2D backdrop layer textures (far/mid/frame/
     * foreground strips), scrolling at the same depth-cued speeds as the 2D title. */
    {
        static const float bgZ[BG_LAYERS] = { -190.0f, -130.0f, -80.0f };
        static const float bgFactor[BG_LAYERS] = { 0.10f, 0.28f, 0.55f };
        static const float bgDrift[BG_LAYERS] = { 2.0f, 4.0f, 7.0f };
        float camTitle = (100.0f + 70.0f*sinf(t*0.10f)) * (3.0f/ZOOM);
        for (int layer = 0; layer < BG_LAYERS; layer++)
        {
            if (!s_bgQuad[layer]) continue;
            float z = bgZ[layer];
            float persp = (T3_DIST - z)/T3_DIST;
            float tileW = (float)BG_TILE_W * persp * 1.15f;
            float tileH = 272.0f * persp * 1.15f;
            float scroll = camTitle*ZOOM*bgFactor[layer] + t*bgDrift[layer]*ZOOM;
            float off = fmodf(scroll, tileW);
            if (off < 0.0f) off += tileW;
            for (int k = -1; k <= 1; k++)
            {
                float cx = 240.0f + (float)k*tileW - off;
                Matrix sc = r3d_mat_scale(tileW, tileH, 1.0f);
                Matrix tr = r3d_mat_translate(cx, 136.0f, z);
                Matrix tf2 = r3d_mat_mul(r3d_mat_mul(sc, tr), s_sceneM);
                hal3d_mesh_draw(s_bgQuad[layer], (const float *)&tf2, WHITE, HAL3D_DRAW_ALPHA | HAL3D_DRAW_NO_DEPTH);
            }
        }
    }

    Matrix tf = s_sceneM;
    hal3d_mesh_draw(s_meshBg, (const float *)&tf, WHITE, 0);

    if (logoOn)
    {
        Matrix obj = r3d_mat_translate(logoFx, -logoFy, 0.0f);
        Matrix lid = r3d_mat_mul(obj, s_sceneM);
        hal3d_mesh_draw(s_meshLogo, (const float *)&lid, WHITE, 0);
    }

    if (s_meshFlame)
    {
        Matrix sc = r3d_mat_scale(flameSx, flameSy, 1.0f);
        Matrix tr = r3d_mat_translate(372.0f, 20.0f, 2.0f);
        Matrix ft = r3d_mat_mul(r3d_mat_mul(sc, tr), s_sceneM);
        hal3d_mesh_draw(s_meshFlame, (const float *)&ft, WHITE, 0);
    }

    if (s_meshLamp)
    {
        Matrix rz = r3d_mat_rot_z(lampAng);
        Matrix tr = r3d_mat_translate(48.0f, 260.0f, 12.0f);
        Matrix lt = r3d_mat_mul(r3d_mat_mul(rz, tr), s_sceneM);
        hal3d_mesh_draw(s_meshLamp, (const float *)&lt, WHITE, 0);
    }

    if (s_meshHero)
    {
        Matrix base = r3d_mat_translate(441.0f, 20.0f + bob, 5.0f);
        Matrix ht = r3d_mat_mul(base, s_sceneM);
        hal3d_mesh_draw(s_meshHero, (const float *)&ht, WHITE, 0);
        if (s_meshArm)
        {
            Matrix sh = r3d_mat_translate(12.0f, 40.0f, 6.0f);
            Matrix rz = r3d_mat_rot_z(armAng);
            Matrix at = r3d_mat_mul(r3d_mat_mul(r3d_mat_mul(rz, sh), base), s_sceneM);
            hal3d_mesh_draw(s_meshArm, (const float *)&at, WHITE, 0);
        }
    }

    hal3d_end();

    hal_screen_begin();
    drawTitle3DOverlay2D(t, frame);
    hal_screen_end();
    return 1;
}

#endif /* CAVE_RENDER3D */

#include "cave.h"
#include "hal/hal.h"

/* ------------------------------------------------------------------------------------------
 * Title screen: rock-lettered "CREEPY CRAWLER" logo texture, a wall torch attached to its
 * right end with a trembling radial light + additive glow, rising embers, and the menu
 * (START GAME / OPTIONS / CREDITS / HIGH SCORE).
 * ---------------------------------------------------------------------------------------- */



static const char *const G_C[7] = { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." };
static const char *const G_R[7] = { "####.", "#...#", "#...#", "####.", "#..#.", "#...#", "#...#" };
static const char *const G_E[7] = { "#####", "#....", "#....", "####.", "#....", "#....", "#####" };
static const char *const G_P[7] = { "####.", "#...#", "#...#", "####.", "#....", "#....", "#...." };
static const char *const G_Y[7] = { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." };
static const char *const G_A[7] = { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" };
static const char *const G_V[7] = { "#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.." };
static const char *const G_N[7] = { "#...#", "##..#", "##..#", "#.#.#", "#..##", "#..##", "#...#" };
static const char *const G_L[7] = { "#....", "#....", "#....", "#....", "#....", "#....", "#####" };
static const char *const G_W[7] = { "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#." };

const char *const *titleGlyph(char ch)
{
    switch (ch)
    {
        case 'C': return G_C;
        case 'R': return G_R;
        case 'E': return G_E;
        case 'P': return G_P;
        case 'Y': return G_Y;
        case 'A': return G_A;
        case 'V': return G_V;
        case 'N': return G_N;
        case 'L': return G_L;
        case 'W': return G_W;
        default: return NULL;
    }
}

/* title logo text and per-line glyph geometry: line 0 "CREEPY" uses 3x3-px stones
 * (6x6 px on screen); line 1 "CRAWLER" keeps the big 4x4-px stones (8x8 px on screen) and
 * shakes like an earthquake. Both lines are centred, advances tightened so letters nearly
 * touch (CREEPY 16, CRAWLER 21 texels), and CREEPY is seated directly on CRAWLER
 * (line tops y=46/92) sharing its quake translation. */
static const char *const TITLE_LINES[2] = { "CREEPY", "CRAWLER" };
static const int TITLE_BS[2] = { 3, 4 };     // stone block size (texels)
static const int TITLE_ADV[2] = { 16, 21 };  // glyph advance (both lines tightened so letters nearly touch)
static const int TITLE_GY[2] = { 2, 33 };    // glyph top row in the texture
#if !defined(CAVE_TEST)
static const int TITLE_SY[2] = { 1, 32 };    // letter sprite src y (glyph top - 1)
static const int TITLE_SH[2] = { 23, 31 };   // letter sprite src height (glyph h + 2)
static const int TITLE_SW[2] = { 17, 22 };   // letter sprite src width (glyph w + 2)
#endif

void buildTitleTexture(void)
{
    static unsigned char mask[TITLE_H][TITLE_W];
    memset(mask, 0, sizeof(mask));
    for (int li = 0; li < 2; li++)
    {
        const int BS = TITLE_BS[li];   // stone block size (px; drawn 2x on screen)
        const int ADV = TITLE_ADV[li]; // glyph advance (per line)
        int len = (int)strlen(TITLE_LINES[li]);
        int totalW = (len - 1)*ADV + 5*BS;
        int startX = (TITLE_W - totalW)/2;
        for (int ci = 0; ci < len; ci++)
        {
            const char *const *g = titleGlyph(TITLE_LINES[li][ci]);
            if (g == NULL) continue;
            for (int r = 0; r < 7; r++)
                for (int c = 0; c < 5; c++)
                {
                    if (g[r][c] != '#') continue;
                    int bx = startX + ci*ADV + c*BS;
                    int by = TITLE_GY[li] + r*BS;
                    // each glyph block is a rounded pebble: cut 2-4 of its corner
                    // texels at random so no two stones have the same roundish shape
                    unsigned int n = hash32((unsigned)((ci*6 + c)*73 + r*151 + li*211 + 11));
                    unsigned int cc = (n >> 4) & 15u;
                    int nc = (int)((cc & 1u) + ((cc >> 1) & 1u) + ((cc >> 2) & 1u) + ((cc >> 3) & 1u));
                    if (nc < 2) cc |= ((n >> 12) & 1u)? 0x9u : 0x6u;
                    for (int y = 0; y < BS; y++)
                        for (int x = 0; x < BS; x++)
                        {
                            if (((x == 0) && (y == 0) && (cc & 1u)) ||
                                ((x == BS - 1) && (y == 0) && (cc & 2u)) ||
                                ((x == 0) && (y == BS - 1) && (cc & 4u)) ||
                                ((x == BS - 1) && (y == BS - 1) && (cc & 8u))) continue;
                            if ((by + y < TITLE_H) && (bx + x < TITLE_W)) mask[by + y][bx + x] = 1;
                        }
                }
        }
    }
    Image img = GenImageColor(TITLE_W, TITLE_H, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < TITLE_H; y++)
        for (int x = 0; x < TITLE_W; x++)
        {
            if (!mask[y][x]) continue;
            // which line/block does this pixel belong to?
            int li = (y < 32)? 0 : 1;
            int BS = TITLE_BS[li];
            int ADV = TITLE_ADV[li];
            int len = (int)strlen(TITLE_LINES[li]);
            int totalW = (len - 1)*ADV + 5*BS;
            int startX = (TITLE_W - totalW)/2;
            int rx = x - startX;
            int ry = y - TITLE_GY[li];
            int bx = ((rx % BS) + BS) % BS;
            int by = ((ry % BS) + BS) % BS;
            int bi = (rx - bx)/BS, bj = (ry - by)/BS;
            unsigned int n = hash32((unsigned)(bi*73 + bj*151 + li*211 + 11));
            int var = (int)(n & 15u) - 7;
            Color c;
            if (by == 0) c = (Color){ 208, 216, 234, 255 };
            else if (by == 1) c = (Color){ 178, 186, 204, 255 };
            else if (by == BS - 1) c = (Color){ 58, 62, 78, 255 };
            else if (bx == 0) c = (Color){ 182, 190, 208, 255 };
            else if (bx == BS - 1) c = (Color){ 78, 82, 100, 255 };
            else if ((bx == 1) && (by == 1)) c = (Color){ 230, 238, 252, 255 };
            else c = mixc((Color){ 108, 113, 132, 255 }, (Color){ 140, 146, 166, 255 },
                          (float)((n >> 8) & 255u)/255.0f);
            if ((by > 0) && (by < BS - 1) && (bx > 0) && (bx < BS - 1))
            {
                c.r = (unsigned char)((int)c.r + var);
                c.g = (unsigned char)((int)c.g + var);
                c.b = (unsigned char)((int)c.b + var);
                if (((n >> 4) & 31u) == 3u) c = (Color){ 70, 74, 92, 255 };
                if (((n >> 10) & 127u) == 5u) c = (Color){ 168, 174, 194, 255 };
            }
            if ((by == 0) && (((n >> 6) & 15u) == 0u)) c = (Color){ 122, 180, 112, 255 };
            p[y*TITLE_W + x] = c;
        }
    // dark rock outline around the letter shapes
    for (int y = 1; y < TITLE_H - 1; y++)
        for (int x = 1; x < TITLE_W - 1; x++)
        {
            if (mask[y][x]) continue;
            if (mask[y - 1][x] || mask[y + 1][x] || mask[y][x - 1] || mask[y][x + 1])
                p[y*TITLE_W + x] = (Color){ 22, 20, 28, 255 };
        }
    hal_texture_format(CAVE_TEX_5551);
    titleTex = LoadTextureFromImage(img);
    hal_texture_format(CAVE_TEX_8888);
    SetTextureFilter(titleTex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
}

#if !defined(CAVE_TEST)
#define CREDITS_INTRO_DUR 0.75f

#if CAVE_INTERP
void render_title_snapshot(void)
{
    rprevCreditsIntro = creditsIntro;
    rprevCreditsScroll = creditsScroll;
    rprevTitleWindTravel = titleWindTravel;
}
void render_title_prepare(float a, int lerpOk)
{
    if (lerpOk)
    {
        rCreditsIntro = rprevCreditsIntro + (creditsIntro - rprevCreditsIntro)*a;
        rCreditsScroll = rprevCreditsScroll + (creditsScroll - rprevCreditsScroll)*a;
        rTitleWindTravel = rprevTitleWindTravel + (titleWindTravel - rprevTitleWindTravel)*a;
    }
    else
    {
        rCreditsIntro = creditsIntro;
        rCreditsScroll = creditsScroll;
        rTitleWindTravel = titleWindTravel;
    }
}
#define DRAW_CREDITS_INTRO rCreditsIntro
#define DRAW_CREDITS_SCROLL rCreditsScroll
#define DRAW_TITLE_WIND_TRAVEL rTitleWindTravel
#else
#define DRAW_CREDITS_INTRO creditsIntro
#define DRAW_CREDITS_SCROLL creditsScroll
#define DRAW_TITLE_WIND_TRAVEL titleWindTravel
#endif

/* 1D gradient (Perlin) noise for the title wind force: smooth, deterministic, ~[-1,1] */
static float titleNoise1(float x)
{
    float xi = floorf(x), xf = x - xi;
    int i = (int)xi;
    float g0 = (float)(hash32((unsigned)(i)*374761393u + 668265263u) & 0xFFFFu)/32767.5f - 1.0f;
    float g1 = (float)(hash32((unsigned)(i + 1)*374761393u + 668265263u) & 0xFFFFu)/32767.5f - 1.0f;
    float u = xf*xf*xf*(xf*(xf*6.0f - 15.0f) + 10.0f);
    float a = g0*xf, b = g1*(xf - 1.0f);
    return (a + (b - a)*u)*2.0f;
}

/* dynamic 1D title wind: slow gust base + mid breeze + fast flutter, signed (+ = blowing
 * right, - = blowing left) and soft-clamped to [-1, 1] */
static float titleWindAt(float t)
{
    float w = 0.58f*titleNoise1(t*0.33f + 3.1f) + 0.30f*titleNoise1(t*1.05f + 17.3f) + 0.16f*titleNoise1(t*2.70f + 41.9f);
    if (w > 1.0f) w = 1.0f; else if (w < -1.0f) w = -1.0f;
    return w;
}

void updateTitle(float dt, const CaveInput *in, float t)
{
    if (gameState == GS_CREDITS)
    {
        creditsIntro += dt;
        if (creditsIntro >= CREDITS_INTRO_DUR)
        {
            if (!creditsFontSmooth)
            {
                SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_BILINEAR);
                creditsFontSmooth = 1;
            }
            creditsScroll += dt;
        }
    }
    else
    {
        if (creditsFontSmooth)
        {
            SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_POINT);
            creditsFontSmooth = 0;
        }
        creditsIntro = 0.0f;
        creditsScroll = 0.0f;
    }
    titleWindTravel += titleWindAt(t)*200.0f*dt;
    // thunder crack-boom on each lightning strike: the flash in drawTitleScreen uses
    // cyc = fmod(t + 1.7, 5.2) and a double strike 0.22 s later; the synthesized thunder
    // starts with the first crack and rolls into the boom (SOUND FX must be enabled)
    {
        static int lastStrike = -2;
        int strike = (int)floorf((t + 1.7f)/5.2f);
        if (lastStrike == -2) lastStrike = strike;
        else if (strike != lastStrike)
        {
            if (strike > lastStrike) audio_play_thunder();
            lastStrike = strike;
        }
    }
    static int prevUp = 0, prevDown = 0, prevLeft = 0, prevRight = 0;
    int up = in->up && !prevUp;
    int down = in->down && !prevDown;
    int left = in->left && !prevLeft;
    int right = in->right && !prevRight;
    int confirm = in->jumpPressed || in->nextPressed;
    int back = in->backPressed;
    prevUp = in->up; prevDown = in->down; prevLeft = in->left; prevRight = in->right;

    if (gameState == GS_TITLE)
    {
#if CAVE_TITLE_BACK_QUITS
        if (back)
        {
            TraceLog(LOG_INFO, "CAVE quit requested");
            hal_request_quit();
            return;
        }
#endif
        if (up) { menuSel = (menuSel + 3) & 3; audio_play_coin(); }
        if (down) { menuSel = (menuSel + 1) & 3; audio_play_coin(); }
        if (confirm)
        {
            if (menuSel == 0) { startNewRun(); return; }
            else if (menuSel == 1) { optSel = 0; gameState = GS_OPTIONS; }
            else if (menuSel == 2) { creditsScroll = 0.0f; creditsIntro = 0.0f; gameState = GS_CREDITS; }
            else gameState = GS_HIGHSCORE;
            audio_play_coin();
        }
    }
    else if ((gameState == GS_HIGHSCORE) || (gameState == GS_CREDITS))
    {
        if (confirm || back)
        {
            if (creditsFontSmooth)
            {
                SetTextureFilter(GetFontDefault().texture, TEXTURE_FILTER_POINT);
                creditsFontSmooth = 0;
            }
            creditsIntro = 0.0f;
            creditsScroll = 0.0f;
            gameState = GS_TITLE;
        }
    }
    else if (gameState == GS_OPTIONS)
    {
        if (back) { gameState = GS_TITLE; return; }
        if (up) { optSel = (optSel + 3) % 4; audio_play_coin(); }
        if (down) { optSel = (optSel + 1) % 4; audio_play_coin(); }
        int toggle = ((optSel < 3) && (left || right));
        if (confirm)
        {
            if (optSel < 3) toggle = 1;
            else { gameState = GS_TITLE; return; }
        }
        if (toggle)
        {
            if (optSel == 0) { musicEnabled = !musicEnabled; audio_apply_settings(); }
            else if (optSel == 1) { sfxEnabled = !sfxEnabled; audio_apply_settings(); }
            else if (optSel == 2) hudBarEnabled = !hudBarEnabled;
            audio_play_coin();
        }
    }
}

typedef struct { float cx, cy, rot; } TitleLetterXf;

static TitleLetterXf titleLetterXf(int li, int ci, float xoff, float yoff);

static void titleLetterTop(int li, int ci, float xoff, float yoff, float *tx, float *ty)
{
    TitleLetterXf xf = titleLetterXf(li, ci, xoff, yoff);
    float h = (float)TITLE_SH[li]*2.0f;
    float a = xf.rot*0.01745329f;
    *tx = xf.cx + (h*0.5f)*sinf(a);
    *ty = xf.cy - (h*0.5f)*cosf(a);
}

/* Per-letter placement of the rock logo: every letter leans a random 2.0-5.5 deg left or
 * right and sits a random 1.0-2.5 px up or down, so the words read as hand-stacked stone. */
static TitleLetterXf titleLetterXf(int li, int ci, float xoff, float yoff)
{
    const int BS = TITLE_BS[li], ADV = TITLE_ADV[li];
    int len = (int)strlen(TITLE_LINES[li]);
    int startX = (TITLE_W - (len*ADV - BS))/2;
    int gx = startX + ci*ADV;
    int sy = TITLE_SY[li];
    int sw = TITLE_SW[li], sh = TITLE_SH[li];
    float w = (float)sw*2.0f, h = (float)sh*2.0f;
    float dx = -16.0f + (float)(gx - 1)*2.0f + xoff;
    float dy = ((li == 0)? (46.0f + (float)sy*2.0f) : (92.0f + (float)(sy - 32)*2.0f)) + yoff;
    unsigned int n = hash32((unsigned)(li*97 + ci*31 + 0x4u));
    float mag = 2.0f + 3.5f*((float)((n >> 16) & 255u)/255.0f);
    float tilt = ((n & 1u)? mag : -mag);
    float k = (float)sw/22.0f;
    float ox = (((float)((n >> 8) & 255u)/255.0f) - 0.5f)*2.6f*k;
    float om = (1.0f + 1.5f*((float)((n >> 8) & 255u)/255.0f))*k;
    float oy = (((n >> 24) & 1u)? om : -om);
    TitleLetterXf xf;
    xf.cx = dx + ox + w*0.5f;
    xf.cy = dy + oy + h*0.5f;
    xf.rot = tilt;
    return xf;
}

static void titleLetter(int li, int ci, float xoff, float yoff)
{
    const int BS = TITLE_BS[li], ADV = TITLE_ADV[li];
    if (TITLE_LINES[li][ci] == ' ') return;
    int len = (int)strlen(TITLE_LINES[li]);
    int startX = (TITLE_W - (len*ADV - BS))/2;
    int gx = startX + ci*ADV;
    int sy = TITLE_SY[li];
    int sw = TITLE_SW[li], sh = TITLE_SH[li];
    float w = (float)sw*2.0f, h = (float)sh*2.0f;
    TitleLetterXf xf = titleLetterXf(li, ci, xoff, yoff);
    DrawTexturePro(titleTex, (Rectangle){ (float)(gx - 1), (float)sy, (float)sw, (float)sh },
                   (Rectangle){ xf.cx, xf.cy, w, h },
                   (Vector2){ w*0.5f, h*0.5f }, xf.rot, WHITE);
}

/* decoration anchored to a tilted logo letter: follows the letter's offset and rotation */
static void titleSpriteOn(int li, int ci, Rectangle src, float x, float y, float xoff, float yoff)
{
    // rotate the anchor around the letter's un-shaken centre, then apply the same
    // translation as the letter/torch (xoff, yoff) so quaking words carry their decoration
    TitleLetterXf xf = titleLetterXf(li, ci, 0.0f, 0.0f);
    float w = src.width*2.0f, h = src.height*2.0f;
    float ax = x + w*0.5f, ay = y + h;
    float a = xf.rot*0.01745329f;
    float s = sinf(a), c = cosf(a);
    float rx = ax - xf.cx, ry = ay - xf.cy;
    float nx = xf.cx + rx*c - ry*s + xoff;
    float ny = xf.cy + rx*s + ry*c + yoff;
    DrawTexturePro(atlas, src, (Rectangle){ nx, ny, w, h },
                   (Vector2){ w*0.5f, h }, xf.rot, WHITE);
}

#define TITLE_CF_GX 372.0f
#define TITLE_CF_GY 252.0f
#define TITLE_CF_PHASE 1.3f
#define TITLE_FLOOR_Y 252.0f

#define TITLE_LAMP_AX 48.0f
#define TITLE_LAMP_AY 12.0f
#define TITLE_LAMP_CHAIN 22.0f
#define TITLE_LAMP_SIZE 30.0f

static void drawTitleCeilingTiles(void)
{
    // top-left ceiling ledge: 3 rock edge tiles at 2x art scale (48x48 px, cell top at
    // y=-24 so the underside cobbles show at y~0..18); right tile has its east face
    static const float cellX[3] = { 0.0f, 36.0f, 72.0f };
    static const int masks[3] = { 12, 4, 6 };   // S|W, S, S|E
    for (int i = 0; i < 3; i++)
        DrawTexturePro(atlas, rcRockEdge(masks[i], (i + 1) % 3),
                       (Rectangle){ cellX[i] - 6.0f, -24.0f - 6.0f, 48.0f, 48.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    // matching top-right ceiling ledge (west end rounded) carrying the chain to CRAWLER's R
    static const float cellXR[3] = { 372.0f, 408.0f, 444.0f };
    static const int masksR[3] = { 12, 4, 4 };  // S|W, S, S
    for (int i = 0; i < 3; i++)
        DrawTexturePro(atlas, rcRockEdge(masksR[i], (i + 2) % 3),
                       (Rectangle){ cellXR[i] - 6.0f, -24.0f - 6.0f, 48.0f, 48.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
}

static void drawTitleChain(float x0, float y0, float x1, float y1)
{
    // hanging chain drawn as a line of 2x2 grey links
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx*dx + dy*dy);
    int n = (int)(len/3.0f);
    if (n < 4) n = 4;
    if (n > 40) n = 40;
    for (int k = 0; k <= n; k++)
    {
        float u = (float)k/(float)n;
        int px = (int)floorf(x0 + dx*u);
        int py = (int)floorf(y0 + dy*u);
        DrawRectangle(px, py, 2, 2, (Color){ 112, 118, 134, 255 });
    }
}

static void drawTitleLamp(float ang, float tx, float ty)
{
    // long chain from the rock anchor down to the lamp's top ring, then the swinging lamp
    // body; drawn crisp after the lightmap so it hangs and swings over the title letters
    for (int k = 0; k <= 11; k++)
    {
        float u = (float)k/11.0f;
        int px = (int)floorf(TITLE_LAMP_AX + (tx - TITLE_LAMP_AX)*u);
        int py = (int)floorf(TITLE_LAMP_AY + (ty - TITLE_LAMP_AY)*u);
        DrawRectangle(px, py, 2, 2, (Color){ 112, 118, 134, 255 });
    }
    DrawTexturePro(atlas, rcLamp,
                   (Rectangle){ tx, ty, TITLE_LAMP_SIZE, TITLE_LAMP_SIZE },
                   (Vector2){ TITLE_LAMP_SIZE*0.5f, 0.0f }, -ang*57.29578f, WHITE);
}

static void drawTitleFloor(void)
{
    // rock floor ledge under the campfire and explorer: 5 tiles at 2x art scale (18-art
    // cell = 36 px, 24-art edge tile = 48 px with 6 px pad), top surface at y=252; the
    // left tile shows its west face (mask N|W = 9), the rest are top-only (mask N = 1)
    static const float cellX[5] = { 324.0f, 360.0f, 396.0f, 432.0f, 468.0f };
    for (int i = 0; i < 5; i++)
    {
        int mask = (i == 0)? 9 : 1;
        int variant = (i*2 + 1) % 3;
        DrawTexturePro(atlas, rcRockEdge(mask, variant),
                       (Rectangle){ cellX[i] - 6.0f, TITLE_FLOOR_Y - 6.0f, 48.0f, 48.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
}

static void drawTitleCampfireScene(float t)
{
    const float cfGX = TITLE_CF_GX, cfGY = TITLE_CF_GY, cfPhase = TITLE_CF_PHASE;
    const float wind = titleWindAt(t);
    DrawRectangle((int)cfGX - 18, (int)cfGY - 4, 36, 6, (Color){ 8, 8, 12, 120 });
    DrawRectangle((int)cfGX - 12, (int)cfGY + 1, 24, 3, (Color){ 8, 8, 12, 85 });
    for (int k = 0; k < 5; k++)
    {
        float per = 1.6f + 0.35f*(float)(k % 3);
        float ph = fmodf(t/per + cfPhase*0.73f + (float)k*0.29f, 1.0f);
        if (ph < 0.12f) continue;
        float u = (ph - 0.12f)/0.88f;
        float wob = sinf(t*1.8f + cfPhase + (float)k*2.1f + u*3.4f)*(2.0f + 9.0f*u) - 4.0f*u + wind*(4.0f + 14.0f*u);
        int px0 = (int)floorf(cfGX + wob);
        int py0 = (int)floorf(cfGY - 24.0f - u*38.0f);
        int sz = (u < 0.22f)? 2 : ((u < 0.62f)? 4 : 6);
        float fp = (u < 0.18f)? (u/0.18f) : (1.0f - (u - 0.18f)/0.82f);
        int a = (int)(155.0f*fp);
        if (a < 14) continue;
        int r = (int)(188.0f + (118.0f - 188.0f)*u);
        int g = (int)(170.0f + (116.0f - 170.0f)*u);
        int b = (int)(146.0f + (120.0f - 146.0f)*u);
        DrawRectangle(px0, py0, sz, sz, (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a });
        if (sz > 2)
            DrawRectangle(px0 + sz, py0 - 2, sz, sz,
                          (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)(a*2/3) });
    }
    for (int k = 0; k < 6; k++)
    {
        float per = 0.42f + 0.07f*(float)(k % 3);
        float ph = fmodf(t/per + cfPhase*0.41f + (float)k*0.37f, 1.0f);
        float wob = sinf(t*8.5f + cfPhase + (float)k*1.9f)*(2.0f + 3.5f*ph) + wind*(2.0f + 4.0f*ph);
        int lx0 = (int)floorf(cfGX - 8.0f + (float)(k % 4)*4.0f + wob);
        int ly0 = (int)floorf(cfGY - 14.0f - ph*(14.0f + 3.0f*(float)(k & 1)));
        int lw = (ph < 0.5f)? 4 : 2;
        int lh = (ph < 0.35f)? 6 : 4;
        int a = (int)(235.0f*(1.0f - ph*ph));
        int r = (int)(255.0f);
        int g = (int)(226.0f + (96.0f - 226.0f)*ph);
        int b = (int)(134.0f + (28.0f - 134.0f)*ph);
        DrawRectangle(lx0, ly0, lw, lh, (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a });
    }
    int cfFrm = ((int)(t*9.0f + cfPhase) & 1);
    DrawTexturePro(atlas, rcCamp[cfFrm], (Rectangle){ cfGX - 15.0f, cfGY - 30.0f, 30.0f, 30.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
}

static void drawTitleCampfireEmbers(float t)
{
    const float cfGX = TITLE_CF_GX, cfGY = TITLE_CF_GY, cfPhase = TITLE_CF_PHASE;
    for (int i = 0; i < 4; i++)
    {
        float ph = fmodf(t*0.45f + (float)i*0.263f + cfPhase*0.17f, 1.0f);
        if (ph < 0.06f) continue;
        float ex = cfGX + sinf((float)i*2.3f + t*2.7f + ph*3.1f)*(3.0f + 7.0f*ph) + titleWindAt(t)*9.0f*ph;
        float ey = cfGY - 22.0f - ph*26.0f;
        int a = (int)(220.0f*(1.0f - ph));
        if (a < 20) continue;
        DrawRectangle((int)ex, (int)ey, 2, 2,
                      (Color){ 255, (unsigned char)(196 - (int)(84.0f*ph)), 82, (unsigned char)a });
    }
}

static void drawTitleHero(float t)
{
    // idle cave-explorer hero standing at the bottom right of the title screen (mirrored
    // atlas frames 6..11, 3x = 54x72 px), drawn crisp after lighting, cycling idle postures:
    // stand -> scratch head -> looking up hand on hip -> resting on shovel -> stand
    float ct = fmodf(t, 11.0f);
    int hf;
    if (ct < 2.4f)
    {
        float bp = fmodf(t, 3.2f);                           // slow breathing stand
        hf = ((bp > 0.9f) && (bp < 2.3f))? 1 : 0;
    }
    else if (ct < 4.8f) hf = ((int)(t*8.0f) & 1)? 2 : 3;     // scratch head (hand jitter)
    else if (ct < 6.8f) hf = 4;                              // hand on hip, looking up
    else if (ct < 8.8f) hf = 5;                              // resting on shovel
    else hf = 0;                                             // back to stand
    DrawRectangle(418, 247, 44, 4, (Color){ 8, 8, 12, 150 });
    DrawRectangle(426, 251, 30, 3, (Color){ 8, 8, 12, 110 });
    DrawTexturePro(atlas, (Rectangle){ (float)((6 + hf)*20), 98.0f, 20.0f, 26.0f },
                   (Rectangle){ 411.0f, 175.0f, 60.0f, 78.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
}

static void drawTitleFog(float t, float wind, float flash)
{
    (void)wind;
    if (fogTex.id == 0) return;
    // three drifting mist bands behind the logo/hero (far high band, mid band, low floor
    // mist); each band tiles two 512-wide copies for a seamless wrap, scrolls slowly with
    // the accumulated wind travel and breathes vertically; lightning brightens the mist
    static const float bandY[3] = { 44.0f, 116.0f, 190.0f };
    static const float bandH[3] = { 72.0f, 90.0f, 82.0f };
    static const float bandSpd[3] = { 5.0f, 9.0f, 14.0f };
    static const float bandA[3] = { 38.0f, 52.0f, 64.0f };
    for (int b = 0; b < 3; b++)
    {
        float off = fmodf((float)b*173.0f + t*bandSpd[b] + DRAW_TITLE_WIND_TRAVEL*(0.22f + 0.10f*b), 512.0f);
        if (off < 0.0f) off += 512.0f;
        float yo = 3.0f*sinf(t*(0.35f + 0.15f*(float)b) + (float)b*1.7f);
        int a = (int)clampf(bandA[b] + 30.0f*flash, 0.0f, 132.0f);
        Color c = { 176, 194, 220, (unsigned char)a };
        float x0 = off - 512.0f;
        for (int k = 0; k < 2; k++)
            DrawTexturePro(fogTex, (Rectangle){ 0.0f, 0.0f, (float)FOG_W, (float)FOG_H },
                           (Rectangle){ x0 + (float)k*512.0f, bandY[b] + yo, 512.0f, bandH[b] },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, c);
    }
}


void drawTitleScreen(float t, int frame)
{
    (void)frame;
    // ---- lit scene: drifting cave backdrop + two-line rock title + attached torch ----
    // the title scene is screen-space (logo/menu/hero/torch do not use Camera2D zoom), so
    // compensate the backdrop parallax to keep its original ZOOM-3 drift speed and range
    const float tkz = 3.0f/ZOOM;
    const float wind = titleWindAt(t);
    const float windAbs = fabsf(wind);
    float saveX = camTX, saveY = camTY;
    camTX = (100.0f + 70.0f*sinf(t*0.10f))*tkz;
    camTY = 65.0f;
    drawBackdropGradient();

    // background rain: 140 slanted streaks drifting down behind the backdrop rock
    // silhouettes (drawn before the scrolling layers so the rock hides them). Two depth
    // groups (far: short, dim, slow; near: longer, brighter, faster) give the fall some
    // depth; each streak fades from a bright head to a faint tail. The rain always falls
    // down at a calm pace with a gentle consistent lean; wind only nudges it sideways a
    // little (never upward, never reversing the streak)
    for (int i = 0; i < 140; i++)
    {
        float s1 = hf((unsigned)i, 31u);
        float s2 = hf((unsigned)i, 73u);
        float s3 = hf((unsigned)i, 109u);
        int nearDrop = ((i & 3) != 0);
        float spd = nearDrop? (170.0f + 90.0f*s1) : (110.0f + 60.0f*s1);
        float drift = clampf(DRAW_TITLE_WIND_TRAVEL*0.25f, -3000.0f, 3000.0f) - t*(nearDrop? 36.0f : 22.0f);
        float rx = fmodf(s2*560.0f + (float)i*37.0f + drift + 6000.0f, 540.0f) - 30.0f;
        float ry = fmodf(s1*330.0f + t*spd + 6000.0f, 330.0f) - 26.0f;
        int segs = nearDrop? (4 + (int)(s3*3.0f)) : (2 + (int)(s3*2.0f));
        int baseA = nearDrop? (175 + (int)(80.0f*s2)) : (95 + (int)(70.0f*s2));
        float slant = -1.2f + clampf(wind, -1.0f, 1.0f)*0.4f + (s3 - 0.5f)*0.5f;
        for (int k = 0; k < segs; k++)
        {
            int px = (int)floorf(rx + (float)k*slant);
            int py = (int)floorf(ry + (float)k*3.0f);
            if ((px >= 0) && (px < 479) && (py >= 0) && (py < 269))
            {
                int fade = (baseA*(k + 1))/segs;    // k=0 is the faint tail, last is the bright head
                DrawRectangle(px, py, 1, 3, (Color){ 218, 234, 255, (unsigned char)fade });
            }
        }
    }
    drawBackdropLayers(t, tkz);

    // lightning flash envelope: a double-strike every ~5.2 s (first strike ~1.5 s after boot)
    float cyc = fmodf(t + 1.7f, 5.2f);
    float flash = 0.0f;
    if (cyc < 0.30f) { float q = 1.0f - cyc/0.30f; flash = q*q; }
    float c2 = cyc - 0.22f;
    if ((c2 >= 0.0f) && (c2 < 0.18f)) { float q = 1.0f - c2/0.18f; if (0.6f*q*q > flash) flash = 0.6f*q*q; }

    // drifting mist bands over the backdrop, behind the rock logo and menu
    drawTitleFog(t, wind, flash);

    // jagged lightning bolt behind the title during the flash
    if (flash > 0.22f)
    {
        int strike = (int)floorf((t + 1.7f)/5.2f);
        float bx = 80.0f + 280.0f*hf((unsigned)(strike*17 + 3), 9u);
        unsigned int seed = 0x1234567u + (unsigned)(strike*131 + 17);
        float yy = -4.0f;
        unsigned char ba = (unsigned char)clampf(255.0f*flash, 0.0f, 255.0f);
        for (int seg = 0; seg < 9; seg++)
        {
            seed = hash32(seed);
            float nx = bx + ((float)(seed & 255u)/255.0f - 0.5f)*48.0f;
            float ny = yy + 8.0f + (float)(hash32(seed + 7u) & 7u);
            int steps = (int)(ny - yy);
            for (int st = 0; st < steps; st++)
            {
                float u = (steps > 0)? (float)st/(float)steps : 0.0f;
                int px = (int)floorf(bx + (nx - bx)*u);
                int py = (int)floorf(yy + (float)st);
                if ((py >= 0) && (py < 272)) DrawRectangle(px, py, 2, 1, (Color){ 228, 238, 255, ba });
            }
            bx = nx; yy = ny;
            if (yy > 86.0f) break;
        }
    }

    // wind feedback layer: translucent horizontal gust streaks + blown leaves/debris
    // moving with the accumulated wind travel (direction and density scale with |wind|)
    if (windAbs > 0.08f)
    {
        for (int i = 0; i < 26; i++)
        {
            float r1 = hf((unsigned)i, 211u);
            float r2 = hf((unsigned)i, 227u);
            float r3 = hf((unsigned)i, 241u);
            float xp = fmodf(r2*560.0f + DRAW_TITLE_WIND_TRAVEL*(0.55f + 0.45f*r3), 560.0f);
            if (xp < 0.0f) xp += 560.0f;
            int len = (int)(8.0f + 22.0f*(0.35f + 0.65f*windAbs)*(0.5f + 0.5f*r3));
            int py = (int)floorf(24.0f + r1*224.0f);
            int a = (int)((16.0f + 54.0f*windAbs)*(0.5f + 0.5f*r2));
            int px = (int)floorf(xp - 40.0f);
            if ((px > -len) && (px < 480))
            {
                DrawRectangle(px, py, len, 1, (Color){ 150, 172, 205, (unsigned char)a });
                DrawRectangle(px + len/4, py - 1, len/2, 1, (Color){ 172, 192, 222, (unsigned char)(a*2/3) });
            }
        }
        for (int i = 0; i < 18; i++)
        {
            float r1 = hf((unsigned)i, 307u);
            float r2 = hf((unsigned)i, 313u);
            float r3 = hf((unsigned)i, 331u);
            float xp = fmodf(r3*540.0f + DRAW_TITLE_WIND_TRAVEL*(0.85f + 0.5f*r1), 540.0f);
            if (xp < 0.0f) xp += 540.0f;
            int px = (int)floorf(xp - 30.0f);
            int py = (int)floorf(150.0f + fmodf(r2*95.0f + t*(10.0f + 14.0f*r1) + 2000.0f, 95.0f));
            int a = (int)((50.0f + 130.0f*windAbs)*(0.4f + 0.6f*r1));
            if ((px > -4) && (px < 480))
            {
                Color lc = (i & 1)? (Color){ 118, 104, 66, (unsigned char)a } : (Color){ 86, 78, 48, (unsigned char)a };
                DrawRectangle(px, py, 3, 2, lc);
                DrawRectangle(px + 2, py + (i & 1), 1, 1, (Color){ 142, 126, 82, (unsigned char)a });
            }
        }
    }

    // hanging oil lamp under the top-left ceiling ledge (swings on its chain + wind push);
    // rendered before the lightmap and kept on screen during CREDITS too
    float lampAng = 0.30f*sinf(t*2.6f + 0.7f) + 0.09f*sinf(t*5.6f + 1.2f)
                  + clampf(wind*0.62f, -0.65f, 0.65f) + 0.05f*wind*sinf(t*9.0f);
    lampAng = clampf(lampAng, -0.9f, 0.9f);
#if CAVE_LIGHTS
    float lampFlick = 0.93f + 0.05f*sinf(t*9.7f + 0.4f) + 0.035f*sinf(t*21.3f + 0.8f) + 0.025f*sinf(t*4.1f + 0.2f);
    float lampK = clampf(lampFlick, 0.78f, 1.00f);
    unsigned char lgc = (unsigned char)clampf(150.0f*lampK, 0.0f, 255.0f);
    unsigned char lbc = (unsigned char)clampf(62.0f*lampK, 0.0f, 255.0f);
    float lampR = 175.0f*lampFlick;
#endif
    float lampTx = TITLE_LAMP_AX + sinf(lampAng)*TITLE_LAMP_CHAIN;
    float lampTy = TITLE_LAMP_AY + cosf(lampAng)*TITLE_LAMP_CHAIN;
#if CAVE_LIGHTS
    float lampLx = TITLE_LAMP_AX + sinf(lampAng)*(TITLE_LAMP_CHAIN + 16.0f) + 1.5f*sinf(t*12.0f);
    float lampLy = TITLE_LAMP_AY + cosf(lampAng)*(TITLE_LAMP_CHAIN + 16.0f) + 1.0f*sinf(t*15.0f);
#endif
    drawTitleCeilingTiles();

    // right-side rock floor ledge + campsite campfire scene (left of the hero); rendered
    // before the lightmap and kept on screen during CREDITS too
    drawTitleFloor();
    drawTitleCampfireScene(t);
#if CAVE_LIGHTS
    const float cfGX = TITLE_CF_GX, cfGY = TITLE_CF_GY, cfPhase = TITLE_CF_PHASE;
    float cfflick = 0.90f + 0.06f*sinf(t*12.7f) + 0.04f*sinf(t*27.3f + 1.7f) + 0.03f*sinf(t*5.1f + 0.6f);
    float cfk = clampf(cfflick, 0.78f, 1.00f);
    unsigned char cgc = (unsigned char)clampf(146.0f*cfk, 0.0f, 255.0f);
    unsigned char cbc = (unsigned char)clampf(54.0f*cfk, 0.0f, 255.0f);
    float cfr0 = 178.0f*cfflick;
    float cfLx = cfGX + 2.5f*sinf(t*15.0f + 2.1f*cfPhase) + 1.2f*sinf(t*33.0f + cfPhase);
    float cfLy = (cfGY - 20.0f) + 1.8f*sinf(t*12.0f + 1.3f*cfPhase);
#endif

    // credits transition: selecting CREDITS slides the menu out to the left and scrolls
    // the hanging rock logo (chains, decorations, torch) up out of the screen; both use
    // cubic ease-in so they accelerate from rest, then the credits text starts scrolling
    int inCredits = (gameState == GS_CREDITS);
    float introP = clampf(DRAW_CREDITS_INTRO/CREDITS_INTRO_DUR, 0.0f, 1.0f);
    float introE = inCredits? (introP*introP*introP) : 0.0f;
    int logoOn = (!inCredits) || (introP < 1.0f);
    float logoSlideY = inCredits? -260.0f*introE : 0.0f;
    float menuSlideX = inCredits? -320.0f*introE : 0.0f;
    float torchFade = inCredits? (1.0f - introE) : 1.0f;

    // "CRAWLER" shakes slightly like a small earthquake; "CREEPY" sits on top of CRAWLER
    // and moves along with the same quake translation (logoFx, logoFy)
    float env = 0.78f + 0.22f*sinf(t*0.9f + 0.4f);
    int qx = (int)floorf(env*(1.7f*sinf(t*3.4f) + 0.8f*sinf(t*6.7f + 1.3f)) + 0.5f);
    int qy = (int)floorf(env*(1.2f*sinf(t*4.1f + 0.5f) + 0.55f*sinf(t*7.9f + 2.1f)) + 0.5f);
    float logoFx = (float)qx, logoFy = (float)qy + logoSlideY;
    // wind pushes the whole logo downwind and adds a small flutter in strong gusts
    logoFx += wind*2.6f;
    logoFy += wind*0.8f + ((windAbs > 0.55f)? 0.8f*sinf(t*24.0f)*(windAbs - 0.55f) : 0.0f);

    const float tX = 382.0f + logoFx, tY = 105.0f + logoFy;
    if (logoOn)
    {
        // line 1 of the rock logo: "CREEPY" (smaller 6 px stones, tightened so letters nearly
        // touch, seated on top of CRAWLER and quaking with it)
        if (titleTex.id != 0)
        {
            for (int ci = 0; ci < 6; ci++) titleLetter(0, ci, logoFx, logoFy);
        }
        // vegetation + skeletons resting on the "CREEPY" rock letters, following the tilt of
        // the letter they sit on and the shared quake
        titleSpriteOn(0, 0, rcMoss[0], 144.0f, 38.0f, logoFx, logoFy);                    // moss on C
        titleSpriteOn(0, 1, rcMoss[1], 174.0f, 38.0f, logoFx, logoFy);                    // moss on R
        titleSpriteOn(0, 2, rcGrass[0], 205.0f, 14.0f, logoFx, logoFy);                   // grass tuft on first E
        titleSpriteOn(0, 5, rcSkel[0], 298.0f, 22.0f, logoFx, logoFy);                    // skeleton lying across Y
        // chains from the two ceiling ledges down to CRAWLER's C and final R (drawn behind
        // the rock letters; follow the quake with the letters)
        {
            float ctx, cty, rtx, rty;
            titleLetterTop(1, 0, logoFx, logoFy, &ctx, &cty);
            titleLetterTop(1, 6, logoFx, logoFy, &rtx, &rty);
            drawTitleChain(108.0f, 18.0f + logoSlideY, ctx, cty);
            drawTitleChain(402.0f, 18.0f + logoSlideY, rtx, rty);
        }
        if (titleTex.id != 0)
        {
            for (int ci = 0; ci < 7; ci++) titleLetter(1, ci, logoFx, logoFy);
        }
        titleSpriteOn(1, 0, rcMoss[0], 94.0f, 94.0f, logoFx, logoFy);                      // moss on C
        titleSpriteOn(1, 3, rcMoss[1], 220.0f, 94.0f, logoFx, logoFy);                     // moss on W
        titleSpriteOn(1, 4, rcVine[1], 260.0f, 92.0f, logoFx, logoFy);                     // vine over L
        titleSpriteOn(1, 5, rcGrass[1], 306.0f, 62.0f, logoFx, logoFy);                    // fern on E
        titleSpriteOn(1, 6, rcMoss[0], 346.0f, 94.0f, logoFx, logoFy);                     // moss on last R

        // wall torch attached to the right end of "CRAWLER" (shakes with the word)
        int tf = ((int)(t*9.0f) & 1);
        DrawTexturePro(atlas, rcWallTorch[tf], (Rectangle){ tX, tY, 36.0f, 36.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    // trembling torch light: stronger flicker + position jitter + radius pulse; during
    // the CREDITS transition the light rides up with the logo and fades out with it
    float lx = tX + 26.0f, ly = tY + 6.0f;
#if CAVE_LIGHTS
    float flick = 0.90f + 0.07f*sinf(t*11.3f) + 0.05f*sinf(t*26.7f + 0.8f) + 0.035f*sinf(t*4.7f + 0.3f);
    float k = clampf(flick, 0.72f, 1.00f);
    unsigned char gc = (unsigned char)clampf(150.0f*k, 0.0f, 255.0f);
    unsigned char bc = (unsigned char)clampf(62.0f*k, 0.0f, 255.0f);
    float r0 = 265.0f*flick;
    float jx = 6.0f*sinf(t*17.0f) + 3.0f*sinf(t*31.0f + 0.6f) + 1.5f*sinf(t*53.0f);
    float jy = 4.0f*sinf(t*13.0f + 0.7f) + 2.0f*sinf(t*37.0f + 1.9f);
#endif
    int torchOn = logoOn && (torchFade > 0.02f);
#if CAVE_LIGHTS
    if (lightReady)
    {
        CaveLight tl[4];
        int tn = 0;
        if (torchOn)
        {
            tl[tn].position = (Vector2){ lx + jx, ly + jy };
            tl[tn].radius = r0;
            tl[tn].color = (Color){ (unsigned char)clampf(255.0f*torchFade, 0.0f, 255.0f),
                                    (unsigned char)clampf((float)gc*torchFade, 0.0f, 255.0f),
                                    (unsigned char)clampf((float)bc*torchFade, 0.0f, 255.0f), 255 };
            tn++;
        }
        tl[tn].position = (Vector2){ 190.0f, 86.0f };
        tl[tn].radius = 340.0f;
        tl[tn].color = (Color){ 150, 134, 128, 255 };
        tn++;
        tl[tn].position = (Vector2){ cfLx, cfLy };
        tl[tn].radius = cfr0;
        tl[tn].color = (Color){ 255, cgc, cbc, 255 };
        tn++;
        tl[tn].position = (Vector2){ lampLx, lampLy };
        tl[tn].radius = lampR;
        tl[tn].color = (Color){ 255, lgc, lbc, 255 };
        tn++;
        Color amb = {
            (unsigned char)clampf(72.0f + 150.0f*flash, 0.0f, 255.0f),
            (unsigned char)clampf(78.0f + 162.0f*flash, 0.0f, 255.0f),
            (unsigned char)clampf(102.0f + 148.0f*flash, 0.0f, 255.0f), 255
        };
        hal_lightmap_begin(amb);
        hal_lightmap_draw(tl, tn);
        hal_lightmap_end();
        if (glowTex.id != 0)
        {
            BeginBlendMode(BLEND_ADDITIVE);
            if (torchOn)
            {
                unsigned char ga = (unsigned char)clampf((40.0f + (float)gc*0.24f)*torchFade, 0.0f, 120.0f);
                float gr = r0*0.40f;
                DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                               (Rectangle){ lx + jx - gr, ly + jy - gr, gr*2.0f, gr*2.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, ga });
                gr = r0*GLOW_OUTER_R;
                DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                               (Rectangle){ lx + jx - gr, ly + jy - gr, gr*2.0f, gr*2.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*GLOW_OUTER_A) });
#if CAVE_HAVE_WIDE_GLOW
                gr = r0*1.15f;
                DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                               (Rectangle){ lx + jx - gr, ly + jy - gr, gr*2.0f, gr*2.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*0.16f) });
#endif
            }
            unsigned char cga = (unsigned char)clampf(45.0f + (float)cgc*0.22f, 0.0f, 115.0f);
            float cgr = cfr0*0.40f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ cfLx - cgr, cfLy - cgr, cgr*2.0f, cgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, cga });
            cgr = cfr0*GLOW_OUTER_R;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ cfLx - cgr, cfLy - cgr, cgr*2.0f, cgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(cga*GLOW_OUTER_A) });
#if CAVE_HAVE_WIDE_GLOW
            cgr = cfr0*1.15f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ cfLx - cgr, cfLy - cgr, cgr*2.0f, cgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(cga*0.16f) });
#endif
            unsigned char lga = (unsigned char)clampf(45.0f + (float)lgc*0.22f, 0.0f, 115.0f);
            float lgr = lampR*0.40f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lampLx - lgr, lampLy - lgr, lgr*2.0f, lgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, lga });
            lgr = lampR*GLOW_OUTER_R;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lampLx - lgr, lampLy - lgr, lgr*2.0f, lgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(lga*GLOW_OUTER_A) });
#if CAVE_HAVE_WIDE_GLOW
            lgr = lampR*1.15f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lampLx - lgr, lampLy - lgr, lgr*2.0f, lgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(lga*0.16f) });
#endif
            EndBlendMode();
        }
    }
    else
    {
        if (glowTex.id != 0)
        {
            BeginBlendMode(BLEND_ADDITIVE);
            if (torchOn)
            {
                float gr = r0*0.55f;
                DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                               (Rectangle){ lx + jx - gr, ly + jy - gr, gr*2.0f, gr*2.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(120.0f*torchFade) });
            }
            float cgr = cfr0*0.55f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ cfLx - cgr, cfLy - cgr, cgr*2.0f, cgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, 105 });
            float lgr = lampR*0.55f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lampLx - lgr, lampLy - lgr, lgr*2.0f, lgr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, 105 });
            EndBlendMode();
        }
    }
#endif
    // embers rising from the torch flame
    if (torchOn)
    {
        for (int i = 0; i < 8; i++)
        {
            float ph = fmodf(t*0.5f + (float)i*0.371f, 1.0f);
            if (ph < 0.05f) continue;
            float ex = lx + sinf((float)i*2.1f + t*2.3f + ph*3.0f)*(4.0f + 10.0f*ph);
            float ey = ly - 4.0f - ph*54.0f;
            int a = (int)(230.0f*(1.0f - ph));
            if (a < 20) continue;
            DrawRectangle((int)ex, (int)ey, (i & 1)? 2 : 1, (i & 1)? 2 : 1,
                          (Color){ 255, (unsigned char)(190 - (int)(80.0f*ph)), 80, (unsigned char)a });
        }
    }
    drawTitleCampfireEmbers(t);
    drawTitleLamp(lampAng, lampTx, lampTy);
    camTX = saveX; camTY = saveY;

    drawTitleHero(t);
#if CAVE_HAVE_POLISH_FX
    drawPlayosVignette();
    drawPlayosDust(t, 0);
#endif

    // ---- menu / sub-screens (drawn after lighting, stays crisp) ----
    if ((gameState == GS_TITLE) || (inCredits && (introP < 1.0f)))
    {
        static const char *items[4] = { "START GAME", "OPTIONS", "CREDITS", "HIGH SCORE" };
        // selected item: no box and no drifting movement - a soft additive glow plus a
        // smooth scale pulse in/out (10.0..11.4 px) anchored in place on the left column;
        // during the CREDITS transition the whole menu slides left with cubic ease-in
        float menuPulse = 0.5f + 0.5f*sinf(t*4.6f);
        float menuFs = 10.0f + 1.4f*menuPulse;
        float menuSp = menuFs/10.0f;
        Font menuFont = GetFontDefault();
        for (int i = 0; i < 4; i++)
        {
            // left-aligned column on the left side of the title screen (not centred)
            float y = (float)(166 + i*20);
            float x = 24.0f + menuSlideX;
            if (i == menuSel)
            {
                float dx = x;
                float dy = y - (menuFs - 10.0f)*0.5f;
                BeginBlendMode(BLEND_ADDITIVE);
                DrawTextEx(menuFont, items[i], (Vector2){ dx - 1.0f, dy }, menuFs, menuSp, (Color){ 104, 82, 26, 140 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx + 1.0f, dy }, menuFs, menuSp, (Color){ 104, 82, 26, 140 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx, dy - 1.0f }, menuFs, menuSp, (Color){ 104, 82, 26, 140 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx, dy + 1.0f }, menuFs, menuSp, (Color){ 104, 82, 26, 140 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx - 1.0f, dy - 1.0f }, menuFs, menuSp, (Color){ 88, 68, 20, 80 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx + 1.0f, dy - 1.0f }, menuFs, menuSp, (Color){ 88, 68, 20, 80 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx - 1.0f, dy + 1.0f }, menuFs, menuSp, (Color){ 88, 68, 20, 80 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx + 1.0f, dy + 1.0f }, menuFs, menuSp, (Color){ 88, 68, 20, 80 });
                EndBlendMode();
                DrawTextEx(menuFont, items[i], (Vector2){ dx + 1.0f, dy + 1.0f }, menuFs, menuSp, (Color){ 12, 10, 6, 190 });
                DrawTextEx(menuFont, items[i], (Vector2){ dx, dy }, menuFs, menuSp, (Color){ 255, 246, 140, 255 });
            }
            else
            {
                DrawTextEx(menuFont, items[i], (Vector2){ x + 1.0f, y + 1.0f }, 10.0f, 1.0f, (Color){ 8, 10, 16, 150 });
                DrawTextEx(menuFont, items[i], (Vector2){ x, y }, 10.0f, 1.0f, (Color){ 236, 216, 132, 235 });
            }
        }
    }
    if (inCredits)
    {
        if (introP < 1.0f) return;   // logo/menu still sliding out; credits not started yet
        static const char *clines[] = {
            "CREEPY CRAWLER",
            "",
            "A PROCEDURAL 2D CAVE EXPLORER",
            CAVE_CREDITS_PLATFORM_LINE,
            "",
            "ALL ART, ROOMS, LIGHTING AND SFX",
            "ARE GENERATED AT BOOT FROM CODE",
            "",
            "MUSIC: CREEPY CAVERN CRAWL",
            "(8-CHANNEL MODULE, USER TRACK)",
            "SFX: RFXGEN SPRING / COIN (CC0)",
            "",
            "THANKS FOR PLAYING!"
        };
        int cn = (int)(sizeof(clines)/sizeof(clines[0]));
        const float lineH = 16.0f;
        const float speed = 16.0f;
        float travel = (float)cn*lineH + 272.0f + 40.0f;
        float off = fmodf(DRAW_CREDITS_SCROLL*speed, travel);
        Font credFont = GetFontDefault();
        const float cx = 120.0f;   // column center in the left part of the screen
        for (int i = 0; i < cn; i++)
        {
            if (clines[i][0] == '\0') continue;
            // DrawText clamped <10 px to 10 px on the bitmap font; keep the fractional y
            // (DrawTextEx) so the 16 px/s scroll moves sub-pixel smoothly (the default
            // font texture is switched to bilinear once credits start scrolling). Each
            // line is centered horizontally to the others around cx.
            float fs = (i == 0)? 12.0f : 10.0f;
            float yy = 274.0f + (float)i*lineH - off;
            if ((yy < -16.0f) || (yy > 286.0f)) continue;
            float xLine = floorf(cx - MeasureTextEx(credFont, clines[i], fs, 1.0f).x*0.5f);
            if (xLine < 4.0f) xLine = 4.0f;
            DrawTextEx(credFont, clines[i], (Vector2){ xLine + 1.0f, yy + 1.0f }, fs, 1.0f, (Color){ 8, 10, 16, 160 });
            DrawTextEx(credFont, clines[i], (Vector2){ xLine, yy }, fs, 1.0f,
                       (i == 0)? (Color){ 255, 236, 176, 255 } : (Color){ 226, 218, 196, 235 });
        }
        return;
    }

    else if (gameState == GS_HIGHSCORE)
    {
        DrawText("HIGH SCORE", 178, 90, 16, (Color){ 255, 232, 168, 255 });
        DrawRectangle(120, 116, 240, 64, (Color){ 12, 14, 22, 170 });
        DrawRectangleLines(120, 116, 240, 64, (Color){ 190, 160, 96, 150 });
        char buf[16];
        snprintf(buf, sizeof(buf), "%06d", highScore);
        int w = MeasureText(buf, 22);
        DrawText(buf, 240 - w/2, 122, 22, (Color){ 255, 240, 190, 255 });
        if (highScore > 0)
            DrawText(TextFormat("BEST CAVE  %02d", highCave), 186, 152, 10, (Color){ 228, 218, 190, 235 });
        else
            DrawText("NO RECORD YET - PLAY TO SET ONE", 138, 152, 9, (Color){ 214, 204, 180, 215 });
        DrawText("CHICK +100   POTION +50   CAVE CLEAR +250", 112, 196, 8, (Color){ 190, 182, 160, 180 });
    }
    else if (gameState == GS_OPTIONS)
    {
        DrawText("OPTIONS", 198, 96, 16, (Color){ 255, 232, 168, 255 });
        for (int i = 0; i < 4; i++)
        {
            int y = 136 + i*22;
            int sel = (i == optSel);
            char line[32];
            if (i == 0) snprintf(line, sizeof(line), "MUSIC      %s", musicEnabled? "ON" : "OFF");
            else if (i == 1) snprintf(line, sizeof(line), "SOUND FX   %s", sfxEnabled? "ON" : "OFF");
            else if (i == 2) snprintf(line, sizeof(line), "HUD BAR    %s", hudBarEnabled? "ON" : "OFF");
            else snprintf(line, sizeof(line), "BACK");
            int w = MeasureText(line, 10);
            int x = 240 - w/2;
            if (sel)
            {
                DrawRectangle(x - 16, y - 3, w + 32, 16, (Color){ 26, 22, 20, 150 });
                DrawRectangleLines(x - 16, y - 3, w + 32, 16, (Color){ 226, 190, 110, 170 });
            }
            DrawText(line, x + 1, y + 1, 10, (Color){ 8, 10, 16, 150 });
            DrawText(line, x, y, 10, sel? (Color){ 255, 238, 176, 255 } : (Color){ 206, 196, 170, 205 });
        }
    }
}
#endif

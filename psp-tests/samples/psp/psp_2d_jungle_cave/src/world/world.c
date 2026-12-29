#include "cave.h"
#include "chunk.h"
#include "hal/hal.h"

/* Level generation is in src/world/chunk.c (room metadata + chunk streaming). This file owns
 * player physics, rope/ladder queries, bullets, pickups and the level-transition glue. */

unsigned int rnd32(void)
{
    lf ^= lf << 13;
    lf ^= lf >> 17;
    lf ^= lf << 5;
    return lf;
}

float frnd(void)
{
    return (float)(rnd32() & 0xFFFFFFu)/16777216.0f;
}

unsigned char tileAt(int c, int r)
{
    return (unsigned char)worldTileAt(c, r);
}

void fxSpawn(float x, float y, float vx, float vy, float life, Color col)
{
    if (fxN >= FX_MAX) return;
    Fx *p = &fx[fxN++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->age = 0.0f; p->life = life; p->col = col;
}

void breakPot(int c, int r)
{
    if (tileAt(c, r) != T_POT) return;
    int roomIdx = 0, cellIdx = 0;
    if (!worldRoomCellOf(c, r, &roomIdx, &cellIdx)) return;
    CaveChunk *ch = worldChunkForTile(c, r, NULL, NULL);
    worldMarkPotBroken(roomIdx, cellIdx);
    worldSetTile(c, r, T_EMPTY);
    potsBroken++;
    float cx = (float)c*TILE + TILE*0.5f;
    float cy = (float)r*TILE + TILE*0.5f;
    for (int k = 0; k < 7; k++)
    {
        float ox = (hf(fxSeed++, 11u) - 0.5f)*10.0f;
        float oy = (hf(fxSeed++, 13u) - 0.5f)*10.0f;
        float vx = (hf(fxSeed++, 17u) - 0.5f)*80.0f;
        float vy = -40.0f - 80.0f*hf(fxSeed++, 19u);
        fxSpawn(cx + ox, cy + oy, vx, vy, 0.45f,
                (k & 1)? (Color){ 214, 140, 74, 240 } : (Color){ 156, 94, 48, 240 });
    }
    if (worldPotDropRule(c, r))
    {
        if (ch != NULL)
            worldChunkAddPotion(ch, cx, (float)(r + 1)*TILE, (unsigned int)roomIdx,
                                (unsigned char)cellIdx);
        caveLogSpool(LOG_INFO, "CAVE pot broken c=%d r=%d potion=1", c, r);
    }
    else
    {
        caveLogSpool(LOG_INFO, "CAVE pot broken c=%d r=%d potion=0", c, r);
    }
}

void caveGenerate(unsigned int seed)
{
    lseed = seed? seed : 1u;
    lf = lseed;
    worldInitLevel();

    memset(bullets, 0, sizeof(bullets));
    fxN = 0;
    fxSeed = 1u;
    levelComplete = 0;
    completeT = 0.0f;
    levelMsgT = 0.0f;
    shootCooldown = 0.0f;
    shootFlash = 0.0f;
    onRope = 0;
    ropeGrabLock = 0;
    jumpCut = 0;
    plVx = 0.0f; plVy = 0.0f;
    face = 1;
    animDist = 0.0f; animT = 0.0f; ropeAnim = 0.0f; ropeClimb = 0; runDustAcc = 0.0f;
    camInit = 0;
    potsBroken = 0;
    chicksGot = 0;
    potionsGot = 0;
    chicksAllCollected = 0;

    /* room 0 is T0; spawn cell (1,5) and floor (row 6) are fixed by the template */
    int sc = 1, sr = 5;
    plX = (float)sc*TILE + TILE*0.5f;
    plY = (float)(sr + 1)*TILE;
    grounded = 1;
    worldUpdateStreaming(plX, plY);

    int nxtX, nxtY;
    caveLevelGridFor(levelNo + 1, &nxtX, &nxtY);
    int sizeCapped = (nxtX == gridW) && (nxtY == gridH);
    caveLogSpool(LOG_INFO, "CAVE level=%d seed=%08x rooms=%d grid=%dx%d world=%dx%d capped=%d conn=%d chicks=%d pots=%d potions=%d lights=%d deco=%d drips=%d sig=%08x start=(%.0f,%.0f) theme=%s landmarks=%d",
             levelNo, seed, roomCount, gridW, gridH, worldW, worldH, sizeCapped, g_game.roomConnected,
             chicksTotal, g_game.potTotalLevel, g_game.potionsTotalLevel, g_game.torchTotalLevel,
             g_game.decoTotalLevel, g_game.dripTotalLevel, g_game.levelSig, plX, plY,
             worldThemeName(worldLevelTheme()), (int)g_game.levelPlan.landmarkN);
}

void nextLevel(void)
{
    levelNo++;
    unsigned int s = hash32(lseed ^ (0x9E3779B9u*(unsigned int)levelNo) ^ 0x5BD1E995u);
    if (s == 0u) s = 1u;
    caveGenerate(s);
    caveLogSpool(LOG_INFO, "CAVE next level=%d seed=%08x rooms=%d grid=%dx%d chicks=%d potions=%d",
             levelNo, s, roomCount, gridW, gridH, chicksTotal, g_game.potionsTotalLevel);
}



/* Player physics, rope, shooting, pickups */
/* ------------------------------------------------------------------------------------------
 * Player physics, rope, shooting, pickups
 * ---------------------------------------------------------------------------------------- */

void moveX(float dx)
{
    float oldX = plX;
    plX += dx;
    int r0 = (int)floorf((plY - PH + 0.001f)/TILE);
    int r1 = (int)floorf((plY - 0.001f)/TILE);
    if (r0 < 0) r0 = 0;
    if (r1 >= worldH) r1 = worldH - 1;
    float minX = (oldX < plX)? oldX : plX;
    float maxX = (oldX < plX)? plX : oldX;
    int c0 = (int)floorf((minX - PHW)/TILE) - 1;
    int c1 = (int)floorf((maxX + PHW)/TILE) + 1;
    if (c0 < 0) c0 = 0;
    if (c1 >= worldW) c1 = worldW - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            if (tileAt(c, r) != T_ROCK) continue;
            float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
            float ty0 = (float)(r*TILE), ty1 = (float)((r + 1)*TILE);
            float bx0 = plX - PHW, bx1 = plX + PHW;
            float by0 = plY - PH, by1 = plY;
            if ((bx1 <= tx0) || (bx0 >= tx1) || (by1 <= ty0) || (by0 >= ty1)) continue;
            if (dx > 0.0f) plX = tx0 - PHW - 0.001f;
            else if (dx < 0.0f) plX = tx1 + PHW + 0.001f;
        }
}

void moveY(float dy)
{
    float oldY = plY;
    plY += dy;
    int c0 = (int)floorf((plX - PHW + 0.001f)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.001f)/TILE);
    if (c0 < 0) c0 = 0;
    if (c1 >= worldW) c1 = worldW - 1;
    grounded = 0;
    if (dy >= 0.0f)
    {
        float landY = 1.0e9f;
        int r0 = (int)floorf((oldY - 0.5f)/TILE) - 1;
        int r1 = (int)floorf((plY + 0.001f)/TILE) + 1;
        if (r0 < 0) r0 = 0;
        if (r1 >= worldH) r1 = worldH - 1;
        for (int r = r0; r <= r1; r++)
        {
            float top = (float)(r*TILE);
            if (top < oldY - 0.5f) continue;
            if (top > plY + 0.001f) continue;
            for (int c = c0; c <= c1; c++)
            {
                unsigned char t = tileAt(c, r);
                if ((t != T_ROCK) && (t != T_PLAT)) continue;
                float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
                if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
                if (top < landY) landY = top;
            }
        }
        if (landY < 1.0e8f) { plY = landY; plVy = 0.0f; grounded = 1; }
    }
    else
    {
        float oldHead = oldY - PH;
        float newHead = plY - PH;
        int r0 = (int)floorf((newHead - TILE)/TILE) - 1;
        int r1 = (int)floorf(oldHead/TILE) + 1;
        if (r0 < 0) r0 = 0;
        if (r1 >= worldH) r1 = worldH - 1;
        for (int r = r0; r <= r1; r++)
        {
            float bot = (float)((r + 1)*TILE);
            if (oldHead < bot - 0.5f) continue;
            if (newHead >= bot) continue;
            for (int c = c0; c <= c1; c++)
            {
                if (tileAt(c, r) != T_ROCK) continue;
                float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
                if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
                plY = bot + PH;
                newHead = plY - PH;
                plVy = 0.0f;
            }
        }
    }
}


int findRopeOverlap(void)
{
    int c0 = (int)floorf((plX - PHW)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.001f)/TILE);
    int r0 = (int)floorf((plY - PH + 0.001f)/TILE);
    int r1 = (int)floorf((plY - 0.001f)/TILE);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            unsigned char ct = tileAt(c, r);
            if ((ct != T_ROPE) && (ct != T_LADDER)) continue;
            float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
            if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
            int ru = r;
            while ((ru > 0) && (tileAt(c, ru - 1) == ct)) ru--;
            int rd = r;
            while ((rd < worldH - 1) && (tileAt(c, rd + 1) == ct)) rd++;
            ropeCol = c;
            ropeCenterX = (float)c*TILE + TILE*0.5f;
            ropeTopY = (float)ru*TILE;
            if (ct == T_ROPE)
            {
                /* keep the full 16 px body below the ceiling tile above the rope top */
                ropeTopY += PH;
            }
            else if (ropeTopY < (float)TILE + PH)
            {
                ropeTopY = (float)TILE + PH;
            }
            ropeBotY = (float)(rd + 1)*TILE;
            climbKind = (ct == T_LADDER)? 1 : 0;
            climbTopRow = ru;
            return 1;
        }
    return 0;
}

void spawnBullet(void)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (bullets[i].active) continue;
        Bullet *b = &bullets[i];
        b->x = plX + (float)face*5.0f;
        b->y = plY - 8.0f;
        b->vx = (float)face*230.0f;
        b->dir = face;
        b->life = 0.75f;
        b->active = 1;
        return;
    }
}

#if defined(CAVE_TEST)
int bulletsActiveCount(void)
{
    int n = 0;
    for (int i = 0; i < BULLET_MAX; i++) if (bullets[i].active) n++;
    return n;
}
#endif

void updateBullets(float dt)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        Bullet *b = &bullets[i];
        if (!b->active) continue;
        b->x += b->vx*dt;
        b->life -= dt;
        if (b->life <= 0.0f) { b->active = 0; continue; }
        int c = (int)floorf(b->x/TILE);
        int r = (int)floorf(b->y/TILE);
        if ((c < 0) || (c >= worldW) || (r < 0) || (r >= worldH)) { b->active = 0; continue; }
        unsigned char t = tileAt(c, r);
        if (t == T_ROCK)
        {
            for (int k = 0; k < 3; k++)
            {
                float svx = -(float)b->dir*(20.0f + 30.0f*hf(fxSeed++, 23u));
                float svy = -20.0f + 40.0f*hf(fxSeed++, 29u);
                fxSpawn(b->x, b->y, svx, svy, 0.22f, (Color){ 255, 214, 130, 230 });
            }
            b->active = 0;
        }
        else if (t == T_POT)
        {
            b->active = 0;
            breakPot(c, r);
        }
    }
}

void breakPotsTouchingPlayer(void)
{
    int c0 = (int)floorf((plX - PHW + 0.5f)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.5f)/TILE);
    int r0 = (int)floorf((plY - PH + 0.5f)/TILE);
    int r1 = (int)floorf((plY - 0.5f)/TILE);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (tileAt(c, r) == T_POT) breakPot(c, r);
}

void collectPickups(void)
{
    float px0 = plX - PHW, px1 = plX + PHW;
    float py0 = plY - PH, py1 = plY;
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int i = 0; i < ch->chickN; i++)
        {
            Pickup *p = &ch->chicks[i];
            if (p->taken) continue;
            float x0 = p->x - 4.0f, x1 = p->x + 4.0f;
            float y0 = p->y - 8.0f, y1 = p->y;
            if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
            p->taken = 1;
            worldMarkPickupTaken(p, 0);
            chicksGot++;
            runScore += 100;
            if ((gameState != GS_DEMO) && (runScore > highScore)) highScore = runScore;
            audio_play_coin();
            for (int k = 0; k < 6; k++)
            {
                float a = 6.2831853f*(float)k/6.0f + 0.4f;
                fxSpawn(p->x, p->y - 4.0f, 46.0f*cosf(a), 46.0f*sinf(a) - 14.0f, 0.34f,
                        (k & 1)? (Color){ 255, 236, 120, 240 } : (Color){ 252, 180, 64, 240 });
            }
            caveLogSpool(LOG_INFO, "CAVE chick %d/%d x=%.0f y=%.0f", chicksGot, chicksTotal, p->x, p->y);
        }
        for (int i = 0; i < ch->potionN; i++)
        {
            Pickup *p = &ch->potions[i];
            if (p->taken) continue;
            float x0 = p->x - 3.0f, x1 = p->x + 3.0f;
            float y0 = p->y - 10.0f, y1 = p->y;
            if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
            p->taken = 1;
            worldMarkPickupTaken(p, 1);
            potionsGot++;
            runScore += 50;
            if ((gameState != GS_DEMO) && (runScore > highScore)) highScore = runScore;
            audio_play_coin();
            for (int k = 0; k < 5; k++)
            {
                float a = 6.2831853f*(float)k/5.0f + 0.9f;
                fxSpawn(p->x, p->y - 5.0f, 40.0f*cosf(a), 40.0f*sinf(a) - 12.0f, 0.32f,
                        (k & 1)? (Color){ 224, 170, 255, 240 } : (Color){ 160, 86, 216, 240 });
            }
            caveLogSpool(LOG_INFO, "CAVE potion %d x=%.0f y=%.0f", potionsGot, p->x, p->y);
        }
    }
}

void updateFx(float dt)
{
    for (int i = 0; i < fxN; )
    {
        Fx *p = &fx[i];
        p->age += dt;
        if (p->age >= p->life) { fx[i] = fx[--fxN]; continue; }
        p->x += p->vx*dt;
        p->y += p->vy*dt;
        p->vy += 220.0f*dt;
        i++;
    }
}

/* ------------------------------------------------------------------------------------------
 * Wind + position-based dynamics (visual only).
 * - Visible/climbed ropes: particle chains pinned at top/bottom anchors, distance constraints,
 *   slight slack, hand grip constraint while climbing, and horizontal wind acceleration.
 * - Hanging oil lamps: short particle chains pinned at the ceiling anchor, free at the lamp
 *   body, driven by gravity + wind (lamp body follows the bottom segment direction).
 * - Title chains + title lamp chain use the same idea in title.c.
 * ---------------------------------------------------------------------------------------- */
#define ROPE_PBD_SUBSTEPS 2
#define ROPE_PBD_ITERS 10
#define ROPE_PBD_GRAVITY 320.0f
#define ROPE_PBD_DAMP 0.985f
#define ROPE_PBD_WIND_ACC 32.0f
#define LAMP_PBD_SUBSTEPS 2
#define LAMP_PBD_ITERS 6
#define LAMP_PBD_GRAVITY 320.0f
#define LAMP_PBD_DAMP 0.982f
#define LAMP_PBD_WIND_ACC 65.0f
#define HANG_PBD_SUBSTEPS 2
#define HANG_PBD_ITERS 6
#define HANG_PBD_GRAVITY 300.0f
#define HANG_PBD_DAMP 0.982f
#define HANG_PBD_WIND_ACC 45.0f

static float windNoise1(float x)
{
    float xi = floorf(x), xf = x - xi;
    int i = (int)xi;
    float g0 = (float)(hash32((unsigned)(i)*374761393u + 668265263u) & 0xFFFFu)/32767.5f - 1.0f;
    float g1 = (float)(hash32((unsigned)(i + 1)*374761393u + 668265263u) & 0xFFFFu)/32767.5f - 1.0f;
    float u = xf*xf*xf*(xf*(xf*6.0f - 15.0f) + 10.0f);
    float a = g0*xf, b = g1*(xf - 1.0f);
    return (a + (b - a)*u)*2.0f;
}

float levelWindAt(float t, float x, float y)
{
    float w = 0.58f*windNoise1(t*0.33f + x*0.011f + y*0.017f + 3.1f)
            + 0.30f*windNoise1(t*1.05f + x*0.023f + y*0.031f + 17.3f)
            + 0.16f*windNoise1(t*2.70f + x*0.006f + 41.9f);
    return clampf(w, -1.0f, 1.0f);
}

void ropePbdReset(void)
{
    memset(g_game.ropes, 0, sizeof(g_game.ropes));
    memset(g_game.hangChains, 0, sizeof(g_game.hangChains));
}

static void ropePbdInit(RopePbd *c, int col, int topRow, int botRow)
{
    memset(c, 0, sizeof(*c));
    float topY = (float)topRow*TILE;
    float botY = (float)(botRow + 1)*TILE;
    float cx = (float)col*TILE + TILE*0.5f;
    float span = botY - topY;
    if (span < 2.0f) { c->active = 0; return; }
    int n = (int)(span/6.0f) + 1;
    if (n < 5) n = 5;
    if (n > ROPE_PBD_MAX) n = ROPE_PBD_MAX;
    float amp = clampf(span*0.03f, 1.2f, 2.8f);
    float extra = (8.0f*amp*amp)/(3.0f*span);
    float rest = (span + extra)/(float)(n - 1);
    float dir = (col & 1)? 1.0f : -1.0f;
    c->active = 1;
    c->idle = 0;
    c->col = col;
    c->topRow = topRow;
    c->botRow = botRow;
    c->n = n;
    c->cx = cx;
    c->topY = topY;
    c->botY = botY;
    c->rest = rest;
    c->lastWind = 99.0f;
    for (int i = 0; i < n; i++)
    {
        float u = (float)i/(float)(n - 1);
        float x = cx + dir*amp*sinf(3.14159265f*u);
        float y = topY + span*u;
        c->x[i] = x; c->y[i] = y;
        c->px[i] = x; c->py[i] = y;
    }
}

static int ropePbdMatch(const RopePbd *c, int col, int topRow, int botRow)
{
    return c->active && (c->col == col) && (c->topRow == topRow) && (c->botRow == botRow);
}

static RopePbd *ropePbdFind(int col, int topRow, int botRow)
{
    for (int i = 0; i < ROPE_PBD_CHAINS; i++)
        if (ropePbdMatch(&g_game.ropes[i], col, topRow, botRow)) return &g_game.ropes[i];
    return NULL;
}

static float ropePbdScore(int col, int topRow, int botRow)
{
    float cx = (float)col*TILE + TILE*0.5f;
    float cy = ((float)topRow + (float)(botRow + 1))*TILE*0.5f;
    float dx = cx - camTX, dy = cy - camTY;
    return dx*dx + dy*dy;
}

static RopePbd *ropePbdEnsure(int col, int topRow, int botRow)
{
    if ((col < 0) || (topRow < 0) || (botRow < topRow)) return NULL;
    RopePbd *f = ropePbdFind(col, topRow, botRow);
    if (f != NULL) return f;
    RopePbd *slot = NULL;
    for (int i = 0; i < ROPE_PBD_CHAINS; i++)
        if (!g_game.ropes[i].active) { slot = &g_game.ropes[i]; break; }
    if (slot == NULL)
    {
        float farScore = -1.0f;
        for (int i = 0; i < ROPE_PBD_CHAINS; i++)
        {
            RopePbd *c = &g_game.ropes[i];
            float s = ropePbdScore(c->col, c->topRow, c->botRow);
            if (s > farScore) { farScore = s; slot = c; }
        }
        if ((slot != NULL) && (ropePbdScore(col, topRow, botRow) >= farScore)) return NULL;
    }
    if (slot == NULL) return NULL;
    ropePbdInit(slot, col, topRow, botRow);
    return slot->active? slot : NULL;
}

static void ropePbdCollectVisible(void)
{
    const float halfW = (VW*S*0.5f)/viewZoomRender;
    const float halfH = (VH*S*0.5f)/viewZoomRender;
    int c0 = (int)floorf((camTX - halfW)/TILE) - 1;
    int c1 = (int)floorf((camTX + halfW)/TILE) + 1;
    int r0 = (int)floorf((camTY - halfH)/TILE) - 1;
    int r1 = (int)floorf((camTY + halfH)/TILE) + 1;
    if (c0 < 0) c0 = 0;
    if (c1 >= worldW) c1 = worldW - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= worldH) r1 = worldH - 1;
    for (int c = c0; c <= c1; c++)
    {
        int r = r0;
        while (r <= r1)
        {
            if (tileAt(c, r) != T_ROPE) { r++; continue; }
            int ru = r;
            while ((ru > 0) && (tileAt(c, ru - 1) == T_ROPE)) ru--;
            int rd = r;
            while ((rd < worldH - 1) && (tileAt(c, rd + 1) == T_ROPE)) rd++;
            ropePbdEnsure(c, ru, rd);
            r = rd + 1;
        }
    }
}

void ropePbdUpdate(float dt)
{
    int gripping = (onRope && (climbKind == 0))? 1 : 0;
    int gTop = 0, gBot = -1;
    if (gripping)
    {
        gTop = climbTopRow;
        gBot = (int)floorf(ropeBotY/TILE) - 1;
        ropePbdEnsure(ropeCol, gTop, gBot);
    }
    ropePbdCollectVisible();
    if ((dt <= 0.0f) || (dt > 0.05f)) dt = (dt > 0.05f)? 0.05f : 0.0f;
    if (dt <= 0.0f) return;

    const float halfW = (VW*S*0.5f)/viewZoomRender + 120.0f;
    const float halfH = (VH*S*0.5f)/viewZoomRender + 120.0f;
    float h = dt/(float)ROPE_PBD_SUBSTEPS;

    for (int ci = 0; ci < ROPE_PBD_CHAINS; ci++)
    {
        RopePbd *c = &g_game.ropes[ci];
        if (!c->active) continue;
        int isGrip = gripping && (c->col == ropeCol) && (c->topRow == gTop) && (c->botRow == gBot);
        float midY = (c->topY + c->botY)*0.5f;
        if (!isGrip && ((fabsf(c->cx - camTX) > halfW) || (fabsf(midY - camTY) > halfH)))
            continue;
        int n = c->n;
        if (n < 2) continue;
        float wind = levelWindAt(animT, c->cx, midY);
        float windDelta = fabsf(wind - c->lastWind);
        if (!isGrip && c->idle && (windDelta < 0.015f)) continue;
        c->idle = 0;
        c->lastWind = wind;

        float handY = plY - PH*0.55f;
        if (handY < c->topY + 1.0f) handY = c->topY + 1.0f;
        if (handY > c->botY - 1.0f) handY = c->botY - 1.0f;
        int doGrip = isGrip && (handY > c->topY) && (handY < c->botY);
        float targetX = c->cx + ((doGrip && ropeClimb)? 1.1f*sinf(ropeAnim*0.25f) : 0.0f);
        float windAcc = wind*ROPE_PBD_WIND_ACC;

        for (int s = 0; s < ROPE_PBD_SUBSTEPS; s++)
        {
            for (int i = 1; i < n - 1; i++)
            {
                float x = c->x[i], y = c->y[i];
                float vx = (x - c->px[i])*ROPE_PBD_DAMP;
                float vy = (y - c->py[i])*ROPE_PBD_DAMP;
                c->px[i] = x;
                c->py[i] = y;
                c->x[i] = x + vx + windAcc*h*h;
                c->y[i] = y + vy + ROPE_PBD_GRAVITY*h*h;
            }
            c->x[0] = c->cx; c->y[0] = c->topY;
            c->x[n - 1] = c->cx; c->y[n - 1] = c->botY;

            for (int it = 0; it < ROPE_PBD_ITERS; it++)
            {
                for (int i = 0; i < n - 1; i++)
                {
                    float dx = c->x[i + 1] - c->x[i];
                    float dy = c->y[i + 1] - c->y[i];
                    float d2 = dx*dx + dy*dy;
                    if (d2 < 1e-8f) continue;
                    float d = sqrtf(d2);
                    float w0 = (i == 0)? 0.0f : 1.0f;
                    float w1 = (i + 1 == n - 1)? 0.0f : 1.0f;
                    float ws = w0 + w1;
                    if (ws <= 0.0f) continue;
                    float corr = (d - c->rest)/d;
                    float s0 = corr*w0/ws;
                    float s1 = corr*w1/ws;
                    c->x[i] += dx*s0;
                    c->y[i] += dy*s0;
                    c->x[i + 1] -= dx*s1;
                    c->y[i + 1] -= dy*s1;
                }
                if (doGrip)
                {
                    int j = n - 2;
                    for (int i = 0; i < n - 1; i++)
                    {
                        if (c->y[i + 1] >= handY) { j = i; break; }
                    }
                    float y0 = c->y[j], y1 = c->y[j + 1];
                    float u = (fabsf(y1 - y0) > 1e-4f)? (handY - y0)/(y1 - y0) : 0.5f;
                    if (u < 0.0f) u = 0.0f;
                    if (u > 1.0f) u = 1.0f;
                    float w0 = (j == 0)? 0.0f : 1.0f;
                    float w1 = (j + 1 == n - 1)? 0.0f : 1.0f;
                    float b0 = 1.0f - u, b1 = u;
                    float ws = w0*b0*b0 + w1*b1*b1;
                    if (ws > 1e-5f)
                    {
                        float qx = c->x[j]*b0 + c->x[j + 1]*b1;
                        float qy = c->y[j]*b0 + c->y[j + 1]*b1;
                        float ex = targetX - qx;
                        float ey = handY - qy;
                        c->x[j] += w0*b0*ex/ws;
                        c->y[j] += w0*b0*ey/ws;
                        c->x[j + 1] += w1*b1*ex/ws;
                        c->y[j + 1] += w1*b1*ey/ws;
                    }
                }
                c->x[0] = c->cx; c->y[0] = c->topY;
                c->x[n - 1] = c->cx; c->y[n - 1] = c->botY;
                for (int i = 1; i < n - 1; i++)
                {
                    if (c->x[i] < c->cx - ROPE_PBD_MAX_OFF) c->x[i] = c->cx - ROPE_PBD_MAX_OFF;
                    else if (c->x[i] > c->cx + ROPE_PBD_MAX_OFF) c->x[i] = c->cx + ROPE_PBD_MAX_OFF;
                    if (c->y[i] < c->topY + 0.5f) c->y[i] = c->topY + 0.5f;
                    else if (c->y[i] > c->botY - 0.5f) c->y[i] = c->botY - 0.5f;
                }
            }
        }
        float maxMove = 0.0f;
        for (int i = 0; i < n; i++)
        {
            float dx = c->x[i] - c->px[i];
            float dy = c->y[i] - c->py[i];
            float m = fabsf(dx) + fabsf(dy);
            if (m > maxMove) maxMove = m;
        }
        c->idle = (!doGrip && (maxMove < 0.002f) && (windDelta < 0.002f))? 1 : 0;
    }
}

const RopePbd *ropePbdFindChain(int col, int row)
{
    for (int i = 0; i < ROPE_PBD_CHAINS; i++)
    {
        const RopePbd *rp = &g_game.ropes[i];
        if (!rp->active) continue;
        if ((rp->col == col) && (row >= rp->topRow) && (row <= rp->botRow))
            return rp;
    }
    return NULL;
}

float ropePbdOffsetAt(int c, int r)
{
    for (int ci = 0; ci < ROPE_PBD_CHAINS; ci++)
    {
        RopePbd *rp = &g_game.ropes[ci];
        if (!rp->active) continue;
        if (c != rp->col) continue;
        if ((r < rp->topRow) || (r > rp->botRow)) continue;
        int n = rp->n;
        if (n < 2) return 0.0f;
        float y = (float)r*TILE + TILE*0.5f;
        float x = rp->cx;
        int found = 0;
        for (int i = 0; i < n - 1; i++)
        {
            float y0 = rp->y[i], y1 = rp->y[i + 1];
            float lo = (y0 < y1)? y0 : y1;
            float hi = (y0 < y1)? y1 : y0;
            if ((y >= lo) && (y <= hi))
            {
                float u = (fabsf(y1 - y0) > 1e-4f)? (y - y0)/(y1 - y0) : 0.0f;
                x = rp->x[i] + (rp->x[i + 1] - rp->x[i])*u;
                found = 1;
                break;
            }
        }
        if (!found)
        {
            float best = 1e9f;
            for (int i = 0; i < n; i++)
            {
                float dy = fabsf(rp->y[i] - y);
                if (dy < best) { best = dy; x = rp->x[i]; }
            }
        }
        return x - rp->cx;
    }
    return 0.0f;
}

void lampPbdUpdate(float dt)
{
    if ((dt <= 0.0f) || (dt > 0.05f)) dt = (dt > 0.05f)? 0.05f : 0.0f;
    if (dt <= 0.0f) return;
    float t = animT;
    float h = dt/(float)LAMP_PBD_SUBSTEPS;
    int n = LAMP_PBD_N;
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int li = 0; li < ch->lightN; li++)
        {
            Torch *th = &ch->lights[li];
            if (th->type != LIGHT_LAMP) continue;
            float len = th->chain;
            if (len < 2.0f) len = 2.0f;
            if (!th->lampInit)
            {
                float tilt = sinf(th->phase)*0.14f*len;
                for (int k = 0; k < n; k++)
                {
                    float u = (float)k/(float)(n - 1);
                    float x = th->ax + tilt*u;
                    float y = th->ay + len*u;
                    th->lampX[k] = x; th->lampY[k] = y;
                    th->lampPX[k] = x; th->lampPY[k] = y;
                }
                th->lampInit = 1;
            }
            float seg = len/(float)(n - 1);
            float wind = levelWindAt(t, th->ax, th->ay + len*0.5f) +
                         0.12f*sinf(t*1.9f + th->phase);
            float windAcc = wind*LAMP_PBD_WIND_ACC;
            for (int s = 0; s < LAMP_PBD_SUBSTEPS; s++)
            {
                for (int k = 1; k < n; k++)
                {
                    float x = th->lampX[k], y = th->lampY[k];
                    float vx = (x - th->lampPX[k])*LAMP_PBD_DAMP;
                    float vy = (y - th->lampPY[k])*LAMP_PBD_DAMP;
                    th->lampPX[k] = x;
                    th->lampPY[k] = y;
                    th->lampX[k] = x + vx + windAcc*h*h;
                    th->lampY[k] = y + vy + LAMP_PBD_GRAVITY*h*h;
                }
                th->lampX[0] = th->ax; th->lampY[0] = th->ay;
                for (int it = 0; it < LAMP_PBD_ITERS; it++)
                {
                    for (int k = 0; k < n - 1; k++)
                    {
                        float dx = th->lampX[k + 1] - th->lampX[k];
                        float dy = th->lampY[k + 1] - th->lampY[k];
                        float d2 = dx*dx + dy*dy;
                        if (d2 < 1e-8f) continue;
                        float d = sqrtf(d2);
                        float w0 = (k == 0)? 0.0f : 1.0f;
                        float ws = w0 + 1.0f;
                        float corr = (d - seg)/d;
                        if (w0 > 0.0f)
                        {
                            th->lampX[k] += dx*corr*w0/ws;
                            th->lampY[k] += dy*corr*w0/ws;
                        }
                        th->lampX[k + 1] -= dx*corr/ws;
                        th->lampY[k + 1] -= dy*corr/ws;
                    }
                    th->lampX[0] = th->ax; th->lampY[0] = th->ay;
                }
            }
        }
    }
}

static float hangDecoLength(int variant)
{
    return (float)(8 + 8*(variant % 3));
}

static void hangPbdInit(HangPbd *h, int col, int row, unsigned char kind, float len)
{
    memset(h, 0, sizeof(*h));
    h->active = 1;
    h->col = col;
    h->row = row;
    h->kind = kind;
    h->ax = (float)col*TILE + TILE*0.5f;
    h->ay = (float)row*TILE;
    int n = (int)(len/3.0f) + 2;
    if (n < 4) n = 4;
    if (n > HANG_PBD_PTS) n = HANG_PBD_PTS;
    h->n = n;
    h->rest = len/(float)(n - 1);
    float dir = ((col*7 + row*13) & 1)? 1.0f : -1.0f;
    float tilt = 0.06f*len*dir;
    for (int i = 0; i < n; i++)
    {
        float u = (float)i/(float)(n - 1);
        float x = h->ax + tilt*u;
        float y = h->ay + len*u;
        h->x[i] = x; h->y[i] = y;
        h->px[i] = x; h->py[i] = y;
    }
}

static float hangPbdScore(const HangPbd *h)
{
    float cy = h->ay + h->rest*(float)(h->n - 1)*0.5f;
    float dx = h->ax - camTX, dy = cy - camTY;
    return dx*dx + dy*dy;
}

void hangPbdUpdate(float dt)
{
    if ((dt <= 0.0f) || (dt > 0.05f)) dt = (dt > 0.05f)? 0.05f : 0.0f;
    if (dt <= 0.0f) return;
    float t = animT;
    const float halfW = (VW*S*0.5f)/viewZoomRender + 32.0f;
    const float halfH = (VH*S*0.5f)/viewZoomRender + 48.0f;

    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        const CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int di = 0; di < ch->decoN; di++)
        {
            const Deco *d = &ch->decos[di];
            if ((d->type != DECO_CHAIN) && (d->type != DECO_HANGROPE)) continue;
            if ((fabsf(d->x - camTX) > halfW) || (fabsf(d->y - camTY) > halfH)) continue;
            int col = (int)(d->x/TILE), row = (int)(d->y/TILE);
            HangPbd *slot = NULL;
            for (int k = 0; k < HANG_PBD_MAX; k++)
            {
                HangPbd *c = &g_game.hangChains[k];
                if (c->active && (c->col == col) && (c->row == row)) { slot = c; break; }
            }
            if (slot == NULL)
            {
                for (int k = 0; k < HANG_PBD_MAX; k++)
                    if (!g_game.hangChains[k].active) { slot = &g_game.hangChains[k]; break; }
                if (slot == NULL)
                {
                    float farScore = -1.0f;
                    for (int k = 0; k < HANG_PBD_MAX; k++)
                    {
                        float s = hangPbdScore(&g_game.hangChains[k]);
                        if (s > farScore) { farScore = s; slot = &g_game.hangChains[k]; }
                    }
                    HangPbd *cand = slot;
                    if (cand != NULL)
                    {
                        float cd = d->x - camTX, ce = d->y - camTY;
                        if (cd*cd + ce*ce >= farScore) slot = NULL;
                    }
                }
                if (slot == NULL) continue;
                hangPbdInit(slot, col, row, (d->type == DECO_CHAIN)? 0 : 1,
                            hangDecoLength((int)d->variant));
            }
        }
    }

    float h = dt/(float)HANG_PBD_SUBSTEPS;
    for (int ci = 0; ci < HANG_PBD_MAX; ci++)
    {
        HangPbd *c = &g_game.hangChains[ci];
        if (!c->active || (c->n < 2)) continue;
        float len = c->rest*(float)(c->n - 1);
        float cy = c->ay + len*0.5f;
        if ((fabsf(c->ax - camTX) > halfW + 32.0f) || (fabsf(cy - camTY) > halfH + 48.0f))
            continue;
        int n = c->n;
        float wind = levelWindAt(t, c->ax, cy) +
                     0.10f*sinf(t*1.9f + (float)(c->col*3 + c->row)*0.7f);
        float windAcc = wind*HANG_PBD_WIND_ACC;
        for (int s = 0; s < HANG_PBD_SUBSTEPS; s++)
        {
            for (int i = 1; i < n; i++)
            {
                float x = c->x[i], y = c->y[i];
                float vx = (x - c->px[i])*HANG_PBD_DAMP;
                float vy = (y - c->py[i])*HANG_PBD_DAMP;
                c->px[i] = x;
                c->py[i] = y;
                c->x[i] = x + vx + windAcc*h*h;
                c->y[i] = y + vy + HANG_PBD_GRAVITY*h*h;
            }
            c->x[0] = c->ax; c->y[0] = c->ay;
            for (int it = 0; it < HANG_PBD_ITERS; it++)
            {
                for (int i = 0; i < n - 1; i++)
                {
                    float dx = c->x[i + 1] - c->x[i];
                    float dy = c->y[i + 1] - c->y[i];
                    float d2 = dx*dx + dy*dy;
                    if (d2 < 1e-8f) continue;
                    float d = sqrtf(d2);
                    float w0 = (i == 0)? 0.0f : 1.0f;
                    float ws = w0 + 1.0f;
                    float corr = (d - c->rest)/d;
                    if (w0 > 0.0f)
                    {
                        c->x[i] += dx*corr*w0/ws;
                        c->y[i] += dy*corr*w0/ws;
                    }
                    c->x[i + 1] -= dx*corr/ws;
                    c->y[i + 1] -= dy*corr/ws;
                }
                c->x[0] = c->ax; c->y[0] = c->ay;
            }
        }
    }
}

const HangPbd *hangPbdFind(float x, float y)
{
    int col = (int)(x/TILE), row = (int)(y/TILE);
    for (int k = 0; k < HANG_PBD_MAX; k++)
    {
        const HangPbd *c = &g_game.hangChains[k];
        if (c->active && (c->col == col) && (c->row == row)) return c;
    }
    return NULL;
}

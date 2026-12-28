#include "cave.h"

/* Room templates (10x8) */
/* ------------------------------------------------------------------------------------------
 * Room templates (10x8): '#' rock, '.' empty, '=' one-way platform, 'R' rope, 'P' pot,
 * 'H' ladder. Ladders can end in the middle of a platform (e.g. under the centre cell of a
 * 3-wide one-way platform): climbing up at the top steps onto the platform surface, and
 * pressing down while standing above the ladder climbs down onto it.
 * Column 4 is kept clear of template content so vertical exit shafts stay clean.
 * ---------------------------------------------------------------------------------------- */

static const char *const TPL[8][ROOM_H] = {
    { // T0: start room (tutorial: floor rope, ladder up to left ledge, pots, chick)
        "##########",
        "#........#",
        "#........#",
        "#===..R==#",
        "#.H...R..#",
        "#.H...RP.#",
        "##########",
        "##########"
    },
    { // T1: open room with a left ledge and a 3-wide ledge with a mid-platform ladder
        "##########",
        "#........#",
        "#........#",
        "#.==.===.#",
        "#.....H..#",
        "#.....H..#",
        "##########",
        "##########"
    },
    { // T2: rope on the right, left ledge
        "##########",
        "#.......R#",
        "#.......R#",
        "#.==....R#",
        "#.......R#",
        "#.......R#",
        "##########",
        "##########"
    },
    { // T3: floating rock block and a right ledge
        "##########",
        "#........#",
        "#........#",
        "#.##.....#",
        "#......=.#",
        "#........#",
        "##########",
        "##########"
    },
    { // T4: ledge and two pots
        "##########",
        "#........#",
        "#........#",
        "#.==.....#",
        "#........#",
        "#..P...P.#",
        "##########",
        "##########"
    },
    { // T5: left ledge plus a 3-wide right ledge with a mid-platform ladder and a pot
        "##########",
        "#........#",
        "#........#",
        "#==..===.#",
        "#.....H..#",
        "#....PH..#",
        "##########",
        "##########"
    },
    { // T6: rope in the middle, ledge and pot
        "##########",
        "#.....R..#",
        "#.....R..#",
        "#.==..R..#",
        "#.....R..#",
        "#..P..R..#",
        "##########",
        "##########"
    },
    { // T7: staggered ledges, a mid-platform ladder and a pot
        "##########",
        "#........#",
        "#........#",
        "#....===.#",
        "#==...H..#",
        "#....PH..#",
        "##########",
        "##########"
    }
};

void validateTemplates(void)
{
    for (int ti = 0; ti < 8; ti++)
        for (int r = 0; r < ROOM_H; r++)
        {
            int len = (int)strlen(TPL[ti][r]);
            if (len != ROOM_W)
                TraceLog(LOG_WARNING, "CAVE template %d row %d len=%d expected=%d", ti, r, len, ROOM_W);
        }
}


/* Level generation and state helpers */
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
    if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) return T_ROCK;
    return tiles[r][c];
}

void fxSpawn(float x, float y, float vx, float vy, float life, Color col)
{
    if (fxN >= FX_MAX) return;
    Fx *p = &fx[fxN++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->age = 0.0f; p->life = life; p->col = col;
}

void spawnChick(int gc, int gr)
{
    if (chickN >= CHICK_MAX) return;
    Pickup *p = &chicks[chickN++];
    p->x = (float)gc*TILE + TILE*0.5f;
    p->y = (float)(gr + 1)*TILE;
    p->taken = 0;
}

void spawnPotion(float x, float y)
{
    if (potionN >= POTION_MAX) return;
    Pickup *p = &potions[potionN++];
    p->x = x; p->y = y; p->taken = 0;
}

void spawnPotionCell(int gc, int gr)
{
    spawnPotion((float)gc*TILE + TILE*0.5f, (float)(gr + 1)*TILE);
}

int ufFind(int x)
{
    while (uf[x] != x) { uf[x] = uf[uf[x]]; x = uf[x]; }
    return x;
}

void applyTemplate(int rx, int ry, int ti)
{
    int gx = rx*ROOM_W, gy = ry*ROOM_H;
    for (int r = 0; r < ROOM_H; r++)
    {
        const char *row = TPL[ti][r];
        for (int c = 0; c < ROOM_W; c++)
        {
            char ch = row[c];
            unsigned char t = T_EMPTY;
            if (ch == '#') t = T_ROCK;
            else if (ch == '=') t = T_PLAT;
            else if (ch == 'R') t = T_ROPE;
            else if (ch == 'P') t = T_POT;
            else if (ch == 'H') t = T_LADDER;
            tiles[gy + r][gx + c] = t;
        }
    }
}

void buildEdges(void)
{
    int be = 0;
    for (int ry = 0; ry < ROOMS_Y; ry++)
        for (int rx = 0; rx < ROOMS_X - 1; rx++)
        {
            edges[be].a = ry*ROOMS_X + rx;
            edges[be].b = edges[be].a + 1;
            edges[be].exitA = EX_R;
            edges[be].exitB = EX_L;
            be++;
        }
    for (int ry = 0; ry < ROOMS_Y - 1; ry++)
        for (int rx = 0; rx < ROOMS_X; rx++)
        {
            edges[be].a = ry*ROOMS_X + rx;
            edges[be].b = edges[be].a + ROOMS_X;
            edges[be].exitA = EX_D;
            edges[be].exitB = EX_U;
            be++;
        }
}

void breakPot(int c, int r)
{
    if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) return;
    if (tiles[r][c] != T_POT) return;
    tiles[r][c] = T_EMPTY;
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
    int drop = 0;
    if ((c == 7) && (r == 5)) drop = 1; // start-room tutorial pot always yields a potion
    else
    {
        unsigned int h = hash32(lseed ^ ((unsigned int)c*73856093u) ^ ((unsigned int)r*19349663u));
        if ((h % 100u) < 70u) drop = 1;
    }
    if (drop)
    {
        spawnPotion(cx, (float)(r + 1)*TILE);
        TraceLog(LOG_INFO, "CAVE pot broken c=%d r=%d potion=1", c, r);
    }
    else
    {
        TraceLog(LOG_INFO, "CAVE pot broken c=%d r=%d potion=0", c, r);
    }
}

void addDeco(int gc, int gr, int type, int variant)
{
    if (decoN >= DECO_MAX) return;
    Deco *d = &decos[decoN++];
    d->x = (float)gc*TILE;
    d->y = (float)gr*TILE;
    d->type = (unsigned char)type;
    d->variant = (unsigned char)variant;
}

void addLight(int gc, int gr, int type, int facing)
{
    if (torchN >= TORCH_MAX) return;
    Torch *th = &torches[torchN++];
    th->cx = (float)gc*TILE;
    th->cy = (float)gr*TILE;
    th->type = (unsigned char)type;
    th->facing = facing;
    unsigned int h = hash32(lseed ^ ((unsigned int)gc*2654435761u) ^ ((unsigned int)gr*2246822519u));
    th->phase = (float)(h & 0xFFFFu)/65535.0f*6.2831853f;
    float rvar = 0.90f + 0.20f*((float)((h >> 16) & 0xFFu)/255.0f);
    if (type == LIGHT_LAMP)
    {
        th->ax = th->cx + 6.0f;
        th->ay = th->cy;
        th->chain = (gr <= 1)? 12.0f : 5.0f;
        th->wx = th->ax;
        th->wy = th->ay + th->chain + 6.0f;
        th->radius = 265.0f*rvar;
    }
    else if (type == LIGHT_FIRE)
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 6.0f;
        th->wy = th->cy + 4.0f;
        th->radius = 230.0f*rvar;
    }
    else
    {
        th->ax = 0.0f; th->ay = 0.0f; th->chain = 0.0f;
        th->wx = th->cx + 5.5f;
        th->wy = th->cy + 3.0f;
        th->radius = 235.0f*rvar;
    }
}

void caveGenerate(unsigned int seed)
{
    lf = seed? seed : 1u;
    lseed = seed;
    memset(tiles, T_EMPTY, sizeof(tiles));
    memset(usedCells, 0, sizeof(usedCells));
    torchN = 0;
    decoN = 0;
    dripN = 0;
    chickN = 0; chicksTotal = 0; chicksGot = 0;
    potionN = 0; potionsGot = 0;
    potsBroken = 0;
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

    // randomized spanning tree over the 16 rooms (Kruskal) + optional loops
    buildEdges();
    unsigned char exits[ROOM_N];
    memset(exits, 0, sizeof(exits));
    int usedEdge[EDGE_N];
    memset(usedEdge, 0, sizeof(usedEdge));
    for (int i = 0; i < ROOM_N; i++) uf[i] = i;

    int order[EDGE_N];
    for (int i = 0; i < EDGE_N; i++) order[i] = i;
    for (int i = EDGE_N - 1; i > 0; i--)
    {
        int j = (int)(rnd32() % (unsigned)(i + 1));
        int tmp = order[i]; order[i] = order[j]; order[j] = tmp;
    }
    // room 0 always connects right to room 1 so the start room stays a clean tutorial room
    usedEdge[0] = 1;
    exits[0] |= EX_R;
    exits[1] |= EX_L;
    uf[ufFind(1)] = ufFind(0);

    for (int k = 0; k < EDGE_N; k++)
    {
        int ei = order[k];
        Edge *e = &edges[ei];
        if (usedEdge[ei]) continue;
        if ((e->a == 0) && (e->exitA == EX_D)) continue;
        int ra = ufFind(e->a), rb = ufFind(e->b);
        if (ra == rb) continue;
        uf[ra] = rb;
        usedEdge[ei] = 1;
        exits[e->a] |= e->exitA;
        exits[e->b] |= e->exitB;
    }
    for (int ei = 0; ei < EDGE_N; ei++)
    {
        if (usedEdge[ei]) continue;
        Edge *e = &edges[ei];
        if ((e->a == 0) && (e->exitA == EX_D)) continue;
        if (frnd() < 0.22f)
        {
            usedEdge[ei] = 1;
            exits[e->a] |= e->exitA;
            exits[e->b] |= e->exitB;
        }
    }

    // BFS connectivity assert
    int seen[ROOM_N];
    memset(seen, 0, sizeof(seen));
    int q[ROOM_N], qh = 0, qt = 0;
    q[qt++] = 0;
    seen[0] = 1;
    while (qh < qt)
    {
        int cur = q[qh++];
        int cx = cur % ROOMS_X, cy = cur / ROOMS_X;
        if ((exits[cur] & EX_L) && (cx > 0)) { int nb = cur - 1; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_R) && (cx < ROOMS_X - 1)) { int nb = cur + 1; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_U) && (cy > 0)) { int nb = cur - ROOMS_X; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
        if ((exits[cur] & EX_D) && (cy < ROOMS_Y - 1)) { int nb = cur + ROOMS_X; if (!seen[nb]) { seen[nb] = 1; q[qt++] = nb; } }
    }
    int connected = qt;

    // stamp room templates
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int ti = (idx == 0)? 0 : (1 + (int)(rnd32() % 7u));
        applyTemplate(idx % ROOMS_X, idx / ROOMS_X, ti);
    }

    // carve doorways and vertical rope shafts
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        unsigned char ex = exits[idx];
        if (ex & EX_L)
            for (int r = 4; r <= 5; r++) for (int c = 0; c <= 1; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_R)
            for (int r = 4; r <= 5; r++) for (int c = 8; c <= 9; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_U)
            for (int r = 0; r <= 1; r++) for (int c = 4; c <= 5; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & EX_D)
            for (int r = 6; r <= 7; r++) for (int c = 4; c <= 5; c++) tiles[gy + r][gx + c] = T_EMPTY;
        if (ex & (EX_U | EX_D))
        {
            int r0 = (ex & EX_U)? 0 : 1;
            int r1 = (ex & EX_D)? 7 : 5;
            for (int r = r0; r <= r1; r++) tiles[gy + r][gx + 4] = T_ROPE;
        }
    }

    // start cell in room 0 (template T0 puts floor at row 6, col 1 row 5 is the spawn)
    int sc = 1, sr = 5;
    if (tiles[sr][sc] != T_EMPTY)
    {
        for (int c = 1; c <= 8; c++)
            if (tiles[sr][c] == T_EMPTY) { sc = c; break; }
    }
    if ((tiles[sr][sc] != T_EMPTY) || (tileAt(sc, sr + 1) != T_ROCK))
    {
        tiles[sr][sc] = T_EMPTY;
        tiles[sr + 1][sc] = T_ROCK;
    }
    plX = (float)sc*TILE + TILE*0.5f;
    plY = (float)(sr + 1)*TILE;
    grounded = 1;

    // populate rooms: chicks, pots, potions
    usedCells[sr][sc] = 1;
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        int cc[40], cr[40], cn = 0;
        for (int r = 1; r <= 5; r++)
            for (int c = 1; c <= 8; c++)
            {
                int gr = gy + r, gc = gx + c;
                if (tiles[gr][gc] != T_EMPTY) continue;
                if (usedCells[gr][gc]) continue;
                unsigned char below = (gr + 1 < LEVEL_H)? tiles[gr + 1][gc] : T_ROCK;
                if ((below != T_ROCK) && (below != T_PLAT)) continue;
                cc[cn] = c; cr[cn] = r; cn++;
            }
        if (idx == 0)
        {
            int placed = 0;
            for (int k = 0; k < cn; k++)
                if ((cc[k] == 5) && (cr[k] == 5))
                {
                    spawnChick(gx + 5, gy + 5);
                    usedCells[gy + 5][gx + 5] = 1;
                    placed = 1;
                }
            if (!placed && (cn > 0))
            {
                int k = (int)(rnd32() % (unsigned)cn);
                spawnChick(gx + cc[k], gy + cr[k]);
                usedCells[gy + cr[k]][gx + cc[k]] = 1;
            }
            for (int k = 0; k < cn; k++)
                if ((cc[k] == 3) && (cr[k] == 5) && !usedCells[gy + 5][gx + 3])
                {
                    spawnPotionCell(gx + 3, gy + 5);
                    usedCells[gy + 5][gx + 3] = 1;
                    break;
                }
        }
        else
        {
            int want = 1 + ((frnd() < 0.5f)? 1 : 0);
            for (int w = 0; w < want; w++)
            {
                int pick = -1;
                for (int tries = 0; (tries < 16) && (pick < 0); tries++)
                {
                    int k = (int)(rnd32() % (unsigned)cn);
                    if ((cn > 0) && !usedCells[gy + cr[k]][gx + cc[k]]) pick = k;
                }
                if ((pick < 0) && (cn > 0))
                    for (int k = 0; k < cn; k++)
                        if (!usedCells[gy + cr[k]][gx + cc[k]]) { pick = k; break; }
                if (pick < 0) break;
                spawnChick(gx + cc[pick], gy + cr[pick]);
                usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
            }
            if (frnd() < 0.5f)
            {
                int pick = -1;
                for (int tries = 0; (tries < 16) && (pick < 0); tries++)
                {
                    int k = (int)(rnd32() % (unsigned)cn);
                    if ((cn > 0) && !usedCells[gy + cr[k]][gx + cc[k]]) pick = k;
                }
                if (pick >= 0)
                {
                    tiles[gy + cr[pick]][gx + cc[pick]] = T_POT;
                    usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                }
            }
        }
    }
    chicksTotal = chickN;

    // free potions scattered over unused floor cells
    {
        static int fc[LEVEL_W*LEVEL_H], fr[LEVEL_W*LEVEL_H];
        int fn = 0;
        for (int r = 1; r < LEVEL_H - 1; r++)
            for (int c = 1; c < LEVEL_W - 1; c++)
            {
                int lc = c % ROOM_W, lr = r % ROOM_H;
                if ((lc < 1) || (lc > 8) || (lr < 1) || (lr > 5)) continue;
                if (tiles[r][c] != T_EMPTY) continue;
                if (usedCells[r][c]) continue;
                unsigned char below = tiles[r + 1][c];
                if ((below != T_ROCK) && (below != T_PLAT)) continue;
                fc[fn] = c; fr[fn] = r; fn++;
            }
        int freeN = 3 + (int)(rnd32() % 3u);
        for (int i = 0; (i < freeN) && (fn > 0); i++)
        {
            int k = (int)(rnd32() % (unsigned)fn);
            int c = fc[k], r = fr[k];
            fc[k] = fc[fn - 1]; fr[k] = fr[fn - 1]; fn--;
            spawnPotionCell(c, r);
            usedCells[r][c] = 1;
        }
    }

    int potsTotal = 0;
    for (int r = 0; r < LEVEL_H; r++)
        for (int c = 0; c < LEVEL_W; c++)
            if (tiles[r][c] == T_POT) potsTotal++;

    // wall torches and swinging oil lamps: mounted on rock surfaces, never on the floor.
    // Start room gets a fixed left-wall torch and a ceiling-hanging lamp; other rooms get
    // 1-2 wall torches and 0-1 oil lamps chosen from free cells adjacent to rock.
    for (int idx = 0; idx < ROOM_N; idx++)
    {
        int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
        int gx = rx*ROOM_W, gy = ry*ROOM_H;
        if (idx == 0)
        {
            addLight(gx + 1, gy + 3, LIGHT_TORCH, -1);
            usedCells[gy + 3][gx + 1] = 1;
            addLight(gx + 6, gy + 1, LIGHT_LAMP, 0);
            usedCells[gy + 1][gx + 6] = 1;
            if ((tiles[gy + 5][gx + 2] == T_EMPTY) && !usedCells[gy + 5][gx + 2] &&
                (tileAt(gx + 2, gy + 6) == T_ROCK))
            {
                addLight(gx + 2, gy + 5, LIGHT_FIRE, 0);
                usedCells[gy + 5][gx + 2] = 1;
            }
            continue;
        }
        int tc[32], tr[32], tn = 0;
        int lc[32], lr[32], ln = 0;
        for (int r = 1; r <= 4; r++)
            for (int c = 1; c <= 8; c++)
            {
                int gr = gy + r, gc = gx + c;
                if (tiles[gr][gc] != T_EMPTY) continue;
                if (usedCells[gr][gc]) continue;
                if ((r >= 2) && ((tileAt(gc - 1, gr) == T_ROCK) || (tileAt(gc + 1, gr) == T_ROCK)))
                {
                    tc[tn] = c; tr[tn] = r; tn++;
                }
                if (tileAt(gc, gr - 1) == T_ROCK)
                {
                    lc[ln] = c; lr[ln] = r; ln++;
                }
            }
        int wantTorch = 1 + ((frnd() < 0.45f)? 1 : 0);
        for (int w = 0; w < wantTorch; w++)
        {
            int pick = -1;
            for (int tries = 0; (tries < 16) && (tn > 0) && (pick < 0); tries++)
            {
                int k = (int)(rnd32() % (unsigned)tn);
                if (!usedCells[gy + tr[k]][gx + tc[k]]) pick = k;
            }
            if (pick < 0) break;
            int gc = gx + tc[pick], gr = gy + tr[pick];
            int facing = (tileAt(gc - 1, gr) == T_ROCK)? -1 : 1;
            if ((tileAt(gc - 1, gr) == T_ROCK) && (tileAt(gc + 1, gr) == T_ROCK))
                facing = (rnd32() & 1u)? -1 : 1;
            addLight(gc, gr, LIGHT_TORCH, facing);
            usedCells[gr][gc] = 1;
        }
        int wantLamp = (frnd() < 0.60f)? 1 : 0;
        if ((wantLamp == 0) && (frnd() < 0.25f)) wantLamp = 1;
        for (int w = 0; w < wantLamp; w++)
        {
            int pick = -1;
            for (int tries = 0; (tries < 16) && (ln > 0) && (pick < 0); tries++)
            {
                int k = (int)(rnd32() % (unsigned)ln);
                if (!usedCells[gy + lr[k]][gx + lc[k]]) pick = k;
            }
            if (pick < 0) break;
            int gc = gx + lc[pick], gr = gy + lr[pick];
            addLight(gc, gr, LIGHT_LAMP, 0);
            usedCells[gr][gc] = 1;
        }
        // campsite campfire spot on a free low floor cell (~55 % of rooms)
        if (frnd() < 0.55f)
        {
            int fc2[32], fr2[32], fn2 = 0;
            for (int r = 3; r <= 5; r++)
                for (int c = 1; c <= 8; c++)
                {
                    int gr = gy + r, gc = gx + c;
                    if (tiles[gr][gc] != T_EMPTY) continue;
                    if (usedCells[gr][gc]) continue;
                    unsigned char below = (gr + 1 < LEVEL_H)? tiles[gr + 1][gc] : T_ROCK;
                    if ((below != T_ROCK) && (below != T_PLAT)) continue;
                    fc2[fn2] = c; fr2[fn2] = r; fn2++;
                }
            if (fn2 > 0)
            {
                int pick = (int)(rnd32() % (unsigned)fn2);
                addLight(gx + fc2[pick], gy + fr2[pick], LIGHT_FIRE, 0);
                usedCells[gy + fr2[pick]][gx + fc2[pick]] = 1;
            }
        }
    }

    // decoration (non-interactive): vines under rock, plants, skeletons, chests
    {
        unsigned char decoUsed[LEVEL_H][LEVEL_W];
        memset(decoUsed, 0, sizeof(decoUsed));
        for (int r = 1; r < LEVEL_H - 1; r++)
            for (int c = 1; c < LEVEL_W - 1; c++)
            {
                if (tiles[r][c] != T_EMPTY) continue;
                if (usedCells[r][c]) continue;
                if (tileAt(c, r - 1) != T_ROCK) continue;
                unsigned int h = hash32(lseed ^ ((unsigned int)c*2654435761u) ^
                                        ((unsigned int)r*2246822519u) ^ 0x51u);
                if ((h % 100u) < 26u)
                {
                    addDeco(c, r, DECO_VINE, (int)((h >> 8) & 1u));
                    decoUsed[r][c] = 1;
                }
            }
        for (int idx = 0; idx < ROOM_N; idx++)
        {
            int rx = idx % ROOMS_X, ry = idx / ROOMS_X;
            int gx = rx*ROOM_W, gy = ry*ROOM_H;
            int cc[40], cr[40], cn = 0;
            for (int r = 1; r <= 5; r++)
                for (int c = 1; c <= 8; c++)
                {
                    int gr = gy + r, gc = gx + c;
                    if (tiles[gr][gc] != T_EMPTY) continue;
                    if (usedCells[gr][gc] || decoUsed[gr][gc]) continue;
                    unsigned char below = (gr + 1 < LEVEL_H)? tiles[gr + 1][gc] : T_ROCK;
                    if ((below != T_ROCK) && (below != T_PLAT)) continue;
                    cc[cn] = c; cr[cn] = r; cn++;
                }
            if (idx == 0)
            {
                for (int k = 0; k < cn; k++)
                {
                    if ((cc[k] == 4) && (cr[k] == 5))
                    {
                        addDeco(gx + 4, gy + 5, DECO_SKEL, 0);
                        decoUsed[gy + 5][gx + 4] = 1;
                        usedCells[gy + 5][gx + 4] = 1;
                    }
                    if ((cc[k] == 8) && (cr[k] == 5))
                    {
                        addDeco(gx + 8, gy + 5, DECO_CHEST, 0);
                        decoUsed[gy + 5][gx + 8] = 1;
                        usedCells[gy + 5][gx + 8] = 1;
                    }
                }
            }
            else
            {
                int wantSkel = (frnd() < 0.65f)? 1 : 0;
                if ((wantSkel == 0) && (frnd() < 0.30f)) wantSkel = 1;
                for (int w = 0; w < wantSkel; w++)
                {
                    int pick = -1;
                    for (int tries = 0; (tries < 16) && (cn > 0) && (pick < 0); tries++)
                    {
                        int k = (int)(rnd32() % (unsigned)cn);
                        if (!usedCells[gy + cr[k]][gx + cc[k]] && !decoUsed[gy + cr[k]][gx + cc[k]]) pick = k;
                    }
                    if (pick < 0) break;
                    addDeco(gx + cc[pick], gy + cr[pick], DECO_SKEL, (int)(rnd32() & 1u));
                    decoUsed[gy + cr[pick]][gx + cc[pick]] = 1;
                    usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                }
                if (frnd() < 0.55f)
                {
                    int pick = -1;
                    for (int tries = 0; (tries < 16) && (cn > 0) && (pick < 0); tries++)
                    {
                        int k = (int)(rnd32() % (unsigned)cn);
                        if (!usedCells[gy + cr[k]][gx + cc[k]] && !decoUsed[gy + cr[k]][gx + cc[k]]) pick = k;
                    }
                    if (pick >= 0)
                    {
                        addDeco(gx + cc[pick], gy + cr[pick], DECO_CHEST, (int)(rnd32() & 1u));
                        decoUsed[gy + cr[pick]][gx + cc[pick]] = 1;
                        usedCells[gy + cr[pick]][gx + cc[pick]] = 1;
                    }
                }
            }
            for (int k = 0; k < cn; k++)
            {
                int gr = gy + cr[k], gc = gx + cc[k];
                if (usedCells[gr][gc] || decoUsed[gr][gc]) continue;
                unsigned int h = hash32(lseed ^ ((unsigned int)gc*2654435761u) ^
                                        ((unsigned int)gr*2246822519u) ^ 0xA3u);
                if ((h % 100u) < 26u)
                {
                    addDeco(gc, gr, DECO_GRASS, (int)((h >> 8) % 3u));
                    decoUsed[gr][gc] = 1;
                }
            }
        }
    }

    // water drips falling from exposed rock undersides (start room gets three fixed drips
    // on a staggered 1.8 s cycle so at least one drop or splash is always visible there)
    int forceIdx = 0;
    for (int r = 0; r < LEVEL_H - 1; r++)
        for (int c = 1; c < LEVEL_W - 1; c++)
        {
            if (tiles[r][c] != T_ROCK) continue;
            if (tileAt(c, r + 1) != T_EMPTY) continue;
            if (dripN >= DRIP_MAX) continue;
            unsigned int h = hash32(lseed ^ ((unsigned int)c*2654435761u) ^
                                    ((unsigned int)r*2246822519u) ^ 0x77u);
            int force = (r == 0) && ((c == 1) || (c == 4) || (c == 5));
            if (!force && ((h % 100u) >= 24u)) continue;
            float y0 = (float)(r + 1)*TILE + 2.0f;
            int lr = r + 1;
            while ((lr < LEVEL_H) && (tiles[lr][c] != T_ROCK) && (tiles[lr][c] != T_PLAT)) lr++;
            if (lr >= LEVEL_H) continue;
            float landY = (float)lr*TILE;
            if ((landY - y0) < 22.0f) continue;
            Drip *d = &drips[dripN++];
            d->x = (float)c*TILE + 2.0f + (float)((h >> 8) & 7u);
            d->y0 = y0;
            d->landY = landY;
            d->fallT = sqrtf(2.0f*(landY - y0)/380.0f);
            if (force)
            {
                d->period = 1.8f;
                d->phase = 0.6f*(float)forceIdx;
                forceIdx++;
            }
            else
            {
                d->period = 1.2f + 1.0f*((float)((h >> 12) & 0xFFu)/255.0f);
                d->phase = (float)((h >> 20) & 0xFFu)/255.0f*d->period;
            }
        }

    TraceLog(LOG_INFO, "CAVE level=%d seed=%08x rooms=16 conn=%d chicks=%d pots=%d potions=%d lights=%d deco=%d drips=%d start=(%.0f,%.0f)",
             levelNo, seed, connected, chicksTotal, potsTotal, potionN, torchN, decoN, dripN, plX, plY);
}

void nextLevel(void)
{
    levelNo++;
    unsigned int s = hash32(lseed ^ (0x9E3779B9u*(unsigned int)levelNo) ^ 0x5BD1E995u);
    if (s == 0u) s = 1u;
    caveGenerate(s);
    TraceLog(LOG_INFO, "CAVE next level=%d seed=%08x chicks=%d potions=%d", levelNo, s, chicksTotal, potionN);
}


/* Player physics, rope, shooting, pickups */
/* ------------------------------------------------------------------------------------------
 * Player physics, rope, shooting, pickups
 * ---------------------------------------------------------------------------------------- */

void moveX(float dx)
{
    plX += dx;
    int r0 = (int)floorf((plY - PH + 0.001f)/TILE);
    int r1 = (int)floorf((plY - 0.001f)/TILE);
    if (r0 < 0) r0 = 0;
    if (r1 >= LEVEL_H) r1 = LEVEL_H - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = 0; c < LEVEL_W; c++)
        {
            if (tiles[r][c] != T_ROCK) continue;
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
    if (c1 >= LEVEL_W) c1 = LEVEL_W - 1;
    grounded = 0;
    if (dy >= 0.0f)
    {
        float landY = 1.0e9f;
        for (int r = 0; r < LEVEL_H; r++)
        {
            float top = (float)(r*TILE);
            if (top < oldY - 0.5f) continue;
            if (top > plY + 0.001f) continue;
            for (int c = c0; c <= c1; c++)
            {
                unsigned char t = tiles[r][c];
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
        for (int r = 0; r < LEVEL_H; r++)
        {
            float bot = (float)((r + 1)*TILE);
            if (oldHead < bot - 0.5f) continue;
            if ((plY - PH) >= bot) continue;
            for (int c = c0; c <= c1; c++)
            {
                if (tiles[r][c] != T_ROCK) continue;
                float tx0 = (float)(c*TILE), tx1 = (float)((c + 1)*TILE);
                if ((plX + PHW <= tx0) || (plX - PHW >= tx1)) continue;
                plY = bot + PH;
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
            while ((rd < LEVEL_H - 1) && (tileAt(c, rd + 1) == ct)) rd++;
            ropeCol = c;
            ropeCenterX = (float)c*TILE + TILE*0.5f;
            ropeTopY = (float)ru*TILE;
            if (ropeTopY < (float)TILE + PH) ropeTopY = (float)TILE + PH;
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
        if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) { b->active = 0; continue; }
        unsigned char t = tiles[r][c];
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
    for (int i = 0; i < chickN; i++)
    {
        Pickup *p = &chicks[i];
        if (p->taken) continue;
        float x0 = p->x - 4.0f, x1 = p->x + 4.0f;
        float y0 = p->y - 8.0f, y1 = p->y;
        if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
        p->taken = 1;
        chicksGot++;
        runScore += 100;
        if (runScore > highScore) highScore = runScore;
        audio_play_coin();
        for (int k = 0; k < 6; k++)
        {
            float a = 6.2831853f*(float)k/6.0f + 0.4f;
            fxSpawn(p->x, p->y - 4.0f, 46.0f*cosf(a), 46.0f*sinf(a) - 14.0f, 0.34f,
                    (k & 1)? (Color){ 255, 236, 120, 240 } : (Color){ 252, 180, 64, 240 });
        }
        TraceLog(LOG_INFO, "CAVE chick %d/%d x=%.0f y=%.0f", chicksGot, chicksTotal, p->x, p->y);
    }
    for (int i = 0; i < potionN; i++)
    {
        Pickup *p = &potions[i];
        if (p->taken) continue;
        float x0 = p->x - 3.0f, x1 = p->x + 3.0f;
        float y0 = p->y - 10.0f, y1 = p->y;
        if ((px1 <= x0) || (px0 >= x1) || (py1 <= y0) || (py0 >= y1)) continue;
        p->taken = 1;
        potionsGot++;
        runScore += 50;
        if (runScore > highScore) highScore = runScore;
        audio_play_coin();
        for (int k = 0; k < 5; k++)
        {
            float a = 6.2831853f*(float)k/5.0f + 0.9f;
            fxSpawn(p->x, p->y - 5.0f, 40.0f*cosf(a), 40.0f*sinf(a) - 12.0f, 0.32f,
                    (k & 1)? (Color){ 224, 170, 255, 240 } : (Color){ 160, 86, 216, 240 });
        }
        TraceLog(LOG_INFO, "CAVE potion %d x=%.0f y=%.0f", potionsGot, p->x, p->y);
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


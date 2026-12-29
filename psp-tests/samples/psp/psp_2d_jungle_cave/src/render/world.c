#include "cave.h"

static void drawHangChainPbd(const HangPbd *h, float x, float y)
{
    if ((h == NULL) || (h->n < 2))
    {
        for (int k = 0; k <= 3; k++)
            DrawRectangle((int)floorf(x + 6.0f), (int)floorf(y + (float)k*3.0f), 2, 2,
                          (Color){ 112, 118, 134, 255 });
        return;
    }
    for (int i = 0; i < h->n - 1; i++)
    {
        float x0 = h->x[i], y0 = h->y[i];
        float x1 = h->x[i + 1], y1 = h->y[i + 1];
        int steps = (int)ceilf(sqrtf((x1 - x0)*(x1 - x0) + (y1 - y0)*(y1 - y0))/3.0f);
        if (steps < 1) steps = 1;
        for (int st = 0; st <= steps; st++)
        {
            float u = (float)st/(float)steps;
            int px = (int)floorf(x0 + (x1 - x0)*u);
            int py = (int)floorf(y0 + (y1 - y0)*u);
            DrawRectangle(px, py, 2, 2,
                          ((st & 1)? (Color){ 132, 138, 154, 255 } : (Color){ 112, 118, 134, 255 }));
        }
    }
}

static void drawHangRopePbd(const HangPbd *h, float x, float y)
{
    const Color rL = { 214, 188, 136, 255 };
    const Color rM = { 174, 148, 102, 255 };
    const Color rD = { 126, 104, 68, 255 };
    const Color rH = { 236, 214, 164, 255 };
    const Color rS = { 96, 80, 52, 255 };
    if ((h == NULL) || (h->n < 2))
    {
        for (int k = 0; k < 6; k++)
            DrawRectangle((int)floorf(x + 5.0f), (int)floorf(y + (float)k*2.0f), 2, 2,
                          (k & 1)? rM : rD);
        return;
    }
    int idx = 0;
    for (int i = 0; i < h->n - 1; i++)
    {
        float x0 = h->x[i], y0 = h->y[i];
        float x1 = h->x[i + 1], y1 = h->y[i + 1];
        int steps = (int)ceilf(sqrtf((x1 - x0)*(x1 - x0) + (y1 - y0)*(y1 - y0))/2.0f);
        if (steps < 1) steps = 1;
        for (int st = 0; st < steps; st++)
        {
            float u = (float)st/(float)steps;
            int px = (int)floorf(x0 + (x1 - x0)*u);
            int py = (int)floorf(y0 + (y1 - y0)*u);
            Color c = (idx % 3 == 0)? rL : ((idx % 3 == 1)? rM : rD);
            if (idx % 7 == 0) c = rH;
            if (idx % 11 == 0) c = rS;
            DrawRectangle(px, py, 2, 2, c);
            idx++;
        }
    }
}

static float ropeChainXAtY(const RopePbd *rp, float y)
{
    int n = rp->n;
    if (y <= rp->y[0]) return rp->x[0];
    if (y >= rp->y[n - 1]) return rp->x[n - 1];
    for (int i = 0; i < n - 1; i++)
    {
        float y0 = rp->y[i], y1 = rp->y[i + 1];
        float lo = (y0 < y1)? y0 : y1;
        float hi = (y0 < y1)? y1 : y0;
        if ((y >= lo) && (y <= hi))
        {
            float u = (fabsf(y1 - y0) > 1e-4f)? (y - y0)/(y1 - y0) : 0.0f;
            return rp->x[i] + (rp->x[i + 1] - rp->x[i])*u;
        }
    }
    float best = 1e9f;
    float x = rp->cx;
    for (int i = 0; i < n; i++)
    {
        float dy = fabsf(rp->y[i] - y);
        if (dy < best) { best = dy; x = rp->x[i]; }
    }
    return x;
}

static void drawRopeChainPbd(const RopePbd *rp, int clipY0, int clipY1)
{
    const Color rL = { 214, 188, 136, 255 };
    const Color rM = { 174, 148, 102, 255 };
    const Color rD = { 126, 104, 68, 255 };
    const Color rH = { 236, 214, 164, 255 };
    const Color rS = { 96, 80, 52, 255 };
    int y0 = (int)floorf(rp->topY);
    int y1 = (int)floorf(rp->botY) - 1;
    if (y0 < clipY0) y0 = clipY0;
    if (y1 > clipY1) y1 = clipY1;
    if (y0 > y1) return;
    int prevPx = 0;
    for (int y = y0; y <= y1; y++)
    {
        float x = ropeChainXAtY(rp, (float)y + 0.5f);
        int px = (int)floorf(x) - 1;
        if ((y > y0) && (abs(px - prevPx) > 1))
        {
            int a = (prevPx < px)? prevPx : px;
            int b = (prevPx < px)? px : prevPx;
            for (int xx = a; xx <= b; xx++)
                DrawRectangle(xx, y, 2, 1, rM);
        }
        prevPx = px;
        int band = ((y % 6) + 6) % 6;
        Color c0 = rM, c1 = rD;
        switch (band)
        {
            case 0: c0 = rL; c1 = rM; break;
            case 1: c0 = rM; c1 = rD; break;
            case 2: c0 = rH; c1 = rD; break;
            case 3: c0 = rL; c1 = rS; break;
            case 4: c0 = rM; c1 = rM; break;
            default: c0 = rD; c1 = rD; break;
        }
        DrawRectangle(px, y, 1, 1, c0);
        DrawRectangle(px + 1, y, 1, 1, c1);
    }
}

/* ---------------- sprint 024: procedural doorway portals + merged bridge deck --------- */
static void drawDoorPortal(int rx, int ry, int dir, float t)
{
    (void)t;
    int rw = worldRoomW(rx), rh = worldRoomH(ry);
    if ((rw <= 0) || (rh <= 0)) return;
    int rx0 = g_game.colX0[rx], ry0 = g_game.rowY0[ry];
    int door0 = rh - 4;
    float yTop = (float)(ry0 + door0)*TILE;
    float yFloor = (float)(ry0 + rh - 2)*TILE;
    float x0 = (float)(rx0 + ((dir == EX_R)? (rw - 1) : 0))*TILE;
    float wpx = (float)TILE;
    int ex = (dir == EX_R)? (rx + 1) : rx;
    unsigned int h = edgeDressingFor(worldLevelPlan()->seed, 0, ex, ry);
    int variant = (int)((h >> 5) & 3u);
    int kind = worldRoomConnectorKind(rx, ry, dir);

    if (kind == 1)
    {
        /* simple top iron bar holding the ceiling across the 2-tile opening */
        const Color iH = { 152, 160, 172, 255 };
        const Color iL = { 112, 120, 134, 255 };
        const Color iM = { 76, 84, 98, 255 };
        const Color iD = { 48, 54, 66, 255 };
        const Color iS = { 28, 32, 42, 255 };
        int barH = 4;
        int barY = (int)yTop - 3;
        int wint = (int)wpx;
        for (int x = 0; x < wint; x++)
        {
            int px = (int)x0 + x;
            for (int yy = 0; yy < barH; yy++)
            {
                Color c = iM;
                if (yy == 0) c = iH;
                else if (yy == 1) c = iL;
                else if (yy == barH - 1) c = iD;
                DrawRectangle(px, barY + yy, 1, 1, c);
            }
        }
        DrawRectangle((int)x0, barY + barH, wint, 1, iS);
        /* rivets/bolts along the bar */
        for (int x = 3; x < wint - 2; x += 4)
        {
            DrawRectangle((int)x0 + x, barY + 1, 1, 2, iD);
            DrawRectangle((int)x0 + x, barY + 1, 1, 1, iH);
        }
        /* heavier iron end bracket/strap holding the ceiling on the outer side */
        int sx = (dir == EX_R)? (int)x0 : (int)(x0 + wpx - 2.0f);
        DrawRectangle(sx, barY - 3, 2, barH + 6, iM);
        DrawRectangle(sx, barY - 3, 1, barH + 6, iL);
        DrawRectangle(sx + 1, barY - 3, 1, barH + 6, iD);
        DrawRectangle(sx, barY - 3, 2, 1, iS);
        DrawRectangle(sx, barY, 2, 1, iS);
        DrawRectangle(sx, barY + barH - 1, 2, 2, iD);
        return;
    }

    const Color wH = { 184, 136, 82, 255 };
    const Color wL = { 156, 110, 62, 255 };
    const Color wM = { 118, 80, 44, 255 };
    const Color wD = { 78, 52, 28, 255 };
    const Color wDD = { 46, 30, 16, 255 };

    int lintelH = 5;
    int lintelY = (int)yTop - 4;
    int lintelBot = lintelY + lintelH;         /* ~ yTop+1 */
    int postW = 3;
    int postX = (dir == EX_R)? (int)x0 : (int)(x0 + wpx - (float)postW);
    int postTop = lintelY + 1;
    int postBot = (int)yFloor - 1;

    /* planked lintel beam spanning this room's half of the doorway */
    {
        int wint = (int)wpx;
        int seamOff = (int)((h >> 8) & 3u);
        for (int x = 0; x < wint; x++)
        {
            int px = (int)x0 + x;
            int seam = ((x + seamOff) % 5) == 4;
            int gap = (variant == 3) && (x > 8) && (x < 12) && (x != 10);
            for (int yy = 0; yy < lintelH; yy++)
            {
                if (gap && (yy > 0)) continue;
                Color c = wM;
                if (yy == 0) c = wH;
                else if (yy == 1) c = wL;
                else if (yy >= lintelH - 1) c = wD;
                if (seam && (yy > 0) && (yy < lintelH - 1)) c = wD;
                DrawRectangle(px, lintelY + yy, 1, 1, c);
            }
            if (seam && ((x & 1) == 0))
                DrawRectangle(px, lintelY + 2, 2, 1, wDD);
        }
        DrawRectangle((int)x0, lintelY + lintelH, wint, 1, wDD);
    }

    /* vertical post on the outer side of this half */
    for (int yy = postTop; yy <= postBot; yy++)
    {
        DrawRectangle(postX, yy, 1, 1, wL);
        DrawRectangle(postX + 1, yy, 1, 1, wM);
        DrawRectangle(postX + 2, yy, 1, 1, wD);
    }
    DrawRectangle(postX, postBot - 2, postW, 3, wD);
    DrawRectangle(postX, postBot, postW, 1, wDD);
    DrawRectangle(postX, postTop, 2, 2, wH);
    DrawRectangle(postX + 1, postTop, 2, 1, wL);

    /* diagonal corner braces under the lintel */
    {
        int span = 4;
        int drop = 4;
        int sgn = (dir == EX_R)? 1 : -1;
        int xInner = (dir == EX_R)? (postX + postW) : (postX - 1);
        int yBase = lintelBot + 1;
        for (int k = 0; k < span; k++)
        {
            int bx = xInner + sgn*k;
            int by = yBase + ((span - 1 - k)*drop)/(span - 1);
            if (sgn < 0) bx -= 1;
            DrawRectangle(bx, by, 2, 1, wL);
            DrawRectangle(bx, by + 1, 2, 1, wM);
        }
    }
    /* small bolt/peg details on the post and lintel */
    DrawRectangle(postX, postTop + 7, 2, 1, wDD);
    DrawRectangle(postX, postTop + 15, 2, 1, wDD);
}

static int isBridgeDeckTile(int c, int r)
{
    if ((worldTileAt(c, r) != T_PLAT) || (worldTileAt(c, r + 1) != T_EMPTY)) return 0;
    int rx = worldRoomColOfTile(c), ry = worldRoomRowOfTile(r);
    if ((rx < 0) || (ry < 0)) return 0;
    int lx = c - g_game.colX0[rx];
    if ((lx == 0) && worldRoomMergedSeam(rx, ry, EX_L)) return 1;
    if ((lx == worldRoomW(rx) - 1) && worldRoomMergedSeam(rx, ry, EX_R)) return 1;
    return 0;
}

static void drawMergedBridge(int rx, int ry)
{
    int rw = worldRoomW(rx), rh = worldRoomH(ry);
    if ((rw <= 0) || (rh <= 0)) return;
    int rx0 = g_game.colX0[rx], ry0 = g_game.rowY0[ry];
    int bx = rx0 + rw;                         /* global column at the seam boundary */
    int gRow = ry0 + rh - 2;                   /* deck tile row (floor height) */
    int leftCols = 0, rightCols = 0;
    while ((leftCols < 3) && (worldTileAt(bx - 1 - leftCols, gRow) == T_PLAT) &&
           (worldTileAt(bx - 1 - leftCols, gRow + 1) == T_EMPTY)) leftCols++;
    while ((rightCols < 3) && (worldTileAt(bx + rightCols, gRow) == T_PLAT) &&
           (worldTileAt(bx + rightCols, gRow + 1) == T_EMPTY)) rightCols++;
    if ((leftCols + rightCols) <= 0) return;
    float xL = (float)(bx - leftCols)*TILE;
    float xR = (float)(bx + rightCols)*TILE;
    float yFloor = (float)gRow*TILE;
    int wpx = (int)(xR - xL);
    /* carved chasm under the span: dark void with jagged rock lips on both sides */
    {
        int depth = 7*TILE;
        int yTop = (int)(yFloor + TILE);
        const Color v0 = { 12, 17, 30, 255 };
        const Color v1 = { 7, 10, 20, 255 };
        const Color v2 = { 3, 4, 9, 255 };
        const Color rockD = { 34, 38, 54, 255 };
        const Color rockM = { 46, 52, 72, 255 };
        const Color rockL = { 60, 68, 92, 255 };
        int band = depth / 3;
        DrawRectangle((int)xL, yTop, wpx, band, v0);
        DrawRectangle((int)xL, yTop + band, wpx, band, v1);
        DrawRectangle((int)xL, yTop + 2*band, wpx, depth - 2*band, v2);
        /* jagged carved rock edges stepping into the pit (4px rows) */
        for (int y = 0; y < depth; y += 4)
        {
            unsigned int hh = hash32((unsigned int)(gRow*73856093) ^ (unsigned int)(y*19349663) ^
                                     (unsigned int)ry*2654435761u);
            int lw = 1 + (int)(hh & 3u);
            int rwj = 1 + (int)((hh >> 4) & 3u);
            if (y > depth/2) { lw = (lw > 1)? lw - 1 : 1; rwj = (rwj > 1)? rwj - 1 : 1; }
            Color c = ((y & 8) == 0)? rockM : rockD;
            DrawRectangle((int)xL, yTop + y, lw, 4, c);
            DrawRectangle((int)xR - rwj, yTop + y, rwj, 4, c);
            if (y == 0)
            {
                DrawRectangle((int)xL, yTop, lw, 1, rockL);
                DrawRectangle((int)xR - rwj, yTop, rwj, 1, rockL);
            }
        }
    }
    const Color wL = { 176, 130, 78, 255 };
    const Color wM = { 138, 96, 56, 255 };
    const Color wD = { 92, 62, 36, 255 };
    const Color wH = { 204, 160, 102, 255 };
    const Color rope = { 214, 188, 136, 255 };
    const Color ropeD = { 126, 104, 68, 255 };
    /* individual planks, each with its own slight vertical offset/sag and nail mark */
    {
        int nPlanks = wpx / 6;
        if (nPlanks < 2) nPlanks = 2;
        if (nPlanks > 8) nPlanks = 8;
        int pw = wpx / nPlanks;
        if (pw < 2) pw = wpx;
        for (int k = 0; k < nPlanks; k++)
        {
            int px0 = (int)xL + k*pw;
            int px1 = (k == nPlanks - 1)? (int)xR : (px0 + pw);
            unsigned int hh = hash32((unsigned int)(rx*73856093) ^ (unsigned int)(ry*19349663) ^
                                     ((unsigned int)k*2654435761u) ^ 0xB21D6E5u);
            int sag = ((k > 0) && (k < nPlanks - 1))? 1 : 0;   /* subtle U: middle planks slightly lower */
            int jitter = (int)(hh & 1u);
            int top = (int)yFloor + sag + jitter;
            int thick = 8 + (int)((hh >> 4) % 3u);             /* 8..10 px thick */
            int bottom = top + thick;
            for (int x = px0; x < px1; x++)
            {
                int edge = (x == px1 - 1);
                for (int y = top; y <= bottom; y++)
                {
                    int dy = y - top;
                    Color c = wM;
                    if (dy == 0) c = wH;
                    else if (dy == 1) c = wL;
                    else if (dy >= thick - 1) c = wD;
                    if (edge && (dy > 0)) c = wD;             /* 1 px dark gap between planks */
                    DrawRectangle(x, y, 1, 1, c);
                }
                /* plank nail / knot mark */
                if ((x == px0 + (px1 - px0)/2) && (thick >= 4))
                {
                    DrawRectangle(x, top + 3, 1, 2, wD);
                    DrawRectangle(x + 1, top + 4, 1, 1, wD);
                }
            }
            /* small dark underside lip under each plank */
            DrawRectangle(px0, bottom + 1, px1 - px0 - 1, 1, (Color){ 46, 30, 18, 255 });
        }
    }
    /* rope rail posts on the solid floor at both ends of the gap */
    float postL = xL - 4.0f, postR = xR + 1.0f;
    DrawRectangle((int)postL, (int)yFloor - 14.0f, 3, 14, wM);
    DrawRectangle((int)postL, (int)yFloor - 14.0f, 1, 14, wL);
    DrawRectangle((int)postL, (int)yFloor - 14.0f, 3, 2, wD);
    DrawRectangle((int)postL, (int)yFloor - 3.0f, 3, 3, wD);
    DrawRectangle((int)postR, (int)yFloor - 14.0f, 3, 14, wM);
    DrawRectangle((int)postR, (int)yFloor - 14.0f, 1, 14, wL);
    DrawRectangle((int)postR, (int)yFloor - 14.0f, 3, 2, wD);
    DrawRectangle((int)postR, (int)yFloor - 3.0f, 3, 3, wD);
    int railY = (int)yFloor - 11;
    int x0 = (int)postL + 3, x1 = (int)postR;
    if (x1 <= x0) x1 = x0 + 1;
    for (int px = x0; px <= x1; px++)
    {
        float u = (float)(px - x0)/(float)(x1 - x0);
        int sy = railY + (int)(sinf(u*3.14159265f)*4.0f);
        DrawRectangle(px, sy, 1, 1, ((px & 2)? rope : ropeD));
        if ((px % 7) == 0) DrawRectangle(px, sy + 1, 1, 2, ropeD);
    }
    /* small rag knot on right post */
    DrawRectangle((int)postR - 1, (int)yFloor - 13.0f, 2, 3, (Color){ 148, 60, 52, 255 });
}

static void drawRoomEdgeDressing(float t, float cX, float cY, float halfWv, float halfHv)
{
    (void)t; (void)cX; (void)cY; (void)halfWv; (void)halfHv;
    float vx0 = cX - halfWv - 32.0f, vx1 = cX + halfWv + 32.0f;
    float vy0 = cY - halfHv - 32.0f, vy1 = cY + halfHv + 32.0f;
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        const CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int rry = 0; rry < CHUNK_ROOMS_Y; rry++)
            for (int rrx = 0; rrx < CHUNK_ROOMS_X; rrx++)
            {
                int rx = ch->cx*CHUNK_ROOMS_X + rrx;
                int ry = ch->cy*CHUNK_ROOMS_Y + rry;
                if ((rx >= gridW) || (ry >= gridH)) continue;
                if ((rx == 0) && (ry == 0)) continue;
                int rw = worldRoomW(rx), rh = worldRoomH(ry);
                float x0 = (float)g_game.colX0[rx]*TILE;
                float x1 = (float)(g_game.colX0[rx] + rw)*TILE;
                float y0 = (float)g_game.rowY0[ry]*TILE;
                float y1 = (float)(g_game.rowY0[ry] + rh)*TILE;
                if ((x1 < vx0) || (x0 > vx1) || (y1 < vy0) || (y0 > vy1)) continue;
                unsigned char ex = worldRoomFinalExits(rx, ry);
                if ((ex & EX_R) && worldRoomMergedSeam(rx, ry, EX_R))
                    drawMergedBridge(rx, ry);
            }
    }
}

static void drawDoorFramesFront(float t, float cX, float cY, float halfWv, float halfHv)
{
    float vx0 = cX - halfWv - 32.0f, vx1 = cX + halfWv + 32.0f;
    float vy0 = cY - halfHv - 32.0f, vy1 = cY + halfHv + 32.0f;
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        const CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int rry = 0; rry < CHUNK_ROOMS_Y; rry++)
            for (int rrx = 0; rrx < CHUNK_ROOMS_X; rrx++)
            {
                int rx = ch->cx*CHUNK_ROOMS_X + rrx;
                int ry = ch->cy*CHUNK_ROOMS_Y + rry;
                if ((rx >= gridW) || (ry >= gridH)) continue;
                if ((rx == 0) && (ry == 0)) continue;
                int rw = worldRoomW(rx), rh = worldRoomH(ry);
                float x0 = (float)g_game.colX0[rx]*TILE;
                float x1 = (float)(g_game.colX0[rx] + rw)*TILE;
                float y0 = (float)g_game.rowY0[ry]*TILE;
                float y1 = (float)(g_game.rowY0[ry] + rh)*TILE;
                if ((x1 < vx0) || (x0 > vx1) || (y1 < vy0) || (y0 > vy1)) continue;
                unsigned char ex = worldRoomFinalExits(rx, ry);
                if (ex & EX_R)
                {
                    if (!worldRoomMergedSeam(rx, ry, EX_R) && (rx + 1 < gridW))
                        drawDoorPortal(rx, ry, EX_R, t);
                }
                if (ex & EX_L)
                {
                    if (!worldRoomMergedSeam(rx, ry, EX_L) && (rx > 0))
                        drawDoorPortal(rx, ry, EX_L, t);
                }
            }
    }
}

void drawWorld(float t)
{
    Camera2D cam = makeCaveCam();
    BeginMode2D(cam);

    const float halfW = (VW*S*0.5f)/viewZoomRender;
    const float halfH = (VH*S*0.5f)/viewZoomRender;
    int c0 = (int)floorf((camTX - halfW - TILE)/TILE);
    int c1 = (int)floorf((camTX + halfW)/TILE) + 1;
    int r0 = (int)floorf((camTY - halfH - TILE)/TILE);
    int r1 = (int)floorf((camTY + halfH)/TILE) + 1;
    if (c0 < 0) c0 = 0;
    if (c1 >= worldW) c1 = worldW - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= worldH) r1 = worldH - 1;
    const float pickVx0 = camTX - halfW - 32.0f, pickVx1 = camTX + halfW + 32.0f;
    const float pickVy0 = camTY - halfH - 32.0f, pickVy1 = camTY + halfH + 32.0f;
    int tcrx[24], tcry[24];
    unsigned char tctr[24], tctg[24], tctb[24];
    int tcn = 0;

    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            unsigned char tl = tileAt(c, r);
            if (tl == T_EMPTY) continue;
            float x = (float)(c*TILE), y = (float)(r*TILE);
            switch (tl)
            {
                case T_ROCK:
                {
                    unsigned int n = hash32((unsigned int)(c*73856093) ^ (unsigned int)(r*19349663));
                    int mask = ((tileAt(c, r - 1) != T_ROCK)? 1 : 0) | ((tileAt(c + 1, r) != T_ROCK)? 2 : 0) |
                               ((tileAt(c, r + 1) != T_ROCK)? 4 : 0) | ((tileAt(c - 1, r) != T_ROCK)? 8 : 0);
                    unsigned char v = (unsigned char)(236 + (n & 15u));
                    int trx = worldRoomColOfTile(c), tryy = worldRoomRowOfTile(r);
                    unsigned char tr = 255, tg = 255, tb = 255;
                    int foundT = 0;
                    for (int k = 0; k < tcn; k++)
                        if ((tcrx[k] == trx) && (tcry[k] == tryy))
                        {
                            tr = tctr[k]; tg = tctg[k]; tb = tctb[k];
                            foundT = 1;
                            break;
                        }
                    if (!foundT)
                    {
                        worldThemeTint(worldRoomTheme(trx, tryy), &tr, &tg, &tb);
                        if (tcn < 24)
                        {
                            tcrx[tcn] = trx; tcry[tcn] = tryy;
                            tctr[tcn] = tr; tctg[tcn] = tg; tctb[tcn] = tb;
                            tcn++;
                        }
                    }
                    Color tint = { (unsigned char)((int)v*tr/255), (unsigned char)((int)v*tg/255),
                                   (unsigned char)((int)v*tb/255), 255 };
                    if (mask != 0)
                    {
                        // baked edge tile: 24x24 art (2-px transparent pad) drawn at 16x16
                        // logical so cobbles protrude 2 logical px into the air
                        DrawTexturePro(atlas, rcRockEdge(mask, (int)((n >> 8) % 3u)),
                                       (Rectangle){ x - 2.0f, y - 2.0f, (float)TILE + 4.0f, (float)TILE + 4.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
                    }
                    else
                    {
                        DrawTexturePro(atlas, rcRockFill[(n >> 8) & 3u],
                                       (Rectangle){ x, y, (float)TILE, (float)TILE },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, tint);
                    }
                    if (((mask & 1) != 0) && (((n >> 5) & 7u) < 2u))
                        DrawTexturePro(atlas, rcMoss[(n >> 8) & 1u], (Rectangle){ x, y, 12.0f, 4.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                }
                case T_PLAT:
                    if (isBridgeDeckTile(c, r)) break;   /* arched bridge deck drawn in edge pass */
                    DrawTexturePro(atlas, rcPlat, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_ROPE:
                    if (ropePbdFindChain(c, r) != NULL) break;   /* drawn as one continuous braid */
                    DrawTexturePro(atlas, rcRope, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_LADDER:
                    DrawTexturePro(atlas, rcLadder, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    /* top of a ladder under a platform: carry the top segment
                     * over the platform tile so it meets the platform surface */
                    if ((r > 0) && (tileAt(c, r - 1) == T_PLAT))
                        DrawTexturePro(atlas, rcLadder,
                                       (Rectangle){ x, y - (float)TILE, (float)TILE, (float)TILE },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_POT:
                    DrawTexturePro(atlas, rcPot, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                default:
                    break;
            }
        }

    // dynamic ropes drawn as one continuous braid using the PBD particle curve
    for (int ci = 0; ci < ROPE_PBD_CHAINS; ci++)
    {
        const RopePbd *rp = &g_game.ropes[ci];
        if (!rp->active || (rp->n < 2)) continue;
        if ((rp->cx + 8.0f < camTX - halfW) || (rp->cx - 8.0f > camTX + halfW)) continue;
        if ((rp->botY < camTY - halfH) || (rp->topY > camTY + halfH)) continue;
        int clipY0 = (int)floorf(camTY - halfH - 2.0f);
        int clipY1 = (int)ceilf(camTY + halfH + 2.0f);
        drawRopeChainPbd(rp, clipY0, clipY1);
    }

    drawRoomEdgeDressing(t, camTX, camTY, halfW, halfH);

    // decoration: vines, floor plants, moss (in tile loop), skeletons, chests
    {
        float vx0 = camTX - halfW - 12.0f, vx1 = camTX + halfW + 12.0f;
        float vy0 = camTY - halfH - 12.0f, vy1 = camTY + halfH + 12.0f;
        for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
        {
            const CaveChunk *ch = &g_game.chunks[ci];
            if (!ch->valid || !ch->inWindow) continue;
            for (int i = 0; i < ch->decoN; i++)
            {
                const Deco *d = &ch->decos[i];
                if ((d->x + 16.0f < vx0) || (d->x > vx1) || (d->y + 36.0f < vy0) || (d->y > vy1)) continue;
                switch (d->type)
                {
                    case DECO_VINE:
                        DrawTexturePro(atlas, rcVine[d->variant & 1u], (Rectangle){ d->x, d->y, 12.0f, 12.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    case DECO_GRASS:
                        DrawTexturePro(atlas, rcGrass[d->variant % 3u], (Rectangle){ d->x, d->y, 12.0f, 12.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    case DECO_SKEL:
                        DrawTexturePro(atlas, rcSkel[d->variant & 1u],
                                       (Rectangle){ d->x - 2.0f, d->y + 2.0f, 16.0f, 10.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    case DECO_CHEST:
                        if ((d->variant % 3u) == 2u)
                            DrawTexturePro(atlas, rcDecoArt(ART_CHEST_OPEN),
                                           (Rectangle){ d->x, d->y + 2.0f, 12.0f, 10.0f },
                                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        else
                            DrawTexturePro(atlas, rcChest[d->variant & 1u],
                                           (Rectangle){ d->x, d->y + 2.0f, 12.0f, 10.0f },
                                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    case DECO_CRATE:
                    case DECO_BARREL:
                    case DECO_POTSH:
                    case DECO_CRYSTAL:
                    case DECO_MUSHROOM:
                    case DECO_SKULL:
                    case DECO_BONES:
                    case DECO_ROCK:
                    case DECO_BOTTLE:
                    case DECO_BOOK:
                    {
                        int base = ART_CRATE, nvar = 3;
                        switch (d->type)
                        {
                            case DECO_CRATE: base = ART_CRATE; nvar = 3; break;
                            case DECO_BARREL: base = ART_BARREL; nvar = 3; break;
                            case DECO_POTSH: base = ART_POT; nvar = 2; break;
                            case DECO_CRYSTAL: base = ART_CRYSTAL; nvar = 3; break;
                            case DECO_MUSHROOM: base = ART_MUSHROOM; nvar = 3; break;
                            case DECO_SKULL: base = ART_SKULL; nvar = 2; break;
                            case DECO_BONES: base = ART_BONES; nvar = 3; break;
                            case DECO_ROCK: base = ART_ROCK; nvar = 3; break;
                            case DECO_BOTTLE: base = ART_BOTTLE; nvar = 3; break;
                            case DECO_BOOK: base = ART_BOOK; nvar = 3; break;
                            default: break;
                        }
                        int var = (int)d->variant % nvar;
                        DrawTexturePro(atlas, rcDecoArt(base + var),
                                       (Rectangle){ d->x + 1.0f, d->y + 2.0f, 10.0f, 10.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    }
                    case DECO_COBWEB:
                    {
                        int v = (int)(d->variant % 2u);
                        int tc = (int)(d->x/TILE), tr = (int)(d->y/TILE);
                        int wallL = (tileAt(tc - 1, tr) == T_ROCK);
                        int wallR = (tileAt(tc + 1, tr) == T_ROCK);
                        Rectangle src = rcDecoArt(ART_COBWEB + v);
                        if (wallR && !wallL) src.width = -src.width;
                        DrawTexturePro(atlas, src,
                                       (Rectangle){ d->x + 1.0f, d->y, 10.0f, 10.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    }
                    case DECO_BANNER:
                        DrawTexturePro(atlas, rcDecoArt(ART_BANNER + (int)(d->variant % 3u)),
                                       (Rectangle){ d->x + 1.0f, d->y, 10.0f, 10.0f },
                                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                        break;
                    case DECO_CHAIN:
                    case DECO_HANGROPE:
                    {
                        const HangPbd *h = hangPbdFind(d->x, d->y);
                        if (d->type == DECO_CHAIN) drawHangChainPbd(h, d->x, d->y);
                        else drawHangRopePbd(h, d->x, d->y);
                        break;
                    }
                    default:
                        break;
                }
            }
        }
    }

    // wall torches and swinging oil lamps (mounted on rock surfaces)
    {
        float vx0 = camTX - halfW - 16.0f, vx1 = camTX + halfW + 16.0f;
        float vy0 = camTY - halfH - 16.0f, vy1 = camTY + halfH + 16.0f;
        for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
        {
            const CaveChunk *ch = &g_game.chunks[ci];
            if (!ch->valid || !ch->inWindow) continue;
            for (int i = 0; i < ch->lightN; i++)
            {
            const Torch *th = &ch->lights[i];
            if ((th->cx + 12.0f < vx0) || (th->cx > vx1) || (th->cy + 28.0f < vy0) || (th->cy > vy1)) continue;
            if (th->type == LIGHT_LAMP)
            {
                // PBD chain: draw links along the simulated chain particles, then hang the
                // lamp body from the top ring using the bottom segment direction
                float tx = th->lampX[LAMP_PBD_N - 1];
                float ty = th->lampY[LAMP_PBD_N - 1];
                float dirx = tx - th->lampX[LAMP_PBD_N - 2];
                float diry = ty - th->lampY[LAMP_PBD_N - 2];
                float dl = sqrtf(dirx*dirx + diry*diry);
                if (dl < 1e-4f) { dirx = 0.0f; diry = 1.0f; }
                else { dirx /= dl; diry /= dl; }
                float ang = atan2f(dirx, diry);
                for (int k = 0; k < LAMP_PBD_N - 1; k++)
                {
                    float x0 = th->lampX[k], y0 = th->lampY[k];
                    float x1 = th->lampX[k + 1], y1 = th->lampY[k + 1];
                    int steps = (int)ceilf(sqrtf((x1 - x0)*(x1 - x0) + (y1 - y0)*(y1 - y0))/2.0f);
                    if (steps < 1) steps = 1;
                    for (int st = 0; st <= steps; st++)
                    {
                        float u = (float)st/(float)steps;
                        int lx = (int)floorf(x0 + (x1 - x0)*u);
                        int ly = (int)floorf(y0 + (y1 - y0)*u);
                        DrawRectangle(lx, ly, 1, 1, (Color){ 112, 118, 134, 255 });
                    }
                }
                DrawTexturePro(atlas, rcLamp, (Rectangle){ tx, ty, 12.0f, 12.0f },
                               (Vector2){ 6.0f, 0.0f }, -ang*57.29578f, WHITE);
            }
            else if (th->type == LIGHT_BRAZIER)
            {
                int bv = (int)(th->variant % 3u);
                DrawTexturePro(atlas, rcDecoArt(ART_BRAZIER + bv),
                               (Rectangle){ th->cx + 1.0f, th->cy + 2.0f, 10.0f, 10.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                /* animated fire licks and rising embers (dim embers for variant 1) */
                int tongues = (bv == 1)? 0 : 5;
                for (int k = 0; k < tongues; k++)
                {
                    float per = 0.40f + 0.07f*(float)(k % 3);
                    float ph = fmodf(t/per + th->phase*0.41f + (float)k*0.37f, 1.0f);
                    float wob = sinf(t*8.5f + th->phase + (float)k*1.9f);
                    int lx = (int)floorf(th->cx + 4.0f + (float)(k % 3) + wob*(0.7f + 1.3f*ph));
                    int ly = (int)floorf(th->cy + 5.0f - ph*(5.0f + 1.2f*(float)(k & 1)));
                    int a = (int)(230.0f*(1.0f - ph*ph));
                    if (a < 24) continue;
                    Color fc = (ph < 0.32f)? (Color){ 255, 226, 134, (unsigned char)a }
                             : ((ph < 0.65f)? (Color){ 255, 150, 44, (unsigned char)a }
                                            : (Color){ 236, 96, 28, (unsigned char)a });
                    DrawRectangle(lx, ly, (ph < 0.5f)? 2 : 1, 2, fc);
                }
                int sparks = (bv == 1)? 2 : 4;
                for (int k = 0; k < sparks; k++)
                {
                    float ph = fmodf(t*(bv == 1 ? 0.35f : 0.6f) + th->phase + (float)k*0.27f, 1.0f);
                    if (ph < 0.05f) continue;
                    int ex = (int)floorf(th->cx + 6.0f + sinf((float)k*2.3f + t*2.0f + ph*4.0f)*(2.0f + 2.5f*ph));
                    int ey = (int)floorf(th->cy + (bv == 1 ? 5.0f : 3.0f) - ph*(bv == 1 ? 5.0f : 11.0f));
                    int ea = (int)((bv == 1 ? 150.0f : 220.0f)*(1.0f - ph));
                    if (ea > 20)
                        DrawRectangle(ex, ey, 1, 1, (Color){ 255, (unsigned char)(196 - (int)(70.0f*ph)),
                                                              (bv == 1)? 60 : 70, (unsigned char)ea });
                }
            }
            else if (th->type == LIGHT_DECOTORCH)
            {
                int tv = (int)(th->variant % 3u);
                int mirror = (th->facing > 0);
                Rectangle src = rcDecoArt(ART_TORCH + tv);
                if (mirror) src.width = -src.width;
                DrawTexturePro(atlas, src,
                               (Rectangle){ th->cx + 1.0f, th->cy + 1.0f, 10.0f, 10.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                /* tiny animated flame flicker on the lit variants */
                if (tv != 1)
                {
                    int fr = ((int)(t*10.0f + th->phase) & 1);
                    int flx = (int)floorf(th->cx + (mirror ? 3.0f : 7.0f)) + (mirror ? fr : -fr);
                    int fly = (int)floorf(th->cy + 2.0f) - fr;
                    DrawRectangle(flx, fly, 2, 2, (tv == 2)? (Color){ 190, 236, 255, 230 } : (Color){ 255, 226, 134, 235 });
                    DrawRectangle(flx + (mirror ? 0 : 1), fly - 1, 1, 1, (tv == 2)? (Color){ 232, 246, 255, 220 } : (Color){ 255, 244, 170, 225 });
                }
                else
                {
                    float ph = fmodf(t*0.5f + th->phase, 1.0f);
                    if ((int)(t*3.0f + th->phase) & 1)
                        DrawRectangle((int)floorf(th->cx + (mirror ? 4.0f : 7.0f)),
                                      (int)floorf(th->cy + 1.0f - ph*3.0f), 1, 1,
                                      (Color){ 255, 150, 44, (unsigned char)(190*(1.0f - ph)) });
                }
            }
            else if (th->type == LIGHT_FIRE)
            {
#if defined(CAVE_TEST)
                {
                    static int dbgFireFrame = -1;
                    int frm = (int)(t*60.0f + 0.5f);
                    if ((frm != dbgFireFrame) && ((frm % 30) == 0))
                    {
                        dbgFireFrame = frm;
                        int sxp = (int)floorf((th->cx - camTX)*viewZoomRender + VW*S*0.5f);
                        int syp = (int)floorf((th->cy - camTY)*viewZoomRender + VH*S*0.5f);
                        TraceLog(LOG_INFO, "CAVE FIRE frame=%d scr=%d,%d", frm, sxp, syp);
                    }
                }
#endif
                int fr = ((int)(t*9.0f + th->phase) & 1);
                // small smoke puffs drifting up from the flame: widen as they rise and fade
                // from warm lit grey near the fire to a cool dark grey
                for (int k = 0; k < 5; k++)
                {
                    float per = 1.6f + 0.35f*(float)(k % 3);
                    float ph = fmodf(t/per + th->phase*0.73f + (float)k*0.29f, 1.0f);
                    if (ph < 0.12f) continue;
                    float u = (ph - 0.12f)/0.88f;
                    float wob = sinf(t*1.8f + th->phase + (float)k*2.1f + u*3.4f)*(0.8f + 4.2f*u);
                    int px0 = (int)floorf(th->cx + 5.5f + wob - u*1.8f);
                    int py0 = (int)floorf(th->cy + 1.0f - u*17.0f);
                    int sz = (u < 0.22f)? 1 : ((u < 0.62f)? 2 : 3);
                    float fp = (u < 0.18f)? (u/0.18f) : (1.0f - (u - 0.18f)/0.82f);
                    int a = (int)(155.0f*fp);
                    if (a < 14) continue;
                    int r = (int)(188.0f + (118.0f - 188.0f)*u);
                    int g = (int)(170.0f + (116.0f - 170.0f)*u);
                    int b = (int)(146.0f + (120.0f - 146.0f)*u);
                    DrawRectangle(px0, py0, sz, sz, (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)a });
                    if (sz > 1)
                        DrawRectangle(px0 + sz, py0 - 1, sz, sz,
                                      (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, (unsigned char)(a*2/3) });
                }
                // animated flame licks: tongues emitted upward from the flame body (drawn
                // behind the two-frame sprite so their bases merge into it)
                for (int k = 0; k < 6; k++)
                {
                    float per = 0.42f + 0.07f*(float)(k % 3);
                    float ph = fmodf(t/per + th->phase*0.41f + (float)k*0.37f, 1.0f);
                    float wob = sinf(t*8.5f + th->phase + (float)k*1.9f);
                    int lx = (int)floorf(th->cx + 4.0f + (float)(k % 4) + wob*(0.8f + 1.6f*ph));
                    int ly = (int)floorf(th->cy + 3.5f - ph*(6.5f + 1.5f*(float)(k & 1)));
                    int lw = (ph < 0.5f)? 2 : 1;
                    int lh = (ph < 0.35f)? 3 : 2;
                    int a = (int)(235.0f*(1.0f - ph*ph));
                    if (a < 24) continue;
                    Color fc = (ph < 0.30f)? (Color){ 255, 226, 134, (unsigned char)a }
                             : ((ph < 0.62f)? (Color){ 255, 150, 44, (unsigned char)a }
                                            : (Color){ 236, 96, 28, (unsigned char)a });
                    DrawRectangle(lx, ly, lw, lh, fc);
                }
                DrawTexturePro(atlas, rcCamp[fr], (Rectangle){ th->cx, th->cy, 12.0f, 12.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                // rising embers / sparks from the campfire
                for (int k = 0; k < 4; k++)
                {
                    float ph = fmodf(t*0.6f + th->phase + (float)k*0.23f, 1.0f);
                    if (ph < 0.05f) continue;
                    int ex = (int)floorf(th->cx + 6.0f + sinf((float)k*2.3f + t*2.0f + ph*4.0f)*(2.0f + 3.0f*ph));
                    int ey = (int)floorf(th->cy + 4.0f - ph*11.0f);
                    int ea = (int)(220.0f*(1.0f - ph));
                    if (ea > 20)
                        DrawRectangle(ex, ey, 1, 1, (Color){ 255, (unsigned char)(196 - (int)(70.0f*ph)), 70, (unsigned char)ea });
                }
            }
            else
            {
                int fr = ((int)(t*9.0f + th->phase) & 1);
                int slot = (th->facing < 0)? 0 : 1;
                DrawTexturePro(atlas, rcWallTorch[slot*2 + fr],
                               (Rectangle){ th->cx, th->cy, 12.0f, 12.0f },
                               (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
            }
            }
        }
    }

    // water drops falling from rock ceilings + landing splashes
    {
        float vx0 = camTX - halfW - 6.0f, vx1 = camTX + halfW + 6.0f;
        for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
        {
            const CaveChunk *ch = &g_game.chunks[ci];
            if (!ch->valid || !ch->inWindow) continue;
            for (int i = 0; i < ch->dripN; i++)
            {
            const Drip *d = &ch->drips[i];
            if ((d->x < vx0) || (d->x > vx1)) continue;
            float ph = fmodf(t + d->phase, d->period);
            if (ph < d->fallT)
            {
                float u = ph/d->fallT;
                float y = d->y0 + (d->landY - d->y0)*u*u;
                DrawRectangle((int)floorf(d->x), (int)floorf(y), 2, 3, (Color){ 168, 212, 244, 220 });
                DrawRectangle((int)floorf(d->x), (int)floorf(y), 1, 1, (Color){ 240, 250, 255, 255 });
            }
            else
            {
                float su = (ph - d->fallT)/0.24f;
                if (su >= 1.0f) continue;
                int a = (int)(220.0f*(1.0f - su));
                int sp = 1 + (int)(5.0f*su);
                int ly = (int)floorf(d->landY);
                int lx = (int)floorf(d->x);
                DrawRectangle(lx - 1, ly - 1, 3, 1, (Color){ 190, 226, 248, (unsigned char)a });
                DrawRectangle(lx - sp, ly - 1 - (int)(3.0f*su), 2, 2, (Color){ 200, 232, 250, (unsigned char)a });
                DrawRectangle(lx + sp, ly - 1 - (int)(3.0f*su), 2, 2, (Color){ 200, 232, 250, (unsigned char)a });
            }
            }
        }
    }

#if CAVE_DEPTH && CAVE_DEPTH_SHADOWS
    {
        /* contact / ground shadows under hero, potions and chicks (height-scaled) */
#if CAVE_INTERP || CAVE_ZOOM
        float dPlX = rPlX, dPlY = rPlY;
#else
        float dPlX = plX, dPlY = plY;
#endif
        drawGroundShadow(dPlX, dPlY, depth_snap_x(dPlX), 12.0f, 105.0f);
        for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
        {
            const CaveChunk *ch = &g_game.chunks[ci];
            if (!ch->valid || !ch->inWindow) continue;
            for (int i = 0; i < ch->potionN; i++)
            {
                const Pickup *p = &ch->potions[i];
                if (p->taken) continue;
                if ((p->x < pickVx0) || (p->x > pickVx1) || (p->y < pickVy0) || (p->y > pickVy1)) continue;
                drawGroundShadow(p->x, p->y, depth_snap_x(p->x), 6.0f, 70.0f);
            }
            for (int i = 0; i < ch->chickN; i++)
            {
                const Pickup *p = &ch->chicks[i];
                if (p->taken) continue;
                if ((p->x < pickVx0) || (p->x > pickVx1) || (p->y < pickVy0) || (p->y > pickVy1)) continue;
                drawGroundShadow(p->x, p->y, depth_snap_x(p->x), 8.0f, 85.0f);
            }
        }
    }
    {
        /* baseline-Y sort: hero, chicks and potions (lower entities overlap higher ones);
         * ties: potion < chick < hero so the hero draws on top at equal baselines */
        int sn = 0;
        for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
        {
            const CaveChunk *ch = &g_game.chunks[ci];
            if (!ch->valid || !ch->inWindow) continue;
            for (int i = 0; i < ch->potionN; i++)
            {
                const Pickup *p = &ch->potions[i];
                if (p->taken || (p->x < pickVx0) || (p->x > pickVx1) ||
                    (p->y < pickVy0) || (p->y > pickVy1)) continue;
                if (sn >= DEPTH_SORT_MAX - 1) continue;
                s_depthSort[sn].baseY = p->y;
                s_depthSort[sn].kind = 0;
                s_depthSort[sn].idx = (ci << 8) | i;
                sn++;
            }
            for (int i = 0; i < ch->chickN; i++)
            {
                const Pickup *p = &ch->chicks[i];
                if (p->taken || (p->x < pickVx0) || (p->x > pickVx1) ||
                    (p->y < pickVy0) || (p->y > pickVy1)) continue;
                if (sn >= DEPTH_SORT_MAX - 1) continue;
                s_depthSort[sn].baseY = p->y;
                s_depthSort[sn].kind = 1;
                s_depthSort[sn].idx = (ci << 8) | i;
                sn++;
            }
        }
#if CAVE_INTERP || CAVE_ZOOM
        s_depthSort[sn].baseY = rPlY;
#else
        s_depthSort[sn].baseY = plY;
#endif
        s_depthSort[sn].kind = 2;
        s_depthSort[sn].idx = 0;
        sn++;
        sortDepthItems(s_depthSort, sn);
        for (int k = 0; k < sn; k++)
        {
            const DepthSortItem *it = &s_depthSort[k];
            if (it->kind == 0)
            {
                int ci = it->idx >> 8, ei = it->idx & 255;
                if ((ci < CHUNK_ACTIVE_N) && (ei < g_game.chunks[ci].potionN))
                    drawPotionSprite(&g_game.chunks[ci].potions[ei], it->idx, t);
            }
            else if (it->kind == 1)
            {
                int ci = it->idx >> 8, ei = it->idx & 255;
                if ((ci < CHUNK_ACTIVE_N) && (ei < g_game.chunks[ci].chickN))
                    drawChickSprite(&g_game.chunks[ci].chicks[ei], it->idx, t);
            }
            else drawPlayerSprite(t);
        }
    }
    drawBulletSprites();
    drawFxSprites();
#else
    for (int ci = 0; ci < CHUNK_ACTIVE_N; ci++)
    {
        const CaveChunk *ch = &g_game.chunks[ci];
        if (!ch->valid || !ch->inWindow) continue;
        for (int i = 0; i < ch->potionN; i++)
        {
            const Pickup *p = &ch->potions[i];
            if (p->taken) continue;
            if ((p->x < pickVx0) || (p->x > pickVx1) || (p->y < pickVy0) || (p->y > pickVy1)) continue;
            drawPotionSprite(p, (ci << 8) | i, t);
        }
        for (int i = 0; i < ch->chickN; i++)
        {
            const Pickup *p = &ch->chicks[i];
            if (p->taken) continue;
            if ((p->x < pickVx0) || (p->x > pickVx1) || (p->y < pickVy0) || (p->y > pickVy1)) continue;
            drawChickSprite(p, (ci << 8) | i, t);
        }
    }
    drawBulletSprites();
    drawFxSprites();
    drawPlayerSprite(t);
#endif

    drawDoorFramesFront(t, camTX, camTY, halfW, halfH);

    EndMode2D();
}


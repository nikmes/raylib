#include "cave.h"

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
    if (c1 >= LEVEL_W) c1 = LEVEL_W - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= LEVEL_H) r1 = LEVEL_H - 1;

    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
        {
            unsigned char tl = tiles[r][c];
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
                    Color tint = { v, v, v, 255 };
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
                    DrawTexturePro(atlas, rcPlat, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_ROPE:
                    DrawTexturePro(atlas, rcRope, (Rectangle){ x, y, (float)TILE, (float)TILE },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                case T_LADDER:
                    DrawTexturePro(atlas, rcLadder, (Rectangle){ x, y, (float)TILE, (float)TILE },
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

    // decoration: vines, floor plants, moss (in tile loop), skeletons, chests
    {
        float vx0 = camTX - halfW - 12.0f, vx1 = camTX + halfW + 12.0f;
        float vy0 = camTY - halfH - 12.0f, vy1 = camTY + halfH + 12.0f;
        for (int i = 0; i < decoN; i++)
        {
            const Deco *d = &decos[i];
            if ((d->x + 16.0f < vx0) || (d->x > vx1) || (d->y + 12.0f < vy0) || (d->y > vy1)) continue;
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
                    DrawTexturePro(atlas, rcChest[d->variant & 1u],
                                   (Rectangle){ d->x, d->y + 2.0f, 12.0f, 10.0f },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                    break;
                default:
                    break;
            }
        }
    }

    // wall torches and swinging oil lamps (mounted on rock surfaces)
    {
        float vx0 = camTX - halfW - 16.0f, vx1 = camTX + halfW + 16.0f;
        float vy0 = camTY - halfH - 16.0f, vy1 = camTY + halfH + 16.0f;
        for (int i = 0; i < torchN; i++)
        {
            const Torch *th = &torches[i];
            if ((th->cx + 12.0f < vx0) || (th->cx > vx1) || (th->cy + 28.0f < vy0) || (th->cy > vy1)) continue;
            if (th->type == LIGHT_LAMP)
            {
                float ang = 0.30f*sinf(t*2.6f + th->phase) + 0.09f*sinf(t*5.6f + th->phase*1.7f);
                float sax = sinf(ang), cay = cosf(ang);
                // chain runs from the rock anchor down to the lamp's top ring; the lamp body
                // hangs from that ring and swings about it
                float tx = th->ax + sax*th->chain;
                float ty = th->ay + cay*th->chain;
                for (int k = 0; k <= 6; k++)
                {
                    float u = (float)k/6.0f;
                    int px = (int)floorf(th->ax + sax*th->chain*u);
                    int py = (int)floorf(th->ay + cay*th->chain*u);
                    DrawRectangle(px, py, 1, 1, (Color){ 112, 118, 134, 255 });
                }
                // dest is the pivot: with origin (6,0) the top-centre (ring) lands on (tx,ty)
                // and -ang tilts the body along the chain direction (sin,cos)
                DrawTexturePro(atlas, rcLamp, (Rectangle){ tx, ty, 12.0f, 12.0f },
                               (Vector2){ 6.0f, 0.0f }, -ang*57.29578f, WHITE);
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

    // water drops falling from rock ceilings + landing splashes
    {
        float vx0 = camTX - halfW - 6.0f, vx1 = camTX + halfW + 6.0f;
        for (int i = 0; i < dripN; i++)
        {
            const Drip *d = &drips[i];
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

#if CAVE_DEPTH && CAVE_DEPTH_SHADOWS
    {
        /* contact / ground shadows under hero, potions and chicks (height-scaled) */
#if CAVE_INTERP || CAVE_ZOOM
        float dPlX = rPlX, dPlY = rPlY;
#else
        float dPlX = plX, dPlY = plY;
#endif
        drawGroundShadow(dPlX, dPlY, depth_snap_x(dPlX), 12.0f, 105.0f);
        for (int i = 0; i < potionN; i++)
        {
            if (potions[i].taken) continue;
            drawGroundShadow(potions[i].x, potions[i].y, depth_snap_x(potions[i].x), 6.0f, 70.0f);
        }
        for (int i = 0; i < chickN; i++)
        {
            if (chicks[i].taken) continue;
            drawGroundShadow(chicks[i].x, chicks[i].y, depth_snap_x(chicks[i].x), 8.0f, 85.0f);
        }
    }
    {
        /* baseline-Y sort: hero, chicks and potions (lower entities overlap higher ones);
         * ties: potion < chick < hero so the hero draws on top at equal baselines */
        int sn = 0;
        for (int i = 0; i < potionN; i++)
            if (!potions[i].taken)
            {
                s_depthSort[sn].baseY = potions[i].y;
                s_depthSort[sn].kind = 0;
                s_depthSort[sn].idx = i;
                sn++;
            }
        for (int i = 0; i < chickN; i++)
            if (!chicks[i].taken)
            {
                s_depthSort[sn].baseY = chicks[i].y;
                s_depthSort[sn].kind = 1;
                s_depthSort[sn].idx = i;
                sn++;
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
            if (it->kind == 0) drawPotionSprite(it->idx, t);
            else if (it->kind == 1) drawChickSprite(it->idx, t);
            else drawPlayerSprite(t);
        }
    }
    drawBulletSprites();
    drawFxSprites();
#else
    for (int i = 0; i < potionN; i++)
    {
        if (potions[i].taken) continue;
        drawPotionSprite(i, t);
    }
    for (int i = 0; i < chickN; i++)
    {
        if (chicks[i].taken) continue;
        drawChickSprite(i, t);
    }
    drawBulletSprites();
    drawFxSprites();
    drawPlayerSprite(t);
#endif

    EndMode2D();
}


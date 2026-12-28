#include "cave.h"

/* depth pass 1 (sprint-008): entity sprite draw helpers shared by the baseline loops and
 * the y-sorted pass, plus ground-shadow and depth-sort helpers */
void drawPotionSprite(int i, float t)
{
    float bob = ((int)(t*5.0f + (float)i) & 1)? 1.0f : 0.0f;
#if CAVE_INTERP || CAVE_ZOOM
    DrawTexturePro(atlas, rcPotion,
                   (Rectangle){ snap_world_px(potions[i].x - 3.0f),
                                snap_world_px(potions[i].y - 10.0f - bob), 6.0f, 10.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
#else
    DrawTexturePro(atlas, rcPotion,
                   (Rectangle){ floorf(potions[i].x - 3.0f), floorf(potions[i].y - 10.0f) - bob, 6.0f, 10.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
#endif
}

void drawChickSprite(int i, float t)
{
    int fr = ((int)(t*4.0f + (float)i) & 1);
    float bob = ((int)(t*7.0f + (float)i) & 1)? 1.0f : 0.0f;
#if CAVE_INTERP || CAVE_ZOOM
    DrawTexturePro(atlas, rcChick[fr],
                   (Rectangle){ snap_world_px(chicks[i].x - 4.0f),
                                snap_world_px(chicks[i].y - 8.0f - bob), 8.0f, 8.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
#else
    DrawTexturePro(atlas, rcChick[fr],
                   (Rectangle){ floorf(chicks[i].x - 4.0f), floorf(chicks[i].y - 8.0f) - bob, 8.0f, 8.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
#endif
}

void drawBulletSprites(void)
{
    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (!bullets[i].active) continue;
#if CAVE_INTERP || CAVE_ZOOM
        float bx = snap_world_px(rBulletX[i]), by = snap_world_px(rBulletY[i]);
        DrawRectanglePro((Rectangle){ bx - 1.0f, by - 1.0f, 3.0f, 3.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 236, 150, 255 });
        DrawRectanglePro((Rectangle){ bx - (float)bullets[i].dir*5.0f, by, 5.0f, 1.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 196, 96, 200 });
#else
        int bx = (int)floorf(bullets[i].x), by = (int)floorf(bullets[i].y);
        DrawRectangle(bx - 1, by - 1, 3, 3, (Color){ 255, 236, 150, 255 });
        DrawRectangle(bx - bullets[i].dir*5, by, 5, 1, (Color){ 255, 196, 96, 200 });
#endif
    }
}

void drawFxSprites(void)
{
    for (int i = 0; i < fxN; i++)
    {
        const Fx *p = &fx[i];
        float u = p->age/p->life;
        Color c = p->col;
        c.a = (unsigned char)((float)c.a*(1.0f - u));
#if CAVE_INTERP || CAVE_ZOOM
        DrawRectanglePro((Rectangle){ snap_world_px(rFxX[i]), snap_world_px(rFxY[i]), 2.0f, 2.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, c);
#else
        DrawRectangle((int)floorf(p->x), (int)floorf(p->y), 2, 2, c);
#endif
    }
}

void drawPlayerSprite(float t)
{
    (void)t;
    float srcX = 0.0f, srcY = 37.0f, srcW = 18.0f;
    if (onRope)
    {
        // climb cycle only while actually moving up/down (distance-driven, so the
        // faster down climb animates faster); hanging still keeps the grip pose.
        // Moving alternates grip (player frame 5, y=37) with the alternate
        // hand-over-hand pose at (220,62), mirrored at draw time for face < 0.
        int alt = (!ropeClimb)? 0 : ((((int)(ropeAnim*(1.0f/5.0f))) & 1)? 1 : 0);
        if (alt)
        {
            srcX = 221.0f; srcY = 63.0f;
            srcW = (face >= 0)? 18.0f : -18.0f;
        }
        else
        {
            int slot = (face >= 0)? 5 : (6 + 5);
            srcX = (float)(1 + slot*20);
        }
    }
    else if (!grounded)
    {
        int slot = (face >= 0)? 4 : (6 + 4);
        srcX = (float)(1 + slot*20);
    }
    else if (fabsf(plVx) > 1.0f)
    {
        int rf = ((int)(animDist*(1.0f/9.0f))) & 3;
        int slot = (face >= 0)? rf : (6 + rf);
        srcX = (float)(1 + slot*20);
    }
    else
    {
        // standing idle: slow breathing with gameplay-only poses (no shovel) at
        // y=63: exhale 0 for ~0.9 s, inhale 1 (upper body 1 texel higher) ~1.4 s
        float bp = fmodf(animT, 3.2f);
        int idf = ((bp > 0.9f) && (bp < 2.3f))? 1 : 0;
        srcX = 181.0f + (float)idf*20.0f;
        srcY = 63.0f;
        srcW = (face >= 0)? 18.0f : -18.0f;
    }
    Rectangle src = { srcX, srcY, srcW, 24.0f };
#if CAVE_INTERP || CAVE_ZOOM
    DrawTexturePro(atlas, src, (Rectangle){ snap_world_px(rPlX) - 6.0f, snap_world_px(rPlY) - 16.0f, 12.0f, 16.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    if (shootFlash > 0.0f)
    {
        float mx = snap_world_px(rPlX + (float)face*7.0f), my = snap_world_px(rPlY - 9.0f);
        DrawRectanglePro((Rectangle){ mx - 1.0f, my - 1.0f, 3.0f, 3.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 240, 160, 235 });
        DrawRectanglePro((Rectangle){ mx + (float)face*2.0f - 1.0f, my - 1.0f, 2.0f, 2.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 190, 90, 170 });
    }
#else
    DrawTexturePro(atlas, src, (Rectangle){ floorf(plX - 6.0f), floorf(plY) - 16.0f, 12.0f, 16.0f },
                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    if (shootFlash > 0.0f)
    {
        int mx = (int)floorf(plX + (float)face*7.0f), my = (int)floorf(plY - 9.0f);
        DrawRectangle(mx - 1, my - 1, 3, 3, (Color){ 255, 240, 160, 235 });
        DrawRectangle(mx + face*2 - 1, my - 1, 2, 2, (Color){ 255, 190, 90, 170 });
    }
#endif

}

#if CAVE_DEPTH && CAVE_DEPTH_SHADOWS
/* top (world y) of the first solid floor tile at or below row floorf(y/TILE), or -1 */
float floor_y_below(float x, float y)
{
    int c = (int)floorf(x/TILE);
    if ((c < 0) || (c >= LEVEL_W)) return -1.0f;
    int r0 = (int)floorf(y/TILE);
    int r1 = r0 + 16;
    if (r0 < 0) r0 = 0;
    if (r1 >= LEVEL_H) r1 = LEVEL_H - 1;
    for (int r = r0; r <= r1; r++)
    {
        unsigned char tl = tileAt(c, r);
        if ((tl == T_ROCK) || (tl == T_PLAT)) return (float)r*TILE;
    }
    return -1.0f;
}

float depth_snap_x(float v)
{
#if CAVE_INTERP || CAVE_ZOOM
    return snap_world_px(v);
#else
    return floorf(v);
#endif
}

/* two stacked 1-world-unit dark rects under an entity (height-scaled fade/shrink) */
void drawGroundShadow(float cx, float cy, float dcx, float w, float a0)
{
    float gy = floor_y_below(cx, cy);
    if (gy < 0.0f) return;
    float h = gy - cy;
    if (h < 0.0f) h = 0.0f;
    float sc = clampf(1.0f - h/64.0f, 0.5f, 1.0f);
    unsigned char a = (unsigned char)(a0*(0.45f + 0.55f*sc) + 0.5f);
    float y = floorf(gy);
    float w1 = floorf(w*sc) + 1.0f;
    float w2 = w1 - 2.0f;
    DrawRectanglePro((Rectangle){ dcx - w1*0.5f, y - 1.0f, w1, 1.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f,
                     (Color){ 4, 6, 10, a });
    if (w2 >= 1.0f)
        DrawRectanglePro((Rectangle){ dcx - w2*0.5f, y - 2.0f, w2, 1.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f,
                         (Color){ 4, 6, 10, a });
}


void sortDepthItems(DepthSortItem *a, int n)
{
    for (int i = 1; i < n; i++)
    {
        DepthSortItem key = a[i];
        int j = i - 1;
        while ((j >= 0) && ((a[j].baseY > key.baseY) ||
               ((a[j].baseY == key.baseY) &&
                ((a[j].kind > key.kind) || ((a[j].kind == key.kind) && (a[j].idx > key.idx))))))
        {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}
#endif


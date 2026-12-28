#include "cave.h"

#undef highScore
#undef highCave
#undef viewZoom
#undef viewZoomRender

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } \
} while (0)

static unsigned int checksum_state(void)
{
    unsigned int h = 2166136261u;
    for (int r = 0; r < LEVEL_H; r++)
        for (int c = 0; c < LEVEL_W; c++)
            h = (h ^ tiles[r][c]) * 16777619u;
    h = (h ^ (unsigned int)torchN) * 16777619u;
    h = (h ^ (unsigned int)decoN) * 16777619u;
    h = (h ^ (unsigned int)dripN) * 16777619u;
    h = (h ^ (unsigned int)chickN) * 16777619u;
    h = (h ^ (unsigned int)potionN) * 16777619u;
    return h;
}

static void test_core_math(void)
{
    CHECK(hash32(0u) == hash32(0u));
    CHECK(hash32(0u) != hash32(1u));
    CHECK(hf(1u, 2u) >= 0.0f && hf(1u, 2u) <= 1.0f);
    CHECK(clampf(-1.0f, 0.0f, 2.0f) == 0.0f);
    CHECK(clampf(3.0f, 0.0f, 2.0f) == 2.0f);
    Color a = { 0, 0, 0, 255 };
    Color b = { 200, 100, 50, 255 };
    Color c = mixc(a, b, 0.5f);
    CHECK(c.r == 100 && c.g == 50 && c.b == 25);
}

static void test_tiles_and_floor(void)
{
    memset(tiles, T_EMPTY, sizeof(tiles));
    for (int r = 0; r < LEVEL_H; r++)
        for (int c = 0; c < LEVEL_W; c++)
            tiles[r][c] = T_EMPTY;
    tiles[5][3] = T_ROCK;
    CHECK(tileAt(3, 5) == T_ROCK);
    CHECK(tileAt(-1, 5) == T_ROCK);
    float gy = floor_y_below(3*TILE + 2.0f, 2*TILE);
    CHECK(gy == 5.0f*TILE);
}

static void test_depth_sort(void)
{
    DepthSortItem items[4] = {
        { 50.0f, 0, 1 }, { 20.0f, 1, 2 }, { 50.0f, 0, 0 }, { 10.0f, 2, 0 }
    };
    sortDepthItems(items, 4);
    CHECK(items[0].baseY == 10.0f);
    CHECK(items[1].baseY == 20.0f);
    CHECK(items[2].baseY == 50.0f && items[2].idx == 0);
    CHECK(items[3].baseY == 50.0f && items[3].idx == 1);
}

static void test_camera_and_snap(void)
{
    g_render.viewZoom = 2.25f;
    g_render.viewZoomRender = 2.25f;
    float q = g_render.viewZoomRender*hal_view_pixel_scale();
    float v = snap_world_px(10.3f);
    CHECK(fabsf(v*g_render.viewZoomRender - floorf(10.3f*q + 0.5f)) < 0.0001f);
    float vel = 0.0f;
    float cur = 0.0f;
    for (int i = 0; i < 600; i++)
        cur = cam_smooth_damp(cur, 100.0f, &vel, 0.18f, 1.0f/60.0f);
    CHECK(fabsf(cur - 100.0f) < 0.5f);
}

static void test_level_determinism(void)
{
    cave_state_init();
    caveGenerate(0x5EED1234u);
    unsigned int h1 = checksum_state();
    int chicks1 = chickN, potions1 = potionN, torches1 = torchN;
    CHECK(chicks1 > 0 && potions1 > 0 && torches1 > 0);
    cave_state_init();
    caveGenerate(0x5EED1234u);
    unsigned int h2 = checksum_state();
    CHECK(h1 == h2);
    CHECK(chickN == chicks1 && potionN == potions1 && torchN == torches1);
    cave_state_init();
    caveGenerate(0x5EED1235u);
    CHECK(checksum_state() != h1);
}

static void test_save_roundtrip(void)
{
    cave_state_init();
    g_game.highScore = 1234;
    g_game.highCave = 7;
    saveHighScore();
    g_game.highScore = 0;
    g_game.highCave = 0;
    loadHighScore();
    CHECK(g_game.highScore == 1234);
    CHECK(g_game.highCave == 7);
    remove("intothecaves.sav");
}

int main(void)
{
    test_core_math();
    test_tiles_and_floor();
    test_depth_sort();
    test_camera_and_snap();
    test_level_determinism();
    test_save_roundtrip();
    if (failures == 0) printf("host tests: OK\n");
    else printf("host tests: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

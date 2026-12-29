#ifndef CAVE_CORE_H
#define CAVE_CORE_H

#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "raylib.h"

#if CAVE_DEFER_LOGS
void caveLogSpool(int level, const char *fmt, ...);
void caveLogFlushOne(void);
void caveLogFlushAll(void);
#else
#define caveLogSpool(level, ...) TraceLog(level, __VA_ARGS__)
#define caveLogFlushOne() ((void)0)
#define caveLogFlushAll() ((void)0)
#endif

#define VW 240
#define VH 136
#define S  2
#define ZOOM 2.25f
#if CAVE_ZOOM
#define CAVE_ZOOM_NUM_PRESETS 4
extern const float ZOOM_PRESETS[CAVE_ZOOM_NUM_PRESETS];
#define ZOOM_EASE_RATE 12.0f
#endif

#define ROOM_W 10
#define ROOM_H 8
/* Variable room sizes: 10x8 is the minimum; even-tile sizes up to 14x12. */
/* Shared campaign seed: every platform starts the same level sequence. Override with
 * -DCAVE_CAMPAIGN_SEED=... for a different campaign, or -DCAVE_FIXED_SEED=... for tests. */
#ifndef CAVE_CAMPAIGN_SEED
#define CAVE_CAMPAIGN_SEED 0x5EED1234u
#endif
/* Maximum number of light sources generated inside one room. */
#define ROOM_LIGHT_CAP 2
#define ROOM_W_MIN 10
#define ROOM_H_MIN 8
#define ROOM_W_MAX 14
#define ROOM_H_MAX 12
#define ROOMS_X 4
#define ROOMS_Y 4
#define ROOM_N (ROOMS_X*ROOMS_Y)
#define LEVEL_W (ROOM_W*ROOMS_X)
#define LEVEL_H (ROOM_H*ROOMS_Y)
#define TILE 12
#define EDGE_N 24
/* Level size doubles (room count = 2x) each cave, alternating width/height growth so the
 * layout stays roughly square. Sprint 023 stateless world oracle: no per-room arrays; only
 * tiny per-axis prefix tables. Cap 1024x1024 rooms (1,048,576 rooms, level 17); later levels
 * keep the capped size. */
#ifndef CAVE_GENERATOR_VERSION
#define CAVE_GENERATOR_VERSION 3
#endif
#ifndef CAVE_ROOM_SHAPES
#define CAVE_ROOM_SHAPES 1
#endif
#ifndef CAVE_MERGE_CHAMBERS
#define CAVE_MERGE_CHAMBERS 1
#endif
#ifndef CAVE_MERGE_VERTICAL
#define CAVE_MERGE_VERTICAL 0
#endif

/* Sprint 024 room archetypes and biome themes. */
enum {
    ROOM_ROLE_START = 0, ROOM_ROLE_CORRIDOR, ROOM_ROLE_JUNCTION, ROOM_ROLE_VERTICAL_SHAFT,
    ROOM_ROLE_PLATFORM_GAUNTLET, ROOM_ROLE_CHICK_NEST, ROOM_ROLE_TREASURE_VAULT,
    ROOM_ROLE_SHRINE, ROOM_ROLE_QUIET_DARK, ROOM_ROLE_RUIN_HALL, ROOM_ROLE_GREAT_CAVERN,
    ROOM_ROLE_COUNT
};
enum {
    THEME_MOSSY_GROTTO = 0, THEME_FUNGAL_HOLLOW, THEME_CRYSTAL_CAVERN,
    THEME_FLOODED_RUINS, THEME_BONE_CATACOMBS, THEME_EMBER_DEPTHS, THEME_COUNT
};
enum {
    LANDMARK_NONE = 0, LANDMARK_GREAT_CAVERN, LANDMARK_TREASURE, LANDMARK_SHRINE,
    LANDMARK_THEMED
};
#define LEVEL_PLAN_LANDMARKS 4

/* Fixed-size level-wide plan (hash-only scan at worldInitLevel): primary theme + up to
 * four landmark room coordinates. No per-room arrays are introduced. */
typedef struct {
    unsigned char primaryTheme;
    unsigned char landmarkN;
    unsigned int seed;
    struct { short rx, ry; unsigned char kind; } landmarks[LEVEL_PLAN_LANDMARKS];
} LevelPlan;
#define CAVE_MAX_ROOMS_X 1024
#define CAVE_MAX_ROOMS_Y 1024
#define CAVE_MAX_ROOM_N (CAVE_MAX_ROOMS_X*CAVE_MAX_ROOMS_Y)
#define CAVE_MAX_LEVEL_W (CAVE_MAX_ROOMS_X*ROOM_W_MAX)
#define CAVE_MAX_LEVEL_H (CAVE_MAX_ROOMS_Y*ROOM_H_MAX)
#define CAVE_MAX_TILES (CAVE_MAX_LEVEL_W*CAVE_MAX_LEVEL_H)

/* Sparse delta LRU + direct-indexed per-room journal. */
#define CAVE_DELTA_SLOTS 128
#define CAVE_DELTA_JOURNAL_SLOTS 1048576
#define CAVE_DELTA_HEADER_SIZE 16
#define CAVE_DELTA_RECORD_SIZE 68
/* Room manifest budget caps (asserted against per-chunk caps in host tests). */
#define ROOM_BUDGET_CHICK_MAX  2
#define ROOM_BUDGET_POTION_MAX 1
#define ROOM_BUDGET_LIGHT_MAX  2
#define ROOM_BUDGET_DECO_MAX   12
#define ROOM_BUDGET_DRIP_MAX   6
static inline void caveLevelGridFor(int lv, int *rx, int *ry)
{
    int x = ROOMS_X, y = ROOMS_Y;
    if (lv < 1) lv = 1;
    for (int i = 1; i < lv; i++)
    {
        if ((x <= y) && (x < CAVE_MAX_ROOMS_X)) x *= 2;
        else if (y < CAVE_MAX_ROOMS_Y) y *= 2;
        else if (x < CAVE_MAX_ROOMS_X) x *= 2;
        else break;
    }
    *rx = x; *ry = y;
}

#define EX_L 1
#define EX_R 2
#define EX_U 4
#define EX_D 8

enum { T_EMPTY = 0, T_ROCK = 1, T_PLAT = 2, T_ROPE = 3, T_POT = 4, T_LADDER = 5 };

#define PHW 6.0f
#define PH  16.0f
#define RUN_SPEED 90.0f
#define RUN_ACCEL 600.0f
#define RUN_DECEL 900.0f
#define STICK_DEADZONE 0.30f
#define STICK_VERTICAL 0.35f
#define ROPE_SPEED 60.0f
#define ROPE_DOWN_SPEED 1.25f
#define GRAV 620.0f
#define JUMP_V 255.0f
#define MAX_FALL 360.0f

#define ATLW 256
#define ATLH 256

/* Chunked world streaming (sprint-022): rooms vary 10x8..14x12 tiles; active chunk =
 * 2x2 rooms (max 28x24 tiles); 25-slot tile pool (mandatory 3x3 active + tile-only prefetch
 * ring); per-chunk caps keep active RAM constant in level size. */
#define CHUNK_ROOMS_X 2
#define CHUNK_ROOMS_Y 2
#define CHUNK_TILE_W_MAX (ROOM_W_MAX*CHUNK_ROOMS_X)
#define CHUNK_TILE_H_MAX (ROOM_H_MAX*CHUNK_ROOMS_Y)
#define CHUNK_TILES_MAX (CHUNK_TILE_W_MAX*CHUNK_TILE_H_MAX)
/* Array capacities (runtime chunk/room sizes can be smaller). */
#define CHUNK_TILE_W CHUNK_TILE_W_MAX
#define CHUNK_TILE_H CHUNK_TILE_H_MAX
#define CHUNK_TILES CHUNK_TILES_MAX
#define CHUNK_ACTIVE_R 1
#define CHUNK_ACTIVE_N 9
#define CHUNK_PREFETCH_R 2
#define CHUNK_PREFETCH_SLOTS 16
#define CHUNK_PREFETCH_TILES 8
#define CHUNK_CHICK_MAX 12
#define CHUNK_POTION_MAX 24
#define CHUNK_LIGHT_MAX 20
#define CHUNK_DECO_MAX 160
#define CHUNK_DRIP_MAX 64
#define ACTIVE_LIGHT_MAX (CHUNK_ACTIVE_N*CHUNK_LIGHT_MAX + 1)
#define DEPTH_SORT_MAX (CHUNK_ACTIVE_N*(CHUNK_CHICK_MAX + CHUNK_POTION_MAX) + 1)
/* Position-based rope dynamics (render-only): particle chain along visible/climbed ropes. */
#define ROPE_PBD_MAX 48
#define ROPE_PBD_MAX_OFF 4.0f
#define ROPE_PBD_CHAINS 8
typedef struct {
    int active, col, topRow, botRow, n, idle;
    float cx, topY, botY, rest, lastWind;
    float x[ROPE_PBD_MAX], y[ROPE_PBD_MAX], px[ROPE_PBD_MAX], py[ROPE_PBD_MAX];
} RopePbd;
/* Decorative hanging chain / short rope PBD pool (level ceiling decorations). */
#define HANG_PBD_MAX 10
#define HANG_PBD_PTS 12
typedef struct {
    int active, col, row;
    unsigned char kind;
    float ax, ay, rest;
    int n;
    float x[HANG_PBD_PTS], y[HANG_PBD_PTS], px[HANG_PBD_PTS], py[HANG_PBD_PTS];
} HangPbd;
/* Title-screen chain PBD (logo chains + hanging lamp chain). */
#define TITLE_PBD_MAX_PTS 16
typedef struct {
    int n;
    float x[TITLE_PBD_MAX_PTS], y[TITLE_PBD_MAX_PTS];
    float px[TITLE_PBD_MAX_PTS], py[TITLE_PBD_MAX_PTS];
} PbdChain;
#define ROOM_CELLS (ROOM_W_MAX*ROOM_H_MAX)
#define ROOM_DELTA_BYTES ((ROOM_CELLS + 7)/8)
#define CHUNK_STORE_SLOT_BYTES 2048
#define BULLET_MAX 8
#define FX_MAX 32

#define BG_LAYERS 3
#if CAVE_HAVE_HD_LAYERS && CAVE_HD_BACKDROP
  #if CAVE_HAVE_BACKDROP_2X
    #define BG_W 1024
    #define BG_H 544
    #define BG_S 4
  #else
    #define BG_W 512
    #define BG_H 272
    #define BG_S 2
  #endif
#else
  #define BG_W 256
  #define BG_H 128
  #define BG_S 1
#endif
#define BG_DESIGN_W 256
#define BG_DESIGN_H 128
#define BG_TILE_W 512
#if CAVE_HAVE_HD_LAYERS && CAVE_HD_BACKDROP
  #if CAVE_HAVE_BACKDROP_2X
    #define FG_W 1024
    #define FG_H 256
    #define FG_S 4
  #else
    #define FG_W 512
    #define FG_H 128
    #define FG_S 2
  #endif
#else
  #define FG_W 256
  #define FG_H 64
  #define FG_S 1
#endif
#define FG_DESIGN_W 256
#define FG_DESIGN_H 64
#define FG_TOP_ROWS 24
#define FG_BOT_Y 40
#define FG_BOT_ROWS 24
#define GLOW_TEX_N CAVE_GLOW_TEX_N
#define GLOW_OUTER_R CAVE_GLOW_OUTER_R
#define GLOW_OUTER_A CAVE_GLOW_OUTER_A
#define FOG_W CAVE_FOG_W
#define FOG_H CAVE_FOG_H
#define VIGNETTE_H (CAVE_HAVE_HD_LAYERS ? 36 : 32)

#define TITLE_W 256
#define TITLE_H 64

typedef struct { int a, b; unsigned char exitA, exitB; } Edge;
#define LAMP_PBD_N 5
typedef struct {
    float cx, cy, ax, ay, wx, wy, phase, radius, chain;
    int facing;
    unsigned char type, variant, lampInit;
    float lampX[LAMP_PBD_N], lampY[LAMP_PBD_N], lampPX[LAMP_PBD_N], lampPY[LAMP_PBD_N];
} Torch;
enum { LIGHT_TORCH = 0, LIGHT_LAMP = 1, LIGHT_FIRE = 2, LIGHT_BRAZIER = 3, LIGHT_DECOTORCH = 4 };
typedef struct { float x, y; unsigned char type, variant; } Deco;
enum { DECO_VINE = 0, DECO_GRASS, DECO_SKEL, DECO_CHEST,
       DECO_CRATE, DECO_BARREL, DECO_POTSH, DECO_CRYSTAL, DECO_MUSHROOM,
       DECO_SKULL, DECO_BONES, DECO_COBWEB, DECO_ROCK, DECO_BOTTLE,
       DECO_BOOK, DECO_BANNER, DECO_CHAIN, DECO_HANGROPE };
typedef struct { float x, y0, landY, fallT, period, phase; } Drip;
typedef struct { float x, y; unsigned int roomIdx; unsigned char cell; unsigned char taken; } Pickup;
typedef struct { float x, y, vx; float life; int dir; unsigned char active; } Bullet;
typedef struct { float x, y, vx, vy, age, life; Color col; } Fx;
typedef struct {
    int left, right, up, down, jumpPressed, jumpHeld, shootHeld, nextPressed, backPressed;
    int menuPressed;
    int zoomOutPressed, zoomInPressed;
    float analogX;
} CaveInput;
typedef struct {
    int prevGameState;
    float prevViewZoom;
    float prevPlX, prevPlY;
    float prevBulletX[BULLET_MAX], prevBulletY[BULLET_MAX];
    unsigned char prevBulletActive[BULLET_MAX];
    float prevFxX[FX_MAX], prevFxY[FX_MAX];
    int prevFxN;
} CavePrevState;
typedef struct { float baseY; int kind; int idx; } DepthSortItem;

/* Sparse per-room RAM delta slot (up to 168 cells = 21 bytes per mask; keyed by room index
 * and cell index row*ROOM_W_MAX+col). Only modified/loaded rooms occupy the LRU. */
typedef struct {
    unsigned char valid;
    unsigned char dirty;
    unsigned int roomIdx;
    unsigned int lastUse;
    unsigned char potBroken[ROOM_DELTA_BYTES];
    unsigned char chickTaken[ROOM_DELTA_BYTES];
    unsigned char potionTaken[ROOM_DELTA_BYTES];
} DeltaSlot;

/* Active chunk: full tile grid + deterministic entities for a 2x2-room block. */
typedef struct {
    int cx, cy;
    int valid;
    int inWindow;
    unsigned int stamp;
    unsigned char tiles[CHUNK_TILE_H][CHUNK_TILE_W];
    unsigned char baseTiles[CHUNK_TILE_H][CHUNK_TILE_W];
    int chickN, potionN, lightN, decoN, dripN;
    Pickup chicks[CHUNK_CHICK_MAX];
    Pickup potions[CHUNK_POTION_MAX];
    Torch lights[CHUNK_LIGHT_MAX];
    Deco decos[CHUNK_DECO_MAX];
    Drip drips[CHUNK_DRIP_MAX];
} CaveChunk;

/* Outer-ring prefetch slot: base tiles only (entities are generated on activation). */
typedef struct {
    int cx, cy;
    int valid;
    unsigned int stamp;
    unsigned char tiles[CHUNK_TILE_H][CHUNK_TILE_W];
} CavePrefetchChunk;

#ifndef CAVE_START_LEVEL
#define CAVE_START_LEVEL 1
#endif

enum { GS_TITLE = 0, GS_HIGHSCORE, GS_CREDITS, GS_OPTIONS, GS_PLAY, GS_DEMO, GS_PAUSE };

static inline float clampf(float x, float a, float b) { return (x < a)? a : ((x > b)? b : x); }

static inline unsigned int caveCampaignSeed(void)
{
#if defined(CAVE_FIXED_SEED)
    unsigned int s = (unsigned int)(CAVE_FIXED_SEED);
#else
    unsigned int s = (unsigned int)(CAVE_CAMPAIGN_SEED);
#endif
    return s ? s : 1u;
}

static inline unsigned int hash32(unsigned int x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static inline float hf(unsigned int a, unsigned int b)
{
    return (float)(hash32(a*2654435761u + b*2246822519u) & 0xFFFFFFu)/16777215.0f;
}

static inline Color mixc(Color a, Color b, float t)
{
    t = clampf(t, 0.0f, 1.0f);
    return (Color){
        (unsigned char)((float)a.r + ((float)b.r - (float)a.r)*t),
        (unsigned char)((float)a.g + ((float)b.g - (float)a.g)*t),
        (unsigned char)((float)a.b + ((float)b.b - (float)a.b)*t),
        (unsigned char)((float)a.a + ((float)b.a - (float)a.a)*t)
    };
}

#endif /* CAVE_CORE_H */

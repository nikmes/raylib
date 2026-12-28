#ifndef CAVE_CORE_H
#define CAVE_CORE_H

#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include "raylib.h"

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
#define ROOMS_X 4
#define ROOMS_Y 4
#define ROOM_N (ROOMS_X*ROOMS_Y)
#define LEVEL_W (ROOM_W*ROOMS_X)
#define LEVEL_H (ROOM_H*ROOMS_Y)
#define TILE 12
#define EDGE_N 24

#define EX_L 1
#define EX_R 2
#define EX_U 4
#define EX_D 8

enum { T_EMPTY = 0, T_ROCK = 1, T_PLAT = 2, T_ROPE = 3, T_POT = 4, T_LADDER = 5 };

#define PHW 4.0f
#define PH  14.0f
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

#define CHICK_MAX 40
#define POTION_MAX 64
#define BULLET_MAX 8
#define FX_MAX 32
#define TORCH_MAX 80
#define DECO_MAX 192
#define DRIP_MAX 48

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
typedef struct { float cx, cy, ax, ay, wx, wy, phase, radius, chain; int facing; unsigned char type; } Torch;
enum { LIGHT_TORCH = 0, LIGHT_LAMP = 1, LIGHT_FIRE = 2 };
typedef struct { float x, y; unsigned char type, variant; } Deco;
enum { DECO_VINE = 0, DECO_GRASS, DECO_SKEL, DECO_CHEST };
typedef struct { float x, y0, landY, fallT, period, phase; } Drip;
typedef struct { float x, y; unsigned char taken; } Pickup;
typedef struct { float x, y, vx; float life; int dir; unsigned char active; } Bullet;
typedef struct { float x, y, vx, vy, age, life; Color col; } Fx;
typedef struct {
    int left, right, up, down, jumpPressed, jumpHeld, shootHeld, nextPressed, backPressed;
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

enum { GS_TITLE = 0, GS_HIGHSCORE, GS_CREDITS, GS_OPTIONS, GS_PLAY };

static inline float clampf(float x, float a, float b) { return (x < a)? a : ((x > b)? b : x); }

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

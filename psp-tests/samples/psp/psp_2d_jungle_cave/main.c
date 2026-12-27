/*******************************************************************************************
*
*   psp_2d_jungle_cave - Spelunky-style cave explorer with procedural rooms, ropes, pistol,
*   pots and chicks (native PSPGU 2D path).
*
*   Written for this port. Everything is generated procedurally at boot:
*     - one 256x256 RGBA atlas built from code: world pixel art is authored at 1.5x detail
*       (one art texel = 1.5x1.5 screen px at Camera2D zoom 2.25; visible art grid 320x181 in
*       the 480x272 window, tiles 27x27 screen px and the player 27x36) - 18x18 rock fill variants, 24x24
*       exposure-mask rock edge tiles (18x18 cell + 3-art-px pad, 15 masks x 3 variants in the
*       rows y >= 128), 18x18 platform/rope/pot/torch/lamp/vine/plant sprites, 24x15 skeletons,
*       18x15 chests, 12x12 chicks, 9x15 potion, 18x24 player frames in 20x26 slots + 6
*       mirrored left-facing copies
*       - no external assets; rock follows the cave-tiles.png reference language: interior
*       rock is a near-black slate mass with sparse wrapped pebble ovals (4 seamless 18x18
*       fill variants, no tile border), and every cell with air on any side draws one baked
*       edge tile chosen by the 4-bit exposure mask (N/E/S/W): rounded blue-slate cobblestones
*       on the exposed faces (bright top/left, shadowed right/underside, corner cobbles) that
*       protrude 2 logical px into the air with small transparent notches and a 1-px dark
*       outline, so floors, walls, ceilings and stacked rock blend into lumpy stone rather
*       than square tile edges
*     - level layout follows the Spelunky room-graph method: a 4x4 grid of 10x8 tile rooms
*       (40x32 tiles = 480x384 logical px) connected by a randomized Kruskal spanning tree
*       plus a few optional loop edges; rooms are stamped from 8 hand-designed ASCII
*       templates (rock, empty, one-way platform, rope, pot), then doorways (2-tile wide at
*       mid height on horizontal exits, carved vertical shafts with a continuous climbing
*       rope on vertical exits) are carved; a BFS asserts all 16 rooms are reachable
*     - population: one mandatory chick per room (plus 50% extra), 50% extra pots, template
*       pots, 3-5 free potions, and the start-room tutorial pot which always drops a potion;
*       breaking a pot has a 70% chance (hash of level seed + cell) to spawn a potion
*     - ropes: climb up 60 px/s, climb down 75 px/s (ROPE_DOWN_SPEED 1.25); the climb
*       animation (frames 5/1) advances only while actually moving up or down, driven by
*       distance climbed (so down animates faster); hanging still holds the gripping pose
*     - ladders: 'H' tiles in templates T0/T1/T5/T7 (wooden rail+rung tiles at atlas
*       (162,62)); they can end under the middle cell of a 3-wide one-way platform -
*       climbing up at the top steps onto the platform surface, pressing down while standing
*       above the ladder climbs down onto it; same up 60 / down 75 px/s and distance-driven
*       climb animation as ropes
*     - step dust: running on the ground kicks up a small grey-brown dust puff every 10 px
*       (behind the feet, backward + slight upward velocity, 0.22-0.32 s), and landing after
*       a fall (impact vy > 70 px/s) spawns a 3-6 particle dust burst spreading left/right
*     - platformer: run, jump with height cut, one-way platforms, ladders (ropes) that span
*       room boundaries, pistol with 0.22 s cooldown and 8 live bullets, pots break on touch
*       or bullet hit; collecting every chick completes the cave -> next cave (new seed)
*     - camera: Camera2D on a 240x136 canvas, zoom 2.25 (visible ~213.3x120.9 logical px =
*       17.8x10.1 tiles; 1 art texel = 1.5 screen px), smooth dead-zone window camera whose
*       margins are fractions of the view (34.4%..55.0% horizontal, 17.6%..83.8% vertical =
*       ~80 logical px > 52 px jump height), target pushed when the player leaves the window,
*       displayed camera eased toward the target (exp ease, ~0.25 s settle, 12/16 Hz
*       horizontal/vertical), held inside the view while it catches up, clamped to the level
*       bounds, snapped to whole screen pixels (1/ZOOM logical px); screen-space cave gradient
*       + three cave-rock parallax textures
*       (far+mid curtains/columns baked together, cave frame with stalactites/pillars,
*       foreground lip/floor drawn as two strips)
*       driven only by the camera in gameplay (they move only when the player moves; the
*       time drift is title-screen only)
*     - audio: CC0 rFXGen jump/collect sounds (spring.wav, coin.wav) and the user-provided
*       track "Creepy Cavern Crawl" (creepy_cavern_crawl.mod, 8-channel ProTracker module,
*       converted to an 8-channel XM since libmeaudio's MOD path is 4-channel only) via the
*       ME sequencer
*     - lighting: wall torches (mounted on side rock walls) and hanging oil lamps (hanging
*       from rock ceilings / block undersides and swinging on their chain) are placed per
*       room on rock surfaces, 1-2 torches + 0-1 lamp per room, with a fixed left-wall torch
*       and ceiling lamp in the start room. Each carries a warm flickering point light
*       through the platform 2D lightmap (platforms/rlpsp_light2d.h): dark blue-grey cave
*       ambient plus additive warm lights multiplied over the scene, plus an additive warm
*       radial glow (soft 64x64 halo) drawn over the frame after the lightmap so the round
*       light pool around every torch/lamp is clearly visible. Per-light seed phases drive
*       radius/brightness/position tremble; lamps also swing (+-0.39 rad) around the rock
*       anchor and their light travels with the lamp body; torches use two flame frames
*     - parallax backdrop: cool cave-haze gradient behind three procedural 192x144 silhouette
*       layers (periodic in x, point filtered, 2x screen scale = 384x288, stored as 16-bit
*       5551 to halve VRAM): distant arch wall with tunnel
*       openings + foothill ridge (factor 0.10), mid rock pillars + ceiling stalactites
*       (0.22), dark near rock lip + big hanging stalactite teeth (0.42), each with lit rim
*       edges and hash speckles, plus gentle vertical parallax and far-layer drift
*     - campsite campfire spots: 1 fixed campfire in the start room plus a ~55 % chance per
*       other room of one on a free low floor cell; each has a stone ring, crossed logs, coals,
*       two-frame flame and its own trembling orange fire light (radius 230 px) with animated
*       flame licks, drifting smoke puffs and rising embers
*     - decoration (non-interactive, placed by level-seed hash): hanging vines under rock
*       ceilings, moss strips on top-facing rock, grass tufts / ferns / mushrooms on floors,
*       water drips falling from exposed rock undersides with landing splashes, lying
*       skeletons and treasure chests (closed or open) in the rooms; the start room has one
*       skeleton and one chest for onboarding
*
*   Build:
*       make                 600-frame capture run (deterministic frame-indexed simulation)
*       make FRAMES=0        play until power-off
*       make VSYNC=0         uncapped
*       make CLOCK=333       raise a PSP-1000 (Lane A) to 333/166 MHz
*       make DEBUG_FLAGS="-DCAVE_TEST"  scripted run: shoot pot, collect, climb rope,
*                                        jump to ledge, break pot, forced completion, next cave
*       make LIGHTS=0        no light pass (control arm)
*       make LIGHT_DOWNSCALE=3  coarser lightmap target (default 2)
*
*   Build (PS Vita from the same main.c against v2d 2.2.0; details in vita/README.md):
*       cmake -S vita -B build-vita -G Ninja \
*         -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DV2D_DIR=/path/to/v2d
*       cmake --build build-vita      (VPK title VJCV00001, data under ux0:data/VJCV00001)
*       The Vita screen is fixed at 960x544; the same 480x272 logical frame is rendered at
*       exact 2x (screen-space Camera2D zoom 2, world camera zoom ZOOM*2 / offset 2x).
*       Vita-only control: Circle or Select on the title screen quits the game.
*
*   Build (ROG Ally / PlayOS from the same main.c via the PlayOS SDK; files stay in this dir):
*       export PLAYOS_SDK=/home/nikmes/playos/playos-tools/sdk
*       playos build . --profile device  --variant es3 --build-dir build-playos-device
*       playos build . --profile desktop                --build-dir build-playos-desktop
*       The PlayOS surface is the compositor fullscreen size; the 480x272 logical frame is
*       scaled full-bleed on ~16:9 (letterboxed on other aspects) by
*       cave_playos_screen_camera()/cave_playos_world_camera().
*       Exit is the PlayOS lifecycle TERMINATE (overlay / shell Quit Game) or SIGTERM.
*
*   Title screen:
*       "CREEPY CRAWLER" logo carved from rounded pebble-like rock shapes (two-line
*       256x64 texture, each block a randomly rounded stone with 2-4 corner texels cut and
*       dark outline notches between stones, drawn 2x, each letter drawn separately with its
*       own random tilt (+-2.0-5.5 deg lean left/right) and offset (up/down) so the words
*       read as hand-stacked stone; decorations follow their letter's tilt and quake
*       translation): line 1
*       "CREEPY" uses 3x3-px stones (6x6 px on screen), tightened so its letters nearly
*       touch, carries moss, a grass tuft and a skeleton, sits on top of
*       CRAWLER and quakes with it; line 2 "CRAWLER" keeps the big 4x4-px stones (8x8 px),
*       tightened so the letters nearly touch, and shudders slowly and
*       smoothly like a small earthquake (gentle 0.5-1.3 Hz sines, 1-2 px) with its moss,
*       vine, fern and the wall torch mounted on its right end. Both lines are
*       centred (y 46 / 92) clear of the top-left ceiling lamp. A dynamic 1D Perlin wind
*       force (signed gusts via titleWindAt/titleNoise1) pushes the logo and lamp, nudges the
*       rain sideways a little, bends campfire flames/smoke/embers, and drives translucent
*       gust streaks + blown leaves so wind direction and strength read clearly. The rain
*       always falls downward at a calm pace (wind never pushes it upward or reverses it). Two ceiling
*       ledges (top-left and top-right) carry chains down to CRAWLER's C and final R.
*       The torch light trembles
*       (stronger flicker, radius/brightness pulse, position jitter, additive radial glow and
*       rising embers) over the drifting cave backdrop using the same 240x136 downscale-2
*       lightmap as gameplay. The backdrop also has 140 drifting rain streaks drawn behind the
*       scrolling backdrop layers (visible only through the gaps) and a lightning
*       strike every ~5.2 s (double flash that lifts the lightmap ambient to cool blue-white
*       and reveals a jagged bolt behind the logo); each strike also plays a procedural thunder
*       crack-boom (synthesized at boot, 2.0 s mono 22.05 kHz: two noise cracks at 0 and 0.21 s
*       then a rolling low-passed rumble; played when SOUND FX is enabled). Menu: START GAME, OPTIONS (music / sound FX toggles), CREDITS,
*       HIGH SCORE (best score + best cave, saved to intothecaves.sav when writable).
*       An idle lantern-and-shovel cave-explorer hero (3x, 54x72 px: wide-brim hat, grey
*       beard, teal coat, canvas pack, brown boots) stands at the bottom right of the title
*       screen cycling postures every 11 s: stand (slow 3.2 s breathing) -> scratch head ->
*       looking up hand on hip -> resting on shovel -> stand (dedicated atlas idle frames
*       0..5 + mirrored 6..11 in the free band at y=98), lit by the title lightmap. A campsite
*       campfire sits on the right side next to him on a cobblestone rock floor ledge (five
*       2x-scale rock edge tiles, top surface y=252, rounded west end) with two-frame sprite,
*       flame licks, smoke, embers and its own trembling warm light + additive glow. A top-left
*       ceiling rock ledge (three 2x-scale edge tiles) carries a swinging hanging oil lamp on a
*       22 px chain (own warm trembling light + glow). The menu is a left-aligned column at
*       x=24; the selected item glows with a soft additive halo and a smooth in-place scale
*       pulse (10.0..11.4 px). The ceiling ledges + lamp, floor ledge, campfire and hero stay
*       on screen while the CREDITS text scrolls.
*       No BEST label or bottom hint text on the title.
*       Sound (music + SFX) is OFF by default; OPTIONS toggles MUSIC / SOUND FX ON (the ME
*       music stream starts only when enabled).
*       CREDITS hides the logo, chains, decorations, torch and menu: the storm backdrop,
*       ceiling ledges + lamp, floor ledge, campfire and hero stay on screen and the credits
*       roll up slowly from the bottom of the screen (16 px/s, looping) as a column centered
*       in the left part of the screen (center x=120, lines centered to each other), leaving
*       the right-side campfire and hero clear.
*       Score: chick +100, potion +50, cave clear +250; shown in the gameplay status panel.
*
*   Controls:
*       Title:  D-pad up/down move, X / START select, Circle back (sub-screens)
*       D-pad            run; up/down grabs and climbs ropes
*       X (cross)        jump (release early for a short hop); next cave when complete
*       Square           shoot pistol (breaks pots)
*       START            next cave when complete
*
********************************************************************************************/

#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)
#include <pspkernel.h>
#include <psppower.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#include "raylib.h"
#include "platforms/rlpsp_light2d.h"
#include "audio_data.h"
#include "psp_counters.h"
#include "psp_selfreport.h"
#if defined(CAVE_VITA)
#include "vita_compat.h"
#include "vita_post.h"
#include "audio_data_vita.h"
#elif defined(CAVE_PLAYOS)
#include "playos_compat.h"
#endif

PSP_MODULE_INFO("psp_2d_jungle_cave", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

#ifndef FRAMES
    #define FRAMES 600
#endif
#ifndef VSYNC
    #define VSYNC 1
#endif
#ifndef CAVE_LIGHTS
    #define CAVE_LIGHTS 1
#endif
#ifndef CAVE_HD_BACKDROP
    #define CAVE_HD_BACKDROP 1
#endif
#ifndef CAVE_POST
    #define CAVE_POST 0
#endif
#ifndef CAVE_INTERP
    #define CAVE_INTERP 0
#endif
#ifndef CAVE_PLAYOS_REFRESH
    #define CAVE_PLAYOS_REFRESH 60
#endif
#ifndef CAVE_LIGHT_DOWNSCALE
    #define CAVE_LIGHT_DOWNSCALE 2
#endif

#define VW 240
#define VH 136
#define S  2
#define ZOOM 2.25f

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
#define RUN_ACCEL 600.0f          // 0 -> 90 px/s in 0.15 s
#define RUN_DECEL 900.0f          // 90 -> 0 px/s in 0.10 s
#define STICK_DEADZONE 0.30f      // analog nub deadzone, rescaled past it
#define ROPE_SPEED 60.0f          // climbing up speed (px/s)
#define ROPE_DOWN_SPEED 1.25f     // climbing down multiplier (75 px/s, slightly faster)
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

/* ------------------------------------------------------------------------------------------
 * Procedural atlas (image pixels are logical pixels; Camera2D zoom 2.25 scales them 1.5x)
 * ---------------------------------------------------------------------------------------- */

static Image atlasImg;
static Texture2D atlas;

static void apx(int x, int y, Color c)
{
    if ((x < 0) || (y < 0) || (x >= ATLW) || (y >= ATLH)) return;
    Color *p = (Color *)atlasImg.data;
    p[y*ATLW + x] = c;
}

static void arect(int x, int y, int w, int h, Color c)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) apx(x + i, y + j, c);
}

static void aellipse(int cx, int cy, int rx, int ry, Color c, float soft)
{
    if ((rx <= 0) || (ry <= 0)) return;
    for (int j = -ry; j <= ry; j++)
        for (int i = -rx; i <= rx; i++)
        {
            float q = (float)(i*i)/(float)(rx*rx) + (float)(j*j)/(float)(ry*ry);
            if (q > 1.0f) continue;
            Color p = c;
            if ((soft > 0.0f) && (q > (1.0f - soft))) p.a = (unsigned char)((float)c.a*(0.55f + 0.45f*(1.0f - q)/soft));
            apx(cx + i, cy + j, p);
        }
}

// 1-pixel dark outline around the opaque pixels inside a box (drawn into transparent pixels
// only). The box may start at 0,0; the array is 32x32 so boxes must be <= 32.
static void aOutline(int x0, int y0, int w, int h, Color oc)
{
    Color *p = (Color *)atlasImg.data;
    unsigned char src[32*32];
    if ((w > 32) || (h > 32) || (x0 < 0) || (y0 < 0) || (x0 + w > ATLW) || (y0 + h > ATLH)) return;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            src[j*32 + i] = (p[(y0 + j)*ATLW + (x0 + i)].a != 0)? 1 : 0;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
        {
            if (src[j*32 + i]) continue;
            int hit = 0;
            if ((i > 0) && src[j*32 + i - 1]) hit = 1;
            if ((i + 1 < w) && src[j*32 + i + 1]) hit = 1;
            if ((j > 0) && src[(j - 1)*32 + i]) hit = 1;
            if ((j + 1 < h) && src[(j + 1)*32 + i]) hit = 1;
            if (hit) apx(x0 + i, y0 + j, oc);
        }
}

/* ---- hero sprite: 18x24 content inside 20x26 slots (1 art px = 1.5 screen px at ZOOM
       2.25). Redesigned after /tmp/explorer.png: wide-brim brown hat, long grey beard,
       teal coat, belt with gold buckle, canvas backpack, brown boots. The title/idle
       frames also carry a glowing hanging lantern in the back (left) hand and a planted
       shovel in the front (right) hand; gameplay frames have free hands (no shovel) with
       the lantern hanging on the pack: frames 0-3 run cycle (arm/leg swing), 4 jump
       (arms out, tucked legs), 5 rope/ladder grip; extra gameplay-only slots at
       (180/200,62) are the standing idle breathing pair (no shovel) and (220,62) is the
       alternate hand-over-hand rope/ladder climb frame. ---- */
static const Color heroSkin   = { 232, 184, 128, 255 };
static const Color heroSkinL  = { 248, 208, 156, 255 };
static const Color heroSkinD  = { 192, 140, 94, 255 };
static const Color heroHat    = { 118, 78, 50, 255 };
static const Color heroHatL   = { 162, 112, 70, 255 };
static const Color heroHatD   = { 72, 46, 30, 255 };
static const Color heroBeard  = { 198, 196, 186, 255 };
static const Color heroBeardL = { 234, 232, 222, 255 };
static const Color heroBeardD = { 146, 144, 138, 255 };
static const Color heroCoat   = { 44, 104, 92, 255 };
static const Color heroCoatL  = { 78, 142, 122, 255 };
static const Color heroCoatD  = { 26, 66, 60, 255 };
static const Color heroBelt   = { 82, 54, 34, 255 };
static const Color heroGold   = { 236, 198, 96, 255 };
static const Color heroPack   = { 92, 94, 70, 255 };
static const Color heroPackL  = { 128, 130, 98, 255 };
static const Color heroPackD  = { 54, 56, 42, 255 };
static const Color heroPants  = { 56, 56, 48, 255 };
static const Color heroPantsL = { 80, 80, 66, 255 };
static const Color heroPantsD = { 36, 38, 34, 255 };
static const Color heroBoot   = { 102, 66, 40, 255 };
static const Color heroBootL  = { 140, 96, 58, 255 };
static const Color heroBootD  = { 62, 40, 26, 255 };
static const Color heroWood   = { 150, 104, 58, 255 };
static const Color heroWoodD  = { 102, 70, 38, 255 };
static const Color heroSteel  = { 176, 184, 194, 255 };
static const Color heroSteelL = { 214, 222, 230, 255 };
static const Color heroSteelD = { 112, 120, 132, 255 };
static const Color heroLanF   = { 76, 58, 38, 255 };
static const Color heroLanY   = { 255, 220, 110, 255 };
static const Color heroLanYl  = { 255, 244, 170, 255 };
static const Color heroLanO   = { 232, 146, 46, 255 };
static const Color heroEye    = { 28, 22, 18, 255 };

static void heroLantern(int ox, int oy, int dy)
{
    int y0 = oy + dy;
    apx(ox + 2, y0 + 16, heroWoodD); apx(ox + 3, y0 + 16, heroWoodD);
    arect(ox + 1, y0 + 17, 4, 1, heroLanF);
    apx(ox + 2, y0 + 17, heroLanO);
    apx(ox + 1, y0 + 18, heroLanF); apx(ox + 2, y0 + 18, heroLanYl); apx(ox + 3, y0 + 18, heroLanYl); apx(ox + 4, y0 + 18, heroLanF);
    apx(ox + 1, y0 + 19, heroLanF); apx(ox + 2, y0 + 19, heroLanY); apx(ox + 3, y0 + 19, heroLanY); apx(ox + 4, y0 + 19, heroLanF);
    apx(ox + 1, y0 + 20, heroLanF); apx(ox + 2, y0 + 20, heroLanO); apx(ox + 3, y0 + 20, heroLanO); apx(ox + 4, y0 + 20, heroLanF);
    arect(ox + 1, y0 + 21, 4, 1, heroLanF);
}

static void heroShovel(int ox, int oy, int dy)
{
    int y0 = oy + dy;
    apx(ox + 14, y0 + 4, heroWood); apx(ox + 15, y0 + 4, heroWoodD); apx(ox + 16, y0 + 4, heroWoodD);
    for (int yy = 5; yy <= 17; yy++)
        apx(ox + 15, y0 + yy, (yy & 1)? heroWood : heroWoodD);
    arect(ox + 14, y0 + 18, 3, 2, heroSteel);
    apx(ox + 14, y0 + 18, heroSteelL); apx(ox + 16, y0 + 18, heroSteelD);
    arect(ox + 14, y0 + 20, 3, 1, heroSteelD);
    arect(ox + 15, y0 + 21, 2, 1, heroSteel);
    apx(ox + 15, y0 + 22, heroSteelD);
}

static void heroBodyUpper(int ox, int oy, int uy)
{
    // canvas backpack with bedroll + dark straps (behind the coat)
    arect(ox + 2, oy + uy + 9, 4, 1, heroPackL);
    apx(ox + 2, oy + uy + 9, heroPackD); apx(ox + 5, oy + uy + 9, heroPackD);
    arect(ox + 2, oy + uy + 10, 3, 5, heroPack);
    arect(ox + 2, oy + uy + 10, 1, 5, heroPackD);
    apx(ox + 4, oy + uy + 10, heroPackL); apx(ox + 4, oy + uy + 12, heroPackL); apx(ox + 4, oy + uy + 14, heroPackL);
    arect(ox + 2, oy + uy + 15, 3, 1, heroPackD);
    // teal coat torso, strap, belt with gold buckle, flared hem
    arect(ox + 6, oy + uy + 10, 8, 6, heroCoat);
    arect(ox + 6, oy + uy + 10, 3, 2, heroCoatL);
    arect(ox + 12, oy + uy + 12, 2, 4, heroCoatD);
    apx(ox + 11, oy + uy + 15, heroCoatD);
    apx(ox + 8, oy + uy + 12, heroCoatL); apx(ox + 9, oy + uy + 14, heroCoatD);
    apx(ox + 7, oy + uy + 11, heroBelt); apx(ox + 8, oy + uy + 12, heroBelt);
    apx(ox + 9, oy + uy + 13, heroBelt); apx(ox + 10, oy + uy + 14, heroBelt);
    arect(ox + 6, oy + uy + 16, 8, 1, heroBelt);
    apx(ox + 9, oy + uy + 16, heroGold); apx(ox + 10, oy + uy + 16, heroGold);
    arect(ox + 5, oy + uy + 17, 9, 2, heroCoat);
    apx(ox + 5, oy + uy + 17, heroCoatD); apx(ox + 13, oy + uy + 17, heroCoatD); apx(ox + 13, oy + uy + 18, heroCoatD);
    apx(ox + 7, oy + uy + 18, heroCoatL); apx(ox + 11, oy + uy + 18, heroCoatD);
    // head, eye, nose, grey hair behind
    arect(ox + 7, oy + uy + 5, 6, 3, heroSkin);
    apx(ox + 7, oy + uy + 5, heroSkinD); apx(ox + 12, oy + uy + 5, heroSkinD);
    apx(ox + 8, oy + uy + 5, heroSkinL); apx(ox + 9, oy + uy + 5, heroSkinL);
    apx(ox + 10, oy + uy + 6, heroEye);
    apx(ox + 12, oy + uy + 6, heroSkinL); apx(ox + 12, oy + uy + 7, heroSkinL);
    apx(ox + 11, oy + uy + 7, heroSkinD);
    arect(ox + 6, oy + uy + 5, 1, 4, heroBeardD);
    // long grey beard over the chest
    arect(ox + 7, oy + uy + 8, 6, 1, heroBeard);
    apx(ox + 7, oy + uy + 8, heroBeardL); apx(ox + 12, oy + uy + 8, heroBeardD);
    arect(ox + 6, oy + uy + 9, 7, 2, heroBeard);
    apx(ox + 6, oy + uy + 9, heroBeardD); apx(ox + 12, oy + uy + 9, heroBeardD);
    arect(ox + 7, oy + uy + 9, 3, 1, heroBeardL);
    apx(ox + 11, oy + uy + 10, heroBeardD); apx(ox + 6, oy + uy + 10, heroBeardL);
    arect(ox + 6, oy + uy + 11, 5, 1, heroBeard);
    apx(ox + 6, oy + uy + 11, heroBeardL); apx(ox + 10, oy + uy + 11, heroBeardD);
    arect(ox + 7, oy + uy + 12, 3, 1, heroBeard);
    apx(ox + 7, oy + uy + 12, heroBeardL); apx(ox + 9, oy + uy + 12, heroBeardD);
    apx(ox + 8, oy + uy + 13, heroBeardD);
    // wide-brim brown hat with dark band
    arect(ox + 7, oy + uy + 0, 4, 1, heroHat);
    apx(ox + 7, oy + uy + 0, heroHatL); apx(ox + 8, oy + uy + 0, heroHatL);
    arect(ox + 6, oy + uy + 1, 6, 1, heroHat);
    apx(ox + 6, oy + uy + 1, heroHatL); apx(ox + 11, oy + uy + 1, heroHatD);
    arect(ox + 6, oy + uy + 2, 6, 1, heroHatD);
    apx(ox + 7, oy + uy + 2, heroHat);
    arect(ox + 3, oy + uy + 3, 12, 1, heroHat);
    arect(ox + 5, oy + uy + 3, 7, 1, heroHatL);
    apx(ox + 3, oy + uy + 3, heroHatD); apx(ox + 14, oy + uy + 3, heroHatD);
    arect(ox + 2, oy + uy + 4, 14, 1, heroHat);
    arect(ox + 2, oy + uy + 4, 4, 1, heroHatD);
    apx(ox + 15, oy + uy + 4, heroHatD);
}

static void heroArmBackDown(int ox, int oy, int uy)
{
    arect(ox + 4, oy + uy + 11, 2, 3, heroCoat);
    apx(ox + 4, oy + uy + 11, heroCoatD); apx(ox + 4, oy + uy + 12, heroCoatD); apx(ox + 4, oy + uy + 13, heroCoatD);
    arect(ox + 3, oy + uy + 14, 2, 2, heroSkin);
    apx(ox + 3, oy + uy + 14, heroSkinL); apx(ox + 4, oy + uy + 15, heroSkinD);
    heroLantern(ox, oy, uy);
}

static void heroArmFrontShovel(int ox, int oy, int uy)
{
    arect(ox + 12, oy + uy + 11, 2, 3, heroCoat);
    apx(ox + 12, oy + uy + 11, heroCoatL); apx(ox + 13, oy + uy + 13, heroCoatD);
    apx(ox + 13, oy + uy + 14, heroCoatL);
    apx(ox + 14, oy + uy + 14, heroSkin); apx(ox + 14, oy + uy + 15, heroSkinD);
}

static void heroHand(int ox, int oy, int x, int y)
{
    arect(ox + x, oy + y, 2, 2, heroSkin);
    apx(ox + x, oy + y, heroSkinL);
    apx(ox + x + 1, oy + y + 1, heroSkinD);
}

static void heroArmsSleeves(int ox, int oy, int uy)
{
    arect(ox + 4, oy + uy + 11, 2, 2, heroCoat);
    apx(ox + 4, oy + uy + 11, heroCoatD); apx(ox + 5, oy + uy + 12, heroCoatD);
    arect(ox + 12, oy + uy + 11, 2, 2, heroCoat);
    apx(ox + 12, oy + uy + 11, heroCoatL); apx(ox + 13, oy + uy + 12, heroCoatD);
}

static void genPlayerFrame(int ox, int oy, int frame)
{
    heroBodyUpper(ox, oy, 0);
    if (frame == 4)
    {
        // jump: tucked legs, arms out for balance, lantern bouncing on the pack
        arect(ox + 6, oy + 19, 3, 2, heroPantsD);
        arect(ox + 5, oy + 21, 4, 2, heroBoot); apx(ox + 5, oy + 21, heroBootL);
        arect(ox + 10, oy + 18, 3, 2, heroPants); apx(ox + 10, oy + 18, heroPantsL);
        arect(ox + 11, oy + 20, 4, 2, heroBoot); apx(ox + 11, oy + 20, heroBootL);
        arect(ox + 3, oy + 11, 2, 2, heroCoat); apx(ox + 3, oy + 11, heroCoatD);
        heroHand(ox, oy, 1, 11);
        arect(ox + 13, oy + 11, 2, 2, heroCoat); apx(ox + 13, oy + 11, heroCoatL);
        heroHand(ox, oy, 14, 11);
        heroLantern(ox, oy, -2);
        return;
    }
    if (frame >= 5)
    {
        // rope / ladder climb grip pose: both arms up, lantern on the pack
        arect(ox + 7, oy + 19, 3, 3, heroPants); arect(ox + 6, oy + 22, 4, 2, heroBoot);
        arect(ox + 10, oy + 19, 2, 3, heroPantsD); arect(ox + 10, oy + 22, 4, 2, heroBoot);
        apx(ox + 7, oy + 19, heroPantsL); apx(ox + 11, oy + 22, heroBootL);
        arect(ox + 4, oy + 10, 2, 3, heroCoat); apx(ox + 4, oy + 10, heroCoatD);
        arect(ox + 3, oy + 7, 3, 3, heroSkin); apx(ox + 3, oy + 7, heroSkinL); apx(ox + 5, oy + 9, heroSkinD);
        arect(ox + 12, oy + 10, 2, 3, heroCoat); apx(ox + 13, oy + 10, heroCoatD);
        arect(ox + 12, oy + 7, 3, 3, heroSkin); apx(ox + 12, oy + 7, heroSkinL); apx(ox + 14, oy + 9, heroSkinD);
        heroLantern(ox, oy, 0);
        return;
    }

    // run cycle: 4 frames, near leg forward / passing / far leg forward / passing
    switch (frame)
    {
        case 0: // contact, front leg forward, back arm forward / front arm back
            arect(ox + 10, oy + 19, 3, 2, heroPants); apx(ox + 10, oy + 19, heroPantsL);
            arect(ox + 11, oy + 21, 4, 3, heroBoot); apx(ox + 11, oy + 21, heroBootL); apx(ox + 14, oy + 21, heroBootL);
            arect(ox + 11, oy + 23, 4, 1, heroBootD);
            arect(ox + 6, oy + 19, 3, 2, heroPantsD);
            arect(ox + 4, oy + 21, 4, 3, heroBoot); apx(ox + 4, oy + 21, heroBootL);
            arect(ox + 4, oy + 23, 4, 1, heroBootD);
            heroArmsSleeves(ox, oy, 0);
            heroHand(ox, oy, 5, 12);
            heroHand(ox, oy, 12, 14);
            break;
        case 1: // passing: legs under body, far foot lifting, arms neutral
            arect(ox + 8, oy + 19, 3, 3, heroPants); apx(ox + 8, oy + 19, heroPantsL);
            arect(ox + 8, oy + 22, 4, 2, heroBoot); apx(ox + 8, oy + 22, heroBootL);
            arect(ox + 10, oy + 19, 2, 2, heroPantsD);
            arect(ox + 11, oy + 20, 3, 2, heroBoot); apx(ox + 11, oy + 20, heroBootL);
            heroArmsSleeves(ox, oy, 0);
            heroHand(ox, oy, 4, 13);
            heroHand(ox, oy, 13, 13);
            break;
        case 2: // contact, far leg forward, front arm forward / back arm back
            arect(ox + 6, oy + 19, 3, 2, heroPants); apx(ox + 6, oy + 19, heroPantsL);
            arect(ox + 5, oy + 21, 4, 3, heroBoot); apx(ox + 5, oy + 21, heroBootL);
            arect(ox + 5, oy + 23, 4, 1, heroBootD);
            arect(ox + 10, oy + 19, 3, 2, heroPantsD);
            arect(ox + 11, oy + 21, 4, 3, heroBoot); apx(ox + 11, oy + 21, heroBootL); apx(ox + 14, oy + 21, heroBootL);
            arect(ox + 11, oy + 23, 4, 1, heroBootD);
            heroArmsSleeves(ox, oy, 0);
            heroHand(ox, oy, 3, 14);
            heroHand(ox, oy, 14, 12);
            break;
        default: // frame 3: passing other way, near foot down, far foot swinging through
            arect(ox + 7, oy + 19, 3, 3, heroPants); apx(ox + 7, oy + 19, heroPantsL);
            arect(ox + 6, oy + 22, 4, 2, heroBoot); apx(ox + 6, oy + 22, heroBootL);
            arect(ox + 10, oy + 19, 2, 2, heroPantsD);
            arect(ox + 11, oy + 21, 3, 2, heroBoot); apx(ox + 11, oy + 21, heroBootL);
            heroArmsSleeves(ox, oy, 0);
            heroHand(ox, oy, 4, 13);
            heroHand(ox, oy, 13, 13);
            break;
    }
    heroLantern(ox, oy, ((frame == 1) || (frame == 3))? -1 : 0);
}

/* ---- hero idle frames (title screen and gameplay idle breathing): same 18x24 explorer.
       frames 0 stand, 1 stand inhale (upper body 1 texel higher), 2 scratch head,
       3 scratch head (shifted + squint), 4 looking up hand on hip, 5 resting on shovel ---- */
static void genIdleFrame(int ox, int oy, int frame)
{
    const int uy = (frame == 1)? -1 : 0;
    heroBodyUpper(ox, oy, uy);
    // planted legs and chunky boots
    arect(ox + 6, oy + 19, 3, 2, heroPantsD);
    arect(ox + 10, oy + 19, 3, 2, heroPants); apx(ox + 10, oy + 19, heroPantsL);
    arect(ox + 5, oy + 21, 4, 3, heroBoot);
    apx(ox + 5, oy + 21, heroBootL); apx(ox + 8, oy + 21, heroBootL);
    arect(ox + 5, oy + 23, 4, 1, heroBootD);
    arect(ox + 10, oy + 21, 5, 3, heroBoot);
    apx(ox + 10, oy + 21, heroBootL); apx(ox + 14, oy + 21, heroBootL);
    arect(ox + 10, oy + 23, 5, 1, heroBootD);

    switch (frame)
    {
        case 0: // standing: lantern in back hand, front hand on the planted shovel
            heroShovel(ox, oy, 0);
            heroArmBackDown(ox, oy, uy);
            heroArmFrontShovel(ox, oy, uy);
            break;
        case 1: // stand inhale (breathing): upper body raised one texel
            heroShovel(ox, oy, 0);
            heroArmBackDown(ox, oy, uy);
            heroArmFrontShovel(ox, oy, uy);
            break;
        case 2: // scratching hat with the front hand, shovel planted, lantern hand down
            heroShovel(ox, oy, 0);
            heroArmBackDown(ox, oy, 0);
            arect(ox + 12, oy + 11, 2, 2, heroCoat); apx(ox + 12, oy + 11, heroCoatL);
            apx(ox + 13, oy + 10, heroCoat); apx(ox + 14, oy + 9, heroCoat);
            arect(ox + 14, oy + 6, 2, 3, heroSkin); apx(ox + 14, oy + 6, heroSkinL);
            apx(ox + 13, oy + 5, heroSkin); apx(ox + 13, oy + 4, heroSkinD);
            break;
        case 3: // scratching shifted up + thinking squint
            heroShovel(ox, oy, 0);
            heroArmBackDown(ox, oy, 0);
            arect(ox + 12, oy + 11, 2, 2, heroCoat); apx(ox + 12, oy + 11, heroCoatL);
            apx(ox + 13, oy + 9, heroCoat); apx(ox + 14, oy + 8, heroCoat);
            arect(ox + 14, oy + 5, 2, 3, heroSkin); apx(ox + 14, oy + 5, heroSkinL);
            apx(ox + 13, oy + 3, heroSkin); apx(ox + 12, oy + 2, heroSkinL); apx(ox + 12, oy + 1, heroSkinD);
            apx(ox + 10, oy + 6, heroSkinD);
            break;
        case 4: // looking up, front hand on hip, lantern hand down
            heroShovel(ox, oy, 0);
            heroArmBackDown(ox, oy, 0);
            arect(ox + 12, oy + 11, 2, 3, heroCoat); apx(ox + 12, oy + 11, heroCoatL);
            apx(ox + 13, oy + 14, heroCoat); apx(ox + 12, oy + 14, heroSkin); apx(ox + 13, oy + 15, heroSkin);
            apx(ox + 11, oy + 15, heroSkinD);
            apx(ox + 10, oy + 6, heroSkin); apx(ox + 10, oy + 5, heroEye); apx(ox + 11, oy + 4, heroSkinL);
            break;
        default: // frame 5: both hands resting on the shovel, lantern hanging from the pack
            heroShovel(ox, oy, 0);
            heroLantern(ox, oy, 0);
            arect(ox + 12, oy + 11, 2, 2, heroCoat); apx(ox + 12, oy + 11, heroCoatL);
            apx(ox + 13, oy + 12, heroCoat); apx(ox + 14, oy + 13, heroCoatL);
            apx(ox + 14, oy + 13, heroSkin); apx(ox + 14, oy + 14, heroSkin);
            arect(ox + 4, oy + 12, 2, 2, heroCoat); apx(ox + 4, oy + 12, heroCoatD);
            arect(ox + 6, oy + 14, 6, 1, heroCoat);
            apx(ox + 6, oy + 14, heroCoatL); apx(ox + 9, oy + 14, heroCoatD);
            apx(ox + 12, oy + 14, heroSkin); apx(ox + 13, oy + 15, heroSkin); apx(ox + 13, oy + 14, heroSkinL);
            break;
    }
}

/* ---- gameplay-only hero poses (no shovel): standing idle breathing pair and the
       alternate hand-over-hand rope/ladder climb frame. Stored in the free atlas block
       at (180..239, 62..87); mirrored at draw time with a negative source width. ---- */
static void genPlayerIdleFrame(int ox, int oy, int frame)
{
    const int uy = (frame == 1)? -1 : 0;
    heroBodyUpper(ox, oy, uy);
    arect(ox + 6, oy + 19, 3, 2, heroPantsD);
    arect(ox + 10, oy + 19, 3, 2, heroPants); apx(ox + 10, oy + 19, heroPantsL);
    arect(ox + 5, oy + 21, 4, 3, heroBoot);
    apx(ox + 5, oy + 21, heroBootL); apx(ox + 8, oy + 21, heroBootL);
    arect(ox + 5, oy + 23, 4, 1, heroBootD);
    arect(ox + 10, oy + 21, 5, 3, heroBoot);
    apx(ox + 10, oy + 21, heroBootL); apx(ox + 14, oy + 21, heroBootL);
    arect(ox + 10, oy + 23, 5, 1, heroBootD);
    heroArmsSleeves(ox, oy, uy);
    heroHand(ox, oy, 3, 13 + uy);
    heroHand(ox, oy, 13, 13 + uy);
    heroLantern(ox, oy, uy);
}

static void genPlayerClimbAlt(int ox, int oy)
{
    heroBodyUpper(ox, oy, 0);
    // hand-over-hand alternate: back hand higher, front hand lower, knee raised
    arect(ox + 7, oy + 18, 3, 3, heroPants); arect(ox + 6, oy + 21, 4, 2, heroBoot);
    apx(ox + 7, oy + 18, heroPantsL);
    arect(ox + 10, oy + 20, 2, 2, heroPantsD); arect(ox + 10, oy + 22, 4, 2, heroBoot);
    apx(ox + 11, oy + 22, heroBootL);
    arect(ox + 4, oy + 9, 2, 3, heroCoat); apx(ox + 4, oy + 9, heroCoatD);
    arect(ox + 3, oy + 6, 3, 3, heroSkin); apx(ox + 3, oy + 6, heroSkinL); apx(ox + 5, oy + 8, heroSkinD);
    arect(ox + 12, oy + 10, 2, 3, heroCoat); apx(ox + 13, oy + 10, heroCoatD);
    arect(ox + 12, oy + 8, 3, 3, heroSkin); apx(ox + 12, oy + 8, heroSkinL); apx(ox + 14, oy + 10, heroSkinD);
    heroLantern(ox, oy, 1);
}

/* ---- cave rock autotile (cave-tiles.png reference language) ----
 * Interior: near-black slate mass with sparse wrapped pebble ovals, no tile border.
 * Exposed faces: rounded blue-slate cobblestones with a bright top-left highlight, a
 * darker seam and a 1-px dark outline. Cobbles protrude into the air and leave small
 * transparent notches between stones, so the rock silhouette reads as lumpy stone
 * instead of square tile edges. Atlas: 4 interior fill variants 18x18 at (18..89,18)
 * and 15 exposure masks x 3 variants of 24x24 edge tiles (18x18 cell + 3-art-px pad)
 * in rows y >= 128 (10 per row), drawn 16x16 logical at (x-2, y-2) so 1 art px = 2
 * screen px like every other tile. */
#define ROCK_TW 24
#define ROCK_PAD 3
#define ROCK_EDGE_Y 128
#define ROCK_EDGE_VARIANTS 3

static const Color rockPalTop[4]   = { {168,192,220,255}, {120,146,184,255}, {76,96,130,255}, {34,42,62,255} };
static const Color rockPalWest[4]  = { {148,172,206,255}, {104,128,166,255}, {64,80,110,255}, {32,40,58,255} };
static const Color rockPalEast[4]  = { {86,106,140,255}, {58,74,102,255}, {36,46,66,255}, {22,26,40,255} };
static const Color rockPalSouth[4] = { {72,86,116,255}, {46,56,80,255}, {28,34,50,255}, {18,20,32,255} };
static const Color rockPalNW[4]    = { {184,206,232,255}, {132,158,196,255}, {82,102,136,255}, {36,44,64,255} };
static const Color rockPalNE[4]    = { {140,164,198,255}, {98,122,158,255}, {60,76,104,255}, {30,36,54,255} };
static const Color rockPalSW[4]    = { {96,114,148,255}, {66,80,108,255}, {40,50,72,255}, {24,28,44,255} };
static const Color rockPalSE[4]    = { {64,78,104,255}, {42,52,74,255}, {26,32,48,255}, {18,20,32,255} };
static const Color rockPalPebMid[4]  = { {108,126,158,255}, {76,92,122,255}, {48,58,82,255}, {28,32,48,255} };
static const Color rockPalPebDark[4] = { {80,96,124,255}, {56,68,94,255}, {36,44,62,255}, {22,26,40,255} };

typedef struct { short cx, cy, rx, ry; unsigned char kind; } RockCobble;

static unsigned int rockLcg(unsigned int *st)
{
    *st = *st*1664525u + 1013904223u;
    return *st;
}

static int rockCobbleHit(const RockCobble *c, int x, int y)
{
    float u = (float)(x - c->cx)/(float)c->rx;
    float v = (float)(y - c->cy)/(float)c->ry;
    return (u*u + v*v) <= 1.0f;
}

static void rockCobbleDraw(Color img[ROCK_TW][ROCK_TW], const RockCobble *c, const Color pal[4])
{
    for (int y = c->cy - c->ry; y <= c->cy + c->ry; y++)
        for (int x = c->cx - c->rx; x <= c->cx + c->rx; x++)
        {
            if ((x < 0) || (y < 0) || (x >= ROCK_TW) || (y >= ROCK_TW)) continue;
            float u = (float)(x - c->cx)/(float)c->rx;
            float v = (float)(y - c->cy)/(float)c->ry;
            float q = u*u + v*v;
            if (q > 1.0f) continue;
            float l = -(u + v)*0.5f;
            Color col = pal[1];
            if (l > 0.18f) col = pal[0];
            else if (l < -0.18f) col = pal[2];
            if ((q > 0.72f) && (l < -0.15f)) col = pal[3];
            if ((q < 0.20f) && (l > 0.35f)) col = pal[0];
            img[y][x] = col;
        }
}

static void rockFillGen(Color out[18][18], int variant)
{
    for (int y = 0; y < 18; y++)
        for (int x = 0; x < 18; x++)
        {
            float px = (float)x/18.0f, py = (float)y/18.0f;
            float a = 6.2831853f;
            float ph = (float)variant*1.7f;
            float f = 0.5f*sinf(a*(px + py) + ph) + 0.35f*sinf(a*(px - py) + ph*1.3f + 1.1f) +
                      0.25f*sinf(a*(2.0f*px) + ph*0.7f) + 0.20f*sinf(a*(2.0f*py) + 0.5f) +
                      0.14f*sinf(a*(3.0f*px + 2.0f*py) + ph*1.1f);
            f *= 0.48f;
            Color c = mixc((Color){ 44, 46, 64, 255 }, (Color){ 66, 70, 92, 255 },
                           clampf(f*0.6f + 0.5f, 0.0f, 1.0f));
            unsigned int n = hash32((unsigned)(x*53 + y*101 + variant*211 + 17));
            int nz = (int)(n & 7u) - 3;
            c.r = (unsigned char)((int)c.r + nz);
            c.g = (unsigned char)((int)c.g + nz);
            c.b = (unsigned char)((int)c.b + nz);
            out[y][x] = c;
        }
    for (int k = 0; k < 9; k++)
    {
        unsigned int n = hash32((unsigned)(variant*977 + k*131 + 53));
        int cx = (int)(n % 18u), cy = (int)((n >> 5) % 18u);
        int rx = 2 + (int)((n >> 10) & 1u);
        int ry = 1 + (int)((n >> 11) & 1u);
        if (((n >> 12) & 3u) == 0u) { int t = rx; rx = ry; ry = t; }
        int light = (int)((n >> 14) & 1u);
        Color base = light? (Color){ 78, 82, 104, 255 } : (Color){ 34, 36, 54, 255 };
        for (int j = -ry; j <= ry; j++)
            for (int i = -rx; i <= rx; i++)
            {
                if ((float)(i*i)/(float)(rx*rx) + (float)(j*j)/(float)(ry*ry) > 1.0f) continue;
                int xx = ((cx + i) % 18 + 18) % 18;
                int yy = ((cy + j) % 18 + 18) % 18;
                Color c = base;
                if (light && ((i + j) <= -rx/2)) c = (Color){ 96, 102, 126, 255 };
                else if (!light && ((i + j) >= rx)) c = (Color){ 26, 28, 42, 255 };
                out[yy][xx] = c;
            }
    }
    for (int k = 0; k < 3; k++)
    {
        unsigned int n = hash32((unsigned)(variant*541 + k*223 + 101));
        out[(n >> 7) % 18u][n % 18u] = (Color){ 100, 106, 130, 255 };
    }
}

static void rockEdgeGen(int mask, int variant)
{
    int idx = (mask - 1)*ROCK_EDGE_VARIANTS + variant;
    int ox = (idx % 10)*ROCK_TW;
    int oy = ROCK_EDGE_Y + (idx / 10)*ROCK_TW;
    const int eN = (mask & 1) != 0, eE = (mask & 2) != 0;
    const int eS = (mask & 4) != 0, eW = (mask & 8) != 0;

    Color img[ROCK_TW][ROCK_TW];
    Color fill[18][18];
    RockCobble cobs[40];
    int nc = 0;

    for (int y = 0; y < ROCK_TW; y++)
        for (int x = 0; x < ROCK_TW; x++)
            img[y][x] = (Color){ 0, 0, 0, 0 };
    rockFillGen(fill, (mask*3 + variant + 1) & 3);

    unsigned int rs = hash32((unsigned)(mask*97 + variant*53 + 7));
    static const int facePos[4] = { 4, 9, 14, 18 };

    if (eN)
        for (int k = 0; k < 4; k++)
        {
            unsigned int r = rockLcg(&rs);
            int rx = 2 + (int)((r >> 3) & 1u);
            int ry = 2 + (int)((r >> 4) & 1u);
            int cx = facePos[k] + (int)((r >> 5) % 3u) - 1;
            if (cx < 1 + rx) cx = 1 + rx;
            if (cx > 22 - rx) cx = 22 - rx;
            cobs[nc++] = (RockCobble){ (short)cx, 4, (short)rx, (short)ry, 0 };
        }
    if (eW)
        for (int k = 0; k < 4; k++)
        {
            unsigned int r = rockLcg(&rs);
            int rx = 2 + (int)((r >> 3) & 1u);
            int ry = 2 + (int)((r >> 4) & 1u);
            int cy = facePos[k] + (int)((r >> 5) % 3u) - 1;
            if (cy < 1 + ry) cy = 1 + ry;
            if (cy > 22 - ry) cy = 22 - ry;
            cobs[nc++] = (RockCobble){ 4, (short)cy, (short)rx, (short)ry, 1 };
        }
    if (eE)
        for (int k = 0; k < 4; k++)
        {
            unsigned int r = rockLcg(&rs);
            int rx = 2 + (int)((r >> 3) & 1u);
            int ry = 2 + (int)((r >> 4) & 1u);
            int cy = facePos[k] + (int)((r >> 5) % 3u) - 1;
            if (cy < 1 + ry) cy = 1 + ry;
            if (cy > 22 - ry) cy = 22 - ry;
            cobs[nc++] = (RockCobble){ 19, (short)cy, (short)rx, (short)ry, 2 };
        }
    if (eS)
        for (int k = 0; k < 4; k++)
        {
            unsigned int r = rockLcg(&rs);
            int rx = 2 + (int)((r >> 3) & 1u);
            int ry = 2 + (int)((r >> 4) & 1u);
            int cx = facePos[k] + (int)((r >> 5) % 3u) - 1;
            if (cx < 1 + rx) cx = 1 + rx;
            if (cx > 22 - rx) cx = 22 - rx;
            cobs[nc++] = (RockCobble){ (short)cx, 19, (short)rx, (short)ry, 3 };
        }
    if (eN && eW) cobs[nc++] = (RockCobble){ 5, 5, 3, 3, 4 };
    if (eN && eE) cobs[nc++] = (RockCobble){ 18, 5, 3, 3, 5 };
    if (eS && eW) cobs[nc++] = (RockCobble){ 5, 18, 3, 3, 6 };
    if (eS && eE) cobs[nc++] = (RockCobble){ 18, 18, 3, 3, 7 };

    // scattered interior pebbles just inside the exposed faces
    if (eN)
        for (int k = 0; k < 3; k++)
        {
            unsigned int r = rockLcg(&rs);
            int cx = 5 + (int)((r >> 2) % 10u);
            int cy = 8 + (int)((r >> 9) % 3u);
            cobs[nc++] = (RockCobble){ (short)cx, (short)cy, (short)(1 + ((r >> 12) & 1u)),
                                       (short)(1 + ((r >> 13) & 1u)), 8 };
        }
    if (eW)
        for (int k = 0; k < 3; k++)
        {
            unsigned int r = rockLcg(&rs);
            int cx = 7 + (int)((r >> 2) % 3u);
            int cy = 6 + (int)((r >> 9) % 9u);
            cobs[nc++] = (RockCobble){ (short)cx, (short)cy, (short)(1 + ((r >> 12) & 1u)),
                                       (short)(1 + ((r >> 13) & 1u)), 8 };
        }
    if (eE)
        for (int k = 0; k < 3; k++)
        {
            unsigned int r = rockLcg(&rs);
            int cx = 12 + (int)((r >> 2) % 3u);
            int cy = 6 + (int)((r >> 9) % 9u);
            cobs[nc++] = (RockCobble){ (short)cx, (short)cy, (short)(1 + ((r >> 12) & 1u)),
                                       (short)(1 + ((r >> 13) & 1u)), 9 };
        }
    if (eS)
        for (int k = 0; k < 3; k++)
        {
            unsigned int r = rockLcg(&rs);
            int cx = 5 + (int)((r >> 2) % 10u);
            int cy = 12 + (int)((r >> 9) % 3u);
            cobs[nc++] = (RockCobble){ (short)cx, (short)cy, (short)(1 + ((r >> 12) & 1u)),
                                       (short)(1 + ((r >> 13) & 1u)), 9 };
        }

    // fill the 18x18 cell, cutting the outermost pixel on exposed faces where no cobble
    // covers it (transparent notches between stones)
    for (int y = ROCK_PAD; y < ROCK_PAD + 18; y++)
        for (int x = ROCK_PAD; x < ROCK_PAD + 18; x++)
        {
            int cut = 0;
            if ((eN && (y == ROCK_PAD)) || (eS && (y == ROCK_PAD + 17)) ||
                (eW && (x == ROCK_PAD)) || (eE && (x == ROCK_PAD + 17)))
            {
                int hit = 0;
                for (int k = 0; k < nc; k++)
                {
                    if (cobs[k].kind > 7) continue;
                    if (rockCobbleHit(&cobs[k], x, y)) { hit = 1; break; }
                }
                if (!hit) cut = 1;
            }
            if (cut) continue;
            img[y][x] = fill[(y - ROCK_PAD + 18) % 18][(x - ROCK_PAD + 18) % 18];
        }

    for (int k = 0; k < nc; k++)
        if (cobs[k].kind >= 8)
            rockCobbleDraw(img, &cobs[k], (cobs[k].kind == 8)? rockPalPebMid : rockPalPebDark);
    for (int k = 0; k < nc; k++)
    {
        if (cobs[k].kind > 7) continue;
        const Color *pal = rockPalTop;
        switch (cobs[k].kind)
        {
            case 0: pal = rockPalTop; break;
            case 1: pal = rockPalWest; break;
            case 2: pal = rockPalEast; break;
            case 3: pal = rockPalSouth; break;
            case 4: pal = rockPalNW; break;
            case 5: pal = rockPalNE; break;
            case 6: pal = rockPalSW; break;
            default: pal = rockPalSE; break;
        }
        rockCobbleDraw(img, &cobs[k], pal);
    }

    // 1-px dark outline on the air side of the silhouette (exposed faces and notches only;
    // unexposed cell boundaries stay clean so neighbouring rock tiles join seamlessly)
    Color out[ROCK_TW][ROCK_TW];
    memcpy(out, img, sizeof(out));
    const Color outline = { 20, 22, 34, 255 };
    for (int y = 0; y < ROCK_TW; y++)
        for (int x = 0; x < ROCK_TW; x++)
        {
            if (img[y][x].a != 0) continue;
            int rel = 1;
            if ((x < ROCK_PAD) || (x >= ROCK_PAD + 18) || (y < ROCK_PAD) || (y >= ROCK_PAD + 18))
                rel = ((x < ROCK_PAD) && eW) || ((x >= ROCK_PAD + 18) && eE) ||
                      ((y < ROCK_PAD) && eN) || ((y >= ROCK_PAD + 18) && eS);
            if (!rel) continue;
            int hit = 0;
            if ((x > 0) && (img[y][x - 1].a != 0)) hit = 1;
            if (((x + 1) < ROCK_TW) && (img[y][x + 1].a != 0)) hit = 1;
            if ((y > 0) && (img[y - 1][x].a != 0)) hit = 1;
            if (((y + 1) < ROCK_TW) && (img[y + 1][x].a != 0)) hit = 1;
            if (hit) out[y][x] = outline;
        }

    for (int y = 0; y < ROCK_TW; y++)
        for (int x = 0; x < ROCK_TW; x++)
            if (out[y][x].a != 0) apx(ox + x, oy + y, out[y][x]);
}

static void genTiles(void)
{
    for (int v = 0; v < 4; v++)
    {
        Color f[18][18];
        rockFillGen(f, v);
        for (int y = 0; y < 18; y++)
            for (int x = 0; x < 18; x++)
                apx(18 + v*18 + x, 18 + y, f[y][x]);
    }
    for (int m = 1; m < 16; m++)
        for (int v = 0; v < ROCK_EDGE_VARIANTS; v++)
            rockEdgeGen(m, v);
    // one-way platform plank 18x18 at (90,18)
    {
        const int ox = 90, oy = 18;
        const Color top  = { 248, 212, 136, 255 };
        const Color top2 = { 224, 182, 110, 255 };
        const Color wood = { 192, 146, 86, 255 };
        const Color woodL= { 214, 170, 104, 255 };
        const Color woodD= { 140, 98, 54, 255 };
        const Color dark = { 92, 62, 34, 255 };
        for (int x = 0; x < 18; x++)
        {
            apx(ox + x, oy + 0, ((x % 5) == 0)? top2 : top);
            apx(ox + x, oy + 1, top2);
            apx(ox + x, oy + 2, woodL);
            apx(ox + x, oy + 3, wood);
            apx(ox + x, oy + 4, ((x % 4) == 1)? woodL : wood);
            apx(ox + x, oy + 5, woodD);
            apx(ox + x, oy + 6, dark);
        }
        apx(ox + 0, oy + 0, woodL); apx(ox + 17, oy + 0, woodL);
        for (int y = 1; y <= 5; y++) { apx(ox + 0, oy + y, woodD); apx(ox + 17, oy + y, woodD); }
        // nails + grain
        apx(ox + 3, oy + 2, dark); apx(ox + 9, oy + 2, dark); apx(ox + 14, oy + 2, dark);
        apx(ox + 4, oy + 4, woodD); apx(ox + 5, oy + 4, woodD); apx(ox + 11, oy + 4, woodD);
        apx(ox + 12, oy + 3, woodD); apx(ox + 15, oy + 3, woodD);
        // brackets under the plank
        apx(ox + 2, oy + 7, woodD); apx(ox + 3, oy + 7, woodD); apx(ox + 2, oy + 8, dark); apx(ox + 3, oy + 8, woodD);
        apx(ox + 14, oy + 7, woodD); apx(ox + 15, oy + 7, woodD); apx(ox + 15, oy + 8, dark); apx(ox + 14, oy + 8, woodD);
        apx(ox + 7, oy + 1, top2); apx(ox + 8, oy + 1, top);
    }
    // braided rope 18x18 at (108,18)
    {
        const int ox = 108, oy = 18;
        const Color rL = { 214, 188, 136, 255 };
        const Color rM = { 174, 148, 102, 255 };
        const Color rD = { 126, 104, 68, 255 };
        const Color rH = { 236, 214, 164, 255 };
        const Color rS = { 96, 80, 52, 255 };
        for (int y = 0; y < 18; y++)
        {
            for (int i = 0; i < 3; i++)
            {
                int x = 7 + i;
                Color c = (i == 0)? rL : ((i == 1)? rM : rD);
                if (((x*2 + y) % 6) == 0) c = rH;
                else if (((x + y) % 6) == 0) c = rS;
                apx(ox + x, oy + y, c);
            }
            if ((y % 6) == 2) apx(ox + 10, oy + y, rS);
            if ((y % 6) == 5) apx(ox + 6, oy + y, rD);
        }
    }
    // clay pot 18x18 at (126,18)
    {
        const int ox = 126, oy = 18;
        const Color clay  = { 214, 136, 74, 255 };
        const Color clayL = { 248, 198, 122, 255 };
        const Color clayM = { 232, 168, 98, 255 };
        const Color clayD = { 152, 88, 48, 255 };
        const Color rim   = { 108, 60, 34, 255 };
        const Color rimL  = { 164, 100, 58, 255 };
        arect(ox + 5, oy + 3, 8, 2, rim);
        arect(ox + 6, oy + 3, 6, 1, rimL);
        arect(ox + 7, oy + 4, 4, 1, rim);
        arect(ox + 6, oy + 5, 6, 2, clayD);
        arect(ox + 8, oy + 5, 2, 2, clay);
        aellipse(ox + 9, oy + 11, 6, 5, clay, 0.0f);
        aellipse(ox + 6, oy + 9, 2, 3, clayL, 0.0f);
        aellipse(ox + 12, oy + 13, 2, 2, clayD, 0.0f);
        // decorative band with zigzag
        for (int x = 4; x <= 14; x++)
        {
            float yy = 12.0f + (float)((x*3) % 5)*0.35f;
            int yi = (int)yy;
            if (((x + 1) & 1) != 0) apx(ox + x, oy + yi, clayM);
            else apx(ox + x, oy + yi, clayD);
        }
        arect(ox + 6, oy + 15, 6, 2, clayD);
        arect(ox + 7, oy + 15, 4, 1, clay);
        // crack
        apx(ox + 11, oy + 8, rim); apx(ox + 12, oy + 9, rim); apx(ox + 11, oy + 10, rim);
        apx(ox + 12, oy + 11, clayD);
    }
    // wall torches: 18x18 left-wall mount frames at (144,18)/(162,18), mirrored right-wall
    // copies at (180,18)/(198,18)
    {
        const Color iron  = { 82, 86, 102, 255 };
        const Color ironH = { 132, 138, 156, 255 };
        const Color ironD = { 48, 52, 64, 255 };
        const Color wood  = { 130, 88, 46, 255 };
        const Color woodL = { 168, 120, 66, 255 };
        const Color woodD = { 90, 60, 32, 255 };
        const Color flO   = { 255, 146, 38, 255 };
        const Color flR   = { 236, 96, 28, 255 };
        const Color flY   = { 255, 188, 70, 255 };
        const Color flW   = { 255, 224, 132, 255 };
        for (int f = 0; f < 2; f++)
        {
            const int ox = 144 + f*18, oy = 18;
            // wall plate + arm + brace
            arect(ox + 0, oy + 5, 3, 8, ironD);
            arect(ox + 0, oy + 5, 1, 4, ironH);
            apx(ox + 1, oy + 6, ironH); apx(ox + 1, oy + 10, iron);
            arect(ox + 3, oy + 9, 5, 2, iron);
            apx(ox + 3, oy + 9, ironH); apx(ox + 4, oy + 9, ironH);
            apx(ox + 3, oy + 11, ironD); apx(ox + 4, oy + 12, ironD);
            // angled torch stick + band + cup
            for (int i = 0; i < 7; i++)
            {
                apx(ox + 6 + i, oy + 14 - i, ((i % 3) == 0)? woodL : wood);
                apx(ox + 7 + i, oy + 14 - i, woodD);
            }
            apx(ox + 11, oy + 6, iron);
            apx(ox + 12, oy + 5, iron);
            arect(ox + 11, oy + 6, 4, 1, iron);
            apx(ox + 12, oy + 5, ironH); apx(ox + 13, oy + 4, ironH);
            // flame at the cup tip (two shapes)
            if (f == 0)
            {
                apx(ox + 12, oy + 0, flR); apx(ox + 13, oy + 0, flR);
                apx(ox + 11, oy + 1, flO); apx(ox + 12, oy + 1, flY); apx(ox + 13, oy + 1, flO); apx(ox + 14, oy + 1, flR);
                apx(ox + 10, oy + 2, flR); apx(ox + 11, oy + 2, flO); apx(ox + 12, oy + 2, flY); apx(ox + 13, oy + 2, flW); apx(ox + 14, oy + 2, flO); apx(ox + 15, oy + 2, flR);
                apx(ox + 10, oy + 3, flO); apx(ox + 11, oy + 3, flY); apx(ox + 12, oy + 3, flW); apx(ox + 13, oy + 3, flY); apx(ox + 14, oy + 3, flO); apx(ox + 15, oy + 3, flR);
                apx(ox + 11, oy + 4, flR); apx(ox + 12, oy + 4, flO); apx(ox + 13, oy + 4, flY); apx(ox + 14, oy + 4, flR);
                apx(ox + 11, oy + 5, flO); apx(ox + 12, oy + 5, flR); apx(ox + 13, oy + 5, flR);
            }
            else
            {
                apx(ox + 13, oy + 0, flR); apx(ox + 14, oy + 0, flR);
                apx(ox + 12, oy + 1, flO); apx(ox + 13, oy + 1, flY); apx(ox + 14, oy + 1, flO); apx(ox + 15, oy + 1, flR);
                apx(ox + 10, oy + 2, flR); apx(ox + 11, oy + 2, flO); apx(ox + 12, oy + 2, flY); apx(ox + 13, oy + 2, flW); apx(ox + 14, oy + 2, flY); apx(ox + 15, oy + 2, flO);
                apx(ox + 10, oy + 3, flO); apx(ox + 11, oy + 3, flY); apx(ox + 12, oy + 3, flW); apx(ox + 13, oy + 3, flW); apx(ox + 14, oy + 3, flO); apx(ox + 15, oy + 3, flR);
                apx(ox + 10, oy + 4, flR); apx(ox + 11, oy + 4, flO); apx(ox + 12, oy + 4, flY); apx(ox + 13, oy + 4, flO); apx(ox + 14, oy + 4, flR);
                apx(ox + 11, oy + 5, flR); apx(ox + 12, oy + 5, flO); apx(ox + 13, oy + 5, flR);
            }
        }
        // mirror the two left-mount frames for right-wall mounting
        Color *p = (Color *)atlasImg.data;
        for (int f = 0; f < 2; f++)
            for (int j = 0; j < 18; j++)
                for (int i = 0; i < 18; i++)
                    p[(18 + j)*ATLW + 180 + f*18 + i] = p[(18 + j)*ATLW + 144 + f*18 + (17 - i)];
    }
    // hanging oil lamp body (centered 18x18, chain drawn separately) at (216,18)
    {
        const int ox = 216, oy = 18;
        const Color iron  = { 82, 86, 102, 255 };
        const Color ironH = { 132, 138, 156, 255 };
        const Color ironD = { 48, 52, 64, 255 };
        const Color glowY = { 255, 216, 110, 255 };
        const Color glowW = { 255, 236, 164, 255 };
        const Color glowO = { 240, 160, 62, 255 };
        const Color glowD = { 204, 118, 42, 255 };
        // ring + cap
        apx(ox + 8, oy + 0, ironH); apx(ox + 9, oy + 0, ironD);
        apx(ox + 8, oy + 1, iron);  apx(ox + 9, oy + 1, ironD);
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 2, iron);
        apx(ox + 6, oy + 2, ironH); apx(ox + 7, oy + 2, ironH);
        for (int x = 5; x <= 12; x++) apx(ox + x, oy + 3, iron);
        apx(ox + 5, oy + 3, ironH); apx(ox + 6, oy + 3, ironH);
        for (int x = 5; x <= 12; x++) apx(ox + x, oy + 4, ironD);
        // frame sides
        for (int y = 5; y <= 13; y++)
        {
            apx(ox + 4, oy + y, (y == 5)? ironH : iron);
            apx(ox + 5, oy + y, ironD);
            apx(ox + 12, oy + y, ironD);
            apx(ox + 13, oy + y, (y == 5)? ironH : iron);
        }
        // warm glass body
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 5, glowY);
        apx(ox + 6, oy + 6, glowO); apx(ox + 7, oy + 6, glowY); apx(ox + 8, oy + 6, glowW); apx(ox + 9, oy + 6, glowW); apx(ox + 10, oy + 6, glowY); apx(ox + 11, oy + 6, glowO);
        apx(ox + 6, oy + 7, glowO); apx(ox + 7, oy + 7, glowW); apx(ox + 8, oy + 7, glowW); apx(ox + 9, oy + 7, glowW); apx(ox + 10, oy + 7, glowY); apx(ox + 11, oy + 7, glowY);
        apx(ox + 6, oy + 8, glowY); apx(ox + 7, oy + 8, glowW); apx(ox + 8, oy + 8, glowW); apx(ox + 9, oy + 8, glowY); apx(ox + 10, oy + 8, glowY); apx(ox + 11, oy + 8, glowO);
        apx(ox + 6, oy + 9, glowY); apx(ox + 7, oy + 9, glowY); apx(ox + 8, oy + 9, glowY); apx(ox + 9, oy + 9, glowY); apx(ox + 10, oy + 9, glowY); apx(ox + 11, oy + 9, glowO);
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 10, glowY);
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 11, glowO);
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 12, glowO);
        for (int x = 7; x <= 10; x++) apx(ox + x, oy + 13, glowD);
        // base
        for (int x = 5; x <= 12; x++) apx(ox + x, oy + 14, iron);
        apx(ox + 5, oy + 14, ironH); apx(ox + 6, oy + 14, ironH);
        for (int x = 6; x <= 11; x++) apx(ox + x, oy + 15, ironD);
        apx(ox + 7, oy + 16, ironD); apx(ox + 8, oy + 16, ironD); apx(ox + 9, oy + 16, ironD); apx(ox + 10, oy + 16, ironD);
    }
    // chick frames 12x12 boxes at (48,80) and (60,80), content inset 1, outlined
    {
        const Color body  = { 254, 218, 68, 255 };
        const Color bodyH = { 255, 246, 172, 255 };
        const Color bodyD = { 228, 176, 52, 255 };
        const Color wing  = { 230, 174, 50, 255 };
        const Color wingD = { 190, 134, 36, 255 };
        const Color eye   = { 26, 20, 16, 255 };
        const Color beak  = { 246, 140, 46, 255 };
        const Color beakD = { 210, 104, 34, 255 };
        const Color leg   = { 226, 140, 46, 255 };
        const Color legD  = { 176, 100, 34, 255 };
        const Color outl  = { 48, 30, 12, 255 };
        for (int f = 0; f < 2; f++)
        {
            const int ox = (f == 0)? 48 : 60, oy = 80;
            int dy = (f == 0)? 0 : -1;
            aellipse(ox + 6, oy + 6 + dy, 3, 3, body, 0.0f);
            apx(ox + 4, oy + 4 + dy, bodyH); apx(ox + 5, oy + 4 + dy, bodyH); apx(ox + 5, oy + 5 + dy, bodyH);
            apx(ox + 4, oy + 7 + dy, bodyD); apx(ox + 5, oy + 8 + dy, bodyD); apx(ox + 6, oy + 8 + dy, bodyD);
            aellipse(ox + 8, oy + 3 + dy, 2, 2, body, 0.0f);
            apx(ox + 8, oy + 2 + dy, bodyH); apx(ox + 8, oy + 3 + dy, body);
            if (f == 0)
            {
                apx(ox + 4, oy + 5, wing); apx(ox + 4, oy + 6, wing); apx(ox + 5, oy + 6, wingD);
                apx(ox + 9, oy + 3, eye); apx(ox + 10, oy + 4, beak);
            }
            else
            {
                apx(ox + 3, oy + 3 + dy, wing); apx(ox + 3, oy + 4 + dy, wing); apx(ox + 4, oy + 4 + dy, wingD);
                apx(ox + 9, oy + 3 + dy, bodyH); apx(ox + 10, oy + 4 + dy, beak); apx(ox + 10, oy + 5 + dy, beakD);
            }
            apx(ox + 5, oy + 9, leg); apx(ox + 6, oy + 9, legD);
            apx(ox + 7, oy + 9, leg); apx(ox + 8, oy + 9, legD);
            aOutline(ox, 80, 12, 12, outl);
        }
    }
    // potion flask 9x15 at (72,80), content inset 1, outlined
    {
        const int ox = 72, oy = 80;
        const Color cork  = { 172, 120, 64, 255 };
        const Color corkD = { 136, 92, 46, 255 };
        const Color glass = { 136, 164, 196, 255 };
        const Color glassL= { 190, 214, 236, 255 };
        const Color glassD= { 100, 124, 154, 255 };
        const Color liq   = { 162, 78, 216, 255 };
        const Color liqL  = { 190, 108, 236, 255 };
        const Color liqH  = { 226, 190, 255, 255 };
        const Color liqD  = { 116, 50, 160, 255 };
        const Color outl  = { 30, 20, 42, 255 };
        arect(ox + 3, oy + 1, 3, 2, cork);
        apx(ox + 3, oy + 1, (Color){ 204, 154, 92, 255 });
        apx(ox + 5, oy + 2, corkD);
        arect(ox + 3, oy + 3, 3, 3, glass);
        apx(ox + 3, oy + 3, glassL); apx(ox + 3, oy + 4, glassL);
        apx(ox + 5, oy + 3, glassD); apx(ox + 5, oy + 4, glassD);
        aellipse(ox + 4, oy + 9, 3, 4, glass, 0.0f);
        // liquid fills the lower flask with a wavy surface
        for (int y = 7; y <= 12; y++)
            for (int x = 1; x <= 7; x++)
            {
                float dx = (float)(x - 4)/3.0f, dy = (float)(y - 9)/4.0f;
                if ((dx*dx + dy*dy) > 1.0f) continue;
                Color c = liq;
                if (y == 7) c = (((x + y) & 1) == 0)? liqL : liq;
                if ((y >= 11) || (x >= 6)) c = liqD;
                apx(ox + x, oy + y, c);
            }
        apx(ox + 2, oy + 8, liqH); apx(ox + 2, oy + 9, liqH); apx(ox + 3, oy + 7, liqL);
        apx(ox + 5, oy + 10, liqH); apx(ox + 5, oy + 11, liqL);
        apx(ox + 1, oy + 10, glassD); apx(ox + 7, oy + 10, glassD); apx(ox + 4, oy + 13, glassD);
        aOutline(72, 80, 9, 15, outl);
    }
    // wooden ladder segment 18x18 at (162,62): two rails + three rungs, tileable vertically
    {
        const int ox = 162, oy = 62;
        const Color rail  = { 150, 106, 62, 255 };
        const Color railL = { 198, 150, 92, 255 };
        const Color railD = { 104, 72, 38, 255 };
        const Color rung  = { 168, 120, 72, 255 };
        const Color rungL = { 210, 166, 108, 255 };
        const Color rungD = { 112, 78, 44, 255 };
        for (int y = 0; y < 18; y++)
        {
            apx(ox + 3, oy + y, railL);
            apx(ox + 4, oy + y, rail);
            apx(ox + 13, oy + y, rail);
            apx(ox + 14, oy + y, railD);
            if (((y * 5) % 11) == 3) { apx(ox + 4, oy + y, railD); apx(ox + 13, oy + y, railD); }
        }
        const int ry[3] = { 1, 7, 13 };
        for (int k = 0; k < 3; k++)
        {
            int y = ry[k];
            for (int x = 4; x <= 13; x++) apx(ox + x, oy + y, rungL);
            for (int x = 4; x <= 13; x++) apx(ox + x, oy + y + 1, rungD);
            apx(ox + 4, oy + y, rung); apx(ox + 13, oy + y, rung);
            apx(ox + 5, oy + y + 1, rung); apx(ox + 12, oy + y + 1, rung);
            apx(ox + 3, oy + y, railD); apx(ox + 14, oy + y + 1, railD);
        }
    }
}

static void aleaf(int ox, int oy, int x, int y, int dir, Color lt, Color md, Color dk)
{
    for (int i = 0; i < 4; i++)
    {
        int px = ox + x + ((dir > 0)? i : -i);
        apx(px, oy + y + 1, md);
        if (i == 1) { apx(px, oy + y, lt); apx(px, oy + y + 2, md); }
        if (i == 2) { apx(px, oy + y, md); apx(px, oy + y + 2, dk); }
        if (i == 3) { apx(px, oy + y + 1, dk); }
    }
}

static void genDecor(void)
{
    // hanging vines 18x18 (top anchored) at (0,62) and (18,62)
    {
        const Color dk = { 32, 94, 52, 255 };
        const Color md = { 58, 142, 68, 255 };
        const Color lt = { 106, 192, 92, 255 };
        const Color hi = { 152, 222, 118, 255 };
        { // variant 0
            const int ox = 0, oy = 62;
            for (int y = 0; y < 14; y++)
            {
                int x = 8 + (((y/4) & 1)? 1 : 0);
                apx(ox + x, oy + y, ((y % 5) == 0)? lt : md);
                apx(ox + x + 1, oy + y, dk);
            }
            for (int y = 0; y < 9; y++) { apx(ox + 5, oy + y, md); apx(ox + 6, oy + y, dk); }
            aleaf(ox, oy, 7, 2, +1, lt, md, dk);
            aleaf(ox, oy, 8, 5, -1, lt, md, dk);
            aleaf(ox, oy, 8, 8, +1, hi, md, dk);
            aleaf(ox, oy, 4, 6, -1, lt, md, dk);
            aleaf(ox, oy, 8, 11, -1, lt, md, dk);
            apx(ox + 9, oy + 13, lt); apx(ox + 9, oy + 14, md);
            apx(ox + 8, oy + 15, lt); apx(ox + 10, oy + 12, md);
            apx(ox + 6, oy + 10, dk); apx(ox + 6, oy + 11, md); apx(ox + 6, oy + 12, lt);
        }
        { // variant 1
            const int ox = 18, oy = 62;
            for (int y = 0; y < 17; y++)
            {
                int x = 9 - (((y/5) & 1)? 1 : 0);
                apx(ox + x, oy + y, ((y % 6) == 1)? lt : md);
                apx(ox + x - 1, oy + y, dk);
            }
            for (int y = 0; y < 12; y++) { apx(ox + 13, oy + y, md); apx(ox + 14, oy + y, dk); }
            aleaf(ox, oy, 8, 1, -1, lt, md, dk);
            aleaf(ox, oy, 9, 4, +1, lt, md, dk);
            aleaf(ox, oy, 8, 7, -1, hi, md, dk);
            aleaf(ox, oy, 9, 10, +1, lt, md, dk);
            aleaf(ox, oy, 8, 13, -1, lt, md, dk);
            aleaf(ox, oy, 12, 6, -1, lt, md, dk);
            apx(ox + 8, oy + 16, lt); apx(ox + 7, oy + 15, md);
        }
    }
    // floor plants 18x18 (bottom anchored): grass tuft + flower, fern, mushroom + grass
    {
        const Color gDk = { 32, 92, 50, 255 };
        const Color gMd = { 58, 140, 66, 255 };
        const Color gLt = { 102, 190, 88, 255 };
        const Color gHi = { 150, 220, 120, 255 };
        { // grass tuft at (36,62)
            const int ox = 36, oy = 62;
            static const int bx[6] = { 3, 5, 7, 9, 11, 13 };
            static const int bh[6] = { 5, 8, 4, 9, 6, 4 };
            for (int k = 0; k < 6; k++)
            {
                int x = bx[k], h = bh[k];
                for (int i = 0; i < h; i++)
                {
                    Color c = (i == h - 1)? gHi : ((i > h/2)? gLt : gMd);
                    apx(ox + x, oy + 17 - i, c);
                    if (i < h - 1) apx(ox + x + 1, oy + 17 - i, (i > h/2)? gMd : gDk);
                }
            }
            // small white flower on the right
            for (int y = 12; y <= 15; y++) apx(ox + 15, oy + y, gDk);
            apx(ox + 14, oy + 6, gHi); apx(ox + 15, oy + 5, gHi); apx(ox + 16, oy + 6, gLt);
            apx(ox + 14, oy + 8, gLt); apx(ox + 16, oy + 8, gHi); apx(ox + 15, oy + 9, gMd);
            apx(ox + 13, oy + 7, gLt); apx(ox + 17, oy + 7, gLt);
            apx(ox + 15, oy + 7, (Color){ 250, 214, 90, 255 });
            for (int x = 2; x <= 16; x++) if ((x & 1) == 0) apx(ox + x, oy + 17, gDk);
        }
        { // fern at (54,62)
            const int ox = 54, oy = 62;
            for (int y = 6; y <= 17; y++) { apx(ox + 9, oy + y, gMd); apx(ox + 10, oy + y, gDk); }
            aleaf(ox, oy, 7, 12, -1, gLt, gMd, gDk);
            aleaf(ox, oy, 11, 12, +1, gLt, gMd, gDk);
            aleaf(ox, oy, 7, 9, -1, gHi, gMd, gDk);
            aleaf(ox, oy, 11, 9, +1, gHi, gMd, gDk);
            aleaf(ox, oy, 7, 6, -1, gLt, gMd, gDk);
            aleaf(ox, oy, 11, 6, +1, gLt, gMd, gDk);
            apx(ox + 9, oy + 5, gHi); apx(ox + 10, oy + 4, gLt); apx(ox + 11, oy + 3, gMd);
            apx(ox + 8, oy + 4, gLt); apx(ox + 8, oy + 5, gMd);
            apx(ox + 8, oy + 16, gDk); apx(ox + 11, oy + 17, gDk); apx(ox + 7, oy + 17, gDk);
        }
        { // red-spotted mushroom + grass at (72,62)
            const int ox = 72, oy = 62;
            const Color capD = { 188, 64, 50, 255 };
            const Color cap  = { 228, 94, 66, 255 };
            const Color capL = { 250, 142, 108, 255 };
            const Color spot = { 254, 242, 228, 255 };
            const Color stemL= { 244, 228, 198, 255 };
            const Color stem = { 228, 212, 182, 255 };
            const Color stemD= { 186, 166, 138, 255 };
            // cap lowered so the stem is half as tall (3 texels instead of 7)
            for (int x = 7; x <= 11; x++) apx(ox + x, oy + 9, capL);
            for (int x = 5; x <= 13; x++) apx(ox + x, oy + 10, ((x <= 6) || (x >= 12))? cap : capL);
            for (int x = 4; x <= 14; x++) apx(ox + x, oy + 11, ((x <= 5) || (x >= 13))? capD : cap);
            for (int x = 3; x <= 15; x++) apx(ox + x, oy + 12, ((x <= 4) || (x >= 14))? capD : cap);
            for (int x = 2; x <= 16; x++) apx(ox + x, oy + 13, ((x & 1) == 0)? capD : (Color){ 150, 52, 42, 255 });
            // spots
            apx(ox + 7, oy + 10, spot); apx(ox + 8, oy + 10, spot); apx(ox + 10, oy + 11, spot);
            apx(ox + 11, oy + 11, spot); apx(ox + 6, oy + 12, spot); apx(ox + 13, oy + 12, spot);
            apx(ox + 4, oy + 11, capL); apx(ox + 5, oy + 12, spot);
            // short stem (rows 14..16 = 3 texels)
            for (int y = 14; y <= 16; y++)
            {
                apx(ox + 8, oy + y, stemL);
                apx(ox + 9, oy + y, stem);
                apx(ox + 10, oy + y, stem);
                apx(ox + 11, oy + y, stemD);
            }
            apx(ox + 7, oy + 15, stemD); apx(ox + 12, oy + 15, stemD);
            // grass + tiny flower
            for (int i = 0; i < 3; i++) { apx(ox + 3, oy + 16 - i, (i == 2)? gLt : gMd); apx(ox + 4, oy + 16 - i, gDk); }
            for (int i = 0; i < 3; i++) { apx(ox + 15, oy + 16 - i, (i == 2)? gHi : gMd); apx(ox + 16, oy + 16 - i, gDk); }
            apx(ox + 13, oy + 14, gHi); apx(ox + 12, oy + 15, gHi); apx(ox + 14, oy + 15, gLt);
            apx(ox + 13, oy + 16, gLt); apx(ox + 13, oy + 15, (Color){ 250, 214, 90, 255 });
            for (int x = 2; x <= 16; x++) if ((x & 1) == 0) apx(ox + x, oy + 17, gDk);
        }
    }
    // campsite campfire spots: two 18x18 frames at (126,62) and (144,62) (stone ring, crossed
    // logs, glowing coals, two flame shapes; bottom anchored)
    {
        const Color stoneL = { 172, 176, 190, 255 };
        const Color stone  = { 126, 130, 144, 255 };
        const Color stoneD = { 82, 86, 100, 255 };
        const Color wood   = { 144, 100, 56, 255 };
        const Color woodL  = { 188, 140, 84, 255 };
        const Color woodD  = { 104, 70, 36, 255 };
        const Color coalD  = { 118, 46, 26, 255 };
        const Color coal   = { 214, 92, 34, 255 };
        const Color ember  = { 255, 150, 44, 255 };
        const Color flO    = { 255, 146, 38, 255 };
        const Color flR    = { 236, 96, 28, 255 };
        const Color flY    = { 255, 192, 72, 255 };
        const Color flW    = { 255, 226, 134, 255 };
        for (int f = 0; f < 2; f++)
        {
            const int ox = 126 + f*18, oy = 62;
            // stone ring
            arect(ox + 1, oy + 15, 3, 2, stone);
            apx(ox + 1, oy + 15, stoneL); apx(ox + 2, oy + 16, stoneD);
            arect(ox + 4, oy + 16, 4, 1, stone);
            apx(ox + 4, oy + 16, stoneL);
            arect(ox + 10, oy + 16, 4, 1, stone);
            apx(ox + 10, oy + 16, stoneL);
            arect(ox + 14, oy + 15, 3, 2, stone);
            apx(ox + 15, oy + 15, stoneL); apx(ox + 14, oy + 16, stoneD);
            apx(ox + 0, oy + 16, stoneD); apx(ox + 17, oy + 16, stoneD);
            // crossed logs
            for (int i = 0; i < 7; i++)
            {
                apx(ox + 4 + i, oy + 14 - i/2, wood);
                apx(ox + 4 + i, oy + 15 - i/2, woodD);
                apx(ox + 13 - i, oy + 14 - i/2, wood);
                apx(ox + 13 - i, oy + 15 - i/2, woodD);
            }
            apx(ox + 4, oy + 14, woodL); apx(ox + 13, oy + 14, woodL);
            apx(ox + 8, oy + 11, woodD); apx(ox + 9, oy + 11, woodD);
            // coals
            arect(ox + 6, oy + 12, 5, 2, coalD);
            apx(ox + 7, oy + 12, coal); apx(ox + 8, oy + 12, ember);
            apx(ox + 9, oy + 12, coal); apx(ox + 10, oy + 12, coalD);
            apx(ox + 8, oy + 13, coal); apx(ox + 9, oy + 13, ember);
            apx(ox + 7, oy + 13, coalD); apx(ox + 10, oy + 13, coalD);
            // flame (two shapes)
            if (f == 0)
            {
                apx(ox + 8, oy + 2, flR); apx(ox + 9, oy + 2, flR);
                apx(ox + 7, oy + 3, flO); apx(ox + 8, oy + 3, flY); apx(ox + 9, oy + 3, flO); apx(ox + 10, oy + 3, flR);
                apx(ox + 6, oy + 4, flR); apx(ox + 7, oy + 4, flO); apx(ox + 8, oy + 4, flY); apx(ox + 9, oy + 4, flW); apx(ox + 10, oy + 4, flY); apx(ox + 11, oy + 4, flO);
                apx(ox + 6, oy + 5, flO); apx(ox + 7, oy + 5, flY); apx(ox + 8, oy + 5, flW); apx(ox + 9, oy + 5, flY); apx(ox + 10, oy + 5, flO); apx(ox + 11, oy + 5, flR);
                apx(ox + 6, oy + 6, flR); apx(ox + 7, oy + 6, flO); apx(ox + 8, oy + 6, flW); apx(ox + 9, oy + 6, flY); apx(ox + 10, oy + 6, flO); apx(ox + 11, oy + 6, flO);
                apx(ox + 5, oy + 7, flR); apx(ox + 6, oy + 7, flO); apx(ox + 7, oy + 7, flY); apx(ox + 8, oy + 7, flW); apx(ox + 9, oy + 7, flY); apx(ox + 10, oy + 7, flY); apx(ox + 11, oy + 7, flO); apx(ox + 12, oy + 7, flR);
                apx(ox + 5, oy + 8, flR); apx(ox + 6, oy + 8, flO); apx(ox + 7, oy + 8, flY); apx(ox + 8, oy + 8, flW); apx(ox + 9, oy + 8, flW); apx(ox + 10, oy + 8, flY); apx(ox + 11, oy + 8, flO); apx(ox + 12, oy + 8, flR);
                apx(ox + 6, oy + 9, flR); apx(ox + 7, oy + 9, flO); apx(ox + 8, oy + 9, flY); apx(ox + 9, oy + 9, flY); apx(ox + 10, oy + 9, flO); apx(ox + 11, oy + 9, flR);
                apx(ox + 6, oy + 10, flR); apx(ox + 7, oy + 10, flO); apx(ox + 8, oy + 10, flO); apx(ox + 9, oy + 10, flO); apx(ox + 10, oy + 10, flO); apx(ox + 11, oy + 10, flR);
                apx(ox + 7, oy + 11, flR); apx(ox + 8, oy + 11, flR); apx(ox + 9, oy + 11, flR); apx(ox + 10, oy + 11, flR);
                apx(ox + 10, oy + 1, ember);
            }
            else
            {
                apx(ox + 9, oy + 1, flR); apx(ox + 10, oy + 2, flR);
                apx(ox + 8, oy + 3, flO); apx(ox + 9, oy + 3, flY); apx(ox + 10, oy + 3, flO); apx(ox + 11, oy + 3, flR);
                apx(ox + 6, oy + 4, flR); apx(ox + 7, oy + 4, flO); apx(ox + 8, oy + 4, flY); apx(ox + 9, oy + 4, flW); apx(ox + 10, oy + 4, flY); apx(ox + 11, oy + 4, flO);
                apx(ox + 6, oy + 5, flO); apx(ox + 7, oy + 5, flO); apx(ox + 8, oy + 5, flY); apx(ox + 9, oy + 5, flW); apx(ox + 10, oy + 5, flY); apx(ox + 11, oy + 5, flO); apx(ox + 12, oy + 5, flR);
                apx(ox + 6, oy + 6, flR); apx(ox + 7, oy + 6, flO); apx(ox + 8, oy + 6, flY); apx(ox + 9, oy + 6, flW); apx(ox + 10, oy + 6, flW); apx(ox + 11, oy + 6, flO); apx(ox + 12, oy + 6, flR);
                apx(ox + 5, oy + 7, flR); apx(ox + 6, oy + 7, flO); apx(ox + 7, oy + 7, flY); apx(ox + 8, oy + 7, flW); apx(ox + 9, oy + 7, flW); apx(ox + 10, oy + 7, flY); apx(ox + 11, oy + 7, flO); apx(ox + 12, oy + 7, flR);
                apx(ox + 5, oy + 8, flR); apx(ox + 6, oy + 8, flO); apx(ox + 7, oy + 8, flY); apx(ox + 8, oy + 8, flW); apx(ox + 9, oy + 8, flY); apx(ox + 10, oy + 8, flY); apx(ox + 11, oy + 8, flO); apx(ox + 12, oy + 8, flR);
                apx(ox + 6, oy + 9, flR); apx(ox + 7, oy + 9, flO); apx(ox + 8, oy + 9, flY); apx(ox + 9, oy + 9, flO); apx(ox + 10, oy + 9, flO); apx(ox + 11, oy + 9, flR);
                apx(ox + 6, oy + 10, flR); apx(ox + 7, oy + 10, flO); apx(ox + 8, oy + 10, flO); apx(ox + 9, oy + 10, flR); apx(ox + 10, oy + 10, flR); apx(ox + 11, oy + 10, flR);
                apx(ox + 7, oy + 11, flR); apx(ox + 8, oy + 11, flR); apx(ox + 9, oy + 11, flR); apx(ox + 10, oy + 11, flR);
                apx(ox + 6, oy + 2, ember); apx(ox + 12, oy + 1, flO);
            }
        }
    }
    // moss strips 18x6 at (90,62) and (108,62)
    {
        const Color dk = { 30, 88, 48, 255 };
        const Color md = { 56, 138, 66, 255 };
        const Color lt = { 102, 190, 88, 255 };
        const Color hi = { 152, 222, 120, 255 };
        const int offs[2] = { 90, 108 };
        static const int dripA[8] = { 1, 2, 5, 7, 8, 12, 13, 16 };
        static const int dripB[9] = { 0, 3, 4, 6, 9, 10, 12, 15, 17 };
        for (int v = 0; v < 2; v++)
        {
            const int ox = offs[v], oy = 62;
            for (int x = 0; x < 18; x++)
            {
                apx(ox + x, oy + 0, ((x % 3) == 0)? lt : md);
                apx(ox + x, oy + 1, ((x % 4) == 0)? dk : (((x % 7) == 2)? lt : md));
            }
            int n = (v == 0)? 8 : 9;
            for (int i = 0; i < n; i++)
            {
                int x = (v == 0)? dripA[i] : dripB[i];
                apx(ox + x, oy + 2, ((i & 1) == 0)? md : lt);
                if ((i & 1) == 1) apx(ox + x, oy + 3, md);
                if ((i % 3) == 0) apx(ox + x, oy + 4, dk);
                if (i == 2) { apx(ox + x, oy + 4, md); apx(ox + x, oy + 5, dk); }
            }
            if (v == 0) { apx(ox + 4, oy + 1, hi); apx(ox + 11, oy + 0, hi); }
            else { apx(ox + 14, oy + 1, hi); apx(ox + 7, oy + 0, hi); }
        }
    }
    // skeletons 24x15 boxes at (0,80) and (24,80), content inset 1, outlined
    {
        const Color bone  = { 228, 222, 204, 255 };
        const Color boneL = { 250, 246, 232, 255 };
        const Color boneD = { 172, 166, 148, 255 };
        const Color bone2 = { 132, 126, 110, 255 };
        const Color sock  = { 30, 28, 32, 255 };
        const Color outl  = { 26, 24, 22, 255 };
        { // variant 0: skull right, spine + ribcage to the left
            const int ox = 0, oy = 80;
            for (int x = 15; x <= 19; x++) apx(ox + x, oy + 3, boneL);
            for (int x = 14; x <= 20; x++) apx(ox + x, oy + 4, bone);
            apx(ox + 14, oy + 4, boneL); apx(ox + 15, oy + 4, boneL); apx(ox + 20, oy + 4, boneD);
            for (int x = 13; x <= 21; x++) apx(ox + x, oy + 5, bone);
            for (int x = 13; x <= 21; x++) apx(ox + x, oy + 6, bone);
            apx(ox + 13, oy + 5, boneL); apx(ox + 21, oy + 5, boneD); apx(ox + 21, oy + 6, boneD);
            // eye socket (2 rows) + nasal + jaw
            apx(ox + 16, oy + 5, sock); apx(ox + 17, oy + 5, sock); apx(ox + 18, oy + 5, sock);
            apx(ox + 16, oy + 6, sock); apx(ox + 17, oy + 6, sock); apx(ox + 18, oy + 6, sock);
            apx(ox + 17, oy + 5, bone2); apx(ox + 17, oy + 6, bone2);
            for (int x = 14; x <= 20; x++) apx(ox + x, oy + 7, bone);
            apx(ox + 14, oy + 7, boneD); apx(ox + 19, oy + 7, sock); apx(ox + 20, oy + 7, sock);
            for (int x = 15; x <= 21; x++) apx(ox + x, oy + 8, bone);
            apx(ox + 16, oy + 8, boneD); apx(ox + 19, oy + 8, boneD); apx(ox + 21, oy + 8, bone2);
            for (int x = 15; x <= 20; x++) apx(ox + x, oy + 9, ((x & 1) == 0)? bone : boneD);
            apx(ox + 16, oy + 9, sock); apx(ox + 18, oy + 9, sock);
            apx(ox + 15, oy + 9, boneD); apx(ox + 20, oy + 9, bone2);
            // spine
            for (int x = 3; x <= 13; x++) apx(ox + x, oy + 10, ((x & 1) == 0)? bone : boneD);
            apx(ox + 3, oy + 10, boneL); apx(ox + 13, oy + 10, boneD);
            // ribs
            for (int k = 0; k < 4; k++)
            {
                int x0 = 4 + k*2;
                apx(ox + x0, oy + 9, bone);
                apx(ox + x0, oy + 8, bone);
                apx(ox + x0 + 1, oy + 7, bone);
                apx(ox + x0 + 1, oy + 6, boneD);
                apx(ox + x0, oy + 8, boneD);
                apx(ox + x0 + 1, oy + 8, bone);
            }
            // arm + leg bones
            apx(ox + 1, oy + 12, boneL); apx(ox + 2, oy + 12, bone); apx(ox + 3, oy + 11, bone); apx(ox + 3, oy + 11, boneD);
            apx(ox + 4, oy + 11, boneD); apx(ox + 2, oy + 13, bone2);
            apx(ox + 8, oy + 12, bone); apx(ox + 9, oy + 12, boneD); apx(ox + 10, oy + 13, bone); apx(ox + 11, oy + 13, boneD);
            apx(ox + 12, oy + 13, bone2); apx(ox + 7, oy + 13, boneD);
            aOutline(0, 80, 24, 15, outl);
        }
        { // variant 1: skull left, crossed bones right
            const int ox = 24, oy = 80;
            for (int x = 5; x <= 9; x++) apx(ox + x, oy + 3, boneL);
            for (int x = 4; x <= 10; x++) apx(ox + x, oy + 4, bone);
            apx(ox + 4, oy + 4, boneD); apx(ox + 8, oy + 4, boneL); apx(ox + 9, oy + 4, boneL); apx(ox + 10, oy + 4, boneD);
            for (int x = 3; x <= 11; x++) apx(ox + x, oy + 5, bone);
            for (int x = 3; x <= 11; x++) apx(ox + x, oy + 6, bone);
            apx(ox + 3, oy + 5, boneD); apx(ox + 3, oy + 6, boneD); apx(ox + 11, oy + 5, boneL);
            apx(ox + 5, oy + 5, sock); apx(ox + 6, oy + 5, sock); apx(ox + 7, oy + 5, sock);
            apx(ox + 5, oy + 6, sock); apx(ox + 6, oy + 6, sock); apx(ox + 7, oy + 6, sock);
            apx(ox + 6, oy + 5, bone2); apx(ox + 6, oy + 6, bone2);
            for (int x = 4; x <= 10; x++) apx(ox + x, oy + 7, bone);
            apx(ox + 4, oy + 7, sock); apx(ox + 5, oy + 7, sock); apx(ox + 10, oy + 7, boneD);
            for (int x = 4; x <= 11; x++) apx(ox + x, oy + 8, bone);
            apx(ox + 5, oy + 8, boneD); apx(ox + 8, oy + 8, boneD); apx(ox + 11, oy + 8, bone2);
            for (int x = 5; x <= 10; x++) apx(ox + x, oy + 9, ((x & 1) == 0)? bone : boneD);
            apx(ox + 6, oy + 9, sock); apx(ox + 8, oy + 9, sock);
            // crossed long bones
            for (int i = 0; i < 10; i++)
            {
                int xx = 12 + i;
                int y1 = 12 - (i*9)/10;
                apx(ox + xx, oy + y1, bone);
                apx(ox + xx, oy + y1 - 1, boneD);
                int y2 = 4 + (i*9)/10;
                apx(ox + xx, oy + y2, boneL);
                apx(ox + xx, oy + y2 + 1, boneD);
            }
            // knobby bone ends
            apx(ox + 11, oy + 12, boneL); apx(ox + 11, oy + 13, bone); apx(ox + 12, oy + 13, boneD);
            apx(ox + 21, oy + 2, bone); apx(ox + 21, oy + 3, boneL); apx(ox + 22, oy + 3, boneD);
            apx(ox + 11, oy + 3, boneL); apx(ox + 11, oy + 4, bone); apx(ox + 12, oy + 4, boneD);
            apx(ox + 21, oy + 12, bone); apx(ox + 22, oy + 12, boneD); apx(ox + 21, oy + 13, boneD);
            // small cracks
            apx(ox + 15, oy + 9, bone2); apx(ox + 18, oy + 4, bone2);
            aOutline(24, 80, 24, 15, outl);
        }
    }
    // treasure chests 18x15 boxes at (90,68) and (108,68), content inset 1, outlined
    {
        const Color wood  = { 156, 106, 58, 255 };
        const Color woodL = { 200, 150, 84, 255 };
        const Color woodH = { 228, 184, 112, 255 };
        const Color woodD = { 108, 70, 36, 255 };
        const Color woodDD= { 76, 48, 26, 255 };
        const Color iron  = { 84, 86, 100, 255 };
        const Color ironL = { 124, 128, 146, 255 };
        const Color ironD = { 48, 52, 64, 255 };
        const Color gold  = { 246, 206, 94, 255 };
        const Color goldL = { 255, 238, 164, 255 };
        const Color goldD = { 190, 146, 54, 255 };
        const Color dark  = { 24, 20, 22, 255 };
        const Color outl  = { 30, 22, 16, 255 };
        { // variant 0: closed
            const int ox = 90, oy = 68;
            for (int x = 4; x <= 12; x++) apx(ox + x, oy + 2, woodL);
            for (int x = 5; x <= 8; x++) apx(ox + x, oy + 2, woodH);
            for (int x = 3; x <= 13; x++) apx(ox + x, oy + 3, woodL);
            for (int x = 4; x <= 7; x++) apx(ox + x, oy + 3, woodH);
            for (int x = 2; x <= 14; x++) apx(ox + x, oy + 4, wood);
            for (int x = 2; x <= 14; x++) apx(ox + x, oy + 5, wood);
            for (int x = 1; x <= 15; x++) apx(ox + x, oy + 6, woodDD);
            for (int y = 7; y <= 11; y++)
                for (int x = 1; x <= 15; x++)
                    apx(ox + x, oy + y, ((y == 10) && ((x % 3) == 0))? woodD : wood);
            for (int x = 2; x <= 14; x++) apx(ox + x, oy + 12, woodD);
            for (int x = 3; x <= 13; x++) apx(ox + x, oy + 13, woodDD);
            // lid + body iron bands with highlights and rivets
            for (int y = 3; y <= 5; y++) { apx(ox + 4, oy + y, ironL); apx(ox + 5, oy + y, iron); apx(ox + 11, oy + y, iron); apx(ox + 12, oy + y, ironD); }
            for (int y = 7; y <= 11; y++) { apx(ox + 2, oy + y, (y < 9)? ironL : iron); apx(ox + 3, oy + y, ironD); apx(ox + 13, oy + y, iron); apx(ox + 14, oy + y, ironD); }
            apx(ox + 4, oy + 3, ironL); apx(ox + 11, oy + 3, ironL);
            apx(ox + 2, oy + 8, ironL); apx(ox + 13, oy + 8, ironL);
            // gold lock plate
            apx(ox + 8, oy + 6, goldL); apx(ox + 9, oy + 6, gold); apx(ox + 10, oy + 6, goldD);
            apx(ox + 8, oy + 7, gold);  apx(ox + 9, oy + 7, goldL); apx(ox + 10, oy + 7, gold);
            apx(ox + 8, oy + 8, goldD); apx(ox + 9, oy + 8, dark); apx(ox + 10, oy + 8, goldD);
            apx(ox + 9, oy + 9, gold); apx(ox + 8, oy + 9, goldD); apx(ox + 10, oy + 9, goldD);
            aOutline(90, 68, 18, 15, outl);
        }
        { // variant 1: open, gold glinting inside
            const int ox = 108, oy = 68;
            for (int x = 4; x <= 12; x++) apx(ox + x, oy + 1, woodL);
            for (int x = 5; x <= 8; x++) apx(ox + x, oy + 1, woodH);
            apx(ox + 3, oy + 2, woodD); apx(ox + 4, oy + 2, woodD);
            apx(ox + 3, oy + 3, wood); apx(ox + 4, oy + 3, woodD);
            for (int x = 5; x <= 12; x++) { apx(ox + x, oy + 2, dark); apx(ox + x, oy + 3, dark); }
            apx(ox + 13, oy + 2, woodD); apx(ox + 14, oy + 2, woodD);
            apx(ox + 13, oy + 3, woodD); apx(ox + 14, oy + 3, wood);
            // heaped gold inside
            apx(ox + 6, oy + 2, gold); apx(ox + 7, oy + 2, goldL); apx(ox + 10, oy + 2, gold);
            apx(ox + 5, oy + 3, goldL); apx(ox + 6, oy + 3, gold); apx(ox + 9, oy + 3, goldL);
            apx(ox + 10, oy + 3, gold); apx(ox + 11, oy + 3, goldD);
            for (int x = 1; x <= 15; x++) apx(ox + x, oy + 4, woodDD);
            apx(ox + 6, oy + 4, goldL); apx(ox + 7, oy + 4, gold); apx(ox + 9, oy + 4, goldL); apx(ox + 10, oy + 4, gold);
            for (int y = 5; y <= 11; y++)
                for (int x = 1; x <= 15; x++)
                    apx(ox + x, oy + y, ((y == 9) && ((x % 3) == 0))? woodD : wood);
            for (int x = 2; x <= 14; x++) apx(ox + x, oy + 12, woodD);
            for (int x = 3; x <= 13; x++) apx(ox + x, oy + 13, woodDD);
            for (int y = 5; y <= 11; y++) { apx(ox + 2, oy + y, (y < 8)? ironL : iron); apx(ox + 3, oy + y, ironD); apx(ox + 13, oy + y, iron); apx(ox + 14, oy + y, ironD); }
            apx(ox + 2, oy + 7, ironL); apx(ox + 13, oy + 7, ironL);
            apx(ox + 8, oy + 5, goldL); apx(ox + 9, oy + 5, gold); apx(ox + 10, oy + 5, goldD);
            apx(ox + 8, oy + 6, gold);  apx(ox + 9, oy + 6, goldL); apx(ox + 10, oy + 6, gold);
            apx(ox + 8, oy + 7, goldD); apx(ox + 9, oy + 7, dark); apx(ox + 10, oy + 7, goldD);
            apx(ox + 9, oy + 8, gold); apx(ox + 8, oy + 8, goldD); apx(ox + 10, oy + 8, goldD);
            aOutline(108, 68, 18, 15, outl);
        }
    }
}

static void buildAtlas(void)
{
    atlasImg = GenImageColor(ATLW, ATLH, BLANK);
    genTiles();
    genDecor();
    {
        const Color plOut = { 26, 20, 18, 255 };
        for (int f = 0; f < 6; f++)
        {
            genPlayerFrame(1 + f*20, 37, f);
            aOutline(f*20, 36, 20, 26, plOut);
        }
        Color *p = (Color *)atlasImg.data;
        for (int f = 0; f < 6; f++)
        {
            int sx = f*20, dx = (6 + f)*20;
            for (int j = 0; j < 26; j++)
                for (int i = 0; i < 20; i++)
                    p[(36 + j)*ATLW + dx + i] = p[(36 + j)*ATLW + sx + (19 - i)];
        }
        // gameplay-only hero poses in the free block at x=180..239, y=62..87:
        // (180,62) and (200,62) = standing idle exhale/inhale (no shovel),
        // (220,62) = alternate hand-over-hand climb frame; mirrored at draw time
        genPlayerIdleFrame(181, 63, 0); aOutline(180, 62, 20, 26, plOut);
        genPlayerIdleFrame(201, 63, 1); aOutline(200, 62, 20, 26, plOut);
        genPlayerClimbAlt(221, 63);     aOutline(220, 62, 20, 26, plOut);
        // title hero idle postures in the free band at y=98 (0..5 right-facing, 6..11
        // mirrored left-facing copies used on the title screen)
        for (int f = 0; f < 6; f++)
        {
            genIdleFrame(1 + f*20, 99, f);
            aOutline(f*20, 98, 20, 26, plOut);
        }
        for (int f = 0; f < 6; f++)
        {
            int sx = f*20, dx = (6 + f)*20;
            for (int j = 0; j < 26; j++)
                for (int i = 0; i < 20; i++)
                    p[(98 + j)*ATLW + dx + i] = p[(98 + j)*ATLW + sx + (19 - i)];
        }
    }
    atlas = LoadTextureFromImage(atlasImg);
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);
    UnloadImage(atlasImg);
}

/* atlas source rectangles */
static const Rectangle rcRockFill[4] = { { 18, 18, 18, 18 }, { 36, 18, 18, 18 },
                                         { 54, 18, 18, 18 }, { 72, 18, 18, 18 } };
static inline Rectangle rcRockEdge(int mask, int variant)
{
    int idx = (mask - 1)*ROCK_EDGE_VARIANTS + variant;
    return (Rectangle){ (float)((idx % 10)*ROCK_TW), (float)(ROCK_EDGE_Y + (idx/10)*ROCK_TW),
                        (float)ROCK_TW, (float)ROCK_TW };
}
static const Rectangle rcPlat   = { 90, 18, 18, 18 };
static const Rectangle rcRope   = { 108, 18, 18, 18 };
static const Rectangle rcLadder = { 162, 62, 18, 18 };
static const Rectangle rcPot    = { 126, 18, 18, 18 };
static const Rectangle rcCamp[2] = { { 126, 62, 18, 18 }, { 144, 62, 18, 18 } };
static const Rectangle rcWallTorch[4] = { { 144, 18, 18, 18 }, { 162, 18, 18, 18 },
                                          { 180, 18, 18, 18 }, { 198, 18, 18, 18 } };
static const Rectangle rcLamp = { 216, 18, 18, 18 };
static const Rectangle rcVine[2]  = { { 0, 62, 18, 18 }, { 18, 62, 18, 18 } };
static const Rectangle rcGrass[3] = { { 36, 62, 18, 18 }, { 54, 62, 18, 18 }, { 72, 62, 18, 18 } };
static const Rectangle rcMoss[2]  = { { 90, 62, 18, 6 }, { 108, 62, 18, 6 } };
static const Rectangle rcSkel[2]  = { { 0, 80, 24, 15 }, { 24, 80, 24, 15 } };
static const Rectangle rcChest[2] = { { 90, 68, 18, 15 }, { 108, 68, 18, 15 } };
static const Rectangle rcChick[2] = { { 48, 80, 12, 12 }, { 60, 80, 12, 12 } };
static const Rectangle rcPotion = { 72, 80, 9, 15 };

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

static void validateTemplates(void)
{
    for (int ti = 0; ti < 8; ti++)
        for (int r = 0; r < ROOM_H; r++)
        {
            int len = (int)strlen(TPL[ti][r]);
            if (len != ROOM_W)
                TraceLog(LOG_WARNING, "CAVE template %d row %d len=%d expected=%d", ti, r, len, ROOM_W);
        }
}

/* ------------------------------------------------------------------------------------------
 * Level state and Spelunky-style generation
 * ---------------------------------------------------------------------------------------- */

typedef struct { int a, b; unsigned char exitA, exitB; } Edge;
typedef struct { float cx, cy, ax, ay, wx, wy, phase, radius, chain; int facing; unsigned char type; } Torch;
enum { LIGHT_TORCH = 0, LIGHT_LAMP = 1, LIGHT_FIRE = 2 };
typedef struct { float x, y; unsigned char type, variant; } Deco;
enum { DECO_VINE = 0, DECO_GRASS, DECO_SKEL, DECO_CHEST };
typedef struct { float x, y0, landY, fallT, period, phase; } Drip;
typedef struct { float x, y; unsigned char taken; } Pickup;
typedef struct { float x, y, vx; float life; int dir; unsigned char active; } Bullet;
typedef struct { float x, y, vx, vy, age, life; Color col; } Fx;
typedef struct { int left, right, up, down, jumpPressed, jumpHeld, shootHeld, nextPressed, backPressed; float analogX; } CaveInput;

static unsigned char tiles[LEVEL_H][LEVEL_W];
static unsigned char usedCells[LEVEL_H][LEVEL_W];
static Edge edges[EDGE_N];
static int uf[ROOM_N];

static unsigned int lf;
static unsigned int lseed;
static unsigned int bootSeed;
static int levelNo = 1;

static float plX, plY, plVx, plVy;
static int grounded = 1;
static int onRope = 0;
static int ropeGrabLock = 0;
static int ropeCol = 0;
static float ropeCenterX, ropeTopY, ropeBotY;
static int face = 1;
static int jumpCut = 0;
static float animDist, animT;
static float ropeAnim;
static int ropeClimb;
static float runDustAcc;
static int camInit;
static float shootCooldown, shootFlash;

static Torch torches[TORCH_MAX];
static int torchN;
static Deco decos[DECO_MAX];
static int decoN;
static Drip drips[DRIP_MAX];
static int dripN;

static Pickup chicks[CHICK_MAX];
static int chickN, chicksTotal, chicksGot;
static Pickup potions[POTION_MAX];
static int potionN, potionsGot;
static int potsBroken;
static Bullet bullets[BULLET_MAX];
static Fx fx[FX_MAX];
static int fxN;
static unsigned int fxSeed = 1u;
static int levelComplete;
static float completeT;
static float levelMsgT;

static int hudTitleId = -1;
static int hudTitleShId = -1;
static int hudSubId = -1;
static int hudSubShId = -1;

enum { GS_TITLE = 0, GS_HIGHSCORE, GS_CREDITS, GS_OPTIONS, GS_PLAY };
static int gameState = GS_TITLE;
static int musicEnabled = 0, sfxEnabled = 0;   // sound off by default; OPTIONS toggles
static int runScore = 0, highScore = 0, highCave = 0;

static Sound sJump = { 0 };
static Sound sCoin = { 0 };
static Sound sThunder = { 0 };
static Music bgm = { 0 };
static int jumpOk = 0, coinOk = 0, musicOk = 0, thunderOk = 0;

#if defined(CAVE_PLAYOS)
/* wall-clock 60-frame rate for the HUD: raylib's GetFPS() averages a 30-sample
 * ring that reads 57-58 on a steady 60 Hz PlayOS frame loop */
static float playos_hud_fps = 60.0f;
#endif

static unsigned int rnd32(void)
{
    lf ^= lf << 13;
    lf ^= lf >> 17;
    lf ^= lf << 5;
    return lf;
}

static float frnd(void)
{
    return (float)(rnd32() & 0xFFFFFFu)/16777216.0f;
}

static unsigned char tileAt(int c, int r)
{
    if ((c < 0) || (c >= LEVEL_W) || (r < 0) || (r >= LEVEL_H)) return T_ROCK;
    return tiles[r][c];
}

static void fxSpawn(float x, float y, float vx, float vy, float life, Color col)
{
    if (fxN >= FX_MAX) return;
    Fx *p = &fx[fxN++];
    p->x = x; p->y = y; p->vx = vx; p->vy = vy;
    p->age = 0.0f; p->life = life; p->col = col;
}

static void spawnChick(int gc, int gr)
{
    if (chickN >= CHICK_MAX) return;
    Pickup *p = &chicks[chickN++];
    p->x = (float)gc*TILE + TILE*0.5f;
    p->y = (float)(gr + 1)*TILE;
    p->taken = 0;
}

static void spawnPotion(float x, float y)
{
    if (potionN >= POTION_MAX) return;
    Pickup *p = &potions[potionN++];
    p->x = x; p->y = y; p->taken = 0;
}

static void spawnPotionCell(int gc, int gr)
{
    spawnPotion((float)gc*TILE + TILE*0.5f, (float)(gr + 1)*TILE);
}

static int ufFind(int x)
{
    while (uf[x] != x) { uf[x] = uf[uf[x]]; x = uf[x]; }
    return x;
}

static void applyTemplate(int rx, int ry, int ti)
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

static void buildEdges(void)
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

static void breakPot(int c, int r)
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

static void addDeco(int gc, int gr, int type, int variant)
{
    if (decoN >= DECO_MAX) return;
    Deco *d = &decos[decoN++];
    d->x = (float)gc*TILE;
    d->y = (float)gr*TILE;
    d->type = (unsigned char)type;
    d->variant = (unsigned char)variant;
}

static void addLight(int gc, int gr, int type, int facing)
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

static void caveGenerate(unsigned int seed)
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

static void nextLevel(void)
{
    levelNo++;
    unsigned int s = hash32(lseed ^ (0x9E3779B9u*(unsigned int)levelNo) ^ 0x5BD1E995u);
    if (s == 0u) s = 1u;
    caveGenerate(s);
    TraceLog(LOG_INFO, "CAVE next level=%d seed=%08x chicks=%d potions=%d", levelNo, s, chicksTotal, potionN);
}

/* ------------------------------------------------------------------------------------------
 * Player physics, rope, shooting, pickups
 * ---------------------------------------------------------------------------------------- */

static void moveX(float dx)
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

static void moveY(float dy)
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

static int climbKind;      // 0 = rope, 1 = ladder
static int climbTopRow;    // top tile row of the current climbable run

static int findRopeOverlap(void)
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

static void spawnBullet(void)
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
static int bulletsActiveCount(void)
{
    int n = 0;
    for (int i = 0; i < BULLET_MAX; i++) if (bullets[i].active) n++;
    return n;
}
#endif

static void updateBullets(float dt)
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

static void breakPotsTouchingPlayer(void)
{
    int c0 = (int)floorf((plX - PHW + 0.5f)/TILE);
    int c1 = (int)floorf((plX + PHW - 0.5f)/TILE);
    int r0 = (int)floorf((plY - PH + 0.5f)/TILE);
    int r1 = (int)floorf((plY - 0.5f)/TILE);
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++)
            if (tileAt(c, r) == T_POT) breakPot(c, r);
}

static void collectPickups(void)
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
        if (coinOk && sfxEnabled) PlaySound(sCoin);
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
        if (coinOk && sfxEnabled) PlaySound(sCoin);
        for (int k = 0; k < 5; k++)
        {
            float a = 6.2831853f*(float)k/5.0f + 0.9f;
            fxSpawn(p->x, p->y - 5.0f, 40.0f*cosf(a), 40.0f*sinf(a) - 12.0f, 0.32f,
                    (k & 1)? (Color){ 224, 170, 255, 240 } : (Color){ 160, 86, 216, 240 });
        }
        TraceLog(LOG_INFO, "CAVE potion %d x=%.0f y=%.0f", potionsGot, p->x, p->y);
    }
}

static void updateFx(float dt)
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

static void applyAudioSettings(void)
{
    if (musicOk)
    {
        SetMusicVolume(bgm, musicEnabled? 0.5f : 0.0f);
        if (musicEnabled) PlayMusicStream(bgm);
        else StopMusicStream(bgm);
    }
    if (jumpOk) SetSoundVolume(sJump, sfxEnabled? 0.55f : 0.0f);
    if (coinOk) SetSoundVolume(sCoin, sfxEnabled? 0.65f : 0.0f);
    if (thunderOk) SetSoundVolume(sThunder, sfxEnabled? 0.80f : 0.0f);
}

static void loadHighScore(void)
{
#if !defined(CAVE_TEST)
#if defined(CAVE_VITA)
    char path[128];
    vita_save_path(path, (int)sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f != NULL)
    {
        int v[2] = { 0, 0 };
        if (fread(v, sizeof(int), 2, f) == 2)
        {
            if (v[0] > highScore) highScore = v[0];
            if ((v[1] > highCave) && (v[1] < 1000)) highCave = v[1];
        }
        fclose(f);
        TraceLog(LOG_INFO, "CAVE highscore loaded score=%d cave=%d path=%s", highScore, highCave, path);
    }
#elif defined(CAVE_PLAYOS)
    char path[512];
    cave_playos_save_path(path, (int)sizeof(path));
    if (path[0] != '\0')
    {
        FILE *f = fopen(path, "rb");
        if (f != NULL)
        {
            int v[2] = { 0, 0 };
            if (fread(v, sizeof(int), 2, f) == 2)
            {
                if (v[0] > highScore) highScore = v[0];
                if ((v[1] > highCave) && (v[1] < 1000)) highCave = v[1];
            }
            fclose(f);
            TraceLog(LOG_INFO, "CAVE highscore loaded score=%d cave=%d path=%s", highScore, highCave, path);
        }
    }
#else
    static const char *paths[2] = { "intothecaves.sav", "host0:/intothecaves.sav" };
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "rb");
        if (f == NULL) continue;
        int v[2] = { 0, 0 };
        if (fread(v, sizeof(int), 2, f) == 2)
        {
            if (v[0] > highScore) highScore = v[0];
            if ((v[1] > highCave) && (v[1] < 1000)) highCave = v[1];
        }
        fclose(f);
        break;
    }
#endif
#endif
}

static void saveHighScore(void)
{
#if !defined(CAVE_TEST)
#if defined(CAVE_VITA)
    char path[128];
    vita_save_path(path, (int)sizeof(path));
    int v[2] = { highScore, highCave };
    FILE *f = fopen(path, "wb");
    if (f != NULL)
    {
        fwrite(v, sizeof(int), 2, f);
        fclose(f);
        TraceLog(LOG_INFO, "CAVE highscore saved score=%d cave=%d path=%s", highScore, highCave, path);
    }
#elif defined(CAVE_PLAYOS)
    char path[512];
    cave_playos_save_path(path, (int)sizeof(path));
    if (path[0] != '\0')
    {
        int v[2] = { highScore, highCave };
        if (playos_storage_atomic_write(path, v, sizeof(v)) == 0)
            TraceLog(LOG_INFO, "CAVE highscore saved score=%d cave=%d path=%s", highScore, highCave, path);
        else
            TraceLog(LOG_WARNING, "CAVE highscore save failed path=%s", path);
    }
#else
    static const char *paths[2] = { "intothecaves.sav", "host0:/intothecaves.sav" };
    int v[2] = { highScore, highCave };
    for (int i = 0; i < 2; i++)
    {
        FILE *f = fopen(paths[i], "wb");
        if (f == NULL) continue;
        fwrite(v, sizeof(int), 2, f);
        fclose(f);
        break;
    }
#endif
#endif
}

#if !defined(CAVE_TEST)
static void setBackdropFilter(int bilinear);

static void startNewRun(void)
{
    levelNo = 1;
    runScore = 0;
    unsigned int addrSeed = (unsigned int)(uintptr_t)&bootSeed;
    unsigned int s = hash32((unsigned int)((long long)(GetTime()*1000000.0))*2654435761u ^
                            addrSeed ^ 0xA5A5F00Du);
    if (s == 0u) s = 1u;
    caveGenerate(s);
    levelMsgT = 0.0f;
    gameState = GS_PLAY;
    setBackdropFilter(0);
    TraceLog(LOG_INFO, "CAVE start run seed=%08x", s);
}
#endif

static void updateCamera(float dt);

static void updateGame(float dt, const CaveInput *in)
{
    levelMsgT += dt;
    if (shootCooldown > 0.0f) shootCooldown -= dt;
    if (shootFlash > 0.0f) shootFlash -= dt;
    if (ropeGrabLock > 0) ropeGrabLock--;

    if (levelComplete)
    {
        completeT += dt;
        if (in->jumpPressed || in->nextPressed || (completeT >= 4.0f))
        {
            nextLevel();
            return;
        }
    }

    if (in->shootHeld && (shootCooldown <= 0.0f) && !levelComplete)
    {
        spawnBullet();
        shootCooldown = 0.22f;
        shootFlash = 0.06f;
    }

    float moveAxis = (in->right? 1.0f : 0.0f) - (in->left? 1.0f : 0.0f);
    if (moveAxis == 0.0f) moveAxis = clampf(in->analogX, -1.0f, 1.0f);
    int move = (moveAxis > 0.0f)? 1 : ((moveAxis < 0.0f)? -1 : 0);
    int wasGrounded = grounded;

    if (onRope)
    {
        if (in->jumpPressed)
        {
            onRope = 0;
            grounded = 0;
            plVy = -JUMP_V*0.90f;
            ropeGrabLock = 12;
            jumpCut = in->jumpHeld? 0 : 1;
            if (jumpOk && sfxEnabled) PlaySound(sJump);
        }
        else if (move != 0)
        {
            onRope = 0;
            ropeGrabLock = 10;
            face = (move > 0)? 1 : -1;
        }
        else
        {
            float y0 = plY;
            if (in->up) plY -= ROPE_SPEED*dt;
            if (in->down) plY += ROPE_SPEED*ROPE_DOWN_SPEED*dt;
            if (plY < ropeTopY) plY = ropeTopY;
            if (plY > ropeBotY) plY = ropeBotY;
            float dy = plY - y0;
            ropeClimb = (fabsf(dy) > 0.01f)? 1 : 0;
            if (ropeClimb) ropeAnim += fabsf(dy);
            plX = ropeCenterX;
            plVx = 0.0f; plVy = 0.0f;
            if ((climbKind == 1) && in->up && (plY <= ropeTopY + 0.01f) &&
                (tileAt(ropeCol, climbTopRow - 1) == T_PLAT))
            {
                // ladder ends in the middle of a one-way platform: step up onto it
                plY = (float)(climbTopRow - 1)*TILE;
                onRope = 0;
                ropeGrabLock = 8;
                ropeClimb = 0;
                grounded = 1;
                plVy = 0.0f;
            }
            else if (in->down && (plY >= ropeBotY - 0.01f))
            {
                onRope = 0;
                ropeGrabLock = 6;
                ropeClimb = 0;
                grounded = 0;
            }
            else
            {
                grounded = 0;
            }
        }
    }
    else
    {
        ropeClimb = 0;
    }

    if (!onRope)
    {
        float targetVx = clampf(moveAxis, -1.0f, 1.0f)*RUN_SPEED;
        float rate = (targetVx == 0.0f)? RUN_DECEL
                   : ((plVx*targetVx < 0.0f)? RUN_DECEL : RUN_ACCEL);
        float dv = rate*dt;
        if (plVx < targetVx - dv) plVx += dv;
        else if (plVx > targetVx + dv) plVx -= dv;
        else plVx = targetVx;
        if ((targetVx == 0.0f) && (fabsf(plVx) < 0.5f)) plVx = 0.0f;
        if (moveAxis != 0.0f)
        {
            face = (moveAxis > 0.0f)? 1 : -1;
        }
        if (plVx != 0.0f) moveX(plVx*dt);
        if (in->jumpPressed && grounded && !levelComplete)
        {
            plVy = -JUMP_V;
            grounded = 0;
            jumpCut = in->jumpHeld? 0 : 1;
            if (jumpOk && sfxEnabled) PlaySound(sJump);
            fxSpawn(plX - 3.0f, plY - 1.0f, -14.0f, -22.0f, 0.3f, (Color){ 200, 190, 172, 220 });
            fxSpawn(plX + 3.0f, plY - 1.0f, 16.0f, -18.0f, 0.3f, (Color){ 186, 176, 158, 220 });
        }
        if (jumpCut)
        {
            if (!in->jumpHeld && (plVy < -120.0f)) { plVy = -120.0f; jumpCut = 0; }
            else if (plVy >= 0.0f) jumpCut = 0;
        }
        plVy += GRAV*dt;
        if (plVy > MAX_FALL) plVy = MAX_FALL;
        float vyImpact = plVy;
        moveY(plVy*dt);
        if (grounded && !wasGrounded && (vyImpact > 70.0f))
        {
            // landing dust puff spreading left/right along the ground
            int nd = 3 + (int)(vyImpact/120.0f);
            if (nd > 6) nd = 6;
            for (int k = 0; k < nd; k++)
            {
                float r1 = hf(fxSeed++, 53u), r2 = hf(fxSeed++, 59u), r3 = hf(fxSeed++, 61u);
                float dir = (k & 1)? 1.0f : -1.0f;
                fxSpawn(plX + dir*(2.0f + 3.0f*r1), plY - 1.0f,
                        dir*(14.0f + 34.0f*r2), -(10.0f + 22.0f*r3), 0.24f + 0.14f*r1,
                        (Color){ (unsigned char)(164 + (int)(r3*22.0f)), (unsigned char)(154 + (int)(r3*18.0f)),
                                 (unsigned char)(136 + (int)(r3*14.0f)), 200 });
            }
        }

        if ((ropeGrabLock == 0) && (in->up || in->down))
        {
            if (findRopeOverlap())
            {
                onRope = 1;
                ropeClimb = 0;
                plX = ropeCenterX;
                if (plY < ropeTopY) plY = ropeTopY;
                if (plY > ropeBotY) plY = ropeBotY;
                plVx = 0.0f; plVy = 0.0f;
                grounded = 0;
            }
            else if (in->down && grounded)
            {
                // standing on a platform/floor directly above a ladder: climb down onto it
                int lc = (int)floorf(plX/TILE);
                int lr = (int)floorf((plY + 1.0f)/TILE) + 1;
                if (tileAt(lc, lr) == T_LADDER)
                {
                    int ru = lr, rd = lr;
                    while ((ru > 0) && (tileAt(lc, ru - 1) == T_LADDER)) ru--;
                    while ((rd < LEVEL_H - 1) && (tileAt(lc, rd + 1) == T_LADDER)) rd++;
                    ropeCol = lc;
                    ropeCenterX = (float)lc*TILE + TILE*0.5f;
                    ropeTopY = (float)ru*TILE;
                    if (ropeTopY < (float)TILE + PH) ropeTopY = (float)TILE + PH;
                    ropeBotY = (float)(rd + 1)*TILE;
                    climbKind = 1;
                    climbTopRow = ru;
                    onRope = 1;
                    ropeClimb = 0;
                    plX = ropeCenterX;
                    plY = ropeTopY;
                    plVx = 0.0f; plVy = 0.0f;
                    grounded = 0;
                    ropeAnim = 0.0f;
                }
            }
        }
    }

    // running footsteps kick up small dust puffs behind the feet
    if (grounded && !onRope && (fabsf(plVx) > 1.0f))
    {
        runDustAcc += fabsf(plVx)*dt;
        while (runDustAcc >= 10.0f)
        {
            runDustAcc -= 10.0f;
            float r1 = hf(fxSeed++, 41u), r2 = hf(fxSeed++, 43u), r3 = hf(fxSeed++, 47u);
            fxSpawn(plX - (float)face*3.0f + (r1 - 0.5f)*4.0f, plY - 1.0f,
                    -(float)face*(10.0f + 18.0f*r2), -(6.0f + 12.0f*r3), 0.22f + 0.10f*r1,
                    (Color){ (unsigned char)(160 + (int)(r2*24.0f)), (unsigned char)(150 + (int)(r2*20.0f)),
                             (unsigned char)(132 + (int)(r2*16.0f)), 190 });
        }
    }
    else
    {
        runDustAcc = 0.0f;
    }

    breakPotsTouchingPlayer();
    collectPickups();
    updateBullets(dt);
    updateFx(dt);

    if (!levelComplete && (chicksTotal > 0) && (chicksGot >= chicksTotal))
    {
        levelComplete = 1;
        completeT = 0.0f;
        runScore += 250;
        if (levelNo > highCave) highCave = levelNo;
        if (runScore > highScore) highScore = runScore;
        saveHighScore();
        TraceLog(LOG_INFO, "CAVE complete level=%d chicks=%d/%d potions=%d score=%d",
                 levelNo, chicksGot, chicksTotal, potionsGot, runScore);
    }

    if (grounded && (fabsf(plVx) > 1.0f)) animDist += fabsf(plVx)*dt;
    animT += dt;
    updateCamera(dt);
}

/* ------------------------------------------------------------------------------------------
 * Rendering
 * ---------------------------------------------------------------------------------------- */

static float camTX, camTY;          // displayed (render) camera centre (feeds Camera2D + backdrop)
static float camTargetL, camTargetT; // dead-zone target top-left (logical px)
static float camSmoothL, camSmoothT; // eased camera top-left (logical px, logic tick state)
static float camVelL, camVelT;       // critically damped spring velocity (world px/s)
static float camPrevSmoothL, camPrevSmoothT; // previous logic tick smooth top-left (render lerp)

/* Smooth dead-zone ("window") camera, classic arcade platformer style: the target stays put
 * while the player moves inside a window of the screen, is pushed once the player crosses a
 * window edge, then clamped to the level bounds; the displayed camera eases exponentially
 * toward that target instead of snapping.
 *   horizontal window: 55..88 logical px from the left of the 160-px-wide view
 *                      (slightly more lookahead in front to the right);
 *   vertical window:   16..76 logical px from the top of the ~90.7-px-tall view
 *                      (60 px tall > the 52-px max jump height, so normal jumps never
 *                      scroll vertically).
 * The displayed top-left is held inside the view while catching up (slack 8 px horizontal,
 * 6 px at the bottom / 20 px from the top) and rounded to whole logical pixels so
 * world-to-screen mapping stays pixel-exact (CAM_MARGIN_* measured with plX = player centre
 * x, plY = player feet y). */
/* Dead-zone window as fractions of the visible view so it scales with ZOOM:
 * horizontal 34.4%..55.0% (slightly more lookahead to the right), vertical
 * 17.6%..83.8% (the 66%-of-height window is ~80 logical px at ZOOM 2.25, larger
 * than the 52-px jump height, so normal jumps never scroll vertically). */
#define CAM_MARGIN_L_FRAC 0.344f
#define CAM_MARGIN_R_FRAC 0.550f
#define CAM_MARGIN_T_FRAC 0.176f
#define CAM_MARGIN_B_FRAC 0.838f
/* surface pixels per logical screen pixel for the active render target: PSP 480x272 = 1,
 * PS Vita 960x544 direct = 2 (v2d post RT 480x272 = 1), PlayOS fullscreen = video scale
 * (4.0 full-bleed at 1920x1080); world zoom x this = physical px per world unit */
static float view_pixel_scale(void)
{
#if defined(CAVE_PLAYOS)
    return cave_playos_video_scale();
#elif defined(CAVE_VITA)
    return vita_post_active() ? 1.0f : 2.0f;
#else
    return 1.0f;
#endif
}

/* critically damped spring (SmoothDamp): continuous accel/decel, no overshoot */
static float cam_smooth_damp(float cur, float target, float *vel, float smoothTime, float dt)
{
    if (smoothTime < 0.0001f) smoothTime = 0.0001f;
    float omega = 2.0f/smoothTime;
    float x = omega*dt;
    float ex = 1.0f/(1.0f + x + 0.48f*x*x + 0.235f*x*x*x);
    float change = cur - target;
    float maxChange = 100000.0f*smoothTime;
    if (change > maxChange) change = maxChange;
    else if (change < -maxChange) change = -maxChange;
    float temp = (*vel + omega*change)*dt;
    *vel = (*vel - omega*temp)*ex;
    return target + (change + temp)*ex;
}

/* display camera from the (optionally interpolated) smooth position, snapped to whole
 * surface pixels (1 physical px on the target) so world scrolling stays pixel-exact.
 * alpha 1.0 = current logic state (non-interpolated / legacy 60 Hz), 0..1 = lerp from the
 * previous logic tick to the current one (interpolated render loop). */
static void camera_apply_render(float alpha)
{
    const float halfW = (VW*S*0.5f)/ZOOM;
    const float halfH = (VH*S*0.5f)/ZOOM;
    float sl = camPrevSmoothL + (camSmoothL - camPrevSmoothL)*alpha;
    float st = camPrevSmoothT + (camSmoothT - camPrevSmoothT)*alpha;
    float q = ZOOM*view_pixel_scale();
    camTX = floorf(sl*q + 0.5f)/q + halfW;
    camTY = floorf(st*q + 0.5f)/q + halfH;
}

#define CAM_SMOOTH_TIME_X 0.18f  /* critically damped settle ~0.18 s */
#define CAM_SMOOTH_TIME_Y 0.14f  /* ~0.14 s */
#define CAM_LOOKAHEAD_X 0.10f    /* seconds of player velocity added as look-ahead */
#define CAM_LOOKAHEAD_Y 0.03f
#define CAM_CATCHUP_MAX 600.0f   /* max soft catch-up speed while holding the player in view */

static void updateCamera(float dt)
{
    const float halfW = (VW*S*0.5f)/ZOOM;
    const float halfH = (VH*S*0.5f)/ZOOM;
    const float viewW = halfW*2.0f, viewH = halfH*2.0f;
    const float levelW = (float)(LEVEL_W*TILE), levelH = (float)(LEVEL_H*TILE);
    const float mLeft = viewW*CAM_MARGIN_L_FRAC, mRight = viewW*CAM_MARGIN_R_FRAC;
    const float mTop = viewH*CAM_MARGIN_T_FRAC, mBottom = viewH*CAM_MARGIN_B_FRAC;
    camPrevSmoothL = camSmoothL;
    camPrevSmoothT = camSmoothT;
    if (!camInit)
    {
        // first frame of a level: place the window so the player starts at its bottom edge
        camTargetL = clampf(plX - mLeft, 0.0f, levelW - viewW);
        camTargetT = clampf(plY - mBottom, 0.0f, levelH - viewH);
        camSmoothL = camTargetL;
        camSmoothT = camTargetT;
        camVelL = 0.0f;
        camVelT = 0.0f;
        camPrevSmoothL = camSmoothL;
        camPrevSmoothT = camSmoothT;
        camInit = 1;
    }
    else
    {
        float sx = plX - camTargetL, sy = plY - camTargetT;
        if (sx < mLeft) camTargetL = plX - mLeft;
        else if (sx > mRight) camTargetL = plX - mRight;
        if (sy < mTop) camTargetT = plY - mTop;
        else if (sy > mBottom) camTargetT = plY - mBottom;
        camTargetL = clampf(camTargetL, 0.0f, levelW - viewW);
        camTargetT = clampf(camTargetT, 0.0f, levelH - viewH);

        /* critically damped spring toward the target (+ small velocity look-ahead) */
        float goalL = clampf(camTargetL + plVx*CAM_LOOKAHEAD_X, 0.0f, levelW - viewW);
        float goalT = clampf(camTargetT + plVy*CAM_LOOKAHEAD_Y, 0.0f, levelH - viewH);
        camSmoothL = cam_smooth_damp(camSmoothL, goalL, &camVelL, CAM_SMOOTH_TIME_X, dt);
        camSmoothT = cam_smooth_damp(camSmoothT, goalT, &camVelT, CAM_SMOOTH_TIME_Y, dt);
        if (fabsf(goalL - camSmoothL) < 0.02f) { camSmoothL = goalL; camVelL = 0.0f; }
        if (fabsf(goalT - camSmoothT) < 0.02f) { camSmoothT = goalT; camVelT = 0.0f; }
    }
    // keep the player inside the view while the eased camera catches up (soft-limited
    // catch-up speed instead of a hard jump)
    {
        float minL = plX - (viewW - 8.0f), maxL = plX - 8.0f;
        float minT = plY - (viewH - 6.0f), maxT = plY - 20.0f;
        if (camSmoothL < minL)
        {
            camSmoothL = fminf(minL, camSmoothL + CAM_CATCHUP_MAX*dt);
            if (camVelL < 0.0f) camVelL = 0.0f;
        }
        else if (camSmoothL > maxL)
        {
            camSmoothL = fmaxf(maxL, camSmoothL - CAM_CATCHUP_MAX*dt);
            if (camVelL > 0.0f) camVelL = 0.0f;
        }
        if (camSmoothT < minT)
        {
            camSmoothT = fminf(minT, camSmoothT + CAM_CATCHUP_MAX*dt);
            if (camVelT < 0.0f) camVelT = 0.0f;
        }
        else if (camSmoothT > maxT)
        {
            camSmoothT = fmaxf(maxT, camSmoothT - CAM_CATCHUP_MAX*dt);
            if (camVelT > 0.0f) camVelT = 0.0f;
        }
    }
    camSmoothL = clampf(camSmoothL, 0.0f, levelW - viewW);
    camSmoothT = clampf(camSmoothT, 0.0f, levelH - viewH);
    // default (non-interpolated) display camera; the render loop re-applies with alpha
    camera_apply_render(1.0f);
}

static Camera2D makeCaveCam(void)
{
    Camera2D c = { 0 };
    c.target = (Vector2){ camTX, camTY };
#if defined(CAVE_VITA)
    if (vita_post_active())
    {
        // CAVE_POST: the scene renders into a 480x272 logical RT, so use the PSP camera
        c.offset = (Vector2){ VW*S*0.5f, VH*S*0.5f };
        c.rotation = 0.0f;
        c.zoom = ZOOM;
    }
    else
    {
        // v2d screen is fixed at 960x544: same logical view, exact 2x world scale
        c.offset = (Vector2){ VW*S, VH*S };
        c.rotation = 0.0f;
        c.zoom = ZOOM*2.0f;
    }
#elif defined(CAVE_PLAYOS)
    // PlayOS fullscreen surface: same logical view, scaled full-bleed/letterboxed by the helper
    return cave_playos_world_camera(c.target, ZOOM);
#else
    c.offset = (Vector2){ VW*S*0.5f, VH*S*0.5f };
    c.rotation = 0.0f;
    c.zoom = ZOOM;
#endif
    return c;
}

/* ------------------------------------------------------------------------------------------
 * Render interpolation (CAVE_INTERP): snapshot of the previous logic tick and render
 * values lerped from previous -> current by the fractional tick alpha. The camera has its
 * own snapshot in updateCamera (camPrevSmoothL/T); drawWorld also snaps moving entity
 * origins to the physical-pixel grid so 1-px motion stays crisp (point-sampled).
 * ---------------------------------------------------------------------------------------- */
#if CAVE_INTERP
static float rPlX, rPlY;
static float rBulletX[BULLET_MAX], rBulletY[BULLET_MAX];
static float rFxX[FX_MAX], rFxY[FX_MAX];
#if !defined(CAVE_TEST)
static void render_title_snapshot(void);
static void render_title_prepare(float a, int lerpOk);
#endif

typedef struct {
    int gameState;
    float plX, plY;
    float bulletX[BULLET_MAX], bulletY[BULLET_MAX];
    unsigned char bulletActive[BULLET_MAX];
    float fxX[FX_MAX], fxY[FX_MAX];
    int fxN;
} CavePrevState;
static CavePrevState rprev;

static void render_prev_snapshot(void)
{
    rprev.gameState = gameState;
    rprev.plX = plX;
    rprev.plY = plY;
    for (int i = 0; i < BULLET_MAX; i++)
    {
        rprev.bulletX[i] = bullets[i].x;
        rprev.bulletY[i] = bullets[i].y;
        rprev.bulletActive[i] = bullets[i].active;
    }
    rprev.fxN = fxN;
    for (int i = 0; i < fxN; i++)
    {
        rprev.fxX[i] = fx[i].x;
        rprev.fxY[i] = fx[i].y;
    }
#if !defined(CAVE_TEST)
    render_title_snapshot();
#endif
}

static void render_prepare(float alpha, int interp)
{
    int lerpOk = interp && (rprev.gameState == gameState);
    float a = lerpOk ? alpha : 1.0f;
    if (lerpOk)
    {
        rPlX = rprev.plX + (plX - rprev.plX)*a;
        rPlY = rprev.plY + (plY - rprev.plY)*a;
    }
    else
    {
        rPlX = plX;
        rPlY = plY;
    }
    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (lerpOk && rprev.bulletActive[i] && bullets[i].active)
        {
            rBulletX[i] = rprev.bulletX[i] + (bullets[i].x - rprev.bulletX[i])*a;
            rBulletY[i] = rprev.bulletY[i] + (bullets[i].y - rprev.bulletY[i])*a;
        }
        else
        {
            rBulletX[i] = bullets[i].x;
            rBulletY[i] = bullets[i].y;
        }
    }
    for (int i = 0; i < fxN; i++)
    {
        if (lerpOk && (i < rprev.fxN))
        {
            rFxX[i] = rprev.fxX[i] + (fx[i].x - rprev.fxX[i])*a;
            rFxY[i] = rprev.fxY[i] + (fx[i].y - rprev.fxY[i])*a;
        }
        else
        {
            rFxX[i] = fx[i].x;
            rFxY[i] = fx[i].y;
        }
    }
#if !defined(CAVE_TEST)
    render_title_prepare(a, lerpOk);
#endif
}

/* snap a world coordinate to the physical-pixel grid (integer screen px after the
 * surface-pixel-snapped camera transform) so point-sampled art stays crisp */
static inline float snap_world_px(float v)
{
    float q = ZOOM*view_pixel_scale();
    return floorf(v*q + 0.5f)/q;
}
#endif

/* ------------------------------------------------------------------------------------------
 * Parallax backdrop: three 256x128 cave-rock textures (periodic in x, drawn 2x) over a
 * cool cave-haze gradient, modelled on the Parallax_Backgrounds_Cave reference pack
 * (flat-tone silhouettes, lighter far -> darker near): texture 0 bakes the far curtains
 * (ceiling/floor bands + 5 huge wavy rock columns) and the mid column row + spikes into
 * one parallax plane; texture 1 is the cave frame (ceiling with long pointed stalactites,
 * floor stalagmites, two full-height rock pillars); texture 2 is the dark foreground ceiling
 * lip + low rocky floor ledge, drawn as two thin strips. Three full-screen layers instead
 * of four keep the PSP-1000 GE fill under the 60 fps budget. Gentle vertical parallax;
 * horizontal parallax driven by the camera (title screen also gets a slow drift). Nearer
 * layers move faster than those behind: camera factors 0.10 / 0.28 / 0.55 and title drift
 * 2 / 4 / 7 px/s from far plane to frame to foreground.
 * ---------------------------------------------------------------------------------------- */

#if (defined(CAVE_PLAYOS) || defined(CAVE_VITA)) && CAVE_HD_BACKDROP
/* PlayOS/PS Vita: bake the backdrop at 512x272 (1 logical px per texel = 4 physical px
 * at 1080p / 2 physical px at 960x544) instead of 256x128 stretched 2x, so the background
 * art matches sprite density. The 256x128 design space is sampled at 2x (see bgDx/bgDy). */
    #define BG_W 512
    #define BG_H 272
    #define BG_S 2
#else
    #define BG_W 256
    #define BG_H 128
    #define BG_S 1
#endif
#define BG_DESIGN_W 256
#define BG_DESIGN_H 128
#define BG_TILE_W 512
#define BG_LAYERS 3
static Texture2D bgLayer[BG_LAYERS];

static float bgWrapDx(float x, float c)
{
    float d = x - c;
    while (d > (float)BG_DESIGN_W*0.5f) d -= (float)BG_DESIGN_W;
    while (d < -(float)BG_DESIGN_W*0.5f) d += (float)BG_DESIGN_W;
    return d;
}

/* design-space coordinate of an output texel (256x128 design units; identity when
 * BG_S == 1, so the PSP/Vita output is identical to the original formulas) */
static inline float bgDx(int x)
{
#if BG_S == 1
    return (float)x;
#else
    return ((float)x + 0.5f)/(float)BG_S;
#endif
}

static inline float bgDy(int y)
{
#if BG_S == 1
    return (float)y;
#else
    return ((float)y + 0.5f)/(float)BG_S;
#endif
}

/* cave-rock backdrop mask builders (periodic in x, all within 256x128), matching a
 * cave-parallax reference pack (flat-tone silhouettes: ceiling/floor bands joined by
 * wavy full-height rock columns, plus lumpy stalactite/stalagmite teeth):
 * bgColumn = full-height rock column/curtain connecting ceiling and floor, flaring at both
 *            ends and wavering in width along its height;
 * bgTooth  = lumpy stalactite hanging from the ceiling (fromTop=1) or stalagmite rising
 *            from the floor (fromTop=0), tapering organically with sine lobes + hash jitter. */
static void bgColumn(unsigned char rk[BG_H][BG_W], float cx, float hw, float ph)
{
    float adx[BG_W];
    for (int x = 0; x < BG_W; x++) adx[x] = fabsf(bgWrapDx(bgDx(x), cx));
    for (int y = 0; y < BG_H; y++)
    {
        float yd = bgDy(y);
        float fl = 1.0f + 0.22f*cosf(2.0f*3.14159265f*yd/(float)BG_DESIGN_H);
        float wv = 0.80f + 0.16f*sinf(yd*0.17f + ph) + 0.09f*sinf(yd*0.43f + 1.7f*ph) +
                   0.05f*sinf(yd*0.97f + 0.4f*ph);
        unsigned int hn = hash32((unsigned)((int)floorf(yd)*131 + (int)cx*17 + 7));
        float hj = 0.07f*((float)(hn & 7u)/7.0f - 0.5f);
        float th = hw*fl*(wv + hj);
        for (int x = 0; x < BG_W; x++)
            if (adx[x] <= th) rk[y][x] = 1;
    }
}

static void bgSpike(unsigned char rk[BG_H][BG_W], float cx, float hw, float len, int fromTop, float ph)
{
    float adx[BG_W];
    for (int x = 0; x < BG_W; x++) adx[x] = fabsf(bgWrapDx(bgDx(x), cx));
    int y0 = fromTop? 0 : BG_H - (int)(len*(float)BG_S) - 2*BG_S;
    int y1 = fromTop? (int)(len*(float)BG_S) + 2*BG_S : BG_H;
    if (y0 < 0) y0 = 0;
    if (y1 > BG_H) y1 = BG_H;
    for (int y = y0; y < y1; y++)
    {
        float yd = bgDy(y);
        float q = fromTop? (yd/len) : ((float)(BG_DESIGN_H - 1) - yd)/len;
        if (q < 0.0f) q = 0.0f;
        if (q > 1.0f) q = 1.0f;
        float taper = powf(1.0f - q, 1.05f);
        float lump = 1.0f + 0.12f*sinf(q*7.0f + ph) + 0.07f*sinf(q*15.0f + 2.0f*ph);
        unsigned int hn = hash32((unsigned)((int)floorf(yd)*97 + (int)cx*31 + 3));
        float hj = 0.07f*((float)(hn & 7u)/7.0f - 0.5f);
        float hwRow = hw*taper*(lump + hj);
        for (int x = 0; x < BG_W; x++)
            if (adx[x] <= hwRow) rk[y][x] = 1;
    }
}

/* Four cave-rock design layers modelled on the Parallax_Backgrounds_Cave pack (flat-tone
 * rock silhouettes, light far wall -> dark foreground):
 *   0 far  : ceiling/floor bands joined by a row of five huge wavy rock curtains/columns;
 *   1 mid  : a staggered second row of columns + a few ceiling/floor spikes;
 *   2 frame: cave frame - ceiling band with long pointed stalactites, floor band with
 *            pointed stalagmites, two full-height rock pillars;
 *   3 near : dark foreground ceiling lip + low rocky floor ledge (content only in rows
 *            0..17 and 112..127, so it is drawn as two thin strips to save GE fill rate).
 * They are baked into 3 textures: [0] = design 0 + 1 together (far+mid share a parallax
 * plane), [1] = design 2, [2] = design 3. Shading inside each mask: vertical gradient +
 * hash mottling/cracks/specks, bright lit rim on exposed top edges and a softer under-rim
 * on exposed bottom edges. */
static void bgMask(int layer, unsigned char rk[BG_H][BG_W])
{
    memset(rk, 0, sizeof(unsigned char)*BG_H*BG_W);
    const float a = 6.2831853f;
    for (int x = 0; x < BG_W; x++)
    {
        float u = bgDx(x)/(float)BG_DESIGN_W;
        float cy, by;
        if (layer == 0)
        {
            cy = 10.0f + 3.0f*sinf(a*u*2.0f + 0.3f) + 2.0f*sinf(a*u*5.0f + 1.1f);
            by = 110.0f + 5.0f*sinf(a*u*2.0f + 1.3f) + 3.0f*sinf(a*u*4.0f + 0.2f);
        }
        else if (layer == 1)
        {
            cy = 8.0f + 3.0f*sinf(a*u*3.0f + 0.7f) + 2.0f*sinf(a*u*7.0f + 0.2f);
            by = 114.0f + 5.0f*sinf(a*u*3.0f + 0.3f) + 3.0f*sinf(a*u*6.0f + 1.9f);
        }
        else if (layer == 2)
        {
            cy = 12.0f + 4.0f*sinf(a*u*2.0f + 1.2f) + 2.5f*sinf(a*u*6.0f + 0.3f);
            by = 118.0f + 4.0f*sinf(a*u*3.0f + 0.8f) + 2.0f*sinf(a*u*7.0f + 2.1f);
        }
        else
        {
            cy = 7.0f + 3.0f*sinf(a*u*3.0f + 0.2f) + 2.0f*sinf(a*u*8.0f + 1.4f);
            by = 124.0f + 4.0f*sinf(a*u*4.0f + 1.0f) + 2.5f*sinf(a*u*9.0f + 0.4f);
        }
        for (int y = 0; y < BG_H; y++)
        {
            float yd = bgDy(y);
            if ((yd < cy) || (yd >= by)) rk[y][x] = 1;
        }
    }
    if (layer == 0)
    {
        bgColumn(rk, 26.0f, 17.0f, 0.5f);
        bgColumn(rk, 86.0f, 19.0f, 1.8f);
        bgColumn(rk, 146.0f, 16.0f, 3.0f);
        bgColumn(rk, 200.0f, 20.0f, 4.2f);
        bgColumn(rk, 244.0f, 14.0f, 5.5f);
    }
    else if (layer == 1)
    {
        bgColumn(rk, 52.0f, 15.0f, 0.9f);
        bgColumn(rk, 110.0f, 13.0f, 2.3f);
        bgColumn(rk, 162.0f, 17.0f, 3.7f);
        bgColumn(rk, 220.0f, 14.0f, 4.9f);
        bgSpike(rk, 30.0f, 5.0f, 18.0f, 1, 0.6f);
        bgSpike(rk, 136.0f, 6.0f, 22.0f, 1, 2.0f);
        bgSpike(rk, 188.0f, 5.0f, 16.0f, 1, 3.3f);
        bgSpike(rk, 78.0f, 6.0f, 14.0f, 0, 1.2f);
        bgSpike(rk, 140.0f, 6.0f, 16.0f, 0, 2.8f);
        bgSpike(rk, 246.0f, 5.0f, 12.0f, 0, 4.1f);
    }
    else if (layer == 2)
    {
        bgColumn(rk, 140.0f, 9.0f, 1.1f);
        bgColumn(rk, 40.0f, 7.0f, 3.4f);
        bgSpike(rk, 18.0f, 6.0f, 30.0f, 1, 0.4f);
        bgSpike(rk, 36.0f, 4.0f, 16.0f, 1, 1.2f);
        bgSpike(rk, 66.0f, 7.0f, 44.0f, 1, 2.1f);
        bgSpike(rk, 94.0f, 4.0f, 18.0f, 1, 3.0f);
        bgSpike(rk, 124.0f, 8.0f, 54.0f, 1, 4.0f);
        bgSpike(rk, 150.0f, 5.0f, 24.0f, 1, 5.0f);
        bgSpike(rk, 184.0f, 6.0f, 34.0f, 1, 0.2f);
        bgSpike(rk, 206.0f, 4.0f, 16.0f, 1, 1.4f);
        bgSpike(rk, 234.0f, 7.0f, 46.0f, 1, 2.6f);
        bgSpike(rk, 250.0f, 3.0f, 14.0f, 1, 3.8f);
        bgSpike(rk, 12.0f, 9.0f, 22.0f, 0, 0.7f);
        bgSpike(rk, 48.0f, 5.0f, 14.0f, 0, 1.9f);
        bgSpike(rk, 78.0f, 7.0f, 20.0f, 0, 3.1f);
        bgSpike(rk, 108.0f, 4.0f, 12.0f, 0, 4.3f);
        bgSpike(rk, 168.0f, 8.0f, 30.0f, 0, 0.4f);
        bgSpike(rk, 190.0f, 4.0f, 14.0f, 0, 1.6f);
        bgSpike(rk, 222.0f, 9.0f, 26.0f, 0, 2.9f);
    }
    else
    {
        bgSpike(rk, 34.0f, 4.0f, 12.0f, 1, 0.5f);
        bgSpike(rk, 128.0f, 5.0f, 16.0f, 1, 1.8f);
        bgSpike(rk, 210.0f, 4.0f, 10.0f, 1, 3.2f);
        bgSpike(rk, 20.0f, 10.0f, 12.0f, 0, 0.9f);
        bgSpike(rk, 64.0f, 7.0f, 8.0f, 0, 2.1f);
        bgSpike(rk, 118.0f, 9.0f, 10.0f, 0, 3.3f);
        bgSpike(rk, 176.0f, 11.0f, 14.0f, 0, 4.6f);
        bgSpike(rk, 232.0f, 8.0f, 9.0f, 0, 1.5f);
    }
}

static void bgPaint(int layer, const unsigned char rk[BG_H][BG_W], Color *p)
{
    Color topC, botC, rimHi, rimMid, underC;
    unsigned int hBase;
    if (layer == 0)
    {
        topC = (Color){ 64, 84, 128, 255 }; botC = (Color){ 36, 50, 82, 255 };
        rimHi = (Color){ 116, 144, 188, 255 }; rimMid = (Color){ 88, 113, 158, 255 };
        underC = (Color){ 54, 72, 110, 255 }; hBase = 131u;
    }
    else if (layer == 1)
    {
        topC = (Color){ 46, 62, 98, 255 }; botC = (Color){ 26, 38, 64, 255 };
        rimHi = (Color){ 88, 114, 160, 255 }; rimMid = (Color){ 66, 88, 126, 255 };
        underC = (Color){ 42, 58, 90, 255 }; hBase = 151u;
    }
    else if (layer == 2)
    {
        topC = (Color){ 28, 34, 52, 255 }; botC = (Color){ 12, 16, 30, 255 };
        rimHi = (Color){ 58, 72, 106, 255 }; rimMid = (Color){ 42, 54, 82, 255 };
        underC = (Color){ 28, 34, 56, 255 }; hBase = 199u;
    }
    else
    {
        topC = (Color){ 16, 20, 34, 255 }; botC = (Color){ 6, 8, 14, 255 };
        rimHi = (Color){ 32, 42, 66, 255 }; rimMid = (Color){ 22, 30, 48, 255 };
        underC = (Color){ 16, 22, 38, 255 }; hBase = 113u;
    }
    for (int y = 0; y < BG_H; y++)
        for (int x = 0; x < BG_W; x++)
        {
            if (!rk[y][x]) continue;
            int dx0 = (int)floorf(bgDx(x));
            int dy0 = (int)floorf(bgDy(y));
            float t = bgDy(y)/(float)BG_DESIGN_H;
            Color c = mixc(topC, botC, t);
            unsigned int n = hash32((unsigned)((unsigned)dx0*hBase + (unsigned)dy0*37u));
            int nz = (int)(n & 7u) - 3;
            c.r = (unsigned char)clampf((float)c.r + (float)nz, 0.0f, 255.0f);
            c.g = (unsigned char)clampf((float)c.g + (float)nz, 0.0f, 255.0f);
            c.b = (unsigned char)clampf((float)c.b + (float)nz, 0.0f, 255.0f);
            if (((n >> 9) & 127u) == 5u)
            {
                c.r = (unsigned char)((int)c.r*4/5); c.g = (unsigned char)((int)c.g*4/5);
                c.b = (unsigned char)((int)c.b*4/5);
            }
#if BG_S > 1
            {
                /* finer PlayOS-only mottling inside each design texel */
                unsigned int fn = hash32((unsigned)((unsigned)x*73u + (unsigned)y*151u + hBase));
                int fnz = (int)(fn & 3u) - 1;
                c.r = (unsigned char)clampf((float)c.r + (float)fnz, 0.0f, 255.0f);
                c.g = (unsigned char)clampf((float)c.g + (float)fnz, 0.0f, 255.0f);
                c.b = (unsigned char)clampf((float)c.b + (float)fnz, 0.0f, 255.0f);
            }
#endif
            if (((n >> 14) & 255u) == 3u) c = rimMid;
            if ((y > 0) && !rk[y - 1][x]) c = rimHi;
            else if ((y > 1) && !rk[y - 2][x]) c = rimMid;
            else if ((y < BG_H - 1) && !rk[y + 1][x]) c = underC;
            else if ((y < BG_H - 2) && !rk[y + 2][x]) c = mixc(c, underC, 0.5f);
            p[y*BG_W + x] = c;
        }
}

static void buildBackdropTextures(void)
{
    // 5551 (RGB555 + 1-bit alpha) halves the VRAM for the three silhouette textures; every
    // backdrop pixel is either fully opaque or fully transparent, so 1-bit alpha is exact.
    // Texture 0 bakes design layers 0 (far) + 1 (mid) together (one parallax plane), texture
    // 1 is the cave-frame design, texture 2 the foreground design.
    static unsigned char rkA[BG_H][BG_W], rkB[BG_H][BG_W];
    PSP_SetTextureFormat(PSP_TEXTURE_5551);
    for (int out = 0; out < BG_LAYERS; out++)
    {
        Image img = GenImageColor(BG_W, BG_H, BLANK);
        Color *p = (Color *)img.data;
#if defined(CAVE_VITA)
        double bgT0 = GetTime();
#endif
        if (out == 0)
        {
            bgMask(0, rkA); bgPaint(0, rkA, p);
            bgMask(1, rkB); bgPaint(1, rkB, p);
        }
        else if (out == 1)
        {
            bgMask(2, rkA); bgPaint(2, rkA, p);
        }
        else
        {
            bgMask(3, rkA); bgPaint(3, rkA, p);
        }
#if defined(CAVE_VITA)
        double bgT1 = GetTime();
#endif
        bgLayer[out] = LoadTextureFromImage(img);
        SetTextureFilter(bgLayer[out], TEXTURE_FILTER_POINT);
        UnloadImage(img);
#if defined(CAVE_VITA)
        double bgT2 = GetTime();
        TraceLog(LOG_INFO, "BOOT backdrop layer %d bake=%.1f upload=%.1f ms", out,
                 (bgT1 - bgT0)*1000.0, (bgT2 - bgT1)*1000.0);
#endif
    }
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)
    TraceLog(LOG_INFO, "BACKDROP layers %dx%d scale=%d", BG_W, BG_H, BG_S);
#endif
}

static void setBackdropFilter(int bilinear)
{
    for (int i = 0; i < BG_LAYERS; i++)
        if (bgLayer[i].id != 0)
            SetTextureFilter(bgLayer[i], bilinear? TEXTURE_FILTER_BILINEAR : TEXTURE_FILTER_POINT);
}

static void drawBackdropGradient(void)
{
#if defined(CAVE_PLAYOS)
    /* cover the whole visible logical rectangle (side margins included) so the
     * un-darkened letterbox strips do not show as vertical seams at the edges */
    float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
    cave_playos_screen_bounds(&x0, &y0, &x1, &y1);
    int ix = (int)floorf(x0) - 1;
    int iy = (int)floorf(y0) - 1;
    int iw = (int)ceilf(x1) - ix + 1;
    int ih = (int)ceilf(y1) - iy + 1;
    DrawRectangleGradientV(ix, iy, iw, ih, (Color){ 24, 34, 56, 255 }, (Color){ 7, 10, 18, 255 });
#else
    DrawRectangleGradientV(0, 0, VW*S, VH*S, (Color){ 24, 34, 56, 255 }, (Color){ 7, 10, 18, 255 });
#endif
}

/* driftScale: 1 = title screen (layers drift slowly over time), 0 = gameplay (the
 * parallax is driven only by the camera, so it moves only when the player moves). */
static void drawBackdropLayers(float t, float driftScale)
{
    // nearer layers always move faster: gameplay parallax factors and title drift both
    // increase from the far baked plane to the cave frame to the foreground layer
    const float factors[BG_LAYERS] = { 0.10f, 0.28f, 0.55f };
    const float drift[BG_LAYERS] = { 2.0f, 4.0f, 7.0f };
    // the 256x128 layers are stretched to cover the full 480x272 screen everwhere
    // (2x horizontally, 272/128 vertically) so no gradient strip is left at the top
    const float bgSY = (float)(VH*S)/(float)BG_H;
    for (int layer = 0; layer < BG_LAYERS; layer++)
    {
        if (bgLayer[layer].id == 0) continue;
        float cam = camTX*factors[layer] + t*drift[layer]*driftScale;
        float ox = -fmodf(cam*ZOOM, (float)BG_TILE_W);
        if (layer == 2)
        {
            // foreground design only has rock in the ceiling strip (rows 0..19) and the
            // floor strip (rows 110..127): draw two thin strips instead of the full quad
            for (int s = 0; s < 2; s++)
            {
                float sy = ((s == 0)? 0.0f : 110.0f)*(float)BG_S;
                float sh = ((s == 0)? 20.0f : 18.0f)*(float)BG_S;
                for (int k = -1; k <= 1; k++)
                {
                    float px = ox + (float)BG_TILE_W*(float)k;
                    float py = sy*bgSY;
                    if (driftScale <= 0.0f) { px = floorf(px); py = floorf(py); }
                    DrawTexturePro(bgLayer[layer], (Rectangle){ 0.0f, sy, (float)BG_W, sh },
                                   (Rectangle){ px, py, (float)BG_TILE_W, sh*bgSY },
                                   (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
                }
            }
            continue;
        }
        for (int k = -1; k <= 1; k++)
        {
            float px = ox + (float)BG_TILE_W*(float)k;
            if (driftScale <= 0.0f) px = floorf(px);
            DrawTexturePro(bgLayer[layer], (Rectangle){ 0.0f, 0.0f, (float)BG_W, (float)BG_H },
                           (Rectangle){ px, 0.0f, (float)BG_TILE_W, (float)(VH*S) },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        }
    }
}

static void drawBackdrop(void)
{
    drawBackdropGradient();
    drawBackdropLayers(0.0f, 0.0f);
}

static void drawWorld(float t)
{
    Camera2D cam = makeCaveCam();
    BeginMode2D(cam);

    const float halfW = (VW*S*0.5f)/ZOOM;
    const float halfH = (VH*S*0.5f)/ZOOM;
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
                        int sxp = (int)floorf((th->cx - camTX)*ZOOM + VW*S*0.5f);
                        int syp = (int)floorf((th->cy - camTY)*ZOOM + VH*S*0.5f);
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

    for (int i = 0; i < potionN; i++)
    {
        if (potions[i].taken) continue;
        float bob = ((int)(t*5.0f + (float)i) & 1)? 1.0f : 0.0f;
        DrawTexturePro(atlas, rcPotion,
                       (Rectangle){ floorf(potions[i].x - 3.0f), floorf(potions[i].y - 10.0f) - bob, 6.0f, 10.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    for (int i = 0; i < chickN; i++)
    {
        if (chicks[i].taken) continue;
        int fr = ((int)(t*4.0f + (float)i) & 1);
        float bob = ((int)(t*7.0f + (float)i) & 1)? 1.0f : 0.0f;
        DrawTexturePro(atlas, rcChick[fr],
                       (Rectangle){ floorf(chicks[i].x - 4.0f), floorf(chicks[i].y - 8.0f) - bob, 8.0f, 8.0f },
                       (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (!bullets[i].active) continue;
#if CAVE_INTERP
        float bx = snap_world_px(rBulletX[i]), by = snap_world_px(rBulletY[i]);
        DrawRectanglePro((Rectangle){ bx - 1.0f, by - 1.0f, 3.0f, 3.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 236, 150, 255 });
        DrawRectanglePro((Rectangle){ bx - (float)bullets[i].dir*5.0f, by, 5.0f, 1.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 196, 96, 200 });
#else
        int bx = (int)floorf(bullets[i].x), by = (int)floorf(bullets[i].y);
        DrawRectangle(bx - 1, by - 1, 3, 3, (Color){ 255, 236, 150, 255 });
        DrawRectangle(bx - bullets[i].dir*5, by, 5, 1, (Color){ 255, 196, 96, 200 });
#endif
    }

    for (int i = 0; i < fxN; i++)
    {
        const Fx *p = &fx[i];
        float u = p->age/p->life;
        Color c = p->col;
        c.a = (unsigned char)((float)c.a*(1.0f - u));
#if CAVE_INTERP
        DrawRectanglePro((Rectangle){ snap_world_px(rFxX[i]), snap_world_px(rFxY[i]), 2.0f, 2.0f }, (Vector2){ 0.0f, 0.0f }, 0.0f, c);
#else
        DrawRectangle((int)floorf(p->x), (int)floorf(p->y), 2, 2, c);
#endif
    }

    {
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
#if CAVE_INTERP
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

    EndMode2D();
}

/* ------------------------------------------------------------------------------------------
 * Lighting: torch point lights through the platform 2D lightmap (rlpsp_light2d).
 * The scene is rendered first, then a half-resolution colour lightmap (dark cave ambient +
 * additive warm torch falloffs) is multiplied over the frame. Every torch flickers with a
 * per-torch seed phase: radius, tint and light position all tremble like a burning flame.
 * ---------------------------------------------------------------------------------------- */

#if CAVE_LIGHTS
static PspLight2DTarget lightTarget;
static int lightReady = 0;
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)
    #define GLOW_TEX_N 128
#else
    /* PSP polish keeps the 64x64 glow: 128x128 bilinear glow cost ~1.1 ms on the
     * PSP-1000 GE (CAVE_TEST 55.42 fps, title 52.40 fps) */
    #define GLOW_TEX_N 64
#endif
#if defined(CAVE_VITA)
    /* Vita fill-rate budget: two rings (the wide 1.15r PlayOS ring costs ~6 ms of
     * additive fill at 2x on SGX543); widen the outer ring slightly instead.
     * PSP polish keeps the 0.74r/0.34 ring: measured 0.90r breaks the 60 fps gate
     * on PSP-1000 (title 53.74 fps, CAVE_TEST 59.17 fps at 64x64 glow) */
    #define GLOW_OUTER_R 0.90f
    #define GLOW_OUTER_A 0.28f
#else
    #define GLOW_OUTER_R 0.74f
    #define GLOW_OUTER_A 0.34f
#endif
static Texture2D glowTex = { 0 };
#endif
#if defined(CAVE_TEST)
static float dbgLightR = 0.0f;
static int dbgLightG = 0, dbgLightB = 0;
#endif

#if CAVE_LIGHTS
static void buildGlowTexture(void)
{
    const int n = GLOW_TEX_N;
    Image img = GenImageColor(n, n, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
        {
            float dx = ((float)x + 0.5f)/(float)n*2.0f - 1.0f;
            float dy = ((float)y + 0.5f)/(float)n*2.0f - 1.0f;
            float d = sqrtf(dx*dx + dy*dy);
            float a = (d >= 1.0f)? 0.0f : (1.0f - d);
            a = a*a;
            float core = (d < 0.4f)? (1.0f - d/0.4f) : 0.0f;
            p[y*n + x] = (Color){ 255,
                                  (unsigned char)clampf(132.0f + 62.0f*core, 0.0f, 255.0f),
                                  (unsigned char)clampf(44.0f + 42.0f*core, 0.0f, 255.0f),
                                  (unsigned char)(a*255.0f) };
        }
    glowTex = LoadTextureFromImage(img);
    SetTextureFilter(glowTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

static int buildFrameLights(float t, PspLight2D *lights)
{
    int n = 0;
    for (int i = 0; i < torchN; i++)
    {
        const Torch *th = &torches[i];
        float lx, ly, flick;
        float jx = 0.0f, jy = 0.0f;
        float gbase = 150.0f, bbase = 62.0f;
        if (th->type == LIGHT_LAMP)
        {
            float ang = 0.30f*sinf(t*2.6f + th->phase) + 0.09f*sinf(t*5.6f + th->phase*1.7f);
            lx = th->ax + sinf(ang)*(th->chain + 6.0f);
            ly = th->ay + cosf(ang)*(th->chain + 6.0f);
            flick = 0.93f + 0.05f*sinf(t*10.3f + th->phase) + 0.035f*sinf(t*22.7f + th->phase*1.7f) +
                    0.025f*sinf(t*4.3f + th->phase*0.6f);
        }
        else if (th->type == LIGHT_FIRE)
        {
            lx = th->wx; ly = th->wy;
            flick = 0.90f + 0.06f*sinf(t*12.7f + th->phase) + 0.04f*sinf(t*27.3f + th->phase*1.7f) +
                    0.03f*sinf(t*5.1f + th->phase*0.6f);
            jx = 2.5f*sinf(t*15.0f + th->phase*2.1f) + 1.2f*sinf(t*33.0f + th->phase);
            jy = 1.8f*sinf(t*12.0f + th->phase*1.3f);
            gbase = 146.0f; bbase = 54.0f;
        }
        else
        {
            lx = th->wx; ly = th->wy;
            flick = 0.93f + 0.05f*sinf(t*9.7f + th->phase) + 0.035f*sinf(t*21.3f + th->phase*1.7f) +
                    0.025f*sinf(t*4.1f + th->phase*0.6f);
            jx = 3.0f*sinf(t*13.0f + th->phase*2.3f) + 1.5f*sinf(t*29.0f + th->phase);
            jy = 2.0f*sinf(t*11.0f + th->phase*1.3f);
        }
        float sx = (lx - camTX)*ZOOM + (VW*S*0.5f);
        float sy = (ly - camTY)*ZOOM + (VH*S*0.5f);
        float r = th->radius*flick*(ZOOM/3.0f);   // same world-space light radius at any zoom
        float k = clampf(flick, 0.78f, 1.00f);
        unsigned char gc = (unsigned char)clampf(gbase*k, 0.0f, 255.0f);
        unsigned char bc = (unsigned char)clampf(bbase*k, 0.0f, 255.0f);
#if defined(CAVE_TEST)
        if (i == 0) { dbgLightR = r; dbgLightG = gc; dbgLightB = bc; }
#endif
        if ((sx + r < -8.0f) || (sx - r > (float)(VW*S) + 8.0f) ||
            (sy + r < -8.0f) || (sy - r > (float)(VH*S) + 8.0f)) continue;
        lights[n].position = (Vector2){ sx + jx, sy + jy };
        lights[n].radius = r;
        lights[n].color = (Color){ 255, gc, bc, 255 };
        n++;
    }
    return n;
}
#endif

static void drawLighting(float t)
{
#if CAVE_LIGHTS
    if (!lightReady) return;
    const Color ambient = { 78, 84, 108, 255 };
    PspLight2D lights[TORCH_MAX];
    int n = buildFrameLights(t, lights);
    rlpspBeginLight2D(&lightTarget, ambient);
    rlpspDrawLight2D(&lightTarget, lights, n);
    rlpspEndLight2D(&lightTarget);
    if ((n > 0) && (glowTex.id != 0))
    {
        BeginBlendMode(BLEND_ADDITIVE);
        for (int i = 0; i < n; i++)
        {
            float r = lights[i].radius;
            unsigned char ga = (unsigned char)clampf(45.0f + (float)lights[i].color.g*0.22f, 0.0f, 115.0f);
            float gr = r*0.40f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, ga });
            gr = r*GLOW_OUTER_R;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*GLOW_OUTER_A) });
#if defined(CAVE_PLAYOS)
            gr = r*1.15f;
            DrawTexturePro(glowTex, (Rectangle){ 0.0f, 0.0f, (float)glowTex.width, (float)glowTex.height },
                           (Rectangle){ lights[i].position.x - gr, lights[i].position.y - gr, gr*2.0f, gr*2.0f },
                           (Vector2){ 0.0f, 0.0f }, 0.0f, (Color){ 255, 255, 255, (unsigned char)(ga*0.16f) });
#endif
        }
        EndBlendMode();
    }
#else
    (void)t;
#endif
}

/* ------------------------------------------------------------------------------------------
 * Audio: jump/collect SFX + background XM module (ME sequencer, royalty-free assets)
 * ---------------------------------------------------------------------------------------- */

#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)
/* procedural thunder: two sharp high-passed noise cracks followed by a rolling low-passed
 * rumble with sub-bass thump and decaying echoes; 2.0 s mono 22.05 kHz 16-bit (88 KiB heap),
 * loaded as a Sound at boot and played on each title-screen lightning strike */
static Sound genThunderSound(void)
{
    const unsigned int sr = 22050;
    const float dur = 2.0f;
    const unsigned int n = (unsigned int)(sr*dur);
    short *pcm = (short *)MemAlloc(n*sizeof(short));
    if (pcm == NULL) return (Sound){ 0 };
    unsigned int seed = 0x9E3779B9u;
    float lpfast = 0.0f, lp1 = 0.0f, lp2 = 0.0f, lp3 = 0.0f;
    float peak = 0.0f;
    for (unsigned int i = 0; i < n; i++)
    {
        float tt = (float)i/(float)sr;
        seed = seed*1664525u + 1013904223u;
        float nz = (float)((int)((seed >> 9) & 0x7FFFu) - 16384)/16384.0f;
        lpfast += (nz - lpfast)*0.35f;
        float crack = nz - lpfast;
        float c1 = expf(-tt/0.030f)*0.95f;
        float tc = tt - 0.21f;
        float c2 = (tc > 0.0f)? expf(-tc/0.045f)*0.55f : 0.0f;
        float crackSig = crack*(c1 + c2);
        lp1 += (nz - lp1)*0.10f;
        lp2 += (lp1 - lp2)*0.035f;
        lp3 += (lp2 - lp3)*0.012f;
        float rumble = lp3*4.2f + lp2*0.9f;
        float u = tt - 0.03f;
        float env = 0.0f;
        if (u > 0.0f)
        {
            env = 0.95f*expf(-u*1.25f)*(0.74f + 0.26f*sinf(6.2831853f*1.35f*u + 0.7f));
            float u2 = u - 0.55f;
            if (u2 > 0.0f) env += 0.45f*expf(-u2*1.9f);
            float u3 = u - 1.15f;
            if (u3 > 0.0f) env += 0.22f*expf(-u3*2.4f);
        }
        float sub = sinf(6.2831853f*(46.0f - 8.0f*tt)*tt)*0.30f;
        float boom = (rumble + sub)*env;
        float smp = crackSig*0.85f + boom*0.80f;
        if (smp > 1.0f) smp = 1.0f; else if (smp < -1.0f) smp = -1.0f;
        float fade = (tt > dur - 0.12f)? (dur - tt)/0.12f : 1.0f;
        smp *= fade;
        if (fabsf(smp) > peak) peak = fabsf(smp);
        pcm[i] = (short)(smp*32767.0f);
    }
    if (peak > 0.001f)
    {
        float g = 0.88f/peak;
        for (unsigned int i = 0; i < n; i++) pcm[i] = (short)((float)pcm[i]*g);
    }
    Wave w = { 0 };
    w.frameCount = n;
    w.sampleRate = sr;
    w.sampleSize = 16;
    w.channels = 1;
    w.data = pcm;
    Sound snd = LoadSoundFromWave(w);
    UnloadWave(w);
    return snd;
}
#endif

static void audioInit(void)
{
    InitAudioDevice();
    if (!IsAudioDeviceReady())
    {
        TraceLog(LOG_WARNING, "CAVE audio device unavailable");
        return;
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_spring_wav, (int)sizeof(audio_spring_wav));
        if (IsWaveValid(w))
        {
            sJump = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sJump)) { SetSoundVolume(sJump, 0.55f); jumpOk = 1; }
        }
    }
    {
        Wave w = LoadWaveFromMemory(".wav", audio_coin_wav, (int)sizeof(audio_coin_wav));
        if (IsWaveValid(w))
        {
            sCoin = LoadSoundFromWave(w);
            UnloadWave(w);
            if (IsSoundValid(sCoin)) { SetSoundVolume(sCoin, 0.65f); coinOk = 1; }
        }
    }
#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)
    sThunder = genThunderSound();
    if (IsSoundValid(sThunder)) { SetSoundVolume(sThunder, sfxEnabled? 0.80f : 0.0f); thunderOk = 1; }
#endif
#if defined(CAVE_VITA)
    bgm = LoadMusicStreamFromMemory(".ogg", audio_creepy_cavern_ogg, (int)audio_creepy_cavern_ogg_size);
#else
    bgm = LoadMusicStreamFromMemory(".xm", audio_creepy_cavern_xm, (int)sizeof(audio_creepy_cavern_xm));
#endif
    if (IsMusicValid(bgm))
    {
        SetMusicVolume(bgm, musicEnabled? 0.5f : 0.0f);
        if (musicEnabled) PlayMusicStream(bgm);
        musicOk = 1;
    }
#if defined(CAVE_VITA)
    TraceLog(LOG_INFO, "CAVE audio jump=%d coin=%d music=%d thunder=%d bytes=%d",
             jumpOk, coinOk, musicOk, thunderOk, (int)audio_creepy_cavern_ogg_size);
#else
    TraceLog(LOG_INFO, "CAVE audio jump=%d coin=%d music=%d thunder=%d xmBytes=%d",
             jumpOk, coinOk, musicOk, thunderOk, (int)sizeof(audio_creepy_cavern_xm));
#endif
}

static void audioClose(void)
{
    if (musicOk) { StopMusicStream(bgm); UnloadMusicStream(bgm); musicOk = 0; }
    if (jumpOk) { UnloadSound(sJump); jumpOk = 0; }
    if (coinOk) { UnloadSound(sCoin); coinOk = 0; }
    if (thunderOk) { UnloadSound(sThunder); thunderOk = 0; }
    CloseAudioDevice();
}

/* ------------------------------------------------------------------------------------------
 * HUD (screen pixels)
 * ---------------------------------------------------------------------------------------- */

static void hudInit(void)
{
    Font font = GetFontDefault();
    if (font.texture.id == 0) return;
    hudTitleShId = PSP_TextCacheCreate(font, "JUNGLE CAVE", (Vector2){ 11.0f, 9.0f }, 12.0f, 1.2f,
                                       (Color){ 10, 12, 18, 150 });
    hudTitleId = PSP_TextCacheCreate(font, "JUNGLE CAVE", (Vector2){ 10.0f, 8.0f }, 12.0f, 1.2f,
                                     (Color){ 244, 230, 188, 205 });
    hudSubShId = PSP_TextCacheCreate(font, "SPELUNKY CAVE EXPLORER", (Vector2){ 11.0f, 22.0f }, 7.0f, 0.5f,
                                     (Color){ 10, 12, 18, 130 });
    hudSubId = PSP_TextCacheCreate(font, "SPELUNKY CAVE EXPLORER", (Vector2){ 10.0f, 21.0f }, 7.0f, 0.5f,
                                   (Color){ 218, 210, 182, 160 });
}

static void drawHud(float t, int frame)
{
    // compact transparent title, top-left over the scene (no plate)
    if (hudTitleShId >= 0) PSP_TextCacheReplay(hudTitleShId);
    if (hudTitleId >= 0) PSP_TextCacheReplay(hudTitleId);
    if (hudSubShId >= 0) PSP_TextCacheReplay(hudSubShId);
    if (hudSubId >= 0) PSP_TextCacheReplay(hudSubId);

    // status panel
    DrawRectangle(330, 6, 140, 72, (Color){ 8, 12, 20, 160 });
    DrawRectangleLines(330, 6, 140, 72, (Color){ 156, 142, 96, 130 });
    DrawText(TextFormat("CAVE %02d", levelNo), 340, 11, 10, (Color){ 255, 232, 176, 240 });
    DrawText(TextFormat("CHICKS %02d/%02d", chicksGot, chicksTotal), 340, 25, 10, (Color){ 250, 226, 140, 240 });
    DrawText(TextFormat("POTIONS %02d", potionsGot), 340, 39, 10, (Color){ 222, 178, 248, 235 });
    DrawText(TextFormat("SCORE %05d", runScore), 340, 53, 10, (Color){ 255, 236, 176, 240 });
#if defined(CAVE_PLAYOS)
    DrawText(TextFormat("%d FPS", (int)(playos_hud_fps + 0.5f)), 420, 11, 10, (Color){ 210, 196, 156, 210 });
#else
    DrawText(TextFormat("%d FPS", GetFPS()), 420, 11, 10, (Color){ 210, 196, 156, 210 });
#endif

    // cave intro
    if ((levelMsgT < 1.2f) && !levelComplete)
    {
        int a = (int)(255.0f*clampf(levelMsgT/0.2f, 0.0f, 1.0f));
        DrawText(TextFormat("CAVE %d", levelNo), 200, 60, 18, (Color){ 255, 240, 190, (unsigned char)a });
    }

    // completion overlay
    if (levelComplete)
    {
        DrawRectangle(0, 88, VW*S, 96, (Color){ 6, 10, 18, 190 });
        DrawRectangleLines(52, 94, 376, 84, (Color){ 226, 196, 112, 190 });
        DrawText("ALL CHICKS FOUND!", 146, 102, 20, (Color){ 255, 232, 150, 255 });
        DrawText(TextFormat("CAVE %d COMPLETE   POTIONS %02d   SCORE %05d", levelNo, potionsGot, runScore),
                 112, 132, 10, (Color){ 240, 230, 200, 240 });
        if (((frame/15) & 1) == 0)
#if defined(CAVE_PLAYOS)
            DrawText("A / START: NEXT CAVE", 164, 150, 10, (Color){ 255, 236, 180, 230 });
#else
            DrawText("X / START: NEXT CAVE", 164, 150, 10, (Color){ 255, 236, 180, 230 });
#endif
    }
    (void)t;
}

/* ------------------------------------------------------------------------------------------
 * Title screen: rock-lettered "CREEPY CRAWLER" logo texture, a wall torch attached to its
 * right end with a trembling radial light + additive glow, rising embers, and the menu
 * (START GAME / OPTIONS / CREDITS / HIGH SCORE).
 * ---------------------------------------------------------------------------------------- */

#define TITLE_W 256
#define TITLE_H 64
static Texture2D titleTex = { 0 };

// soft tileable mist layer for the title/credits backdrop (RGBA; 128x48 PSP baseline,
// 256x96 PlayOS/Vita; PSP polish keeps 128x48 because 256x64 drops the title to 54.01 fps;
// stretched to 512x60-90 bands and drawn with alpha blending behind the logo/menu)
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA)
    #define FOG_W 256
    #define FOG_H 96
#else
    #define FOG_W 128
    #define FOG_H 48
#endif
static Texture2D fogTex = { 0 };

static float fogLattice(int ix, int iy, int period, unsigned int seed)
{
    ix = ((ix % period) + period) % period;
    unsigned int h = hash32((unsigned int)ix*374761393u ^ (unsigned int)iy*668265263u ^ seed);
    return (float)(h & 0xFFFFu)/65535.0f;
}

static float fogNoise2(float x, float y, int period, unsigned int seed)
{
    float xi = floorf(x), yi = floorf(y);
    int ix = (int)xi, iy = (int)yi;
    float fx = x - xi, fy = y - yi;
    float ux = fx*fx*fx*(fx*(fx*6.0f - 15.0f) + 10.0f);
    float uy = fy*fy*fy*(fy*(fy*6.0f - 15.0f) + 10.0f);
    float a = fogLattice(ix, iy, period, seed);
    float b = fogLattice(ix + 1, iy, period, seed);
    float c = fogLattice(ix, iy + 1, period, seed);
    float d = fogLattice(ix + 1, iy + 1, period, seed);
    float t = a + (b - a)*ux;
    float u = c + (d - c)*ux;
    return t + (u - t)*uy;
}

static void buildFogTexture(void)
{
    Image img = GenImageColor(FOG_W, FOG_H, BLANK);
    Color *p = (Color *)img.data;
    for (int y = 0; y < FOG_H; y++)
        for (int x = 0; x < FOG_W; x++)
        {
            float u = (float)x/(float)FOG_W, v = (float)y/(float)FOG_H;
            float n = 0.55f*fogNoise2(u*4.0f, v*2.4f, 4, 0x51u)
                    + 0.30f*fogNoise2(u*8.0f, v*4.8f, 8, 0x77u)
                    + 0.15f*fogNoise2(u*16.0f, v*7.2f, 16, 0x99u);
            float edge = sinf(v*3.14159265f);
            float a = clampf((n - 0.26f)*2.1f, 0.0f, 1.0f)*edge;
            p[y*FOG_W + x] = (Color){ 190, 206, 228, (unsigned char)(a*255.0f) };
        }
    fogTex = LoadTextureFromImage(img);
    SetTextureFilter(fogTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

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

static const char *const *titleGlyph(char ch)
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

static void buildTitleTexture(void)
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
    PSP_SetTextureFormat(PSP_TEXTURE_5551);
    titleTex = LoadTextureFromImage(img);
    PSP_SetTextureFormat(PSP_TEXTURE_8888);
    SetTextureFilter(titleTex, TEXTURE_FILTER_POINT);
    UnloadImage(img);
}

#if defined(CAVE_PLAYOS) || defined(CAVE_VITA) || defined(CAVE_PSP_POLISH)
static Texture2D vignetteTex = { 0 };

static void buildPlayosVignetteTexture(void)
{
#if defined(CAVE_PSP_POLISH)
    const int w = 64, h = 32;
#else
    const int w = 64, h = 36;
#endif
    Image img = GenImageColor(w, h, BLANK);
    Color *p = (Color *)img.data;
    if (p != NULL)
    {
        for (int y = 0; y < h; y++)
        {
            for (int x = 0; x < w; x++)
            {
                float dx = ((float)x + 0.5f)/(float)w*2.0f - 1.0f;
                float dy = ((float)y + 0.5f)/(float)h*2.0f - 1.0f;
                float d = sqrtf(dx*dx*0.85f + dy*dy);
                float a = clampf((d - 0.55f)/0.75f, 0.0f, 1.0f);
                a = a*a;
                p[y*w + x] = (Color){ 4, 7, 14, (unsigned char)(a*90.0f + 0.5f) };
            }
        }
    }
    vignetteTex = LoadTextureFromImage(img);
    SetTextureFilter(vignetteTex, TEXTURE_FILTER_BILINEAR);
    UnloadImage(img);
}

/* soft screen-edge vignette over the visible logical bounds (after lighting) */
static void drawPlayosVignette(void)
{
    if (vignetteTex.id == 0) return;
#if defined(CAVE_PLAYOS)
    float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
    cave_playos_screen_bounds(&x0, &y0, &x1, &y1);
#else
    const float x0 = 0.0f, y0 = 0.0f, x1 = (float)(VW*S), y1 = (float)(VH*S);
#endif
    DrawTexturePro(vignetteTex, (Rectangle){ 0.0f, 0.0f, (float)vignetteTex.width, (float)vignetteTex.height },
                   (Rectangle){ x0, y0, x1 - x0, y1 - y0 }, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
}

/* deterministic drifting dust motes in the lit cave air (PlayOS/Vita polish) */
static void drawPlayosDust(float t)
{
#if CAVE_LIGHTS
    BeginBlendMode(BLEND_ADDITIVE);
    for (int i = 0; i < 36; i++)
    {
        float r1 = hf((unsigned)i, 401u);
        float r2 = hf((unsigned)i, 409u);
        float r3 = hf((unsigned)i, 419u);
        float x = r1*480.0f + 14.0f*sinf(t*(0.21f + 0.17f*r3) + r2*6.3f);
        float y = r2*272.0f - 9.0f*fmodf(t*(0.10f + 0.08f*r3) + r1, 1.0f) + 6.0f*sinf(t*(0.33f + 0.2f*r1) + r3*5.1f);
        int px = (int)floorf(x);
        int py = (int)floorf(y);
        if ((px < 0) || (px >= 479) || (py < 0) || (py >= 271)) continue;
        float tw = 0.5f + 0.5f*sinf(t*(0.9f + 1.3f*r3) + r1*10.0f);
        unsigned char a = (unsigned char)(22.0f + 46.0f*tw);
        DrawRectangle(px, py, 1, 1, (Color){ 255, 224, 176, a });
    }
    EndBlendMode();
#else
    (void)t;
#endif
}
#endif

#if !defined(CAVE_TEST)
static int menuSel = 0, optSel = 0;
static float creditsScroll = 0.0f;
static float creditsIntro = 0.0f;
static int creditsFontSmooth = 0;
static float titleWindTravel = 0.0f;
#define CREDITS_INTRO_DUR 0.75f

#if CAVE_INTERP
static float rTitleWindTravel, rCreditsIntro, rCreditsScroll;
static float rprevCreditsIntro, rprevCreditsScroll, rprevTitleWindTravel;
static void render_title_snapshot(void)
{
    rprevCreditsIntro = creditsIntro;
    rprevCreditsScroll = creditsScroll;
    rprevTitleWindTravel = titleWindTravel;
}
static void render_title_prepare(float a, int lerpOk)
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

static void updateTitle(float dt, const CaveInput *in, float t)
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
            if ((strike > lastStrike) && thunderOk && sfxEnabled) PlaySound(sThunder);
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
#if defined(CAVE_VITA)
        if (back)
        {
            TraceLog(LOG_INFO, "CAVE quit requested");
            v2d_request_close();
            return;
        }
#endif
        if (up) { menuSel = (menuSel + 3) & 3; if (coinOk && sfxEnabled) PlaySound(sCoin); }
        if (down) { menuSel = (menuSel + 1) & 3; if (coinOk && sfxEnabled) PlaySound(sCoin); }
        if (confirm)
        {
            if (menuSel == 0) { startNewRun(); return; }
            else if (menuSel == 1) { optSel = 0; gameState = GS_OPTIONS; }
            else if (menuSel == 2) { creditsScroll = 0.0f; creditsIntro = 0.0f; gameState = GS_CREDITS; }
            else gameState = GS_HIGHSCORE;
            if (coinOk && sfxEnabled) PlaySound(sCoin);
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
        if (up) { optSel = (optSel + 2) % 3; if (coinOk && sfxEnabled) PlaySound(sCoin); }
        if (down) { optSel = (optSel + 1) % 3; if (coinOk && sfxEnabled) PlaySound(sCoin); }
        int toggle = ((optSel < 2) && (left || right));
        if (confirm)
        {
            if (optSel == 0) toggle = 1;
            else if (optSel == 1) toggle = 1;
            else { gameState = GS_TITLE; return; }
        }
        if (toggle)
        {
            if (optSel == 0) musicEnabled = !musicEnabled;
            else sfxEnabled = !sfxEnabled;
            applyAudioSettings();
            if (coinOk && sfxEnabled) PlaySound(sCoin);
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

static void drawTitleScreen(float t, int frame)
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
    // and moves along with the same quake translation (fx, fy)
    float env = 0.78f + 0.22f*sinf(t*0.9f + 0.4f);
    int qx = (int)floorf(env*(1.7f*sinf(t*3.4f) + 0.8f*sinf(t*6.7f + 1.3f)) + 0.5f);
    int qy = (int)floorf(env*(1.2f*sinf(t*4.1f + 0.5f) + 0.55f*sinf(t*7.9f + 2.1f)) + 0.5f);
    float fx = (float)qx, fy = (float)qy + logoSlideY;
    // wind pushes the whole logo downwind and adds a small flutter in strong gusts
    fx += wind*2.6f;
    fy += wind*0.8f + ((windAbs > 0.55f)? 0.8f*sinf(t*24.0f)*(windAbs - 0.55f) : 0.0f);

    const float tX = 382.0f + fx, tY = 105.0f + fy;
    if (logoOn)
    {
        // line 1 of the rock logo: "CREEPY" (smaller 6 px stones, tightened so letters nearly
        // touch, seated on top of CRAWLER and quaking with it)
        if (titleTex.id != 0)
        {
            for (int ci = 0; ci < 6; ci++) titleLetter(0, ci, fx, fy);
        }
        // vegetation + skeletons resting on the "CREEPY" rock letters, following the tilt of
        // the letter they sit on and the shared quake
        titleSpriteOn(0, 0, rcMoss[0], 144.0f, 38.0f, fx, fy);                    // moss on C
        titleSpriteOn(0, 1, rcMoss[1], 174.0f, 38.0f, fx, fy);                    // moss on R
        titleSpriteOn(0, 2, rcGrass[0], 205.0f, 14.0f, fx, fy);                   // grass tuft on first E
        titleSpriteOn(0, 5, rcSkel[0], 298.0f, 22.0f, fx, fy);                    // skeleton lying across Y
        // chains from the two ceiling ledges down to CRAWLER's C and final R (drawn behind
        // the rock letters; follow the quake with the letters)
        {
            float ctx, cty, rtx, rty;
            titleLetterTop(1, 0, fx, fy, &ctx, &cty);
            titleLetterTop(1, 6, fx, fy, &rtx, &rty);
            drawTitleChain(108.0f, 18.0f + logoSlideY, ctx, cty);
            drawTitleChain(402.0f, 18.0f + logoSlideY, rtx, rty);
        }
        if (titleTex.id != 0)
        {
            for (int ci = 0; ci < 7; ci++) titleLetter(1, ci, fx, fy);
        }
        titleSpriteOn(1, 0, rcMoss[0], 94.0f, 94.0f, fx, fy);                      // moss on C
        titleSpriteOn(1, 3, rcMoss[1], 220.0f, 94.0f, fx, fy);                     // moss on W
        titleSpriteOn(1, 4, rcVine[1], 260.0f, 92.0f, fx, fy);                     // vine over L
        titleSpriteOn(1, 5, rcGrass[1], 306.0f, 62.0f, fx, fy);                    // fern on E
        titleSpriteOn(1, 6, rcMoss[0], 346.0f, 94.0f, fx, fy);                     // moss on last R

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
        PspLight2D tl[4];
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
        rlpspBeginLight2D(&lightTarget, amb);
        rlpspDrawLight2D(&lightTarget, tl, tn);
        rlpspEndLight2D(&lightTarget);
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
#if defined(CAVE_PLAYOS)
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
#if defined(CAVE_PLAYOS)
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
#if defined(CAVE_PLAYOS)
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
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA) || defined(CAVE_PSP_POLISH)
    drawPlayosVignette();
    drawPlayosDust(t);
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
#if defined(CAVE_PLAYOS)
            "BUILT ON RAYLIB 6.0 - PLAYOS SDK",
#else
            "BUILT ON RAYLIB-PSP - NATIVE PSPGU",
#endif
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
        for (int i = 0; i < 3; i++)
        {
            int y = 136 + i*22;
            int sel = (i == optSel);
            char line[32];
            if (i == 0) snprintf(line, sizeof(line), "MUSIC      %s", musicEnabled? "ON" : "OFF");
            else if (i == 1) snprintf(line, sizeof(line), "SOUND FX   %s", sfxEnabled? "ON" : "OFF");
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

/* ------------------------------------------------------------------------------------------
 * Input
 * ---------------------------------------------------------------------------------------- */

#if !defined(CAVE_TEST) && !defined(TITLE_TEST)
static CaveInput readInput(void)
{
    CaveInput in = { 0 };
    in.left = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_LEFT);
    in.right = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_RIGHT);
    in.up = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_UP);
    in.down = IsGamepadButtonDown(0, GAMEPAD_BUTTON_LEFT_FACE_DOWN);
    in.jumpPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    in.jumpHeld = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    in.shootHeld = IsGamepadButtonDown(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
    in.nextPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) ||
                     IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
    in.backPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
                     IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
    float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
    if (fabsf(ax) < STICK_DEADZONE) ax = 0.0f;
    else ax = ((ax > 0.0f)? 1.0f : -1.0f)*(fabsf(ax) - STICK_DEADZONE)/(1.0f - STICK_DEADZONE);
    in.analogX = clampf(ax, -1.0f, 1.0f);
    return in;
}
#if CAVE_INTERP
/* same input sample, with button-press edges latched across render frames */
static CaveInput readInputLatched(int jumpP, int nextP, int backP)
{
    CaveInput in = readInput();
    in.jumpPressed = jumpP;
    in.nextPressed = nextP;
    in.backPressed = backP;
    return in;
}
#endif
#endif

#if defined(CAVE_TEST)
static CaveInput testInput(int frame)
{
    CaveInput in = { 0 };
    if ((frame >= 5) && (frame <= 8)) in.shootHeld = 1;                 // break tutorial pot
    if ((frame >= 20) && (frame <= 70)) in.right = 1;                   // grab potion, chick, pot drop
    if ((frame >= 75) && (frame <= 84)) in.left = 1;                    // back to rope column
    if ((frame >= 88) && (frame <= 135)) in.up = 1;                     // attach + climb rope
    if (frame == 140) { in.jumpPressed = 1; in.jumpHeld = 1; }          // jump off onto ledge
    if ((frame >= 140) && (frame <= 151)) in.right = 1;
    if ((frame >= 165) && (frame <= 185)) in.right = 1;                 // walk to wall on ledge
    if ((frame >= 195) && (frame <= 198)) in.shootHeld = 1;             // bullet dies on wall
    if ((frame >= 210) && (frame <= 227)) in.left = 1;                  // walk off ledge, fall
    if ((frame >= 255) && (frame <= 300)) in.up = 1;                    // re-attach + climb
    if ((frame >= 305) && (frame <= 308)) in.shootHeld = 1;             // bullet flies left
    if (frame == 315) { in.jumpPressed = 1; in.jumpHeld = 1; }          // jump off rope
    if (frame == 365) { in.jumpPressed = 1; in.jumpHeld = 1; }          // next cave (complete)
    if ((frame >= 400) && (frame <= 540)) in.right = 1;                 // walk through cave 2 doorway
    return in;
}

static void testForceCollectAll(void)
{
    for (int i = 0; i < chickN; i++)
    {
        if (chicks[i].taken) continue;
        chicks[i].taken = 1;
        chicksGot++;
    }
    TraceLog(LOG_INFO, "CAVE TEST force-collect chicks=%d/%d", chicksGot, chicksTotal);
}
#endif

#if defined(TITLE_TEST)
static CaveInput titleTestInput(int frame)
{
    CaveInput in = { 0 };
    if (frame == 10) in.down = 1;                    // START GAME -> OPTIONS
    if (frame == 20) in.jumpPressed = 1;             // open OPTIONS
    if (frame == 30) in.down = 1;                    // -> SOUND FX
    if (frame == 40) in.jumpPressed = 1;             // toggle SOUND FX OFF
    if (frame == 50) in.down = 1;                    // -> BACK
    if (frame == 60) in.jumpPressed = 1;             // back to title
    if (frame == 70) in.down = 1;                    // -> CREDITS
    if (frame == 80) in.jumpPressed = 1;             // open CREDITS
    if (frame == 95) in.jumpPressed = 1;             // back to title
    if (frame == 100) in.down = 1;                   // -> HIGH SCORE
    if (frame == 110) in.jumpPressed = 1;            // open HIGH SCORE
    if (frame == 125) in.jumpPressed = 1;            // back to title
    if (frame == 127) in.down = 1;                   // -> START GAME
    if (frame == 130) in.jumpPressed = 1;            // start the run
    return in;
}
#endif

#if defined(CAVE_PLAYOS)
static int playos_bg = 0;
static int playos_quit = 0;

static void playos_audio_set_active(int active)
{
    if (active)
    {
        SetMasterVolume(1.0f);
        if (musicOk && musicEnabled) ResumeMusicStream(bgm);
    }
    else
    {
        if (musicOk && musicEnabled) PauseMusicStream(bgm);
        SetMasterVolume(0.0f);
    }
}

static void playos_handle_lifecycle(void)
{
    PlayOSLifecycleEvent ev;
    while (playos_lifecycle_poll(&ev) == 1)
    {
        const char *name = "UNKNOWN";
        switch (ev)
        {
            case PLAYOS_LIFECYCLE_FOREGROUND: name = "FOREGROUND"; break;
            case PLAYOS_LIFECYCLE_BACKGROUND: name = "BACKGROUND"; break;
            case PLAYOS_LIFECYCLE_SUSPEND: name = "SUSPEND"; break;
            case PLAYOS_LIFECYCLE_RESUME: name = "RESUME"; break;
            case PLAYOS_LIFECYCLE_TERMINATE: name = "TERMINATE"; break;
            default: break;
        }
        TraceLog(LOG_INFO, "CAVE lifecycle event=%s", name);
        switch (ev)
        {
            case PLAYOS_LIFECYCLE_FOREGROUND:
            case PLAYOS_LIFECYCLE_RESUME:
                if (playos_bg)
                {
                    playos_bg = 0;
                    playos_audio_set_active(1);
                }
                break;
            case PLAYOS_LIFECYCLE_BACKGROUND:
                if (!playos_bg)
                {
                    playos_bg = 1;
                    playos_audio_set_active(0);
                }
                break;
            case PLAYOS_LIFECYCLE_SUSPEND:
                saveHighScore();
                if (!playos_bg)
                {
                    playos_bg = 1;
                    playos_audio_set_active(0);
                }
                break;
            case PLAYOS_LIFECYCLE_TERMINATE:
                playos_quit = 1;
                break;
            default:
                break;
        }
    }
}
#endif

/* ------------------------------------------------------------------------------------------
 * main
 * ---------------------------------------------------------------------------------------- */

static void renderScene(float tDraw, int frame)
{
    BeginDrawing();
#if defined(CAVE_PLAYOS) && CAVE_POST
        if (cave_playos_post_active()) cave_playos_post_begin();
        else ClearBackground((Color){ 5, 7, 12, 255 });
#elif defined(CAVE_VITA) && CAVE_POST
        if (vita_post_active()) vita_post_begin();
        else ClearBackground((Color){ 5, 7, 12, 255 });
#else
        ClearBackground((Color){ 5, 7, 12, 255 });
#endif
#if defined(CAVE_TEST)
#if defined(CAVE_VITA)
        BeginMode2D(vita_screen_camera());
        drawBackdrop();
        EndMode2D();
        drawWorld(tDraw);
        BeginMode2D(vita_screen_camera());
        drawLighting(tDraw);
        drawPlayosVignette();
        drawPlayosDust(tDraw);
        drawHud(tDraw, frame);
        EndMode2D();
#elif defined(CAVE_PLAYOS)
        BeginMode2D(cave_playos_screen_camera());
        drawBackdrop();
        EndMode2D();
        drawWorld(tDraw);
        BeginMode2D(cave_playos_screen_camera());
        drawLighting(tDraw);
        drawPlayosVignette();
        drawPlayosDust(tDraw);
        drawHud(tDraw, frame);
        EndMode2D();
#else
        drawBackdrop();
        drawWorld(tDraw);
        drawLighting(tDraw);
#if defined(CAVE_PSP_POLISH)
        drawPlayosVignette();
        drawPlayosDust(tDraw);
#endif
        drawHud(tDraw, frame);
#endif
#else
        if (gameState == GS_PLAY)
        {
#if defined(CAVE_VITA)
            BeginMode2D(vita_screen_camera());
            drawBackdrop();
            EndMode2D();
            drawWorld(tDraw);
            BeginMode2D(vita_screen_camera());
            drawLighting(tDraw);
            drawPlayosVignette();
            drawPlayosDust(tDraw);
            drawHud(tDraw, frame);
            EndMode2D();
#elif defined(CAVE_PLAYOS)
            BeginMode2D(cave_playos_screen_camera());
            drawBackdrop();
            EndMode2D();
            drawWorld(tDraw);
            BeginMode2D(cave_playos_screen_camera());
            drawLighting(tDraw);
            drawPlayosVignette();
            drawPlayosDust(tDraw);
            drawHud(tDraw, frame);
            EndMode2D();
#else
            drawBackdrop();
            drawWorld(tDraw);
            drawLighting(tDraw);
#if defined(CAVE_PSP_POLISH)
            drawPlayosVignette();
            drawPlayosDust(tDraw);
#endif
            drawHud(tDraw, frame);
#endif
        }
        else
        {
#if defined(CAVE_VITA)
            BeginMode2D(vita_screen_camera());
            drawTitleScreen(tDraw, frame);
            EndMode2D();
#elif defined(CAVE_PLAYOS)
            BeginMode2D(cave_playos_screen_camera());
            drawTitleScreen(tDraw, frame);
            EndMode2D();
#else
            drawTitleScreen(tDraw, frame);
#endif
        }
#endif
#if defined(CAVE_PLAYOS) && CAVE_POST
    if (cave_playos_post_active()) cave_playos_post_end();
#elif defined(CAVE_VITA) && CAVE_POST
    if (vita_post_active()) vita_post_end();
#endif
    EndDrawing();

#if defined(CAVE_VITA) && defined(CAVE_VITA_SHOTS)
    {
        const char *shot = NULL;
#if defined(CAVE_TEST)
        if (frame == 0) shot = "cave_gp_000.png";
        else if (frame == 60) shot = "cave_gp_060.png";
        else if (frame == 150) shot = "cave_gp_150.png";
        else if (frame == 300) shot = "cave_gp_300.png";
        else if (frame == 599) shot = "cave_gp_599.png";
        else if (frame == 340) shot = "cave_complete_340.png";
        else if (frame == 365) shot = "cave_complete_365.png";
#elif defined(TITLE_TEST)
        if (frame == 5) shot = "cave_title_005.png";
        else if (frame == 25) shot = "cave_options_025.png";
        else if (frame == 85) shot = "cave_credits_085.png";
        else if (frame == 115) shot = "cave_highscore_115.png";
        else if (frame == 131) shot = "cave_play_131.png";
#else
        if (frame == 30) shot = "cave_title_030.png";
        else if (frame == 120) shot = "cave_title_120.png";
#endif
        if (shot != NULL) v2d_screenshot(shot);
    }
#endif

#if defined(CAVE_TEST)
    if (((frame % 60) == 0) || (frame == 599))
        TraceLog(LOG_INFO, "CAVE TEST frame=%d pos=(%.1f,%.1f) ground=%d rope=%d chicks=%d/%d potions=%d pots=%d bullets=%d level=%d complete=%d l0=%.0f/%d,%d score=%d",
                 frame, plX, plY, grounded, onRope, chicksGot, chicksTotal, potionsGot, potsBroken,
                 bulletsActiveCount(), levelNo, levelComplete, dbgLightR, dbgLightG, dbgLightB, runScore);
#endif
}

int main(void)
{
#if defined(CAVE_PLAYOS)
    {
        /* desktop testing: CAVE_WINDOW=1920x1080 reproduces the device letterbox;
         * the PlayOS backend ignores the request and uses the fullscreen surface */
        int winW = VW*S, winH = VH*S;
        const char *ws = getenv("CAVE_WINDOW");
        int ew = 0, eh = 0;
        if ((ws != NULL) && (sscanf(ws, "%dx%d", &ew, &eh) == 2) && (ew > 0) && (eh > 0))
        {
            winW = ew; winH = eh;
        }
        InitWindow(winW, winH, "jungle cave");
    }
#else
    InitWindow(VW*S, VH*S, "jungle cave");
#endif
    PSP_PROFILE_SELF_REPORT("psp_2d_jungle_cave");
#if defined(CAVE_VITA)
    SetExitKey(KEY_NULL);
    v2d_set_input_deadzone(0.0f);
    TraceLog(LOG_INFO, "CAVE vita v2d=%s build=%s", v2d_version(), v2d_build_id());
#if CAVE_POST
    vita_post_init();
#endif
#elif defined(CAVE_PLAYOS)
    SetExitKey(KEY_NULL);
    cave_playos_install_signals();
    cave_playos_set_pacing(VSYNC);
    cave_playos_log_startup();
#if CAVE_POST
    cave_playos_post_init();
#endif
#endif
#if defined(PSP_CLOCK_MHZ) && (PSP_CLOCK_MHZ > 0)
    scePowerSetClockFrequency(PSP_CLOCK_MHZ, PSP_CLOCK_MHZ, PSP_CLOCK_MHZ/2);
#endif
    PSP_SetVsync(VSYNC);
#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)
    SetTargetFPS(0);
#endif

#if defined(CAVE_VITA)
    double bootL0 = GetTime();
#endif
#if CAVE_LIGHTS
    lightTarget = rlpspLoadLight2DTarget(CAVE_LIGHT_DOWNSCALE);
    lightReady = lightTarget.ready || (lightTarget.falloff.id != 0);
    buildGlowTexture();
#endif
#if defined(CAVE_VITA)
    double bootT0 = GetTime();
    TraceLog(LOG_INFO, "BOOT lights RT/glow/falloff %.1f ms", (bootT0 - bootL0)*1000.0);
#endif
    validateTemplates();
    buildAtlas();
    buildTitleTexture();
    buildFogTexture();
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA) || defined(CAVE_PSP_POLISH)
    buildPlayosVignetteTexture();
#endif
    buildBackdropTextures();
    hudInit();
    audioInit();
    loadHighScore();
    applyAudioSettings();
#if defined(CAVE_VITA)
    double bootT1 = GetTime();
    TraceLog(LOG_INFO, "BOOT atlas/title/fog/vignette/backdrop/hud/audio %.1f ms", (bootT1 - bootT0)*1000.0);
#endif

#if defined(CAVE_FIXED_SEED)
    unsigned int seed = (unsigned int)(CAVE_FIXED_SEED);
#else
    unsigned int seed = (unsigned int)((long long)(GetTime()*1000000.0))*2654435761u;
    seed ^= (unsigned int)(uintptr_t)&seed;
    seed ^= 0xC0FFEE11u;
#endif
    if (seed == 0u) seed = 1u;
    bootSeed = seed;
    levelNo = 1;
    caveGenerate(bootSeed);
#if defined(CAVE_VITA)
    TraceLog(LOG_INFO, "BOOT level gen %.1f ms", (GetTime() - bootT1)*1000.0);
#endif
#if defined(CAVE_TEST)
    gameState = GS_PLAY;
#else
    gameState = GS_TITLE;
#endif
    // title backdrop scrolls sub-pixel (bilinear); gameplay keeps crisp point filtering
    setBackdropFilter((gameState == GS_PLAY)? 0 : 1);
    TraceLog(LOG_INFO, "CAVE boot seed=%08x", bootSeed);
#if CAVE_LIGHTS
    TraceLog(LOG_INFO, "CAVE lights ready=%d %dx%d downscale=%d fallback=%d lights=%d glow=%u",
             lightTarget.ready, lightTarget.width, lightTarget.height, lightTarget.downscale,
             (lightTarget.ready? 0 : 1), torchN, glowTex.id);
#endif

    PspCountersReset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
#if defined(CAVE_PLAYOS)
    double lastFrameLogT = GetTime();
#endif
    int interpMode = 0;
#if CAVE_INTERP && (FRAMES == 0) && !defined(CAVE_TEST) && !defined(TITLE_TEST)
  #if defined(CAVE_PLAYOS)
    interpMode = (VSYNC != 0) && (cave_playos_pacing_target() > 60);
  #elif defined(CAVE_VITA)
    interpMode = (VSYNC != 0);
  #endif
#endif
    double accTime = 0.0;
    double lastTickWall = GetTime();
    int pendingJump = 0, pendingNext = 0, pendingBack = 0;
    int presentFrames = 0;
    double lastPresentT = GetTime();
    int droppedTicks = 0;
#if CAVE_INTERP
    render_prev_snapshot();
#endif
    if (interpMode && (FRAMES <= 0))
        TraceLog(LOG_INFO, "INTERP mode=on (logic 60 Hz, render interpolated)");

    for (;;)
    {
        if ((FRAMES > 0) && (frame >= FRAMES)) break;
#if defined(CAVE_PLAYOS)
        playos_handle_lifecycle();
        if (playos_quit || cave_playos_quit_requested()) break;
        if (playos_bg)
        {
            BeginDrawing();
            ClearBackground((Color){ 5, 7, 12, 255 });
            EndDrawing();
            WaitTime(0.05f);
            lastFrameLogT = GetTime();
            lastTickWall = GetTime();
            accTime = 0.0;
            pendingJump = pendingNext = pendingBack = 0;
#if CAVE_INTERP
            render_prev_snapshot();
#endif
            continue;
        }
        if (WindowShouldClose()) break;
#elif defined(CAVE_VITA)
        if (WindowShouldClose()) break;
#endif
        int ticks = 1;
        float alpha = 1.0f;
        if (interpMode)
        {
            double nowWall = GetTime();
            accTime += nowWall - lastTickWall;
            lastTickWall = nowWall;
            if (accTime > 0.1) accTime = 0.1;
            const double tickDt = 1.0/60.0;
            ticks = (int)(accTime/tickDt);
            if (ticks > 2) { droppedTicks += ticks - 2; ticks = 2; }
            accTime -= (double)ticks*tickDt;
            if (accTime < 0.0) accTime = 0.0;
            alpha = (float)(accTime/tickDt);
            if (alpha < 0.0f) alpha = 0.0f;
            else if (alpha > 1.0f) alpha = 1.0f;
#if defined(CAVE_VITA)
            PollInputEvents();
#endif
            pendingJump |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            pendingNext |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) ||
                           IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
            pendingBack |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
                           IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
        }
        for (int ti = 0; ti < ticks; ti++)
        {
            int tickFrame = frame;
            const float dt = 1.0f/60.0f;
            const float t = (float)tickFrame/60.0f;
            CaveInput in;
#if defined(CAVE_TEST)
            (void)t;
#endif
#if CAVE_INTERP
            if (interpMode) render_prev_snapshot();
#endif
#if defined(CAVE_TEST)
            in = testInput(tickFrame);
            if (tickFrame == 340) testForceCollectAll();
            updateGame(dt, &in);
            if (!camInit) updateCamera(dt);
#else
#if defined(TITLE_TEST)
            in = titleTestInput(tickFrame);
#else
#if defined(CAVE_VITA)
            if (!interpMode) PollInputEvents();
#endif
#if CAVE_INTERP
            if (interpMode)
            {
                in = readInputLatched(pendingJump, pendingNext, pendingBack);
                pendingJump = pendingNext = pendingBack = 0;
            }
            else
#endif
            {
                in = readInput();
            }
#endif
            if (gameState == GS_PLAY) updateGame(dt, &in);
            else updateTitle(dt, &in, t);
            if ((gameState == GS_PLAY) && !camInit) updateCamera(dt);
            if (((tickFrame % 10) == 9) || (tickFrame == 0))
            {
#if defined(TITLE_TEST)
                TraceLog(LOG_INFO, "TITLE TEST frame=%d state=%d menu=%d opt=%d music=%d sfx=%d level=%d score=%d",
                         tickFrame, gameState, menuSel, optSel, musicEnabled, sfxEnabled, levelNo, runScore);
#endif
            }
#endif
            if (musicOk && musicEnabled) UpdateMusicStream(bgm);
            frame++;
#if CAVE_INTERP
            if (interpMode && !camInit) render_prev_snapshot();
#endif
            if ((tickFrame % 60) == 59)
            {
#if defined(CAVE_PLAYOS)
                /* measure the last 60 logic frames by wall clock (raylib's GetFPS is a
                 * 30-sample average that reads low when sampled once per second) */
                double nowT = GetTime();
                int fps60 = (nowT > lastFrameLogT)? (int)(60.0/(nowT - lastFrameLogT) + 0.5) : 0;
                lastFrameLogT = nowT;
                playos_hud_fps = (float)fps60;
                if (FRAMES <= 0) TraceLog(LOG_INFO, "FRAME %d fps %d", tickFrame + 1, fps60);
#else
                if (FRAMES <= 0) TraceLog(LOG_INFO, "FRAME %d fps %d", tickFrame + 1, GetFPS());
#endif
#if !defined(CAVE_VITA) && !defined(CAVE_PLAYOS)
                scePowerTick(PSP_POWER_TICK_ALL);
#endif
            }
        }
        int drawFrame = (frame > 0) ? (frame - 1) : 0;
        float tRender;
        if (interpMode)
        {
            float tt = ((float)drawFrame - 1.0f + alpha)/60.0f;
            if (tt < 0.0f) tt = 0.0f;
            tRender = tt;
            camera_apply_render(alpha);
#if CAVE_INTERP
            render_prepare(alpha, 1);
#endif
        }
        else
        {
            tRender = (float)drawFrame/60.0f;
            camera_apply_render(1.0f);
#if CAVE_INTERP
            render_prepare(1.0f, 0);
#endif
        }
        renderScene(tRender, drawFrame);
        sumFrame += GetFrameTime();
        if (interpMode)
        {
            presentFrames++;
            double nowP = GetTime();
            if (nowP - lastPresentT >= 1.0)
            {
                int pfps = (int)((double)presentFrames/(nowP - lastPresentT) + 0.5);
                TraceLog(LOG_INFO, "PRESENT fps=%d logic=%d dropped=%d", pfps, 60, droppedTicks);
                presentFrames = 0;
                lastPresentT = nowP;
            }
        }
    }

    double elapsed = GetTime() - startTime;
    double avgMs = (frame > 0)? (elapsed*1000.0)/(double)frame : 0.0;
    double frameAvg = (frame > 0)? (sumFrame/(double)frame)*1000.0 : 0.0;
    double swapAvg = (PspCountersSwapCalls() > 0)?
                     (PspCountersSwapSeconds()/(double)PspCountersSwapCalls())*1000.0 : 0.0;
    TraceLog(LOG_INFO, "STATS frames=%d vsync=%d avg_ms=%.3f fps=%.2f",
             frame, VSYNC, avgMs, (avgMs > 0.0001)? 1000.0/avgMs : 0.0);
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frame, frameAvg,
             (frameAvg > 0.0)? 1000.0/frameAvg : 0.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", frame, frameAvg - swapAvg, swapAvg);
    PspCountersDump("CAVE", frame);
#if CAVE_LIGHTS
    if (lightReady) rlpspUnloadLight2DTarget(&lightTarget);
    if (glowTex.id != 0) UnloadTexture(glowTex);
#endif
    for (int i = 0; i < BG_LAYERS; i++)
        if (bgLayer[i].id != 0) UnloadTexture(bgLayer[i]);
    if (titleTex.id != 0) UnloadTexture(titleTex);
    if (fogTex.id != 0) UnloadTexture(fogTex);
#if defined(CAVE_PLAYOS) || defined(CAVE_VITA) || defined(CAVE_PSP_POLISH)
    if (vignetteTex.id != 0) UnloadTexture(vignetteTex);
#endif
#if defined(CAVE_VITA) || defined(CAVE_PLAYOS)
    if (atlas.id != 0) UnloadTexture(atlas);
#endif
    saveHighScore();
    audioClose();
    TraceLog(LOG_INFO, "DONE frames %d", frame);

#if defined(CAVE_VITA) || defined(CAVE_PLAYOS)
#if defined(CAVE_PLAYOS)
#if CAVE_POST
    cave_playos_post_shutdown();
#endif
    TraceLog(LOG_INFO, "CAVE shutdown complete");
#else
#if CAVE_POST
    vita_post_shutdown();
#endif
    TraceLog(LOG_INFO, "CAVE shutdown complete");
#endif
    CloseWindow();
    return 0;
#else
    while (1)
    {
        scePowerTick(PSP_POWER_TICK_ALL);
        sceKernelDelayThread(500000);
    }
    return 0;
#endif
}

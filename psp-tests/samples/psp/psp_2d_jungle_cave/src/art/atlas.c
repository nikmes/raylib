#include "cave.h"
#include "atlas_rework.h"
#include "deco_art.h"

/* ------------------------------------------------------------------------------------------
 * Procedural atlas (image pixels are logical pixels; Camera2D zoom 2.25 scales them 1.5x)
 * ---------------------------------------------------------------------------------------- */


void apx(int x, int y, Color c)
{
    if ((x < 0) || (y < 0) || (x >= ATLW) || (y >= ATLH)) return;
    Color *p = (Color *)atlasImg.data;
    p[y*ATLW + x] = c;
}

void arect(int x, int y, int w, int h, Color c)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) apx(x + i, y + j, c);
}

void aellipse(int cx, int cy, int rx, int ry, Color c, float soft)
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
void aOutline(int x0, int y0, int w, int h, Color oc)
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

void heroLantern(int ox, int oy, int dy)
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

void heroShovel(int ox, int oy, int dy)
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

void heroBodyUpper(int ox, int oy, int uy)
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

void heroArmBackDown(int ox, int oy, int uy)
{
    arect(ox + 4, oy + uy + 11, 2, 3, heroCoat);
    apx(ox + 4, oy + uy + 11, heroCoatD); apx(ox + 4, oy + uy + 12, heroCoatD); apx(ox + 4, oy + uy + 13, heroCoatD);
    arect(ox + 3, oy + uy + 14, 2, 2, heroSkin);
    apx(ox + 3, oy + uy + 14, heroSkinL); apx(ox + 4, oy + uy + 15, heroSkinD);
    heroLantern(ox, oy, uy);
}

void heroArmFrontShovel(int ox, int oy, int uy)
{
    arect(ox + 12, oy + uy + 11, 2, 3, heroCoat);
    apx(ox + 12, oy + uy + 11, heroCoatL); apx(ox + 13, oy + uy + 13, heroCoatD);
    apx(ox + 13, oy + uy + 14, heroCoatL);
    apx(ox + 14, oy + uy + 14, heroSkin); apx(ox + 14, oy + uy + 15, heroSkinD);
}

void heroHand(int ox, int oy, int x, int y)
{
    arect(ox + x, oy + y, 2, 2, heroSkin);
    apx(ox + x, oy + y, heroSkinL);
    apx(ox + x + 1, oy + y + 1, heroSkinD);
}

void heroArmsSleeves(int ox, int oy, int uy)
{
    arect(ox + 4, oy + uy + 11, 2, 2, heroCoat);
    apx(ox + 4, oy + uy + 11, heroCoatD); apx(ox + 5, oy + uy + 12, heroCoatD);
    arect(ox + 12, oy + uy + 11, 2, 2, heroCoat);
    apx(ox + 12, oy + uy + 11, heroCoatL); apx(ox + 13, oy + uy + 12, heroCoatD);
}

void genPlayerFrame(int ox, int oy, int frame)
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
void genIdleFrame(int ox, int oy, int frame)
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
void genPlayerIdleFrame(int ox, int oy, int frame)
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

void genPlayerClimbAlt(int ox, int oy)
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


unsigned int rockLcg(unsigned int *st)
{
    *st = *st*1664525u + 1013904223u;
    return *st;
}

int rockCobbleHit(const RockCobble *c, int x, int y)
{
    float u = (float)(x - c->cx)/(float)c->rx;
    float v = (float)(y - c->cy)/(float)c->ry;
    return (u*u + v*v) <= 1.0f;
}

void rockCobbleDraw(Color img[ROCK_TW][ROCK_TW], const RockCobble *c, const Color pal[4])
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

void rockFillGen(Color out[18][18], int variant)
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

void rockEdgeGen(int mask, int variant)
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

void genTiles(void)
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

void aleaf(int ox, int oy, int x, int y, int dir, Color lt, Color md, Color dk)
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

void genDecor(void)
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

void buildAtlas(void)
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
    atlasApplyRework();
    atlasApplyDecoArt();
    atlas = LoadTextureFromImage(atlasImg);
    SetTextureFilter(atlas, TEXTURE_FILTER_POINT);
    UnloadImage(atlasImg);
}

/* atlas source rectangles */
const Rectangle rcRockFill[4] = { { 18, 18, 18, 18 }, { 36, 18, 18, 18 },
                                         { 54, 18, 18, 18 }, { 72, 18, 18, 18 } };
Rectangle rcRockEdge(int mask, int variant)
{
    int idx = (mask - 1)*ROCK_EDGE_VARIANTS + variant;
    return (Rectangle){ (float)((idx % 10)*ROCK_TW), (float)(ROCK_EDGE_Y + (idx/10)*ROCK_TW),
                        (float)ROCK_TW, (float)ROCK_TW };
}
const Rectangle rcPlat   = { 90, 18, 18, 18 };
const Rectangle rcRope   = { 108, 18, 18, 18 };
const Rectangle rcLadder = { 162, 62, 18, 18 };
const Rectangle rcPot    = { 126, 18, 18, 18 };
const Rectangle rcCamp[2] = { { 126, 62, 18, 18 }, { 144, 62, 18, 18 } };
const Rectangle rcWallTorch[4] = { { 144, 18, 18, 18 }, { 162, 18, 18, 18 },
                                          { 180, 18, 18, 18 }, { 198, 18, 18, 18 } };
const Rectangle rcLamp = { 216, 18, 18, 18 };
const Rectangle rcVine[2]  = { { 0, 62, 18, 18 }, { 18, 62, 18, 18 } };
const Rectangle rcGrass[3] = { { 36, 62, 18, 18 }, { 54, 62, 18, 18 }, { 72, 62, 18, 18 } };
const Rectangle rcMoss[2]  = { { 90, 62, 18, 6 }, { 108, 62, 18, 6 } };
const Rectangle rcSkel[2]  = { { 0, 80, 24, 15 }, { 24, 80, 24, 15 } };
const Rectangle rcChest[2] = { { 90, 68, 18, 15 }, { 108, 68, 18, 15 } };
const Rectangle rcChick[2] = { { 48, 80, 12, 12 }, { 60, 80, 12, 12 } };
const Rectangle rcPotion = { 72, 80, 9, 15 };
Rectangle rcDecoArt(int id)
{
    if ((id < 0) || (id >= DECO_ART_COUNT)) id = 0;
    return (Rectangle){ (float)decoArtX[id], (float)decoArtY[id], (float)DECO_ART_W, (float)DECO_ART_H };
}


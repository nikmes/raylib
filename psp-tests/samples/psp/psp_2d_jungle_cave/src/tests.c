#include "cave.h"
#include "tests.h"

#if defined(CAVE_TEST)
CaveInput testInput(int frame)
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

void testForceCollectAll(void)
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
CaveInput titleTestInput(int frame)
{
    CaveInput in = { 0 };
    if (frame == 10) in.down = 1;                    // START GAME -> OPTIONS
    if (frame == 20) in.jumpPressed = 1;             // open OPTIONS
    if (frame == 30) in.down = 1;                    // -> SOUND FX
    if (frame == 40) in.jumpPressed = 1;             // toggle SOUND FX ON (off by default)
    if (frame == 48) in.down = 1;                    // -> HUD BAR
    if (frame == 54) in.jumpPressed = 1;             // toggle HUD BAR OFF
    if (frame == 60) in.jumpPressed = 1;             // toggle HUD BAR back ON
    if (frame == 70) in.down = 1;                    // -> BACK
    if (frame == 76) in.jumpPressed = 1;             // back to title
    if (frame == 85) in.down = 1;                    // -> CREDITS
    if (frame == 90) in.jumpPressed = 1;             // open CREDITS
    if (frame == 100) in.jumpPressed = 1;            // back to title
    if (frame == 108) in.down = 1;                   // -> HIGH SCORE
    if (frame == 115) in.jumpPressed = 1;            // open HIGH SCORE
    if (frame == 125) in.jumpPressed = 1;            // back to title
    if (frame == 127) in.down = 1;                   // -> START GAME
    if (frame == 130) in.jumpPressed = 1;            // start the run
    return in;
}
#endif

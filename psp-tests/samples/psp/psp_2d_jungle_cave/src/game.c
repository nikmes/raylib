#include "cave.h"
#include "game.h"

#if !defined(CAVE_TEST)

void startNewRun(void)
{
    levelNo = CAVE_START_LEVEL;
    runScore = 0;
    g_ui.titleIdleTicks = 0;
    unsigned int s = caveCampaignSeed();
    caveGenerate(s);
    levelMsgT = 0.0f;
    gameState = GS_PLAY;
    setBackdropFilter(0);
#if CAVE_ZOOM
#if (FRAMES > 0) || defined(CAVE_TEST) || defined(TITLE_TEST)
    zoomPreset = CAVE_ZOOM_TEST_INDEX;
#else
    zoomPreset = 1;
#endif
    viewZoom = viewZoomRender = ZOOM*ZOOM_PRESETS[zoomPreset];
#endif
    caveLogSpool(LOG_INFO, "CAVE start run seed=%08x", s);
}
#endif

void updateGame(float dt, const CaveInput *in)
{
    worldUpdateStreaming(plX, plY);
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
        /* refresh vertical bounds while climbing: streaming window changes can expose
         * more rope, and the ceiling clamp must use the current rope top */
        if (!findRopeOverlap()) { onRope = 0; grounded = 0; }
    }

    if (onRope)
    {
        if (in->jumpPressed)
        {
            onRope = 0;
            grounded = 0;
            plVy = -JUMP_V*0.90f;
            ropeGrabLock = 12;
            jumpCut = in->jumpHeld? 0 : 1;
            audio_play_jump();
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
            audio_play_jump();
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
                    while ((rd < worldH - 1) && (tileAt(lc, rd + 1) == T_LADDER)) rd++;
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
    worldUpdateStreaming(plX, plY);
    ropePbdUpdate(dt);
    lampPbdUpdate(dt);
    hangPbdUpdate(dt);
    worldDeltaFlushStep();

    if (!levelComplete && (chicksTotal > 0) && (chicksGot >= chicksTotal))
    {
        levelComplete = 1;
        completeT = 0.0f;
        runScore += 250;
        if (gameState != GS_DEMO)
        {
            if (levelNo > highCave) highCave = levelNo;
            if (runScore > highScore) highScore = runScore;
            saveHighScore();
        }
        caveLogSpool(LOG_INFO, "CAVE complete level=%d chicks=%d/%d potions=%d score=%d",
                 levelNo, chicksGot, chicksTotal, potionsGot, runScore);
    }

    if (grounded && (fabsf(plVx) > 1.0f)) animDist += fabsf(plVx)*dt;
    animT += dt;
    updateZoom(in, dt);
    updateCamera(dt);
}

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
*       make CLOCK=0         stay at the PSP default 222 MHz (default is 333/166 MHz)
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
*       "CREEPERS CRAWL" logo carved from rounded pebble-like rock shapes (two-line
*       256x64 texture, each block a randomly rounded stone with 2-4 corner texels cut and
*       dark outline notches between stones, drawn 2x, each letter drawn separately with its
*       own random tilt (+-2.0-5.5 deg lean left/right) and offset (up/down) so the words
*       read as hand-stacked stone; decorations follow their letter's tilt and quake
*       translation): line 1
*       "CREEPERS" uses 3x3-px stones (6x6 px on screen), tightened so its letters nearly
*       touch, carries moss, a grass tuft and a skeleton, sits on top of
*       CRAWL and quakes with it; line 2 "CRAWL" keeps the big 4x4-px stones (8x8 px),
*       tightened so the letters nearly touch, and shudders slowly and
*       smoothly like a small earthquake (gentle 0.5-1.3 Hz sines, 1-2 px) with its moss,
*       vine, fern and the wall torch mounted on its right end. Both lines are
*       centred (y 46 / 92) clear of the top-left ceiling lamp. A dynamic 1D Perlin wind
*       force (signed gusts via titleWindAt/titleNoise1) pushes the logo and lamp, nudges the
*       rain sideways a little, bends campfire flames/smoke/embers, and drives translucent
*       gust streaks + blown leaves so wind direction and strength read clearly. The rain
*       always falls downward at a calm pace (wind never pushes it upward or reverses it). Two ceiling
*       ledges (top-left and top-right) carry chains down to CRAWL's C and final L.
*       The torch light trembles
*       (stronger flicker, radius/brightness pulse, position jitter, additive radial glow and
*       rising embers) over the drifting cave backdrop using the same 240x136 downscale-2
*       lightmap as gameplay. The backdrop also has 140 drifting rain streaks drawn behind the
*       scrolling backdrop layers (visible only through the gaps) and a lightning
*       strike every ~5.2 s (double flash that lifts the lightmap ambient to cool blue-white
*       and reveals a jagged bolt behind the logo); each strike also plays a procedural thunder
*       crack-boom (synthesized at boot, 2.0 s mono 22.05 kHz: two noise cracks at 0 and 0.21 s
*       then a rolling low-passed rumble; played when SOUND FX is enabled). Menu: START GAME, OPTIONS (music / sound FX / HUD bar toggles), CREDITS,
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
*       Title:  D-pad or stick up/down move, X / START select, Circle back (sub-screens)
*       D-pad / stick    run (stick analog speed); up/down grabs and climbs ropes/ladders
*       X (cross)        jump (release early for a short hop); next cave when complete
*       Square           shoot pistol (breaks pots)
*       START            next cave when complete
*
********************************************************************************************/


#include "cave.h"
#include "hal/hal.h"

int main(void)
{
    cave_state_init();
    {
        int winW = VW*S, winH = VH*S;
        hal_window_size(&winW, &winH);
        InitWindow(winW, winH, "jungle cave");
    }
    hal_init(VSYNC);

#if CAVE_LOG_BOOT_STAGES
    double bootL0 = GetTime();
#endif
#if CAVE_LIGHTS
    lightReady = hal_lightmap_init(CAVE_LIGHT_DOWNSCALE);
    buildGlowTexture();
#endif
#if CAVE_LOG_BOOT_STAGES
    double bootT0 = GetTime();
    TraceLog(LOG_INFO, "BOOT lights RT/glow/falloff %.1f ms", (bootT0 - bootL0)*1000.0);
#endif
    validateTemplates();
    buildAtlas();
    buildTitleTexture();
    buildFogTexture();
#if CAVE_HAVE_POLISH_FX
    buildPlayosVignetteTexture();
#endif
    buildBackdropTextures();
#if CAVE_DEPTH && CAVE_DEPTH_FG
    buildForegroundTexture();
#endif
    audio_init();
    loadHighScore();
    audio_apply_settings();
#if CAVE_LOG_BOOT_STAGES
    double bootT1 = GetTime();
    TraceLog(LOG_INFO, "BOOT atlas/title/fog/vignette/backdrop/audio %.1f ms", (bootT1 - bootT0)*1000.0);
#endif

    unsigned int seed = caveCampaignSeed();
    bootSeed = seed;
    levelNo = CAVE_START_LEVEL;
    caveGenerate(bootSeed);
#if CAVE_LOG_BOOT_STAGES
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
    {
        int lw = 0, lh = 0, lds = 0, lfb = 0;
        hal_lightmap_info(&lw, &lh, &lds, &lfb);
        TraceLog(LOG_INFO, "CAVE lights ready=%d %dx%d downscale=%d fallback=%d lights=%d glow=%u",
                 lightReady, lw, lh, lds, lfb, g_game.torchTotalLevel, glowTex.id);
    }
#endif

#if CAVE_ZOOM
    zoomPreset = CAVE_ZOOM_TEST_INDEX;
    if (zoomPreset < 0) zoomPreset = 0;
    if (zoomPreset >= CAVE_ZOOM_NUM_PRESETS) zoomPreset = CAVE_ZOOM_NUM_PRESETS - 1;
    viewZoom = viewZoomRender = ZOOM*ZOOM_PRESETS[zoomPreset];
#endif
    hal_profile_reset();
    double startTime = GetTime();
    double sumFrame = 0.0;
    int frame = 0;
    int backgrounded = 0;
    int quitRequested = 0;
    hal_fps_timer_reset();
    int interpMode = 0;
#if CAVE_INTERP && (FRAMES == 0) && !defined(CAVE_TEST) && !defined(TITLE_TEST)
    interpMode = hal_interp_mode(VSYNC);
#endif
    double accTime = 0.0;
    double lastTickWall = GetTime();
    int pendingJump = 0, pendingNext = 0, pendingBack = 0, pendingMenu = 0;
    int inputGuard = 0;
#if CAVE_ZOOM
    int pendingZoomOut = 0, pendingZoomIn = 0;
#endif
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
        {
            CaveLifecycleEvent ev;
            while (hal_lifecycle_poll(&ev))
            {
                const char *evname = "UNKNOWN";
                switch (ev)
                {
                    case CAVE_LIFECYCLE_FOREGROUND: evname = "FOREGROUND"; break;
                    case CAVE_LIFECYCLE_BACKGROUND: evname = "BACKGROUND"; break;
                    case CAVE_LIFECYCLE_SUSPEND: evname = "SUSPEND"; break;
                    case CAVE_LIFECYCLE_RESUME: evname = "RESUME"; break;
                    case CAVE_LIFECYCLE_TERMINATE: evname = "TERMINATE"; break;
                    default: break;
                }
                caveLogSpool(LOG_INFO, "CAVE lifecycle event=%s", evname);
                switch (ev)
                {
                    case CAVE_LIFECYCLE_FOREGROUND:
                    case CAVE_LIFECYCLE_RESUME:
                        g_ui.titleIdleTicks = 0;
                        inputGuard = 1;
                        if (backgrounded) { backgrounded = 0; audio_set_active(1); }
                        break;
                    case CAVE_LIFECYCLE_BACKGROUND:
                        g_ui.titleIdleTicks = 0;
#if CAVE_ATTRACT_DEMO
                        if (gameState == GS_DEMO) endAttractDemo("lifecycle");
#endif
                        if (!backgrounded) { backgrounded = 1; audio_set_active(0); }
                        break;
                    case CAVE_LIFECYCLE_SUSPEND:
                        saveHighScore();
                        g_ui.titleIdleTicks = 0;
#if CAVE_ATTRACT_DEMO
                        if (gameState == GS_DEMO) endAttractDemo("lifecycle");
#endif
                        if (!backgrounded) { backgrounded = 1; audio_set_active(0); }
                        break;
                    case CAVE_LIFECYCLE_TERMINATE:
                        quitRequested = 1;
                        break;
                    default:
                        break;
                }
            }
        }
        if (quitRequested || hal_should_quit()) break;
        if (backgrounded)
        {
            BeginDrawing();
            ClearBackground((Color){ 5, 7, 12, 255 });
            EndDrawing();
            WaitTime(0.05f);
            hal_fps_timer_reset();
            lastTickWall = GetTime();
            accTime = 0.0;
            pendingJump = pendingNext = pendingBack = pendingMenu = 0;
#if CAVE_ZOOM
            pendingZoomOut = pendingZoomIn = 0;
#endif
#if CAVE_INTERP
            render_prev_snapshot();
#endif
            continue;
        }
        if (hal_window_should_close()) break;
        caveLogFlushOne();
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
            hal_poll_input();
            pendingJump |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
            pendingNext |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT) ||
                           IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
            pendingBack |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT) ||
                           IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
            pendingMenu |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
#if CAVE_ZOOM
            pendingZoomOut |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
            pendingZoomIn |= IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
#endif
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
            (void)inputGuard;
            in = testInput(tickFrame);
            if (tickFrame == 340) testForceCollectAll();
            updateGame(dt, &in);
            if (!camInit) updateCamera(dt);
#else
#if defined(TITLE_TEST)
            in = titleTestInput(tickFrame);
#else
            if (!interpMode) hal_poll_input();
#if CAVE_INTERP
            if (interpMode)
            {
#if CAVE_ZOOM
                in = readInputLatched(pendingJump, pendingNext, pendingBack, pendingMenu, pendingZoomOut, pendingZoomIn);
                pendingZoomOut = pendingZoomIn = 0;
#else
                in = readInputLatched(pendingJump, pendingNext, pendingBack, pendingMenu, 0, 0);
#endif
                pendingJump = pendingNext = pendingBack = pendingMenu = 0;
            }
            else
#endif
            {
                in = readInput();
            }
#endif
            if (inputGuard)
            {
                /* Overlay/dialog buttons can still be held when the game comes back to
                 * foreground: swallow input until everything is released so the press
                 * cannot move/confirm the game menu or fire a gameplay action. */
                if (!inputAny(&in)) inputGuard = 0;
                in = (CaveInput){ 0 };
            }
#if CAVE_ATTRACT_DEMO
            if (gameState == GS_DEMO) updateAttractDemo(dt, &in);
            else
#endif
            if (gameState == GS_PAUSE) updatePauseMenu(dt, &in);
            else if (gameState == GS_PLAY)
            {
                if (in.menuPressed) openPauseMenu(&in);
                else updateGame(dt, &in);
            }
            else updateTitle(dt, &in, t);
            if (((gameState == GS_PLAY) || (gameState == GS_DEMO)) && !camInit) updateCamera(dt);
            if (((tickFrame % 10) == 9) || (tickFrame == 0))
            {
#if defined(TITLE_TEST)
                TraceLog(LOG_INFO, "TITLE TEST frame=%d state=%d menu=%d opt=%d music=%d sfx=%d level=%d score=%d hud=%d",
                         tickFrame, gameState, menuSel, optSel, musicEnabled, sfxEnabled, levelNo, runScore, hudBarEnabled);
#endif
            }
#endif
            audio_update();
            frame++;
#if CAVE_INTERP
            if (interpMode && !camInit) render_prev_snapshot();
#endif
            if ((tickFrame % 60) == 59)
            {
                int fps = hal_sample_fps();
#if CAVE_HUD_FPS_WALLCLOCK
                hud_fps_wall = (float)fps;
#endif
                if (FRAMES <= 0) caveLogSpool(LOG_INFO, "FRAME %d fps %d", tickFrame + 1, fps);
                hal_idle_tick();
            }
        }
        int drawFrame = (frame > 0) ? (frame - 1) : 0;
        float tRender;
        if (interpMode)
        {
            float tt = ((float)drawFrame - 1.0f + alpha)/60.0f;
            if (tt < 0.0f) tt = 0.0f;
            tRender = tt;
#if CAVE_INTERP || CAVE_ZOOM
            render_prepare(alpha, 1);
#endif
            camera_apply_render(alpha);
        }
        else
        {
            tRender = (float)drawFrame/60.0f;
#if CAVE_INTERP || CAVE_ZOOM
            render_prepare(1.0f, 0);
#else
            viewZoomRender = viewZoom;
#endif
            camera_apply_render(1.0f);
        }
#if CAVE_ZOOM && CAVE_ZOOM_PROBE
        TraceLog(LOG_INFO, "ZOOMG frame=%d preset=%d view=%.4f render=%.4f cam=(%.4f,%.4f) q=%.3f",
                 drawFrame, zoomPreset, viewZoom, viewZoomRender, camTX, camTY,
                 viewZoomRender*hal_view_pixel_scale());
#endif
        renderScene(tRender, drawFrame);
        sumFrame += GetFrameTime();
        if (interpMode)
        {
            presentFrames++;
            double nowP = GetTime();
            if (nowP - lastPresentT >= 1.0)
            {
                int pfps = (int)((double)presentFrames/(nowP - lastPresentT) + 0.5);
                caveLogSpool(LOG_INFO, "PRESENT fps=%d logic=%d dropped=%d", pfps, 60, droppedTicks);
                presentFrames = 0;
                lastPresentT = nowP;
            }
        }
    }

    caveLogFlushAll();
    double elapsed = GetTime() - startTime;
    double avgMs = (frame > 0)? (elapsed*1000.0)/(double)frame : 0.0;
    double frameAvg = (frame > 0)? (sumFrame/(double)frame)*1000.0 : 0.0;
    double swapAvg = (hal_swap_calls() > 0)? (hal_swap_ms_total()/(double)hal_swap_calls()) : 0.0;
    TraceLog(LOG_INFO, "STATS frames=%d vsync=%d avg_ms=%.3f fps=%.2f",
             frame, VSYNC, avgMs, (avgMs > 0.0001)? 1000.0/avgMs : 0.0);
    TraceLog(LOG_INFO, "STAT n=%d avg=%.3f fps=%.1f", frame, frameAvg,
             (frameAvg > 0.0)? 1000.0/frameAvg : 0.0);
    TraceLog(LOG_INFO, "SPLIT n=%d work=%.3f swap=%.3f", frame, frameAvg - swapAvg, swapAvg);
    hal_profile_dump("CAVE", frame);
#if CAVE_LIGHTS
    hal_lightmap_shutdown();
    if (glowTex.id != 0) UnloadTexture(glowTex);
#endif
    for (int i = 0; i < BG_LAYERS; i++)
        if (bgLayer[i].id != 0) UnloadTexture(bgLayer[i]);
#if CAVE_DEPTH && CAVE_DEPTH_FG
    if (fgTex.id != 0) UnloadTexture(fgTex);
#endif
    if (titleTex.id != 0) UnloadTexture(titleTex);
    if (fogTex.id != 0) UnloadTexture(fogTex);
#if CAVE_HAVE_POLISH_FX
    if (vignetteTex.id != 0) UnloadTexture(vignetteTex);
#endif
#if CAVE_HAVE_HD_LAYERS
    if (atlas.id != 0) UnloadTexture(atlas);
#endif
    saveHighScore();
    audio_close();
    TraceLog(LOG_INFO, "DONE frames %d", frame);

    worldFreeLevel();
    render3d_shutdown();
    hal_shutdown();
#if CAVE_HAVE_POST_PASS
    TraceLog(LOG_INFO, "CAVE shutdown complete");
#endif
    hal_finalize();
    return 0;
}

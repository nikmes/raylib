#include "cave.h"
#include "hal/hal.h"

#if CAVE_ZOOM
const float ZOOM_PRESETS[CAVE_ZOOM_NUM_PRESETS] = { 2.0f/3.0f, 1.0f, 4.0f/3.0f, 2.0f };
#endif

/* ------------------------------------------------------------------------------------------
 * Rendering
 * ---------------------------------------------------------------------------------------- */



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
 * 17.6%..83.8% while airborne. A 60 Hz full jump peaks at ~50.33 world px (JUMP_V 255,
 * GRAV 620; analytic 52.44). While grounded or on a rope/ladder the vertical target eases
 * to a visually centred hero (feet at viewH/2 + 8 world px; CAM_CENTRE_*), so standing on a
 * high platform or climbing a rope shows balanced space above and below. At k=2 the view is
 * only 60.44 world px tall, too short for a full jump + 16-px hero + catch-up slack; the
 * vertical dead-zone is clamped inside the catch-up band there and the camera follows jumps
 * smoothly with the hero on screen. */
#define CAM_MARGIN_L_FRAC 0.344f
#define CAM_MARGIN_R_FRAC 0.550f
#define CAM_MARGIN_T_FRAC 0.176f
#define CAM_MARGIN_B_FRAC 0.838f
/* surface pixels per logical screen pixel for the active render target: PSP 480x272 = 1,
 * PS Vita 960x544 direct = 2 (v2d post RT 480x272 = 1), PlayOS fullscreen = video scale
 * (4.0 full-bleed at 1920x1080); world zoom x this = physical px per world unit */
float view_pixel_scale(void)
{
    return hal_view_pixel_scale();
}

/* critically damped spring (SmoothDamp): continuous accel/decel, no overshoot */
float cam_smooth_damp(float cur, float target, float *vel, float smoothTime, float dt)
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
void camera_apply_render(float alpha)
{
    const float z = viewZoomRender;
    const float halfW = (VW*S*0.5f)/z;
    const float halfH = (VH*S*0.5f)/z;
    float sl = camPrevSmoothL + (camSmoothL - camPrevSmoothL)*alpha;
    float st = camPrevSmoothT + (camSmoothT - camPrevSmoothT)*alpha;
    float q = z*view_pixel_scale();
    camTX = floorf(sl*q + 0.5f)/q + halfW;
    camTY = floorf(st*q + 0.5f)/q + halfH;
}

#define CAM_SMOOTH_TIME_X 0.18f  /* critically damped settle ~0.18 s */
#define CAM_SMOOTH_TIME_Y 0.14f  /* ~0.14 s */
#define CAM_LOOKAHEAD_X 0.10f    /* seconds of player velocity added as look-ahead */
#define CAM_LOOKAHEAD_Y 0.03f
#define CAM_CATCHUP_MAX 600.0f   /* max soft catch-up speed while holding the player in view */

void updateCamera(float dt)
{
    const float z = viewZoom;
    const float halfW = (VW*S*0.5f)/z;
    const float halfH = (VH*S*0.5f)/z;
    const float viewW = halfW*2.0f, viewH = halfH*2.0f;
    const float levelW = (float)(worldW*TILE), levelH = (float)(worldH*TILE);
    const float maxCamL = fmaxf(0.0f, levelW - viewW);
    const float maxCamT = fmaxf(0.0f, levelH - viewH);
    const float mLeft = viewW*CAM_MARGIN_L_FRAC, mRight = viewW*CAM_MARGIN_R_FRAC;
    float mTop = viewH*CAM_MARGIN_T_FRAC, mBottom = viewH*CAM_MARGIN_B_FRAC;
    if ((mBottom - mTop) < CAM_JUMP_H)
    {
        /* view too short for a full jump with the fractional window (k=2): keep the
         * dead-zone inside the band the catch-up clamp allows so target/catch-up agree */
        float bandTop = CAM_CATCHUP_TOP, bandBot = viewH - CAM_CATCHUP_BOT;
        if (bandBot > bandTop)
        {
            mTop = fmaxf(mTop, bandTop);
            mBottom = fminf(mBottom, bandBot);
        }
    }
    camPrevSmoothL = camSmoothL;
    camPrevSmoothT = camSmoothT;
    if (!camInit)
    {
        // first frame of a level: supported start centres vertically; air spawn uses the bottom edge
        camTargetL = clampf(plX - mLeft, 0.0f, maxCamL);
        if (grounded || onRope)
            camTargetT = clampf(plY - (viewH*0.5f + CAM_CENTRE_HALF_H), 0.0f, maxCamT);
        else
            camTargetT = clampf(plY - mBottom, 0.0f, maxCamT);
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
        if (grounded || onRope)
        {
            /* sprint-013: supported -> ease vertical target to a visually centred hero */
            float centreT = clampf(plY - (viewH*0.5f + CAM_CENTRE_HALF_H), 0.0f, maxCamT);
            float k = 1.0f - expf(-CAM_CENTRE_RATE*dt);
            camTargetT += (centreT - camTargetT)*k;
            if (fabsf(centreT - camTargetT) < 0.02f) camTargetT = centreT;
        }
        else
        {
            if (sy < mTop) camTargetT = plY - mTop;
            else if (sy > mBottom) camTargetT = plY - mBottom;
        }
        camTargetL = clampf(camTargetL, 0.0f, maxCamL);
        camTargetT = clampf(camTargetT, 0.0f, maxCamT);

        /* critically damped spring toward the target (+ small velocity look-ahead) */
        float goalL = clampf(camTargetL + plVx*CAM_LOOKAHEAD_X, 0.0f, maxCamL);
        float goalT = clampf(camTargetT + plVy*CAM_LOOKAHEAD_Y, 0.0f, maxCamT);
        camSmoothL = cam_smooth_damp(camSmoothL, goalL, &camVelL, CAM_SMOOTH_TIME_X, dt);
        camSmoothT = cam_smooth_damp(camSmoothT, goalT, &camVelT, CAM_SMOOTH_TIME_Y, dt);
        if (fabsf(goalL - camSmoothL) < 0.02f) { camSmoothL = goalL; camVelL = 0.0f; }
        if (fabsf(goalT - camSmoothT) < 0.02f) { camSmoothT = goalT; camVelT = 0.0f; }
    }
    // keep the player inside the view while the eased camera catches up (soft-limited
    // catch-up speed instead of a hard jump)
    {
        float minL = plX - (viewW - CAM_CATCHUP_SLACK_X), maxL = plX - CAM_CATCHUP_SLACK_X;
        float minT = plY - (viewH - CAM_CATCHUP_BOT), maxT = plY - CAM_CATCHUP_TOP;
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
    camSmoothL = clampf(camSmoothL, 0.0f, maxCamL);
    camSmoothT = clampf(camSmoothT, 0.0f, maxCamT);
    // default (non-interpolated) display camera; the render loop re-applies with alpha
    viewZoomRender = viewZoom;
    camera_apply_render(1.0f);
}

Camera2D makeCaveCam(void)
{
    return hal_world_camera((Vector2){ camTX, camTY }, viewZoomRender);
}

#if CAVE_ZOOM
/* sprint-012 F2: instant grid-aligned preset switch; keeps the visible world centre and
 * re-bases the dead-zone/spring/prev-render snapshots so no fractional zoom frame is drawn */
void zoom_apply_preset(int preset)
{
    if (preset < 0) preset = 0;
    if (preset >= CAVE_ZOOM_NUM_PRESETS) preset = CAVE_ZOOM_NUM_PRESETS - 1;
    const float newZ = ZOOM*ZOOM_PRESETS[preset];
    if (camInit && (viewZoom > 0.0f) && (newZ != viewZoom))
    {
        float cx = camSmoothL + (VW*S*0.5f)/viewZoom;
        float cy = camSmoothT + (VH*S*0.5f)/viewZoom;
        float halfW = (VW*S*0.5f)/newZ;
        float halfH = (VH*S*0.5f)/newZ;
        float levelW = (float)(worldW*TILE), levelH = (float)(worldH*TILE);
        float maxCamL = fmaxf(0.0f, levelW - halfW*2.0f);
        float maxCamT = fmaxf(0.0f, levelH - halfH*2.0f);
        camSmoothL = clampf(cx - halfW, 0.0f, maxCamL);
        camSmoothT = clampf(cy - halfH, 0.0f, maxCamT);
        camTargetL = camSmoothL;
        camTargetT = camSmoothT;
        camVelL = 0.0f;
        camVelT = 0.0f;
        camPrevSmoothL = camSmoothL;
        camPrevSmoothT = camSmoothT;
    }
#if CAVE_INTERP
    rprev.prevViewZoom = newZ;
#endif
    zoomPreset = preset;
    viewZoom = newZ;
    viewZoomRender = newZ;
}
#endif

/* experimental camera zoom: L/R shoulder steps the preset; default switch is instant and
 * grid-aligned (CAVE_ZOOM_EASE=1 restores the sprint-007 exp ease); tests
 * (CAVE_TEST/TITLE_TEST/FRAMES > 0) lock the zoom to the build's test index
 * (CAVE_ZOOM_TEST_INDEX, default 1 = baseline) so logs/parity stay identical */
void updateZoom(const CaveInput *in, float dt)
{
#if CAVE_ZOOM
#if (FRAMES > 0) || defined(CAVE_TEST) || defined(TITLE_TEST)
    (void)in;
    (void)dt;
    zoomPreset = CAVE_ZOOM_TEST_INDEX;
    viewZoom = ZOOM*ZOOM_PRESETS[zoomPreset];
    viewZoomRender = viewZoom;
#else
    int changed = 0;
    if (in != NULL)
    {
        if (in->zoomOutPressed && (zoomPreset > 0)) { zoomPreset--; changed = 1; }
        if (in->zoomInPressed && (zoomPreset < CAVE_ZOOM_NUM_PRESETS - 1)) { zoomPreset++; changed = 1; }
    }
    float target = ZOOM*ZOOM_PRESETS[zoomPreset];
#if CAVE_ZOOM_EASE
    float k = 1.0f - expf(-ZOOM_EASE_RATE*dt);
    viewZoom += (target - viewZoom)*k;
    if (fabsf(target - viewZoom) < 0.001f) viewZoom = target;
#else
    (void)dt;
    if (changed) zoom_apply_preset(zoomPreset);
#endif
    if (changed)
        caveLogSpool(LOG_INFO, "ZOOM preset=%d k=%.3f view=%.3f",
                 zoomPreset, ZOOM_PRESETS[zoomPreset], target);
#endif
#else
    (void)in;
    (void)dt;
#endif
}

/* ------------------------------------------------------------------------------------------
 * Render interpolation (CAVE_INTERP): snapshot of the previous logic tick and render
 * values lerped from previous -> current by the fractional tick alpha. The camera has its
 * own snapshot in updateCamera (camPrevSmoothL/T); drawWorld also snaps moving entity
 * origins to the physical-pixel grid so 1-px motion stays crisp (point-sampled).
 * ---------------------------------------------------------------------------------------- */
#if CAVE_INTERP || CAVE_ZOOM
#if CAVE_INTERP && !defined(CAVE_TEST)
void render_title_snapshot(void);
void render_title_prepare(float a, int lerpOk);
#endif


#if CAVE_INTERP
void render_prev_snapshot(void)
{
    rprev.prevGameState = gameState;
    rprev.prevViewZoom = viewZoom;
    rprev.prevPlX = plX;
    rprev.prevPlY = plY;
    for (int i = 0; i < BULLET_MAX; i++)
    {
        rprev.prevBulletX[i] = bullets[i].x;
        rprev.prevBulletY[i] = bullets[i].y;
        rprev.prevBulletActive[i] = bullets[i].active;
    }
    rprev.prevFxN = fxN;
    for (int i = 0; i < fxN; i++)
    {
        rprev.prevFxX[i] = fx[i].x;
        rprev.prevFxY[i] = fx[i].y;
    }
#if CAVE_INTERP && !defined(CAVE_TEST)
    render_title_snapshot();
#endif
}
#endif

void render_prepare(float alpha, int interp)
{
    int lerpOk = interp && (rprev.prevGameState == gameState);
    float a = lerpOk ? alpha : 1.0f;
#if CAVE_ZOOM
    viewZoomRender = lerpOk? (rprev.prevViewZoom + (viewZoom - rprev.prevViewZoom)*a) : viewZoom;
#else
    viewZoomRender = viewZoom;
#endif
    if (lerpOk)
    {
        rPlX = rprev.prevPlX + (plX - rprev.prevPlX)*a;
        rPlY = rprev.prevPlY + (plY - rprev.prevPlY)*a;
    }
    else
    {
        rPlX = plX;
        rPlY = plY;
    }
    for (int i = 0; i < BULLET_MAX; i++)
    {
        if (lerpOk && rprev.prevBulletActive[i] && bullets[i].active)
        {
            rBulletX[i] = rprev.prevBulletX[i] + (bullets[i].x - rprev.prevBulletX[i])*a;
            rBulletY[i] = rprev.prevBulletY[i] + (bullets[i].y - rprev.prevBulletY[i])*a;
        }
        else
        {
            rBulletX[i] = bullets[i].x;
            rBulletY[i] = bullets[i].y;
        }
    }
    for (int i = 0; i < fxN; i++)
    {
        if (lerpOk && (i < rprev.prevFxN))
        {
            rFxX[i] = rprev.prevFxX[i] + (fx[i].x - rprev.prevFxX[i])*a;
            rFxY[i] = rprev.prevFxY[i] + (fx[i].y - rprev.prevFxY[i])*a;
        }
        else
        {
            rFxX[i] = fx[i].x;
            rFxY[i] = fx[i].y;
        }
    }
#if CAVE_INTERP && !defined(CAVE_TEST)
    render_title_prepare(a, lerpOk);
#else
    (void)a;
    (void)lerpOk;
#endif
}

/* snap a world coordinate to the physical-pixel grid (integer screen px after the
 * surface-pixel-snapped camera transform) so point-sampled art stays crisp */
float snap_world_px(float v)
{
    float q = viewZoomRender*view_pixel_scale();
    return floorf(v*q + 0.5f)/q;
}
#endif


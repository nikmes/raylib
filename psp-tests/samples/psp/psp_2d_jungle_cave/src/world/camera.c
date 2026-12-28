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
 * 17.6%..83.8% (the 66%-of-height window is ~80 logical px at ZOOM 2.25, larger
 * than the 52-px jump height, so normal jumps never scroll vertically). */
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
    const float levelW = (float)(LEVEL_W*TILE), levelH = (float)(LEVEL_H*TILE);
    const float maxCamL = fmaxf(0.0f, levelW - viewW);
    const float maxCamT = fmaxf(0.0f, levelH - viewH);
    const float mLeft = viewW*CAM_MARGIN_L_FRAC, mRight = viewW*CAM_MARGIN_R_FRAC;
    const float mTop = viewH*CAM_MARGIN_T_FRAC, mBottom = viewH*CAM_MARGIN_B_FRAC;
    camPrevSmoothL = camSmoothL;
    camPrevSmoothT = camSmoothT;
    if (!camInit)
    {
        // first frame of a level: place the window so the player starts at its bottom edge
        camTargetL = clampf(plX - mLeft, 0.0f, maxCamL);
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
        if (sy < mTop) camTargetT = plY - mTop;
        else if (sy > mBottom) camTargetT = plY - mBottom;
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

/* experimental camera zoom: L/R shoulder steps the preset; easy exp ease to the preset
 * zoom; tests (CAVE_TEST/TITLE_TEST/FRAMES > 0) lock the zoom to the build's test index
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
    float k = 1.0f - expf(-ZOOM_EASE_RATE*dt);
    viewZoom += (target - viewZoom)*k;
    if (fabsf(target - viewZoom) < 0.001f) viewZoom = target;
    if (changed)
        TraceLog(LOG_INFO, "ZOOM preset=%d k=%.3f view=%.3f",
                 zoomPreset, ZOOM_PRESETS[zoomPreset], ZOOM*ZOOM_PRESETS[zoomPreset]);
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


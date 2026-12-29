#include "cave.h"
#include "input.h"

/* ------------------------------------------------------------------------------------------
 * Input
 * ---------------------------------------------------------------------------------------- */

#if !defined(CAVE_TEST) && !defined(TITLE_TEST)
CaveInput readInput(void)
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
    in.menuPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_LEFT);
#if CAVE_ZOOM
    in.zoomOutPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_LEFT_TRIGGER_1);
    in.zoomInPressed = IsGamepadButtonPressed(0, GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
#endif
    float ax = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X);
    float ay = GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_Y);
    if (fabsf(ax) < STICK_DEADZONE) ax = 0.0f;
    else ax = ((ax > 0.0f)? 1.0f : -1.0f)*(fabsf(ax) - STICK_DEADZONE)/(1.0f - STICK_DEADZONE);
    if (fabsf(ay) < STICK_DEADZONE) ay = 0.0f;
    else ay = ((ay > 0.0f)? 1.0f : -1.0f)*(fabsf(ay) - STICK_DEADZONE)/(1.0f - STICK_DEADZONE);
    // Stick up/down mirrors the D-pad (grabs/climbs ropes and ladders, moves title menus).
    // raylib convention: LEFT_Y < 0 is up. When the stick is pushed mostly vertically the
    // horizontal axis is dropped so sideways drift while climbing never trips the on-rope
    // "moved sideways -> let go" rule; otherwise it is a horizontal run axis only.
    if ((fabsf(ay) >= STICK_VERTICAL) && (fabsf(ay) > fabsf(ax)))
    {
        if (ay < 0.0f) in.up = 1;
        else in.down = 1;
        ax = 0.0f;
    }
    in.analogX = clampf(ax, -1.0f, 1.0f);
    return in;
}
#if CAVE_INTERP
/* same input sample, with button-press edges latched across render frames */
CaveInput readInputLatched(int jumpP, int nextP, int backP, int menuP, int zoomOutP, int zoomInP)
{
    CaveInput in = readInput();
    in.jumpPressed = jumpP;
    in.nextPressed = nextP;
    in.backPressed = backP;
    in.menuPressed = menuP;
    in.zoomOutPressed = zoomOutP;
    in.zoomInPressed = zoomInP;
    return in;
}
#endif
#endif

int inputAny(const CaveInput *in)
{
    if (in == NULL) return 0;
    return in->left || in->right || in->up || in->down ||
           in->jumpPressed || in->jumpHeld || in->shootHeld ||
           in->nextPressed || in->backPressed || in->menuPressed ||
           in->zoomOutPressed || in->zoomInPressed ||
           (fabsf(in->analogX) > 0.0001f);
}

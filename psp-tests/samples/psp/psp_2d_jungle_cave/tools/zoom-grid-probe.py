#!/usr/bin/env python3
"""Sprint-012 zoom pixel-grid probe.

Pure-math checks mirroring src/world/camera.c, src/core.h and the platform camera
offsets (no build needed): per-preset physical pixel grid, backed by the same constants
as the game. Prints the table used in docs/sprint-012-pixel-perfect-zoom-fixes.md and
exits non-zero if any pixel-grid / jump-framing invariant fails.
"""
import math
import random
import sys

VW, VH, S = 240, 136, 2
ZOOM = 2.25
PRESETS = [2.0 / 3.0, 1.0, 4.0 / 3.0, 2.0]
TILE = 12
LEVEL_W, LEVEL_H = 40, 32
GRAV, JUMP_V = 620.0, 255.0
PH_DRAW_H = 16.0                 # hero sprite draw height in world px
MARGIN_L, MARGIN_R = 0.344, 0.550
MARGIN_T, MARGIN_B = 0.176, 0.838
CATCHUP_SLACK_X, CATCHUP_TOP, CATCHUP_BOT = 8.0, 20.0, 6.0
CAM_JUMP_H = (JUMP_V * JUMP_V) / (2.0 * GRAV)
CAM_CENTRE_HALF_H, CAM_CENTRE_RATE = 8.0, 6.0

# name, surface scale s (physical px per logical px), width, height
PATHS = [
    ("ROG direct 1920x1080", 4.0, 1920, 1080),
    ("ROG native post 1920x1080", 4.0, 1920, 1080),
    ("ROG post RT 480x272", 1.0, 480, 272),
    ("Vita direct 960x544", 2.0, 960, 544),
    ("Vita post RT 480x272", 1.0, 480, 272),
    ("PSP 480x272", 1.0, 480, 272),
]

failures = []


def check(cond, msg):
    if not cond:
        failures.append(msg)


def clampf(x, a, b):
    return max(a, min(b, x))


def smooth_damp(cur, target, vel, smooth_time, dt):
    omega = 2.0 / smooth_time
    x = omega * dt
    ex = 1.0 / (1.0 + x + 0.48 * x * x + 0.235 * x * x * x)
    change = clampf(cur - target, -100000.0 * smooth_time, 100000.0 * smooth_time)
    temp = (vel + omega * change) * dt
    return target + (change + temp) * ex, (vel - omega * temp) * ex


def camera_snap(smooth_l, smooth_t, z, s):
    q = z * s
    half_w = (VW * S * 0.5) / z
    half_h = (VH * S * 0.5) / z
    return (math.floor(smooth_l * q + 0.5) / q + half_w,
            math.floor(smooth_t * q + 0.5) / q + half_h, q)


def snap_world(v, q):
    return math.floor(v * q + 0.5) / q


def grid_table():
    print("=== per-preset pixel grid (q = physical px/world, tile = 12 world, texel = 2/3 world) ===")
    for k in PRESETS:
        z = ZOOM * k
        print(f"k={k:.3f} viewZoom={z:.3f}")
        for name, s, w, h in PATHS:
            q = z * s
            tile = TILE * q
            texel = (2.0 / 3.0) * q
            print(f"  {name:26s} q={q:6.2f} tile={tile:6.2f} texel={texel:5.2f} "
                  f"({'int' if abs(tile - round(tile)) < 1e-9 else 'FRAC'} tile, "
                  f"{'int' if abs(texel - round(texel)) < 1e-9 else 'FRAC'} texel)")
            if name.startswith("ROG direct") or name.startswith("ROG native") or name.startswith("Vita direct"):
                check(abs(tile - round(tile)) < 1e-9, f"{name} k={k:.3f}: tile not integer ({tile})")
                check(abs(texel - round(texel)) < 1e-9, f"{name} k={k:.3f}: art texel not integer ({texel})")


def snap_check():
    print("=== snapped camera/entity residual (camera_apply_render + snap_world_px) ===")
    random.seed(1)
    for name, s, w, h in PATHS:
        worst = 0.0
        for k in PRESETS:
            z = ZOOM * k
            q = z * s
            for _ in range(200):
                sl = random.uniform(0.0, max(0.0, LEVEL_W * TILE - VW * S / z))
                st = random.uniform(0.0, max(0.0, LEVEL_H * TILE - VH * S / z))
                cam_tx, cam_ty, q = camera_snap(sl, st, z, s)
                wx = snap_world(random.uniform(0.0, LEVEL_W * TILE), q)
                wy = snap_world(random.uniform(0.0, LEVEL_H * TILE), q)
                sx = (wx - cam_tx) * q + w * 0.5
                sy = (wy - cam_ty) * q + h * 0.5
                worst = max(worst, abs(sx - round(sx)), abs(sy - round(sy)))
        print(f"  {name:26s} max residual = {worst:.2e} px")
        check(worst < 1e-6, f"{name}: snapped screen residual {worst:.3e} px")


def pickup_check():
    print("=== pickup floorf-vs-snap fractional physical px at spawn (before/after F3) ===")
    for name, s, _, _ in PATHS:
        out = []
        bad = 0
        for k in PRESETS:
            z = ZOOM * k
            q = z * s
            # potion left edge x-3 = 12c+3 (odd), chick x-4 = 12c+2 (even), chick bob y -1 world
            pot_x_raw = (3.0 * q) % 1.0
            chick_x_raw = (2.0 * q) % 1.0
            chick_bob_raw = (1.0 * q) % 1.0
            # snapped edges always land on the physical grid by construction
            pot_x_snap = (snap_world(3.0, q) - math.floor(3.0 * q + 0.5) / q) * q
            # after F3 the edges are snapped; sprite dest sizes are 6x10 (potion) / 8x8 (chick)
            sizes = (6.0 * q, 10.0 * q, 8.0 * q)
            out.append(f"k={k:.3f} raw potX={pot_x_raw:.2f} chickBob={chick_bob_raw:.2f} "
                       f"snap={pot_x_snap:.2f} dst={sizes[0]:.1f}x{sizes[1]:.1f}/{sizes[2]:.1f}")
            if name.startswith("ROG direct") or name.startswith("ROG native") or name.startswith("Vita direct"):
                if any(abs(v - round(v)) > 1e-9 for v in sizes):
                    bad += 1
        print(f"  {name:26s} " + " | ".join(out))
        if bad:
            failures.append(f"{name}: pickup dest size fractional on {bad} preset(s)")


def jump_height():
    dt = 1.0 / 60.0
    vy = -JUMP_V
    y = 0.0
    peak = 0.0
    for _ in range(200):
        vy += GRAV * dt
        y += vy * dt
        peak = min(peak, y)
        if y > 5.0:
            break
    return -peak


def make_camera(z):
    half_w = (VW * S * 0.5) / z
    half_h = (VH * S * 0.5) / z
    view_w, view_h = half_w * 2.0, half_h * 2.0
    max_cam_l = max(0.0, LEVEL_W * TILE - view_w)
    max_cam_t = max(0.0, LEVEL_H * TILE - view_h)
    m_top = view_h * MARGIN_T
    m_bot = view_h * MARGIN_B
    if (m_bot - m_top) < CAM_JUMP_H:
        band_top = CATCHUP_TOP
        band_bot = view_h - CATCHUP_BOT
        if band_bot > band_top:
            m_top = max(m_top, band_top)
            m_bot = min(m_bot, band_bot)
    return dict(z=z, view_w=view_w, view_h=view_h, max_cam_l=max_cam_l, max_cam_t=max_cam_t,
                m_top=m_top, m_bot=m_bot, m_left=view_w * MARGIN_L, m_right=view_w * MARGIN_R,
                cam_target_l=0.0, cam_target_t=0.0, cam_smooth_l=0.0, cam_smooth_t=0.0,
                cam_vel_l=0.0, cam_vel_t=0.0, cam_init=0)


def cam_update(c, pl_x, pl_y, pl_vx, pl_vy, supported, dt):
    if not c["cam_init"]:
        c["cam_target_l"] = clampf(pl_x - c["m_left"], 0.0, c["max_cam_l"])
        if supported:
            c["cam_target_t"] = clampf(pl_y - (c["view_h"] * 0.5 + CAM_CENTRE_HALF_H), 0.0, c["max_cam_t"])
        else:
            c["cam_target_t"] = clampf(pl_y - c["m_bot"], 0.0, c["max_cam_t"])
        c["cam_smooth_l"], c["cam_smooth_t"] = c["cam_target_l"], c["cam_target_t"]
        c["cam_vel_l"] = c["cam_vel_t"] = 0.0
        c["cam_init"] = 1
    else:
        sx = pl_x - c["cam_target_l"]
        sy = pl_y - c["cam_target_t"]
        if sx < c["m_left"]:
            c["cam_target_l"] = pl_x - c["m_left"]
        elif sx > c["m_right"]:
            c["cam_target_l"] = pl_x - c["m_right"]
        if supported:
            centre_t = clampf(pl_y - (c["view_h"] * 0.5 + CAM_CENTRE_HALF_H), 0.0, c["max_cam_t"])
            k = 1.0 - math.exp(-CAM_CENTRE_RATE * dt)
            c["cam_target_t"] += (centre_t - c["cam_target_t"]) * k
            if abs(centre_t - c["cam_target_t"]) < 0.02:
                c["cam_target_t"] = centre_t
        else:
            if sy < c["m_top"]:
                c["cam_target_t"] = pl_y - c["m_top"]
            elif sy > c["m_bot"]:
                c["cam_target_t"] = pl_y - c["m_bot"]
        c["cam_target_l"] = clampf(c["cam_target_l"], 0.0, c["max_cam_l"])
        c["cam_target_t"] = clampf(c["cam_target_t"], 0.0, c["max_cam_t"])
        goal_l = clampf(c["cam_target_l"] + pl_vx * 0.10, 0.0, c["max_cam_l"])
        goal_t = clampf(c["cam_target_t"] + pl_vy * 0.03, 0.0, c["max_cam_t"])
        c["cam_smooth_l"], c["cam_vel_l"] = smooth_damp(c["cam_smooth_l"], goal_l, c["cam_vel_l"], 0.18, dt)
        c["cam_smooth_t"], c["cam_vel_t"] = smooth_damp(c["cam_smooth_t"], goal_t, c["cam_vel_t"], 0.14, dt)
        if abs(goal_l - c["cam_smooth_l"]) < 0.02:
            c["cam_smooth_l"], c["cam_vel_l"] = goal_l, 0.0
        if abs(goal_t - c["cam_smooth_t"]) < 0.02:
            c["cam_smooth_t"], c["cam_vel_t"] = goal_t, 0.0
    if c["cam_init"]:
        min_l = pl_x - (c["view_w"] - CATCHUP_SLACK_X)
        max_l = pl_x - CATCHUP_SLACK_X
        min_t = pl_y - (c["view_h"] - CATCHUP_BOT)
        max_t = pl_y - CATCHUP_TOP
        if c["cam_smooth_l"] < min_l:
            c["cam_smooth_l"] = min(min_l, c["cam_smooth_l"] + 600.0 * dt)
            c["cam_vel_l"] = min(c["cam_vel_l"], 0.0)
        elif c["cam_smooth_l"] > max_l:
            c["cam_smooth_l"] = max(max_l, c["cam_smooth_l"] - 600.0 * dt)
            c["cam_vel_l"] = max(c["cam_vel_l"], 0.0)
        if c["cam_smooth_t"] < min_t:
            c["cam_smooth_t"] = min(min_t, c["cam_smooth_t"] + 600.0 * dt)
            c["cam_vel_t"] = min(c["cam_vel_t"], 0.0)
        elif c["cam_smooth_t"] > max_t:
            c["cam_smooth_t"] = max(max_t, c["cam_smooth_t"] - 600.0 * dt)
            c["cam_vel_t"] = max(c["cam_vel_t"], 0.0)
        c["cam_smooth_l"] = clampf(c["cam_smooth_l"], 0.0, c["max_cam_l"])
        c["cam_smooth_t"] = clampf(c["cam_smooth_t"], 0.0, c["max_cam_t"])


def framing_check():
    jh = jump_height()
    dt = 1.0 / 60.0
    print(f"=== vertical framing (discrete full jump {jh:.2f} world px, analytic {CAM_JUMP_H:.2f}; "
          f"supported centre feet at viewH/2+{CAM_CENTRE_HALF_H:.0f}) ===")
    check(abs(jh - 50.3333) < 0.01, f"discrete jump height changed: {jh:.3f}")
    for k in PRESETS:
        c = make_camera(ZOOM * k)
        view_h = c["view_h"]
        want_off = view_h * 0.5 + CAM_CENTRE_HALF_H
        want_t = clampf(180.0 - want_off, 0.0, c["max_cam_t"])
        for _ in range(240):
            cam_update(c, 60.0, 180.0, 0.0, 0.0, True, dt)
        off0 = 180.0 - c["cam_smooth_t"]
        print(f"  k={k:.3f} viewH={view_h:6.2f} centred feet offset={off0:6.2f} (want {180.0 - want_t:6.2f}) "
              f"headroomAbove={off0 - PH_DRAW_H:6.2f} below={view_h - off0:6.2f}")
        check(abs(c["cam_target_t"] - want_t) < 0.05, f"k={k:.3f}: standing target not centred")
        check(abs(off0 - (180.0 - want_t)) < 0.5, f"k={k:.3f}: standing camera not centred")
        check(off0 - PH_DRAW_H > view_h * 0.25, f"k={k:.3f}: not enough headroom above hero")
        # full jump from centred stance: hero head never leaves the view
        pl_y, pl_vy = 180.0, -JUMP_V
        min_head = 1e9
        for i in range(120):
            pl_vy += GRAV * dt
            pl_y += pl_vy * dt
            if pl_y >= 180.0:
                pl_y, pl_vy = 180.0, 0.0
            cam_update(c, 60.0, pl_y, 0.0, pl_vy, False, dt)
            min_head = min(min_head, (pl_y - c["cam_smooth_t"]) - PH_DRAW_H)
            if pl_vy == 0.0 and i > 20:
                break
        # landing recentres
        for _ in range(240):
            cam_update(c, 60.0, 180.0, 0.0, 0.0, True, dt)
        off1 = 180.0 - c["cam_smooth_t"]
        print(f"       jump headMin={min_head:5.2f} landed feet offset={off1:6.2f}")
        check(min_head >= -0.001, f"k={k:.3f}: hero head leaves view during jump ({min_head:.2f})")
        check(abs(off1 - (180.0 - want_t)) < 0.5, f"k={k:.3f}: landing did not recentre")
    # ropes: climb 60 world px and stop -> visually centred, then step onto platform
    c = make_camera(ZOOM)
    for _ in range(240):
        cam_update(c, 60.0, 180.0, 0.0, 0.0, True, dt)
    pl_y = 180.0
    for _ in range(60):
        pl_y -= 60.0 * dt
        cam_update(c, 60.0, pl_y, 0.0, -60.0, True, dt)
    for _ in range(120):
        cam_update(c, 60.0, pl_y, 0.0, 0.0, True, dt)
    view_h = c["view_h"]
    want_off = view_h * 0.5 + CAM_CENTRE_HALF_H
    off = pl_y - c["cam_smooth_t"]
    print(f"  rope stop at y={pl_y:.1f}: feet offset={off:6.2f} (want {want_off:6.2f}) "
          f"above={off - PH_DRAW_H:6.2f} below={view_h - off:6.2f}")
    check(abs(off - want_off) < 1.0, f"rope stop not centred ({off:.2f} vs {want_off:.2f})")
    check(off - PH_DRAW_H > view_h * 0.30, "rope stop: not enough above hero")
    check(view_h - off > view_h * 0.30, "rope stop: not enough below feet")
    for _ in range(120):
        cam_update(c, 60.0, pl_y, 0.0, 0.0, True, dt)
    check(abs((pl_y - c["cam_smooth_t"]) - want_off) < 0.5, "platform step not centred")


def preset_step_check():
    print("=== stepped zoom preset recentre (zoom_apply_preset) ===")
    # choose a camera centre away from level bounds; old/new view height differ hugely
    old_z = 2.25
    new_z = 4.5
    cs_l, cs_t = 100.0, 80.0
    cx = cs_l + (VW * S * 0.5) / old_z
    cy = cs_t + (VH * S * 0.5) / old_z
    half_w = (VW * S * 0.5) / new_z
    half_h = (VH * S * 0.5) / new_z
    new_l = clampf(cx - half_w, 0.0, LEVEL_W * TILE - half_w * 2.0)
    new_t = clampf(cy - half_h, 0.0, LEVEL_H * TILE - half_h * 2.0)
    check(abs((new_l + half_w) - cx) < 1e-6, "preset step: centre x not preserved")
    check(abs((new_t + half_h) - cy) < 1e-6, "preset step: centre y not preserved")
    print(f"  centre ({cx:.2f},{cy:.2f}) -> camSmooth ({new_l:.2f},{new_t:.2f}), "
          f"viewZoom {old_z:.2f}->{new_z:.2f}")


def main():
    print("zoom-grid probe (sprint-012 pixel-perfect zoom hardening)")
    grid_table()
    print()
    snap_check()
    print()
    pickup_check()
    print()
    framing_check()
    print()
    preset_step_check()
    print()
    if failures:
        print("zoom-grid probe: FAILED")
        for f in failures:
            print("  FAIL:", f)
        return 1
    print("zoom-grid probe: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())

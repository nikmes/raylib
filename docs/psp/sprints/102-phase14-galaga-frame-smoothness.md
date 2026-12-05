# Sprint 102 (P14-S4) — Galaga frame smoothness: path cost, loop tail and hygiene

| | |
|---|---|
| Roadmap phase | [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) |
| Sprint | P14-S4 |
| Branch / base commit | `master` @ `6509b8e5` (docs; library `-O3`, driver pspgu `b40`); port at `/home/psp/galaga-psp` |
| Started / closed | 2026-12-05 (written) / — |
| Build number(s) | `galaga-b2` onward (bumped in T0); library build id printed by `BUILD` at boot |
| Tasks | 1/11 — T9 (VFPU) decided at writing; T0–T8 and T10 open |

## 0. Handover

**Situation.** The port runs and plays, and after two fixes made while diagnosing the reported stutter it holds
60 fps in its good windows. What remains is one episodic spike and a set of small per-frame costs. This sprint
removes the spike, then proves smoothness with the instrument already in the game rather than with a feel.

Two defects were found and fixed **before** this sprint was written; they are recorded here because every number
below is measured on the fixed build, and because they explain why the sprint exists:

1. **Uninitialised `Actor`/`Enemy` fields.** `isDiving_`, `divingStartTime_` and `fireLastTime_` were never set in
   `Actor`, nor `fireRandomTime_` in `Enemy`. A garbage `fireLastTime_` makes `now - fireLastTime_` a NaN and the
   console raised **FPU Exception (IUV)** at `Enemy::decideWhenFire` (EPC `0x0880A9E0`, `sub.s`); two runs died
   this way. A garbage `isDiving_` made enemies dive and fire in bursts. Fixed in `Actor.cpp` and `Enemy.cpp`.
2. **Float math promoted to `double`.** Twelve call sites used `sin`, `cos`, `atan2`, `sqrt`, `fabs` with float
   arguments, so every call went to libm's soft-double path. `Path::advance` calls `Vec2::getLength()` in a
   0.001-step scan, so a diving enemy paid **3.7 ms per update**; the formation `sin` was **52 µs per enemy**.
   Fixed by `sinf`/`cosf`/`atan2f`/`sqrtf`/`fabsf` across six files.

Measured state after those fixes (`DIAG=1 AUTOPLAY=1 START_SCENE=2`, 60 s, lane a PSP-1000; two runs agree):

| window (300 frames) | mean | max | scene max | over 20 ms | over 33 ms |
|---|---|---|---|---|---|
| 1–3 | 16.68–16.72 ms | 18.3–18.8 | 0.2–1.4 ms | 0 | 0 |
| 4–8 | 16.73–18.57 ms | 21.8–32.7 | 7.1–17.0 ms | 1–74 | 0 |

Before the fixes the same workload read 38–47 fps, 226–263 frames over 16.7 ms, up to 194 over 20 ms and 132 over
33 ms, with `scene` peaks of **69–74 ms**. Audio was never involved: `callbacks=2669, underruns=0, errors=0`,
`max_gap_us=117192` at boot only.

**The remaining spike has a named cause.** `Actor::moveToFormation` (`src/entity/Actor.cpp:249`) staggers a
spawned enemy along its path with `for (i < advance) position_ = path_.advance(pathT_, 1.0f)`, where
`advance = order * 18` — up to **126** calls. Each `advance` (`src/infra/Path.cpp:117`) scans the curve
parameter in **0.001 steps**, calling `getPoint()` (`Path.cpp:81`, a Catmull-Rom with ~20 multiplies) and
`getLength()` at every step. One enemy spawn is therefore ~15,000 curve evaluations; a group of eight is
**7–17 ms**, which is exactly the `scene` peak and the 20–30 ms frames around it.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §6 (measurement protocol), §9 (traps), §13 (how a sprint closes).
2. [Phase 14](../phases/14-raylib-games/index.md) — exit criteria; P14-S3 still owns soak and close.
3. This sprint's §7 — the accepted baseline. Do not re-derive it; re-run it.
4. `src/infra/Path.cpp`, `src/entity/Actor.cpp`, `src/infra/raylib_impl/Game.cpp` (the loop and the DIAG
   instrument), `src/scene/Stage.cpp`, `src/infra/raylib_impl/Renderer.cpp`, `src/infra/Hud.cpp`.
5. The raylib-psp side only where a measurement points at it: `tools/pspgu/gl_texture.c` (residency),
   `src/rlpsp_math.h` (VFPU helpers, for T9's decision record).

**First action.** Freeze the build (T0): bump `GALAGA_BUILD` to `galaga-b2`, build the DIAG binary, and take the
baseline run into §7 before touching anything.

**Hard rules.**

- **No gameplay change.** Positions, speeds, spawn order and collision semantics stay identical. The path work
  caches a mapping; it does not re-parameterise the motion.
- **One variable per run.** Each task is measured with the same recipe as the baseline; a mixed build is not an
  arm.
- **The instrument decides.** `DIAG` exists and is compiled out of the release build; do not add a second timer.
- **No library change in this sprint.** If a defect is in raylib-psp, stop, write it as its own sprint, and only
  then proceed. The phase rule allows that and nothing more.
- **The port is outside version control.** T0 records a `sha256sum` manifest of the sources under test; every
  result row names that manifest. (Recommended, not required: `git init` in `/home/psp/galaga-psp`.)
- **A run is a numbered procedure**, and "closed" is a word about a run with a build id, not about a change.

## 1. Objective

Six falsifiable results:

1. **The spawn burst is gone.** `scene` max over a 60 s autoplay run is **under 3 ms**, against 7–17 ms today,
   with the same stage progression.
2. **The tail is gone.** In the same run: **zero frames over 20 ms**, zero over 33 ms, and `p95` at or below
   **16.9 ms**; today one window shows 74 frames over 20 ms.
3. **The sweep is cheaper.** `scene` median drops for a moving-enemy frame; the improvement is reported per
   `advance` call, not only in the frame total.
4. **The per-frame hygiene is measured, not assumed**: shared_ptr copies, HUD string allocations, texture lookups
   and star quads each have a before/after row or a recorded "not worth it".
5. **Residency does not reload during play.** `reloads=0` in a 60 s run, or the reload is explained and budgeted.
6. **A release build is on the card** (`EBOOT.PBP` + `res/`), boots from the XMB at 60 fps, and the changes are
   recorded in the manifest.

## 2. Why now

The phase exit criterion is "60 fps from a cold launch to game over". Today the game meets that in its good
windows and misses it in bursts, and the miss has a named, local cause. This is also the cheapest possible time
to do it: the renderer, audio and input paths are settled, the instrument exists, and every change is inside the
port rather than in the library. Later stages with more entities and bullets will build on this budget, so the
per-entity cost should be right before they arrive.

## 3. Scope

**In:** `src/infra/Path.cpp` (+ header if the table lives there), `src/entity/Actor.cpp`,
`src/infra/raylib_impl/Game.cpp` (step clamp only), `src/scene/Stage.cpp`, `src/infra/raylib_impl/Renderer.cpp`,
`src/infra/Hud.cpp`, `src/infra/StarsBackground.cpp`, `include/infra/PortConfig.hpp` (build id), and the port's
`Makefile` only if a knob is needed for a measurement arm.

**Out:** raylib-psp itself, the pspgu driver, gameplay logic, asset content, audio mixing, the EBOOT layout, and
any change that shifts a sprite, a speed or a collision rule. A sprite atlas (T7) and a texture-format change
(T8) are in scope only as decisions backed by VRAM numbers.

## 4. Preconditions (checked at writing)

- [x] Lane a (PSP-1000, port 11000, root `/home/psp/psp-lanes/p1000`) is free; the bridge starts.
- [x] `/home/psp/psp-lanes/p1000/galaga/` holds the port with `res/`; `ms0:/PSP/GAME/GALAGA/` holds the game,
      its `res/` tree and the auto-detected asset root.
- [x] `DIAG`, `VSYNC`, `START_SCENE`, `AUTOPLAY`, `RUN_SECONDS` and `GALAGA_GU_STATS` are Makefile knobs; the
      instrument is compiled out at `DIAG=0`.
- [x] The library is the shipped `-O3` build; the driver is pspgu `b40` (`--check` prints its content hash).
- [x] The two pre-sprint defects are fixed and measured (§0); the accepted baseline is in §7.
- [x] `psp-tests` gates are unaffected: this sprint does not touch the library.

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Build identity and baseline**: bump `GALAGA_BUILD` to `galaga-b2`; write a `sha256sum` manifest of the port's sources; run the DIAG baseline and record it in §7 | `todo` | the boot line prints `galaga-b2`; the manifest names the tree each row was measured on; two baseline runs agree within 0.2 ms on the mean | — |
| T1 | **Path arc-length cache**: build a `(t, cumulative distance)` table per path on first advance (1,000 samples per segment, the same 0.001 resolution the scan uses); `advance()` becomes a binary search plus interpolation; `moveToFormation`'s stagger is one lookup per call | `todo` | spawn burst gone: `scene` max < 3 ms, transition window mean ≤ 17.2 ms; a moving enemy's frame is cheaper; positions match the scan within one step | — |
| T2 | **Loop tail**: clamp the catch-up loop to 2 steps (`Game.cpp:241`) and drop the unsimulated time instead of replaying it | `todo` | after a forced 30 ms hitch the next frames are normal, not `steps=3`; no visible speed change under normal play | — |
| T3 | **shared_ptr copies**: `const auto&` in `Stage.cpp:112/123/131` | `todo` | the frame's `scene` median does not regress; no refcount traffic in the entity loops | — |
| T4 | **HUD strings and text copies**: cache `getStageStr`/`getLivesStr`/`getScoreStr`/`getHiscoreStr` and rebuild only on change; take `const std::string&` in `Renderer::drawText1` | `todo` | no `std::to_string` in the steady frame; `fmt`-class allocations per frame drop to zero by inspection; pixels unchanged | — |
| T5 | **Sprite lookup**: replace `std::map<Sprite, Texture2D>::find` per sprite with an array indexed by the enum | `todo` | every sprite still draws; `sub` median does not regress; lookup is branch-free | — |
| T6 | **Stars**: draw the visible stars with one batched emission instead of one `DrawRectangleRec` per star (conditional on T1–T5 leaving a gap) | `todo` | star field identical in a capture; `sub` median drops or the task is dropped with the number | — |
| T7 | **Sprite atlas** (conditional, structural): pack the 27 sprites into one texture so the sprite pass is one run; keep the existing `srcPosition/srcSize` seam | `todo` | one texture bind for the sprite pass; captures identical; adopt only if bind/split counts and `sub` justify it | — |
| T8 | **Residency**: explain `reload=1` during play; decide between atlas (T7), a 16-bit sprite format, or a budget change, using `pspguResidencyStats` and the driver log | `todo` | `reloads=0` in a 60 s run, or the reload's source and cost recorded; no colour gate change without a capture diff | — |
| T9 | **VFPU decision** | `done` | the decision is written with numbers, and the work is not done if it loses | After the float sweep, trig is ~1.2 µs × ~40 actors ≈ **48 µs/frame (0.3 %)**; `vfpu_sinf` (0.35 µs) would save ~34 µs but requires `PSP_THREAD_ATTR_VFPU` on the main thread, measured at **~1 ms/frame** in the raylib port. Rejected. The header stays available (`rlpsp_math.h`); revisit only if trigger counts reach thousands per frame |
| T10 | **Verify and close**: run the 60 s autoplay twice and a 5-minute soak; rebuild the release; install EBOOT + `res`; take title and stage captures; close §9 | `todo` | §8 holds; the card holds the build named in §9; the soak reaches game over without a crash | — |

### T1 design — the arc-length table

- `Path` already stores the control points; add a lazily built table `{ float t; float distance; }` sampled at the
  current scan resolution (0.001 in `t`), over segments `0 .. points_.size()-2`. Build it in `advance()` on first
  use, or in `addPoints()`/`addPoint()` when the path is final — decide by where the path stops changing
  (`moveToFormation` mutates `getLastPoint()` every frame, so the table must be invalidated only when the point
  count changes, not when the last point moves).
- `advance(currentT, distance)`: find the first sample at or past `currentT + distance` by binary search, set
  `currentT` to that sample's `t`, return `getPoint(currentT)`. Keep `getPoint()` unchanged.
- **Match the old behaviour**: the scan returns the first sample whose accumulated distance exceeds the request;
  the table must use `>` and the same 0.001 step, so a given `(t0, distance)` lands on the same sample. Verify on
  a fixed path by printing 20 `(t, x, y)` triples from the old and new code and diffing them.
- Cost: the table is ~1,000 entries per segment; a 12-point path is ~11k floats (44 KB) if built densely —
  too much for 27 concurrent enemies. Prefer a **coarser table (0.01) plus local refinement**, or share one table
  per predefined `PATH_ENEMY_PATTERN_*` (they are `const` and always the same) and build per-actor tables only for
  random challenging-stage paths. The design decision is: **shared tables for the constants, per-actor for random
  paths, 0.01 spacing with a 0.001 refinement of the final interval**, which keeps the result within one scan
  step and bounds the memory.
- Expected: spawn stagger 126 calls × (scan ~125 steps) becomes 126 × (binary search ~7 + refine ~10), i.e.
  **~15,000 curve evaluations → ~2,000**, and the same for every per-frame `advance`.

### T2 design

- `steps` is bounded at 8 today. Change the clamp to 2 and, when time is dropped, set `accumulator = 0` rather
  than letting it grow. The sim stays a fixed 1/60 step; a hitch costs simulated time, not a cascade.
- Verify with the existing HITCH lines: inject one 30 ms frame (a debug `sceKernelDelayThread` under `DIAG`) and
  check the following frames read `steps=1`.

### T4 design

- The four `HudInfo::get*Str()` build a `std::string` from `std::to_string` every call, and the HUD calls them
  every frame. Cache the string with the value it was built from; rebuild on change only.
- `Renderer::drawText1(std::string text, ...)` copies the argument; change to `const std::string&`.
  `drawText2` forwards, so it inherits the fix.

### T7 design

- 27 sprites are loaded from 27 PNGs; `drawSprite` selects the texture by enum and takes an explicit source
  rectangle, so an atlas changes the loader and the rect table, not the call sites.
- Build the atlas offline (the assets are local, and the phase forbids committing them): one 512×512 sheet with a
  rect table generated by a host script, or on device at load time with `ImageDraw`. Offline is preferred.
- Gate: title and stage captures identical, `binds` in the driver's COUNT line down to one for the sprite run.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame p95 | ≤ 16.9 ms | | |
| frames over 20 ms | 0 in 60 s | | |
| frames over 33 ms | 0 in 60 s | | |
| `scene` max | < 3 ms | | |
| `sub` median | ≤ 2 ms | | |
| `audio` max | ≤ 2 ms | | |
| residency reloads | 0 during play | | |
| heap free | stable within 16 KB over 60 s | | |
| captures | title and stage identical to the T0 captures | | |

## 7. Measurements

Protocol: lane a, PSP-1000; `DIAG=1 AUTOPLAY=1 START_SCENE=2 RUN_SECONDS=60 VSYNC=1`; one variable per arm;
control → change → control where a change is being judged. Every row names the build id and the manifest.

**Accepted baseline (2026-12-05, `galaga-b1`, pre-sprint defects fixed):**

| run | window means (ms) | over20 | over33 | scene max | notes |
|---|---|---|---|---|---|
| A | 16.68, 16.70, 16.72, 16.74, 16.75, 16.74, 16.76, 16.77, 16.75 | 0,0,0,1,1,1,2,2,2 | 0 | 16.9 | fps 57 |
| B | 16.69, 16.72, 16.70, 16.74, 16.76, 16.73, 16.81, 18.57, 16.93 | 0,0,0,1,1,1,3,74,7 | 0 | 17.0 | fps 57 |

The 74-frame window is the transition/spawn burst this sprint is about.

**To fill:**

| arm | change | mean | p95 | over20 | over33 | scene max | spawn window mean |
|---|---|---|---|---|---|---|---|
| control | none (A/B above) | | | | | | |
| T1 | path table | | | | | | |
| T2 | clamp 2 | | | | | | |
| T3 | const& | | | | | | |
| T4 | HUD strings | | | | | | |
| T5 | array lookup | | | | | | |
| T6 | stars (if run) | | | | | | |
| T7 | atlas (if run) | | | | | | |

**Spawn-cost row (T1, isolated):** time `moveToFormation` for one enemy at `advance = 126`, old and new, in
microseconds, printed once per run under `DIAG`.

**Residency (T8):** `pspguResidencyStats` at boot, after the first stage and at `done`; the driver's
`RESIDENCY`/`VRAM` lines around any reload.

## 8. Exit criteria

- [ ] T1: spawn burst under 3 ms; the transition window mean ≤ 17.2 ms; positions match the old scan within one
      step on a fixed path
- [ ] T2: a forced hitch does not cascade (`steps=1` afterwards)
- [ ] T3–T5: measured or dropped with their number; no regression in `scene`/`sub`
- [ ] T6/T7: adopted with bind/split evidence or dropped with the number
- [ ] T8: `reloads=0` in a 60 s run, or the reload explained and budgeted
- [ ] §6 budgets all hold on the final release build
- [ ] a 5-minute soak reaches game over with no crash, no FPU exception and stable heap
- [ ] title and stage captures match the T0 captures (or the diff is explained pixel by pixel)
- [ ] the release EBOOT and `res/` are installed on the card and boot from the XMB at 60 fps
- [ ] the manifest and every result row name the same source tree

## 9. Result

Not started. Record the per-task numbers, the final budget table, the soak outcome, the capture comparison, the
installed artifact hashes and the manifest. A task that loses is a result: keep its row.

State at writing (for the record, not claimed as sprint work): the two pre-sprint defects (§0) are fixed and
measured; the accepted baseline is §7; T9 is decided against VFPU with numbers.

## 10. Follow-ups

- **P14-S3** owns the 10-minute soak and the phase close; this sprint hands it a build with no unseen hitches.
- If T8 forces a texture-format decision (16-bit sprites), the colour gate must be re-taken and the change
  recorded as a rendering decision, not a perf tweak.
- If T7 (atlas) is adopted, the same atlas is the natural input for a future 2D batch experiment in this repo.
- If any task turns out to need a library change, stop and write that sprint here — the phase rule is explicit.

## 11. References

- Measurements and defects above: 2026-12-04/05 device runs on lane a; DIAG instrument in
  `/home/psp/galaga-psp/src/infra/raylib_impl/Game.cpp` (`GALAGA_DIAG`), entity split in `Stage.cpp`/`Actor.cpp`/
  `Enemy.cpp`.
- Raylib-psp evidence: [052](../sprints/052-phase11-measurement-harness.md) §9.6–9.7 (zones and baseline),
  [055](../sprints/055-phase11-frame-cpu.md) §9.4–9.6 (double census and guard), [074](../sprints/074-phase11-vfpu-helper-layer.md)
  §9 (VFPU times and error), [101](../sprints/101-phase10-pinned-2d-batch.md) (what the batcher can already do).
- Port source: `/home/psp/galaga-psp` (outside this repository; assets and EBOOT stay local).

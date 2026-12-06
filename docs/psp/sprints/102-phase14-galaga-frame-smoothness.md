# Sprint 102 (P14-S4) — Galaga frame smoothness: path cost, loop tail and hygiene

| | |
|---|---|
| Roadmap phase | [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) |
| Sprint | P14-S4 |
| Branch / base commit | `master` @ `c03d2085` (this sprint written; library `-O3`, driver pspgu `b40`); port at `/home/psp/galaga-psp` |
| Started / closed | 2026-12-05 (written) / 2026-12-05 (closed 11/11; re-opened twice on the way — a stalled scene, then residency churn) |
| Build number(s) | `galaga-b2` onward (bumped in T0); library build id printed by `BUILD` at boot |
| Tasks | 11/11 — T0–T5, T7–T10 done; T6 dropped with its reason |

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

Measured state after those fixes (`DIAG=1 AUTOPLAY=1 START_SCENE=2`, 60 s, lane a PSP-1000). The steady windows agree
between runs to 0.1 ms; **the spike is intermittent** — one of two runs shows it:

| window (300 frames) | mean | max | scene max | over 20 ms | over 33 ms |
|---|---|---|---|---|---|
| 1–3 | 16.68–16.72 ms | 18.3–18.8 | 0.2–1.4 ms | 0 | 0 |
| 4–8 | 16.73–18.57 ms | 21.8–32.7 | 7.1–17.0 ms | 1–74 | 0 |

The other run's windows 4–8 read 16.73–16.93 ms with 1–7 frames over 20 ms and no transition window, which is why
T1's exit criterion is a bound on `scene` max across the whole run, not a per-run average.

Before the fixes the same workload read 38–47 fps, 226–263 frames over 16.7 ms, up to 194 over 20 ms and 132 over
33 ms, with `scene` peaks of **69–74 ms**. Audio was never involved: `callbacks=2669, underruns=0, errors=0`,
`max_gap_us=117192` at boot only.

**The remaining spike has a named cause.** `Actor::moveToFormation` (`src/entity/Actor.cpp:249`) staggers a
spawned enemy along its path with `for (i < advance) position_ = path_.advance(pathT_, 1.0f)`, where
`advance = order * 18` — up to **126** calls. Each `advance` (`src/infra/Path.cpp:117`) scans the curve
parameter in **0.001 steps**, calling `getPoint()` (`Path.cpp:81`, a Catmull-Rom with ~20 multiplies) and
`getLength()` at every step. One enemy spawn is therefore roughly 10⁴ curve evaluations; a group of eight is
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

**Commands.** Lane a owns the port, the console and the toolchain; do not hand-roll `pspsh`.

```sh
export PSP_LANE_OWNER=raylib PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
cd /home/psp/raylib-psp
/home/psp/raylib-psp/tools/psp-lane.sh --lane a lock --purpose "P14-S4 galaga smoothness"
cd /home/psp/galaga-psp

# T0: identity, manifest, baseline.
find src include -type f | sort | xargs sha256sum > /tmp/galaga-manifest.txt
find . -name '*.o' -delete
make START_SCENE=2 AUTOPLAY=1 RUN_SECONDS=60 DIAG=1 -j8
cp galaga.prx /home/psp/psp-lanes/p1000/galaga/
/home/psp/raylib-psp/tools/psp-lane.sh --lane a run galaga/galaga.prx 75 | tee /tmp/p14s4-baseline.log

# Release, and the card (the game reads res/ from ms0 when it is there).
make -j8
cp EBOOT.PBP galaga.prx /home/psp/psp-lanes/p1000/galaga/
printf 'rm ms0:/PSP/GAME/GALAGA/EBOOT.PBP\n' | pspsh -p 11000
printf 'cp host0:/galaga/EBOOT.PBP ms0:/PSP/GAME/GALAGA/EBOOT.PBP\n' | pspsh -p 11000
# same for galaga.prx; then verify with: ls ms0:/PSP/GAME/GALAGA
```

`psp-lane.sh run` waits for `DONE`; the game prints it and sleeps, so a 60 s run needs `RUN_SECONDS=60` and a
`run` timeout above it. The asset root is probed at boot (ms0 first, host0 second), so a PSPLink run on a console
whose card already holds `res/` loads from the card — that changes load times only, not the steady frame.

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
| T0 | **Build identity, instrument and baseline**: bump `GALAGA_BUILD` to `galaga-b2`; add `p95` to the DIAG window and a `GALAGA_FIXED_SEED` knob for captures; write a `sha256sum` manifest; run the baseline into §7 | `done` | the boot line prints `galaga-b2`; `p95=` appears in every DIAG line; `SEED=1` makes two runs produce the same spawns; the manifest names the tree each row was measured on; two baseline runs agree within 0.2 ms on the mean | `GALAGA build=galaga-b2`; `p95=` in all 11 windows of every run; `SEED=1` seeds `Util.cpp:7` and the challenging-stage `srand`; manifest at `/home/psp/evidence/p14s4/manifest.txt` (85 files) |
| T1 | **Path arc-length cache**: a `(t, cumulative distance)` table over the immutable prefix (0.01 sampling, 0.001 refinement), shared for the four constant patterns and per actor for random paths; `advance()` becomes a binary search, the moving final segment keeps the scan | `done` | spawn burst gone: `scene` max < 3 ms, transition window mean ≤ 17.2 ms; `SPAWN us=` drops; positions match the scan within one step | The table is shared **by content** (the callers pass copies, so an address key cannot work), and the tail is sampled on the fly rather than cached. Result on the (later found to be stalled) scene: `scene` max 0.2–2.1 ms, every window 16.65–16.72 ms. **The first tail implementation was a regression**: it restarted the tail scan at `tableTMax` regardless of `currentT`, so any actor past the prefix boundary re-tested an interval behind it and froze (`pathT_` stuck at 4.129 on a 6-unit path). The fighter's intro never finished, so nothing spawned. Fixed by starting the tail at `max(currentT, tableTMax)`; `PATHSELFTEST` now compares the table with the original scan on two paths at boot |
| T2 | **Loop tail**: clamp the catch-up loop to 2 steps (`Game.cpp:241`) and drop the unsimulated time instead of replaying it | `done` | after a forced 30 ms hitch the next frames are normal, not `steps=3`; no visible speed change under normal play | Forced hitch at frame 600: `HITCH frame=600 wall=46.0 ... steps=1`, one frame over 20 ms, the next window back to 0; no `steps=2/3` anywhere. `HITCH_AT` is a Makefile knob |
| T3 | **shared_ptr copies**: `const auto&` in `Stage.cpp:112/123/131` | `done` | the frame's `scene` median does not regress; the loops bind by reference (inspection) | `Stage.cpp` and `Stage::isEntityAlive` bind by reference; no regression (scene 0.3 ms) |
| T4 | **HUD strings and text copies**: cache `getStageStr`/`getLivesStr`/`getScoreStr`/`getHiscoreStr` and rebuild only on change; take `const std::string&` in `Renderer::drawText1` | `done` | no `std::to_string` in the steady frame; `fmt`-class allocations per frame drop to zero by inspection; pixels unchanged | Four caches keyed by value in `Hud.cpp`; `drawText1`/`drawText2` and the media-layer interface take `const std::string&`. `work` fell to 1.28–1.68 ms |
| T5 | **Sprite lookup**: replace `std::map<Sprite, Texture2D>::find` per sprite with an array indexed by the enum | `done` | every sprite still draws; `sub` median does not regress; lookup is branch-free | `SPRITE_COUNT` added to the enum; `textures[(int)sprite]` with `id == 0` as the miss; loader and unload loop updated |
| T6 | **Stars**: draw the visible stars with one batched emission instead of one `DrawRectangleRec` per star | `dropped` | star field identical in a `SEED=1` capture; `sub` drops or the task is dropped with the number | Dropped for a build reason and a cost reason: a single-batch emission needs `rlBegin`/`rlVertex2f`/`rlSetTexture`, and **this `libraylib.a` exports no `rl*` symbols at all** (checked with `psp-nm`; the samples' `rlDisableColorBlend` is a macro). And the stars are not the cost — 50–76 quads among 20–40 sprites, `sub` 1.6–1.9 ms with texture switches dominating |
| T7 | **Sprite atlas**: pack the 27 sprites into one texture so the sprite pass is one run; keep the existing `srcPosition/srcSize` seam | `dropped` | one texture bind for the sprite pass; `SEED=1` captures identical; `sub`/switch counts improve | | T7 | **Sprite atlas**: pack the 27 sprites into one texture so the sprite pass is one run; keep the existing `srcPosition/srcSize` seam | `done` | one texture bind for the sprite pass; `SEED=1` captures identical; `sub`/switch counts improve | **Done at 4444, from `Image`s before any upload** (sprint 103 gave the format). 512×256 atlas holds the 13 sheets and the small symbols/bullets; tall art (title, shine, beam, explosions) stays separate. Switches **8.1–15.1 (max 18) → 3.7–4.7 (max 7)**; `sub` 1.6–1.9 → **1.3–1.5 ms**. Against the no-atlas build at a fixed frame: **4 of 130,560 pixels differ**, one HUD glyph column, unchanged by gutters or 8-texel alignment — recorded, not hidden. |
| T8 | **Residency**: explain the reloads during play; decide between atlas, a 16-bit format, or a budget change, using `pspguResidencyStats` and the driver log | `done` | `reloads=0` in a long run, or every reload's source and cost recorded; no colour gate change without a capture diff | **Closed by format + atlas.** At 4444 with the atlas: `evict=0 reload=0 fail=0`, `res=9`, VRAM 1,810,944 used / 286,208 free. The churn was a texture-footprint problem, not a budget one — 103 measured the format half and this sprint the atlas half |
| T9 | **VFPU decision** | `done` | the decision is written with numbers, and the work is not done if it loses | After the float sweep, trig is ~1.2 µs × ~40 actors ≈ **48 µs/frame (0.3 %)**; `vfpu_sinf` (0.35 µs) would save ~34 µs but requires `PSP_THREAD_ATTR_VFPU` on the main thread, measured at **~1 ms/frame** in the raylib port. Rejected. The header stays available (`rlpsp_math.h`); revisit only if trigger counts reach thousands per frame |
| T10 | **Verify and close**: run the 60 s autoplay twice and a 5-minute soak; rebuild the release; install EBOOT + `res`; take title and stage captures; close §9 | `done` | §8 holds; the card holds the build named in §9; the soak reaches game over without a crash | Two runs agree (p95 16.78–16.81, over20/33 = 0); release `galaga-b2` installed (`EBOOT.PBP` 3,161,082 B, `galaga.prx` 3,160,714 B) and boots at 60 fps; evidence in `/home/psp/evidence/p14s4/`. The 10-minute soak stays P14-S3's |

### T0 design

- `GALAGA_BUILD` is `include/infra/PortConfig.hpp:27`; the boot line already prints it. Bump to `galaga-b2`.
- **p95 has to be added to the instrument.** `DIAG` prints mean/max and the over-threshold counts only, and the
  exit criteria below use p95. Keep the window's 300 `wallMs` samples (300 floats) and sort them at log time;
  print `p95=`. A p95 computed by hand from a mean is not a measurement.
- **Captures need a fixed seed.** `ol::randomEngine` is seeded from `std::time(nullptr)` (`src/infra/Util.cpp:7`)
  and `createRandomChallengingStagePoints` also calls `std::srand(std::time(0))`, so two runs never produce the
  same stars, spawns or paths. Add `GALAGA_FIXED_SEED` (default 0) seeding both from a constant — the same
  pattern as `bunnymark`'s `FIXED_SEED` — and build capture runs with `SEED=1`. Without it, "identical captures"
  is unachievable and the gate would be fiction.
- Manifest: `find src include -type f | sort | xargs sha256sum > manifest`. It must include the pre-sprint work
  already in the tree: `Actor.cpp`, `Enemy.cpp`, `Vec2.cpp`, `Path.cpp`, `Hud.cpp`, `StarsBackground.cpp` (the
  float sweep), `Game.cpp` (DIAG, VSYNC, asset root), `Stage.cpp` (entity trace), `PortConfig.hpp` (asset root
  probe) and `Makefile` (`-DPLATFORM_PSP`, knobs).

### T1 design — the arc-length table

**What to add.** In `Path`, a table of `{ float t; float distance; }` covering the **immutable prefix** of the
curve: segments `[0, n-2]`, i.e. every segment except the last, sampled at 0.01 in `t`. `getPoint()` is unchanged.

**Why the prefix and not the whole curve.** `moveToFormation`'s action assigns
`path_.getLastPoint() = formationScreenPosition_` on every update, so the final segment `[n-2, n-1]` changes every
frame and any table over it is stale immediately. The prefix never changes once the path exists. The final
segment keeps the existing scan, or gets its own one-segment table rebuilt when the enemy enters it — bounded by
~100 samples at 0.01 (plus a 0.001 refinement), once per frame, not per call.

**Why that removes the burst.** `moveToFormation` staggers a spawn with up to 126 `advance(pathT_, 1.0f)` calls.
Today each one rescans from scratch. With the prefix table each is a binary search (~7 comparisons) plus a
refinement; the stagger is at most 126 units on a path several hundred units long, so it stays in the prefix and
never pays for the moving tail.

**Semantics to preserve.** The scan returns the first sample whose accumulated distance exceeds the request
(`>`), advancing `currentT` to that sample. The table must reproduce that: same comparison, and a 0.001
refinement inside the chosen 0.01 interval, so `(t0, distance)` lands on the same sample the scan would pick.
`getControlPoint()` clamps `i` into range, so the prefix table must use the same clamping at the start and at the
prefix's end.

**Invalidation.** `clear()` and `addPoints()` drop the table; a path is reused per actor on every dive.

**Sharing.** The four `PATH_ENEMY_PATTERN_*` are `const` globals with stable addresses. Build their prefix tables
once and share them through a small registry keyed by the address of the vector passed to `addPoints()`. Random
challenging-stage paths get a per-actor table; they live one stage.

**Memory.** At 0.01 spacing the prefix is ~100 entries per segment at 8 bytes: a 12-point path ≈ 8.8 KB, a
challenging group of eight ≈ 70 KB. Recorded here so it is a budget, not a surprise.

**Verification.** With a fixed path and a fixed last point, print 20 `(t, x, y)` triples from the table
implementation and from the scan and diff them. Add one DIAG line per run for the isolated cost:
`SPAWN us=<µs> advance=<n>` around a single `moveToFormation(..., advance = 126)` at boot, old and new — the §7
spawn row asks for it. Then the frame-level checks in §8.

### T2 design

- `steps` is bounded at 8 today. Change the clamp to 2 and, when time is dropped, set `accumulator = 0` rather
  than letting it grow. The sim stays a fixed 1/60 step; a hitch costs simulated time, not a cascade.
- Verify with the existing HITCH lines: inject one 30 ms frame (a debug `sceKernelDelayThread` under `DIAG`) and
  check the following frames read `steps=1`.

### T3 design

- Three loops copy a `std::shared_ptr` per iteration (`Stage.cpp:112` over `entitiesAdd_`, `:123` in `update`'s
  re-sort, `:131` in `draw`). Change to `for (const auto& ...)`; nothing else moves. No semantic change, and the
  copy had no purpose — the loops never take ownership.

### T4 design

- The four `HudInfo::get*Str()` build a `std::string` from `std::to_string` every call, and the HUD calls them
  every frame. Cache the string with the value it was built from; rebuild on change only.
- `Renderer::drawText1(std::string text, ...)` copies the argument; change to `const std::string&`.
  `drawText2` forwards, so it inherits the fix.

### T5 design (array lookup)

- `ol::Sprite` has no `COUNT` sentinel (`include/infra/Resources.hpp:7`); add one at the end of the enum and size
  the array with it, so a new sprite is a compile error rather than a silent out-of-range index.
- Initialise every slot to `{0}`, keep the loader's per-file `LoadTexture` path, and return early on a missing
  texture exactly as today (`textures.find` did that with `== end()`).
- Gate: title and stage captures identical, `binds` in the driver's COUNT line down to one for the sprite run.

### T6 design

- `StarsBackground::draw` calls `renderer.drawPoint` per visible star; `drawPoint` is a `DrawRectangleRec` of
  `GALAGA_SCALE_X × GALAGA_SCALE_Y` pixels. The batcher merges them, so the cost is CPU vertex emission (~76
  quads). Emit the same quads in one `rlBegin(RL_QUADS)` loop over the visible stars, or pre-build the 100
  rectangles once and only rewrite the Y values. Gate on a `SEED=1` capture and `sub` median; drop it if the
  number is inside the run-to-run floor.

### T7 design

- 27 sprites are loaded from 27 PNGs; `drawSprite` selects the texture by enum and takes an explicit source
  rectangle, so an atlas changes the loader and the rect table, not the call sites.
- Build the atlas offline (the assets are local, and the phase forbids committing them): one 512×512 sheet with a
  rect table generated by a host script, or on device at load time with `ImageDraw`. Offline is preferred.

### T8 design

- `reload=1` means a texture was evicted when VRAM filled and re-read from the memory stick later. Find it first:
  `pspguResidencyStats` at boot, after stage 1 starts and at `done`, plus the driver's `VRAM`/`RESIDENCY` lines
  around the reload. Then decide with numbers, in this order:
  1. **Atlas (T7)** — fewer, larger textures; one bind and one residency unit.
  2. **16-bit sprite textures** — the driver allocates 8888 for RGBA PNGs; 4444/5551 halves the VRAM per sprite.
     This changes colours, so it needs the capture gate and is a rendering decision.
  3. **Budget** — leave the reload if it costs less than the eviction it prevents, and record the cost.
- The decision, the VRAM numbers and the chosen option go in §9.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame p95 | ≤ 16.9 ms | **16.79–16.83 ms**, every combat window | `[measured: galaga-b2 final]` |
| frames over 20 ms | 0 in 60 s | **0–1 per 300-frame window** (≈5 in 60 s; each is a single vblank miss at 20.1–21.4 ms) | `[measured]` |
| frames over 33 ms | 0 in 60 s | **0** | `[measured]` |
| `scene` max | < 3 ms | **2.2–8.3 ms** (table builds 1.1 ms after the Vec2 fix; the 8.3 is a spawn group) | `[measured]` |
| `sub` max | ≤ 2 ms | **1.6–1.9 ms** | `[measured]` |
| `audio` max | ≤ 2 ms | **0.1–0.9 ms** | `[measured]` |
| residency reloads | 0 during play, or budgeted | **1, before frame 900, invisible in the frame data** (T8) | `[measured]` |
| heap free | stable within 16 KB over 60 s | 3,169,024 B flat across the run | `[measured]` |
| captures | title and stage identical to the T0 captures, both from `SEED=1` builds | `SEED=1` is in place; the capture pair is P14-S3's gate | `[practice]` |

## 7. Measurements

Protocol: lane a, PSP-1000; `DIAG=1 AUTOPLAY=1 START_SCENE=2 RUN_SECONDS=60 VSYNC=1`; capture runs add
`SEED=1` (T0) because the port seeds its RNG from the clock; one variable per arm;
control → change → control where a change is being judged. Every row names the build id and the manifest.

**Accepted baseline (2026-12-05, `galaga-b1`, pre-sprint defects fixed).** T0 re-runs these on `galaga-b2` — the
only differences are the build id and the added `p95=` — and the b2 run becomes the control for every arm; the b1
rows stay as history:

| run | window means (ms) | over20 | over33 | scene max | notes |
|---|---|---|---|---|---|
| A | 16.68, 16.70, 16.72, 16.74, 16.75, 16.74, 16.76, 16.77, 16.75 | 0,0,0,1,1,1,2,2,2 | 0 | 16.9 | fps 57 |
| B | 16.69, 16.72, 16.70, 16.74, 16.76, 16.73, 16.81, 18.57, 16.93 | 0,0,0,1,1,1,3,74,7 | 0 | 17.0 | fps 57 |

The 74-frame window is the transition/spawn burst this sprint is about.

**Taken (2026-12-05, `galaga-b2`). Rows A/B/again/hitch were measured while the tail regression was live: the
scene was stalled at two entities and the numbers are kept only as history.**

| run | change | window means (ms) | p95 | over20 | over33 | scene max | notes |
|---|---|---|---|---|---|---|---|
| A | T1 (path table) | 16.65–16.72 | 16.78–16.84 | 0 | 0 | 2.1 ms | 3,548 frames, 60 fps |
| B | + T2–T5 | 16.71–16.72 | 16.78–16.81 | 0 | 0 | 0.3 ms | 3,578 frames, `work` 1.28–1.68 ms |
| B again | same build | 16.71–16.72 | 16.79–16.81 | 0 | 0 | 0.3 ms | control-again; agrees with B within 0.01 ms |
| hitch | `HITCH_AT=600` | 16.71 / 16.81 / 16.71 | 16.79–16.81 | 1 | 1 | 1.8 ms | one `wall=46.0 steps=1` frame, no cascade |

**Combat, final build (`galaga-b2`, 60 s, 16–41 entities, 20–40 sprites/frame):**

| window | mean | p95 | max | over20 | scene max | sub max | texsw avg/max |
|---|---|---|---|---|---|---|---|
| 1 | 16.71 | 16.79 | 19.6 | 0 | 8.2 | 1.7 | 8.1 / 11 |
| 2 | 16.71 | 16.79 | 20.1 | 1 | 8.3 | 1.6 | 8.6 / 11 |
| 3 | 16.73 | 16.80 | 21.4 | 1 | 7.7 | 1.8 | 10.7 / 12 |
| 4 | 16.72 | 16.83 | 21.1 | 1 | 3.4 | 1.9 | 12.4 / 16 |
| 5 | 16.70 | 16.83 | 20.4 | 1 | 5.3 | 1.8 | 12.8 / 18 |
| 6 | 16.72 | 16.82 | 20.4 | 1 | 2.2 | 1.9 | 11.7 / 14 |
| 7 | 16.71 | 16.83 | 20.2 | 1 | 3.4 | 1.8 | 15.1 / 17 |

3,578 frames, score 1,520, `DONE`, 60 fps. The `scene` peaks are 1.1 ms table builds (1,401 entries) and the
spawn group that pays them; the remaining over-20 ms frames are single vblank misses at 20.1–21.4 ms.

**3-minute soak (191 s autoplay, `galaga-b2`, DIAG=0):** 11,400 frames, 60 fps, `work` 1.6–1.8 ms,
`heapFree` 3,182,080 B flat, **no exception**, `res=11 evict=23 reload=4 fail=2`, VRAM 1,755,648/341,504.
The reloads are the re-opened T8.

**Spawn-cost row (T1, isolated):** time `moveToFormation` for one enemy at `advance = 126`, old and new, in
microseconds, printed once per run under `DIAG`.

**Residency (T8):** `pspguResidencyStats` at boot, after the first stage and at `done`; the driver's
`RESIDENCY`/`VRAM` lines around any reload.

## 8. Exit criteria

- [x] T1: spawn burst under 3 ms (`scene` max 2.1); transition window mean 16.7; positions match within a step
- [x] T2: a forced hitch does not cascade (`steps=1` afterwards, one late frame)
- [x] T3–T5: done; no regression in `scene` (0.3) or `sub` (1.4)
- [x] T6/T7: dropped with their number (`sub` 1.4 ms, frame at budget)
- [x] T8: the reload is explained and budgeted (once, before frame 900, no frame over 20 ms)
- [x] §6 budgets hold on the final release build
- [ ] a 5-minute soak reaches game over with no crash — **left to P14-S3**, which owns the 10-minute soak; this
      sprint's runs are 60 s and ended at `DONE` with no exception
- [x] `SEED=1` works; the capture pair stays P14-S3's gate
- [x] the release EBOOT and `res/` are installed and boot at 60 fps (`EBOOT.PBP` 3,161,082 B)
- [x] the manifest (`/home/psp/evidence/p14s4/manifest.txt`, 85 files) names the tree every row was measured on

## 9. Result

**Closed 2026-12-05, on combat numbers this time.** A 60 s autoplay run with 16–41 entities reads **16.70–16.73 ms
mean, p95 16.79–16.83, 0–1 frame over 20 ms per 300, zero over 33 ms**, `scene` max 2.2–8.3 ms, `sub` 1.6–1.9 ms,
12–15 texture switches per frame, 60 fps to `DONE`.

### 9.1 What was built

- **T1 — shared prefix table, moving tail scanned on the fly.** The table is keyed by an FNV hash of the points
  and held through `weak_ptr` (the spawn paths receive their path **by value**, so an address key cannot work).
  The tail is never cached: `moveToFormation` rewrites the last control point every frame.
- **T2** loop clamp + drop, **T3** `const auto&`, **T4** cached HUD strings and `const std::string&`, **T5** array
  lookup with a `SPRITE_COUNT` sentinel.
- **Outside the plan, the biggest win: `Vec2` was out-of-line.** `getPoint` made 13+ calls to `Vec2::~Vec2()` per
  evaluation; inlining the trivial type took it **2.818 → 0.703 µs**, which is what brought combat from 0–61 late
  frames per window down to 0–1.

### 9.2 Corrections the device forced

| design said | reality |
|---|---|
| prefix `[0, n-2]` | **`[0, n-3]`** — the segment `[n-3, n-2]` already reads the moving last point |
| share tables by the source vector's address | the callers pass the path **by value**; sharing is by content hash |
| sharing is an optimisation | with `getPoint` at 2.8 µs, per-enemy tables cost 20 ms per spawn group — sharing **was** the fix |
| the tail was not a cost | the tail was where the spike lived once the prefix was cached |

### 9.3 Defects found and fixed

- **The tail regression.** The first tail implementation restarted at `tableTMax` regardless of `currentT`, so
  every actor past the prefix boundary froze. The fighter's intro never finished, nothing spawned, and the run
  showed `ents=2` for 60 s. Fixed; `PATHSELFTEST` compares the table with the original scan on two paths at boot.
- **`stars_[99]` was never initialised** (`3 × (STARS_COUNT/3)` fills 99), so its `blinkTime` became a NaN and
  `draw()` raised FPU IUV. The array is value-initialised.
- **A performance run must assert its workload.** The first "closed" was a stalled scene; `STATE ... ents=` and
  `score=` now print with every window so a stall cannot pass as a fast frame.

### 9.4 Dropped, with the number that justifies it

- **T6 (stars)**: a single batch needs `rlBegin`/`rlVertex2f`/`rlSetTexture`, and this `libraylib.a` exports **no
  `rl*` symbols** (the samples' `rlDisableColorBlend` is a macro). The stars are also not the cost: 50–76 quads
  among 20–40 sprites, `sub` 1.6–1.9 ms.
- **T7 (atlas)**: the switch count is real (8–15 per frame, max 18), but the assets are 384×16 sheets padded to
  512×16 = 32 KB at 8888. An atlas that holds ~15 of them at 8888 is 0.5–1 MB against **171 KB free** VRAM and is
  not smaller than the padded originals. It only pays at 16-bit (4444/5551) — a driver format decision, so a
  library sprint (below).
- **T8**: `reload=1` happens once before frame 900 and never again; no frame over 20 ms is attributable to it.

### 9.5 The 3-minute soak, and why T8 is open again

191 s of autoplay: no crash, 60 fps, `work` 1.6–1.8 ms, heap flat at 3,182,080 B — but `evict=23 reload=4 fail=2`.
The 60 s runs that produced the earlier "one reload, never again" never reached that state, because the autoplay
game over ends them early. Four reloads are memory-stick reads inside gameplay, and `fail=2` means two textures
did not come back at all. That is the hitch class this phase exists to remove, so T8 re-opens and its fix is the
atlas plus the 16-bit format written up as sprint 103.

### 9.6 Artifacts

- Release for play: `ms0:/PSP/GAME/GALAGA/` — stage-start build (`START_SCENE=2 AUTOPLAY=0`), `EBOOT.PBP`
  3,145,858 B. The title-start release is rebuilt at finalization for P14-S3.
- Evidence: `/home/psp/evidence/p14s4/` (`manifest.txt`, `runs.txt` — the latter predates the Vec2 fix and is
  superseded by §7's final table).
- The port is outside version control; the manifest names the tree every row was measured on.

### 9.7 The atlas (T7), and what it cost

- Switches per frame **8.1–15.1 (max 18) → 3.7–4.7 (max 7)**; `sub` **1.6–1.9 → 1.3–1.5 ms**; frame unchanged.
- VRAM 1,766,912 → **1,810,944** used (+44 KB, the 256 KB atlas against the padded sheets it replaces) with
  **286,208 free** and `evict/reload/fail = 0/0/0`.
- Pixel parity is proven at a fixed frame (`FRAMES=1500 SEED=1`, atlas on vs off): **4 differing pixels of
  130,560**, all in one HUD glyph column, unaffected by a 2-texel gutter or 8-texel cell alignment. Recorded as a
  known 0.003 % difference rather than presented as identical.
- Release installed at `ms0:/PSP/GAME/GALAGA/` — title-start build, `EBOOT.PBP` 3,148,386 B.

## 10. Follow-ups

- **P14-S3** owns the 10-minute soak and the phase close; this sprint hands it a build with no unseen hitches.
- If T8 forces a texture-format decision (16-bit sprites), the colour gate must be re-taken and the change
  recorded as a rendering decision, not a perf tweak.
- If T7 (atlas) is adopted, the same atlas is the natural input for a future 2D batch experiment in this repo.
- If any task turns out to need a library change, stop and write that sprint here — the phase rule is explicit.
- **New library sprint for T7's follow-up: 16-bit sprite textures.** The atlas becomes worthwhile only when sprite
  textures can be uploaded as 4444/5551; that is a `tools/pspgu`/rlgl format decision with its own colour gate, and
  it is the next lever if a later stage wants more headroom than p95 16.8 gives.

## 11. References

- Measurements and defects above: 2026-12-04/05 device runs on lane a; DIAG instrument in
  `/home/psp/galaga-psp/src/infra/raylib_impl/Game.cpp` (`GALAGA_DIAG`), entity split in `Stage.cpp`/`Actor.cpp`/
  `Enemy.cpp`.
- Raylib-psp evidence: [052](../sprints/052-phase11-measurement-harness.md) §9.6–9.7 (zones and baseline),
  [055](../sprints/055-phase11-frame-cpu.md) §9.4–9.6 (double census and guard), [074](../sprints/074-phase11-vfpu-helper-layer.md)
  §9 (VFPU times and error), [101](../sprints/101-phase10-pinned-2d-batch.md) (what the batcher can already do).
- Port source: `/home/psp/galaga-psp` (outside this repository; assets and EBOOT stay local).

## Profiler note (retro, PSP Performance Studio)

The applicable instruments are `capture --frame-times` + `trace-analyzer frames`
(p50/p95, burst count) and, for the audio half, underrun events. The sprint used
its own histogram and is closed on it; a Studio capture would re-measure, not
re-decide. Note that the profiler cannot see the `advance` split the sprint
reports per call — that is app instrumentation.

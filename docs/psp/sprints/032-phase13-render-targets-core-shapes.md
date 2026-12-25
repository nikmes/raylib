# Sprint 032 (P13-S9) — Render targets: core and shapes samples

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S9 |
| Branch / base commit | `master` @ `796514331` (158 closed; 031/159/155/145/153/154 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B) |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged; 9 port PRXs built (`NATIVE=1`) and run 600 frames on Lane B; `rtt_probe` MODE=rtt + `rtt_budget` probes PASS |
| Tasks | 5/5 done |
| Status | **Closed** — 2026-12-25. RTT re-verified on b64; 11 core/shapes rows resolved: 9 ported with two identical 391,734 B captures each, 2 dropped (`core_vr_simulator`, `shapes_top_down_lights`); `G4` closed for core/shapes (5 texture rows left for P13-S10); ledger 129/227 ported, 11 possible, 54 blocked, 33 drop (core 30/0/6/13, shapes 44/0/0/1); no library/driver change; evidence `/home/psp/evidence/p13s9/` |

## 0. Handover

**Situation.** Gate `G4` (render targets / FBO) previously blocked 16
samples because the GL11 path returned 0 from `rlLoadFramebuffer()` and left
the target texture blank. Phase 10 has since closed with render-target
support in the native backend/driver `b63` (RTT probes, colour-only targets,
multiply/filter); this sprint **re-verifies the current RTT capability** and
ports the 11 core/shapes consumers before the texture-heavy wave (P13-S10).
`core_vr_simulator` additionally needs shaders and follows the `G9` policy.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — gate `G4`, wave W3,
   core/shapes tables; the render-target rows in
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) and
   [Sprint 065/076](065-phase10-render-to-texture.md) — current RTT/backend
   facts, sync/filter/flip traps; `psp-tests/rtt_probe`, `clear_probe`.
3. [P13-S1 (024)](024-phase13-harness-and-tier-a.md), [P13-S2 (025)](025-phase13-texture-paths.md)
   — harness/capture rules; `core_render_texture.c` and related
   `examples/core`/`examples/shapes` sources.
4. `docs/psp/memory-map.md` §7/§8/§9/§13 — VRAM/target/FBO traps,
   `PSP_GU_DEPTH`/target colour restrictions, capture protocol.

**First action.** Verify the current native build/driver `b63` render-target
path with `rtt_probe` (and a minimal `BeginTextureMode`/`EndTextureMode`
consumer) on Lane B; confirm the target is not blank, orientation/blend and
sampling are correct, and record the exact supported target formats/limits
before porting `core_render_texture` first.

**Readiness audit (2026-12-25).** Verified on `796514331` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; evidence
`/home/psp/evidence/p13s9/readiness-summary.md`, `rtt_probe_rtt.{log,raw}`,
`rtt_budget.{log,raw}`. Keep these pinned while implementing:

- **RTT is live on b64.** `rtt_probe` MODE=rtt: 256×256 target
  `FBO id=1 tex=3 depth=1`, `free=916,992 → 515,584`, pattern upright
  (RED/GREEN/BLUE/YELLOW quadrants, BLACK centre), `DONE`. `rtt_probe` builds;
  `pspgu-build.sh --check` reports `b64` (`4903f2d0…`), not `b63`.
- **Orientation:** GE targets and their sampler are top-down — sample with a
  POSITIVE source height. Upstream's negative-height flip
  (`(Rectangle){0,0,w,-h}`, `sourceRect->height = -h`) must be dropped or the
  image is upside down. `DrawTexture(target.texture,0,0)` is upright (verified).
- **Sync:** driver marks the target dirty on unbind and does
  `sceGuTexSync()` + `sceGuTexFlush()` in `applyTexture`
  (`tools/pspgu/gl_texture.c:743-757`) on the next bind; no app-level sync, no
  `sceGuSync` at unbind. Targets are pinned, linear, shadowless.
- **Alpha:** targets sample as opaque RGB (`GU_TCC_RGB`); the GE draw buffer
  retains no alpha in 4444/5551/8888 (p7s7 alpha probe UNSUPPORTED). No
  transparent-background render textures.
- **Formats:** 5650 targets work (`PSP_SetTextureFormat(PSP_TEXTURE_5650)` +
  `LoadRenderTextureEx(w,h, PIXELFORMAT_UNCOMPRESSED_R5G6B5)`), including with
  3D depth and depth test (phase D PASS). Colour-only FBO (no depth) works via
  `rlLoadFramebuffer()` + `rlLoadTexture(NULL,w,h,R8G8B8A8,1)` +
  `rlFramebufferAttach(..., COLOR_CHANNEL0, TEXTURE2D, 0)` into a
  `RenderTexture2D` (phase C PASS). Tiny targets (24×24 → stride 64) and
  bilinear sampling of targets work; custom MIN/MAX blend equations do not.
- **VRAM budget** (free after default font = 916,992 B; colour =
  padW×padH×bpp; depth = padW×max(272,padH)×2; attach promotion peak =
  2×colour + depth):
  - pad 256×256 (180×180, 180×204, 200×220, 240×136, 160×90→256×128): 8888
    colour 262,144 / 5650 131,072, depth 139,264 → 8888 peak 663,552, 5650 peak
    401,408 — fits.
  - pad 512×256 (240×272, 320×240, 320×180): 8888 peak 1,327,104 **FAIL**
    (device-verified), 5650 peak 802,816 **PASS** (device-verified), depth
    278,528; 240×272 5650 depth 262,144.
  - pad 512×512 (480×272, 300×300, 3840×2160): **FAIL both** (peak ≥1,572,864;
    3840 also >1024 GE limit).
  - two targets: two 256² 8888 **FAIL** (second promotion needs 262,144 with
    253,440 free, device-verified); two 256² 5650 **PASS** (free 376,320);
    two colour-only 256² 8888 **PASS** (free 392,704); two 240×272 5650 with
    depth fail by budget, colour-only 240×272 5650 fits by budget.
- **11-row classification:** 9 port + 2 drop. Ports: `core_render_texture`
  (RT 180×180 8888), `core_2d_camera_split_screen` (2× 200×220 5650 or
  colour-only 8888), `core_3d_camera_split_screen` (2× 180×204 5650 with
  depth), `core_smooth_pixelperfect` (160×90 8888), `core_viewport_scaling`
  (64×64, 256×240 5650, 320×180 5650; replace the 3840×2160 entry),
  `core_window_letterbox` (game 320×240 5650, bilinear letterbox),
  `shapes_bullet_hell` (CPU 24×24 bullet sprite — target alpha unsupported;
  reduce `MAX_BULLETS` from 500000, ~12 MB heap), `shapes_double_pendulum`
  (240×136 target 2×, fixed dt, alpha fade into target to verify),
  `shapes_lines_drawing` (240×136 canvas 2×, nub mouse + stroke schedule).
  Drops: `core_vr_simulator` (G9: fragment distortion shader; 2160×1200 target
  pads 4096×2048 > 1024), `shapes_top_down_lights` (needs MIN/MAX blend
  equations, alpha targets and up to 16 full-screen mask RTs).
- **Harness traps:** `run_sample.sh` hardcodes Lane A (`PSPDEV=/home/psp/pspdev`,
  `HOSTFS=/tmp/s3`) — use the Lane B command block below (never pipe `lock`);
  no sample needs staged assets (do not stage `distortion.fs`); held keys /
  mouse paths need a deterministic frame schedule (`psp_input.h` only schedules
  `IsKeyPressed`/`IsMousePressed`); replace `GetTime()`/`GetFrameTime()` with
  `frame/60` and seed `GetRandomValue` (`core_window_letterbox`); omit
  `DrawFPS`; scale text/font sizes when a target is downscaled.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/core/<name>/` or `shapes/<name>/` with provenance.
- **No renderer/driver/platform change.** If RTT is still absent or a
  sample needs a missing capability (e.g. shader, 3D split-screen feature),
  record `blocked`/`drop` with gate/owner; do not edit `tools/pspgu/` or core
  RTT code.
- **Sync/order rule.** Do not read a render target before it is complete;
  follow the documented RTT sync/flip/multiply rules and verify two identical
  captures.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s9/`.
- **Shader samples follow P13-S16 (158):** `core_vr_simulator` is `drop`
  unless a fixed-function/CPU rewrite is explicitly feasible; do not fake a
  shader effect.
- **Ledger discipline.** Update rows/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s9
make -C psp-tests/rtt_probe clean && make -C psp-tests/rtt_probe MODE=rtt NATIVE=1

# after creating a port under psp-tests/samples/core/<name>/ or shapes/<name>/:
make -C psp-tests/samples/<cat>/<name> clean
make -C psp-tests/samples/<cat>/<name> NATIVE=1
cp psp-tests/samples/<cat>/<name>/<name>.prx "$HOSTFS/<name>.prx"

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S9 render targets" > /home/psp/evidence/p13s9/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s9/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s9/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the verified
Lane B procedure. Sample pattern: `TARGET = <name>`; `include ../../Makefile.inc`.

**Do not touch.** `examples/`, driver `tools/pspgu/*`, RTT/library/platform
internals, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Re-verify the current render-target capability under native GU/driver `b63`,
then resolve the 11 core/shapes render-target samples: port each feasible
sample with two identical captures and a build marker, or record an explicit
`blocked`/`drop` (including the `core_vr_simulator` shader verdict); keep the
ledger/tables consistent.

## 2. Why now

The old `G4` wording ("rlLoadFramebuffer returns 0") predates Phase 10's RTT
work. The 11 core/shapes samples are the smallest RTT consumers and the
acceptance test for the capability before P13-S10's texture-heavy cases and
P13-S18's all-corpus close; verifying them may unblock 16 ledger rows.

## 3. Scope

**In:** `psp-tests/samples/core/**` and `psp-tests/samples/shapes/**` (new
sample copies/resources/provenance), sample-local harness fixes if needed,
`rtt_probe` verification, ledger/Phase 13 tables, docs/evidence.

**Out:** `examples/`, driver/renderer/library changes, new target formats/
shaders, other categories, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` verified; `rtt_probe` and sample harness
      build.
- [x] Current native RTT support/capabilities verified from code and on device
      and recorded (target formats, orientation, filter, colour-only FBO, sync
      rule, VRAM limits) in `/home/psp/evidence/p13s9/readiness-summary.md`.
- [x] Ledger render-target rows archived (11 rows blocked `G4`);
      `examples/core`/`shapes` sources present; no assets required.
- [x] P13-S16 (158) shader policy published (`G9` closed);
      `core_vr_simulator` verdict is `drop` under G9.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Re-verify RTT capability and audit 11 samples.** Run `rtt_probe` / a minimal target test on the current native build; record target support/limits and audit `core_2d_camera_split_screen`, `core_3d_camera_split_screen`, `core_render_texture`, `core_smooth_pixelperfect`, `core_viewport_scaling`, `core_window_letterbox`, `core_vr_simulator`, `shapes_bullet_hell`, `shapes_double_pendulum`, `shapes_lines_drawing`, `shapes_top_down_lights` for RTT/input/shader needs. | `done` | RTT capability result recorded; all 11 rows classified with evidence; no code change | `/home/psp/evidence/p13s9/t0-audit.md` (+ `readiness-summary.md`, `rtt_probe_rtt.*`, `rtt_budget.*`): 9 port / 2 drop |
| T1 | **Port the core render-target samples.** Start with `core_render_texture`, then split-screen/viewport/letterbox/smooth-pixelperfect as feasible; use the verified target path, confirm target sampling/flip/blend and exact sync ordering, capture twice. | `done` | each ported core sample logs `DONE`, shows non-blank target, two identical captures | 6 core ports: `render_texture` `5c003843…`, `2d_camera_split_screen` `89c60229…`, `3d_camera_split_screen` `59671a59…`, `smooth_pixelperfect` `85e8a863…`, `viewport_scaling` `681eaeab…`, `window_letterbox` `e7a1ca93…` (all ×2, logs + raws in `/home/psp/evidence/p13s9/`) |
| T2 | **Port the shapes render-target samples.** Port `shapes_bullet_hell`, `shapes_double_pendulum`, `shapes_lines_drawing`, `shapes_top_down_lights` where RTT/2D paths allow; record any feature gap (`G4`/`G1`/`G3`/`G9`) rather than changing core. | `done` | each ported shape sample renders/captures twice; blockers have gate/reason | 3 shape ports: `bullet_hell` `9f5ea4a8…`, `double_pendulum` `56baf7db…`, `lines_drawing` `82409969…` (×2); `shapes_top_down_lights` drop recorded |
| T3 | **Resolve `core_vr_simulator` and remaining rows.** Apply `G9` policy: drop with shader reason unless a documented fixed-function/CPU rewrite is feasible; update every row and totals, noting which `G4` samples still remain for P13-S10. | `done` | all 11 rows have explicit verdict; no stale `G4` placeholder; ledger updated | 9 ported + 2 drop in ledger; `core_vr_simulator` drop under G9 (fragment distortion shader + 2160×1200 target pads 4096×2048 > 1024); totals 129/11/54/33 |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables, representative captures, no renderer/driver diff; update Phase 13 page/table; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | totals consistent; docs strict; evidence archived; lanes free | `mkdocs build --strict` PASS; ledger/table agree 129+11+54+33 = 227; no library/driver diff; lanes A/B free; `/home/psp/evidence/p13s9/final-summary.md` |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.
- 2026-12-25 — readiness review on `796514331` + driver `b64` + libmeaudio `595b84f`: lanes free; libs `d61e1e8a…`/`cf75fa50…`; `rtt_probe` MODE=rtt PASS on device (256×256 target upright, `free=515,584`, capture archived); RTT budget probe PASS (two 256² 5650 targets, one 320×240 5650, two colour-only 256² 8888, 3D depth in 180×204 5650) and FAIL cases reproduced (320×240 8888, two 256² 8888); orientation (positive source height), driver sync rule, opaque-RGB target sampling, 5650 targets and colour-only FBO pinned; 11 rows classified 9 port / 2 drop (`core_vr_simulator` G9 shader + over-size target, `shapes_top_down_lights` MIN/MAX blend + alpha targets + RT count); VRAM budget table and per-sample target sizes recorded; commands corrected to the Lane B procedure (`run_sample.sh` hardcodes Lane A; driver is `b64` `4903f2d0…`); determinism/input traps (schedules, `GetTime`, `GetRandomValue`, `DrawFPS`, text scaling, `MAX_BULLETS`) pinned. Evidence `/home/psp/evidence/p13s9/readiness-summary.md`. Status → ready for implementation.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| capability | RTT verified on native/driver b64 before porting; limits recorded | `rtt_probe` PASS; `rtt_budget` PASS/FAIL matrix; budget table in readiness-summary (free 916,992 B; pad ≤256² or 5650) | T0 |
| corpus rows | all 11 core/shapes `G4` rows resolved with evidence | 11/11 (9 ported, 2 drop, 0 blocked) | T3 |
| parity | no renderer/driver/library change; other gates unaffected | 0 library/driver diffs; libs `d61e1e8a…`/`cf75fa50…` | T4 |
| docs | ledger/totals consistent; `mkdocs --strict` | ledger 129/11/54/33; `mkdocs --strict` PASS | T4 |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| verify | `b64` | `rtt_probe` 256×256 + `rtt_budget` | pass/fail, target/capture | target upright, free 515,584; two 256² 5650 PASS (free 376,320); 320×240 5650 PASS; two colour-only 256² 8888 PASS (free 392,704); 320×240 8888 and two 256² 8888 FAIL | T0 |
| port | Lane B | each ported sample | captures/hash | 600 frames, 2×391,734 B identical | 9 samples; hashes in ledger/final summary |
| port | Lane B | VRAM | used/free | max 1,720,832 / 376,320 (split screens, 2× 5650); most ≤1,581,568 / 515,584 | `VRAM [assets]` lines |
| close | — | ledger | resolved rows | 9 ported, 2 drop (core 30 ported / shapes 44 ported; 5 texture G4 rows remain) | T3/T4 |

## 8. Exit criteria

- [x] Current RTT capability under native/driver `b64` is re-verified and
      recorded with limits/sync rules.
- [x] Every listed core/shapes render-target row is `ported` (build marker +
      two identical captures) or `drop` with evidence/gate.
- [x] `core_vr_simulator` has an explicit `G9` decision; ledger and Phase 13
      totals consistent; no renderer/driver change; docs strict; evidence
      archived; lanes free.

## 9. Result

Closed 2026-12-25. RTT re-verified on b64 (`rtt_probe` 256×256 target upright,
`rtt_budget` limits: two 256² 5650 / 320×240 5650 / two colour-only 256² 8888
PASS; 512-px 8888 FAIL). 11 core/shapes rows resolved: **9 ported** with two
identical 391,734 B captures each — `core_render_texture` `5c003843…`,
`core_2d_camera_split_screen` `89c60229…`, `core_3d_camera_split_screen`
`59671a59…`, `core_smooth_pixelperfect` `85e8a863…`, `core_viewport_scaling`
`681eaeab…`, `core_window_letterbox` `e7a1ca93…`, `shapes_bullet_hell`
`9f5ea4a8…`, `shapes_double_pendulum` `56baf7db…`, `shapes_lines_drawing`
`82409969…` — and **2 dropped**: `core_vr_simulator` (G9 fragment distortion
shader; 2160×1200 target pads 4096×2048 > GE 1024 limit; no RTT readback) and
`shapes_top_down_lights` (MIN/MAX blend equations, alpha targets, up to 16
full-screen mask RTs). Ledger: core 30/0/6/13, shapes 44/0/0/1; corpus
**129 ported, 11 possible, 54 blocked, 33 drop**. `G4` closed for core/shapes;
5 texture rows remain for P13-S10. Evidence `/home/psp/evidence/p13s9/`
(`t0-audit.md`, `final-summary.md`, logs, capture pairs). No library or driver
change.

## 10. Follow-ups

- Texture-heavy RTT samples (5 rows, `G4` + `G1`/`G7`) are P13-S10 (033).
- Native-build `DrawCube`/`DrawPlane`/`DrawSphere` batch 3D shapes lose
  per-object transforms (rlPushMatrix does not flush the shared batch, so the
  scene is drawn with one matrix). Sample workaround: `GenMesh*` + `DrawMesh`.
  A library fix (flush the batch from the native matrix calls, or transform
  batched 3D vertices) belongs to a Phase 10 follow-up; not promised here.
- `rtt_probe`/`rtt_budget` capability facts for later sample work: targets
  pad to 256×256 in 8888 or up to 512×256 in 5650 (free 916,992 B after font;
  attach peak = 2×colour + depth); sample with positive source height; targets
  are opaque RGB; colour-only FBO via `rlLoadFramebuffer`/`rlLoadTexture`/
  `rlFramebufferAttach`.
- All-corpus audit/close is P13-S18 (160).

# Sprint 033 (P13-S10) — Render targets: textures samples

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S10 |
| Branch / base commit | `master` @ `113c5e115` (readiness; 032 closed; 158/031/159/155/153/154/145 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged; 5 port PRXs built (`NATIVE=1`) and run 600 frames on Lane B |
| Tasks | 5/5 done |
| Status | **Closed** — 2026-12-25. 5/5 texture `G4` rows ported with two identical 391,734 B captures each: `textures_fog_of_war` (`60a2c5f2…`), `textures_framebuffer_rendering` (`97737be3…`), `textures_magnifying_glass` (`e3f83bfd…`), `textures_mouse_painting` (`69fe51c4…`), `textures_portal_window` (`9789e9d3…`); `G4` fully closed; ledger 134/227 ported, 11 possible, 49 blocked, 33 drop (textures 30/0/3/0); no library/driver change; evidence `/home/psp/evidence/p13s10/` |

## 0. Handover

**Situation.** Five texture samples are gated on render targets (`G4`), with
`textures_mouse_painting` also needing input/pointer and texture readback
(`G7`): `textures_fog_of_war`, `textures_framebuffer_rendering`,
`textures_magnifying_glass`, `textures_mouse_painting`,
`textures_portal_window`. P13-S9 (032) closed on 2026-12-25, re-verified RTT
on native GU/driver `b64` and resolved the 11 core/shapes rows (9 ported,
2 drop). This sprint ports the texture-heavy consumers and records explicit
`blocked`/`drop` verdicts for any missing feature.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — `G4`/`G7`/`G1`,
   wave W3, textures table; the five rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S9 (032)](032-phase13-render-targets-core-shapes.md) — RTT
   verification/limits and target sync rules from the core/shapes wave.
3. [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md),
   [Sprint 065/076](065-phase10-render-to-texture.md), `psp-tests/rtt_probe`,
   `psp-tests/texture_stress` — RTT/readback/VRAM facts.
4. `examples/textures/textures_fog_of_war.c`, `textures_framebuffer_rendering.c`,
   `textures_magnifying_glass.c`, `textures_mouse_painting.c`,
   `textures_portal_window.c` and resources;
   `docs/psp/memory-map.md` §7/§8/§9/§13.

**First action.** Port `textures_fog_of_war` first (smallest case: CPU 25×15
fog image + `UpdateTexture`); verify orientation/sampling and two identical
captures. Then `textures_framebuffer_rendering` (two 180×204 5650 targets +
3D via `DrawMesh`), `textures_portal_window` (240×320 5650 + oblique
projection), `textures_magnifying_glass` (CPU 256×256 image + staged parrots),
and `textures_mouse_painting` (320×180 5650 canvas, input schedule, save
decision).

**Readiness audit (2026-12-25).** Verified on `56a794246` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; lanes A/B free; evidence
`/home/psp/evidence/p13s10/readiness-summary.md`. RTT facts are carried over
from the P13-S9 readiness audit (device-verified on b64) — keep them pinned:

- **RTT is live.** `rtt_probe` MODE=rtt: 256×256 target `FBO id=1 tex=3
  depth=1`, `free=916,992 → 515,584`, upright, `DONE`. `pspgu-build.sh
  --check` reports `b64` (`4903f2d0…`), not `b63`.
- **Orientation:** GE targets and their sampler are top-down — sample with a
  POSITIVE source height; drop upstream negative-height flips.
- **Sync:** driver marks the target dirty on unbind and does `sceGuTexSync()`
  + `sceGuTexFlush()` in `applyTexture` (`tools/pspgu/gl_texture.c:743-757`)
  on the next bind; targets pinned, linear, shadowless; no app sync.
- **Alpha:** targets sample as opaque RGB (`GU_TCC_RGB`); set alpha
  unsupported; no transparent render textures.
- **Formats/blend:** 5650 targets work (`PSP_SetTextureFormat(PSP_TEXTURE_5650)`
  + `LoadRenderTextureEx(w,h, PIXELFORMAT_UNCOMPRESSED_R5G6B5)`), with 3D
  depth (032 phase D); colour-only FBO works via `rlLoadFramebuffer()` +
  `rlLoadTexture(NULL,w,h,R8G8B8A8,1)` + `rlFramebufferAttach(...,COLOR_CHANNEL0,
  TEXTURE2D,0)` (phase C); tiny targets (24×24 → stride 64) and bilinear
  target sampling work; MIN/MAX blend equations (`rlSetBlendFactors`) and
  `BLEND_MULTIPLIED` unsupported (modes: ALPHA/ADDITIVE/ADD_COLORS/PREMULTIPLY).
- **VRAM** (free after default font = 916,992 B; colour = padW×padH×bpp;
  depth = padW×max(272,padH)×2; attach peak = 2×colour + depth): pad 256×256
  → 8888 colour 262,144 / 5650 131,072, depth 139,264 (peaks 663,552 /
  401,408) fits; pad 512×256 → 8888 FAIL, 5650 PASS (peak 802,816); pad
  256×512 (240×272/240×320) → 5650 colour 262,144 + depth 262,144 = 524,288
  (peak 786,432) fits by budget; 8888 and pad 512×512 FAIL; two 256×256 8888
  + depth FAIL, two 256×256 5650 PASS (free 376,320).
- **Native 3D shape bug:** `DrawCube/DrawPlane/DrawSphere/DrawCubeWires/
  DrawSphereWires` push/translate into the shared 2D batch but native
  `rlPushMatrix`/`rlTranslatef` only touch the GUM stack and never flush →
  use `GenMeshCube`/`GenMeshPlane` + `DrawMesh` or raw world-space lines
  (`DrawGrid`, `DrawLine3D`, `rlBegin(RL_LINES)`); `GenMeshSphere`/
  `GenMeshTorus` trap with FPU IUV → local analytic mesh
  (`psp-tests/samples/shaders/mesh_local.h`). Oblique projection primitives
  exist in `src/platforms/rl_native.c:514-679`.
- **Determinism/camera (corrected during implementation 2026-12-25):**
  `UpdateCamera` `CAMERA_FREE` is **not** frozen on PSP — the core mouse delta
  is non-zero (nub/first poll) and rotates the camera target away from the
  scene (observed: observer target drifted from (0,0,0) to (9.98,-7.32,10));
  samples keep 3D cameras fixed. `CAMERA_ORBITAL` uses wall-clock
  `GetFrameTime` (non-deterministic → manual fixed 1/60 orbit); replace
  `GetTime()` with `frame/60`.
- **Readback/save:** `LoadImageFromTexture` blank (G7 not closed); low-level
  `glReadPixels` while a target is bound works (`rtt_probe` MODE=readback
  PASS) via `#include "platforms/rlpsp_native_gl.h"` + `-DRLPSP_NATIVE=1
  -I../../src` (`psp-tests/rtt_probe/Makefile:60-66`); `ExportImage` to a
  host path works (`core/screen_recording` pattern).

**5-row classification** (full table with mechanisms in the evidence file):

| sample | PSP mechanism | verdict |
|---|---|---|
| `textures_fog_of_war` | **CPU 25×15 RGBA fog image** per frame + `UpdateTexture` + bilinear/clamp `DrawTexturePro` (RT alpha impossible); seed tiles; arrow schedule; 800×450 virtual + 0.6 camera | **port** (CPU rewrite, no RT) |
| `textures_framebuffer_rendering` | two **180×204 5650+depth** targets (2×270,336 = 540,672 ✓); 3D via `GenMeshCube`+`DrawMesh`; wires via world-space lines; prism already `DrawLine3D`; manual 1/60 subject orbit; static/scripted observer; positive src heights | **port** |
| `textures_magnifying_glass` | **CPU 256×256 RGBA image** (circle mask baked, magnified parrots 2×, bunnies multiplied where `a>0`) + `UpdateTexture` 4444 (131,072 B); drop `texMask`; stage `resources/parrots_320x240.png` (5650 512×256 = 262,144 B) + `raybunny.png` (4,096 B) → VRAM ≈ 400 KB; nub mouse schedule; ring/highlight kept | **port** (CPU rewrite + staged asset) |
| `textures_mouse_painting` | **320×180 5650** canvas (peak 802,816 ✓) displayed at 800×450 virtual; radius ×0.4 into canvas; palette upstream; nub + paint/erase/clear/save key schedule; positive src. Save: raylib path G7-blocked; T2 tries sample-local `glReadPixels` while bound + `ExportImage`, else save `blocked` G7 with render/input ported | **port** (render+input); save conditional |
| `textures_portal_window` | **240×320 5650** target (262,144 + depth 262,144 = 524,288; peak 786,432 ✓); 3D via `DrawMesh` + local analytic sphere; wires as world-space loops; portal quad raw `rlBegin(RL_QUADS)` — **swap v** (GE target top-down: BL v=1, TL v=0); oblique primitives exist; `time = frame/60`; HUD scaled; T1 verifies target sampled inside 3D | **port** |

Expected ledger outcome if implemented as above: **5 ported, 0 drop, 0 new
blocks** → textures 25 → 30 ported, blocked 8 → 3 (`textures_clipboard_image`
G6, `textures_sprite_explosion` G1, `textures_to_image` G7 — owned by 034);
corpus 129 → 134 ported, 54 → 49 blocked.

**Harness corrections.** `psp-tests/samples/run_sample.sh` hardcodes Lane A
(`/home/psp/pspdev`, `/tmp/s3`) — do not use it; use the Lane B procedure in
the Commands block. `pspgu-build.sh --check` reports `b64`. Only
`textures_magnifying_glass` needs staged assets; `.gitignore:153` ignores
`psp-tests/**/*.png` → `git add -f`. Interactivity needs short deterministic
frame schedules for held keys/mouse (see P13-S9 ports); omit `DrawFPS`; scale
text/font sizes in downscaled targets.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/textures/<name>/` with provenance notes.
- **No renderer/driver/platform change.** If a sample needs a missing
  feature (readback, shader, pointer mapping, target format), record
  `blocked`/`drop` with gate/owner; do not edit `tools/pspgu/` or core code.
- **Sync/order rule.** Respect RTT completion/readback rules; do not sample
  an incomplete target; record any flip/blend/format handling.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s10/`.
- **Interactive samples** use the sample-local pad/nub remap pattern (P13-S3)
  with a deterministic frame schedule for held keys/mouse (as in the P13-S9
  ports); no library input changes. Samples whose only blocker is a missing
  feature (e.g. save/readback G7) keep the ported render/input path and record
  that sub-path `blocked` with gate/owner/trigger.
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
mkdir -p /home/psp/evidence/p13s10
make -C psp-tests/rtt_probe clean && make -C psp-tests/rtt_probe MODE=rtt NATIVE=1

# after creating a port under psp-tests/samples/textures/<name>/:
make -C psp-tests/samples/textures/<name> clean
make -C psp-tests/samples/textures/<name> NATIVE=1
cp psp-tests/samples/textures/<name>/<name>.prx "$HOSTFS/<name>.prx"
# staged assets (magnifying_glass only) go flat in "$HOSTFS/resources/" and
# in psp-tests/samples/textures/<name>/resources/ (`git add -f`; .gitignore:153)

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S10 render targets textures" > /home/psp/evidence/p13s10/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s10/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s10/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the verified
Lane B procedure. Sample pattern: `TARGET = <name>`; `include ../../Makefile.inc`.
The five upstream sources are `examples/textures/textures_<name>.c`; the port
directories are `psp-tests/samples/textures/<name>/` (e.g. `fog_of_war`,
`framebuffer_rendering`, `magnifying_glass`, `mouse_painting`,
`portal_window`).

**Do not touch.** `examples/`, driver `tools/pspgu/*`, RTT/library/platform
internals, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve the five texture render-target samples after P13-S9 verifies the RTT
path: port the feasible samples with two identical captures and build
markers, and record explicit `blocked`/`drop` verdicts (with gate/trigger) for
any requiring missing readback, shader, input or format support; update the
ledger and category totals.

## 2. Why now

These are the remaining `G4` consumers and exercise targets with 3D scenes,
blending, painting and readback. Resolving them completes wave W3 and removes
the last `G4` ambiguity before the all-corpus audit (P13-S18).

## 3. Scope

**In:** `psp-tests/samples/textures/**` (new copies/resources/provenance),
sample-local harness/input fixes if needed, ledger/Phase 13 tables,
docs/evidence.

**Out:** `examples/`, driver/renderer/library changes, new target formats or
readback features, other categories, `examples/plants/`.

## 4. Preconditions

- [x] P13-S9 (032) RTT verification completed and its limits/sync rules
      recorded (`/home/psp/evidence/p13s9/readiness-summary.md`); crossed with
      the P13-S10 readiness audit.
- [x] Lane A/B free; driver `b64` verified; sample harness and `rtt_probe`
      build.
- [x] Current `G1` pointer/sample-local remap and `G7` texture-readback
      capability verified from code/probes (pointer via `psp_input.h`; G7
      API path blank, low-level `glReadPixels` on a bound target proven by
      `rtt_probe` MODE=readback).
- [x] Ledger rows and source/resources archived (5 rows blocked `G4`;
      `examples/textures` sources and resources present; `parrots.png` to be
      staged at 320×240 in T1).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the 5 samples and verify dependencies.** For each sample record RTT usage, 3D/blend/input/readback needs, resource sizes/VRAM, and classify port vs blocked/drop; verify `G1`/`G7` current capability against P13-S9/Phase 10 facts. | `done` | all 5 rows classified (5 port, 0 drop); no code change | `/home/psp/evidence/p13s10/t0-audit.md` |
| T1 | **Port target-only texture samples.** Start with `textures_fog_of_war`, then `textures_framebuffer_rendering`, `textures_magnifying_glass`, `textures_portal_window` as feasible; verify target sampling/flip/blend/sync, build, run to `DONE`, capture twice. | `done` | 4 ported at 60 fps, each `DONE frames 600`, two identical 391,734 B captures, ledger `ported`: `fog_of_war` `60a2c5f2…`, `framebuffer_rendering` `97737be3…`, `magnifying_glass` `e3f83bfd…`, `portal_window` `9789e9d3…` | `psp-tests/samples/textures/{fog_of_war,framebuffer_rendering,magnifying_glass,portal_window}/main.c`; `/home/psp/evidence/p13s10/{name}.log`, `{name}_1.raw`, `{name}_2.raw` |
| T2 | **Resolve `textures_mouse_painting`.** Port the render path and input painting via sample-local pad/nub or mark the interaction blocked with `G1`; implement save path only if `G7` readback is supported, otherwise mark save `blocked` with trigger/owner (or drop with reason). | `done` | ported: 320×180 5650 canvas + deterministic paint/clear/colour/erase schedule; save implemented with sample-local `glReadPixels` on the bound target + `ExportImage` → `host0:/my_amazing_texture_painting.png` (`SAVE ... OK`, 3,114 B PNG, 320×180 RGBA); two identical captures `69fe51c4…`; `G7` API path unchanged | `psp-tests/samples/textures/mouse_painting/main.c`; `/home/psp/evidence/p13s10/mouse_painting.log`, `my_amazing_texture_painting.png`, captures |
| T3 | **Gates, ledger and docs close.** Verify ledger totals/category tables; record representative captures; confirm no renderer/driver diff; update Phase 13 page if needed; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | ledger 134+11+49+33 = 227 (textures 30/0/3/0); Phase 13 page updated; `mkdocs build --strict` PASS; no library/driver diff; lanes A/B free; evidence `/home/psp/evidence/p13s10/` | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.
- 2026-12-25 — readiness review on `56a794246` + driver `b64`
  (`4903f2d0…`) + libmeaudio `595b84f`; lanes A/B free; RTT facts carried over
  from P13-S9 (device-verified on b64) and cross-checked; 5 rows classified
  (5 port — `fog_of_war` and `magnifying_glass` as CPU-image rewrites; others
  with 5650 targets/`DrawMesh`/oblique projection; mouse-painting save
  conditional on G7 with local `glReadPixels` option); traps, VRAM math,
  expected ledger outcome and Lane B harness corrections recorded in
  `/home/psp/evidence/p13s10/readiness-summary.md` and the readiness block
  above; preconditions checked; Status → ready for implementation; no code
  change.

- 2026-12-25 — implementation on `113c5e115` + driver `b64` (`4903f2d0…`)
  + libmeaudio `595b84f`; 5 port directories created under
  `psp-tests/samples/textures/` (`fog_of_war`, `framebuffer_rendering`,
  `magnifying_glass`, `mouse_painting`, `portal_window`), all built `NATIVE=1`
  with zero warnings and run 600 frames on Lane B (60 fps each); two identical
  391,734 B captures per sample:
  - `textures_fog_of_war` — CPU 25×15 RGBA fog image + `UpdateTexture` 8888;
    two-pass tile draw (fills, then borders) avoids the GE primitive-class
    alternation that dropped the first version to 30 fps; capture
    `60a2c5f260793254…` ×2.
  - `textures_framebuffer_rendering` — two 180×204 5650+depth targets
    (540,672 B, free 376,320), `GenMeshCube`+`DrawMesh` and world-space line
    edges; **finding:** `UpdateCamera(CAMERA_FREE)` is not frozen on PSP (the
    core mouse delta rotates the target), so the observer stays fixed at its
    idle pose; subject orbit manual 1/60; capture `97737be3ed44f2e2…` ×2.
  - `textures_magnifying_glass` — parrots 512×384 uploaded 5650 (524,288 B),
    bunny 4444 (2,048 B), CPU 256×256 magnified RGBA image (circle mask baked,
    bunnies multiplied) uploaded with `UpdateTexture` every 2nd frame (8888
    262,144 B; VRAM free 128,512); capture `e3f83bfd85d464c5…` ×2.
  - `textures_mouse_painting` — 320×180 5650 canvas (peak 802,816 B), palette
    and button in the 800×450 virtual frame; schedule paints, clears, selects
    swatch 9 (DARKGREEN), erases with right button, saves at frame 350; save
    via `glReadPixels` while bound + `ImageFlipVertical` + `ExportImage` to
    `host0:/my_amazing_texture_painting.png` (OK, 3,114 B PNG); capture
    `69fe51c4a55cf943…` ×2.
  - `textures_portal_window` — 240×320 5650 target (524,288 B, free 392,704),
    analytic sphere mesh + `GenMeshCube`+`DrawMesh`, wire helpers, portal quad
    raw `RL_QUADS` with v swapped; **finding:** `rlSetMatrixProjection` on the
    native backend passes `RL_PROJECTION` (0x1701) to `sceGumMatrixMode`
    (expects GU values 0/2) and leaves GUM's matrix pointer NULL →
    `sceGumLoadMatrix` bus error; the sample builds the same asymmetric
    frustum with `rlLoadIdentity` + `rlFrustum` (supported path), no platform
    change; capture `9789e9d3ddb2739f…` ×2.
  Ledger and Phase 13 page updated (134/49); evidence
  `/home/psp/evidence/p13s10/final-summary.md`; lanes unlocked; Status →
  closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 5 texture RTT rows resolved with evidence | 5/5 ported (0 drop, 0 blocked) | T1/T2 |
| parity | no renderer/driver/library change; other gates unaffected | no platform/driver/library diff; only sample dirs + docs | T3 |
| resources | target/texture assets fit VRAM/heap; no silent asset substitution | `fog_of_war` no RT; `framebuffer_rendering` 540,672 B (free 376,320); `magnifying_glass` parrots 5650 524,288 B + bunny 4,096 B + mag 8888 262,144 B (free 128,512); `mouse_painting` 320×180 5650 peak 802,816 B (free 376,320); `portal_window` 240×320 5650 524,288 B (free 392,704); assets unchanged (parrots/raybunny copied) | T1/T2 |
| docs | ledger/totals consistent; `mkdocs --strict` | 134+11+49+33 = 227; `mkdocs build --strict` PASS | T3 |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 5 texture RTT samples | rows classified | 5 port / 0 drop | T0 `t0-audit.md` |
| port | `NATIVE=1`, b64 | `fog_of_war` | capture/hash, fps | 391,734 B ×2, `60a2c5f2…`, 60 fps | T1 |
| port | `NATIVE=1`, b64 | `framebuffer_rendering` | capture/hash, fps | 391,734 B ×2, `97737be3…`, 60 fps | T1 |
| port | `NATIVE=1`, b64 | `magnifying_glass` | capture/hash, fps | 391,734 B ×2, `e3f83bfd…`, 60 fps | T1 |
| port | `NATIVE=1`, b64 | `portal_window` | capture/hash, fps | 391,734 B ×2, `9789e9d3…`, 60 fps | T1 |
| port | `NATIVE=1`, b64 | `mouse_painting` | capture/hash, fps, save | 391,734 B ×2, `69fe51c4…`, 60 fps; `SAVE ... OK` (3,114 B PNG) | T2 |
| close | `NATIVE=1`, b64 | ledger | resolved rows | 5 ported → 134/11/49/33 | T3 |

## 8. Exit criteria

- [x] All five texture `G4` rows are `ported` (build marker + two identical
      captures) or `drop`/`blocked` with a named gate/feature and trigger.
- [x] `textures_mouse_painting` has explicit render/input/save verdicts;
      no renderer/driver/library change.
- [x] Ledger and Phase 13 totals consistent; evidence archived; docs strict;
      lanes free.

## 9. Result

**5/5 ported, 0 drop, 0 blocked.** `textures` 30 ported / 3 blocked / 0
possible / 0 drop; corpus **134 ported, 11 possible, 49 blocked, 33 drop**
(134+11+49+33 = 227). `G4` is fully closed (16/16 rows resolved: 11 in P13-S9,
5 here). Each ported sample builds clean `NATIVE=1`, runs 600 frames at 60 fps
on Lane B and ends with `DONE frames 600`; two identical 391,734 B captures
per sample are archived in `/home/psp/evidence/p13s10/`.

Findings kept for the platform/sample record (no platform change):
- `UpdateCamera(CAMERA_FREE)` is not frozen on PSP — the core mouse delta is
  non-zero and moves the camera target; samples keep 3D cameras fixed.
- `rlSetMatrixProjection`/`rlSetMatrixModelview` on the native backend pass
  `RL_PROJECTION`/`RL_MODELVIEW` (0x1701/0x1700) to `sceGumMatrixMode`, which
  expects GU values (0/2), leaving GUM's matrix pointer NULL so
  `sceGumLoadMatrix` faults; `portal_window` builds its oblique frustum with
  the supported `rlLoadIdentity` + `rlFrustum` path.
- GE primitive-class alternation matters: the interleaved fill/border tile
  loop ran at 30 fps; two passes (fills, borders) run at 60 fps.
- A 256×256 8888 `UpdateTexture` per frame is the dominant cost in
  `magnifying_glass`; uploading on even frames keeps the loop at 60 fps.

Evidence: `/home/psp/evidence/p13s10/` (`t0-audit.md`, `readiness-summary.md`,
`final-summary.md`, per-sample logs and two raw captures,
`my_amazing_texture_painting.png`).

## 10. Follow-ups

- Missing readback/clipboard/target features go to their owning phases with
  a named trigger; P13-S11 (034) handles the remaining feature rows
  (`textures_clipboard_image` G6, `textures_sprite_explosion` G1,
  `textures_to_image` G7 — `G7` API `LoadImageFromTexture` still blank; the
  sample-local `glReadPixels` path used by `mouse_painting` is not a library
  implementation).
- Platform bug candidate (not fixed here): `rlSetMatrixProjection`/
  `rlSetMatrixModelview` pass RL matrix-mode constants to `sceGumMatrixMode`
  in `rlpspNativeSetMatrix` (`src/platforms/rl_native_math.c:191-204`); with
  GU values expected, the call leaves GUM's current-matrix pointer NULL and
  the following `sceGumLoadMatrix` faults. Owner: Phase 10 / platform; fix is
  a small constant translation (and cache update) with a probe regression.
- Sample-facing note: `UpdateCamera(CAMERA_FREE)` is non-deterministic on PSP
  (non-zero core mouse delta); keep interactive 3D camera ports fixed or
  schedule the camera.
- All-corpus audit/close is P13-S18 (160).

# Sprint 033 (P13-S10) — Render targets: textures samples

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S10 |
| Branch / base commit | `master` @ `56a794246` (032 closed; 158/031/159/155/153/154/145 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / — (readiness 2026-12-25) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged; harness/probe builds |
| Tasks | 0/5 done |
| Status | **Ready for implementation** — readiness review 2026-12-25: 5 texture rows classified (5 port, 0 drop; two CPU-image rewrites because target alpha/custom blend and `BLEND_MULTIPLIED` are unsupported); RT limits/traps pinned from P13-S9; `run_sample.sh` replaced with the Lane B procedure; evidence `/home/psp/evidence/p13s10/readiness-summary.md` |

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
- **Determinism/camera:** `UpdateCamera` `CAMERA_FREE` reads empty core input
  (frozen); `CAMERA_ORBITAL` uses wall-clock `GetFrameTime` (non-deterministic
  → manual fixed 1/60 orbit); replace `GetTime()` with `frame/60`.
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
| T0 | **Audit the 5 samples and verify dependencies.** For each sample record RTT usage, 3D/blend/input/readback needs, resource sizes/VRAM, and classify port vs blocked/drop; verify `G1`/`G7` current capability against P13-S9/Phase 10 facts. | `todo` | all 5 rows classified with evidence; no code change | `/home/psp/evidence/p13s10/t0-audit.md` |
| T1 | **Port target-only texture samples.** Start with `textures_fog_of_war`, then `textures_framebuffer_rendering`, `textures_magnifying_glass`, `textures_portal_window` as feasible; verify target sampling/flip/blend/sync, build, run to `DONE`, capture twice. | `todo` | each ported sample non-blank/target-correct, two identical captures, ledger `ported` | captures/logs |
| T2 | **Resolve `textures_mouse_painting`.** Port the render path and input painting via sample-local pad/nub or mark the interaction blocked with `G1`; implement save path only if `G7` readback is supported, otherwise mark save `blocked` with trigger/owner (or drop with reason). | `todo` | explicit render/input/save verdict with captures where ported; ledger accurate | notes/captures |
| T3 | **Gates, ledger and docs close.** Verify ledger totals/category tables; record representative captures; confirm no renderer/driver diff; update Phase 13 page if needed; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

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

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 5 texture RTT rows resolved with evidence | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| resources | target/texture assets fit VRAM/heap; no silent asset substitution | — | — |
| docs | ledger/totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 5 texture RTT samples | rows classified | — | T0 |
| port | | each ported sample | captures/hash | — | two identical |
| close | | ledger | resolved rows | — | 5 rows |

## 8. Exit criteria

- [ ] All five texture `G4` rows are `ported` (build marker + two identical
      captures) or `drop`/`blocked` with a named gate/feature and trigger.
- [ ] `textures_mouse_painting` has explicit render/input/save verdicts;
      no renderer/driver/library change.
- [ ] Ledger and Phase 13 totals consistent; evidence archived; docs strict;
      lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Missing readback/clipboard/target features go to their owning phases with
  a named trigger; P13-S11 (034) handles the remaining feature rows.
- All-corpus audit/close is P13-S18 (160).

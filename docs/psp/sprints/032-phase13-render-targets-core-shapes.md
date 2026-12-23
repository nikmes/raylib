# Sprint 032 (P13-S9) — Render targets: core and shapes samples

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S9 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; library default native build |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged |
| Tasks | 0/5 done |
| Status | **Written — not started** |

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
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild
make -C psp-tests/rtt_probe clean && make -C psp-tests/rtt_probe NATIVE=1

make -C psp-tests/samples/core/<name> clean
make -C psp-tests/samples/core/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S9 render targets core/shapes"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh core/<name> 25 /home/psp/evidence/p13s9/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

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

- [ ] Lane A/B free; driver `b63` verified; `rtt_probe` and sample harness
      build.
- [ ] Current native RTT support/capabilities verified from code/probe and
      recorded (target formats, flip, filter, sync rule).
- [ ] Ledger render-target rows archived; `examples/core`/`shapes` sources
      and resources available.
- [ ] P13-S16 (158) shader policy available (preferred), or current
      shader-absence facts recorded before deciding `core_vr_simulator`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Re-verify RTT capability and audit 11 samples.** Run `rtt_probe` / a minimal target test on the current native build; record target support/limits and audit `core_2d_camera_split_screen`, `core_3d_camera_split_screen`, `core_render_texture`, `core_smooth_pixelperfect`, `core_viewport_scaling`, `core_window_letterbox`, `core_vr_simulator`, `shapes_bullet_hell`, `shapes_double_pendulum`, `shapes_lines_drawing`, `shapes_top_down_lights` for RTT/input/shader needs. | `todo` | RTT capability result recorded; all 11 rows classified with evidence; no code change | `/home/psp/evidence/p13s9/t0-audit.md` |
| T1 | **Port the core render-target samples.** Start with `core_render_texture`, then split-screen/viewport/letterbox/smooth-pixelperfect as feasible; use the verified target path, confirm target sampling/flip/blend and exact sync ordering, capture twice. | `todo` | each ported core sample logs `DONE`, shows non-blank target, two identical captures | captures/logs |
| T2 | **Port the shapes render-target samples.** Port `shapes_bullet_hell`, `shapes_double_pendulum`, `shapes_lines_drawing`, `shapes_top_down_lights` where RTT/2D paths allow; record any feature gap (`G4`/`G1`/`G3`/`G9`) rather than changing core. | `todo` | each ported shape sample renders/captures twice; blockers have gate/reason | captures/logs |
| T3 | **Resolve `core_vr_simulator` and remaining rows.** Apply `G9` policy: drop with shader reason unless a documented fixed-function/CPU rewrite is feasible; update every row and totals, noting which `G4` samples still remain for P13-S10. | `todo` | all 11 rows have explicit verdict; no stale `G4` placeholder; ledger updated | ledger |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables, representative captures, no renderer/driver diff; update Phase 13 page/table; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| capability | RTT verified on native/driver b63 before porting; limits recorded | — | — |
| corpus rows | all 11 core/shapes `G4` rows resolved with evidence | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| docs | ledger/totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| verify | | `rtt_probe` + minimal target | pass/fail, target/capture | — | T0 |
| port | | each ported sample | captures/hash | — | two identical |
| close | | ledger | resolved rows | — | 11 rows |

## 8. Exit criteria

- [ ] Current RTT capability under native/driver `b63` is re-verified and
      recorded with limits/sync rules.
- [ ] Every listed core/shapes render-target row is `ported` (build marker +
      two identical captures) or `drop`/`blocked` with evidence/gate.
- [ ] `core_vr_simulator` has an explicit `G9` decision; ledger and Phase 13
      totals consistent; no renderer/driver change; docs strict; evidence
      archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Texture-heavy RTT samples are P13-S10 (033).
- Any missing RTT/filter/readback feature goes to its owning phase with a
  driver/feature number.
- All-corpus audit/close is P13-S18 (160).

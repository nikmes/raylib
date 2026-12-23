# Sprint 157 (P13-S15) — Models corpus audit and ports

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S15 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; library default native build |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library remains current default unless a blocked capability requires a recorded follow-up |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The 32 `examples/models` samples are marked pending/blocked by
gate `G8` (3D/model path) in the ledger. Phase 10 has since closed and the
model/DrawModel path, model loaders and VRAM handling exist, so the category
needs a fresh audit rather than the old blanket block. Some samples may still
need `G9` shaders, large assets, advanced animation/skinning or direct-rlgl
paths. This sprint audits and ports the feasible models samples using the
existing sample harness, with no library/driver changes.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — category table, `G8`
   gate, porting recipe/evidence rules; the `models` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [Phase 10](../phases/10-3d-advanced/index.md) — model/DrawModel path,
   culling/merge/batch switches and gate expectations; [Sprint 127](127-phase10-thin-instanced-path.md)
   for model/mesh facts if needed.
3. [P13-S1 (024)](024-phase13-harness-and-tier-a.md) and
   [P13-S2 (025)](025-phase13-texture-paths.md) — harness, asset staging,
   capture wait/two-identical rule.
4. `examples/models/` and its resources (sizes/formats); `src/config.h`
   `SUPPORT_FILEFORMAT_*` model loaders; `psp-tests/samples/Makefile.inc`,
   `run_sample.sh`, `psp-tests/scene_3d`; `docs/psp/memory-map.md` §5/§9/§13
   and Phase 15 cooked-asset cookers if large model assets need repacking.

**First action.** Open the audit table for all 32 models rows: source scan
`LoadModel*`/`DrawModel`/animations/shaders/render-target use, resource
formats and padded VRAM sizes, input needs, and candidate port/block/drop
verdict. Start with `models_rotating_cube` or the simplest textured cube to
validate the harness before batch porting.

**Hard rules.**

- **Never edit `examples/`.** Copy the source and required resources into
  `psp-tests/samples/models/<name>/`; record provenance.
- **No renderer/platform/driver/library change.** Missing capability/gate is
  recorded `blocked` with owner/trigger; do not edit `tools/pspgu/` or core
  model code here.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:`, two identical 391,734-byte captures per ported sample, build
  marker/evidence under `/home/psp/evidence/p13s15/`.
- **Resource/VRAM discipline.** Repack or choose formats only where the
  project's existing capabilities allow (5650/4444/CLUT, 512 windows,
  `PSP_GU_DEPTH=0`/`PSP_GU_TEXFMT=auto` as documented); record any visual
  difference; no silent asset substitution.
- **Ledger discipline.** Update every changed row and the ledger totals in
  the same commit (P13-S19), preserving 227 total rows.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check for heavy assets; evidence `/home/psp/evidence/p13s15/`; leave
  `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

# after copying a sample + resources into psp-tests/samples/models/<name>/:
make -C psp-tests/samples/models/<name> clean
make -C psp-tests/samples/models/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S15 models corpus"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh models/<name> 30 /home/psp/evidence/p13s15/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `examples/` (upstream corpus), driver `tools/pspgu/*`,
renderer/model core code (Phase 10 / P10-S61 own them), other categories,
`examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Re-audit all 32 model samples under the closed Phase 10 capabilities; port
every sample that fits with two identical captures and a build marker, and
record exact `blocked`/`drop` verdicts with gate/trigger for the rest, keeping
the sample ledger and category totals consistent.

## 2. Why now

`models` is the largest unaudited category (32 samples) and the old `G8`
block is stale: Phase 10 closed the 3D/model path. An audit tells us whether
the path is actually covered by the upstream corpus and separates remaining
gaps (shaders/animation/large assets) from fixable harness work. It is also
required before the all-corpus close (P13-S18).

## 3. Scope

**In:** `psp-tests/samples/models/**` (copied samples/resources/provenance
notes), sample-local remap/asset staging, `psp-tests/samples/Makefile.inc`/
`run_sample.sh` only for generic harness fixes, `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/` edits, renderer/library/driver/platform changes, new
shader/animation/skinning features, cooked-asset cooker changes (P15),
other categories, `examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; current library and sample
      harness build.
- [ ] `examples/models` and resources available; `src/config.h` model formats
      and current model capabilities recorded.
- [ ] Ledger `models` rows archived; if 147/150/151 change 3D/text paths,
      note the baseline commit used.
- [ ] Asset size/VRAM budget baseline recorded (913,344 B free after corpus
      textures; PSP-1000 32 MB).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 32 model samples and close/assign G8 per row.** Source-scan required APIs (`LoadModel*`, `DrawModel*`, animations, shaders, RTT, input), asset formats/sizes/padded VRAM, expected gates; classify port wave A/B/blocked/drop | `todo` | audit table for all 32 rows with file:line/resource evidence; gate G8 verdict recorded | `/home/psp/evidence/p13s15/t0-audit.md` |
| T1 | **Asset staging and budget preparation.** Copy only required resources; measure/pad-sized textures/models against VRAM; prepare allowed format/scale/depth-off rewrites; check two-sample staging isolation and host0 paths. | `todo` | asset table with padded bytes/VRAM fit; staged assets build/load; no silent asset edits | asset/VRAM table |
| T2 | **Port wave A — simple/static/loadable models.** Port T0-selected examples such as `models_rotating_cube`, `models_textured_cube`, `models_geometric_shapes`, model-loading samples for supported formats, mesh generation, projection/billboard/orthographic samples; build/run/capture twice, add build markers. | `todo` | each ported sample logs `DONE`, two identical captures, ledger `ported` | captures/logs |
| T3 | **Port wave B — interactive/advanced feasible samples.** Port T0-selected remaining samples (camera/picking/heightmap/cubicmap/maze/decals/skybox/voxel/UV painting/animations etc. as feasible) using the sample-local pad/nub remap; if a sample needs a missing capability record it in T4 rather than hacking core. | `todo` | each ported sample interactive/rendering with two captures; blockers recorded with gate/trigger | captures/logs |
| T4 | **Resolve blocked/drop rows.** Record exact gate/trigger for shader/skinning/render-target/direct-rlgl/asset samples (e.g. `models_rlgl_solar_system`, `models_animation_gpu_skinning` if still blocked); document measured reason/trigger; update ledger rows. | `todo` | every row `ported`/`blocked`/`drop` with reason; no stale `G8` without current evidence | ledger |
| T5 | **Gates, ledger and docs close.** Verify ledger totals/category tables; representative capture checks; confirm no core/driver diff; update Phase 13 page/summary as required; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 32 models rows resolved; every ported row has 2 identical captures | — | — |
| parity | no renderer/library/driver change; other gates unaffected | — | — |
| memory | staged assets fit VRAM/heap (Lane A 32 MB where heavy); no silent asset substitution | — | — |
| docs | ledger totals/category tables consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 32 models samples | rows classified | — | T0 |
| port | | each ported model sample | frames/captures/hash/VRAM | — | two identical |
| close | | ledger | ported/blocked/drop total | — | 32 rows |

## 8. Exit criteria

- [ ] All 32 `models` samples are audited; every row is `ported` with build
      marker + two identical captures or `blocked`/`drop` with gate/reason.
- [ ] The stale `G8` blanket verdict is replaced by current per-sample
      evidence; ledger and Phase 13 totals are updated.
- [ ] No renderer/driver/library change; evidence archived, docs strict,
      lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Remaining shader-dependent models samples are decided by P13-S16 (158).
- Asset size/cooking improvements belong to Phase 15 (P15-S1..S5).
- All-corpus audit/close is P13-S18 (160).

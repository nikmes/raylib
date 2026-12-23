# Sprint 158 (P13-S16) — Shader corpus policy, rewrites and drops

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S16 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; library default native build |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library remains current default unless a documented capability addition is needed elsewhere |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** All 36 `examples/shaders` samples are pending/blocked by gate
`G9` (shader policy). The PSP GL11 path and `pspgu` driver expose no GLSL
shader pipeline; Phase 13's exit allows each sample to be **rewritten with a
CPU/fixed-function effect** or **dropped with a reason**. No policy exists
yet, and the category has never been audited. This sprint defines the
policy, implements the feasible rewrites using existing capabilities, and
records a verdict for every row; it changes no driver or core shader code.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — `G9`, category
   tables, porting/evidence rules; the `shaders` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [Phase 10](../phases/10-3d-advanced/index.md) (RTT/render-target status),
   [Phase 7](../phases/07-2d-specialisation/index.md) (lightmap/blend
   support), `docs/psp/memory-map.md` §7/§9/§13/§15 — verify which
   fixed-function blend/texenv/CLUT/RTT/light2d capabilities actually exist
   before promising a rewrite.
3. [P13-S1 (024)](024-phase13-harness-and-tier-a.md), [P13-S2 (025)](025-phase13-texture-paths.md)
   — harness/capture rules; `examples/shaders/` sources and resources.
4. `tools/pspgu/` (read-only capability facts), `src/rlgl.h` /
   `src/platforms/rl_native.c` (available fixed-function paths).

**First action.** Audit all 36 shader sources: identify the shader effect,
required inputs/resources, and whether it can be expressed with existing
fixed-function blend modes, texture matrix/wrap, CLUT palette, CPU image/
vertex work, light2d or existing render-target passes. Write the
classification table and draft the G9 policy before copying any sample.

**Hard rules.**

- **No shader implementation in this sprint.** No GLSL/compiled shader path,
  no driver `tools/pspgu/*` changes; missing capability means `drop` or
  `blocked` with a reason/trigger.
- **Rewrites are original sample code** under `psp-tests/samples/shaders/`
  with provenance notes; never edit `examples/`. Rewrites must produce the
  sample's intended visual effect closely enough to document; record any
  fidelity difference.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:`, two identical 391,734-byte captures per ported/rewritten sample,
  evidence `/home/psp/evidence/p13s16/`.
- **Gate `G9` requires a verdict on every row**: no `blocked` row left
  without a named mechanism/trigger; no silent deletion.
- **Ledger discipline.** Update all changed rows/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check for heavy assets; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

# after creating/copying a sample under psp-tests/samples/shaders/<name>/:
make -C psp-tests/samples/shaders/<name> clean
make -C psp-tests/samples/shaders/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S16 shader policy"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh shaders/<name> 25 /home/psp/evidence/p13s16/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `examples/` (upstream corpus), `tools/pspgu/*`, shader/
renderer core code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Publish a concrete `G9` shader policy and apply it to all 36 shader
samples: rewrite feasible effects using documented existing PSP fixed-
function/CPU/RTT/light2d mechanisms with two identical captures, and mark
the rest `drop` (or `blocked` with a precise trigger) with reasons; update
the ledger and close the shader category.

## 2. Why now

`shaders` is the largest category (36 samples) and is completely
unattributed. A policy now prevents repeated re-litigation of "can PSP do
shaders?" in every porting sprint and lets the all-corpus audit resolve
these rows as explicit drops or rewrites. Existing fixed-function features
(blend modes, CLUT, light2d, RTT) make a small subset genuinely rewriteable.

## 3. Scope

**In:** audit and policy document (Phase 13 page/spec/recipe), original
rewrite samples under `psp-tests/samples/shaders/<name>/`, `examples/shaders`
resource inspection (read-only), ledger and Phase 13 tables, docs/evidence.

**Out:** GLSL/shader pipeline or driver changes, new rendering features,
edits to `examples/`, other categories, asset-cooker changes, `examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; current library and sample
      harness build.
- [ ] Current fixed-function/RTT/light2d/CLUT capabilities verified from
      code/tests (not assumed from older Phase 13 notes).
- [ ] `examples/shaders` sources/resources available; ledger `shaders` rows
      archived.
- [ ] Agreed evidence/capture rules from P13-S1/S2 recorded.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 36 shader samples.** Table per sample: effect, inputs, resources, candidate mechanism (fixed blend/texenv, texture matrix/wrap, CLUT palette, CPU image/vertex, light2d, existing RTT pass, shader-only/drop) and candidate verdict. Check asset sizes/VRAM and whether inputs need remap. | `todo` | audit table for all 36 rows with source/resource evidence; no code change | `/home/psp/evidence/p13s16/t0-audit.md` |
| T1 | **Define and publish `G9` policy.** Document allowed rewrite mechanisms, fidelity/recording rules, and what qualifies as `drop` vs `blocked`; record in Phase 13 page (and a recipe if appropriate); confirm gate `G9` is closed by verdict assignment, not by shader support. | `todo` | policy text is concrete and executable; category table uses it; no shader feature promised beyond available capabilities | docs |
| T2 | **Implement feasible rewrites.** For T0-selected feasible effects (e.g. palette switch via CLUT, CPU pixel effects like Julia/Mandelbrot/game-of-life, texture tiling/waves via UV/vertex work, fixed-function colour/fog/mask effects), write original samples under `psp-tests/samples/shaders/`, build/run, capture twice; record fidelity notes. | `todo` | each rewrite builds/runs with two identical captures; effect documented; no library/driver change | captures/notes |
| T3 | **Resolve remaining rows.** Mark non-feasible samples `drop` (with reason/trigger: requires vertex/fragment shader, shadow map, compute, post-processing pipeline, etc.) or `blocked` only with a specific missing feature owner; update every ledger row and totals. | `todo` | all 36 rows have verdict/reason; no `G9` placeholder remains; totals consistent | ledger |
| T4 | **Gates, ledger and docs close.** Verify representative rewrite captures/gates, ledger totals, Phase 13 page/table consistency; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | docs strict; ledger consistent; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 36 shader rows resolved (rewrite or drop/blocked with reason) | — | — |
| parity | no shader/driver/library change; other gates unaffected | — | — |
| resources | rewrite assets fit VRAM/heap; fidelity differences documented | — | — |
| docs | `G9` policy in site; ledger totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 36 shader samples | rows classified | — | T0 |
| rewrite | | each rewritten sample | frames/captures/hash | — | two identical |
| close | | ledger | rewritten/blocked/drop total | — | 36 rows |

## 8. Exit criteria

- [ ] `G9` policy is written in the site and applied to all 36 rows.
- [ ] Feasible effects are rewritten and captured twice; remaining samples
      have explicit `drop`/`blocked` verdicts with reasons and triggers.
- [ ] No renderer/driver/shader implementation changes; ledger and Phase 13
      totals are consistent; evidence archived; docs strict; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any genuinely required rendering feature is a Phase 10/7 follow-up with a
  named owner and driver number; it is not silently promised here.
- All-corpus audit/close is P13-S18 (160).

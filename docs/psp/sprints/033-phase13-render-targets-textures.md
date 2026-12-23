# Sprint 033 (P13-S10) — Render targets: textures samples

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S10 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; library default native build |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Five texture samples are gated on render targets (`G4`), with
`textures_mouse_painting` also needing input/`G1` and texture readback/`G7`:
`textures_fog_of_war`, `textures_framebuffer_rendering`,
`textures_magnifying_glass`, `textures_mouse_painting`,
`textures_portal_window`. Phase 10 closed with RTT support in native GU/driver
`b63`; P13-S9 (032) re-verifies the basic target path. This sprint ports the
texture-heavy consumers once that path is confirmed, or records explicit
`blocked`/`drop` verdicts for missing features.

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

**First action.** After confirming P13-S9's RTT result, port
`textures_fog_of_war` first (smallest target+texture case); verify target
sampling is not blank/flipped and captures are identical. For
`textures_mouse_painting`, check current readback (`G7`) and pointer (`G1`)
support before wiring the save interaction.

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
  or are `blocked` with `G1`; no library input changes.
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

make -C psp-tests/samples/textures/<name> clean
make -C psp-tests/samples/textures/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S10 render targets textures"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh textures/<name> 25 /home/psp/evidence/p13s10/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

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

- [ ] P13-S9 (032) RTT verification completed and its limits/sync rules
      recorded; if not complete, coordinate rather than assuming a target
      path.
- [ ] Lane A/B free; driver `b63` verified; sample harness and `rtt_probe`
      build.
- [ ] Current `G1` pointer/sample-local remap and `G7` texture-readback
      capability verified from code/probes.
- [ ] Ledger rows and source/resources archived.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the 5 samples and verify dependencies.** For each sample record RTT usage, 3D/blend/input/readback needs, resource sizes/VRAM, and classify port vs blocked/drop; verify `G1`/`G7` current capability against P13-S9/Phase 10 facts. | `todo` | all 5 rows classified with evidence; no code change | `/home/psp/evidence/p13s10/t0-audit.md` |
| T1 | **Port target-only texture samples.** Start with `textures_fog_of_war`, then `textures_framebuffer_rendering`, `textures_magnifying_glass`, `textures_portal_window` as feasible; verify target sampling/flip/blend/sync, build, run to `DONE`, capture twice. | `todo` | each ported sample non-blank/target-correct, two identical captures, ledger `ported` | captures/logs |
| T2 | **Resolve `textures_mouse_painting`.** Port the render path and input painting via sample-local pad/nub or mark the interaction blocked with `G1`; implement save path only if `G7` readback is supported, otherwise mark save `blocked` with trigger/owner (or drop with reason). | `todo` | explicit render/input/save verdict with captures where ported; ledger accurate | notes/captures |
| T3 | **Gates, ledger and docs close.** Verify ledger totals/category tables; record representative captures; confirm no renderer/driver diff; update Phase 13 page if needed; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.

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

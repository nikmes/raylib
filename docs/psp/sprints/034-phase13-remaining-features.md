# Sprint 034 (P13-S11) — Remaining features and drop list

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S11 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The remaining-feature rows are the input/asset/clipboard/
readback tail of the corpus: `textures_sprite_button` (ledger already
records it ported 2026-12-17), `textures_sprite_explosion` (`G1` pointer +
`G3` `explosion.png` asset from P13-S8), `core_clipboard_text` and
`textures_clipboard_image` (`G6` clipboard), `textures_to_image` (`G7`
texture readback). The 12 drop rows are touch-only/desktop-only samples
(4 touch-only, 8 desktop-only) that need one-line reasons recorded. This
sprint finalizes those verdicts and updates the ledger; the all-corpus close
is P13-S18 (160), not P13-S13.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — gates
   `G1`/`G3`/`G6`/`G7`, wave W4 and the drop list; the relevant rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S8 (031)](031-phase13-oversize-assets.md) (`explosion.png`),
   [P13-S1 (024)](024-phase13-harness-and-tier-a.md)/[P13-S2 (025)](025-phase13-texture-paths.md)
   (harness/capture), [P13-S3 (026)](026-phase13-input-remap-and-core-slice.md)
   (sample-local pad/nub mapping).
3. Current driver/library capability facts for clipboard (`G6`) and texture
   readback (`G7`) from code/probes — do not rely on old Phase 13 notes.
4. `examples/textures/textures_sprite_button.c`, `textures_sprite_explosion.c`,
   `textures_to_image.c`, `examples/core/core_clipboard_text.c`,
   `examples/textures/textures_clipboard_image.c` and resources.

**First action.** Audit the ledger rows for the five "remaining feature"
samples (notably confirm `textures_sprite_button`'s existing port/evidence
and check the 12 drops), then verify current `G6`/`G7` capability before
deciding the clipboard/readback rows.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/<category>/<name>/` with provenance notes.
- **No driver/renderer/library change.** Missing platform feature
  (clipboard/readback/input mapping) is recorded `drop`/`blocked` with reason
  and trigger; do not add features or edit `tools/pspgu/`.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s11/`.
- **Drop discipline.** Every drop has a one-line reason in Phase 13/ledger;
  no silent removal or renumbering.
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

make -C psp-tests/samples/<category>/<name> clean
make -C psp-tests/samples/<category>/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S11 remaining features"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh <category>/<name> 25 /home/psp/evidence/p13s11/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `examples/`, driver `tools/pspgu/*`, library/input/RTT
core code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve the remaining feature rows and the 12 drop rows: verify existing
`textures_sprite_button` evidence, port `textures_sprite_explosion` (with
`G1`/`G3`) and any feasible remaining sample, record explicit verdicts for
clipboard/readback samples based on verified capability, and document every
drop reason with consistent ledger totals.

## 2. Why now

These are the last non-shader/non-model rows in the corpus. Several are
already done or blocked by genuinely unfixable platform differences; this
sprint prevents stale/incorrect ledger states and gives P13-S18 a clean
exit audit.

## 3. Scope

**In:** `psp-tests/samples/core|textures/**` (new copies/resources/
provenance for the 5 feature samples), sample-local input/harness fixes,
ledger/Phase 13 table updates, docs/evidence.

**Out:** `examples/`, driver/renderer/library/platform changes, new
clipboard/readback features, new sample ports outside the listed rows,
`examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; sample harness builds.
- [ ] `explosion.png` transformed asset from P13-S8 available (or its
      dependency recorded if P13-S8 has not run).
- [ ] Current `G6`/`G7` capability and sample-local `G1` remap verified from
      code/probes.
- [ ] Ledger rows and existing `textures_sprite_button` evidence archived.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the 5 feature rows and 12 drop rows.** Confirm ledger/evidence state for `textures_sprite_button` (already ported?), `textures_sprite_explosion`, `core_clipboard_text`, `textures_clipboard_image`, `textures_to_image`; verify `G1`/`G3`/`G6`/`G7` current capability; list the 12 touch/desktop drops with reasons. | `todo` | audit table for all 17 rows with current evidence/capability; no code change | `/home/psp/evidence/p13s11/t0-audit.md` |
| T1 | **Resolve input/asset rows.** Re-verify or re-capture `textures_sprite_button` (two identical captures/build marker); port `textures_sprite_explosion` using the S8 asset and sample-local pad/nub remap, capturing twice; if blocked, record gate/trigger. | `todo` | ported rows have two identical captures/build marker; blockers have gate/reason | captures/logs |
| T2 | **Resolve clipboard rows.** Verify whether `G6` clipboard exists in the current platform/driver; if supported, port `core_clipboard_text`/`textures_clipboard_image`; otherwise mark `drop` (or `blocked` with explicit trigger) and record the reason. | `todo` | explicit verdict with code/probe evidence; ledger updated | notes |
| T3 | **Resolve texture readback row.** Verify current `G7` texture-readback capability; if supported, port `textures_to_image` and capture twice; otherwise mark `drop`/`blocked` with the exact missing capability/trigger. | `todo` | explicit verdict/evidence; ledger updated | notes/logs |
| T4 | **Drops, ledger and docs close.** Record one-line reasons for all 12 drops (4 touch-only, 8 desktop-only); verify ledger totals/category tables and Phase 13 page; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | all 17 rows resolved; totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 5 feature rows + 12 drop rows resolved with evidence/reason | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| docs | ledger/totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 5 feature + 12 drop rows | rows classified | — | T0 |
| port/verify | | ported/verified samples | captures/hash | — | two identical |
| close | | ledger | resolved rows | — | 17 rows |

## 8. Exit criteria

- [ ] Every listed feature row is `ported` with build marker + two identical
      captures or `drop`/`blocked` with an explicit gate/feature and trigger.
- [ ] All 12 drop rows have one-line reasons recorded; ledger and Phase 13
      totals are consistent.
- [ ] Existing `textures_sprite_button` evidence is verified; no renderer/
      driver/library change; docs strict; evidence archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any missing clipboard/readback feature is a named Phase 6/8 follow-up with
  a trigger.
- The all-corpus exit audit and Phase 13 close is P13-S18 (160), not this
  sprint.

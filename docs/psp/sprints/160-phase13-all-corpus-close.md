# Sprint 160 (P13-S18) — All-corpus exit audit and Phase 13 close

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S18 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged unless a fix belongs to another sprint |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Phase 13's exit criterion is that every one of the 227
upstream samples in the eight categories is either ported with a build
marker and two identical captures, or marked `dropped`/deferred with a
reason, with the per-category tables matching device runs. The ledger
currently stands at **129 ported, 11 possible, 54 blocked, 33 drop** (after
P13-S9 resolved the 11 core/shapes render-target rows — 9 ports, 2 drops —
P13-S16 resolved the 36 `shaders` rows — 19 rewrites, 17 drops — P13-S17
resolved `others` and P13-S8 resolved the `G3` texture rows); the text/models
waves (P13-S14/S15) and the remaining render-target/remaining-feature waves
(P13-S10/S11) are written to resolve the pending rows; `audio_spectrum_visualizer`
is `possible` for P13-S11; `textures_sprite_explosion`
has its transformed `explosion.png` prepared by P13-S8. This sprint audits the whole ledger against evidence,
fixes gaps, runs representative gates and closes the phase; it adds no new
features.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — exit criterion,
   category tables, gate definitions, porting recipe.
2. [Sample ledger](../phases/13-samples-porting/ledger.md) — all 227 rows
   and totals; [P13-S19 (075)](075-phase13-corpus-ledger.md) — ledger
   rules.
3. P13-S8([031](031-phase13-oversize-assets.md)), P13-S9([032](032-phase13-render-targets-core-shapes.md)),
   P13-S10([033](033-phase13-render-targets-textures.md)), P13-S11([034](034-phase13-remaining-features.md)),
   P13-S14([156](156-phase13-text-corpus.md)), P13-S15([157](157-phase13-models-corpus.md)),
   P13-S16([158](158-phase13-shader-policy.md)), P13-S17([159](159-phase13-others.md))
   plus earlier waves — results/rows/evidence.
4. `psp-tests/samples/` tree, `run_sample.sh`/`Makefile.inc`, evidence
   archive (`/home/psp/evidence/...`), `docs/psp/memory-map.md` §5/§6,
   upstream `examples/` corpus list (227 samples).

**First action.** Generate a full ledger audit: every row `ported` must map
to a `psp-tests/samples/<category>/<name>/` build with a build marker and
two identical captures/evidence; every `pending` must carry
`possible`/`blocked`/`drop` with a named gate/reason/trigger. List every
mismatch before changing anything.

**Hard rules.**

- **Evidence is the contract.** A sample is `ported` only with a build
  marker and two identical device captures; claims without evidence are
  re-run or reclassified `pending`. No silent deletion/renumbering of rows.
- **227-row accounting.** Every row stays present; category totals and
  summary table sum to 227 and match the tables.
- **No new capability/port work.** Missing renderer/driver/feature work is
  recorded as `blocked` with an owner/gate; fixes belong to owning phases or
  follow-up sprints.
- **No renderer/library/driver changes** unless a trivial test-harness fix
  is recorded; all standard gates must stay unchanged.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB spot-check; evidence `/home/psp/evidence/p13s18/`; leave
  `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

# ledger audit helper (read-only): compare rows to sample dirs/evidence
grep -c '^| `' docs/psp/phases/13-samples-porting/ledger.md
find psp-tests/samples -mindepth 2 -maxdepth 2 -type d | sort
# representative sample smoke/capture and gates:
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S18 all-corpus close"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** Upstream `examples/`, driver `tools/pspgu/*`, renderer/
library feature code, unrelated categories' sample sources, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Audit all 227 ledger rows against actual builds/captures/evidence, resolve
every `possible`/stale/unverified row, ensure every sample is `ported` with
build marker + two identical captures or `blocked`/`drop`/deferred with an
explicit reason, align category tables with the ledger, run representative
gates and close Phase 13 with a strict docs build.

## 2. Why now

The remaining waves (P13-S14..S17) are the last unaudited categories; the
phase cannot close on unverified claims or stale gate labels. A single
all-corpus audit makes the 227-row suite a trustworthy release asset for the
release gate/reporting work.

## 3. Scope

**In:** ledger audit/reconciliation, sample evidence verification/re-runs,
ledger/tables/Phase 13 page updates, representative gates/smokes,
docs/evidence, phase close status in `phases/index.md`/`memory-map.md` if
needed.

**Out:** new sample ports beyond resolving evidence gaps (use the owning
wave), new features/driver changes, other phases' sprints, `examples/plants/`.

## 4. Preconditions

- [ ] P13-S9..S11 and P13-S14..S16 completed or their unresolved rows
      explicitly recorded; P13-S8 and P13-S17 are closed (2026-12-25); all
      prior wave evidence available.
- [ ] Lane A/B free; driver `b63` verified; sample harness and representative
      probes build.
- [ ] Ledger snapshot/totals and evidence directory index archived.
- [ ] A definition of "build marker + two identical captures" confirmed
      from P13-S1/S2 and applied consistently.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Full 227-row audit.** Compare every ledger row to `examples/` (227 sources), `psp-tests/samples/` builds and evidence captures; produce mismatch list: ported-without-evidence, pending-without-reason, stale gate/verdict, missing/duplicate row. | `todo` | 227 rows accounted; mismatch table with row/evidence/file paths; no code change | `/home/psp/evidence/p13s18/t0-audit.md` |
| T1 | **Verify/re-run ported evidence.** For ported rows lacking a build marker or two identical captures (or with stale evidence), rebuild/run/capture or reclassify pending; fix ledger notes; confirm no false `ported` status. | `todo` | every ported row has build marker/capture pair or is reclassified; verification log | captures/logs |
| T2 | **Resolve remaining pending rows.** Confirm no `possible` rows remain (or record an explicit accepted deferral with trigger); ensure every `blocked`/`drop`/deferred row names the gate/feature/reason and owner; reconcile category totals. | `todo` | zero unexplained rows; totals = 227; category table matches ledger | ledger, table |
| T3 | **Representative gates and regressions.** Smoke/verify at least one ported sample per category plus core gates (`basic_shapes` 284, `batch_check` capture, `blend_gate`/`scene_3d` if applicable); confirm no library/driver diff; archive results. | `todo` | representative sample captures/gates pass; no renderer/driver change | logs/captures |
| T4 | **Phase close and docs.** Update ledger totals, Phase 13 page state/category tables, `docs/psp/phases/index.md`, `memory-map.md` roadmap/phase status if changed; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | docs strict; ledger tables consistent; Phase 13 state `done`; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| audit | all 227 rows accounted; every ported row evidenced; every pending row has a reason/gate | — | — |
| gates | representative sample/gate captures pass; no driver/library change | — | — |
| docs | ledger, category tables, Phase 13 page and roadmap consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 227 ledger rows | mismatches | — | T0 |
| verify | | ported samples | evidence complete/total | — | T1 |
| close | | category totals | ported/blocked/drop/deferred | — | 227 |

## 8. Exit criteria

- [ ] All 227 samples have a ledger row with evidence-backed status;
      every ported row has a build marker and two identical captures; every
      remaining row has an explicit `blocked`/`drop`/deferred reason and
      trigger.
- [ ] Category tables, totals, ledger and Phase 13 page agree; representative
      gates pass; no renderer/driver/library change.
- [ ] Phase 13 state closed, docs strict, evidence archived, lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Remaining blocked gates/features go to their owning phases with named
  triggers (G1/G3/G4/G6/G7/G8/G9).
- Release-gate/reporting work consumes the closed corpus as the regression
  suite in Phase 12.

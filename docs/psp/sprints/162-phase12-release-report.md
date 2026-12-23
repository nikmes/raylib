# Sprint 162 (P12-S2) — Release report, gate evaluation and decision

| | |
|---|---|
| Roadmap phase | [Phase 12 — Release gate](../phases/12-release-gate/index.md) |
| Sprint | P12-S2 |
| Branch / base commit | `master` @ `d1a211ca9` plus P12-S1 evidence (upstream sync merged; `examples/plants/` untracked — leave); exact configuration identities from P12-S1 |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | no new library build required; report cites P12-S1 build ids/config hashes |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** P12-S1 (Sprint 161) measures the four configurations (shipped
pspGL + unbatched; upgraded pspGL + unbatched; upgraded pspGL + batcher;
native GU) on the same console/clocks/workloads with comparable counters and
captures. This sprint turns the archived matrix into the site report, checks
every Phase 12 release gate, and records the phase's decision: whether the
project is finished at configuration 4 or whether specific workloads still
need the direct-GU path.

**Read before acting**, in this order:

1. [Phase 12](../phases/12-release-gate/index.md) — task checklist, release
   gates, "what this phase decides"; [P12-S1 (161)](161-phase12-release-gate-harness.md)
   evidence index and mapping.
2. [Phase 11](../phases/11-general-optimisation.md) — frozen compiler/
   linker/config flags to print in the report.
3. [Phase 3](../phases/03-pspgl-upgrade/index.md), [Phase 4](../phases/04-rlgl-batcher/index.md),
   [Phase 5](../phases/05-native-gu-backend/index.md) — configuration
   definitions and driver/commit hashes.
4. `docs/psp/memory-map.md` §5/§15 (roadmap/switch table),
   `/home/psp/evidence/p12s1/` raw evidence.

**First action.** Validate the P12-S1 measurement matrix (every row has
config/build/clock/lane, repeats, p50/p95, submissions, waits, memory,
captures) and open the report/table skeleton; list any missing or
non-comparable cells before writing conclusions.

**Hard rules.**

- **Report lives in the site**, not in chat: write it under
  `docs/psp/phases/12-release-gate/` and link it in the nav/phase page.
- **Use the measured table, not preference.** Report median/p95 frame time,
  logical objects vs submissions, GE waits, command-list utilization,
  texture binds/uploads, heap/VRAM high-water/largest block, input/audio
  absence; state configuration identities and flags.
- **No new measurements that change configuration or code**; missing/
  suspicious data is re-run under P12-S1's protocol or recorded as a gap.
- **Decision must be falsifiable** and recorded in the phase page/report/
  `memory-map.md` as applicable; if pspGL + batcher is within a few percent,
  address the native-backend maintenance justification explicitly.
- **Scope/lanes.** Check → lock only if a re-measurement is required (record
  purpose); evidence `/home/psp/evidence/p12s2/`; do not change renderer/
  driver defaults or feature code; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
# validate P12-S1 evidence index and tables (read-only):
find /home/psp/evidence/p12s1 -maxdepth 2 -type f | sort
# write report under docs/psp/phases/12-release-gate/ and update nav
mkdocs build --strict
git diff --stat
```

**Do not touch.** Renderer/driver/feature code, P12-S1 raw evidence,
other phase sprint results, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Publish a self-contained release-gate report on the site with the four-
configuration measurement matrix, release-gate pass/fail table, build/config
identities and archived captures, and record a clear decision on whether the
project finishes at native GU or specific workloads still require direct-GU
work.

## 2. Why now

P12-S1 produces the measurements; without a written report and decision the
phase exit criterion is unmet and future maintenance choices lack evidence.
The report also becomes the entry point for release/reproducibility and for
any follow-up work.

## 3. Scope

**In:** `docs/psp/phases/12-release-gate/report.md` (or equivalent) and
phase page updates, report tables/links/capture references, release-gate
checklist, decision text, `memory-map.md`/`phases/index.md` status updates,
`mkdocs` nav if needed.

**Out:** new feature/optimization work, config/driver changes, re-measuring
without a protocol gap (defer to P12-S1 or a follow-up), unrelated docs.

## 4. Preconditions

- [ ] P12-S1 evidence matrix and raw files archived and accessible.
- [ ] All four configurations' build ids, commits, driver/content hashes,
      compiler/linker/config flags and lane/clocks available.
- [ ] Release-gate checklist items mapped to evidence rows.
- [ ] If any measurement cell is missing, either re-run under P12-S1 protocol
      (with approval/lane lock) or mark the gate as not evaluated with reason.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Validate P12-S1 matrix.** Check every config/workload row has build id/hash, lane/clock, repeats, p50/p95 (not averages), submission counts, GE waits, list utilization, binds/uploads, heap/VRAM, captures; list missing/gap cells. | `todo` | validation table; gaps listed before writing conclusions | `/home/psp/evidence/p12s2/t0-validation.md` |
| T1 | **Write release report in the site.** Add report with methodology, configuration identities/flags, fixed workloads, full measurement tables, capture links, percentile analysis, input/audio absence check, and configuration differences across the four arms. | `todo` | report builds under `mkdocs --strict`; every table row traces to P12-S1 evidence | report page, docs log |
| T2 | **Evaluate Phase 12 release gates.** Fill the gate checklist (five-sample correctness, no hidden unconditional wait, 2D submissions collapse to state runs, variance no worse than baseline, switch documentation/how to turn off); mark pass/fail with evidence and note any follow-up needed. | `todo` | gate table complete with evidence links; failures/unknowns named with owner | gate table |
| T3 | **Record phase decision.** State whether the project is finished at configuration 4 or which workloads still need direct-GU; include the pspGL+batcher proximity/maintenance-cost argument and the evidence that supports it; update Phase 12 page, `memory-map.md` roadmap/phase section, and `phases/index.md` state. | `todo` | decision recorded with numbers, not preference; docs cross-link consistent | decision text |
| T4 | **Close phase and docs.** `mkdocs build --strict`; archive report/evidence index; confirm unrelated files untouched; update task log/Result; unlock lanes if held; commit scope when requested. | `todo` | docs strict; evidence archived; phase 12 state `done`; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| report completeness | all four configs, all fixed workloads, all required metrics/captures represented | — | — |
| gate evaluation | every Phase 12 gate has pass/fail/unknown with evidence and owner | — | — |
| consistency | numbers/tables match P12-S1 raw evidence; docs strict | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| report | P12-S1 ids | four configs | all tables/gates | — | reference only |
| decision | P12-S1 ids | workload comparison | native vs pspGL+batcher | — | decision basis |

## 8. Exit criteria

- [ ] Release report is published in the site with all four configurations,
      fixed workloads, percentiles/submissions/waits/memory/captures and
      configuration/flag identities.
- [ ] Every Phase 12 release gate has an evidence-backed pass/fail/unknown
      verdict; switch disable documentation is included.
- [ ] Decision on native-GU adoption vs remaining direct-GU workload is
      recorded with numbers; Phase 12 state closed; docs strict; evidence
      archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any unmet gate/required direct-GU workload becomes a named sprint in its
  owning phase with a trigger.
- The closed samples ledger (P13-S18) and hotpath headroom tables (P7-S14)
  are referenced by the report as the regression/performance baselines.

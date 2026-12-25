# Sprint 162 (P12-S2) — Release report, gate evaluation and decision

| | |
|---|---|
| Roadmap phase | [Phase 12 — Release gate](../phases/12-release-gate/index.md) |
| Sprint | P12-S2 |
| Branch / base commit | `master` @ `2356b6037` plus P12-S1 evidence (`examples/plants/` untracked — leave); exact configuration identities from P12-S1 (`t0-configs.md`) |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | no new library build; report cites P12-S1 builds (libraries `a70a185a…`/`a04a21e4…`/`c85f7c55…`; drivers shipped pspGL `37cccafc…`, upgraded `ae8398e7…`, pspgu b64 `4903f2d0…`) |
| Tasks | 5/5 done |
| Status | **Done** |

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

- [x] P12-S1 evidence matrix and raw files archived and accessible.
- [x] All four configurations' build ids, commits, driver/content hashes,
      compiler/linker/config flags and lane/clocks available.
- [x] Release-gate checklist items mapped to evidence rows.
- [x] If any measurement cell is missing, either re-run under P12-S1 protocol
      (with approval/lane lock) or mark the gate as not evaluated with reason.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Validate P12-S1 matrix.** Check every config/workload row has build id/hash, lane/clock, repeats, p50/p95 (not averages), submission counts, GE waits, list utilization, binds/uploads, heap/VRAM, captures; list missing/gap cells. | `done` | validation table written before conclusions; rows complete for timing/submissions/captures; explicit gaps: C1 GE waits, pspGL VRAM, profile-only C2/C3 waits, upload counter, unbatched text/cubicmap 3D diffs, pspGL prefix hash | `/home/psp/evidence/p12s2/t0-validation.md` |
| T1 | **Write release report in the site.** Add report with methodology, configuration identities/flags, fixed workloads, full measurement tables, capture links, percentile analysis, input/audio absence check, and configuration differences across the four arms. | `done` | [release report](../phases/12-release-gate/report.md) adds configs/flags, workloads, frame/submission/waits/memory tables, capture hashes/diffs, input/audio absence, percentile analysis; builds under `mkdocs --strict`; every row traces to `p12s1/t{0,1,2,3}-*.md` | `docs/psp/phases/12-release-gate/report.md` |
| T2 | **Evaluate Phase 12 release gates.** Fill the gate checklist (five-sample correctness, no hidden unconditional wait, 2D submissions collapse to state runs, variance no worse than baseline, switch documentation/how to turn off); mark pass/fail with evidence and note any follow-up needed. | `done` | all five gates PASS with evidence: C4 exact recorded hashes, C3≡C4 2D / C1≡C2; waits 13–14 µs pspgu / 0 µs C3 profile / `finishes=0`; 1003→2/3 submissions; r1/r2 ≤0.007 %; switches documented; differences/gaps named | report §6, `t3-gates.md` |
| T3 | **Record phase decision.** State whether the project is finished at configuration 4 or which workloads still need direct-GU; include the pspGL+batcher proximity/maintenance-cost argument and the evidence that supports it; update Phase 12 page, `memory-map.md` roadmap/phase section, and `phases/index.md` state. | `done` | decision: finish at configuration 4 (native GU); evidence 3.20 vs 6.33 ms work (2.0×), 35.39 unbatched upgraded, 56.95 shipped; pspGL+batcher not within a few percent → native maintenance justified; no workload needs direct-GU; Phase 12 page, `memory-map.md` §Phase 12 + update log, `phases/index.md`, `execution-plan.md` updated | report §7, Phase 12 page |
| T4 | **Close phase and docs.** `mkdocs build --strict`; archive report/evidence index; confirm unrelated files untouched; update task log/Result; unlock lanes if held; commit scope when requested. | `done` | `mkdocs build --strict` PASS; report/validation archived; Phase 12 state `done`; open sprints 0; lanes free; unrelated `examples/plants/` untouched | commit sha in final log |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — T0 done: P12-S1 matrix validated row by row; gaps listed before writing conclusions (`t0-validation.md`).
- 2026-12-25 — T1/T2/T3 done: release report published at `docs/psp/phases/12-release-gate/report.md`; all gates PASS with evidence; decision recorded — finish at configuration 4 (native GU).
- 2026-12-25 — T4 done: Phase 12 page checked/done, `phases/index.md`, `memory-map.md` §Phase 12 + update log, `execution-plan.md` (0 open sprints), sprint 161/162 updated; docs strict; lanes free.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| report completeness | all four configs, all fixed workloads, all required metrics/captures represented | satisfied; explicit gaps listed (C1 waits, pspGL VRAM, profile-only C2/C3 waits, upload counter) | report §1–§5, `t0-validation.md` |
| gate evaluation | every Phase 12 gate has pass/fail/unknown with evidence and owner | 5/5 PASS with evidence and named differences/gaps | report §6 |
| consistency | numbers/tables match P12-S1 raw evidence; docs strict | all values trace to `p12s1/t{0,1,2,3}-*.md`; `mkdocs --strict` PASS | evidence index |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| report | P12-S1 builds | four configs | all tables/gates | report §1–§6 | reference only |
| decision | P12-S1 builds | bunnymark N=1000 300f | work (vsync 0) native vs pspGL+batcher | 3.20 vs 6.33 ms (2.0×); unbatched 35.39 / 56.95 ms | decision: finish at configuration 4 |

## 8. Exit criteria

- [x] Release report is published in the site with all four configurations,
      fixed workloads, percentiles/submissions/waits/memory/captures and
      configuration/flag identities.
- [x] Every Phase 12 release gate has an evidence-backed pass/fail/unknown
      verdict; switch disable documentation is included.
- [x] Decision on native-GU adoption vs remaining direct-GU workload is
      recorded with numbers; Phase 12 state closed; docs strict; evidence
      archived; lanes free.

## 9. Result

Closed 2026-12-25, 5/5 tasks. Matrix validated, report published, 5/5 gates PASS.
**Decision: the project finishes at configuration 4 — native GU.** On bunnymark N=1000
(vsync 0) native work is 3.20 ms/frame versus 6.33 ms for upgraded pspGL + batcher (2.0×),
35.39 ms upgraded unbatched and 56.95 ms shipped unbatched; both batched arms hold 16.683 ms
at vsync 1, and C3/C4 are byte-identical on all 2D gates. pspGL + batcher is not within a
few percent of native, so the native backend's maintenance cost is justified; no workload
needs the direct-GU path. Report: [release-gate report](../phases/12-release-gate/report.md).
Evidence: `/home/psp/evidence/p12s1/` and `/home/psp/evidence/p12s2/`. Phase 12 done; open
sprints 0.

## 10. Follow-ups

- Any unmet gate/required direct-GU workload becomes a named sprint in its
  owning phase with a trigger. No unmet gate and no direct-GU workload
  resulted from this release gate.
- The closed samples ledger (P13-S18) and hotpath headroom tables (P7-S14)
  are referenced by the report as the regression/performance baselines.
- Follow-up (`98a32fd50`, 2026-12-25): the five pspgu hooks are guarded
  (`RLPSP_NATIVE=0` links without the shim); the Phase 2 harness adds upload
  counters (`uploads=0` per frame, startup 2 calls / 17,408 px) and uses pspGL's
  existing `glGetStatisticsuivPSP` + `__pspgl_vidmem_avail` for
  `PSPGLSTATS queue_wait_us/cmd_issues/vram_free`; native gates re-verified exact,
  default library rebuilt clean `bc08fe61…`; evidence `/home/psp/evidence/p12opt/`.

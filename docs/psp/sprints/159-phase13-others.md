# Sprint 159 (P13-S17) — Others corpus assessment

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S17 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged |
| Tasks | 0/4 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The `others` category has four upstream samples:
`embedded_files_loading` is already ported (2026-12-17); `gl_scissor_shapes`
is pending/blocked (stencil unsupported); `raylib_opengl_interop` is
pending/drop (desktop GL interop); `rlgl_standalone` is pending/blocked
(`rl*` wrappers not exported). This small sprint audits and finalizes those
four ledger rows, ports/rewrites any that fit current capabilities, and
records exact reasons for the rest.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — category tables/
   porting recipe; the `others` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S1 (024)](024-phase13-harness-and-tier-a.md), [P13-S2 (025)](025-phase13-texture-paths.md),
   [P13-S12 (063)](063-phase13-audio-sound-and-music.md) — harness,
   capture wait and runtime evidence rules.
3. `psp-tests/samples/others/embedded_files_loading/`, the four
   `examples/others/*.c` sources and resources; `tools/pspgu/` capability
   facts (stencil/scissor) read-only; `src/rlgl.h` exports note in Phase 13.

**First action.** Verify the existing `embedded_files_loading` port's
capture pair/evidence and ledger row; then classify the three remaining
samples against current code capabilities before deciding port vs drop.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/others/<name>/` with provenance notes.
- **No driver/platform/library change.** If a capability is missing, mark
  `blocked`/`drop` with the exact reason/trigger; do not add stencil/driver
  support here.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s17/`.
- **Ledger discipline.** Update rows/totals in
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check if needed; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

make -C psp-tests/samples/others/embedded_files_loading NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S17 others corpus"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh others/embedded_files_loading 25 /home/psp/evidence/p13s17/embedded_files_loading
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `examples/`, `tools/pspgu/*`, library/input/driver core
code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve all four `others` samples: verify the existing port's evidence, port
or rewrite any remaining sample that fits current capabilities, and record
explicit `drop`/`blocked` verdicts with reasons for the rest; keep the
ledger and category totals consistent.

## 2. Why now

The category is tiny and blocks the final all-corpus audit (P13-S18). Its
three remaining rows have stale/blanket verdicts; a source/capability check
now turns them into evidence-backed decisions.

## 3. Scope

**In:** `psp-tests/samples/others/**` (copies/resources/rewrites/provenance),
sample-local harness adjustments if needed, `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/`, driver/renderer/library changes, new stencil/GL-interop
support, other categories, `examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; current library/sample harness
      build.
- [ ] `embedded_files_loading` build/capture available or reproducible;
      its existing evidence recorded.
- [ ] Current capabilities for stencil/scissor and `rl*` exports verified
      from code/headers; ledger `others` rows archived.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the four `others` rows.** Confirm `embedded_files_loading` port/evidence; source-scan `gl_scissor_shapes`, `raylib_opengl_interop`, `rlgl_standalone` for capabilities, assets and missing features/gates; write the verdict table. | `todo` | all 4 rows with file:line/capability evidence; no code change | `/home/psp/evidence/p13s17/t0-audit.md` |
| T1 | **Verify or re-port `embedded_files_loading`.** Rebuild/run and capture twice (or verify archived capture pair/hash/build marker); correct ledger note if evidence was stale. | `todo` | two identical captures/build marker; ledger `ported` accurate | captures/logs |
| T2 | **Resolve `gl_scissor_shapes` and `rlgl_standalone`.** Test/verify the documented blockers: stencil/scissor support for the former and exported `rl*` wrapper/link options for the latter; port or rewrite only if it fits existing capabilities without core/driver change, otherwise mark `blocked`/`drop` with exact trigger/owner. | `todo` | decision with measured/source evidence; captured port where feasible; remaining rows have explicit verdict | notes/captures |
| T3 | **Finalize `raylib_opengl_interop` and close docs/ledger.** Record `drop` (desktop GL interop) with reason; update all rows/totals, Phase 13 table, `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 4 `others` rows resolved with evidence | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| docs | ledger totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 4 others samples | rows classified | — | T0 |
| verify | | embedded_files_loading | captures/hash | — | two identical |
| close | | ledger | ported/blocked/drop total | — | 4 rows |

## 8. Exit criteria

- [ ] Every `others` row has an evidence-backed verdict; ported samples
      have build marker + two identical captures.
- [ ] No renderer/driver/library change; ledger and Phase 13 totals
      consistent; docs strict; evidence archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any capability request (stencil/rl* exports) is a named Phase 6/10
  follow-up with an owner/trigger.
- All-corpus audit/close is P13-S18 (160).

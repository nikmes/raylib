# Sprint 156 (P13-S14) — Text corpus audit and ports

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S14 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; library default native build |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library remains current default unless a blocked capability requires a recorded follow-up |
| Tasks | 0/5 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** The 17 `examples/text` samples were added to Phase 13 scope
but have never been audited (`text` ledger: 0 ported, 10 `possible`, 7
`blocked`). The renderer/text path and the port harness already exist
(`psp-tests/samples/Makefile.inc`, `run_sample.sh`, and the sample-local
pad/nub remap layer from P13-S3/S4). This sprint audits the category, ports
the samples that fit current capabilities, records exact reasons for the
rest, and updates the ledgers; it changes no renderer, driver or platform
code.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — corpus tables, `G1`,
   porting recipe, evidence rules; then the `text` rows in
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S3 (026)](026-phase13-input-remap-and-core-slice.md) and
   [P13-S4 (027)](027-phase13-core-cameras-and-ui.md) — sample-local
   pad/nub pointer remap pattern for input-dependent samples.
3. [P13-S12 (063)](063-phase13-audio-sound-and-music.md) and
   [P13-S13 (064)](064-phase13-audio-stream.md) — current harness/capture
   conventions.
4. `examples/text/` sources and resources; `psp-tests/samples/Makefile.inc`;
   `psp-tests/samples/textures/image_text/` (existing font/text sample);
   `docs/psp/memory-map.md` §6 (capture protocol), §7 (text/atlas limits),
   §13 (traps), `environment.md` (PSPLink workflow).
5. If [P7-S12 (150)](150-phase7-text-run-and-cooked-font.md) has landed, its
   text fast path/cooked font notes — verify text samples exercise it.

**First action.** Audit all 17 `text_*` rows against source and resources:
required APIs, input, font/file format, atlas/texture sizes and VRAM fit,
and expected gate (`G1`, `G3`, `G9`, or new). Write the classification table
before copying any sample; start with `text_format_text` as the first port.

**Hard rules.**

- **Never edit `examples/`.** Copy the source and the resources the sample
  loads into `psp-tests/samples/text/<name>/`; keep provenance/build notes.
- **No renderer/platform/driver change.** If a sample fails because a
  capability is missing, record it `blocked` with the gate/owner; do not add
  features or edit `tools/pspgu/` here.
- **Harness contract.** 480×272, bounded loop ending `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:`, two identical 391,734-byte captures per ported sample, build
  marker and evidence under `/home/psp/evidence/p13s14/`.
- **Ledger discipline.** Every row changed here is updated in
  [sample ledger](../phases/13-samples-porting/ledger.md) (P13-S19) in the
  same commit; totals/category tables must stay consistent (227 total).
- **Input remap stays sample-local** (pad/nub layer), matching P13-S3/S4;
  no library input changes.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB boot spot-check where assets are heavy; evidence
  `/home/psp/evidence/p13s14/`; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

# after copying a sample + resources into psp-tests/samples/text/<name>/:
make -C psp-tests/samples/text/<name> clean
make -C psp-tests/samples/text/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S14 text corpus"
./tools/psp-lane.sh --lane b up
# run with the harness/PSPLink; capture twice after DONE
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh text/<name> 25 /home/psp/evidence/p13s14/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `examples/` (upstream corpus), driver `tools/pspgu/*`,
`src/rtext.c`/`rtextures.c` renderer internals (P7-S12 / P10-S61 own them),
other category samples, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve all 17 `text` ledger rows: port every sample that fits current
capabilities with two identical captures and a build marker, or record an
exact `blocked`/`drop` verdict with gate/trigger; update the ledger and
category totals with no unexplained rows.

## 2. Why now

`text` is the only audited category with a `possible` backlog (10 samples)
and the phase exit audit (P13-S18) cannot close while rows are unattributed.
Phase 7's text/font path and the input harness are mature, so this corpus
wave can validate them on real upstream samples cheaply.

## 3. Scope

**In:** `psp-tests/samples/text/**` (new sample copies/resources/provenance
notes), `psp-tests/samples/Makefile.inc`/`run_sample.sh` only if a generic
harness fix is needed (record), `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/` edits, renderer/library/driver/platform changes, new
font formats or shader support, non-text categories, `examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; current library and sample
      harness build.
- [ ] `examples/text` and its resources available; `text_format_text` builds
      as the first candidate.
- [ ] Current ledger `text` rows and totals archived.
- [ ] If a capability gap is suspected (font atlas/VRAM/shader), record it
      before porting attempts instead of changing library code.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 17 text samples.** Source-scan APIs/resources/input; record font format, atlas dimensions/VRAM estimate, expected output/gate, and a port/block/drop candidate verdict per sample into a table. Include `text_3d_drawing`, `text_codepoints_loading`, `text_font_filters`, `text_font_loading`, `text_font_sdf`, `text_font_spritefont`, `text_unicode_*` gate checks. | `todo` | audit table with all 17 rows and file:line/capability evidence; no code change | `/home/psp/evidence/p13s14/t0-audit.md` |
| T1 | **Port non-input `possible` samples.** Port the samples that need no pointer input under the standard harness (e.g. `text_format_text`, `text_inline_styling`, `text_sprite_fonts`, `text_words_alignment`, `text_writing_anim` as classified by T0); stage assets, build, run to `DONE`, capture twice, add build/provenance notes. | `todo` | two identical captures per ported sample; build marker/logs; ledger rows set `ported` | captures, logs |
| T2 | **Port input-dependent `possible` samples.** Port the remaining `possible` samples using the sample-local pad/nub remap layer (e.g. `text_animations`, `text_font_filters`, `text_input_box`, `text_rectangle_bounds`, `text_strings_management`); if a sample cannot be made interactive within current support, mark `blocked` with gate `G1` and exact needed input. | `todo` | interactive samples run/capture with input path; two identical captures; unresolved rows have gate + trigger | captures, notes |
| T3 | **Resolve blocked/drop rows.** For `G3` font/atlas/VRAM samples record exact dimensions/VRAM budget against the 913,344 B post-corpus free figure; for `G9` shader samples (`text_3d_drawing`, `text_font_sdf`) record policy dependency; mark `blocked` or `drop` (with reason/trigger) and update ledger. | `todo` | every remaining row has one of `ported`/`blocked`/`drop` with reason; no `possible` left unaccounted | ledger |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables and Phase 13 page consistency; spot-check representative captures/samples; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals match; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 17 text rows resolved; every ported row has 2 identical captures | — | — |
| parity | no renderer/library/driver change; other gates unaffected | — | — |
| memory | assets fit VRAM/PAL budgets; no new runtime heap beyond harness baseline | — | — |
| docs | ledger totals/category tables consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 17 text samples | rows classified | — | T0 |
| port | | each ported text sample | frames/captures/hash | — | two identical |
| close | | ledger | ported/blocked/drop total | — | 17 rows |

## 8. Exit criteria

- [ ] All 17 `text` samples are audited; every row is `ported` with build
      marker + two identical captures or `blocked`/`drop` with gate/reason.
- [ ] No `possible` rows remain unattributed; ledger and Phase 13 totals
      updated.
- [ ] No renderer/driver/library change; evidence archived, docs strict,
      lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any capability gap becomes a sprint in its owning phase (text/font: Phase 7;
  shaders: P13-S16 policy; assets/VRAM: Phase 15).
- All-corpus audit/close is P13-S18 (Sprint 160).

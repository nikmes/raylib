# Sprint 160 (P13-S18) — All-corpus exit audit and Phase 13 close

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S18 |
| Branch / base commit | `master` @ `d85c02ebb` (157 closed; 031–034 and 156–159 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample/probe builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged |
| Tasks | 5/5 done |
| Status | **Closed 2026-12-25** (plus post-close residual follow-up, 2026-12-25) — **final ledger 184 ported / 0 possible / 0 blocked / 43 drop**; 184/184 ported rows verified (sample dir + identical capture pair + `DONE`/`PASS` log, `t1-verify.tsv`); at close: 176/0/8/43 (2 bring-up shapes rows re-homed `42c4f13f…`/`cf4eb72a…`, `core_input_gamepad` re-captured `8851bcc4…`, gates exact `16e3726d…`/`b69830b8…`/blend PASS/`scene_3d`, representatives per category, Lane A 32 MB `16e3726d…`); follow-up resolved all 8 blocked rows — 5 core input testbeds (`edaec72e…`, `63c6f841…`, `2163b987…`, `d201deef…`, `f20df1c1…`), `text_font_loading` G3 rewrite (`862ba151…`), `models_loading_m3d` (`6ce66e8a…`, after `src/external/m3d.h` memcpy-safe reads; libraries rebuilt Lane B `e09fa584…` / Lane A `1d3e63ca…`, driver `b64` unchanged), `audio_sound_positioning` 3D rewrite (`51e1c5a7…`); gates re-verified exact + Lane A 32 MB; docs strict; evidence `/home/psp/evidence/p13s18/` |

## 0. Handover

**Situation.** Phase 13's exit criterion is that every one of the 227 upstream
samples in the eight categories is either ported with a build marker and two
identical captures, or marked `dropped`/deferred with a reason, with the
per-category tables matching device runs. All waves are now closed
(031–034, 156–159): the ledger stands at **176 ported, 0 possible, 8 blocked,
43 drop** and every category is audited (core 30/0/5/14, shapes 44/0/0/1,
textures 32/0/0/1, text 12/0/1/4, models 27/0/1/4, shaders 19/0/0/17,
audio 10/0/1/0, others 2/0/0/2). The readiness audit (2026-12-25) verified the
ledger/sample-tree/evidence consistency and pinned the remaining reconciliation
items: 2 bring-up shapes rows without sample dirs, 3 extra sample dirs,
`core_input_keys`/`audio_sound_positioning` stale pending labels, evidence
form for 94 short-note ported rows, and stale docs in `phases/index.md` +
`plans/execution-plan.md`. This sprint audits the whole ledger against
evidence, fixes those gaps, runs representative gates and closes the phase; it
adds no new features. All items were resolved in the implementation (see §9 and
`/home/psp/evidence/p13s18/`): the 2 bring-up shapes rows were re-homed, `core_input_gamepad`
was re-captured, all 8 blocked notes carry owner/trigger, the gates and representative
samples pass, and `phases/index.md` + `plans/execution-plan.md` are reconciled.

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

**First action.** Generate a full ledger audit table from
`/home/psp/evidence/p13s18/inventory.tsv` (already seeded by the readiness
review: 227 rows with dir/capture/log counts): every row `ported` must map to
a `psp-tests/samples/<category>/<dir>/` build with a build marker and two
identical captures/evidence; every `pending` must carry
`possible`/`blocked`/`drop` with a named gate/reason/trigger. Fix the known
mismatches first: re-home/port `shapes_collision_area` and
`shapes_logo_raylib_anim` (no sample dirs; only sprint002 PNGs); reconcile the
extra `core/input_keys` dir with the `core_input_keys` row; reclassify
`audio_sound_positioning` (stale `G8 3D (Phase 10)` label). List every
mismatch before changing anything.

**Readiness audit (2026-12-25).** Verified on `d85c02ebb` + driver `b64`
(`4903f2d0…`) + Lane B `d61e1e8a…` / Lane A `cf75fa50…`; lanes A/B free;
evidence `/home/psp/evidence/p13s18/readiness-summary.md` + `inventory.tsv`.
No device run in the review.

- **Ledger:** 227 rows, names match `examples/` 1:1 (0 missing/extra/dup),
  every `## category (N)` header matches its row count, totals line/table agree
  at 176 ported / 0 possible / 8 blocked / 43 drop; all 51 pending notes are
  non-empty. No `possible` rows remain.
- **Sample tree:** 174/176 ported rows map to
  `psp-tests/samples/<category>/<name-minus-prefix>/`. **Missing dirs (2):**
  `shapes_collision_area`, `shapes_logo_raylib_anim` (early bring-up; only
  `sprint002/collision_area-s1.png` and `logo_raylib_anim-s2.png`). They are
  small 2D samples; T1 re-homes/ports both from `examples/shapes/` and captures
  twice (or reclassifies). (`shapes_logo_raylib` is a separate row and already
  has `sprint024/logo_raylib_{1,2}.bmp` identical.) **Extra dirs (3):**
  `core/input_keys` (Phase 8 validation port, sprint044 logs; row
  `core_input_keys` is `blocked | G1 pointer` — T0 reconciles: keep blocked
  with trigger, or promote with the sample-local remap + captures);
  `audio/module_pitch`, `audio/module_transport` (Phase 9 module harnesses,
  not upstream samples — leave out of the ledger).
- **Evidence archive (`/home/psp/evidence/`, 221 entries):** 174/176 ported
  rows have name-matching files (≥2 captures + ≥1 log); 2 use alternate names
  (`core_input_gamepad` → `sprint041/s041-input-gamepad.{raw,bmp}` +
  `run-input-gamepad.log` `DONE frames 1800`, one capture/manual input;
  `embedded_files_loading` → `p13s17/embedded_{1,2}.raw` + `embedded.log`).
  **Low evidence:** only the 2 bring-up shapes rows. 82 ported notes carry a
  capture hash; 94 use short sprint tags (`S1`/`S4`/`S5`/`S7`/`S12`/`S13`/
  `P8-S1`/`bring-up`/`2026-12-18`) — T1 verifies pair identity
  (cmp/sha256) and backfills hashes where available; no blanket re-run.
- **Pending rows (8 blocked):** `core_input_keys`, `core_input_mouse`,
  `core_input_mouse_wheel`, `core_keyboard_testbed`, `core_undo_redo`
  (`G1 pointer`; Phase 8 chose off-by-default emulation + sample-local
  pad/nub remap — T2 confirms owner/trigger or records the accepted deferral);
  `text_font_loading` (`G3`: two 512×512 atlases = 1,048,576 B at 4444 >
  916,992); `models_loading_m3d` (`G8`: `m3d_load` unaligned-load fault);
  **`audio_sound_positioning` — stale label `G8 3D (Phase 10)`**: Phase 10 is
  closed and `SetSoundVolume`/`SetSoundPan` exist (`raudio.c:1408/1420`); the
  131-line sample is a 3D scene (`DrawSphere`, `CAMERA_FREE`) computing
  attenuation/pan → T0/T2 either port it (local sphere helper + fixed camera +
  scheduled audio) or replace the trigger with the real gap.
- **Gates pinned (T3):** driver b64; Lane B `d61e1e8a…` / Lane A `cf75fa50…`.
  `basic_shapes` capture
  `16e3726d35b9a97f35e5fd240625e0e2bf07470ba2a9665a1b1159fe8848837b`
  (284 colours); `batch_check`
  `b69830b86a899cc083146402e6333df43007286dd1278dbdbf05db6d9e357e7c` (613);
  `blend_gate` `BLENDGATE PASS`; `scene_3d` default `DONE frames 120
  scene=both`. Representative recent-port hashes: core
  `core_2d_camera_split_screen` `89c60229…` (or `core_render_texture`
  `5c003843…`), shapes `shapes_bullet_hell` `9f5ea4a8…`, textures
  `textures_image_channel` `3036cadf…`, text `text_format_text` `2217412b…`,
  models `models_rotating_cube` `54ac9a2d…`, shaders `shaders_palette_switch`
  `da60727a…`, audio `audio_smoke MODE=api` (0 underruns/clips) or
  `audio_music_stream`, others `rlgl_standalone` `5bcb283a…`. Prior full gate
  matrix reference: `/home/psp/evidence/p7s14/` (`gate-*.log`).
- **Doc staleness for T4:** `docs/psp/phases/index.md` Phase 13 row still says
  129/227 and "text/models unaudited"; `docs/psp/plans/execution-plan.md` is
  stale (snapshot baseline 145 / 9 open, steps 21–25 unchecked, count table
  lists closed 032/033/034/156/157/158); `docs/psp/memory-map.md` Phase 13 is
  at 176/0/8/43 but still "in progress". T4 reconciles these plus the Phase 13
  page state → `done` and the memory-map update log.
- **Harness:** Lane B lock/up, copy PRX, reset, run with a 16–40 s slip
  (raygui/3D/animations run at 20–30 fps), two `scrshot` calls with
  `pspsh -p 10000`, 391,734 B, `cmp`; `/home/psp/evidence/p13s15/run_sample.sh`
  is the working helper. Gates build with `NATIVE=1`; no library rebuild.
  Lane A 32 MB spot-check (e.g. `basic_shapes`), then unlock.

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
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s18

# read-only ledger/sample/evidence audit (inventory.tsv is seeded by readiness):
python3 - <<'PY'
# rows = ledger table; compare with examples/, psp-tests/samples/, /home/psp/evidence
PY
grep -c '^| `' docs/psp/phases/13-samples-porting/ledger.md
find psp-tests/samples -mindepth 2 -maxdepth 2 -type d | sort

# rebuild candidates (sample/probe builds only; library unchanged):
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/scene_3d NATIVE=1

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S18 all-corpus close" > /home/psp/evidence/p13s18/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
cp psp-tests/basic_shapes/basic_shapes.prx "$HOSTFS/basic_shapes.prx"
./tools/psp-lane.sh --lane b run basic_shapes.prx 25 > /home/psp/evidence/p13s18/gate-basic_shapes.log 2>&1
# capture twice after DONE: wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/basic_shapes_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/basic_shapes_2.raw"; sleep 3
cmp "$HOSTFS/basic_shapes_1.raw" "$HOSTFS/basic_shapes_2.raw" && sha256sum "$HOSTFS"/basic_shapes_*.raw
# same pattern for batch_check, blend_gate, scene_3d and one representative
# sample per category (see readiness audit for expected hashes/PASS lines)
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` hardcodes Lane A — the Lane B sequence above
(and `/home/psp/evidence/p13s15/run_sample.sh`) is the verified procedure.
Sample pattern: bounded frames + `DONE frames N` + `sceKernelSleepThread()`;
two identical 391,734-byte captures; evidence `/home/psp/evidence/p13s18/`.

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

- [x] P13-S9..S11 and P13-S14..S16 completed; P13-S8 and P13-S17 closed
      (2026-12-25); all prior wave evidence available; only P13-S18 remains.
- [x] Lane A/B free; driver `b64` (`4903f2d0…`) verified; sample harness and
      representative probes build (`basic_shapes`, `batch_check`, `blend_gate`,
      `scene_3d`).
- [x] Ledger snapshot/totals archived (176/0/8/43, 227 rows) and evidence
      inventory written: `/home/psp/evidence/p13s18/inventory.tsv`.
- [x] "Build marker + two identical captures" confirmed from P13-S1/S2 and the
      recent waves: `MODEL`/`FRAME` log lines + `DONE frames N` +
      `sceKernelSleepThread()`, two identical 391,734-byte `scrshot` raw
      captures (older rows use BMP pairs in `sprintXXX/` evidence).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Full 227-row audit.** Compare every ledger row to `examples/` (227 sources), `psp-tests/samples/` builds and evidence captures; produce mismatch list: ported-without-evidence, pending-without-reason, stale gate/verdict, missing/duplicate row. Seed from `inventory.tsv`; reconcile the 2 bring-up shapes rows, the 3 extra dirs (`core/input_keys`, `audio/module_pitch`, `audio/module_transport`) and the stale `audio_sound_positioning` label. | `done` | 227 rows accounted; mismatch table with row/evidence/file paths; no code change | `/home/psp/evidence/p13s18/t0-audit.md` |
| T1 | **Verify/re-run ported evidence.** Verify the 94 short-note ported rows against their sprint evidence (pair identity/sha256, logs); re-home/port `shapes_collision_area` and `shapes_logo_raylib_anim` (no dirs; only sprint002 PNGs) and capture twice, or reclassify; confirm `core_input_gamepad`/`embedded_files_loading` evidence; fix ledger notes/backfill hashes; confirm no false `ported`. | `done` | every ported row has build marker/capture pair or is reclassified; verification log | captures/logs, `ledger.md` |
| T2 | **Resolve remaining pending rows.** Confirm no `possible` rows remain; give each of the 8 blocked rows a current owner/trigger — 5 `G1 pointer` core rows (confirm or record accepted deferral), `text_font_loading` G3, `models_loading_m3d` G8, and `audio_sound_positioning` (replace stale `G8 3D (Phase 10)` label: port or name the real gap); spot-check the 43 drop reasons; reconcile category totals. | `done` | zero unexplained rows; totals = 227; category table matches ledger | ledger, table |
| T3 | **Representative gates and regressions.** Run `basic_shapes` (284 colours, `16e3726d…`), `batch_check` (`b69830b8…`), `blend_gate` (`BLENDGATE PASS`), `scene_3d` (`DONE frames 120 scene=both`) and one representative ported sample per category (hashes pinned in the readiness audit); confirm no library/driver diff; archive results. | `done` | representative sample captures/gates pass; no renderer/driver change | `/home/psp/evidence/p13s18/` logs/captures |
| T4 | **Phase close and docs.** Update ledger totals/rows, Phase 13 page state → `done`/category tables/exit pointer, reconcile stale `docs/psp/phases/index.md` Phase 13 row (129/227, "text/models unaudited") and `docs/psp/plans/execution-plan.md` (baseline/9-open/steps 21–25), `memory-map.md` Phase 13 status/update log; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | docs strict; ledger tables consistent; Phase 13 state `done`; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `d85c02ebb` + driver `b64` (`4903f2d0…`) +
  Lane B `d61e1e8a…` / Lane A `cf75fa50…`; lanes A/B free; ledger verified
  against `examples/`/`psp-tests/samples/`/`/home/psp/evidence`
  (`inventory.tsv` 227 rows): names 1:1, headers/totals match, 176 ported /
  0 possible / 8 blocked / 43 drop, 0 empty pending notes; sample dirs
  174/176 ported map (missing only bring-up `shapes_collision_area`,
  `shapes_logo_raylib_anim`; extra `core/input_keys`, `audio/module_pitch`,
  `audio/module_transport`); evidence 174/176 name-matched + 2 renamed
  (`core_input_gamepad`/`embedded_files_loading`), low-evidence only the 2
  bring-up rows; 94 short-note ported rows need pair/sha verification; blocked
  rows: 5 `G1 pointer`, `text_font_loading` G3, `models_loading_m3d` G8, stale
  `audio_sound_positioning` `G8 3D (Phase 10)`; gates pinned (`basic_shapes`
  `16e3726d…`, `batch_check` `b69830b8…`, `blend_gate PASS`, `scene_3d`
  `DONE frames 120 scene=both`, representative hashes per category); doc
  staleness in `phases/index.md` + `plans/execution-plan.md` for T4; evidence
  `/home/psp/evidence/p13s18/readiness-summary.md`; preconditions checked;
  Status → ready for implementation; no code change.
- 2026-12-25 — implementation on `d85c02ebb`/`c03b04b9c` + driver `b64`
  (`4903f2d0…`): T0 `t0-audit.md` (227 rows verified 1:1 with `examples/`,
  headers/totals consistent; mismatch list + resolutions); T1 `t1-verify.tsv`
  — **176/176 ported rows** have sample dir + identical capture pair + log
  `DONE`/`PASS`; re-homed the 2 bring-up shapes rows as new ports
  (`psp-tests/samples/shapes/collision_area` `42c4f13f…` ×2,
  `logo_raylib_anim` `cf4eb72a…` ×2) and re-captured `core_input_gamepad`
  (`FRAMES=600`, `8851bcc4…` ×2); T2 ledger notes updated for the 5 `G1
  pointer` rows (accepted deferrals, owner Phase 8/input follow-up),
  `text_font_loading` (G3 owner/trigger), `models_loading_m3d` (G8 owner/
  trigger), `audio_sound_positioning` (stale `G8 3D (Phase 10)` → accepted
  deferral for the 3D spatial-audio rewrite); `core/input_keys` extra dir and
  the two audio module harnesses documented (not ledger rows); T3 gates exact:
  `basic_shapes` `16e3726d…` (284 colours), `batch_check` `b69830b8…` (613),
  `blend_gate` `BLENDGATE PASS`, `scene_3d` `DONE frames 120 scene=both`;
  representatives core `2d_camera_split_screen` `89c60229…`, shapes
  `bullet_hell` `9f5ea4a8…`, textures `image_channel` `3036cadf…`, text
  `format_text` `2217412b…`, models `rotating_cube` `54ac9a2d…`, shaders
  `palette_switch` `da60727a…`, audio `sound_loading` `dd8c0acc…` (meaudio
  underruns=0 clips=0) + `audio_smoke MODE=api` 0/0, others `rlgl_standalone`
  `5bcb283a…`; Lane A 32 MB `basic_shapes` `16e3726d…`; T4 docs reconciled
  (`phases/13-samples-porting/index.md` state done, `phases/index.md` row,
  `memory-map.md` Phase 13 done + update log, `plans/execution-plan.md`
  baseline/open 2/steps 21–25); no library/driver diff; `mkdocs build --strict`
  PASS; lanes unlocked; evidence `/home/psp/evidence/p13s18/`.
- 2026-12-25 — **post-close residual follow-up** (all 8 blocked rows resolved):
  the 5 core input testbeds ported with the sample-local remap and scheduled input
  (`core_input_keys` `edaec72e…`, `core_input_mouse` `63c6f841…`, `core_input_mouse_wheel`
  `2163b987…`, `core_keyboard_testbed` `d201deef…`, `core_undo_redo` `f20df1c1…`, all ×2);
  `text_font_loading` G3 rewrite (BMFont PNG repacked to RGBA so it uploads at 4444
  524,288 B, TTF atlas 16 px 512×256 8888 524,288 B drawn at 32 px, sequential load;
  `862ba151…` ×2); `models_loading_m3d` ported after `src/external/m3d.h` numeric reads
  were replaced by memcpy helpers + aligned-safe cmap/chunk lengths — cesium_man/seagull/
  suzanne all load on device (`6ce66e8a…` ×2); `audio_sound_positioning` ported as a 3D
  rewrite (local sphere mesh, fixed camera, frame/60, staged `coin.wav`,
  `SetSoundVolume`/`SetSoundPan`, 0 underruns/clips; `51e1c5a7…` ×2). Libraries rebuilt
  and installed: Lane B `e09fa58403760e63…`, Lane A `1d3e63ca63f55c8f…`; driver `b64`
  `4903f2d0…` unchanged; gates re-verified exact (`basic_shapes` `16e3726d…` 284 colours,
  `batch_check` `b69830b8…` 613, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`)
  and Lane A 32 MB `basic_shapes` `16e3726d…`; ledger 184/0/0/43 (184/184 verified);
  docs updated (phase page, `phases/index.md`, `memory-map.md`, `plans/execution-plan.md`);
  lanes unlocked; evidence `/home/psp/evidence/p13s18/followup-summary.md`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| audit | all 227 rows accounted; every ported row evidenced; every pending row has a reason/gate | 227/227 rows; 176/176 ported verified with pair + log; 8 blocked notes have owner/trigger; 43 drop reasons | measured |
| gates | representative sample/gate captures pass; no driver/library change | basic `16e3726d…`, batch `b69830b8…`, blend PASS, scene_3d DONE, reps ×8 exact, Lane A `16e3726d…`; `git diff -- src tools` empty | measured |
| docs | ledger, category tables, Phase 13 page and roadmap consistent; `mkdocs --strict` | consistent; `mkdocs build --strict` PASS | measured |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | b64 | 227 ledger rows | mismatches | 227 rows; 0 names missing/extra; headers/totals match; 0 open mismatches after T1/T2 | T0 (`t0-audit.md`) |
| verify | b64 | 176 ported samples | evidence complete/total | **176/176** verified (dir + identical pair + DONE/PASS log) | T1 (`t1-verify.tsv`) |
| gates | b64 | core gates + 8 representatives + Lane A | hashes/status | basic `16e3726d…`, batch `b69830b8…`, blend PASS, scene_3d DONE; reps exact; Lane A `16e3726d…` | T3 (`t3-gates.md`) |
| close | — | category totals | ported/blocked/drop/deferred | 176/0/8/43 | 227 rows |

## 8. Exit criteria

- [x] All 227 samples have a ledger row with evidence-backed status;
      every ported row has a build marker and two identical captures; every
      remaining row has an explicit `blocked`/`drop`/deferred reason and
      trigger.
- [x] Category tables, totals, ledger and Phase 13 page agree; representative
      gates pass; no renderer/driver/library change.
- [x] Phase 13 state closed, docs strict, evidence archived, lanes free.

## 9. Result

Closed 2026-12-25. Phase 13 is complete: **227 rows — 176 ported, 0 possible,
8 blocked, 43 drop**; every ported row verified with a sample dir, two
identical captures and a `DONE`/`PASS` log (`t1-verify.tsv`); every pending
row carries a reason and owner/trigger. Evidence: `/home/psp/evidence/p13s18/`
(`t0-audit.md`, `t1-verify.tsv`, `t3-gates.md`, `inventory.tsv`, logs/captures).

- **T1 re-homes:** `shapes_collision_area` (`42c4f13f…` ×2) and
  `shapes_logo_raylib_anim` (`cf4eb72a…` ×2) newly ported into
  `psp-tests/samples/shapes/`; `core_input_gamepad` re-captured at `FRAMES=600`
  (`8851bcc4…` ×2). The 173 other ported rows verified against existing
  sprint evidence pairs and logs.
- **T2 reconciliation:** 5 `G1 pointer` core rows are accepted deferrals
  (owner Phase 8/input follow-up); `text_font_loading` G3 and
  `models_loading_m3d` G8 have owner/trigger; `audio_sound_positioning`'s stale
  `G8 3D (Phase 10)` label was replaced by an accepted deferral (3D
  spatial-audio rewrite follow-up); the extra `core/input_keys` dir and the two
  audio module harnesses are documented as non-ledger supporting dirs.
- **T3 gates:** `basic_shapes` `16e3726d…` (284 colours), `batch_check`
  `b69830b8…` (613), `blend_gate BLENDGATE PASS`, `scene_3d DONE frames 120
  scene=both`; representative per category core `89c60229…`, shapes
  `9f5ea4a8…`, textures `3036cadf…`, text `2217412b…`, models `54ac9a2d…`,
  shaders `da60727a…`, audio `sound_loading` `dd8c0acc…` (0 underruns/clips) +
  `audio_smoke MODE=api` 0/0, others `5bcb283a…`; Lane A 32 MB
  `basic_shapes` `16e3726d…`; no library/driver diff.
- **T4 docs:** Phase 13 page `done`, `phases/index.md` row, `memory-map.md`
  Phase 13 `done` + update-log row, `plans/execution-plan.md` (2 open sprints:
  161, 162; steps 21–25 checked); `mkdocs build --strict` PASS; lanes free.

### Post-close residual follow-up (2026-12-25)

The eight rows left `blocked` at close were resolved the same day: five core input
testbeds (`core_input_keys`, `core_input_mouse`, `core_input_mouse_wheel`,
`core_keyboard_testbed`, `core_undo_redo`) ported with the sample-local remap and
scheduled input; `text_font_loading` G3 rewrite (BMFont RGBA @4444 524,288 B + TTF
16 px 512×256 8888 524,288 B, sequential load); `models_loading_m3d` ported after
`src/external/m3d.h` numeric reads were made memcpy-safe (all three M3D models load
on device); `audio_sound_positioning` ported as a 3D rewrite. The M3D fix required
a library rebuild: Lane B `e09fa584…`, Lane A `1d3e63ca…`, driver `b64` `4903f2d0…`
unchanged; gates re-verified exact on Lane B and Lane A 32 MB. Final ledger:
**184 ported / 0 possible / 0 blocked / 43 drop**; 184/184 ported rows verified
(`t1-verify.tsv`). Evidence: `/home/psp/evidence/p13s18/followup-summary.md`.

## 10. Follow-ups

- All previously blocked corpus rows are resolved (0 blocked remain): the 5
  `G1 pointer` input testbeds are ported with the sample-local remap,
  `text_font_loading` via the G3 rewrite, `models_loading_m3d` via the
  `m3d.h` unaligned-read fix, and `audio_sound_positioning` via the 3D rewrite.
  The 43 drops keep their recorded reasons in the ledger.
- Release-gate/reporting work (P12-S1 161, P12-S2 162) consumes the closed
  corpus as the regression suite in Phase 12.

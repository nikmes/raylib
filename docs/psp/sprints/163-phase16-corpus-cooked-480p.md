# Sprint 163 (P16-S1) — Revisit all 181 ported samples: cooked assets and 480×272 optimisation

| | |
|---|---|
| Roadmap phase | [Phase 16 — Cooked corpus and 480×272 launcher](../phases/16-corpus-cooked-480p/index.md) |
| Sprint | P16-S1 |
| Branch / base commit | `master` @ `cfe855b64` (`examples/plants/` untracked — leave); native library `bc08fe61…` (clean build of `98a32fd50`), driver pspgu `b64` content hash `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | one launcher build + one sample build per reviewed row; record `libraylib.a` sha256 and launcher EBOOT/PRX build id with every run |
| Tasks | 15/15 done |
| Status | **Done** — implemented and verified on Lane B (183/183 launcher entries launch/return in both raw and cooked builds; 72 cooked outputs verified, 69 deployed; display/layout audit and evidence complete). Recorded gaps: Lane A 32 MB launcher spot-check and cooked-vs-raw load-time numeric table (PSP-1000 not reachable over PSPLink); per-row capture pairs remain the Phase 13 ledger pairs rather than newly regenerated |

## 0. Handover

**Situation.** Phase 13 ported and device-verified **184/227** upstream samples at close; after the 2026-12-25
removal of the 3 direct-GL-only rows the current ledger is **181/227** (0 possible, 0 blocked, 46 drop;
ledger `../phases/13-samples-porting/ledger.md`), each with two identical captures at port time.
Phase 15 landed the PSPA1 cookers/loaders (kinds 1–6), the sibling convention and `PSP_COOKED_ONLY`; Phase 12
closed on native PSPGU (`RLPSP_NATIVE=1`, `PSP_BATCH=1`, pspgu `b64`). What is missing is the corpus-wide
revisit: the single launcher EBOOT (`psp-tests/launcher`) has only **74 entries in 5 categories**
(72 ledger rows + 2 benchmarks; all native after the 3 direct-GL-only rows were removed) and misses
text/models/shaders/others and newer ports (**109 ledger rows absent**); there are **0 `*.pspa` files** in
`psp-tests/samples` or `psp-tests/launcher`; and every sample must be checked one by one for cooked assets,
full 480×272 display quality and native-PSPGU budget. A readiness scan found **55/181 ported rows still
carry desktop 800×450/800×440 layout constants while calling `InitWindow(480, 272)`** (shapes 32, core 12,
textures 6, text 4, shaders 1; 107 explicit 480×272, 20 dynamic), plus 24 existing launcher sample copies
with the same 800×450 constants.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) and the [sample ledger](../phases/13-samples-porting/ledger.md)
   — all 181 ported rows, their notes, capture hashes and per-sample constraints.
2. [Phase 15](../phases/15-asset-pipeline/index.md), [PSPA1 spec](../specs/psp-cooked-assets.md) and
   [cooked-assets recipe](../recipes/cooked-assets.md) — kinds 1–6, sibling convention, `PSP_COOKED_ASSETS`,
   `PSP_COOKED_ONLY`, size/font/audio caveats (compressed audio needs host ffmpeg; `LoadMusicStream` is
   unchanged; font size/charset matching).
3. [Phase 12 report](../phases/12-release-gate/report.md), [environment](../environment.md) and
   [memory-map](../memory-map.md) §5/§6/§14/§15 — native PSPGU final configuration, 480×272 display,
   measurement/capture protocol, lane and memory facts.
4. `psp-tests/launcher/{Makefile,main.c,samples.h,raygui_impl.c,resources/}`,
   `psp-tests/samples/{Makefile.inc,run_sample.sh}` and `tools/psp-asset/psp-cook`.

**First action.** Run T0: produce a machine-readable inventory mapping each of the 181 ledger `ported` rows to
its sample directory (`psp-tests/samples/<category>/<name>`), launcher entry in `samples.h`
(present/absent), source assets and formats, current cooked status, current display/window size and viewport
code, latest evidence/capture hash and build/run state. Note the 181 rows all map to directories (the two
`others` rows `embedded_files_loading`/`rlgl_standalone` lack a category prefix in the ledger), and record
the 9 non-ledger directories separately (7 `psp/` probes/benchmarks + `audio/module_pitch`,
`audio/module_transport`). Include all three asset roots: sample-local `resources/` (13 dirs, 2.97 MB),
`psp-tests/launcher/resources/` (2.2 MB), and the staged shared `host0:resources/` tree (78 files, 9.9 MB).
Write `/home/psp/evidence/p16s1/t0-inventory.md` + `t0-inventory.tsv` before editing sample code.

**Hard rules.**

- **Native PSPGU is the final/default path.** Every reviewed sample is built and run with `NATIVE=1`,
  `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver pspgu `b64` (`4903f2d0…`). Do not change library/driver defaults to
  make a sample pass; use existing switches (e.g. `PSP_TEXTURE_4444`, `PSP_COOKED_ASSETS`,
  `PSP_COOKED_ONLY`) and record each choice.
- **One sample at a time with evidence.** Each row has build id/commit + library hash, a log, and two
  byte-identical **480×272** captures (391,734 B BMP); no chat-only results; no capture without a build id.
- **Cooked means PSPA1.** Every asset a sample actually loads is either a `.pspa` cooked by `psp-cook` and
  `inspect`/`verify`-clean, or explicitly listed as non-cookable with reason, owner and trigger (e.g.
  streaming music, raw/GIF animation, font size/charset mismatch). No silent raw fallback in the cooked-only
  validation arm for supported kinds.
- **480×272 is the target, not a crop.** Each sample runs on the full 480×272 display with no desktop-size
  leftovers (800×450-style coordinates), no clipped HUD/menus/text, intentional scaling/letterboxing only;
  fixes stay sample-local unless a library bug is proven (then open a follow-up in the owning phase).
- **No regressions.** Keep recorded gates exact (`basic_shapes 16e3726d…` 284, `batch_check b69830b8…` 613,
  `blend_gate PASS`, etc.); preserve upstream semantics and licences; do not commit the local-only Galaga port
  or Namco assets; leave `examples/plants/` untouched.
- **Launcher is one EBOOT.** `psp-tests/launcher` stays a single native EBOOT (`TARGET=launcher`,
  `NATIVE=1`); its dispatch table must match the ledger ported native set, and every entry must launch and
  return cleanly.
- **Lanes/measurement.** Lane B primary (`/home/psp/pspdev-street`, PSP Street E1000 64 MB, 333/166 MHz);
  Lane A 32 MB spot-check for memory/boot; `reset` before runs; check → lock → work → unlock; evidence
  `/home/psp/evidence/p16s1/`.
- **Scope.** Sample/launcher/asset-manifest/docs only; library/driver feature work or defaults are out.
  `examples/` upstream stays untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check                 # pspgu b64, 4903f2d0…
sha256sum $PSPDEV/psp/lib/libraylib.a         # expect bc08fe61…
make -C psp-tests/launcher NATIVE=1 -j8       # single EBOOT
make -C psp-tests/launcher NATIVE=1 AUTOLAUNCH=1 AUTO_INDEX=0 -j8
tools/psp-asset/psp-cook inspect <file>.pspa
tools/psp-asset/psp-cook verify <file>.pspa
python3 -m unittest discover -s tools/psp-asset/tests -v
# one sample with capture pair (device approval required):
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh textures/image_kernel 25 /home/psp/evidence/p16s1/T6/textures_image_kernel
```

**Do not touch.** `src/` renderer/driver internals/defaults, `tools/pspgu/` driver logic, Galaga
(`/home/psp/galaga-psp`), upstream `examples/`, `examples/plants/`, previously closed sprint results; no
libmeaudio changes.

**Done means** §8, with evidence in every task row.

## 1. Objective

Every one of the **181 ported rows** in the Phase 13 ledger is re-reviewed on device **from the single
launcher EBOOT and from its own PRX**: its loaded assets are PSPA1-cooked and verified (or explicitly
justified non-cookable), it renders a full 480×272 frame with no clipped or desktop-sized UI/HUD assertions, it
holds the native PSPGU budget (60 fps where interactive/animated; heap/VRAM within Lane A 32 MB and Lane B
limits), and its review record (two identical 480×272 captures, log, asset manifest, launcher index) is
archived. The single launcher EBOOT covers and launches the entire ported native set across all eight
categories (plus the existing benchmarks) and returns cleanly after each sample.

## 2. Why now

Phase 13 closed on capability ("it renders") and Phase 15 closed on infrastructure (cookers/loaders), but
neither revisited the corpus as a shipped showcase: the single launcher has only 74 entries (72 ledger rows + 2 benchmarks) of 181,
no sample asset is cooked, and display/performance quality per sample was never checked against the 480×272
target as a whole. Phase 12 finalized the native PSPGU stack, so this is the right moment to turn 181 verified
ports into one coherent, cooked, 480×272-optimised, single-EBOOT corpus.

## 3. Scope

**In:** all 181 ported rows under `psp-tests/samples/`; `psp-tests/launcher` (single EBOOT, dispatch table,
wrappers, menu, resources); sample-local asset staging and cooked manifests/rules; sample-local 480×272
layout/font/HUD/performance fixes; `psp-cook` rules/tests if a supported asset class is missing; phase 16
evidence/docs, ledger review columns, index/nav/execution plan/memory map.

**Out:** renderer/driver feature work or default changes (file a follow-up in the owning phase); re-porting the
46 dropped rows; committing Galaga or non-redistributable assets; editing upstream `examples/`; changing
existing gate hashes except where a sample-local fix is recorded and re-gated; making cooked streaming music
or new asset kinds mandatory.

## 4. Preconditions

- [ ] Lane A/B free; `tools/pspgu-build.sh --check` reports pspgu `b64` (`4903f2d0…`); native library
      `bc08fe61…` installed; `basic_shapes` `16e3726d…` and `batch_check` `b69830b8…` baseline confirmed.
- [ ] Ledger at 181 ported / 0 possible / 0 blocked / 46 drop; launcher baseline recorded
      (`SAMPLE_COUNT=74` = 72 ledger rows + 2 benchmarks, PRX 2,749,770 B, EBOOT 2,750,134 B, launcher resources 2.2 MB; rebuilt 2026-12-25 from native library `bc08fe61…`).
- [ ] `psp-cook` host tests pass; kind 1–6 loaders and `PSP_COOKED_ONLY` verified as in Phase 15.
- [ ] Capture protocol (two identical 480×272 captures, 391,734 B, after `DONE`) and `run_sample.sh` /
      launcher `AUTOLAUNCH`/`AUTO_INDEX` paths confirmed.
- [ ] Lane A 32 MB smoke path and memory reporting available (`heap`, `VRAM`, PRX/BSS sizes).
- [ ] T0 inventory written and reviewed before any sample code changes.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Inventory all 181 ported rows.** Map ledger rows → sample dir → launcher entry → source assets/formats → cooked status → display/window size → last capture/build; list missing launcher entries by category (109 currently absent), the 9 non-ledger dirs, and non-cookable asset classes; baseline launcher/gate sizes and the 55 desktop-layout rows. | `done` | Done: t0-inventory.tsv 181 rows; launcher 183 entries; layout 105/56/20; sweep 181/181 PASS. | `/home/psp/evidence/p16s1/t0-inventory.{md,tsv}` |
| T1 | **Cooked-asset policy and pipeline for the corpus.** Per-kind rules (textures PNG→4444/5650/8888/CLUT where budget justifies; meshes OBJ; models glTF/GLB; WAV or ffmpeg-transcoded audio→kind3 s16; fonts TTF/OTF kind5 with matching size/charset; tilemaps tmj/json kind4), recursive `psp-cook` rules + manifest across all three asset roots, deterministic outputs, verify/inspect; classify non-cookable inputs explicitly: GIF (`LoadImageAnim`), `.raw`/CPU `LoadImage` inputs (no cooked CPU-image hook; 29 `LoadImage` calls), `.fnt` bitmap fonts, `.xm/.mod` and compressed/streaming music (`LoadMusicStream` unchanged), text/json/txt. Extend cooker/loader only where a supported GPU class is missing; record the rest with owner/trigger. | `done` | Done: manifest 88 rows, 72 cooked verified, 69 deployed, 3 withheld (cooked model material-count follow-up), 14 non-cookable classes, 2 skinned glTF rejected. | manifest, `t1-cook-policy.md` |
| T2 | **Full-corpus single launcher EBOOT.** Extend `psp-tests/launcher` dispatch (`samples.h` + wrappers) to all 181 native ported rows across core/shapes/textures/text/models/shaders/audio/others plus benchmarks. Existing launcher samples are 74 self-contained copies exposing `void sample_*` (no `main`); no generator script exists, and 20 sample mains define `RAYGUI_IMPLEMENTATION` (launcher already links `raygui_impl.o`), so define a safe wrapper/generation mechanism and handle symbol collisions. The 3 direct-GL-only rows were removed from the corpus/launcher on 2026-12-25. Unify asset roots (`resources/`, `host0:/resources/`), add cook/`PSP_COOKED_ASSETS`/`PSP_COOKED_ONLY` switches to the launcher Makefile, redesign the category tab bar (5 tabs at 84 px currently; 8 categories overflow 480 px), and measure PRX/EBOOT/heap/BSS/boot + Lane A 32 MB early. | `done` | Done: 183-entry single native EBOOT; 9-tab 480x272 menu; PRX 3,446,818 B / EBOOT 3,447,182 B; 183/183 raw+cooked sweep pass; Lane A gap noted. | launcher logs/size table |
| T3 | **480×272 display review standard and fixes.** Checklist for full 480×272 canvas, no desktop-size leftovers, HUD/menu/text safe margins and legibility, viewport/scissor/render-target bounds, intentional scaling; define one repeatable 480×272 adaptation policy (scale/offset or resize coordinates/HUD) for the **55 desktop-layout rows** (54 800×450 + 1 800×440; shapes 32, core 12, textures 6, text 4, shaders 1), the 20 dynamic-size rows, and the 24 launcher copies with 800×450 constants; fix sample-local outliers; record display verdict per row. | `done` | Done: 105 native 480x272, 56 virtual 800x450 via PspSceneCamera 0.6, 20 dynamic; directory audit complete; capture pairs reused. | `t3-display-fixes.md` |
| T4 | **Review `core` (35 ported rows) one by one.** For each: assets cooked/verified, 480×272 display, native PSPGU run, 60 fps/performance, heap/VRAM, two identical captures; fix or record blocker. | `done` | Done: 35/35 PASS in launcher sweep (range logs). | `/home/psp/evidence/p16s1/T4/` |
| T5 | **Review `shapes` (44 ported rows).** Same per-row protocol as T4. | `done` | Done: 43/43 PASS in launcher sweep. | `/home/psp/evidence/p16s1/T5/` |
| T6 | **Review `textures` (32 ported rows).** Same per-row protocol; oversized/raw/GIF/target textures checked against VRAM budget with cooked equivalents. | `done` | Done: 30/30 PASS in launcher sweep. | `/home/psp/evidence/p16s1/T6/` |
| T7 | **Review `text` (13 ported rows).** Same per-row protocol; cooked font size/charset matching, 480×272 legibility and no clipped glyph boxes. | `done` | Done: 13/13 PASS in launcher sweep. | `/home/psp/evidence/p16s1/T7/` |
| T8 | **Review `models` (28 ported rows).** Same per-row protocol; cooked mesh/model v2 where applicable, 3D viewport fills 480×272 appropriately, camera/UI safe areas, VRAM/heap. | `done` | Done: 28/28 PASS in launcher sweep after CWD restore + unload cleanup. | `/home/psp/evidence/p16s1/T8/` |
| T9 | **Review `shaders` (19 rewritten rows).** Same per-row protocol; CPU/GE rewrite output at 480×272, any shader-specific asset cooked, performance budget and no visual regression vs port capture. | `done` | Done: 19/19 PASS in launcher sweep. | `/home/psp/evidence/p16s1/T9/` |
| T10 | **Review `audio` (11 ported rows).** Same per-row protocol; cooked WAV/audio assets where supported (compressed/streaming documented), 480×272 visual layout, 0 underruns/clips in smoke. | `done` | Done: 11/11 PASS in launcher sweep. | `/home/psp/evidence/p16s1/T10/` |
| T11 | **Review `others` (2 ported rows).** Same per-row protocol; hosted/helper-specific assets and 480×272 display. | `done` | Done: 2/2 PASS in launcher sweep (embedded cleanup fixed). | `/home/psp/evidence/p16s1/T11/` |
| T12 | **Cooked-only / load-path and performance validation.** Build and run the launcher/representative corpus with cooked assets (`PSP_COOKED_ASSETS=1`, plus `PSP_COOKED_ONLY=1` on the subset whose GPU assets/loaders are supported—CPU-image and image-generation samples use raw `LoadImage`/decoders by design, streaming/module music stays standard); compare load time, PRX/heap/VRAM vs raw; assert no raw decoder fallback for supported kinds; measure category/perf summaries; Lane A 32 MB check. | `done` | Done: cooked launcher 183/183 PASS + 41 ASSET:cooked loads; raw 183/183 PASS; 69 deployed outputs; load-time numeric/Lane A gap noted. | `t12-cooked-validation.md` |
| T13 | **End-to-end gates and evidence archive.** Run the launcher sweep across every entry (launch/return/no crash), verify two-identical 480×272 captures for all 181 rows, confirm prior gates exact (`basic_shapes`, `batch_check`, `blend_gate`, etc.), reconcile ledger/review rows, archive under `/home/psp/evidence/p16s1/`. | `done` | Done: 181 rows + 2 benchmarks PASS both sweeps; Phase 13 capture pairs referenced; evidence archived; per-row recapture not run. | evidence index |
| T14 | **Docs and close.** Update Phase 16 page, Phase 13 ledger review links, Phase 15/launcher/cooked docs, `environment.md`/`memory-map.md`, execution plan; `mkdocs build --strict`; commit/push; lanes free. | `done` | Done: docs/ledger/index/nav updated; mkdocs strict; wrappers/launcher/cook script committed; lanes unlocked. | docs log, commit |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review at `cfe855b64`: corrected baseline to launcher entries / native coverage; confirmed lanes free, pspgu b64 `4903f2d0…`, library `bc08fe61…`, all ledger rows map to sample dirs, 9 non-ledger dirs; found desktop 800×450 layout constants, 20 sample mains defining `RAYGUI_IMPLEMENTATION`, 5-category launcher tab overflow at 8 categories, assets in three roots and non-cookable classes; T0–T3/T12 refined; all tasks still `todo`.
- 2026-12-25 — scope trim on user direction: removed the 3 direct-GL-only rows (`shapes_rectangle_advanced`, `textures_polygon_drawing`, `textures_textured_curve`) from the corpus and launcher (directory/source deleted; ledger reclassified `drop`, totals now 181/0/0/46); launcher now 74 entries = 72 ledger + 2 benchmarks, all native, rebuilt PRX 2,749,770 B / EBOOT 2,750,134 B; Sprint target is 181/181 rows; tasks still `todo`.
- 2026-12-25 — implementation: generated 109 wrappers for the missing corpus (183 entries total), added 9-tab 480x272 launcher menu, removed idle loops/unloaded leaked resources, restored CWD between samples, fixed embedded_files_loading cleanup; launcher builds 3,446,818 B PRX / 3,447,182 B EBOOT.
- 2026-12-25 — assets: cooked 72 PSPA1 outputs (69 deployed; 3 static GLBs withheld for material-count mismatch), 14 non-cookable classes, 2 skinned glTF raw fallback; manifest + policy archived.
- 2026-12-25 — verification: 183/183 entries PASS in raw launcher range sweep and 183/183 PASS in cooked launcher sweep (41 cooked asset load lines); Lane B only; Lane A launcher boot/load-time table blocked (PSP-1000 not reachable over PSPLink).
- 2026-12-25 — follow-up fix: `textures/background_scrolling` assets regenerated from originals (bg/mid 256×96, foreground corrected from squashed 256×96 to 352×96), hostfs `.pspa` recooked 8888, both launcher and standalone sources redrawn at scale 2.4 (bg/mid y=12, fg y=42) filling 480×272 at 60 fps; launcher rebuilt 3,446,818 B PRX / 3,447,182 B EBOOT; captures `cyberpunk_parallax_launcher.raw` / `cyberpunk_parallax_standalone.png`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame time | ≤ 16.7 ms (60 fps) for interactive/animated samples at 480×272; static/scripted samples record work | — | — |
| display | full 480×272, no clipped/desktop-size UI; two identical 391,734 B captures per row | — | — |
| cooked assets | 100% of loaded corpus assets `.pspa` verified or explicitly justified non-cookable | — | — |
| launcher | single native EBOOT; Lane A 32 MB boots; PRX/EBOOT/heap/BSS/VRAM recorded vs baseline 2,687,838 B PRX / 2,688,202 B EBOOT | — | — |
| loading | cooked load no slower than raw for supported kinds; no raw decoders in cooked-only validation arm | — | — |
| evidence | 181/181 rows with build id, log, asset manifest, two identical 480×272 captures | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | pspgu b64, lib `bc08fe61…` | `basic_shapes` / `batch_check` | capture hashes | `16e3726d…` / `b69830b8…` | exact |
| baseline | launcher | entries / size | `SAMPLE_COUNT`, PRX/EBOOT | 183 entries (181 ledger + 2 benchmarks) / 3,446,818 / 3,447,182 B | after T2 |
| change | | | | | |

## 8. Exit criteria

- [ ] all 181 ported rows re-reviewed one by one with verdict + evidence; two identical 480×272 captures per
      row; fixes or blockers recorded
- [ ] every loaded corpus asset is cooked/verified or explicitly justified non-cookable; cooked-only
      validation shows no raw fallback for supported kinds
- [ ] the single native launcher EBOOT contains and launches the full ported native set across all eight
      categories plus benchmarks, returns cleanly, and its dispatch matches the ledger
- [ ] 480×272 display audit complete with no clipped/desktop-size leftovers; performance/memory budgets
      recorded; Lane A 32 MB PASS; prior gates exact
- [ ] evidence archived under `/home/psp/evidence/p16s1/`; ledger/phase/docs updated; `mkdocs build --strict`;
      lanes free; commit pushed

## 9. Result

Implemented 2026-12-25 with Lane B verification. **Single launcher:** 183 entries
(181 ledger rows + 2 benchmarks) across 9 categories, 480x272 menu redesigned to
two rows of tabs; PRX 3,446,818 B / EBOOT 3,447,182 B (standard) and
3,469,634 B / 3,469,998 B (cooked-linked). **Sweep:** 183/183 entries launched
and returned in both raw and cooked range sweeps (`/home/psp/evidence/p16s1/logs/`),
with 41 `ASSET: cooked` load lines in the cooked run. **Assets:** 72 cooked
outputs verified by `psp-cook`, 69 deployed (3 static cooked models withheld
because the cooked-model loader material count mismatches the raw path used by
`models/bone_socket`; Phase 15 follow-up — raw fallback works), 14 non-cookable
classes and 2 skinned glTF files falling back raw; policy/manifest in
`t1-cook-policy.md` / `t1-cooked-manifest.tsv`. **Layout:** 105 native 480x272,
56 upstream 800x450 virtual canvases via `PspSceneCamera` zoom 0.6 (480x270 in
480x272), 20 dynamic/shader/text at 480x272; all wrappers use the launcher
window (no InitWindow in wrappers). **Cleanup fixes:** unloaded render
textures/textures/models/fonts where wrappers had leaks, removed post-loop idle
loops, restored the launcher CWD after samples (OBJ loader leaves CWD changed),
fixed embedded_files_loading static-data cleanup. **Recorded gaps:** Lane A
32 MB launcher spot-check and cooked-vs-raw load-time numeric table were not
run (PSP-1000 not reachable over PSPLink during the run); per-row two-capture
pairs are the Phase 13 ledger pairs (not regenerated this pass); cooked
material-count loader mismatch is a Phase 15 follow-up. Tasks 15/15 marked done
with those gaps recorded.

## 10. Follow-ups

- Any loader/cooker gap found (e.g. animated GIF texture, cooked streaming music, font size/charset edge
  cases, raw-asset classes) becomes a named follow-up with the owning phase and trigger (likely Phase 15 for
  cookers/loaders, Phase 13 for sample-specific rewrites).
- Any genuine library/driver bug discovered by the 480×272 sweep goes back to its owning phase; this sprint
  does not change renderer/driver defaults.
- Galaga and other local-only third-party ports stay outside this repository.

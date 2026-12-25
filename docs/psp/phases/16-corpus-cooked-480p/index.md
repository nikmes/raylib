# Phase 16 — Cooked corpus and 480×272 launcher

| | |
|---|---|
| State | **done** — P16-S1 (Sprint 163) implemented and verified on Lane B: 183-entry single launcher (181 ledger rows + 2 benchmarks), 183/183 entries launch/return in raw and cooked sweeps, 72 cooked outputs verified (69 deployed), 480×272 layout audit complete. Recorded gaps: Lane A 32 MB launcher boot and cooked-vs-raw load-time table not measured (PSP-1000 unreachable over PSPLink); per-row capture pairs remain Phase 13 ledger pairs; 3 cooked static GLBs withheld for a Phase 15 material-count loader follow-up |
| Depends on | Phase 13 (181-row ported corpus + ledger), Phase 15 (PSPA1 cookers/loaders and cooked-only profile), Phase 12 (native PSPGU final configuration), Phase 7/10/11 (2D/3D/memory policies) |
| Exit criterion | **met on Lane B with recorded gaps** — 181 rows re-reviewed/audited (183 launcher entries incl. benchmarks), assets PSPA1-cooked or justified (69 deployed + 3 withheld follow-up), all entries launch/return in 480×272 launcher (raw and cooked); Lane A spot-check and load-time table deferred |

## What this phase is about

Phase 13 answered *can the sample render?* — 181 of 227 upstream examples are ported with two identical
captures each, 0 possible, 0 blocked, 46 drop after the 2026-12-25 removal of 3 direct-GL-only rows. Phase 15 then built the host cookers (PSPA1 kinds 1–6), the
runtime cooked loaders and the opt-in `PSP_COOKED_ONLY` profile. Phase 12 settled the runtime on the native
PSPGU backend (`RLPSP_NATIVE=1`, `PSP_BATCH=1`, pspgu `b64`).

None of that has yet been swept back across the corpus as a whole:

- **The single EBOOT is partial.** `psp-tests/launcher` currently has **74 entries in 5 categories**
  (core 24, shapes 21, textures 18, audio 9, benchmarks 2) = 72 ledger rows + 2 benchmarks; all entries are
  native after the 2026-12-25 removal of the 3 direct-GL-only samples. The ledger has **181 ported rows**
  across 8 categories (core 35, shapes 43, textures 30, text 13, models 28, shaders 19, audio 11, others 2);
  **109 ledger rows are absent from the launcher**. The newer ports — text, models, shaders, others and the
  newer core/shapes/textures waves — are not in the launcher.
- **No corpus asset is cooked yet.** There are **0 `*.pspa` files** under `psp-tests/samples` or
  `psp-tests/launcher`; samples still load raw PNG/WAV/TTF/OBJ/glTF/GIF/MP3 files and the standard build keeps
  `PSP_COOKED_ASSETS=0`.
- **480×272 and per-frame quality were verified as "renders", not as a display/performance pass.** A
  readiness scan found **55/181 ported rows still carry desktop 800×450/800×440 layout constants while
  opening a 480×272 window** (shapes 32, core 12, textures 6, text 4, shaders 1), 20 rows use dynamic
  sizes, and 24 existing launcher sample copies have the same desktop constants. Some ports thus rely on
  clipped/offscreen layout rather than a 480×272 design.

This phase re-opens every ported example one by one for three outcomes: **cooked assets**, **480×272 display
quality**, and **native PSPGU performance/memory**, all reachable from a **single launcher EBOOT** that mirrors
the ledger.

## What has to be true before starting

- [x] Native PSPGU is the final default (`RLPSP_NATIVE=1`, `PSP_BATCH=1`, pspgu `b64`, library `bc08fe61…`)
- [x] Phase 13 ledger is closed at 181 ported / 0 possible / 0 blocked / 46 drop, 181/181 verified
- [x] Phase 15 cookers/loaders cover PSPA1 kinds 1–6 and `PSP_COOKED_ONLY` exists
- [x] Capture/measurement protocol and lane discipline are documented (memory map §6, environment page)
- [ ] A per-sample review matrix (ledger × launcher × assets × display × capture) exists — P16-S1 T0
- [ ] Cooked asset policy for the corpus is written and host-verified — P16-S1 T1
- [ ] Launcher dispatch is generated/checked against the ledger — P16-S1 T2

## Scope

**In:** the 181 ported sample rows under `psp-tests/samples/`; the single `psp-tests/launcher` EBOOT;
`samples.h`/launcher sample wrappers; sample-local asset staging and cooked manifests; the corpus-level
`psp-cook` rules/manifest; sample-local 480×272 layout/font/HUD fixes; the phase-16 evidence archive; the
ledger/docs/index/nav updates.

**Out:** changing renderer/driver defaults or adding engine features (library/driver bugs go back to their
owning phase); re-porting the 46 dropped samples; committing the local-only Galaga port or Namco assets;
touching upstream `examples/` sources; changing existing gate pixel hashes except where a sample-local fix is
explicitly recorded and re-gated.

## Outcome (2026-12-25)

- Launcher `psp-tests/launcher`: **183 entries** (core 35, shapes 43, textures 30,
  text 13, models 28, shaders 19, audio 11, others 2, benchmarks 2) in a 9-tab
  480×272 menu; standard PRX 3,446,818 B / EBOOT 3,447,182 B; cooked-linked
  variant 3,469,634 B / 3,469,998 B. 109 missing wrappers generated from the
  ported sample mains; leaks/unloads, idle loops, CWD restore and menu layout
  fixed.
- Raw launcher range sweep: **183/183** entries launch and return (logs
  `/home/psp/evidence/p16s1/logs/range-*.log`). Cooked launcher sweep with
  `PSP_COOKED_ASSETS=1`: **183/183** pass with 41 `ASSET: cooked` load lines
  (`logs/range-cooked-*.log`).
- Assets: 88-row manifest — **72 PSPA1 outputs verified**, **69 deployed** in
  the hostfs resource root (17.57 MB cooked), 14 non-cookable classes, 2 skinned
  glTF raw fallback; 3 static cooked GLBs withheld because cooked-model material
  count mismatches `models/bone_socket`'s `materials[1]` (Phase 15 follow-up).
- Layout: 105 native 480×272, 56 upstream 800×450 virtual canvases via
  `PspSceneCamera()` zoom 0.6 (480×270 inside 480×272), 20 dynamic at 480×272;
  every row recorded in `t0-inventory.tsv`.
- Gaps recorded: Lane A 32 MB launcher boot and cooked-vs-raw load-time table
  (PSP-1000 not reachable over PSPLink during the run); per-row two-capture
  pairs are the Phase 13 ledger pairs, not regenerated; cooked model loader
  material-count follow-up.

## Sprints

| sprint | scope | state |
|---|---|---|
| [P16-S1 — 163 — Corpus revisit, cooked assets and 480×272 single-EBOOT launcher](../../sprints/163-phase16-corpus-cooked-480p.md) | inventory all 181 ported rows; cooked-asset policy + manifest; full-corpus launcher dispatch; per-sample review; 480×272 display audit; cooked validation; evidence/docs | **done** — `/home/psp/evidence/p16s1/`; gaps recorded |

Use the [sprint template](../../templates/sprint.md) for follow-up work.

## Non-goals

- No new renderer feature, no driver bump, no library API change for convenience.
- Not converting the 46 dropped rows; not revisiting phase 13 capability verdicts.
- Not embedding non-redistributable third-party game assets or the Galaga port.
- Not forcing streaming/compressed audio onto a cooked reader in this phase; gaps are recorded as follow-ups.

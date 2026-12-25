# Phase 16 — Cooked corpus and 480×272 launcher

| | |
|---|---|
| State | **open** — P16-S1 (Sprint 163) written, not started |
| Depends on | Phase 13 (181-row ported corpus + ledger), Phase 15 (PSPA1 cookers/loaders and cooked-only profile), Phase 12 (native PSPGU final configuration), Phase 7/10/11 (2D/3D/memory policies) |
| Exit criterion | every one of the 181 ported sample rows is re-reviewed on device with its required assets PSPA1-cooked (or explicitly justified as non-cookable) and rendering at full 480×272 on the native PSPGU backend; the single native launcher EBOOT contains and launches the full ported native set across all eight categories and returns cleanly after each sample |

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

## Sprints

| sprint | scope | state |
|---|---|---|
| [P16-S1 — 163 — Corpus revisit, cooked assets and 480×272 single-EBOOT launcher](../../sprints/163-phase16-corpus-cooked-480p.md) | inventory all 181 ported rows; cooked-asset policy + manifest; full-corpus launcher dispatch; per-sample review of core/shapes/textures/text/models/shaders/audio/others; 480×272 display fixes; cooked-only/performance validation; gates/evidence/docs | written, not started |

Use the [sprint template](../../templates/sprint.md) for follow-up work.

## Non-goals

- No new renderer feature, no driver bump, no library API change for convenience.
- Not converting the 46 dropped rows; not revisiting phase 13 capability verdicts.
- Not embedding non-redistributable third-party game assets or the Galaga port.
- Not forcing streaming/compressed audio onto a cooked reader in this phase; gaps are recorded as follow-ups.

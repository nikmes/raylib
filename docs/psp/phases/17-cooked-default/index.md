# Phase 17 — Cooked assets by default

| | |
|---|---|
| State | **open** — P17-S1 (Sprint 164) readiness reviewed 2026-12-25 at `8562ee3d6`; ready for implementation, not started. All builds are native PSPGU (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver `b64`) |
| Depends on | Phase 15 (PSPA1 cookers/loaders and feature switches), Phase 16 (cooked corpus/launcher validation), Phase 14 (Galaga local port), Phase 12 (native PSPGU final configuration) |
| Exit criterion | The standard raylib-psp library defaults to `PSP_COOKED_ASSETS=1` with raw fallback intact and all gates exact; the local Galaga port builds and runs cooked-by-default (pre-baked atlas, split `title_shine`, cooked font and 17 sounds, documented raw music streams) with raw-vs-cooked capture parity, 60 fps and recorded memory/load numbers |

## What this phase is about

Phase 15 built PSPA1 cookers/loaders and the transparent `<path>.pspa` sibling hooks, but kept
`PSP_COOKED_ASSETS=0` as the library default because of the host0 `FileExists` probe cost. Phase 16
validated a `PSP_COOKED_ASSETS=1` library and launcher across the 183-entry corpus, while the local
Galaga port (`/home/psp/galaga-psp`) still decodes 27 PNGs, a TTF and 17 WAVs at boot every run.

This phase promotes cooked assets from an opt-in variant to the **default/standard** path in both
layers:

- **Library:** `PSP_COOKED_ASSETS=1` becomes the standard build default (`=0` stays as the explicit
  opt-out); the sibling miss/hit probe cost is measured and optimized only if needed; both lanes'
  libraries are rebuilt and the full gate set re-verified exact.
- **Galaga (local-only):** pre-bake the 512×256 sprite atlas and load it with `LoadTexture`; split
  the 540×36 `title_shine` sheet into two PSPA1-cookable textures; cook the font (size 7, ASCII) and
  17 sounds; document the 6 streaming music tracks as the explicit raw class; add a deterministic
  cook/deploy pipeline and verify raw-vs-cooked capture parity, boot census, load time, RAM/VRAM and
  autoplay stability.

## What has to be true before starting

- [x] PSPA1 kinds 1–6 cookers/loaders and sibling hooks exist (Phase 15)
- [x] Cooked library + launcher sweep validated 183/183 (Phase 16)
- [x] Galaga local baseline builds and captures on Lane B; raw asset census recorded (27 PNG, 17
      WAV, 1 TTF, 6 music; 0 `.pspa`)
- [ ] `PSP_COOKED_ASSETS=1` default build measured for load-time and gates on both lanes — P17-S1 T1
- [ ] Galaga atlas baker, `title_shine` split, font/sound cooks and deploy manifest — P17-S1 T3–T7

## Scope

**In:** `src/Makefile` `PSP_COOKED_ASSETS` default and sibling-probe tuning if measured necessary;
both lanes' library rebuild/install/hashes; launcher and probe re-verification; local Galaga
Renderer/Title/AudioPlayer/Makefile changes, atlas baker, `psp-cook` font/audio/texture siblings,
deploy script and manifest; Phase 17 evidence and docs.

**Out:** non-native GL/pspGL control builds (all builds/compiles/verification are native PSPGU);
PSPA1 format or driver changes (driver stays `b64`); cooked streaming music in
`LoadMusicStream` beyond a recorded decision (follow-up); `PSP_COOKED_ONLY` as the default profile;
committing Galaga code/assets; upstream examples; re-opening Phase 13 verdicts.

## Sprints

| sprint | scope | state |
|---|---|---|
| [P17-S1 — 164 — Cooked assets by default: library default and Galaga cooked adoption](../../sprints/164-phase17-cooked-default.md) | flip `PSP_COOKED_ASSETS` default to 1 + gate/load verification; Galaga cooked-default build, pre-baked atlas, `title_shine` split, font/sound cooks, music policy, deploy manifest, device parity/regression, docs | **open** |

Use the [sprint template](../../templates/sprint.md) for follow-up work.

## Non-goals

- No new PSPA1 kinds or driver bump.
- No GL/pspGL control builds; every build and compile is native PSPGU (`NATIVE=1`, `RLPSP_NATIVE=1`,
  `PSP_BATCH=1`).
- No cooked streaming music reader unless T6 explicitly takes it; 6 music WAVs stay raw and documented.
- Not making `PSP_COOKED_ONLY` the standard build; it stays an explicit profile.
- Not embedding or distributing Galaga/Namco code or assets in this repository.

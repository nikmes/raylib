# Phase 17 — Cooked assets by default

| | |
|---|---|
| State | **done** — P17-S1 (Sprint 164) implemented and verified on Lane B 2026-12-25 (native PSPGU, driver `b64`); Lane A device unreachable (32 MB boot gap recorded) |
| Depends on | Phase 15 (PSPA1 cookers/loaders and feature switches), Phase 16 (cooked corpus/launcher validation), Phase 14 (Galaga local port), Phase 12 (native PSPGU final configuration) |
| Exit criterion | **met on Lane B with recorded gaps** — standard library defaults to `PSP_COOKED_ASSETS=1` (Lane B `55d1ef03…` / Lane A `db1e557a…`, opt-out `=0`), gates exact, probes PASS, launcher 183/183 both arms; Galaga builds/runs cooked-by-default (25 `ASSET: cooked` loads, 6 music raw) with fixed-frame sprite/glow parity 0 diff, 60 fps, 0 audio underruns, load/RAM/VRAM numbers; Lane A boot unreachable |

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
- [x] `PSP_COOKED_ASSETS=1` default build measured for load-time and gates (Lane B; Lane A library
      built/installed, device unreachable) — P17-S1 T1
- [x] Galaga atlas baker, `title_shine` split, font/sound cooks and deploy manifest — P17-S1 T3–T7

## Outcome (2026-12-25)

- **Library:** `src/Makefile` `PSP_COOKED_ASSETS ?= 1` is the standard native default (`=0` opt-out);
  Lane B `55d1ef03…` 3,706,994 B, Lane A `db1e557a…` 3,705,978 B (ME-merged); `basic_shapes
  16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`; 6/6 cooked probes PASS; launcher 183/183
  in both cooked-default (41 `ASSET: cooked`) and `=0` (0) sweeps; final launcher PRX 3,469,866 B /
  EBOOT 3,470,230 B.
- **Galaga (local-only):** pre-baked 512×256 atlas + `atlas_table.h`, split `title_shine` (288×36 +
  252×36), `LoadTexture`-only sprites, 25 cooked outputs (7 textures, 1 font, 17 sounds) verified,
  28 files deployed to hostfs/ms0/Lane A hostfs; boot 25 `ASSET: cooked`, 0 raw decodes, 6 music
  streams raw, root `ms0:`; cooked PRX 3,717,258 B / EBOOT 3,717,626 B (raw control 3,694,210 B).
- **Verification:** fixed-dt stage frame 1200 and glow frame 1186 raw-vs-cooked 0 diff; title 300
  sprites/stars exact, 3,905 glyph px differ per documented FreeType-vs-stb_truetype; 30 s autoplay
  60 fps / 0 underruns; boot load 1924.4 ms vs raw 1740.6 ms (+183.8 ms on ms0), heapFree −20,480 B,
  VRAM unchanged. Glow follow-up fixed the never-rendered `DrawCircleGradient` path with additive
  falloff texture (`rlpsp_light2d` ramp), verified and user-confirmed.
- **Gaps:** Lane A PSP-1000 unreachable over PSPLink (32 MB boot not run); cooked boot load slower on
  ms0; 6 music streams raw; `NOATLAS=1` raw fallback for 22 atlas-class sprites. Evidence
  `/home/psp/evidence/p17s1/`.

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
| [P17-S1 — 164 — Cooked assets by default: library default and Galaga cooked adoption](../../sprints/164-phase17-cooked-default.md) | flip `PSP_COOKED_ASSETS` default to 1 + gate/load verification; Galaga cooked-default build, pre-baked atlas, `title_shine` split, font/sound cooks, music policy, deploy manifest, device parity/regression, glow fix, docs | **done** — `/home/psp/evidence/p17s1/` |

Use the [sprint template](../../templates/sprint.md) for follow-up work.

## Non-goals

- No new PSPA1 kinds or driver bump.
- No GL/pspGL control builds; every build and compile is native PSPGU (`NATIVE=1`, `RLPSP_NATIVE=1`,
  `PSP_BATCH=1`).
- No cooked streaming music reader unless T6 explicitly takes it; 6 music WAVs stay raw and documented.
- Not making `PSP_COOKED_ONLY` the standard build; it stays an explicit profile.
- Not embedding or distributing Galaga/Namco code or assets in this repository.

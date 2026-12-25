# Sprint 164 (P17-S1) — Cooked assets by default: library default and Galaga cooked adoption

| | |
|---|---|
| Roadmap phase | [Phase 17 — Cooked assets by default](../phases/17-cooked-default/index.md) |
| Sprint | P17-S1 |
| Branch / base commit | `master` @ `c54b78dab` (`examples/plants/` committed; `galaga-psp` is local-only, `/home/psp/galaga-psp`); native library `bc08fe61…` (standard, `PSP_COOKED_ASSETS=0`), driver pspgu `b64` content hash `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | one library build per lane (cooked default), one Galaga build per arm (raw vs cooked), launcher sweep build; record `libraylib.a` sha256 and PRX/EBOOT build id with every run |
| Tasks | 0/10 done |
| Status | **Open** — written, not started |

## 0. Handover

**Situation.** The PSPA1 cookers/loaders and the transparent sibling hooks exist (Phase 15), and the
single launcher corpus was validated with a `PSP_COOKED_ASSETS=1` library (Phase 16), but the standard
installed library still defaults to `PSP_COOKED_ASSETS=0` and no third-party game uses cooked assets.
**`/home/psp/galaga-psp` is 100% raw**: 0 `*.pspa` files in `res/` or the hostfs copy, no cooked symbols
in `galaga.elf`, and its boot log shows 27 raw `IMAGE: Data loaded successfully`, 17 raw
`WAVE: Data loaded successfully`, 1 raw `FONT: Data loaded successfully`, 6 music streams and 0
`ASSET: cooked` lines.

This sprint makes cooked assets the **default/standard** path in two layers: (1) the standard raylib-psp
library is built with `PSP_COOKED_ASSETS=1` (raw fallback stays automatic when a sibling is absent, and
`=0` remains an explicit opt-out); (2) Galaga's build, deployment and assets are cooked by default, with
the sprite atlas pre-baked, `title_shine` split to fit the PSPA1 512 limit, the font and 17 sounds
cooked, and the 6 streaming music tracks recorded as the explicit raw class.

**Read before acting**, in this order:

1. [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md), [PSPA1 spec](../specs/psp-cooked-assets.md),
   [cooked-assets recipe](../recipes/cooked-assets.md) — kinds 1–6, sibling convention, the `PSP_COOKED_ASSETS`
   default history (why it was `0`: host0 `FileExists` ~0.26 ms miss / ~0.57 ms hit), font size/charset
   matching, `LoadMusicStream` unchanged.
2. [Phase 16 — Cooked corpus and 480×272 launcher](../phases/16-corpus-cooked-480p/index.md) and
   [Sprint 163](163-phase16-corpus-cooked-480p.md) — 183-entry launcher, 183/183 raw+cooked sweeps,
   cook script `psp-tests/launcher/cook_assets.py`, cooked library `50448eb9…`.
3. [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) and the local port
   `/home/psp/galaga-psp/README.md` — Galaga assets, build switches, baseline capture protocol.
   Galaga is local-only: no Namco assets, EBOOT or port code in this repo.
4. `src/Makefile` (`PSP_COOKED_ASSETS`, `PSP_COOKED_ONLY`), `src/platforms/rlpsp_asset.{c,h}`,
   `src/rtextures.c` (`LoadTexture` hook), `src/rtext.c` (`LoadFontEx` hook), `src/raudio.c`
   (`LoadWave` hook; `LoadMusicStream` has none), `src/platforms/raudio_meaudio.c`
   (`psp_me_music_try_load_file`), `tools/psp-asset/psp-cook`.
5. `/home/psp/galaga-psp/src/infra/raylib_impl/Renderer.cpp` (`loadAllSprites`, `atlasRect`,
   `atlasTex`), `AudioPlayer.cpp` (`soundFiles`, `musicFiles`), `include/infra/PortConfig.hpp`
   (`GALAGA_ASSET_ROOT`, `GALAGA_FONT_SIZE=7`), `src/scene/Title.cpp` (`TITLE_SHINE` frames),
   `include/infra/Resources.hpp` (`ol::Sprite`).

**Readiness facts pinned from the 2026-12-25 audit** (do not rediscover):

- **Galaga assets (88 files, 9.1 MB):** 27 PNGs (`res/graphic`, 112 KB) — 22 pack into the runtime
  512×256 atlas (13 left-region 384×16 sheets: `enemy_1..9`, `enemy_1_hit`, `enemy_3_morphing`,
  `fighter`, `fighter_captured`; 9 right-column symbols/bullets: `enemy_bullet`, `fighter_bullet`,
  `namco`, `stage_symbol_{1,5,10,20,30,50}`) and **5 standalone**: `title.png` (128×61),
  `title_shine.png` (**540×36**), `enemy_beam.png` (138×80), `enemy_explosion.png` (160×32),
  `fighter_explosion.png` (128×32). Boot log: 27 `IMAGE: Data loaded` lines, `ATLAS 512x256 id=8`,
  `SPRITE: 5 textures loaded`, 5 textures uploaded (`128×61, 540×36, 128×32, 160×32, 138×80` at 4444).
- **Cooked hooks do not cover `LoadImage`.** `Renderer::loadAllSprites()` (`Renderer.cpp:105`) calls
  `LoadImage()` + `ImageFormat()` + `blitImage()` to build the atlas on CPU, then
  `LoadTextureFromImage()`. PSPA1 texture payloads are pre-swizzled VRAM data and cannot be blitted
  into a runtime atlas. The atlas must be baked offline and loaded with `LoadTexture`.
- **`title_shine.png` is 540×36 and cannot be cooked as-is.** PSPA1 v1 validator caps textures at
  512×512 POT (`src/platforms/rlpsp_asset.c`, `tools/pspgu/gl_texture.c:1423`); `psp-cook texture`
  emits `WARNING: 540x36 exceeds 512, downsampled to fit` and writes a 512×64 copy. (The driver's
  runtime upload path *does* support >512 via 512-window splitting in `tools/pspgu/gl_draw.c`, but the
  cooked validator does not.) `Title.cpp:82` draws 36×36 frames `titleShineFrame_` 0..14 from one
  540-wide sheet → split into two cookable textures, e.g. 288×36 (frames 0–7) + 252×36 (frames 8–14).
- **Font:** `LoadFontEx("…/PressStart2P.ttf", 7, NULL, 0)`; `psp-cook font --size 7 --charset ascii`
  was tested on 2026-12-25 and produces baseSize 7, 95 glyphs (32–126), 256×128 atlas,
  `verify` clean → matches the hook's `fontSize == baseSize` + coverage check.
- **Audio:** 17 `LoadSound` WAVs (`soundFiles[]`, `res/audio/format44k/`) go through `LoadSound` →
  `LoadWave` → cooked hook; `psp-cook audio` on `fighter_shot.wav` was tested (PCM s16, verify clean).
  **6 music tracks** (`youtube_1k_subs_thanks`, `start_game_music`, `challenge_stage`,
  `challenge_stage_perfect`, `game_over`, `hiscore`, ~4.1 MB) go through `LoadMusicStream` →
  libmeaudio (`psp_me_music_try_load_file`) / CPU stream; `LoadMusicStream` has **no** cooked hook and
  PSPA1 has no streaming reader. Galaga's log shows `path=me_music` then `path=cpu_stream reason=busy`
  for the rest. Keep WAV streaming available; `PSP_COOKED_ONLY` would compile out
  `SUPPORT_FILEFORMAT_WAV` and break the CPU-stream fallback.
- **Standard library is raw-default:** `src/Makefile` has `PSP_COOKED_ASSETS ?= 0`
  (`PSP_COOKED_ONLY ?= 0` sets `PSP_COOKED_ASSETS ?= 1` only inside the profile); installed
  `libraylib.a` `bc08fe61…` has no `PSP_TryLoadCooked*` call sites in `LoadTexture`; `galaga.elf`
  has no cooked symbols. A validated cooked library exists at
  `/home/psp/evidence/p16s1/libraylib-cooked.a` (`50448eb9…`).
- **Cooked-linked PRX size cost:** launcher cooked-linked PRX 3,469,634 B vs standard 3,446,818 B
  (+22,824 B), recorded in Sprint 163.

**First action.** Run T0: record the raw baselines (library hashes, `galaga.prx` size/sha, boot log
asset-load lines, two identical capture hashes on Title and Stage-1 autoplay, current raylib gate
hashes) in `/home/psp/evidence/p17s1/` before touching any build flag or source.

**Hard rules.**

- **Cooked is the default, raw fallback stays.** `PSP_COOKED_ASSETS ?= 1` becomes the standard
  library default; `PSP_COOKED_ASSETS=0` is kept as the opt-out arm. Absent sibling must still fall
  back to the raw loader (no zeroed textures for optional assets).
- **One asset path — no runtime decode for cooked classes.** After T3–T5, Galaga's log must show
  `ASSET: cooked texture`, `ASSET: cooked font`, `ASSET: cooked wave` for every non-music asset and
  **zero** raw `IMAGE:` / `WAVE:` / `FONT:` load lines except the documented music streams.
- **No silent downscale.** `title_shine` must not be cooked through the 512-downsample path; split it
  (T4) and prove the title-screen shine is pixel-identical to the raw arm at fixed frames/seed.
- **Galaga stays outside the repo.** Port code, scripts, `.pspa` and captures live in
  `/home/psp/galaga-psp` and `/home/psp/evidence/p17s1/`; commit only raylib-psp library/docs/launcher
  changes.
- **No regressions.** Re-record and keep the standard gate hashes exact (`basic_shapes 16e3726d…`,
  `batch_check b69830b8…`, `blend_gate PASS`, `scene_3d`, etc.) under the new default library; the
  launcher must still sweep 183/183 in both default (cooked-enabled) and `PSP_COOKED_ASSETS=0` arms.
- **Driver stays `b64` (`4903f2d0…`)** unless a proven defect requires a bump; record if it changes.
- **Lanes/evidence.** Lane B primary (PSP Street, `/home/psp/pspdev-street`), Lane A 32 MB spot-check;
  `reset` before runs; check → lock → work → unlock; evidence `/home/psp/evidence/p17s1/`.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check                    # pspgu b64, 4903f2d0…
sha256sum $PSPDEV/psp/lib/libraylib.a             # baseline bc08fe61…
# cooked-default library (after T1 edits):
make -C src clean && make -C src PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=1 -j8
# opt-out control:
make -C src clean && make -C src PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=0 -j8
# galaga (local-only):
cd /home/psp/galaga-psp
make clean && make NATIVE=1 -j8                   # cooked-default link after T2
FRAMES=600 SEED=1 AUTOPLAY=1 DIAG=0 make clean all -j8
# host cooked asset checks:
cd /home/psp/raylib-psp
tools/psp-asset/psp-cook verify <file>.pspa
tools/psp-asset/psp-cook inspect <file>.pspa
python3 -m unittest discover -s tools/psp-asset/tests -v
```

**Do not touch.** `tools/pspgu/` driver logic, `src/platforms/raudio_meaudio.c` music streaming
semantics (only a cooked reader if T6 explicitly takes that path), upstream `examples/`, the
launcher sample corpus sources, docs for closed sprints (append only).

**Done means** §8 below, with evidence in each task row.

## 1. Objective

The standard raylib-psp library default and the default Galaga build consume PSPA1 cooked assets end
to end: exactly 24 cooked asset loads (1 pre-baked atlas, 4 standalone sprites, 2 split `title_shine`
textures, 1 font, 17 sounds), zero raw decodes for those classes, 6 music streams still raw and
documented, raw-vs-cooked captures identical at fixed frames/seed, 60 fps / 0 audio underruns on
autoplay, and every previously recorded raylib gate hash unchanged under `PSP_COOKED_ASSETS=1` default.

## 2. Why now

Phases 15 and 16 built the cookers, loaders, sibling convention and a validated cooked corpus, yet
the default install is still `PSP_COOKED_ASSETS=0` and the flagship third-party game still decodes
27 PNGs, a TTF and 17 WAVs at boot every run. Turning cooked on by default (with measured load-time
and gate verification) plus cooking Galaga exercises the whole pipeline on a real game and closes the
gap between "cooked assets exist" and "cooked assets are the standard path".

## 3. Scope

**In:** `src/Makefile` `PSP_COOKED_ASSETS` default and cooked hook verification in `LoadTexture`/
`LoadFontEx`/`LoadWave`; rebuilding/installing standard libraries on both lanes and recording hashes;
`psp-tests/launcher` sweep verification under the new default; the local `/home/psp/galaga-psp`
Renderer/AudioPlayer/Title build and asset pipeline (`atlas.png` + `atlas_table.h` baker, `title_shine`
split, `psp-cook` font/audio/texture siblings, cook/deploy script, Makefile `cook` target); evidence
archives and docs for Phase 17, environment, memory map, cooked-assets recipe, execution plan.

**Out:** changing PSPA1 format/kinds or the driver; cooked streaming music in `LoadMusicStream`
(record as non-cookable follow-up unless T6 explicitly takes it); `PSP_COOKED_ONLY` as the default
(keep it an explicit profile); committing Galaga code/assets; changing upstream examples; re-porting
Launcher samples or Phase 13 verdicts.

## 4. Preconditions

- [ ] Lanes free; `tools/pspgu-build.sh --check` reports pspgu `b64` (`4903f2d0…`); baseline standard
      library `bc08fe61…` and gate hashes recorded (`basic_shapes 16e3726d…`, `batch_check b69830b8…`,
      `blend_gate PASS`, launcher 183-entry PRX/EBOOT sizes).
- [ ] `psp-cook` host tests pass; kinds 1–6 loaders and `PSP_COOKED_ASSETS`/`PSP_COOKED_ONLY` verified
      as in Phase 15; `title_shine` 540×36 downscale warning reproduced and recorded.
- [ ] Galaga local baseline builds and runs (`make NATIVE=1`), raw boot log shows 27/17/1 raw loads
      and 0 cooked; two identical capture hashes at `FRAMES=600 SEED=1` stored in `/home/psp/evidence/p17s1/`.
- [ ] Hostfs Galaga asset tree and `ms0:`/`host0:` resolution paths confirmed; `GALAGA_ASSET_ROOT`
      documented for both deployment targets.
- [ ] T0 baseline written before any build flag or source change.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline inventory and raw reference.** Record: standard/cooked library sha256, driver hash, `galaga.prx` size/sha and boot asset-load census (27 `IMAGE:`, 17 `WAVE:`, 1 `FONT:`, 6 music, 0 `ASSET: cooked`), sprite dimension table (22 atlas + 5 standalone, `title_shine` 540×36), raw-vs-raw capture hashes (Title, Stage-1 autoplay, fixed `FRAMES`/`SEED`), raylib gate hashes and launcher PRX/EBOOT baseline in `/home/psp/evidence/p17s1/`. | `todo` | baseline archive complete; `title_shine` downscale warning captured | `/home/psp/evidence/p17s1/t0-baseline.md` |
| T1 | **Make `PSP_COOKED_ASSETS=1` the standard library default.** Change `src/Makefile` default (`PSP_COOKED_ASSETS ?= 1`, `PSP_COOKED_ONLY` profile unaffected, `=0` explicit opt-out), update `environment.md`/mechanism docs and the recorded default decision; rebuild/install the standard library on Lane B and Lane A and record new sha256 + PRX/BSS deltas. Measure the per-directory sibling-probe cost on host0 miss/hit; only if a load path regresses beyond the recorded budget, add a minimal bounded presence pre-check/cache in `pspCookedSiblingPresent` (no raw-path semantic change) and record it. | `todo` | default build has cooked hooks active (`galaga.elf`/probe links `PSP_TryLoadCooked*`); gates exact; load-time table vs `=0`; both lane libs recorded | hash table, load logs, diff |
| T2 | **Galaga cooked-default build.** Make the Galaga Makefile default link the standard cooked-default library (no special variant flag needed; keep an explicit `COOKED=0` control arm). Add a `cook` target/script entry point and make `make`/deploy use cooked siblings by default. Confirm `galaga.elf` contains `PSP_TryLoadCookedTexture`/`PSP_TryLoadCookedWave`/`PSP_TryLoadCookedFont` and boots with the default installed library. | `todo` | `COOKED=0` raw arm vs default cooked arm build; symbol check; boot log path | Makefile diff, symbol/log evidence |
| T3 | **Pre-bake the 512×256 sprite atlas.** Add a host baker (`bake_atlas.py` in galaga-psp) that reproduces the current packing exactly (13 left 384×16 sheets with 8-px setters/gutters, 9 right-column symbols/bullets, same order as `loadAllSprites`) → `res/graphic/atlas.png` (512×256) + generated `atlas_table.h` (`atlasRect`); rewrite `Renderer::loadAllSprites()` to `LoadTexture("…atlas.png")` + `LoadTexture` for the 4 cookable standalone sprites (`title`, `enemy_beam`, `enemy_explosion`, `fighter_explosion`), remove `LoadImage`/`ImageFormat`/`blitImage` and unused `GenImageColor` atlas path; cook atlas + sprites `--format 4444`; keep the runtime atlas pixel parity check. | `todo` | raw-vs-cooked frame hashes identical at fixed `FRAMES`/`SEED`; log shows `ASSET: cooked texture` for atlas + 4 sprites and no `IMAGE:` loads; `psp-cook verify` clean on all outputs | baker script, `atlas_table.h`, capture hashes |
| T4 | **Split and cook `title_shine`.** Split 540×36 into two 36-px frame textures (e.g. 288×36 frames 0–7 = 8 frames, 252×36 frames 8–14 = 7 frames), add sprite entries / mapping (keep `ol::Sprite` semantics or add `TITLE_SHINE_A/B`), update `Title.cpp:82` to select texture by `titleShineFrame_`, cook both `--format 4444`, remove the 512-downscale path. | `todo` | Title-screen capture at fixed frame/seed matches raw arm exactly (shine pixels incl. all 15 frames); log shows 2 cooked shine textures and no 540×36 warning | capture diff, verify outputs |
| T5 | **Cook font and 17 sounds.** Cook `res/font/PressStart2P.ttf` (`--size 7 --charset ascii`, 95 glyphs) and all 17 `res/audio/format44k/*.wav` sound files; deploy siblings beside sources; verify `LoadFontEx` metrics/capture and `LoadSound` playback. Keep `soundFiles[]`/`musicFiles[]` unchanged. | `todo` | log: `ASSET: cooked font` + 17 `ASSET: cooked wave`; font rendering capture identical to raw arm; autoplay audio 0 underruns/clips; `verify` clean on 18 outputs | manifest, logs, capture |
| T6 | **Music non-cookable decision/record.** Six music WAVs stream through `LoadMusicStream`/libmeaudio with no cooked hook. Document them as the explicit non-cookable class (owner Phase 15/9 follow-up trigger: PSPA1 streaming reader in `LoadMusicStream`). Verify the cooked-default library still streams all 6 raw WAVs (ME path + `cpu_stream` busy fallback), and confirm `PSP_COOKED_ONLY` is **not** the Galaga default because it removes `SUPPORT_FILEFORMAT_WAV`. If a minimal cooked stream reader is not warranted, record the negative/decision rather than silently forcing raw. | `todo` | 6 music tracks loaded/played in cooked-default build; boot log shows music paths; policy recorded in docs/recipe | log, decision note |
| T7 | **Cook/deploy pipeline and manifest.** Add a repeatable galaga cook/deploy step that generates/cooks all siblings (`res/graphic/*.png.pspa` incl. `atlas.png.pspa`, `res/font/PressStart2P.ttf.pspa`, `res/audio/format44k/<sound>.wav.pspa`) and copies to the hostfs Galaga tree and the `ms0:/PSP/GAME/GALAGA/res` staging path; produce a manifest (source, output, bytes, sha256, `psp-cook verify` status). Keep raw originals available for `display/fallback` (or document removal). | `todo` | manifest: 24 cooked outputs verify-clean; deploy clean to both paths; rerun is deterministic | manifest, script |
| T8 | **Device verification and regression matrix.** Lane B: raw arm vs cooked-default arm captures identical at fixed frames/seed; boot log census (24 cooked loads, 0 raw IMAGE/FONT/WAVE except 6 music); load-time/RAM/VRAM/PRX diff table; 60 fps stage/title + autoplay smoke with 0 audio underruns; Lane A 32 MB boot if reachable. Raylib: full gate set exact under default cooked library, launcher 183/183 sweep both default and `PSP_COOKED_ASSETS=0`, probes (`cooked_*_probe`, `cooked_profile_probe`) PASS. | `todo` | all checks pass with recorded numbers/hashes; any failure has an owner/trigger | `/home/psp/evidence/p17s1/` logs/captures |
| T9 | **Docs and close.** Update Phase 17 page, `environment.md` (new default library hash and `PSP_COOKED_ASSETS` default), `memory-map.md` §5 + update log, cooked-assets recipe (`PSP_COOKED_ASSETS` default note + `LoadImage`/music caveats), execution plan; `mkdocs build --strict`; commit/push raylib-psp changes; unlock lanes; archive evidence. | `todo` | docs strict; commit pushed; lanes free; evidence index complete | commit, docs log |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| capture parity | raw arm == cooked arm, byte-identical 391,734 B BMP at fixed `FRAMES`/`SEED` | — | — |
| boot asset loads | 24 cooked outputs, 0 raw `IMAGE:`/`FONT:`/`WAVE:` (6 music streams excepted) | — | — |
| frame rate | 60 fps on Galaga title/stage; 0 audio underruns/clips in autoplay smoke | — | — |
| memory | no RAM/VRAM regression vs raw arm; Lane A 32 MB boot | — | — |
| library default | `PSP_COOKED_ASSETS=1` standard; `=0` opt-out builds; gates exact | — | — |
| corpus | launcher 183/183 launch/return in both cooked-default and `=0` arms | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | standard lib `bc08fe61…`, pspgu `b64` | galaga raw | boot asset census | 27 IMAGE, 17 WAVE, 1 FONT, 6 music, 0 cooked | T0 |
| baseline | standard lib `bc08fe61…` | raylib gates | hashes | `16e3726d…` / `b69830b8…` / blend PASS | T0 |
| change | | | | | |

## 8. Exit criteria

- [ ] `PSP_COOKED_ASSETS=1` is the standard library default (opt-out `=0` verified), both lanes'
      installed library hashes recorded, all raylib gates exact and load-time delta measured.
- [ ] Galaga default build links the cooked-default library and boots with 24 `ASSET: cooked` loads
      (1 atlas, 4 standalone sprites, 2 `title_shine` textures, 1 font, 17 sounds), 0 raw decodes for
      those classes, 6 music streams raw/documented.
- [ ] Pre-baked 512×256 atlas and split `title_shine` produce capture hashes identical to the raw arm
      at fixed frames/seed; no 540×36 downscale warning.
- [ ] Cook/deploy pipeline and manifest deterministic; 24 outputs `psp-cook verify` clean; both
      deployment paths updated; `make cook` reproducible.
- [ ] Galaga 60 fps + 0 audio underruns on autoplay; RAM/VRAM/PRX/load-time table recorded; Lane A
      32 MB check done or explicitly recorded unreachable.
- [ ] Launcher 183/183 sweep passes in both cooked-default and `=0` arms; probes PASS; docs updated with
      `mkdocs build --strict`; changes committed/pushed; lanes unlocked; evidence in
      `/home/psp/evidence/p17s1/`.

## 9. Result

_Not implemented yet._

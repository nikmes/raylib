# Sprint 164 (P17-S1) — Cooked assets by default: library default and Galaga cooked adoption

| | |
|---|---|
| Roadmap phase | [Phase 17 — Cooked assets by default](../phases/17-cooked-default/index.md) |
| Sprint | P17-S1 |
| Branch / base commit | `master` @ `785b842d0` (`examples/plants/` committed; `galaga-psp` is local-only, `/home/psp/galaga-psp`); final standard libraries (Lane B `55d1ef03…` 3,706,994 B / Lane A `db1e557a…` 3,705,978 B, `PSP_COOKED_ASSETS=1`), driver pspgu `b64` content hash `4903f2d0…`. **All builds are native PSPGU** (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`) |
| Started / closed | 2026-12-25 (written) / 2026-12-25 (closed) |
| Build number(s) | one library build per lane (cooked default), one Galaga build per arm (raw vs cooked), launcher sweep build; record `libraylib.a` sha256 and PRX/EBOOT build id with every run |
| Tasks | 11/11 done |
| Status | **Done** — implemented and verified on Lane B 2026-12-25; Lane A device unreachable (boot gap recorded); glow follow-up added as T10. All builds native PSPGU |

## 0. Handover

**Situation.** The PSPA1 cookers/loaders and the transparent sibling hooks exist (Phase 15), and the
single launcher corpus was validated with a `PSP_COOKED_ASSETS=1` library (Phase 16), but the standard
installed library still defaults to `PSP_COOKED_ASSETS=0` and no third-party game uses cooked assets.
**`/home/psp/galaga-psp` is 100% raw**: 0 `*.pspa` files in `res/` or the hostfs copy, no cooked symbols
in `galaga.elf`, and its boot log shows 27 raw `IMAGE: Data loaded successfully`, 17 raw
`WAVE: Data loaded successfully`, 1 raw `FONT: Data loaded successfully`, 6 music streams and 0
`ASSET: cooked` lines. On Lane B the raw probe currently selects the old 2011 **ms0** asset tree
(`ms0:/PSP/GAME/GALAGA/res/font/PressStart2P.ttf` exists).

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


**Readiness review (2026-12-25, `8562ee3d6`; evidence `/home/psp/evidence/p17s1/readiness-summary.md`).**
Verified on disk before implementation:

- **Native-only build policy (user direction, 2026-12-25):** every build, compile and verification in
  this sprint — standard library, Galaga, launcher, probes — uses **native PSPGU**
  (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver pspgu `b64` `4903f2d0…`). No GL/pspGL control
  arms (`NATIVE=0`/`RLPSP_NATIVE=0`/`PSP_BATCH=0`) are part of this sprint.
- **Tree/lanes:** both lanes free; pspgu `b64` (`4903f2d0…`); standard libraries Lane B `bc08fe61…`
  (3,704,930 B) / Lane A `1d3e63ca…` (3,703,918 B); `psp-cook` host tests **33 OK**. Per-lane build
  selects the right libmeaudio merge (`PSP_AUDIO_BACKEND ?= meaudio`, `ME_AUDIO_BUILD` switches on
  `street` in `$PSPDEV`; both `psp-release-street` and `psp-release-p1000` archives exist).
  `tools/psp-lane.sh install` copies `src/libraylib.a` into `libraylib.a` and `libraylib_meaudio.a`
  and runs `pspgu-build.sh`; `tools/psp-meaudio-build.sh` builds the merged archive and audits for
  `ma_*`/ME symbols.
- **Atlas dry run:** a host script replicating `loadAllSprites()` packing produced **22 atlas rects**
  (13 left 384×16 sheets at y=0,16,…,192; right column: NAMCO 384,0; FIGHTER_BULLET 448,0;
  ENEMY_BULLET 456,0; STAGE_SYMBOL_1 464,0; _5 480,0; _10 496,0; _20 384,16; _30 408,16; _50 432,16)
  and **5 standalone** (`TITLE`, `TITLE_SHINE`, `FIGHTER_EXPLOSION`, `ENEMY_EXPLOSION`,
  `ENEMY_BEAM`). `psp-cook texture --format 4444` on the 512×256 atlas → `{width:512, height:256,
  tbw:512, format:2, levels:1, payloadBytes:262208}`, `verify` clean.
- **`title_shine` split dry run:** cropping to 288×36 (frames 0–7) and 252×36 (frames 8–14) cooks to
  512×64 (payload 65600) and 256×64 (payload 32784), both `verify` clean. `Title.cpp` draws frames
  `0..14` (`titleShineFrame_ > 14.0f` wraps after frame 14), 36×36 each.
- **Cooked texture POT padding:** cooked non-POT textures report POT dimensions (e.g. title 128×61 →
  128×64) with content top-left; `DrawTexturePro` normalises by the texture dimensions and the code
  already passes the original `srcSize`, so `srcSize/texSize` samples exactly the original
  rows/columns. Still verify on device in T3/T4.
- **Font caveat (changes T5/T8 parity wording):** PSPA1 spec §6 states FreeType rasterisation is
  **not bit-identical** to raylib's stb_truetype; cooked-font captures are recorded rather than
  compared pixel-for-pixel. `PressStart2P.ttf` cooked at size 7 ASCII matches the loader's 95-glyph
  32–126 coverage check (`pspFontCovers`), and its 256×128 atlas / advance 7 matches the runtime log.
  Raw-vs-cooked frame diffs therefore must be confined to glyph pixels; sprite/non-text regions must
  be exact.
- **Audio census:** `format44k/` has 23 WAVs = 17 `soundFiles[]` + 6 `musicFiles[]`, all 44.1 kHz /
  16-bit / mono. Longest sound is `formation_scaled.wav` **8.06 s** (<10 s `psp-cook audio` budget);
  music durations 6.07–14.46 s (`hiscore.wav` 14.46 s), not cooked. `LoadSound` calls `LoadWave`
  (hooked).
- **Asset-root trap (new requirement for T2/T7/T8):** `galagaAssetRoot()` probes
  `ms0:/PSP/GAME/GALAGA/res/font/PressStart2P.ttf` and prefers **ms0** when that raw file exists.
  Lane B's stick has an old 2011 `ms0:/PSP/GAME/GALAGA` tree with raw `PressStart2P.ttf`, so the game
  currently resolves assets from **ms0**, not `host0:/galaga/` — deploying `.pspa` only to hostfs
  would leave the device on raw assets. Deploy siblings to **both** `ms0:/PSP/GAME/GALAGA/res` and
  the hostfs `galaga/res` (and Lane A if reachable); if raw originals are ever removed, extend the
  probe to accept `PressStart2P.ttf.pspa` too. Log the chosen root at boot. (`pspsh` has `cp`/`mkdir`
  fileio commands; a quick `-e "cp …"` test returned `Usage: source destination`, so T7 must confirm
  the working copy syntax or use the stick/USB path rather than assuming.)
- **Existing raw baseline:** `galaga.prx` 3,692,554 B / `galaga.elf` 7,464,388 B (2026-12-25 21:15),
  `rebuild-smoke.log` shows 27 `IMAGE:`, 17 `WAVE:`, 1 `FONT:`, 5 `STREAM:` lines (6 music) and 0
  `ASSET:` lines; hostfs `galaga/res` matches `galaga-psp/res` (27 PNG, 23 WAV, raw TTF). Captures
  still to record in T0.
- **`NOATLAS=1` arm must keep working:** with pre-baking, the switch should load the 22 atlas-class
  sprites individually via cooked `LoadTexture` (27 standalone textures) instead of using the baked
  atlas.
- **Docs that currently pin the old default `0` and must be updated in T1/T9:** `environment.md`
  (~lines 203–206), `memory-map.md` (§5/§15.1/roadmap), `recipes/cooked-assets.md` ("default stays
  `PSP_COOKED_ASSETS=0`").
- **Planned change:** T1 sets the cooked default (native only); T2 adds root logging; T3/T4
  bake/cook; T5 records font rasteriser divergence; T7 handles ms0 + hostfs deployment; T8 verifies
  on native PSPGU. No blocker left — sprint is ready for implementation.

**First action.** Run T0: record the raw baselines (library hashes, `galaga.prx` size/sha, boot log
asset-load lines, two identical capture hashes on Title and Stage-1 autoplay, current raylib gate
hashes) in `/home/psp/evidence/p17s1/` before touching any build flag or source.

**Hard rules.**

- **Native PSPGU only.** Every build, compile and verification in this sprint uses native PSPGU
  (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver pspgu `b64`). No GL/pspGL control arms
  (`NATIVE=0`/`RLPSP_NATIVE=0`/`PSP_BATCH=0`) are used.
- **Cooked is the default, raw fallback stays.** `PSP_COOKED_ASSETS ?= 1` becomes the standard
  library default; `PSP_COOKED_ASSETS=0` is kept as the opt-out arm. Absent sibling must still fall
  back to the raw loader (no zeroed textures for optional assets).
- **One asset path — no runtime decode for cooked classes.** After T3–T5, Galaga's log must show
  `ASSET: cooked texture`, `ASSET: cooked font`, `ASSET: cooked wave` for every non-music asset and
  **zero** raw `IMAGE:` / `WAVE:` / `FONT:` load lines except the documented music streams.
- **No silent downscale.** `title_shine` must not be cooked through the 512-downsample path; split it
  (T4) and prove the title-screen shine/title sprite regions are pixel-identical to the raw arm at
  fixed frames/seed (text glyph pixels are covered by the font-rasteriser rule in T5/T8).
- **Resolve the real asset root on device.** Galaga currently prefers the old raw `ms0:` tree because
  `galagaAssetRoot()` probes the raw TTF. Deploy cooked siblings to both `ms0:` and hostfs, log the
  chosen root at boot, and never accept a host0-only test as proof for the ms0 deployment path.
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
to end: exactly 25 cooked asset loads (1 pre-baked atlas, 4 standalone sprites, 2 split `title_shine`
textures, 1 font, 17 sounds), zero raw decodes for those classes, 6 music streams still raw and
documented, sprite/non-text regions of raw-vs-cooked captures identical at fixed frames/seed (font glyph
pixels recorded as the documented FreeType-vs-stb_truetype divergence), 60 fps / 0 audio underruns on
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

- [x] Lanes free; `tools/pspgu-build.sh --check` reports pspgu `b64` (`4903f2d0…`); baseline standard
      libraries recorded (Lane B `bc08fe61…` 3,704,930 B / Lane A `1d3e63ca…` 3,703,918 B) and gate
      hashes recorded (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`, launcher
      183-entry PRX/EBOOT sizes) — readiness 2026-12-25.
- [x] `psp-cook` host tests pass (33 OK); kinds 1–6 loaders and `PSP_COOKED_ASSETS`/`PSP_COOKED_ONLY`
      verified as in Phase 15; `title_shine` 540×36 downscale warning reproduced; atlas and split
      dry-run outputs `verify`-clean.
- [x] Galaga local baseline recorded (`galaga-baseline-raw-20261225.prx`, 27/17/1 raw loads, 0 cooked,
      `rebuild-smoke.log`); deterministic pair captures recorded on the new raw arm (`FIXED_DT=1`).
- [x] Hostfs Galaga asset tree and `ms0:`/`host0:` resolution confirmed — Lane B ms0 holds an old raw
      2011 GALAGA tree with raw TTF, so `galagaAssetRoot()` currently prefers ms0; T7 must deploy
      cooked siblings to both ms0 and hostfs (or extend the probe) and log the chosen root.
- [x] T0 baseline written before any build flag or source change (`t0-baseline.md`).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline inventory and raw reference.** Record: standard/cooked library sha256, driver hash, `galaga.prx` size/sha and boot asset-load census (27 `IMAGE:`, 17 `WAVE:`, 1 `FONT:`, 6 music, 0 `ASSET: cooked`), sprite dimension table (22 atlas + 5 standalone, `title_shine` 540×36), raw-vs-raw capture hashes (Title, Stage-1 autoplay, fixed `FRAMES`/`SEED`), raylib gate hashes and launcher PRX/EBOOT baseline in `/home/psp/evidence/p17s1/`. | `done` | baseline archived: raw libs `bc08fe61…`/`1d3e63ca…`; pre-change `galaga.prx` 3,692,554 B sha `d843da7e…`; raw boot 27 IMAGE/17 WAVE/1 FONT/6 music/0 cooked; new raw arm deterministic (`FIXED_DT=1`); `title_shine` downscale warning captured | `/home/psp/evidence/p17s1/t0-baseline.md` |
| T1 | **Make `PSP_COOKED_ASSETS=1` the standard native library default.** Change `src/Makefile` default (`PSP_COOKED_ASSETS ?= 1`, `PSP_COOKED_ONLY` profile unaffected, `=0` explicit opt-out). Build each lane's standard library **native PSPGU** with the libmeaudio merge (`PSP_AUDIO_BACKEND=meaudio`, per-lane `ME_AUDIO_BUILD`; audit no `ma_*`, ME symbols present); install/record Lane B and Lane A sha256 + text/data/BSS/PRX deltas. Measure sibling-probe cost (host0 miss/hit; note Galaga's ms0 path) and add a minimal bounded presence pre-check/cache in `pspCookedSiblingPresent` only if a load path regresses. Update docs that pin default `0`: `environment.md`, `memory-map.md`, `recipes/cooked-assets.md`, execution plan. | `done` | Lane B `55d1ef03…` 3,706,994 B / Lane A `db1e557a…` 3,705,978 B (text 1,794,736 / data 103,522 / bss 4,909,444; raw text 1,792,984); ME merged, no `ma_*`; `PSP_COOKED_ASSETS=0` opt-out raw launcher sweep 183/183 (0 cooked) and prior Phase 15/16 raw gates/probes unchanged; `cooked_loader_probe` default updated to 1; no cache needed | `/home/psp/evidence/p17s1/build-lib{b,a}.log`, `libraylib-cooked-lane*.a`, `readiness-summary.md` |
| T2 | **Galaga cooked-default build and asset-root visibility.** Make the Galaga Makefile (`NATIVE=1` default) link the standard native cooked-default library (no special variant flag; keep an explicit `COOKED=0` raw control arm). Add a `cook` target/script entry point and make deploy use cooked siblings by default. Log the chosen asset root at boot (`GALAGA files root=…`) so ms0 vs host0 is unambiguous; confirm `galaga.elf` contains `PSP_TryLoadCookedTexture`/`PSP_TryLoadCookedWave`/`PSP_TryLoadCookedFont` and boots with the default installed library. | `done` | `COOKED=0` raw arm 3,694,210 B vs cooked 3,717,258 B; 5 `PSP_TryLoadCooked*` symbol references; boot log `GALAGA files root=ms0:/PSP/GAME/GALAGA/`; `make cook` target added | `galaga-psp/Makefile`, `build-galaga-*.log`, `galaga-cooked-final.prx` |
| T3 | **Pre-bake the 512×256 sprite atlas.** Add a host baker (`bake_atlas.py` in galaga-psp) reproducing the current packing exactly (verified dry run: 22 rects — 13 left 384×16 sheets at y=0,16,…,192; right column NAMCO 384,0, FIGHTER_BULLET 448,0, ENEMY_BULLET 456,0, STAGE_SYMBOL_1 464,0, _5 480,0, _10 496,0, _20 384,16, _30 408,16, _50 432,16) → `res/graphic/atlas.png` (512×256, `--format 4444` → 262208-byte payload, verify clean) + generated `atlas_table.h` (`atlasRect`); rewrite `Renderer::loadAllSprites()` to `LoadTexture("…atlas.png")` + `LoadTexture` for the 4 cookable standalone sprites (`title`, `enemy_beam`, `enemy_explosion`, `fighter_explosion`), remove `LoadImage`/`ImageFormat`/`blitImage` and runtime atlas generation. Preserve `NOATLAS=1`: it loads all 28 sprites individually; the 6 standalone sprites are cooked, the 22 atlas-class sprites fall back to raw PNGs (no individual `.pspa` cooked). Cooked non-POT sprites are POT-padded top-left (title 128×61 → 128×64) and `DrawTexturePro` normalises by `tex.width/height` with the original `srcSize`. | `done` | `bake_atlas.py` emitted 22 rects + `atlas_table.h`; `psp-cook verify` clean; cooked frame vs raw frame at fixed `FIXED_DT=1`/`SEED=1` frame 1200: **0 diff pixels**; boot log 7 cooked textures, 0 `IMAGE:` loads; `NOATLAS=1` builds/runs (`SPRITE: 28 textures loaded`, 60 fps hold) | `bake_atlas.py`, `atlas_table.h`, `fix-raw_fix.raw`/`fix-cooked_fix.raw` |
| T4 | **Split and cook `title_shine`.** Split 540×36 into two 36-px frame textures: **288×36** (frames 0–7) and **252×36** (frames 8–14; `Title.cpp` wraps at `>14.0f`, so frame 14 is drawn), add sprite entries/mapping (`TITLE_SHINE_A/B` or equivalent), update `Title.cpp:82` to select texture by `titleShineFrame_`; dry run cooks to 512×64 / 256×64 (`verify` clean), both `--format 4444`; remove the 512-downscale path. | `done` | `title_shine_a/b.png` baked and cooked (512×64/256×64 verify clean); title frame 300 fixed-dt: logo/shine/stars identical; only glyph rows differ; no 540×36 downscale warning | `bake_atlas.py` output, `raw_title_fix.raw`/`cooked_title_fix.raw` |
| T5 | **Cook font and 17 sounds.** Cook `res/font/PressStart2P.ttf` (`--size 7 --charset ascii`, tested: baseSize 7, 95 glyphs 32–126, 256×128 atlas, advance 7, verify clean) and all 17 `res/audio/format44k/*.wav` sounds (all 44.1 kHz/16-bit/mono; longest `formation_scaled.wav` 8.06 s, under the 10 s warning threshold); deploy siblings beside sources; verify `LoadFontEx` coverage check and `LoadSound` playback. Keep `soundFiles[]`/`musicFiles[]` unchanged. Font capture policy: FreeType is documented as **not** bit-identical to stb_truetype — record cooked font capture and glyph diff count/bbox against raw, assert layout metrics (glyph count 95, advance 7, atlas 256×128) and visual legibility; do not require byte-identical glyph pixels. | `done` | boot log `ASSET: cooked font` + 17 `ASSET: cooked wave`; font metrics 95 glyphs/advance 7/256×128; title fixed-dt diff 3,905 px confined to text rows (HUD/title credits/start text), layout identical; autoplay 30 s 0 underruns/clips; 18 outputs verify-clean | `cook-manifest.tsv`, `boot-cooked.log`, `raw_title_fix.raw`/`cooked_title_fix.raw` |
| T6 | **Music non-cookable decision/record.** Six music WAVs (6.07–14.46 s; `hiscore.wav` 14.46 s) stream through `LoadMusicStream`/libmeaudio with no cooked hook. Document them as the explicit non-cookable class (owner Phase 15/9 follow-up trigger: PSPA1 streaming reader in `LoadMusicStream`). Verify the cooked-default library still streams all 6 raw WAVs (ME path + `cpu_stream` busy fallback) and keep raw WAVs deployed. Confirm `PSP_COOKED_ONLY` is **not** the Galaga default because it removes `SUPPORT_FILEFORMAT_WAV`. If a minimal cooked stream reader is not warranted, record the negative/decision rather than silently forcing raw. | `done` | boot log `AUDIO: 17 sounds + 6 tracks`, `path=me_music` + 5 `path=cpu_stream reason=busy`; 6 music WAVs kept raw; `PSP_COOKED_ONLY` not used; policy recorded in README/recipe | `boot-cooked.log`, `galaga-psp/README.md` |
| T7 | **Cook/deploy pipeline and manifest (ms0 + hostfs).** Add a repeatable galaga cook/deploy step generating/cooking all siblings (atlas + 4 standalone sprites + 2 `title_shine` parts + font + 17 sounds = **25 outputs**; `res/graphic/*.png.pspa` incl. `atlas.png.pspa`, `res/font/PressStart2P.ttf.pspa`, `res/audio/format44k/<sound>.wav.pspa`) and deploying to **both** the old ms0 tree and hostfs `/home/psp/psp-lanes/street/galaga/res` (Lane A hostfs also updated). `pspsh -e "cp"` works per file (needs ~25 s timeout for large files / one persistent session; a flood of queued commands can hang the shell). Keep raw originals for fallback/probe; if raw TTF is removed, extend `galagaAssetRoot()` to accept `PressStart2P.ttf.pspa`. Update `README.md` install/stick instructions. Produce manifest (source, output, bytes, sha256, `verify` status); rerun deterministic. | `done` | manifest 25/25 cooked+verified (7 textures, 1 font, 17 audio); deploy 28 files (25 `.pspa` + atlas/shine raw PNGs) to hostfs + ms0 + Lane A hostfs; deterministic; `deploy_assets.sh` handles ms0 sequentially | `cook-manifest.tsv`, `bake_atlas.py`, `cook_assets.py`, `deploy_assets.sh`, `deploy` logs |
| T8 | **Device verification and regression matrix (native PSPGU).** Lane B: raw arm vs cooked-default arm at fixed `FIXED_DT=1`/`SEED=1` — stage frame 1200 0 diff; glow frame 1186 0 diff; title frame 300 sprites/stars exact, 3,905 glyph px differ in text rows (FreeType-vs-stb_truetype per spec); boot census 25 cooked (7 textures + 1 font + 17 waves), 0 raw IMAGE/FONT/WAVE except 6 music; root `ms0:`; load-time/RAM/VRAM/PRX table; 30 s autoplay 60 fps, work 1.5–3.0 ms, `underruns=0 clips=0`; NOATLAS=1 runs; Lane A 32 MB boot **not run** (PSP-1000 PSPLink unreachable, rc=124). Raylib native: `basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, `blend_gate PASS`; probes 6/6 PASS; launcher cooked-default 183/183 (41 `ASSET: cooked`), `PSP_COOKED_ASSETS=0` 183/183 (0 cooked). | `done` | all Lane B checks pass with recorded numbers/hashes; Lane A unreachable recorded as gap | `/home/psp/evidence/p17s1/` (`fix-*`, `glow2-*`, `raw_title_fix*`, `boot-*`, `perf-cooked-30s.log`, `gate-*`, `probe-*`, `range-*`) |
| T9 | **Docs and close.** Update Phase 17 page, `environment.md` (new default library hashes and `PSP_COOKED_ASSETS` default), `memory-map.md` §5/§15.1 + update log, cooked-assets recipe (replace "default stays `PSP_COOKED_ASSETS=0`" + `LoadImage`/music caveats), execution plan; `mkdocs build --strict`; commit/push raylib-psp changes; unlock lanes; archive evidence. | `done` | docs strict; commit pushed; lanes free; evidence index complete | commit, `mkdocs build --strict` |
| T10 | **Follow-up from live verification: hit-glow rendering.** User reported the enemy hit glow never rendered. Replaced `Renderer::drawGlow`'s untextured `DrawCircleGradient` (did not draw through the native batch) with a 64×64 radial falloff texture (same ramp as `rlpsp_light2d`) drawn additively via `DrawTexturePro`; unload on teardown. Applies to enemy/bullet/hit lights (`Enemy::explode` 0.20 s light). | `done` | frame 1186 (2 frames after a hit) raw vs cooked: **0 diff**, nonblack 8,712 (was 3,058 before fix), bright pixels 3,972 (was 3,046); user confirmed glow visible; 30 s autoplay unaffected (0 underruns) | `glow2-*` captures, `Renderer.cpp` |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review at `8562ee3d6`: native-only build policy pinned (all builds/compiles/verification native PSPGU `NATIVE=1`/`RLPSP_NATIVE=1`/`PSP_BATCH=1`, no GL/pspGL arms); lanes free, pspgu `b64` `4903f2d0…`, standard libs Lane B `bc08fe61…` / Lane A `1d3e63ca…`, `psp-cook` host tests 33 OK; verified dry-run atlas bake (22 rects, 512×256 4444 payload 262208) and `title_shine` split (288×36→512×64, 252×36→256×64, verify clean); pinned font FreeType-vs-stb_truetype recording rule, 17-sound durations (max 8.06 s <10 s) and 6 music durations; found two implementation traps added to T2/T7/T8: Lane B `galagaAssetRoot()` currently selects old raw ms0 tree because ms0 has `PressStart2P.ttf` — deploy to ms0 + hostfs and log root; preserved `NOATLAS=1`; T1–T9 refined; evidence `/home/psp/evidence/p17s1/readiness-summary.md`; all tasks still `todo`.
- 2026-12-25 — implementation: `PSP_COOKED_ASSETS ?= 1` default, Lane B `55d1ef03…` / Lane A `db1e557a…` installed (ME-merged, native), `cooked_loader_probe` default 1; galaga atlas baker + split shine + LoadTexture rewrite, `cook`/deploy scripts (25 outputs, 28 files hostfs/ms0/Lane A hostfs), root log; boot 25 cooked / 0 raw / 6 music; fixed-dt parity stage/glow 0 diff, title glyph-only diff; 30 s autoplay 60 fps 0/0; gates exact, 6 probes PASS, launcher 183/183 both arms; Lane A device unreachable; T10 glow fix (additive falloff texture) verified frame 1186 0 diff and user-confirmed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| capture parity | sprite/non-text regions exact at fixed `FIXED_DT=1`/`SEED=1`; text glyph diff confined to documented font-rasteriser divergence (recorded, not byte-compared) | stage 1200: 0 diff; glow 1186: 0 diff; title 300: 3,905 glyph px only (sprites/stars exact) | P17-S1 |
| boot asset loads | 25 cooked outputs, 0 raw `IMAGE:`/`FONT:`/`WAVE:` (6 music streams excepted) | 25 `ASSET: cooked`, 0 raw decodes, 6 raw music | P17-S1 |
| frame rate | 60 fps on Galaga title/stage; 0 audio underruns/clips in autoplay smoke | 30 s autoplay: DONE frames=1797 fps=60.0, work 1.5–3.0 ms, blocks=2628 underruns=0 clips=0 | P17-S1 |
| memory | no RAM/VRAM regression vs raw arm; Lane A 32 MB boot | cooked PRX +23,048 B; heapFree −20,480 B; VRAM 1,786,368/310,784 same; boot load_ms 1924.4 vs 1740.6 (+183.8 ms, ms0); Lane A boot not run (unreachable) | P17-S1 |
| library default | `PSP_COOKED_ASSETS=1` standard; `=0` opt-out builds; gates exact | Lane B `55d1ef03…` / Lane A `db1e557a…`; gates exact `16e3726d…`, `b69830b8…`, blend PASS; probes PASS; launcher 183/183 both arms | P17-S1 |
| corpus | launcher 183/183 launch/return in both cooked-default and `=0` arms | cooked-default 183/183 (41 ASSET:cooked), `=0` 183/183 (0) | P17-S1 |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | standard lib `bc08fe61…`, pspgu `b64` | galaga raw | boot asset census | 27 IMAGE, 17 WAVE, 1 FONT, 6 music, 0 cooked | T0 |
| baseline | standard lib `bc08fe61…` | raylib gates | hashes | `16e3726d…` / `b69830b8…` / blend PASS | T0 |
| baseline | pilot raw arm, `FIXED_DT=1` | stage frame 1200 | nonblack / capture hash | 2,897 px; `cap12-raw_stage12.raw` | fixed-dt deterministic |
| change | cooked lib `55d1ef03…` + Galaga cooked PRX | stage frame 1200 | raw-vs-cooked diff | **0 px** | `fix-raw_fix.raw` / `fix-cooked_fix.raw` |
| change | cooked lib `55d1ef03…` + Galaga cooked PRX | glow frame 1186 | raw-vs-cooked diff | **0 px**; nonblack 8,712 (pre-fix 3,058) | `glow2-*` |
| change | cooked lib `55d1ef03…` + Galaga cooked PRX | title frame 300 | raw-vs-cooked diff | 3,905 px, text rows only; logo/shine/stars exact | `raw_title_fix*` / `cooked_title_fix*` |
| change | Galaga raw vs cooked | boot census | cooked loads / raw decodes | 25 cooked / 0 raw (6 music raw) | `boot-*.log` |
| change | Galaga raw vs cooked | boot load/PRX/heap/VRAM | raw → cooked | 1740.6→1924.4 ms; 3,694,210→3,717,258 B; 38,272,000→38,251,520 B; 1,786,368/310,784 both | ms0; single-run load timing |
| change | Galaga cooked, 30 s autoplay | `START_SCENE=2 AUTOPLAY=1` | fps/work/audio | 60.0 fps; work 1.5–3.0 ms; underruns=0 clips=0 | `perf-cooked-30s.log` |
| change | Lane B native default | gates | hashes | `16e3726d…` / `b69830b8…` / blend PASS | `gate-*.log`, `p17_*.raw` |
| change | Lane B native default | launcher sweeps | returns | cooked-default 183/183 (41 cooked); `=0` 183/183 | `range-*.log` |
| change | Lane B native default | cooked probes | PASS | asset/loader/media/tilemap/model/profile 6/6 PASS | `probe-*.log` |

## 8. Exit criteria

- [x] `PSP_COOKED_ASSETS=1` is the standard native library default (opt-out `=0` verified), both
      lanes' installed library hashes recorded (ME-merged, native), all raylib gates exact and
      load-time delta measured; all builds in the sprint are native PSPGU.
- [x] Galaga default build links the cooked-default library and boots with 25 `ASSET: cooked` loads
      (1 atlas, 4 standalone sprites, 2 `title_shine` textures, 1 font, 17 sounds), 0 raw decodes for
      those classes, 6 music streams raw/documented, chosen asset root logged (ms0 + hostfs deployed).
- [x] Pre-baked 512×256 atlas and split `title_shine` produce identical sprite/non-text regions vs
      the raw arm at fixed frames/seed; text glyph differences recorded (FreeType vs stb_truetype);
      no 540×36 downscale warning; `NOATLAS=1` still builds/runs.
- [x] Cook/deploy pipeline and manifest deterministic; 25 outputs `psp-cook verify` clean; both
      deployment paths updated; `make cook` reproducible.
- [x] Galaga 60 fps + 0 audio underruns on autoplay; RAM/VRAM/PRX/load-time table recorded; Lane A
      32 MB check done or explicitly recorded unreachable.
- [x] Launcher 183/183 sweep passes in both cooked-default and `=0` arms; probes PASS; docs updated with
      `mkdocs build --strict`; changes committed/pushed; lanes unlocked; evidence in
      `/home/psp/evidence/p17s1/`.

## 9. Result

Implemented 2026-12-25 on Lane B (PSP Street, native PSPGU, driver `b64` `4903f2d0…`).

- **Library default:** `src/Makefile` `PSP_COOKED_ASSETS ?= 1` (opt-out `=0`). Both lanes rebuilt
  native + ME-merged: Lane B `55d1ef03…` 3,706,994 B, Lane A `db1e557a…` 3,705,978 B (text 1,794,736 /
  data 103,522 / bss 4,909,444; raw text 1,792,984). Raw archives kept in
  `/home/psp/evidence/p17s1/libraylib-raw-lane{a,b}.a`. `cooked_loader_probe` Makefile default
  updated to 1. All raylib gates exact (`basic_shapes 16e3726d…`, `batch_check b69830b8…`,
  `blend_gate PASS`), probes 6/6 PASS, launcher sweeps 183/183 in both cooked-default (41
  `ASSET: cooked`) and `=0` (0) arms; final launcher PRX 3,469,866 B / EBOOT 3,470,230 B.
- **Galaga:** baked `atlas.png` (512×256 4444) + `atlas_table.h` (22 rects), split `title_shine` into
  `title_shine_a.png` (288×36) / `title_shine_b.png` (252×36), `LoadTexture`-only sprite loading,
  `make cook` + `tools/deploy_assets.sh`; 25/25 outputs verify-clean, 28 files deployed to hostfs,
  ms0 and Lane A hostfs; root log `GALAGA files root=ms0:/PSP/GAME/GALAGA/`; boot census 25
  `ASSET: cooked` loads (7 textures, 1 font, 17 sounds), 0 raw decodes, 6 music streams raw; final
  cooked PRX 3,717,258 B / EBOOT 3,717,626 B (raw control 3,694,210 B).
- **Parity/perf:** fixed `FIXED_DT=1`/`SEED=1` captures: stage frame 1200 **0 diff**, glow frame 1186
  **0 diff**; title frame 300 sprites/stars exact with 3,905 glyph pixels differing in text rows
  (documented FreeType-vs-stb_truetype divergence, metrics 95 glyphs/advance 7/256×128). 30 s
  autoplay: 60.0 fps, work 1.5–3.0 ms, audio `underruns=0 clips=0`. Boot on ms0: 1924.4 ms vs raw
  1740.6 ms (+183.8 ms, larger cooked reads); heapFree 38,251,520 vs 38,272,000 (−20,480 B); VRAM
  1,786,368/310,784 unchanged. `NOATLAS=1` builds/runs (28 textures; 6 standalone cooked + 22 raw
  fallback).
- **Glow follow-up (T10):** user reported enemy hit glow never rendered; replaced `drawGlow`'s
  untextured additive `DrawCircleGradient` with a 64×64 radial falloff texture (same ramp as
  `rlpsp_light2d`) drawn additively via `DrawTexturePro`. Enemy/explosion/bullet/hit glows now render;
  frame 1186 nonblack 8,712 vs 3,058 pre-fix; user confirmed visible.
- **Gaps:** Lane A PSP-1000 unreachable over PSPLink (32 MB boot not run); cooked boot load is
  ~184 ms slower than raw on ms0 (measured once); 6 streaming music WAVs remain raw by design;
  `NOATLAS=1` falls back to raw PNGs for the 22 atlas-class sprites; title glyph pixels differ per
  the documented font rasteriser divergence. Evidence `/home/psp/evidence/p17s1/`.


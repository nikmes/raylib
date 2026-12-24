# Sprint 139 (P15-S3) — Audio and font cookers and transparent loaders

| | |
|---|---|
| Roadmap phase | [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Sprint | P15-S3 (follows P15-S2 / Sprint 138) |
| Branch / base commit | `master` @ `2a5d52db6`; driver pspgu **b64** `4903f2d0…` on both lanes; Lane B lib `=0` `725dd263…` / `=1` `65c9f529…`; Lane A lib `=0` `e4352318…` / `=1` `2bdafe9e…` |
| Started / closed | 2026-12-17 (written) / 2026-12-24 (closed) |
| Build number(s) | library rebuilt with `PSP_COOKED_ASSETS=0` (control) and `=1` (candidate) on both lanes; driver `b64` unchanged |
| Tasks | 7/7 done (T0–T6) |

## 0. Handover

**Situation.** Sprints 137–138 deliver PSPA1 textures/meshes, `psp-cook`, and transparent sibling resolution
in `LoadTexture`/`LoadModel`. Audio still decodes WAV/MP3/OGG through miniaudio/drwav at load time, and
fonts rasterise TTF/OTF with stb_truetype into an atlas on device (font atlas load measured 39–52 ms in
Sprint 130/131). This sprint adds two more PSPA1 kinds, `3` audio and `5` font, cooks them on the host, and
wires them into the same sibling convention through the existing audio and text paths
(`LoadWave`→`LoadSound`, and `LoadFontEx`→existing `Font`/text rendering). Tilemaps, mesh material
descriptors and glTF are P15-S4.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §5 (Phase 15), §9 (traps), §15.1/§15.3 (switches, sample flags).
2. [PSPA1 spec](../specs/psp-cooked-assets.md) §1–§4 — container header, texture payload (the font atlas
   reuses it), validation order and runtime rules. T1 adds the audio and font payload sections there.
3. [Phase 15](../phases/15-asset-pipeline/index.md) and [Sprint 138](138-phase15-transparent-asset-resolution.md)
   — sibling convention, `PSP_COOKED_ASSETS`, fallback/fail semantics, `psp-cook` rules/cache.
4. Existing code to audit in T0:
   - Audio: `src/raudio.c:879-895` (`LoadWave`), `:896-1020` (`LoadWaveFromMemory`), `:1022-1031`
     (`LoadSound`), `:1035-1108` (`LoadSoundFromWave`), `:1192-1196` (`UnloadWave`); PSP backend
     `src/platforms/raudio_psp.c`; existing fixtures `psp-tests/launcher/resources/sound.wav`, `coin.wav`;
     audio probes `psp-tests/audio_smoke`, `psp-tests/samples/audio/sound_loading`.
   - Fonts: `src/rtext.c:338-387` (`LoadFont`), `:389-406` (`LoadFontEx`), `:1058-1080`
     (`UnloadFontData`/`UnloadFont`), `DrawTextEx`/`MeasureTextEx`; `GlyphInfo`/`Font` in `src/raylib.h`;
     fixture `examples/text/resources/KAISG.ttf` (upstream example resource, local test only).
   - Cooker reference: `/home/psp/ref/psp-forge/cli/cookers/audio.py`, `font.py` (MIT, concepts only).
5. Host tools: Python 3.11+ and Pillow (with FreeType); `ffmpeg` is optional and only needed for compressed
   audio input (tests must not require it).

**First action.** Run T0: archive Sprint 138 evidence and verify the three audit questions that decide the
loader shape — whether `LoadSoundFromWave` accepts a cooked s16 44.1 kHz mono/stereo `Wave` on the default
PSP audio route without a new mixer path; whether zeroed `glyphs[i].image` survives `UnloadFont` and
`DrawTextEx`/`MeasureTextEx`; and which probe/sample provides the audio playback gate. Write the answers and
file:line evidence into T0 before coding.

**Contract additions (fold into the PSPA1 spec in T1).**

*Audio payload (`kind = 3`), sub-header 16 bytes at payload offset 0:*

| offset | size | field | rule |
|---|---|---|---|
| 0 | 1 | `channels` | 1 or 2 |
| 1 | 1 | `bitsPerSample` | 16 |
| 2 | 2 | `reserved` | 0 |
| 4 | 4 | `sampleRate` | 44100 (v1 fixed; reject other rates) |
| 8 | 4 | `frameCount` | > 0, multiple of 64 frames |
| 12 | 4 | `dataBytes` | `frameCount * channels * 2` |
| 16 | `dataBytes` | PCM data | interleaved signed 16-bit little-endian |

`payloadBytes == 16 + dataBytes`; `dataBytes` is already a multiple of 128 (mono 64 frames = 128 B), so no
trailing pad is needed. Loader rejects any mismatch.

*Font payload (`kind = 5`), sub-header 32 bytes at payload offset 0:*

| offset | size | field | rule |
|---|---|---|---|
| 0 | 2 | `baseSize` | 1..128; the baked pixel size |
| 2 | 2 | `glyphCount` | 1..512 |
| 4 | 2 | `glyphPadding` | 0..16; matches the baked padding |
| 6 | 2 | `reserved` | 0 |
| 8 | 4 | `atlasOffset` | 32 in v1 |
| 12 | 4 | `atlasBytes` | size of a full §2 texture payload |
| 16 | 4 | `glyphsOffset` | 16-aligned; `glyphsOffset + glyphCount*32` is the end (padded to 16) |
| 20 | 4 | `reserved` | 0 |
| 24 | 8 | `reserved` | 0 |

- At `atlasOffset`: a complete texture payload per spec §2 (56-byte sub-header + 8 pad + palette + swizzled
  levels; POT ≤512; pre-swizzled). Default glyph format `8888` with rule/config override.
- At `glyphsOffset`: `glyphCount` entries of 32 bytes, sorted ascending by `value` (strictly increasing):

| offset | size | field |
|---|---|---|
| 0 | 4 | `value` (Unicode codepoint, i32) |
| 4 | 4 | `offsetX` (i32) |
| 8 | 4 | `offsetY` (i32) |
| 12 | 4 | `advanceX` (i32) |
| 16 | 16 | `recX, recY, recW, recH` (four f32, pixel rectangle in the atlas) |

Validation rejects unsorted/duplicate glyphs, rectangles outside the atlas, or offsets beyond `payloadBytes`.

**Hard rules.**

- **Depends on Sprint 138 closed** (`PSP_COOKED_ASSETS` switch, resolver hooks and sibling convention in
  place). New kinds keep the same header, magic, validation order and `0`/`1`/`-1` resolver result contract.
- **Reuse existing runtime paths.** Audio returns a normal raylib `Wave` (`sampleRate=44100`,
  `sampleSize=16`, `channels`, `data` allocated with `RL_MALLOC`); `LoadSound` → `LoadSoundFromWave` converts
  to the device format as today. Font returns a normal `Font` whose `texture` is loaded through the existing
  cooked texture path; `DrawTextEx`, `MeasureTextEx`, `UnloadFont` work unchanged. No new mixer, text
  renderer or draw path.
- **Transparency is matched, not forced.** Audio: any sibling kind 3 is used (the cooked format is the sound).
  Font: `LoadFontEx` uses a kind 5 sibling only when `fontSize` equals baked `baseSize` and the cooked glyph
  table covers the requested codepoints (NULL/0 = default ASCII 32..126); otherwise fall through to the
  standard TTF/OTF path. Invalid sibling still fails (no silent fallback) per Sprint 138.
- **Streaming music and tilemaps are out of scope.** `LoadMusicStream`/ME MP3 decoding stay on the standard
  path; tilemaps and mesh material descriptors/glTF are P15-S4. Do not add a `Music` hook.
- **Determinism and dependencies.** Host cookies use Python 3.11 + Pillow only; `ffmpeg` is optional for
  `.mp3/.ogg/.flac/.m4a` and tests must pass without it (caller gets a clear error if absent). Same
  input/rules → identical SHA-256. Fonts: rasterisation via Pillow/FreeType is not bit-identical to
  stb_truetype; record cooked-font captures and layout metrics rather than claiming pixel parity with the
  TTF path.
- **Memory/stick discipline.** No per-frame file checks; resolver stays in load functions. `PSP_LARGE_MEMORY=0`;
  Lane B default, Lane A 32 MB check; lock → work → unlock; do not stage unrelated working-tree files.
  Keep `PSP_RAYMATH_CORE=0`.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b lock --purpose "P15-S3 audio/font cookers"
eval "$(./tools/psp-lane.sh --lane b env)"

python3 -m unittest discover -s tools/psp-asset/tests -v
./tools/pspgu-build.sh --check            # expects b64

make -C src clean && make -C src PSP_COOKED_ASSETS=0 -j4 && sha256sum src/libraylib.a
make -C src clean && make -C src PSP_COOKED_ASSETS=1 -j4 && sha256sum src/libraylib.a

make -C psp-tests/cooked_media_probe fixtures
make -C psp-tests/cooked_media_probe clean && make -C psp-tests/cooked_media_probe NATIVE=1

mkdocs build --strict
./tools/psp-lane.sh --lane b unlock
```

**Done means** §8, with each task row carrying host logs, probe output, capture hashes and git shas.

## 1. Objective

`psp-cook` converts WAV (and compressed audio when `ffmpeg` is available) into PSPA1 kind 3 PCM and TTF/OTF
into PSPA1 kind 5 bitmap fonts with a nested swizzled atlas; on PSP `LoadWave`/`LoadSound` and `LoadFont`/
`LoadFontEx` transparently use deployed `.pspa` siblings under the same rules as textures/meshes; a cooked
sound plays through the existing audio path with the expected frames/rate/channels and no underruns, and a
cooked font renders the baked charset with deterministic captures, correct metrics and clean unload. All
existing gates stay unchanged; load time/memory and missing-sibling overhead are measured on Lane B and
Lane A.

## 2. Why now

Audio and fonts are the remaining load-time hotspots measured in Sprint 130/131 (font atlas 39–52 ms; audio
decode paths in `raudio.c`). They share the same host-cook paradigm and transparent sibling convention, and
the font cooker reuses the texture pipeline already built in Sprint 137. Finishing them here gives the Phase
15 asset pipeline practical coverage of the typical PSP game asset set (textures, meshes, sound effects,
text) before the release-gate/sample migration work.

## 3. Scope

**In:** `docs/psp/specs/psp-cooked-assets.md` kinds 3 and 5 sections; `tools/psp-asset` audio and font
cookers, CLI subcommands (`audio`, `font`, recursive `cook` recognition), rule schema entries, `inspect`/
`verify` for the new kinds, host tests and fixtures; `src/platforms/rlpsp_asset.c/.h` audio/font loaders
(`RL_MALLOC` Wave data, `Font` construction); resolver hooks in `LoadWave` and `LoadFontEx` behind
`PSP_COOKED_ASSETS`; `psp-tests/cooked_media_probe/` and fixture staging; gates/measurements on Lane B and
Lane A; docs/recipe/memory-map/nav updates.

**Out:** `LoadMusicStream`/streaming PCM/ME MP3; tilemaps and tile drawing (P15-S4); mesh materials/MTL/glTF
(P15-S4); decoding compressed audio on device (never); changing the audio backend/mixer; runtime font SDF/
dynamic atlas changes; sample-wide migration; container version bump (new kinds only).

## 4. Preconditions

- [x] Sprint 138 implemented (`79d9d154f`): transparent resolver/hooks and `PSP_COOKED_ASSETS` switch committed
      (default `0`), gate evidence archived, `psp-cook` recursive/rules/cache tests green, sibling failure/fallback
      semantics fixed. Sprint 137 T5/T6 also closed 2026-12-24 (`5d38ed712`).
- [x] Driver `b64` installed and verified on both lanes (content hash `4903f2d0…`); 138 gate baselines archived at `/home/psp/evidence/p15s2/`.
- [x] Lane B and Lane A free; `PSP_LARGE_MEMORY=0`, `PSP_RAYMATH_CORE=0`.
- [x] Fixtures present: `sound.wav` (mono, 32-bit PCM int, 44.1 kHz, 24,367 frames), `coin.wav` (mono, 8-bit
      PCM, 22.05 kHz, 18,069 frames), `KAISG.ttf` (79,912 B). Pillow 10.2.0 with FreeType 2 (`freetype2: True`),
      `ffmpeg` present at `/usr/bin/ffmpeg` (optional path).
- [x] Contract audited (see readiness review below): cooked Wave flows through meaudio; zeroed glyph images
      are safe; candidate playback gate `samples/audio/sound_loading` (WAV+OGG, auto-play) and `audio_smoke
      MODE=api` (Wave API matrix).
- [x] Working tree clean for scope (`examples/plants/` untracked only); `117-phase9-raylib-audio-libmeaudio.md`
      and `src/raudio.c` unmodified.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Baseline and contract audit.** Archive Sprint 138 evidence/hashes and existing gate outputs. Audit `LoadWave`/`LoadSoundFromWave`/`UnloadWave` and the PSP audio backend to confirm a cooked 16-bit 44.1 kHz mono/stereo `Wave` flows through the existing `LoadSound` path (frames, channels, `RL_MALLOC` ownership, `UnloadWave`). Audit `LoadFont`/`LoadFontEx`/`MeasureTextEx`/`DrawTextEx`/`UnloadFont` to confirm required `Font` fields and that zeroed `GlyphInfo.image` is safe on unload/draw (record what `UnloadImage` does for empty data). Verify `LoadFont` default size (32) and default charset (95 ASCII) constants, check fixture formats (`sound.wav`: rate/bits/channels; `KAISG.ttf`), record `ffmpeg` presence, and choose the audio sample/probe gate | `done` | audit notes with file:line; fixture metadata recorded; playback gate named; no unresolved contract question | contract audit in task log; fixtures metadata + ffmpeg/Pillow verified; playback gate `sound_loading` (meaudio underruns=0); `/home/psp/evidence/p15s3/` |
| T1 | **Spec update + format module.** Add kinds 3 (audio) and 5 (font) to `docs/psp/specs/psp-cooked-assets.md` with the exact §0 layouts, validation rules and runtime rules; update the header status/future-kinds section. Extend `psp_asset/formats/container.py` with audio/font payload pack/parse/validate helpers and negative tests (bad channels/bits/rate/frame alignment/dataBytes; bad font offsets/counts/sorted glyphs/rects/atlas). No runtime code | `done` | spec examples match module byte-for-byte; unit tests cover every rejection path and a valid hand-built header for each kind | `formats/container.py` `AUDIO_SUB`/`FONT_SUB`/`GLYPH_ENTRY` + parse/pack/validate; `tests/test_media.py` negative cases; spec §4/§5 updated |
| T2 | **Audio cooker + host tests.** Add `cookers/audio.py` and `psp-cook audio <in.wav> <out.pspa>`: read WAV (8/16/24/32-bit, mono/stereo/multi), downshift to s16, downmix >2 channels to stereo, preserve mono unless `--stereo`, resample to 44100 Hz (linear, deterministic), pad frames to a multiple of 64 with silence, emit kind 3. Optional compressed inputs via `ffmpeg` (clear error if absent). Budget warnings: PCM > 2 MiB or duration > 10 s (streaming suggestion); deterministic bytes. Extend recursive `cook` discovery/rules (`audio` globs/options), `inspect`/`verify`. Host tests with generated WAV fixtures: all widths, mono/stereo/multi, 22050/48000→44100, non-64-aligned padding, malformed input, expected PCM/hash, rules/recursive integration, determinism | `done` | `python3 -m unittest discover -s tools/psp-asset/tests -v` passes; fixtures round-trip through verify; same input → same SHA-256; 64-frame alignment verified; ffmpeg-absent path tested (error or skip, no failure) | `cookers/audio.py`; tests cover 8/16/24/32-bit, mono/stereo/4ch downmix, 22050->44100, padding, malformed, ffmpeg-absent, determinism, tree integration; 25 host tests OK |
| T3 | **Transparent audio loader + probe arm.** In `src/platforms/rlpsp_asset.c/.h` add a kind 3 resolver loader returning a raylib `Wave` (`sampleRate=44100`, `sampleSize=16`, `channels`, `frameCount`, `data` copied with `RL_MALLOC`). Hook `LoadWave` (`src/raudio.c:879-895`) behind `PSP_COOKED_ASSETS` using the Sprint 138 sibling semantics (missing → standard; invalid/wrong kind → zero Wave + warning, no fallback). Ensure `LoadSound`/`LoadSoundFromWave`/`UnloadWave` work without a new mixer path and `LoadMusicStream` is untouched. Add host/device fixture conversion (`sound.wav`/`coin.wav` → `.pspa`) and verify PCM hash, Wave fields, `LoadSound` frame/rate/channels, play/stop/unload | `done` | probe loads cooked-only sound (source WAV absent) via `LoadSound`; Wave fields and PCM hash match host expectation; `LoadSound` produces a valid stream and plays without underruns/crash; invalid sibling returns zero Wave + warning; standard source-only path unchanged | `PSP_LoadCookedWave`/`PSP_TryLoadCookedWave` + `LoadWave` hook; probe A/B/C/D/G: PCM FNV `ccd8638f`/`0935e146`, fields 24384/36160 frames s16 44.1k, playback arm; invalid zero+warning |
| T4 | **Font cooker + transparent loader + probe arm.** Add `cookers/font.py` and `psp-cook font <in.ttf|otf> <out.pspa>`: rasterise TTF/OTF with Pillow/ImageFont at `--size` (default 32), charset `ascii` (32..126) by default or explicit range/list, `--padding` (default 4), shelf/skyline packer into a single POT atlas ≤512 (error with guidance if it overflows), glyph metrics/offsets/advances and rects, nested §2 texture payload (default `8888`, rules override), sorted glyph table, deterministic output. Extend rules (`font` globs), recursive `cook`, `inspect`/`verify`. Runtime: kind 5 loader builds `Font` (`baseSize`, `glyphCount`, `glyphPadding`, `recs`, `glyphs`, cooked `texture` via existing loader; glyph images zeroed), zeros on failure, frees partials; hook `LoadFontEx` (covers `LoadFont` default) behind `PSP_COOKED_ASSETS`: use sibling only when requested size == `baseSize` and requested codepoints (NULL/0 = ASCII) are covered; otherwise fall through to TTF; invalid sibling fails. Probe: cooked-only `LoadFontEx` with source TTF absent, draw ASCII text, hash capture, check glyph coverage/`MeasureTextEx` bounds vs metrics, size-mismatch fallback, `UnloadFont` 50× leak check, load time cooked vs TTF | `done` | host tests pass (atlas packing, overflow error, glyph table sort/validation, determinism); probe renders cooked text with deterministic capture and complete ASCII coverage; size-mismatch falls back to TTF; `UnloadFont` frees without leak; invalid font blob rejected | `cookers/font.py` + `PSP_LoadCookedFont`/`PSP_TryLoadCookedFont` + `LoadFontEx` hook; probe B/D/E/F/G: base32/glyphs95/pad4, coverage, size/coverage fallback, leaks 0, capture `d0969a7d` stable |
| T5 | **Device gates and measurements.** Create `psp-tests/cooked_media_probe/` (pattern `cooked_probe`, `NATIVE=1`, `PSP_LARGE_MEMORY=0`) covering audio + font arms and fixture staging; run on Lane B: probe arms (source-only fallback, cooked-only, invalid sibling, explicit behavior, leak, load-time), existing gates (`basic_shapes`, `batch_check`, `cooked_probe`, `cooked_asset_probe`, `cooked_loader_probe`, `psp_showcase`, audio gate chosen in T0) with `PSP_COOKED_ASSETS=0` and `=1` — existing captures 0 diff; measure cooked vs runtime load time/RAM/VRAM for audio (`LoadWave`/`LoadSound`) and font (`LoadFontEx`), missing-sibling overhead, audio playback stability (no underruns/dropouts over the gate run); Lane A 32 MB boot/probe for both arms; decide/keep switch default per Sprint 138 rule with numbers | `done` | gate captures 0 diff / recorded; audio plays clean; font capture deterministic and text legible/operator-confirmed; load-time/memory table in §7; Lane A PASS; evidence archived | `cooked_media_probe` PASS Lane B x2 + Lane A both arms; gates both switch arms identical (`16e3726d…`, `b69830b8…`, `dd8c0acc…`, showcase `c548ce27/2e7b0b17/ba894810`, cooked probes PASS); measurements §7 |
| T6 | **Docs, recipe, memory map and close.** Update PSPA1 spec, `docs/psp/recipes/cooked-assets.md` (audio/font usage, rules, fixture notes, font size/charset matching rule, streaming limitation), `memory-map.md` (Phase 15 state/§5), `environment.md` (deps, rules, switches), phase page sprint table, task log/Result; add nav entries; `mkdocs build --strict`; commit/push scope only; unlock lanes; confirm unrelated files untouched | `done` | docs strict pass; links resolve; commit/push recorded; lanes free; git status clean for scope | spec/recipe/memory-map/environment/phase/plan/nav updated; `mkdocs build --strict` passes; committed and pushed |

### Task log (append-only)

- 2026-12-17 — sprint written after Sprint 138 plan; all tasks `todo`.
- 2026-12-24 — readiness review (base `79d9d154f`): **ready to implement with the clarifications below**. Nothing
  blocks T1–T6. 137 closed its T5/T6 gaps on 2026-12-24 (`5d38ed712`), so the P15 chain is clear to proceed.
  - Audio contract confirmed: `LoadWave` (raudio.c:879) is the single hook; `LoadSound` (:1022) calls
    `LoadWave` → `LoadSoundFromWave` → `UnloadWave`; PSP default backend is `PSP_AUDIO_MEAUDIO=1`
    (Makefile:603), where `LoadSoundFromWave` calls `raudioMeLoadStaticFromWave` (raudio.c:1053;
    raudio_meaudio.c:2066) which accepts mono/stereo s16 44.1 kHz and copies into the ME pool; `UnloadWave`
    is `RL_FREE(wave.data)` (:1176). Cooked Wave data must be `RL_MALLOC`-owned. `sound.wav` is 32-bit
    **integer PCM** (`wFormatTag 0x1`) — the cooker must downshift it (not treat 32-bit as float).
  - Font contract confirmed: `LoadFont` (rtext.c:338) calls `LoadFontEx(name, 32, NULL, 95)` — NULL codepoints
    with a **nonzero** count 95 means ASCII 32..126; the hook must cover `codepoints==NULL` as
    `32..32+max(count,95)-1`, not only count 0. `UnloadFont` (:1073) → `UnloadFontData` → `UnloadImage`
    (rtextures.c:654: `RL_FREE(image.data)`) is safe for zeroed glyph images. `DrawTextEx`/`MeasureTextEx`/
    text caches use only `recs`, `glyphs[].offset/advance/value`, `glyphPadding`, `baseSize` and texture, not
    `glyph.image`. Allocate `glyphs`/`recs` with `RL_*` so `UnloadFont` frees them.
  - **Design decision to settle in T4:** `pspguLoadCookedTexture` (gl_texture.c:1413) expects a full 32-byte
    PSPA1 header with `kind=1`; the font blob stores only the §2 payload at `atlasOffset`. Plan: synthesize a
    32-byte kind-1 header + atlas payload in a temporary `RL_MALLOC` buffer, upload through the existing
    driver call, fill `Texture2D` from the nested sub-header, free the temp — no driver bump needed. (The
    alternative, a payload-level driver entry, would be `b65`.) T1's `parse_texture` should be refactored so
    the same §2 validator can run on the nested payload at `atlasOffset`.
  - `PSP_COOKED_ASSETS` stays `0` by default per 138 measurements; probes build with `=1`. Host container
    currently accepts only kinds 1/2 and recursive discovery only `.png`/`.obj`, so T1/T2/T4 extend those
    plus `inspect`/`verify` dispatch.
- 2026-12-24 — **T0–T6 implemented.** T1: PSPA1 kinds 3/5 helpers + spec §4/§5. T2: `cookers/audio.py`
  (WAV 8/16/24/32-bit -> s16 44.1 kHz 64-frame aligned, stereo/downmix, ffmpeg optional) + tree/CLI/rules.
  T3: `PSP_LoadCookedWave`/`PSP_TryLoadCookedWave` + `LoadWave` hook. T4: `cookers/font.py` (Pillow/FreeType
  rasteriser, deterministic rectangular-POT shelf atlas, nested §2 atlas) + `PSP_LoadCookedFont`/
  `PSP_TryLoadCookedFont` + `LoadFontEx` hook (size/coverage match; nested atlas uploaded by synthesising a
  32-byte kind-1 header around the §2 payload, so driver stays `b64`). T5: `cooked_media_probe` PASS Lane B
  x2 and Lane A both arms; gates both switch arms identical incl `sound_loading` (`dd8c0acc…`, underruns=0);
  measurements §7. T6: spec/recipe/memory-map/environment/phase/plan updated; `mkdocs build --strict` passes.
  Notes: font default atlas for ASCII/32/pad4 is 512x256 (`524288 B` at 8888); cooked font load is slightly
  faster than TTF in every run but host0 transfer of the atlas dominates, so a `clut8` rule is the size
  lever; FreeType vs stb_truetype captures differ by design and the cooked capture is recorded.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| audio cooked load | no slower than `LoadSound` WAV decode for the fixture; audio thread unaffected | `LoadSound` 22.4→11.5 ms; `LoadWave` 12.4→5.9 ms (Lane B) | PASS |
| font cooked load | expected below TTF `LoadFontEx` atlas generation (39–52 ms recorded); no worse in all arms | Lane B 88.3→87.4 / 87.1→84.4 ms; Lane A 134.7→122.8 ms; faster in every run, host0 atlas read dominates | PASS |
| memory | 50× load/unload sound and font cycles: no heap/VRAM growth; font atlas VRAM == nested padded size | waveDelta 0, fontDelta 0, resident 2→2; atlas VRAM 524288 B | PASS |
| runtime audio | cooked sound plays through existing backend with 0 underruns in the gate run | `sound_loading` meaudio `underruns=0 clips=0` both arms | PASS |
| captures | existing gates 0 diff; font text deterministic (cooked-font capture hash stable across runs) | gates identical both arms; `d0969a7d` x2; screen `4adc3220…` x2 | PASS |
| 32 MB | Lane A boot/draw/audio probe with `PSP_LARGE_MEMORY=0` | PASS both arms | PASS |

## 7. Measurements

Device only (Lane B Street unless noted), one variable per run, control → change → control; each row carries
build/driver hash. Raw logs/captures under `/home/psp/evidence/p15s3/`.

| run | build/driver | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | lib `=0` `725dd263…` / `=1` `65c9f529…`, `b64` | existing gates | hashes | `16e3726d…`, `b69830b8…`, `dd8c0acc…`, `c548ce27/2e7b0b17/ba894810` | `/home/psp/evidence/p15s3/` |
| audio control | lib `=1` `65c9f529…`, `b64` | source WAV (`sound.wav` 32-bit mono 44.1k) | µs, RAM | `LoadWave` 12377/11408 µs; `LoadSound` 22387/21709 µs (runs 1/2); 50-cycle leak 0 | `probe-laneb-{1,2}.log` |
| audio cooked | lib `=1` `65c9f529…`, `b64` | cooked-only `.pspa` | µs, PCM hash, playback | `LoadWave` 5962/5313 µs; `LoadSound` 11550/11395 µs; PCM `ccd8638f` (frames 24384) / coin `0935e146` (36160); data 48768/72320 B; `sound_loading` underruns=0 | transparent path |
| font control | lib `=1` `65c9f529…`, `b64` | source TTF `LoadFontEx(32)` | µs, capture | 88317/87074 µs (runs 1/2) | stb_truetype path |
| font cooked | lib `=1` `65c9f529…`, `b64` | cooked-only `.pspa` | µs, VRAM/RAM, capture | 87375/84393 µs; atlas 512x256 8888 = 524288 B VRAM + shadow; glyphs 95 pad4 base32; capture `d0969a7d` x2; final scene `4adc3220…` x2; 50-cycle fontDelta 0 | transparent path |
| overlay A/B | switch 1 vs 0 | source-only assets | load µs overhead | inherited resolver cost: host0 `FileExists` ~0.26 ms miss / ~0.57 ms hit per 1,000 (138 `PROBE G`); source-only arms PASS both switches | no new lookup path |
| lane A | `=0` `e4352318…` / `=1` `2bdafe9e…`, `b64` | media probe both arms | PASS | `=1` PASS all arms (wave 16.9→7.9 ms, sound 32.6→17.1 ms, font 134.7→122.8 ms); `=0` PASS with cooked arms SKIP | `PSP_LARGE_MEMORY=0` |

## 8. Exit criteria

- [x] Objective met: `psp-cook` audio + font round-trip, probe PASS with source files absent in cooked arms,
      invalid blobs rejected, leaks checked, playback clean.
- [x] Existing gates unchanged on `PSP_COOKED_ASSETS=0`/`=1` without siblings; audio/font load-time and
      memory measured with control/change/control; Lane A 32 MB check passes.
- [x] Kind 3 and kind 5 specs implemented and validated; host tests green; determinism proven.
- [x] Docs/recipe/spec/memory-map/environment/nav updated; `mkdocs build --strict`; scope-only commits
      pushed; lanes free; unrelated files untouched.

## 9. Result

Implemented and closed 2026-12-24. PSPA1 kinds 3 (PCM s16 44.1 kHz 64-frame aligned) and 5 (bitmap font +
nested swizzled atlas) are specified, cooked on the host, and loaded through `LoadWave`/`LoadSound` and
`LoadFontEx` under the P15-S2 sibling convention (`PSP_COOKED_ASSETS=1`), with explicit
`PSP_LoadCookedWave`/`PSP_LoadCookedFont` loaders.

- Audio: `LoadSound` 22.4→11.5 ms, `LoadWave` 12.4→5.9 ms (Lane B); PCM hashes `ccd8638f`/`0935e146` match
  host expectation; `sound_loading` plays both arms with meaudio `underruns=0`; invalid siblings zero+warning;
  50-cycle heap delta 0.
- Font: ASCII/32/pad4 bakes to a 512x256 atlas (`524288 B` 8888, nested payload 524352 B); `LoadFontEx(32)`
  88.3→87.4 ms (Lane B) / 134.7→122.8 ms (Lane A) — faster in every run, with host0 atlas transfer
  dominating; cooked capture `d0969a7d` stable across runs (screen `4adc3220…`); glyph coverage 32..126,
  size/coverage mismatch falls through to TTF, invalid blob fails no-fallback; 50-cycle heap delta 0,
  residency 2→2.
- Gates on both switch arms are identical: `basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`,
  `sound_loading` `dd8c0acc…`, `psp_showcase` `c548ce27/2e7b0b17/ba894810`, `cooked_probe`,
  `cooked_asset_probe`, `cooked_loader_probe` PASS (SKIP cooked arms at switch 0). Lane A 32 MB PASS both
  arms. Default stays `PSP_COOKED_ASSETS=0`.
- Notes/deferred: FreeType rasterisation is not pixel-identical to stb_truetype (cooked captures recorded);
  streaming music stays standard (P15 follow-up); font atlas size is dominated by default 8888 — a `clut8`
  rule shrinks it. Evidence: `/home/psp/evidence/p15s3/`.

## 10. Follow-ups

- **P15-S4:** tilemap cooker/loader (`.ptm` module or PSPA1 kind 4) and mesh material descriptors / glTF
  multi-material cooking so transparent `LoadModel` covers textured models; container v2/CRC if needed.
- **Music streaming:** cooked PCM streaming and/or MP3 via Media Engine; measure memory-stick throughput
  before designing the ring; keep `LoadMusicStream` standard until then.
- **Sample migration:** apply `COOK=1` to audio/text-heavy samples after per-sample A/B; document rule sets.
- **Fonts:** optional multi-page/large-charset atlases, SDF/hinting options, and comparison of FreeType vs
  stb_truetype metrics if a game needs pixel-identical text swap.
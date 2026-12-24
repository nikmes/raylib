# Sprint 150 (P7-S12) — Text glyph-run emitter and cooked bitmap font

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (post-close hotpath wave) |
| Sprint | P7-S12 |
| Branch / base commit | `master` @ `3495e4112` (after 148/149 and Phase 15 close; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_CULL=1`, `PSP_2D_DIRECT=0`, `PSP_STATE_CACHE=0`, `PSP_COOKED_ASSETS=0`, `PSP_COOKED_ONLY=0`, `PSP_AUDIO_BACKEND=meaudio`, `PSP_LOAD_IO=1` |
| Started / closed | 2026-12-23 (written) / 2026-12-24 (closed) |
| Build number(s) | standard baseline Lane B `4fafd6fd…`, Lane A `7bede7fb…`; **final standard `02318700…`** (1,757,356 / 102,802 / 4,870,032 B) installed on both lanes; assets1 `2b2211d4…`; profile `e9f80b44…`; `PSP_BATCH=0` control `16b9125a…` |
| Tasks | 7/7 done |
| Status | **Closed** — 2026-12-24; T0–T6 done, exact gates, text_stress 1.041 → 0.948 ms (−8.9 %), cooked font/profile exact, opt-in retained cache PASS, Lane A 32 MB PASS, `mkdocs build --strict` PASS |

## 0. Handover

**Situation.** Text already has per-font glyph caches (`RlTextGlyphCache`
4 slots and `RlGlyphIndexCache` 4 slots), run-batched `DrawTextEx` with an
ASCII/sequential fast path (Sprints 019/131/147), and Sprint 147 cut
`text_stress` VSYNC=0 to **1.036 ms/frame** (fixed capture `f9c94f52…`).
`DrawTextEx` still does per-glyph layout/advance/UV work and emits individual
glyph quads through the generic quad/state path; the residual profile after
147 is `DrawTextEx` (60.5 % of smaller user total). Runtime TTF rasterization
and the default font atlas also sit on the boot/load budget: `load_path`
`font_atlas` is ~50 ms on the current baseline, and P15-S3/S5 provide the
cooked fixed bitmap font path and cooked-only profile. This sprint changes
the text internals: a direct glyph-run emitter on the Sprint 148/149 2D path,
direct glyph tables, a cooked fixed bitmap font path, and an optional
retained UI text cache, keeping the raylib text API and exact output.

**Read before acting**, in this order:

1. [Sprint 147 (P10-S61)](147-phase10-text-and-runtime-texture.md) — exact
   text residual work (`DrawTextEx`/`memcpy`); do not duplicate its in-place
   loop/copy optimisations; reuse its baseline/profile method.
2. [Sprint 131](131-phase10-profiling-followups.md) §8.2 T1–T3 and
   [Sprint 019](019-phase7-text-work.md) — glyph cache, run-batching, layout
   cache, 512 atlas guard, 5.5 µs/glyph baseline.
3. [Phase 15](../phases/15-asset-pipeline/index.md) and
   [PSPA1 spec](../specs/psp-cooked-assets.md) — `kind=5` bitmap font +
   nested atlas (P15-S3, Sprint 139, **closed**), `PSP_LoadCookedFont` /
   `PSP_TryLoadCookedFont`, and the `PSP_COOKED_ONLY` profile (P15-S5/152,
   **closed**).
4. `src/rtext.c` (`RlTextGlyphCache`, `RlGlyphIndexCache`,
   `textGlyphCacheEnsure`, `glyphIndexCacheEnsure`, `drawGlyphQuad`,
   `DrawTextEx`, `DrawTextPro`, `DrawTextCodepoint(s)`),
   `src/platforms/rlpsp_batch.h` (`rlpspPushGlyphQuad`/`rlpspDrawQuadDirect`),
   `src/platforms/rlpsp_2d.c/.h` (P7-S10 `PspBatch` and pinned bulk path),
   `src/platforms/rlpsp_asset.c/.h` (`PSP_LoadCookedFont`/`PSP_TryLoadCookedFont`
   and the `LoadFontEx`/`LoadFont` sibling hooks), `src/platforms/rcore_psp.c`
   (font/texture state), `src/rtextures.c` (`LoadTextureFromImage`,
   `PSP_LoadTextureCooked`), `src/config.h` (`SUPPORT_FILEFORMAT_TTF/FNT`).
5. Probes/samples (**no `psp-tests/samples/text` directory exists**):
   `psp-tests/profile/text_stress` (default-font workload),
   `psp-tests/scene_2d` (`MODE=text`, `MODE=font`, `TEXT_IMPL=api/walk/direct`,
   `FONT_ORDER=default/reverse`), `psp-tests/load_path` (custom TTF),
   `psp-tests/pad_api` (text/font path), `psp-tests/cooked_media_probe` and
   `cooked_profile_probe` (cooked font), `psp-tests/basic_shapes`,
   `psp-tests/batch_check`, `psp-tests/samples/psp/psp_2d_showcase`.

**Readiness audit (2026-12-24).** Keep these facts pinned while implementing:

- **Prerequisites are closed.** 147 (1.036 ms, fixed `f9c94f52…`), 131
  (glyph cache/emitter), 019 (glyph lookup/layout caches), 148/149 (2D
  emitter/PspBatch and state cache), 139 (cooked font loader) and 152
  (`PSP_COOKED_ONLY` profile) are closed. Driver is `b64` (`4903f2d0…`), not
  `b63`; do not edit `tools/pspgu/`.
- **What is already in `rtext.c`.** 4-slot `RlTextGlyphCache` (keyed by
  glyphs/recs/glyphCount/baseSize/padding/texture/size) stores normalized UVs,
  offsets, advances and rec sizes; 4-slot `RlGlyphIndexCache` stores sequential
  and unordered codepoint maps; `DrawTextEx` has the ASCII fast path,
  sequential lookup and an inline 2-vertex glyph write with slow
  `rlpspPushGlyphQuad` fallback. Do not duplicate the 147 loop/copy changes;
  T1/T2 target the residual layout/advance/vertex run work and the cache/
  emission seam.
- **2D emitter state.** `PSP_2D_DIRECT=0` is the default (the direct UV arm
  was rejected in 148); use the existing `rlpsp` batch/`rlpspPushGlyphQuad`
  helpers, respect `RLPSP_ALTERNATION_BUDGET` (8), batch capacity and
  `rlpsp.tex == pendTex`/mode sprite conditions, and preserve `rlpsp` state
  side effects (`u/v/r/g/b/a/quads/quadN`, `pendTex`/`tex`) so following raw
  primitives remain exact. Flush before texture/target changes and at frame
  end.
- **Cooked font contract (139/152).** `PSP_LoadCookedFont(path)` and the
  transparent `LoadFontEx` hook use PSPA1 kind 5; the sibling is used only
  when `fontSize == baseSize` and requested codepoints are covered, otherwise
  the standard TTF path runs (in the `PSP_COOKED_ONLY` profile a mismatch
  returns zero). The fixture is `p15s3/cooked/KAISG.ttf.pspa`: base 32, 95
  ASCII glyphs, padding 4, nested 512×256 8888 atlas (524,288 B); recorded
  media capture `d0969a7d` and screen `4adc3220…` (from 139). `LoadFont` in
  the profile routes to `LoadFontEx`; `PSP_COOKED_ONLY=1` also makes the
  default font lazy and restores the standard shape white rectangle once it
  loads. Standard `LoadFontEx`/TTF/FNT remain unchanged.
- **Fixture staging.** Lane B lacks `host0:/fonts/KAISG.ttf`: copy
  `psp-tests/launcher/resources/KAISG.ttf` to `$HOSTFS/fonts/KAISG.ttf`
  before `scene_2d MODE=font` (Lane A already has it); `scene_2d MODE=text`
  uses the default font and needs no asset. `load_path` needs
  `$HOSTFS/loadpath/{logo.png,pixantiqua.ttf}` (present on Lane B); run
  `make -C psp-tests/cooked_media_probe fixtures STAGE="$HOSTFS"` (or
  `cooked_profile_probe fixtures`, which stages all five cooked fixtures).
- **Probes/profile tooling.** `PSP_PROFILE_SELF=1` is supported by
  `text_stress`, `load_path` and `pad_api`; `scene_2d` has no self-report
  hook (use its `PROFILE`/counter output and `plain` `SPLIT`/`STAT`). Use
  `tools/psp-profile.sh --lane b --prx <prx> --elf <elf> --module <name>
  --seconds 5 --rate 1000 --warmup 2 --out <dir>`. `font_atlas` is a zone in
  `load_path`, not a separate probe.
- **Baselines to verify in T0.** Current standard gates from 152 are
  `basic_shapes 16e3726d…`, `batch_check b69830b8…`, `psp_2d_showcase
  674d6721…`; 147 fixed captures are `text_stress f9c94f52…`, `load_path
  8de057d6…`, `pad_api 9c5ce95f…`. Because 148/149/152 changed the tree after
  147, re-capture those text/load baselines on the current standard library
  at T0 and record any hash movement before editing; do not assume 147 hashes
  are still byte-identical. `text_stress` VSYNC=0 baseline 1.036 ms; current
  standard `load_path` 152 T0 reported decode 12,903 µs, upload 7,826 µs,
  `font_atlas` 50,290 µs.

**First action.** Run T0 on Lane B at `3495e4112` with driver `b64`: verify
`./tools/pspgu-build.sh --check`, build/install the default library, stage the
font/cooked fixtures, run `text_stress` (VSYNC=0 work and fixed
`FRAMES=1 VSYNC=1` capture), `load_path` (`FRAMES=2 VSYNC=1`), `scene_2d
MODE=text` and `MODE=font`/`FONT_ORDER=reverse`, `pad_api`, `basic_shapes`,
`batch_check`, `psp_2d_showcase`, and `cooked_media_probe`/
`cooked_profile_probe`; capture fixed-frame outputs and profile
`text_stress`/`load_path`/`pad_api` with `tools/psp-profile.sh`; record
glyph-path work/share, atlas bytes, `.text`/anchors; archive before editing.

**Hard rules.**

- **Exact text semantics.** `DrawText`, `DrawTextEx`, `DrawTextPro`,
  `DrawTextCodepoint(s)`, `MeasureText*`, wrapping/newlines/tabs/spacing,
  rotation/origin, tint, missing-glyph `?`, UTF-8 fallback and glyph order
  must remain identical. All text gate captures must be byte-identical for
  default switches.
- **Font atlas constraints.** 512-pixel window rule, unsigned 16-bit
  TEXCOORD (no negative/zero-centred UVs), atlas padding and the 512 atlas
  guard stay; cooked fonts use the PSPA1 validator and CLUT/T8 formats.
- **No per-frame allocation.** Glyph tables/caches are bounded and
  invalidated on font unload/reload/texture change; retained UI cache has a
  documented invalidation and memory cap.
- **Additive platform API.** Cooked font/retained UI additions live under
  `src/platforms/rlpsp_*` / PSP block of `raylib.h`; standard raylib font
  loaders keep working; TTF/FNT decoders remain available in the standard
  build.
- **Driver b64 fixed.** Use existing texture/driver entries (`b64`
  `4903f2d0…`); no `tools/pspgu/` edits. Keep the standard build and the
  `PSP_COOKED_ONLY` profile buildable; profile `basic_shapes`/text output must
  keep matching the standard build.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s12/`; leave `examples/plants/`
  untouched. `PSP_2D_DIRECT=0`/`PspBatch` and the 149 state cache are closed
  boundaries; glyph-run changes stay in the agreed `rtext`/batch seam.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 content 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s12_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib_meaudio.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

# fixtures: scene_2d custom font (Lane B lacks fonts/KAISG.ttf) and cooked font
mkdir -p "$HOSTFS/fonts"
cp psp-tests/launcher/resources/KAISG.ttf "$HOSTFS/fonts/KAISG.ttf"
make -C psp-tests/cooked_media_probe fixtures STAGE="$HOSTFS"

make -C psp-tests/profile/text_stress clean && make -C psp-tests/profile/text_stress NATIVE=1 FRAMES=600 VSYNC=0
make -C psp-tests/profile/text_stress clean && make -C psp-tests/profile/text_stress NATIVE=1 FRAMES=1 VSYNC=1
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1 FRAMES=2 VSYNC=1
make -C psp-tests/pad_api clean && make -C psp-tests/pad_api NATIVE=1 FRAMES=2 FRAME_MS=16
make -C psp-tests/scene_2d clean && make -C psp-tests/scene_2d NATIVE=1 MODE=text TEXT_IMPL=api
make -C psp-tests/scene_2d clean && make -C psp-tests/scene_2d NATIVE=1 MODE=text TEXT_IMPL=direct
make -C psp-tests/scene_2d clean && make -C psp-tests/scene_2d NATIVE=1 MODE=font FONT_ORDER=reverse FONT_PATH=host0:/fonts/KAISG.ttf
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1
make -C psp-tests/cooked_media_probe clean && make -C psp-tests/cooked_media_probe NATIVE=1 PSP_COOKED_ASSETS=1
# profile/cooked-font arm:
#   (cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1 -j8)
#   make -C psp-tests/cooked_profile_probe clean && make -C psp-tests/cooked_profile_probe NATIVE=1 PSP_COOKED_ONLY=1 PSP_COOKED_ASSETS=1
# profile: tools/psp-profile.sh --lane b --prx ... --elf ... --module text_stress --seconds 5 --rate 1000 --warmup 2 --out /tmp/p7s12
./tools/psp-lane.sh --lane b lock --purpose "P7-S12 text glyph-run and cooked font"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b64), `src/platforms/rlpsp_light2d.*`
(P7-S13 / 151), `src/platforms/rlpsp_2d.c` emitter internals owned by P7-S10
unless adding the agreed glyph-run hook, upstream public API behaviour,
audio, asset cookers, 3D culling, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Emit whole text strings/lines as direct glyph quads through the 2D emitter
without per-glyph generic state/call overhead; use a flat precomputed glyph
table/advance/UV cache and an optional cooked fixed bitmap font path; add an
opt-in retained cache for static UI text. `text_stress` work/CPU and
`load_path`/font-atlas cost must fall with byte-identical text captures, or
each negative must be recorded with attribution.

## 2. Why now

Text/UI and asset loads are the dominant CPU costs left above the GE in
2D games. The existing optimisations hit their floor in the generic
`DrawTextEx`/`DrawTexturePro` path; the direct emitter from Sprint 148 and
the cooked font format from Phase 15 make a structural text fast path
possible now. Static UI text is also a natural early consumer of `PspBatch`
and the cooked-asset profile (P15-S5 / 152).

## 3. Scope

**In:** `src/rtext.c` (text emission/lookup/layout/measurement hot paths
only), `src/platforms/rlpsp_batch.h` (glyph-run write helpers),
`src/platforms/rlpsp_2d.{c,h}` (emitter hook if needed),
`src/platforms/rlpsp_asset.{c,h}` + `raylib.h` PSP block only if P15-S3
font loader is present/being added, `src/Makefile` switches, probes/samples,
docs/results.

**Out:** upstream text/raylib API changes, `stb_truetype` replacement in the
standard build, runtime texture-upload/copy work (P10-S61), lighting,
2D state block (149), driver/asset cookers (P15-S3 owns cookers), audio, 3D,
`examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b64` (`4903f2d0…`) verified; baseline library
      hash, `.text` anchors, `text_stress`/`load_path`/`pad_api`/`scene_2d`
      captures and profiles archived (T0; 148/149/152 tree re-baseline).
- [ ] `text_stress`, `load_path`, `pad_api`, `scene_2d` (`MODE=text`/`MODE=font`),
      `cooked_media_probe`, `basic_shapes`, `batch_check`, `psp_2d_showcase`
      build/run on Lane B; `fonts/KAISG.ttf` and cooked fixtures staged.
- [x] P7-S10 (148) emitter interface available (`PspBatch` + pinned path);
      147/131/019 closed (baseline 1.036 ms, fixed `f9c94f52…`).
- [x] P15-S3 font format/spec and runtime loader available (139 closed);
      P15-S5 profile/cooked path available (152 closed); T3 is unblocked.
      Lane B is missing `fonts/KAISG.ttf` until staged (`p15s3/cooked` exists).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, glyph-path audit and profile.** On Lane B at `3495e4112` verify driver `b64`, build current library; stage fonts/cooked fixtures; run `text_stress` (VSYNC=0 + fixed), `load_path`, `pad_api`, `scene_2d` `MODE=text`/`MODE=font`, `cooked_media_probe`, `basic_shapes`, `batch_check`, `psp_2d_showcase`; capture fixed frames/hashes; profile `text_stress`/`load_path`/`pad_api` with `tools/psp-profile.sh`; record glyph-path work/share, `DrawTextEx` symbols, atlas/VRAM/RAM, `.text`/anchors. | `done` | baseline tables/captures/profiles archived (current-tree text/load hashes recorded; 147 hashes checked); no code change | `/home/psp/evidence/p7s12/t0-*` |
| T1 | **Direct glyph-run emitter.** Emit a whole string/line as direct glyph quads into the Sprint 148 native emitter (no per-glyph generic `rlBegin`/state calls), including scale/spacing/tint and run chunking; keep rotation/`DrawTextPro` and edge cases on the existing path or match them exactly. Preserve glyph order and batch flush boundaries. | `done` | all text gate captures identical; one run per line/string matches current draw/bind counts or better; `text_stress` work/µs-glyph reduced (target ≥15 % or recorded residual) | logs/captures |
| T2 | **Flat glyph table and precomputed metrics.** Build a flat codepoint→glyph record (UV rect, offset, advance, atlas page) with a fast ASCII/Latin-1 table and immediate fallback for other Unicode; hoist scale/advance/UV math out of the per-glyph loop; keep existing layout/measurement caches correct and bounded; invalidate on font/texture/size change. | `done` | identical output for ASCII/Latin-1/Unicode/newlines/tabs/spaces/empty strings; no per-frame allocation; lookup/emission profile share falls | probe/logs |
| T3 | **Cooked fixed bitmap font path.** Consume PSPA1 `kind=5` (glyph table + nested atlas, pre-swizzled CLUT4/T8) through the existing P15-S3 `PSP_LoadCookedFont`/`PSP_TryLoadCookedFont` + `LoadFontEx` sibling hook (or an additive `PSP_LoadFontCooked` entry only if a gap is found); install atlas directly in VRAM, skip runtime TTF rasterization/atlas packing; keep `LoadFontEx`/default TTF behavior in the standard build; test `PSP_COOKED_ASSETS=1` and `PSP_COOKED_ONLY=1`; measure VRAM/RAM and font load time. | `done` | cooked font renders byte-identically to the equivalent runtime/metric fixture (`d0969a7d`/`4adc3220` baseline), size/coverage mismatch handled per contract, invalid/missing sibling rejected with one warning; `LoadFont` profile path and lazy default-font/shape behavior preserved; font-atlas/load time reduced; standard fonts unchanged | probe logs, captures |
| T4 | **Retained UI text cache (opt-in).** Add a bounded cache for static strings/UI labels that stores the prepared quads/layout keyed by font+text+size+spacing+tint+position/invalidation id, with explicit invalidate/reset and a memory cap; use it in a UI sample arm; verify dynamic text paths bypass or invalidate correctly. | `done` | static UI sample pixels identical; CPU drops for unchanged labels; cache hit/miss counters; memory bounded and leak-free | probe logs, captures |
| T5 | **Gates, memory and layout.** Run full gate matrix (`text_stress`/`load_path` fixed captures, text samples, `basic_shapes` 284/capture, `batch_check` capture, `scene_2d`, showcase hashes, storm capture/hash, `blend_gate` if touched); heap/leak/no per-frame allocation; `.text`/anchors; Lane A 32 MB boot/run; control → change → control timings. | `done` | all default gates 0 diff; heap/leak clean; Lane A PASS; controls recorded | evidence |
| T6 | **Adoption, docs and close.** Decide default/opt-in for emitter/table/cooked font/retained cache from measured evidence; update Phase 7 page, `memory-map.md` §7/§8/§15 (and font notes), `recipes` if a verified technique emerges, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `done` | docs strict; evidence archived; decisions recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-24 — readiness review: base `3495e4112`, driver `b64` (`4903f2d0…`), 147/131/019/148/149/139/152 closed; pinned current text caches (`RlTextGlyphCache`/`RlGlyphIndexCache`, ASCII + sequential + inline glyph write; 147 baseline 1.036 ms, fixed `f9c94f52…`), 2D emitter boundaries (`PSP_2D_DIRECT=0`, `PspBatch`, alternation budget, `rlpsp` state side effects), cooked font contract (`PSP_LoadCookedFont`, size/coverage rule, fixture base 32/95/pad 4/512×256, `d0969a7d`/`4adc3220…`), profile lazy-font interaction, actual probe/sample paths (`scene_2d MODE=text/font`, `text_stress`, `load_path`, `pad_api`, `cooked_media_probe`, `cooked_profile_probe`; no `psp-tests/samples/text`), Lane B `fonts/KAISG.ttf` fixture staging, `PSP_PROFILE_SELF` scope and `psp-profile.sh` usage, and commands/current standard hashes; T3 unblocked (P15-S3/S5 closed).
- 2026-12-24 — T0–T6 implemented and closed: T1/T2 glyph-run write + flat direct/scaled tables (`text_stress` 1.041→0.948 ms, −8.9 %, residual vertex-write attributed; all captures exact); T3 cooked font/profile validated (`d0969a7d`, raw `169f1335…` = baseline, profile scene `5dc6e80c`, font 88.3 vs 90.7 ms); T4 opt-in `PSP_TextCache*` API + same-binary probe (`179.4→170.0 µs`, hash `c0fc3866`, 19,744 B static, heap fixed; keyed changing-text path exact but slower → bypass rule); T5 final `02318700…` text 1,757,356/bss 4,870,032, anchors recorded, Lane A 32 MB PASS, `PSP_BATCH=0` builds; T6 docs strict, evidence `/home/psp/evidence/p7s12/final-summary.md`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | all text captures and 2D gates byte-identical by default; cooked font parity recorded | text `f9c94f52…`, load `8de057d6…`, pad `9c5ce95f…`, scene `1124a11b…`/`4298c836…`, basic `16e3726d…`, batch `b69830b8…`; showcase only FPS digits (14 px); cooked `d0969a7d` + raw `169f1335…` = baseline; profile/control raw `a608a00f…` identical | measured (T5/T3) |
| text CPU | `text_stress` work/µs-glyph reduced vs T0 (target ≥15 % on remaining path) or documented residual | 1.041/1.041 → 0.948/0.949 ms (−8.9 %/−8.8 %); residual = vertex write cost, attributed; T1 allows recorded residual | measured (T1/T2/T5) |
| font/load | font-atlas/load path reduced; no runtime TTF rasterization on the cooked path | load_path decode 12,952→12,889 µs, font_atlas 50,294→50,010 µs; cooked media PASS (font 88,502→87,406 µs; hostfs read dominates); profile font 88,335 vs control 90,658 µs; TTF absent in profile | measured (T3/T5) |
| frame/memory | no per-frame allocation; caches bounded/leak-free; Lane A 32 MB PASS | probe heap_delta 16,160 fixed; cache bytes 19,744 ≤ 49,152; Lane A basic/batch/text/cache-probe PASS | measured (T4/T5) |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | text +12,896 B, bss +34,148 B; DrawTextEx 0xdf4 (was 0x97c), MeasureTextEx 0x574 (was 0x484); anchors in evidence | measured (T5) |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `4fafd6fd…` | text_stress VSYNC=0, load_path | frame ms, decode/atlas µs, hashes | 1.041/1.041 ms; 12,952/50,294 µs; fixed `f9c94f52…`/`8de057d6…` | Lane B, 2 runs |
| change | `02318700…` | text_stress VSYNC=0, load_path | frame ms, decode/atlas µs, hashes | 0.948/0.949 ms (−8.9 %); 12,889/50,010 µs; captures exact | run emitter + table |
| change | `02318700…` | text_cache_probe (same-binary A/B) | text_us, hits, bytes, heap | 179.37→170.03 µs (−5.2 %); hits 4800, bytes 19,744, heap 16,160; hash `c0fc3866` | retained cache (static Create/Replay, dynamic bypass) |
| change | assets1/profile | cooked_media_probe / cooked_profile_probe | PASS, hash, load µs, heap | media PASS `d0969a7d`/raw `169f1335…` = baseline; profile PASS scene `5dc6e80c`, font 88,335 µs, heap base 2,641,864 | T3 |
| control again | `4fafd6fd…` / `02318700…` | gates + Lane A 32 MB | captures, PASS | core gates exact on final artifact; Lane A `16e3726d…`/`b69830b8…`/`f9c94f52…`/cache PASS | T5 |

## 8. Exit criteria

- [x] Text runs emit through the direct native path with byte-identical
      captures and exact `MeasureText*`/layout behaviour; `text_stress` work
      or per-glyph CPU is reduced or the residual is attributed. (0.948 ms,
      −8.9 %; residual = vertex write cost, attributed in evidence)
- [x] Flat glyph table/Unicode fallback and optional retained UI cache work
      with bounded, leak-free memory. (probe PASS, 19,744 B static, heap fixed)
- [x] Cooked fixed bitmap font path is validated/pixel-exact through the
      closed P15-S3/S5 loader/profile (P15-S3 and P15-S5 are available; the
      former blocked fallback no longer applies). (`d0969a7d`, raw identical,
      profile scene `5dc6e80c`)
- [x] Full gates, Lane A 32 MB check, layouts and docs strict; evidence
      archived; lanes free.

## 9. Result

**Closed 2026-12-24.** Text keeps its API and exact output while moving the hot path to a flat glyph table and a
direct printable-ASCII glyph-run write into the active batch buffer; a scaled-metrics cache removes per-size
math from `DrawTextEx`/`MeasureTextEx`. `text_stress` VSYNC=0 goes **1.041 → 0.948 ms (−8.9 %)** with every
capture exact (`f9c94f52…`, `8de057d6…`, `9c5ce95f…`, `1124a11b…`, `4298c836…`, `16e3726d…`, `b69830b8…`;
showcase identical outside the runtime FPS digits). The target of ≥15 % was not reached; the residual is
attributed to the per-glyph vertex writes into the 24-byte batch layout (copy and generation cost the same
there), recorded as the T1 recorded-residual case.

The cooked fixed bitmap font path was validated, not changed: `cooked_media_probe` PASS (`d0969a7d`, nonblack
4505, measure 246.0×32.0, A–G PASS, final raw byte-identical to the baseline assets1 build) and
`cooked_profile_probe` PASS both arms, scene `5dc6e80c`, profile font 88.3 ms vs control 90.7 ms, heap base
2,641,864 B, resident 1→1.

The retained UI text cache is additive, opt-in and PSP-only: `PSP_TextCacheCreate`/`Replay` for static labels
(replay by id, no per-frame parse), keyed `PSP_TextCacheDraw` with see-once for changing strings, explicit
invalidation/reset/stats, 12 entries/48 quads/96 bytes caps (29.6 KB static, no heap). Same-binary probe:
text block **179.4 → 170.0 µs (−5.2 %, hash `c0fc3866` identical)** on Lane B and **260.4 → 247.3 µs** on
Lane A 32 MB. A diagnostic showed why the drop is modest: replay rewrites the same 24-byte vertices, and
reading cached vertices evicts glyph-table lines so a following dynamic label gets slower — so the verified
rule is static labels via `Create`/`Replay`, changing text via `DrawTextEx`.

Layout: text 1,744,460 → 1,757,356 B (+12,896), data 102,802 unchanged, bss 4,835,884 → 4,870,032 B (+34,148);
`DrawTextEx` 0x97c → 0xdf4, `MeasureTextEx` 0x484 → 0x574; `PSP_BATCH=0` control builds clean. Lane A 32 MB
PASS; driver unchanged (`b64`); `mkdocs build --strict` PASS; evidence
`/home/psp/evidence/p7s12/final-summary.md`.

## 10. Follow-ups

- Deeper TTF rasterization/atlas packing changes belong to Phase 15's font
  cooker/standard loader path if needed.
- Combined CPU headroom and default adoption are P7-S14 (Sprint 155).
- A retained UI cache that bakes static text into a texture/panel (instead of replaying vertices into the
  same batcher) would remove the per-frame vertex write that limits T4; follow up with P7-S13/S14 if the
  text-write cost still dominates.

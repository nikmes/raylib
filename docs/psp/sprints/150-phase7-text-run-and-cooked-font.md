# Sprint 150 (P7-S12) — Text glyph-run emitter and cooked bitmap font

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (post-close hotpath wave) |
| Sprint | P7-S12 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | library rebuild per arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/7 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Text already has per-font glyph caches, run-batched
`DrawTextEx` and a layout cache (Sprints 019/131), and Sprint 131 cut
`text_stress` to 1.277 ms/frame, but `DrawTextEx` still costs ~5.5 µs/glyph
and emits through the generic quad/state path; the profiling survey put the
glyph path at ~87 % of `text_stress` user before those fixes and put
`DrawTextEx`/`memcpy` at the top of the residual after them. Runtime TTF
rasterization and the default font atlas also sit on the boot/load budget.
This sprint changes the text internals: a direct glyph-run emitter on the
Sprint 148/149 2D path, direct glyph tables, a cooked fixed bitmap font
path, and an optional retained UI text cache, keeping the raylib text API
and exact output.

**Read before acting**, in this order:

1. [Sprint 147 (P10-S61)](147-phase10-text-and-runtime-texture.md) — exact
   text residual work (`DrawTextEx`/`memcpy`); do not duplicate its in-place
   loop/copy optimisations; reuse its baseline/profile method.
2. [Sprint 131](131-phase10-profiling-followups.md) §8.2 T1–T3 and
   [Sprint 019](019-phase7-text-work.md) — glyph cache, run-batching, layout
   cache, 512 atlas guard, 5.5 µs/glyph baseline.
3. [Phase 15](../phases/15-asset-pipeline/index.md) and
   [PSPA1 spec](../specs/psp-cooked-assets.md) — `kind=5` bitmap font +
   nested atlas (P15-S3, Sprint 139).
4. `src/rtext.c` (`textGlyphCacheEnsure`, `glyphIndexCacheEnsure`,
   `drawGlyphQuad`, `DrawTextEx`, `DrawTextPro`, `DrawTextCodepoint(s)`),
   `src/platforms/rlpsp_batch.h` (`rlpspPushGlyphQuad`/vertex helpers),
   `src/platforms/rlpsp_2d.c/.h` (Sprint 148 emitter),
   `src/platforms/rlpsp_asset.*` (P15-S3, when landed), `src/rtextures.c`
   (font atlas texture/CLUT), `src/config.h` (`SUPPORT_FILEFORMAT_TTF/FNT`).
5. Probes/samples: `psp-tests/profile/text_stress`, `psp-tests/load_path`,
   `psp-tests/samples/text/*`, `psp-tests/scene_2d`,
   `psp-tests/basic_shapes`, `psp-tests/batch_check`, showcase/storm.

**First action.** Run T0 on Lane B at `d1a211ca9` (and after Sprint 147 if it
has landed): verify driver `b63`, build the default library, run
`text_stress`, `load_path`, text samples, `basic_shapes`, `batch_check`,
`scene_2d`; capture fixed-frame outputs and profile `text_stress`/UI scenes
with `tools/psp-profile.sh`; record glyph-path work/share, atlas bytes,
`.text`/anchors; archive before editing.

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
- **Driver b63 fixed.** No `tools/pspgu/` edits; use existing texture/driver
  entries.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s12/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s12_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

make -C psp-tests/profile/text_stress clean && make -C psp-tests/profile/text_stress NATIVE=1
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/scene_2d NATIVE=1          # check the Makefile's arm flags first
# text samples: build per psp-tests/samples/Makefile.inc; include a fixed-frame capture arm
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), `src/platforms/rlpsp_light2d.*`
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

- [ ] Lane A/B free; driver `b63` verified; baseline library hash, `.text`
      anchors, `text_stress`/`load_path`/text captures and profiles archived.
- [ ] `text_stress`, `load_path`, `basic_shapes`, `batch_check`, `scene_2d`
      and at least one text sample build/run on Lane B.
- [ ] P7-S10 (148) emitter interface available (or a stable hook agreed); if
      147/131 have not landed, record the baseline separately.
- [ ] P15-S3 font format/spec is available to read; if P15-S3 is not
      implemented yet, T3 is marked `blocked` by P15-S3 and T1/T2/T4 proceed.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, glyph-path audit and profile.** On Lane B at `d1a211ca9` (and with 147 if present) verify driver `b63`, build current library; run `text_stress`, `load_path`, text samples, `basic_shapes`, `batch_check`, `scene_2d`; capture fixed frames/hashes; profile `text_stress`/UI with `tools/psp-profile.sh`; record glyph-path work/share, `DrawTextEx` symbols, atlas/VRAM/RAM, `.text`/anchors. | `todo` | baseline tables/captures/profiles archived; no code change | `/home/psp/evidence/p7s12/t0-*` |
| T1 | **Direct glyph-run emitter.** Emit a whole string/line as direct glyph quads into the Sprint 148 native emitter (no per-glyph generic `rlBegin`/state calls), including scale/spacing/tint and run chunking; keep rotation/`DrawTextPro` and edge cases on the existing path or match them exactly. Preserve glyph order and batch flush boundaries. | `todo` | all text gate captures identical; one run per line/string matches current draw/bind counts or better; `text_stress` work/µs-glyph reduced (target ≥15 % or recorded residual) | logs/captures |
| T2 | **Flat glyph table and precomputed metrics.** Build a flat codepoint→glyph record (UV rect, offset, advance, atlas page) with a fast ASCII/Latin-1 table and immediate fallback for other Unicode; hoist scale/advance/UV math out of the per-glyph loop; keep existing layout/measurement caches correct and bounded; invalidate on font/texture/size change. | `todo` | identical output for ASCII/Latin-1/Unicode/newlines/tabs/spaces/empty strings; no per-frame allocation; lookup/emission profile share falls | probe/logs |
| T3 | **Cooked fixed bitmap font path.** Consume PSPA1 `kind=5` (glyph table + nested atlas, pre-swizzled CLUT4/T8) through the P15-S3 loader/sibling hook or an additive `PSP_LoadFontCooked` entry; install atlas directly in VRAM, skip runtime TTF rasterization/atlas packing for that font; keep `LoadFontEx`/default TTF behavior in the standard build; measure VRAM/RAM and font load time. | `todo` | cooked font renders byte-identically to the equivalent runtime font at the same cell metrics (or documented font-metric parity); invalid/missing sibling rejected with one warning; boot/font-atlas/load time reduced; standard fonts unchanged | probe logs, captures |
| T4 | **Retained UI text cache (opt-in).** Add a bounded cache for static strings/UI labels that stores the prepared quads/layout keyed by font+text+size+spacing+tint+position/invalidation id, with explicit invalidate/reset and a memory cap; use it in a UI sample arm; verify dynamic text paths bypass or invalidate correctly. | `todo` | static UI sample pixels identical; CPU drops for unchanged labels; cache hit/miss counters; memory bounded and leak-free | probe logs, captures |
| T5 | **Gates, memory and layout.** Run full gate matrix (`text_stress`/`load_path` fixed captures, text samples, `basic_shapes` 284/capture, `batch_check` capture, `scene_2d`, showcase hashes, storm capture/hash, `blend_gate` if touched); heap/leak/no per-frame allocation; `.text`/anchors; Lane A 32 MB boot/run; control → change → control timings. | `todo` | all default gates 0 diff; heap/leak clean; Lane A PASS; controls recorded | evidence |
| T6 | **Adoption, docs and close.** Decide default/opt-in for emitter/table/cooked font/retained cache from measured evidence; update Phase 7 page, `memory-map.md` §7/§8/§15 (and font notes), `recipes` if a verified technique emerges, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; decisions recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | all text captures and 2D gates byte-identical by default; cooked font parity recorded | — | — |
| text CPU | `text_stress` work/µs-glyph reduced vs T0 (target ≥15 % on remaining path) or documented residual | — | — |
| font/load | font-atlas/load path reduced; no runtime TTF rasterization on the cooked path | — | — |
| frame/memory | no per-frame allocation; caches bounded/leak-free; Lane A 32 MB PASS | — | — |
| layout | `.text` size/anchors recorded per arm; no unexplained hot-address shift | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | text_stress, load_path, text sample | work, µs/glyph, load ms, hashes | | |
| change | | text_stress, load_path, text sample | work, µs/glyph, load ms, hashes | | run emitter |
| change | | UI sample small/large text | work, cache hit, memory | | retained cache |
| control again | | text_stress, load_path, text sample | work, µs/glyph, load ms, hashes | | |

## 8. Exit criteria

- [ ] Text runs emit through the direct native path with byte-identical
      captures and exact `MeasureText*`/layout behaviour; `text_stress` work
      or per-glyph CPU is reduced or the residual is attributed.
- [ ] Flat glyph table/Unicode fallback and optional retained UI cache work
      with bounded, leak-free memory.
- [ ] Cooked fixed bitmap font path is validated/pixel-exact when P15-S3 is
      available, or recorded as blocked by P15-S3 with T1/T2/T4 delivered.
- [ ] Full gates, Lane A 32 MB check, layouts and docs strict; evidence
      archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Deeper TTF rasterization/atlas packing changes belong to Phase 15's font
  cooker/standard loader path if needed.
- Combined CPU headroom and default adoption are P7-S14 (Sprint 155).

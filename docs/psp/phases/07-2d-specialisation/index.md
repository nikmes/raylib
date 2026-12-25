# Phase 7 — 2D specialisation

| | |
|---|---|
| State | **done** — sprints 018–023; all exit criteria; cache strips measured as a null. Follow-on **P7-S7 (Sprint 133)** implemented: opt-in PSP-only 2D lightmap, driver b63; 6/7 tasks done, T5 residual = light-pass cost budget exceeded (3.55 ms vs ~1.5 ms). **P7-S9 (146) closed 2026-12-23**: solid-rect + pinned composite adopted defaults (storm 8.539→7.723 ms, −9.6 %; exact captures); 5650/downscale-3 opt-in (L8 4.126→3.009 ms; residual ~0.96 ms over 1.5 budget). **P7-S10 (148) and P7-S11 (149) closed 2026-12-24**: `PspBatch` additive opt-in API (parity PASS, second-round residual +0.18 %), direct emitter rejected (default 0), state cache opt-in (`PSP_STATE_CACHE=0`, 400→3 storm writes, pixel-exact), T2/T3 exact negatives, gates/Lane A PASS. **P7-S12 (150) closed 2026-12-24**: direct printable-ASCII glyph-run write + flat direct/scaled glyph tables (`text_stress` 1.041→0.948 ms, −8.9 %, exact captures, residual attributed to vertex writes), cooked bitmap font/profile validated (`d0969a7d`, scene `5dc6e80c`), opt-in retained UI cache (`179.4→170.0 µs`, hash exact, 29.6 KB static), Lane A 32 MB PASS. **P7-S13 (151) closed 2026-12-24**: batched additive light run + lazy begin/skip adopted defaults (exact captures; draw stage −7.4 %, z0w 3.769→0.549 ms), scissor opt-in/rejected, baked static lightmap additive opt-in (exact pixels, lifecycle delta 0, per-frame slower +0.891..+1.412 ms recorded negative), gates/Lane A PASS. **P7-S14 (155) closed 2026-12-25**: combined default verified exact across the full gate matrix and fallback controls; headroom/memory/load report published (`show2d` 10.19 ms, bunnymark M1 3.29 ms, storm 7.52 ms, text 15.74 ms at 60 fps); libs `cf75fa50…`/`d61e1e8a…`; Phase 7 done. |
| Depends on | Phase 5 or 6 (batching and texture residency in place) |
| Exit criterion | text submissions scale with atlas runs, not glyph count; tile maps with atlas runs, not tile count |

## What this phase is about

The generic batcher handles "many sprites sharing state". This phase handles the four workloads that dominate
real 2D games and have their own traps: text, tile maps, shapes and particles. Each gets a fast path that
removes work *before* vertices are generated — the cheapest vertex is the one never built.

## What has to be true before starting

- [x] Batching works; submissions already scale with state runs
- [x] Counters can separate logical objects from submissions
- [x] A representative workload per category exists (a UI screen, a tile map, a particle emitter) — sprint 018's
  `scene_2d`

## Tasks

- [x] **Text**: accumulate consecutive glyphs of one atlas into a single run; no per-glyph bind — sprint 019:
  1 draw and 1 bind per run at 63/548/1,637 glyphs, work −44/−51/−54 %
- [x] **Sprites**: reject fully offscreen sprites before generating vertices; fast path for unrotated and
      uniformly scaled; optional horizontal slicing for large sprites if cache benchmarks justify it — sprint 021:
  cull at `DrawTexturePro`/`DrawRectanglePro`, 20k→10k vertices at 50 % off-screen, work −27.8 %; sprites already
  2 vertices each. Slicing is the 020 window path
- [x] **Tile maps**: draw per atlas/state run, not per tile; verify against a large map — sprint 020: 28 tiles over
  a 1024-wide atlas are 8 window draws, not 28; two-texture reference needs 8 binds
- [x] **Shapes**: keep the shapes texture bound across consecutive calls; batch rectangles, triangles and lines
  into separate compatible runs — sprint 021: 3-vertex triangles, 10,000→7,000 vertices, 4→3 draws, median
  33.4→16.7 ms; binds 1/frame, not per shape
- [x] **Particles**: one dynamic vertex stream per texture run, double or triple buffered; measure simulation
  cost separately from rendering — sprint 022: 1 draw at 2,000, direct stream −28.6 %, simulation separate
- [x] Cache glyph layout where raylib semantics allow it (no re-shaping per frame) — sprint 019 layout cache
- [x] **Texture limit audit**: find every 2D path that can exceed 512×512 (large sprites, tile sheets, UI
      backgrounds) and slice it into 512-pixel windows with `tbw` set to the full texture stride — audit in sprint
      018, window probe/upload/split in sprint 020
- [x] **Texture-cache measurement**: per draw, record atlas footprint, atlas-run length and strip width
      (16/32/64/128 px); measure with a repeated draw as well as a single one, so reuse is visible — sprint 023:
  natural 480 px is fastest at both repeats; strips are a measured null and are not adopted
- [x] **Bind audit**: assert one texture bind per atlas run in the frame counters; a glyph or tile causing a
      bind is a bug, not a slowdown — 019/021/022: binds are per run, not per glyph/shape/particle
- [x] **Boot-time 2D VRAM budget**: log free bytes and largest block after fonts/UI/hot atlases are resident;
      fail loudly rather than evict or upload mid-frame — sprint 018, repeated in every later scene

## What we already know

- `rtext.c` draws every glyph through `DrawTexturePro`; at the API level that is one bind/unbind pair per glyph.
  **Sprint 018 measured the PSP boundary:** the batcher defers `rlSetTexture`, so 63/548/1,637 glyphs each produce
  **one draw and one bind per run**, not per glyph. Sprint 019 then removed the per-glyph CPU cost: run-batched
  `DrawTextEx`, an O(1) glyph lookup and a keyed layout cache cut 1/8/24 lines from 1.226/6.827/19.680 to
  **0.686/3.350/9.069 ms**. The remaining cost scales at ~5.5 µs/glyph and the 4,096-vertex cap adds a second
  draw only above ~2,048 glyphs (32 lines: 2 draws, 11.977 ms).
- `rshapes.c` is already forced off the shapes-quads path on PSP in the 5.5 port; that guard has a reason and
  must be understood before it is removed
- Text and sprites both need the **unsigned 16-bit TEXCOORD** rule respected: negative or zero-centred UVs wrap
- The reference engine's `MAX_BUNNIES 50000` was unreachable in practice because ~96 KiB per flush against a
  2 MiB list capped it around 21 flushes — capacity planning is part of this phase, not an afterthought

## VRAM facts that bind the 2D paths

Allocator design belongs to [Phase 6](../06-textures-vram/index.md). What follows is only what a text, sprite, tile-map
or particle path has to assume about the memory it samples from. These facts come from the GE documentation,
the PSPSDK headers and the local engines; none of them has been re-measured by our protocol yet.

| fact | number | consequence for this phase | tag |
|---|---|---|---|
| Largest texture the GE samples | **512 × 512** | anything larger must be drawn as 512-pixel windows; `tbw` stays the full sheet stride so rows do not wrap | `[external: blueprint §16.7]` |
| Texture dimensions | power of two; `tbp` 16-byte aligned; `tbw` block-aligned | atlas padding is part of the VRAM budget, not an implementation detail | `[public: pspgu.h]` |
| Textures in main RAM | legal, but "huge speed penalty" | font and UI atlases belong in VRAM; only large or streamed sheets go to main RAM | `[public: pspgu.h]` |
| VRAM texture binding (local engines) | bound with swizzle set: `sceGuTexMode(fmt, mips, 0, 1)`; `sceGuTexSync()` before reuse | a slot that is rewritten while the GE may still sample it needs a sync, not hope; unswizzled VRAM access is legal but wastes the cache | `[source scan: openTRI triTexman.c; swizzle is a choice, not a hardware requirement]` |
| `sceGuTexImage` | emits a TEXFLUSH | cache the last bind; one bind per atlas run, never per glyph or tile | `[external: blueprint §16.7]` |
| Texture cache | **8 KiB**, coherent with nothing; only `sceGuTexFlush` empties it | keep the sampled footprint per triangle small; a changed texture needs a flush | `[external: blueprint §16.5/§16.7; not in the headers]` |
| Cache granularity | 16-byte × 8-row swizzle block = **128 B** | swizzling turns eight 16-byte reads into one line; unswizzled sheets cannot use the cache properly | `[derived from blueprint §16.7]` |
| Cache footprint of common sizes | T8 64×64 = **4 KiB**, T8 128×128 = **16 KiB**, 5551 480×272 = **255 KiB** | a 128×128 T8 texture alone is twice the cache; a full-screen 16-bit sprite is ~32× it | `[derived; sizes = w × h × bpp]` |
| Full-width band at 480 px | 480 × 2 B × 8 rows = **7,680 B** | one 8-row band of a full-width 5551 texture nearly fills the cache, leaving no room for a second | `[derived]` |
| Writing EDRAM from the CPU | kuseg0 is cached; use the uncached alias or write back the exact range | PGE and openTRI write swizzled data through the `0x40000000` alias; PSPRuntime writes cached and then calls `sceKernelDcacheWritebackInvalidateAll()` | `[source scan: PGE pgeTexture.c, openTRI triTexman.c, PSPRuntime texturemanager.cpp]` |
| VRAM ownership under pspGL | first-fit allocator in `pspgl_vidmem.c`, with eviction, migration and compaction | until phase 5/6 replaces it, any VRAM measurement includes pspGL's policy; its own accounting is `__pspgl_vidmem_avail()` | `[source scan: pspgl_vidmem.c]` |

The last two rows are the ones most likely to mislead a measurement: an upload that looks free may simply have
been absorbed by pspGL, and a "cache-friendly" strip may only be moving the same compulsory misses around.

### Atlas budget for a 2D frame

With 16-bit framebuffers and the depth buffer, **1,261,568 B** remain in VRAM. A native 2D backend has no use
for depth (see [Phase 5](../05-native-gu-backend/index.md)), so dropping it returns **278,528 B** and leaves
**1,540,096 B** — the number a 2D-only layout should start from. All values below are POT, 16 bpp-equivalent
sizes; allocator rounding (512-byte blocks) and any render targets are extra.

| atlas | 5551 / 4444 | T8 + CLUT | T4 + CLUT |
|---|---:|---:|---:|
| 128 × 128 | 32,768 B (46) | 16,384 B (94) | 8,192 B (188) |
| 256 × 256 | 131,072 B (11) | 65,536 B (23) | 32,768 B (47) |
| 512 × 512 | 524,288 B (2) | 262,144 B (5) | 131,072 B (11) |

Parenthesised counts are how many fit in 1,540,096 B. A representative 2D set — one 512² T8 font atlas, one
512² T8 tile sheet and one 512² T4 sprite sheet — is **640 KiB**, leaving **864 KiB** for hot swaps and a
second sheet. `[derived]` The practical read: T4/T8 is not a micro-optimisation here, it is what makes a
working set fit at all.

## Candidate recipes (unverified)

These are techniques read from working GU engines and checked against the headers, but **not yet run through
our device protocol**. Under the project's rule in §13 of `memory-map.md` they are hypotheses, not recipes; do
not promote one to `docs/psp/recipes/` until a sprint has exercised it on the PSP-1000.

### R1 — Split oversized art into 512-pixel windows

Any sprite, tile sheet or background wider or taller than 512 px is drawn as separate windows of at most
512×512. Each window keeps `tbw` equal to the full sheet stride and offsets its UVs by the window origin, so a
sample never leaves the legal window and rows never wrap.

- **Why**: the GE samples at most 512×512 per `sceGuTexImage`.
- **Watch**: a window is a separate draw and therefore a separate state run; sort windows with the rest of the
  atlas runs rather than emitting them per object.
- **Verify**: a 1024×1024 test sheet at 1:1, pixel-compared across every seam; then an oversized sprite crossing
  all four windows.

### R2 — Use cache-sized strips only where texels repeat

Strip width does not reduce compulsory misses for a texture drawn once at 1:1 — every texel is read once either
way. It pays when the same texels are sampled repeatedly (tiled backgrounds, repeated sprites, minified
art), because a smaller working set can survive between draws. The blueprint recommends 32–64 px vertical
strips; openTRI independently blits mip levels in 32-texel slices with the comment "maximizing the use of the
texture-cache". Neither is a 2D-sprite measurement.

- **Why**: 8 KiB cache versus 16 KiB for one 128×128 T8 texture; a 480-wide band is 7,680 B.
- **Watch**: to get reuse, sort by strip across draws (all sprites' strip 0, then strip 1); slicing one sprite
  in isolation only changes the order of the same misses.
- **Verify**: 16/32/64/128 px variants, single draw and repeated draw, same pixels, frame time and a cache
  counter if one exists. Adopt a width only if the repeated-draw case moves.

### R3 — One POT atlas per font, glyphs batched into runs

Pack a font into one 512²-max atlas, T4 or T8 with a CLUT, and emit consecutive glyphs of that atlas as one
run. T4 uses a 16-entry CLUT (`sceGuClutLoad(2, ...)`), T8 a 256-entry one (`sceGuClutLoad(32, ...)`); the CLUT
is loaded on the bind, so a per-glyph bind pays it per glyph.

- **Why**: a 512² T8 glyph atlas is 256 KiB, a T4 one 128 KiB; a 128×128 T8 atlas is 16 KiB, already twice
  the cache. `rtext.c` calls `rlSetTexture` per glyph through `DrawTexturePro`, but the PSP batcher defers the
  bind; sprint 018 measured one bind per atlas run, not per glyph.
- **Watch**: the font atlas and the shapes texture may share an id in 6.5-dev (see sprint 007); do not split
  them accidentally and turn one run into two.
- **Verify**: submissions equal font runs, not glyph count; short labels and a paragraph; screenshot identical
  to the per-glyph path.

### R4 — Split residency: static UI in VRAM, streamed art in main RAM

Reserve VRAM for fonts, UI, particle textures and a small hot set; leave large world or streamed sheets in main
RAM even though sampling them is slower. Any VRAM slot rewritten while the GE may sample it needs
double-buffering or `sceGuTexSync()` first.

- **Why**: only ~1.26 MiB free with depth (~1.47 MiB without), and a single 512² 5551 sheet is 512 KiB. A
  too-large working set turns every frame into eviction.
- **Watch**: pspGL's allocator may migrate or compact a buffer that our code believes is resident. Do not pin
  addresses across frames before phase 5 owns the allocator.
- **Verify**: boot-time map, zero evictions in a scenario whose working set fits, stable frame over a five-minute
  run.

### R5 — Swizzle directly into the destination

Write swizzled texels straight into the final VRAM block through the uncached alias (or a cached buffer followed
by `sceKernelDcacheWritebackRange` over exactly that range). Do not allocate a staging block, swizzle into it and
copy, and do not invalidate the whole D-cache in a steady frame.

- **Why**: PGE's `pgeTextureSwizzle` allocates a second VRAM block, swizzles into it and frees the first;
  PSPRuntime swizzles into a cached buffer then calls `sceKernelDcacheWritebackInvalidateAll()`. Both are
  avoidable at load time and unacceptable per frame.
- **Watch**: `sceKernelDcacheWritebackRange` is in `psputils.h`; the `0x40000000` alias is the practical
  uncached path used by both local engines.
- **Verify**: texture bytes identical after upload, no whole-cache call in a frame trace, MB/s measured by
  format.

## Exit criteria

- [x] text: submissions proportional to atlas runs, measured on short labels and paragraphs — 018 baseline
      already 1 draw/run at 63/548/1,637 glyphs; 019 kept that and cut work 44–54 %
- [x] tile map: submissions proportional to atlas runs on a map large enough to matter — 28 tiles over a
      1024-wide atlas are **8 window draws**, not 28, with one bind; two-texture reference needs 8 binds
- [x] particles: one submission per compatible system, CPU simulation cost measured separately — 022: 1 draw at
  2,000 (4,000 vertices), 2 at 2,049; simulation 0.14–1.10 ms separate
- [x] every 2D path that can exceed 512×512 renders correctly through window slicing, seams included — 1024×128
      and 128×1024 are byte-identical to their pre-sliced references; rotated triangles clipped
- [x] texture-cache behaviour measured, not assumed: a strip width is adopted only if the repeated-draw case
      moves, and the working set per draw is recorded — 023: natural 480 px fastest; strips null
- [x] no mid-frame texture upload or eviction in a representative UI, tile-map and particle scene — every
  018–023 run reports 0 evictions/reloads/failures
- [x] boot-time 2D VRAM map printed, with fonts/UI/hot atlases resident and the largest free block recorded —
  018 `BUDGET` line; cache scene 392,704 B free with the 480×256 texture
- [x] no visual regression in the samples, screenshots compared — 018–022 captures match; gate `b69830b8…`;
  `basic_shapes` 284 colours

## Sprints and features

The phase is closed: P7-S1–P7-S6 (018–023) are done. The renderer paths are measured and the phase exit table is
filled below; the strip experiment is a recorded null. Follow-on sprints: P7-S7 (133) opt-in 2D light-like effects (implemented, T5 cost residual), P7-S9 (146) **closed** 2026-12-23 (solid-rect + pinned composite adopted; 5650/downscale-3 opt-in), P7-S10 (148) **closed** 2026-12-24 (direct emitter rejected, additive `PspBatch` opt-in), P7-S11 (149) **closed** 2026-12-24 (state cache opt-in, T2/T3 exact negatives), P7-S12 (150) **closed** 2026-12-24 (glyph-run write + flat/scaled tables, cooked font validated, opt-in retained UI cache; −8.9 % text_stress, exact captures), P7-S13 (151) **closed** 2026-12-24 (BATCH=1/SKIP=1 adopted, scissor opt-in, bake additive opt-in exact/slower), and P7-S14 (155) **closed** 2026-12-25 (combined default verified exact on the full gate/fallback matrix, headroom/memory/load report, upstream-diff audit). Phase 7 is done.

| sprint | scope | state |
|---|---|---|
| [P7-S1 — 018 — Corpus, counters and boot budget](../../sprints/018-phase7-corpus-and-budget.md) | `scene_2d`: text, tiles, particles, shapes, mixed; boundary counters; boot VRAM map; 512-pixel audit | **done** |
| [P7-S2 — 019 — Text work: submission, lookup and the 512 atlas limit](../../sprints/019-phase7-text-work.md) | `walk`/`direct`/`api` attribution, glyph lookup cache, run-batched `DrawTextEx`, layout cache, PSP atlas guard, cap boundary | **done** — text −44/−51/−54 %, pixels identical, gate 0, >512 font atlas rejected |
| [P7-S3 — 020 — Tile maps and 512-pixel windowing](../../sprints/020-phase7-tilemap-and-windowing.md) | window probe, `tbw`≤1024 upload, draw-time window split, oversize scenes, wide tile atlas, seam parity | **done** — swizzled windows proven, 1024 uploads, 2/4 window draws, byte-identical to the pre-sliced refs |
| [P7-S4 — 021 — Sprites and shapes](../../sprints/021-phase7-sprites-and-shapes.md) | offscreen rejection for axis-aligned draws; 3-vertex triangle path; bind/run audit | **done** — cull 20k→10k vertices (−27.8 %), triangles 6k→3k, shapes median 33.4→16.7 ms, gate 0 |
| [P7-S5 — 022 — Particles](../../sprints/022-phase7-particles.md) | one stream per texture run, api/direct probe, 2,049/4,000 cap and arena, tear audit | **done** — direct −27.6 %/−28.6 %, 1 draw at 2,000, 2 at 2,049, captures identical, gate 0 |
| [P7-S6 — 023 — Cache strips, regression, close](../../sprints/023-phase7-cache-strips-and-close.md) | 16/32/64/128/480 px strip A/B on single and repeated draws; full regression; phase exit table | **done** — natural order fastest, strips null; 018–022 regression, gate 0, `basic_shapes` 284 |
| [P7-S8 — 134 — Storm-street demo hotpaths](../../sprints/134-phase7-storm-demo-hotpaths.md) | **closed 7/7**: cull transform cache (−1.45 ms), pinned no-copy sprite batch (−1.94 ms), demo culling/trig/16-bit audio (−3.52 ms); work **15.36 → 8.45 ms (−45.0 %)** default, 7.97 ms TRIG_VFPU; VSYNC=1 59.6 fps; all gates/captures identical | done |
| [P7-S7 — 133 — 2D light-like effects](../../sprints/133-phase7-2d-light-effects.md) | Opt-in PSP platform module (`rlpsp_light2d`): additive glow fallback, half-res colour-only lightmap with multiply composite; driver b63 adds multiply blend pair, RTT filter, sub-64/odd-size targets, alpha-target gate (unsupported on GE), colour-only depth detach, clear-list ordering; zero core raylib diff | **done except T5 cost residual** — light2d normal/fallback PASS, demo 60 fps, all gates pass; light pass +3.55 ms at 8 lights vs ~1.5 ms budget |
| [P7-S9 — 146 — 2D solid-rect fast path and light composite](../../sprints/146-phase7-2d-solid-rect-and-light-composite.md) | **closed 2026-12-23** — cached-UV solid-rect emitter + pinned composite adopted defaults (exact captures; storm work 8.539→7.723 ms, profile `DrawRectanglePro` 53.2→47.7 %); 5650 target and downscale-3 opt-in (L8 4.126→3.009 ms, probe PASS; residual +2.464 ms at 8 lights vs ~1.5 ms budget); all gates/checksums/fallbacks exact; Lane A 32 MB PASS | closed |
| [P7-S10 — 148 — 2D direct quad emitter and PspBatch API](../../sprints/148-phase7-2d-direct-emitter-and-batch.md) | **closed 2026-12-24** — direct 16-bit emitter arm rejected (MODE=1 14.108 vs 13.267 ms, default `PSP_2D_DIRECT=0`); additive key-sorted `PspBatch` API parity PASS, 7,000 sprites second-round residual +0.18 %; exact gates, Lane A PASS, `PSP_BATCH=0` fallback fixed | closed |
| [P7-S11 — 149 — Native 2D state block and call-surface trim](../../sprints/149-phase7-native-2d-state-block.md) | **closed 2026-12-24** — `PSP_STATE_CACHE=0` opt-in cache; probe pixel-exact `32ef8465`, emitted 60→54 (2D) and 400→3 (storm); CPU neutral (−0.16 %); T2/T3 exact negatives; exact gates, Lane A PASS | closed |
| [P7-S12 — 150 — Text glyph-run emitter and cooked bitmap font](../../sprints/150-phase7-text-run-and-cooked-font.md) | **closed 2026-12-24** — direct printable-ASCII glyph-run write + `directIndex` flat table + 8-slot scaled metrics (`text_stress` 1.041→0.948 ms, −8.9 %, residual vertex-write attributed; all text captures exact); PSPA1 cooked bitmap font/profile validated (`d0969a7d`, raw identical, scene `5dc6e80c`); opt-in `PSP_TextCache*` static create/replay cache (same-binary 179.4→170.0 µs, hash `c0fc3866`, 29.6 KB static, no heap); Lane A 32 MB PASS; `PSP_BATCH=0` builds | closed |
| [P7-S13 — 151 — 2D light batching and static lightmap bake](../../sprints/151-phase7-light-batching-and-bake.md) | **closed 2026-12-24** — batched additive light run + cull (`PSP_LIGHT2D_BATCH=1` adopted, draw 39.3→36.4 µs), lazy begin + identity-ambient skip (`PSP_LIGHT2D_SKIP=1` adopted, z0w 3.769→0.549 ms), scissor opt-in/rejected; additive `PspLight2DBake` opt-in exact (probe all PASS, SHOTHASH exact, cycles delta 0) but slower (+0.891..+1.412 ms, negative recorded); all gates/Lane A exact, final lib `94b79eaf…` | closed |
| [P7-S14 — 155 — 2D hotpath integration, CPU headroom and combined adoption](../../sprints/155-phase7-hotpath-integration-and-headroom.md) | **closed 2026-12-25** — combined defaults across 145–154 verified byte-identical on the full gate/fallback matrix; headroom/memory/load report (60 fps free: show2d 10.19, bunnymark M1 3.29, storm 7.52, text 15.74 ms); upstream-diff audit bounded; Lane A 32 MB PASS | closed |

The strip experiment may be a null result (R2 predicts it may be); the phase close and the full regression still
run in 023, so it does not collapse into 022.

R1–R5 above are **candidate** recipes. A sprint that exercises one on the PSP-1000 should record the device
numbers here and then promote the verified technique to `docs/psp/recipes/`; until then they stay hypotheses.

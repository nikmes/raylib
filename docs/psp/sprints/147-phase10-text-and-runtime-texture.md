# Sprint 147 (P10-S61) — Text residual and runtime texture upload

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) (profiling follow-up wave) |
| Sprint | P10-S61 |
| Branch / base commit | `master` @ `626a0c657` (upstream sync + P7-S9 close; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; default native library |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | library rebuild; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** Sprint 131 removed the largest text and texture-upload wins:
per-font glyph cache, fast glyph lookup/emission (`text_stress` 2.459→**1.277
ms/frame**, −48.1%), font-atlas packing/upload (`font_atlas` 52.026→**39.632
ms**, `main_stall` 109.1→88.6 ms), exact LZ77 copies + direct-shadow swizzle
+ contiguous update copy (`texture_stress` 4.021→**3.333 ms/frame**, −17.1%,
PNG decode+upload 16.573→**13.910 ms**). Remaining shares from Sprint 130/131
are:
- `text_stress`: `DrawTextEx` **41.7%**, `memcpy` **29.6%** of user samples.
- `texture_stress`: `memcpy` **32.2%**, `stbi__parse_zlib` **23.3%**, remaining
  upload/copy work; `load_path` PNG decode 6.25 ms + upload ~7.6 ms each.
- `tex_update` full update loop median ~7.97 ms per update in the old probe;
  runtime `UpdateTexture` cost matters for dynamic textures while static
  assets move to cooked PSPA1 via P15-S1..S3.

This sprint removes the remaining avoidable text-path and texture-copy costs
with exact pixel gates, without duplicating Phase 15's cooked-asset work.

**Read before acting**, in this order:

1. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md) and
   [Sprint 131 §8.2 T2/T3/T5](131-phase10-profiling-followups.md) — profiles,
   exact wins and remaining `memcpy`/`DrawTextEx` shares.
2. Phase 15 sprints 137–139 — cooked texture loader boundary (do not duplicate;
   runtime `UpdateTexture`/stress stays here).
3. `src/rtext.c` (`DrawTextEx`, `drawGlyphQuad`, `textGlyphCacheEnsure`,
   glyph index cache), `src/platforms/rlpsp_batch.h` (`rlPspPushVertex`,
   `rlpspPushGlyphQuad`), `src/platforms/rcore_psp.c` (batch flush/slot commit),
   `src/rtextures.c` (image/PNG load, `UpdateTexture`),
   `tools/pspgu/gl_texture.c` (`uploadTexelsFused`, `uploadShadowToVram`,
   `glTexSubImage2D`, band/copy path), `tools/pspgu/gl_texture` shadow logic,
   `src/external/stb_image.h` (exact copy sites already touched in 131).
4. Probes/samples: `psp-tests/profile/text_stress`, `texture_stress`,
   `load_path`, `pad_api`, `tex_update`, `psp-tests/basic_shapes`,
   `batch_check`, `psp_showcase`, docs profiling guide.
5. `docs/psp/memory-map.md` §7/§8/§9 (texture upload/VRAM/cache traps).

**First action.** Run T0 baseline on Lane B: rebuild current library, run
`text_stress`, `texture_stress`, `load_path`, `pad_api`, `tex_update`
(plain build and `PSP_PROFILE_SELF=1` sampled with `tools/psp-profile.sh`),
record captures/raw outputs, work/RAM and top symbols; use `--wrap=memcpy`
or the existing profile counters to attribute the remaining `memcpy` callers
before editing.

**Hard rules.**

- **Exact pixels.** `text_stress`, `pad_api`, `load_path`, `texture_stress`
  fixed-frame captures, `basic_shapes` 284/capture, `batch_check` capture,
  `psp_showcase` hashes/captures must be byte-identical for any default change.
- **No runtime behavior change.** `DrawTextEx` positioning/advance/coverage,
  font metrics, `UpdateTexture` texel results, format conversion, swizzle/band
  logic, residency shadow/reload and VRAM allocation must be unchanged.
- **No new dependency/API.** Keep using raylib allocators, stb_image/raw copy
  code and existing driver entries; driver `b63` unchanged (stop and record a
  driver follow-up if unavoidable; do not take `b64`).
- **Memory discipline.** No per-frame heap allocation; text/glyph caches stay
  bounded; 32 MB Lane A boot/load check must pass (`RAM free 782,336` baseline
  or better); do not shrink cache correctness.
- **Profiling hygiene.** Sampled builds are attribution-only; timing rows use
  plain builds, control→change→control, same lane/clocks/build hash; note
  build-layout spread and record `.text` size/anchors for text changes.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p10s61/`. Do not touch 2D light/rect
  paths (P7-S9), 3D culling (P10-S60), asset cookers (P15-S4), audio.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p10s61_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"
make -C psp-tests/profile/text_stress clean && make -C psp-tests/profile/text_stress NATIVE=1
make -C psp-tests/profile/texture_stress clean && make -C psp-tests/profile/texture_stress NATIVE=1
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1
make -C psp-tests/pad_api clean && make -C psp-tests/pad_api NATIVE=1
make -C psp-tests/tex_update clean && make -C psp-tests/tex_update NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
# sampled arms (T0/profile): add PSP_PROFILE_SELF=1; run with tools/psp-profile.sh
./tools/psp-lane.sh --lane b lock --purpose "P10-S61 text and runtime texture residual"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <probe>.prx 18
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Done means** §8, with evidence in each task row.

## 1. Objective

Reduce the remaining text-path CPU (`DrawTextEx`/residual `memcpy`) and
runtime texture upload/copy costs on the exact gate workloads while keeping
all captures byte-identical, no new allocations/leaks, and no regression to
font-atlas/load baselines. Measurement targets: `text_stress` and
`texture_stress` work reductions where possible (or explicit negatives with
attribution), `tex_update` cost documented/reduced, Lane A 32 MB stable.

## 2. Why now

Sprint 131 closed the largest text/upload wins but left these residual shares;
with static art moving to the asset cooker (Phase 15), runtime `DrawTextEx`
and `UpdateTexture` are the remaining library-owned CPU costs seen in real UI
and dynamic-texture workloads. The profiling tooling and baseline gates are
already in place.

## 3. Scope

**In:** `src/rtext.c` (text emission/lookup/measure hot paths only),
`src/platforms/rlpsp_batch.h` (glyph/vertex write helpers),
`src/platforms/rcore_psp.c` (batch flush/commit if a copy remains),
`src/rtextures.c` (`UpdateTexture`/PNG copy side), `src/external/stb_image.h`
(exact copies/inflate integration already patched), probes/tests, docs/results.

**Out:** cooked texture loader/PSPA1 (P15-S1..S3), changing `stb_image`
decompression algorithm semantics/quality, GPU-driver feature work
(`tools/pspgu/*`, including `gl_texture.c` upload/shadow loops — driver `b63`
is fixed; if the attribution lands there, stop and record a new-driver-number
follow-up), text shaping/RTL (not supported), new public APIs, 2D lighting/rect
(P7-S9), 3D/audio work.

## 4. Preconditions

- [ ] Lane A/B free; baseline library/archive hashes and all gate
      captures/raw files archived.
- [ ] `text_stress`, `texture_stress`, `load_path`, `pad_api`, `tex_update`
      build/run on Lane B; `tools/psp-profile.sh` available.
- [ ] Current repo headers staged in `$PSPDEV/psp/include` before finding
      `raylib.h`/`rlgl.h`/`platforms/` (`PspLight2DTarget.format`, `rlpsp_batch.h`).
- [ ] `PSP_LARGE_MEMORY=0` for sample/probe builds; default flags recorded.
- [ ] Profiling tooling: `PSP_PROFILE_SELF=1` builds of `text_stress`,
      `texture_stress`, `load_path`, `pad_api` report `host0:/sampler/app.txt`;
      `tex_update` is plain timing only (tight no-yield loop prevents sampler).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, attribution and copy audit.** Run plain captures/work for `text_stress`, `texture_stress`, `load_path`, `pad_api`, `tex_update`, `basic_shapes`, `batch_check`, `psp_showcase`; sample text/texture/load workloads with `PSP_PROFILE_SELF=1` and `psp-profile.sh`; use `--wrap=memcpy`/existing counters or objdump call sites to identify the remaining `memcpy` callers in text and upload paths; record `.text` size/anchors. | `todo` | baseline tables/captures and `memcpy` caller table recorded; no code change | `/home/psp/evidence/p10s61/t0-*` |
| T1 | **Text emission/decoding fast path.** Optimize `DrawTextEx` hot loop: ASCII fast path to skip UTF-8 decoding/codepoint branches for common text, hoist cache/index lookups out of the per-glyph loop, cache glyph advances/UVs/scales, precompute positions/padding; keep output identical for ASCII/Latin-1/newlines/tabs/spaces and fallback for arbitrary Unicode. Record text_stress work and profile; target ≥15% work reduction or documented bound. | `todo` | fixed text/pad/load captures byte-identical; `text_stress` work/profile improved or negative recorded; `.text`/anchors checked | logs/captures |
| T2 | **Residual `memcpy` removal.** Using the T0 caller attribution, remove avoidable copies in the text/batch path (e.g. glyph quad staging, slot/list commit, `rlPspPushVertex`/batch buffer copies, per-glyph state copies) with exact state semantics; add counter/wrap verification that the targeted caller copy count/work drops. If the remaining `memcpy` is an inherent texture/payload move, document it and its share. | `todo` | target caller copy counts reduced; text/pad/load captures identical; Studio user share for `memcpy`/`DrawTextEx` moved | before/after profile + counters |
| T3 | **Runtime texture upload/copy optimization (library side).** Using T0 attribution for `texture_stress`/`load_path`/`tex_update`, optimize library-side exact copies in `UpdateTexture`/PNG-to-image path (wider aligned copies, split contiguous rows/regions, redundant shadow copy only where residency semantics allow, trim per-band overhead) and assess uncached/DMA options only if safe with exact results and cache rules. Driver-internal `gl_texture.c` upload/shadow loops (`uploadTexelsFused`/`uploadShadowToVram`) stay fixed under `b63`: if the remaining copy is there, stop and record a driver-number follow-up. Keep residency reload/eviction behavior intact; measure `texture_stress`, `tex_update`, PNG decode+upload and load_path zones; target measurable reduction or documented negative. | `todo` | texture/load captures identical; tex_update/texture_stress/load zones measured control→change→control; replay/reload/residency tests pass; driver residual recorded if applicable | logs/captures |
| T4 | **Gates, memory and 32 MB check.** Run full gate matrix (`basic_shapes` 284, `batch_check`, `psp_showcase` hashes/captures, text/texture/load/pad fixed captures, residency/eviction probes), heap/leak checks, `.text`/anchors, Lane A 32 MB boot/load check; record archive hashes and default/opt-in decisions. | `todo` | all gates/captures 0 diff; heap/leak clean; Lane A PASS; decisions recorded | evidence |
| T5 | **Docs, follow-ups and close.** Update phase 10 page, memory-map §7/§8/§15 if needed, profiling notes, sprint task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixels | all fixed captures/raw gates byte-identical | — | — |
| text | text_stress work reduced vs 1.277 ms or documented bound | baseline 1.277 ms (−48.1% from 2.459) | measured |
| texture/upload | texture_stress work reduced vs 3.333 ms and/or PNG decode+upload vs 13.910 ms; tex_update cost recorded | baselines 3.333 ms / 13.910 ms / ~7.97 ms update | measured |
| memory | no per-frame alloc/leak; caches bounded; Lane A RAM free ≥ baseline | Lane A baseline 782,336 free / 524,288 max | measured |
| layout | `.text`/anchors recorded; no unexplained hot-address shift | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | text_stress | work ms / profile | | plain + sampled |
| change | | text_stress | work ms / profile | | text fast path |
| control | | texture_stress / load_path / tex_update | work ms / zones | | plain |
| change | | texture_stress / load_path / tex_update | work ms / zones | | upload changes |

## 8. Exit criteria

- [ ] Text fast path and targeted `memcpy` reductions are pixel-exact, with
      measured work/profile changes or documented negatives.
- [ ] Runtime texture upload/copy improvements measured with controls, residency
      and pixel gates intact (or documented negative/bound).
- [ ] Full gates/captures unchanged, no leak/per-frame alloc, Lane A 32 MB
      passes, layout recorded.
- [ ] Docs strict updated; evidence archived; lanes free.

## 9. Result

Pending — no implementation yet.

## 10. Follow-ups

- Static asset decode/upload moves to P15-S1..S3 cooked loaders; runtime
  `UpdateTexture` remains this sprint's path.
- Any remaining zlib/inflate CPU may be a candidate for a host-side cooked
  pipeline (preferred) rather than a new inflate implementation; record if
  measured.
- Text shaping/Unicode coverage beyond the existing charset is out of scope.

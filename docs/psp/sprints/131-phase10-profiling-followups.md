# Sprint 131 (P10-S56) — Profiling follow-ups: text, trig, textures

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S56 |
| Branch / base commit | `master` @ `7c294c686` (docs on `f6a3aa780`); driver pspgu `b59` → **`b60`** (`01e4d472…`); library `9590269c…`, native `-O3`, `PSP_SinCos` / `PSP_VFPU_SINCOS=1`; audio libmeaudio default |
| Started / closed | 2026-12-15 / 2026-12-15 (closed) |
| Build number(s) | driver `b60` (`01e4d472…`); library `9590269c…`; plain timing copies plus `PSP_PROFILE_SELF=1` sampled copies; Studio sampler `17b039d8…` (committed `6fa25ce` in Studio) |
| Tasks | 6/6 done |

## 0. Handover

**Situation.** Sprint 130 closed the first whole-library profiling survey with a turnkey sampler
workflow and ranked non-rendering candidates ([Sprint 130 §8](130-phase10-whole-library-hotpaths.md#8-result)).
The highest exact-win candidates are now specified here: the per-font text glyph cache (39.1 % of
`load_path` user samples), the per-glyph text emission path (~87 % of `text_stress` user samples),
the font-atlas load path (51.8 ms of a 108.8 ms load), and PNG decode/upload (77.8 % of
`texture_stress` user samples). Trig/soft-float has the largest measured work win (2D
`TRIG_VFPU=1` work 9.668 → 3.223 ms) but moves pixels, so this sprint records its parity delta and
keeps the library default exact. Audio `stb_vorbis` decode and the 3D merged path stay out of this
sprint (audio belongs to its owner; merged-path work is a renderer architecture follow-up).

**What already works.** `tools/psp-profile.sh` (Lane lock/trap, stale sampler cleanup, app-first
sampling with `psp_selfreport.h`, `capture --samples`, `hotpaths`), `psp_selfreport.h`, the
`text_stress`/`texture_stress` fixtures, and the installed Studio sampler fixed to batch hostfs
drain writes (`17b039d8…`). Baselines from Sprint 130 on Lane B (PSP Street 333/166 MHz, driver
`b59`, library `a0381b93…`): `text_stress` plain `FRAMES=600 VSYNC=1` avg 16.679 ms/60 fps,
user 737/731 samples (`rlPspPushVertex` 36.2 %, `memcpy` 13.8 %, `GetGlyphIndex` 13.4 %,
`drawGlyphQuad` 12.6 %, `DrawTextEx` 11.1 %); `load_path` user 198/196 samples
(`textGlyphCacheEnsure` 39.1 %, `GetGlyphIndex` 9.4 %), load zones read_png 1.290, decode_png
7.743, upload_png 8.830, upload_png2 8.487, read_ttf 2.934, font_raster 18.748, font_pack 8.701,
font_atlas 51.769 ms, main_stall 108.844 ms; `texture_stress` user 1047/1068
(`stbi__parse_zlib` 29.5 %, `memcpy` 23.4 %, `uploadTexelsFused` 7.1 %, `uploadShadowToVram`
5.6 %); `pad_api` user 546/549; 2D trig `TRIG_VFPU=1` plain work 3.223 ms vs 9.668 ms.

**Read before acting** (in this order):

1. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md#8-result) — baseline tables, candidate
   ranking R1–R6 and deep-dives D1–D3; [Sprint 129 §8](129-phase10-pspgu-ceiling-levers.md#8-result)
   — the VFPU trig parity result and ceiling baselines.
2. `src/rtext.c` — `textGlyphCacheEnsure` (1262), `drawGlyphQuad` (1323), `DrawTextEx` (1379),
   `getGlyphIndexFast` (1675), `GetGlyphIndex` (1720), `LoadFontFromMemory` (538),
   `GenImageFontAtlas` (826), `LoadFontData` (630).
3. `src/platforms/rlpsp_batch.h` — `rlPspReserve` (61), `rlPspPushVertex` (194); `src/rtextures.c`
   `DrawTexturePro` (5036); `psp-tests/profile/text_stress/main.c`;
   `psp-tests/profile/texture_stress/main.c`; `psp-tests/load_path/main.c`.
4. `src/external/stb_image.h` (`stbi__parse_zlib` 4552) and `tools/pspgu/gl_texture.c`
   (`uploadTexelsFused` 261, `uploadShadowToVram` 327, `glTexSubImage2D` 1137);
   `psp-tests/samples/psp/psp_2d_showcase/main.c` trig loops and `src/rlpsp_math.h` (`PSP_SinCos`).
5. `docs/psp/profiling-with-studio.md` — the two-build rule, `tools/psp-profile.sh`, and what the
   profiler cannot see.

**Hard rules.**

- **Pixel parity is the gate for library/driver changes.** Text, font-atlas and texture changes must
  keep `basic_shapes`/`batch_check` captures byte-identical and fixed-frame captures of the sampled
  text/texture scenes byte-identical. `TRIG_VFPU` may move pixels only as an explicit opt-in arm;
  do not change the library default to libm-replacing VFPU trig in this sprint.
- **No pixel-moving default without a recorded decision.** Any arm that moves pixels is recorded as
  an opt-in with exact pixel-diff counts, work numbers and hashes; the default remains libm and the
  existing gate hashes stay unchanged.
- **Two-build rule.** Plain builds only for timing/work; `PSP_PROFILE_SELF=1` and Studio sampling
  are attribution-only and never quoted as timing.
- **One lane, one session.** Lock with `PSP_LANE_OWNER=studio-1` via `./tools/psp-lane.sh`; unlock
  on every exit path. Run `./tools/pspgu-build.sh --verify-install` before gates; rebuild the library
  and stage `libraylib.a` + headers in `$PSPDEV/psp/{lib,include}` after every library change.
- **32 MB profile matters.** Any new cache/static allocation must keep `PSP_LARGE_MEMORY=0`, boot
  on Lane A and record the RAM/BSS delta; do not adopt if it fails or starves the heap.
- **Audio files belong to the audio owner.** Do not touch `src/external/stb_vorbis.c`, `libmeaudio`
  or dirty audio files; the audio decode candidate is a separate follow-up.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P10-S56 T1"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp
./tools/pspgu-build.sh --verify-install

# library rebuild + stage when library changes
(cd src && rm -f *.o platforms/*.o libraylib.a && make PLATFORM=PLATFORM_PSP -j8) | tee /tmp/p10s56_lib.log
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

# plain timing (VSYNC=0 gives work-like avg)
(cd psp-tests/profile/text_stress && make clean && make FRAMES=600 VSYNC=0)
(cd psp-tests/load_path && make clean && make FRAMES=600 VSYNC=0 PROFILE=1)
(cd psp-tests/profile/texture_stress && make clean && make FRAMES=600 VSYNC=0)

# sampled attribution
(cd psp-tests/load_path && make clean && make FRAMES=600 VSYNC=1 PROFILE=0 PSP_PROFILE_SELF=1)
$L --lane b unlock
```

**Do not touch.** `src/external/stb_vorbis.c`, audio backends/libmeaudio, driver `tools/pspgu`
except the texture upload/swizzle functions if T5 needs an exact driver-side upload change, the
3D merged-path architecture, and any existing gate hash/capture reference files.

**Done means** §8 below, with evidence in each task row and the §7 gate matrix run on the final tree.

## 1. Objective

Implement and adopt at least one pixel-identical library/text-path optimisation with measured work
gain, and bound or record each of the remaining Sprint 130 candidates: per-font glyph cache,
per-glyph text emission/lookup, font-atlas load, trig/soft-float parity-adoption evidence, and PNG
decode/upload. Every adopted change passes the existing pixel gates plus new fixed-frame text and
texture captures; no library default moves pixels; no audio or 3D merged-path code changes.

## 2. Scope

**In:** `src/rtext.c` text cache/lookup/emission/atlas changes; `src/platforms/rlpsp_batch.h`
vertex-emission fast path for glyph quads; `psp-tests/profile/text_stress`, `texture_stress`,
`load_path`, `psp_2d_showcase`/`psp_showcase` benchmark arms and capture helpers; exact texture
decode/upload changes in `src/external/stb_image.h` and `tools/pspgu/gl_texture.c`; profiling
evidence, docs and indexes.

**Out:** audio decode (`stb_vorbis`/libmeaudio, separate owner), 3D merged-path architecture,
driver submission/matrix/GE changes, new rendering features, pixel-moving defaults, and any
workload change that weakens a gate.

## 3. Preconditions

- [x] Clean tree for our files at `master` @ `7c294c686` (or later); driver `b59`
  `./tools/pspgu-build.sh --verify-install` clean; installed library hash recorded.
- [x] Lane B free with bridge on port 10000 serving `/home/psp/psp-lanes/street`; Lane A free for
  the 32 MB memory check (`/home/psp/pspdev`, port 11000, `/home/psp/psp-lanes/p1000`); lock before
  any run.
- [x] Studio binaries and fixed sampler present (`sampler.prx` `17b039d8…`); SDK archive
  `target/psp/sdk/libpspstudio_instr.a` present if the optional instrument path is used.
- [x] Reference gate files on Lane B: `gl_bs.raw`, `t4_gl_bc.raw`, `gd_pattern.raw`, and baseline
  fixed-frame captures made **before any code change**: `text_stress` (`FRAMES=1 VSYNC=1`),
  `load_path` (`FRAMES=2 VSYNC=1`), `pad_api` (`FRAMES=2 FRAME_MS=16`), `texture_stress`
  (`FRAMES=1 VSYNC=1`), plus `psp_2d_showcase` and `psp_showcase` fixed-frame checksum/capture
  baselines for the trig arm. Store them under the lane root with `p10s56_` names.
- [x] Assets staged: `loadpath/logo.png`, `loadpath/pixantiqua.ttf`, `textures/bunnymark/wabbit_alpha.png`,
  `p9s4_target.ogg`, `cook7.psptck`, `glow.psptck`, `ring.psptck`, `showcase_checker.psptck`.
- [x] One lane/session per timing/sampling row; Lane A check after any static-memory change.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Per-font text glyph cache (replace single global `textGlyphCache` key in `src/rtext.c` with a small multi-entry cache keyed by font identity; preserve glyph metrics/UVs and allocation behavior) | `done` | `load_path` `FRAMES=600 VSYNC=0 PROFILE=1` draw-zone work and Studio `PSP_PROFILE_SELF=1` samples: `textGlyphCacheEnsure` user share 39.1 % → ≤1 %, draw work no worse; fixed-frame `load_path`/`text_stress`/`pad_api` captures byte-identical; `basic_shapes`/`batch_check` raw identical; Lane A 32 MB boot/heap/BSS delta recorded | Adopted 4-entry keyed `RlTextGlyphCache`. `TextGlyphCacheEnsure` 80/199 samples (40.2 %) → 0; final `load_path` user 74/4890 samples (100 % attributed); T1 ELF BSS +160 B, text +528 B; fixed captures and `basic_shapes`/`batch_check` byte-identical; Lane A 32 MB boots (RAM free 782,336 / max 524,288 B) |
| T2 | Per-glyph text emission and lookup fast path (remove repeated font-validity/identity checks per codepoint in `DrawTextEx`/`GetGlyphIndex`; emit cached glyph quads directly to `rlpsp` batch without redundant per-vertex calls; preserve exact corner order and arithmetic result) | `done` | `text_stress` `FRAMES=600 VSYNC=0` plain avg/work improves by ≥10 % or ≥0.3 ms/frame; Studio hotpaths glyph path user share falls (`rlPspPushVertex` 36.2 %, `GetGlyphIndex` 13.4 %, `drawGlyphQuad` 12.6 %, `DrawTextEx` 11.1 % before); fixed-frame `text_stress`/`pad_api` captures byte-identical; `basic_shapes`/`batch_check` identical; else record negative | **Adopted:** `text_stress` VSYNC=0 plain avg **2.459 → 1.277 ms/frame (−48.1 %, −1.182 ms)**; Studio user 729 → 338 samples, `rlPspPushVertex` 37.4 %/273 → 0.6 %/2 samples, `GetGlyphIndex` 13.6 %/99 → not top, `drawGlyphQuad` 12.3 %/90 → not top; final `text_stress` user 338 (`DrawTextEx` 41.7 %, `memcpy` 29.6 %) unknown 0. Captures identical; `basic_shapes`/`batch_check` identical |
| T3 | Font-atlas load path (reduce the 51.8 ms `font_atlas`/`LoadFontFromMemory` cost in `rtext.c`: raster/pack/upload/per-glyph `ImageFromImage` copy; keep glyph atlas bytes and Font ABI identical; use the existing fast upload path) | `done` | `load_path` `FRAMES=2 VSYNC=1 PROFILE=1` zones: `font_raster` 18.748 / `font_pack` 8.701 / `font_atlas` 51.769 / `main_stall` 108.844 ms before; target ≥10 ms reduction in `font_atlas` (or ≥20 %) with identical fixed-frame `load_path` capture and text renders; `basic_shapes`/`batch_check` identical; Lane A 32 MB check | **Adopted:** row-copy atlas packing + 32-bit gray→gray-alpha conversion, malloc for fully written atlas/`ImageFromImage`, fused 2-bpp upload and direct-shadow swizzle + 16-byte copy (driver `b60`). `load_path` `font_atlas` **52.026 → 39.632 ms (−12.394 ms, −23.8 %)**; `font_pack` 8.657 → 5.247; `main_stall` 109.112 → 88.567 ms (−20.545 ms, −18.8 %); captures identical; Lane A boot/heap same |
| T4 | Trig/soft-float parity and exact cleanup: measure `TRIG_VFPU=1` on 2D and 3D showcase fixed frames/captures (pixel-diff counts + hashes vs libm) and work (`2D` 9.668 → 3.223 ms baseline; 3D Sprint 129 12.489 → 5.109 ms); remove exact double/format calls in HUD loops where output is unchanged; keep library trig default libm | `done` | plain work/avg for both showcase arms with and without `TRIG_VFPU=1`; fixed-frame pixel-diff count and hashes recorded; any app-side exact HUD/format win keeps captures identical (HUD outside-scene gate as in Sprint 129) and improves work; VFPU trig remains opt-in with the parity delta documented; no library default or default gate hash moves | **Recorded, opt-in kept:** 2D libm vs VFPU plain work **6.368 → 3.166 ms (−3.202 ms, −50.3 %)**, avg 19.960 → 19.402 ms, fps 50.1 → 51.5; frame-0 capture 0 px, frame-60 capture 42 px (32 outside HUD, max channel Δ248). 3D instanced 1500 work **8.694 → 4.833 ms (−3.861 ms, −44.4 %)**, avg 16.707 ms both; 3D inst 400 hashes `c548ce27/2e7b0b17/ba894810` (libm) vs `f2709a64/2e7b0b17/7c5505cb` (VFPU, 2/3 moved); 3D merged 400 hashes unchanged `86b1e3c2/c4b13eb4/670d502c` and capture identical (merged path does not use VFPU trig). No exact HUD/format change adopted; library default libm, `TRIG_VFPU=0` |
| T5 | PNG decode and texture upload exact optimisation (optimize `stb_image` inflate/Huffman or `gl_texture.c` upload/shadow/swizzle copies on the exact path; preserve texel output exactly) | `done` | `texture_pattern` raw capture identical to `gd_pattern.raw`; fixed-frame `texture_stress` capture identical; `basic_shapes`/`batch_check` identical; `load_path` `decode_png` 7.743 / `upload_png` 8.830 ms and `texture_stress` user shares (`stbi__parse_zlib` 29.5 %, `memcpy` 23.4 %, `uploadTexelsFused` 7.1 %, `uploadShadowToVram` 5.6 %) improve; adopt only with exact pixels and a measured win, else record negative | **Adopted:** exact `stb_image` LZ77 memset/memcpy copies for non-overlapping runs, direct shadow swizzle without the 8-row band, contiguous full-update `memcpy` for `glTexSubImage2D` (driver `b60`). `texture_stress` VSYNC=0 **4.021 → 3.333 ms/frame (−17.1 %, −0.688 ms)**; user 1072 → 878 samples (`stbi__parse_zlib` 310 → 205, `uploadTexelsFused` 70 → 30, `uploadShadowToVram` 57 → 49, `memcpy` 283 = 32.2 % remaining); `load_path` `decode_png` **7.743 → 6.251 ms** and `upload_png` **8.830 → 7.659 ms** (decode+upload 16.573 → 13.910, −2.663 ms, −16.1 %). `texture_pattern`/fixed captures identical |
| T6 | Close: full gate matrix, docs/memory-map/phase table, strict docs, commit/push, lanes unlocked | `done` | §7b gate matrix passes; `docs/psp/profiling-with-studio.md` updated with T1–T5 outcomes; memory-map §4 profiling section/§8/§15 updated; Phase 10 table updated; `mkdocs build --strict`; `git status` clean; lanes unlocked | §8.5 gate matrix: `basic_shapes`/`batch_check`/`texture_pattern` and four fixed captures byte-identical; default showcase hashes merged 400 `86b1e3c2/c4b13eb4/670d502c`, inst 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff`; driver `b60` verify-install clean; Lane A 32 MB check recorded; docs strict; commit/push; lanes free |

### Task log (append-only)

- 2026-12-15 — sprint written from Sprint 130 ranked candidates; all tasks `todo`
- 2026-12-15 — T1 `done`: 4-entry per-font glyph cache; `load_path` cache ensure 40.2 % → 0, exact captures, +160 B BSS / Lane A boots.
- 2026-12-15 — T2 `done`: multi-entry glyph-index cache, hoisted validation, direct batch glyph quads; `text_stress` 2.459 → 1.277 ms/frame, captures identical.
- 2026-12-15 — T3 `done`: atlas packing/conversion/ImageFromImage/upload path (driver `b60`); `font_atlas` 52.026 → 39.632 ms, `main_stall` 109.112 → 88.567 ms, captures identical.
- 2026-12-15 — T4 `done`: trig parity/work recorded; VFPU remains opt-in, library default libm; no exact HUD/format change adopted.
- 2026-12-15 — T5 `done`: exact LZ77 copy + upload swizzle/update copy; `texture_stress` 4.021 → 3.333 ms/frame, `load_path` decode+upload 16.573 → 13.910 ms, captures identical.
- 2026-12-15 — T6 `done`: full gate matrix and default showcase hashes pass; Lane A 32 MB check; Studio sampler fix committed/pushed (`6fa25ce`); docs strict; commit/push.

### T1 — Per-font text glyph cache

Read `src/rtext.c` (`textGlyphCache*`, `textGlyphCacheEnsure`, `DrawTextEx`,
`DrawTextCodepoint`, `DrawTextCodepoints`). The single cache is invalidated by every font identity
change; `load_path` draws a loaded TTF and the default HUD font each frame, rebuilding the cache on
every call. Replace it with a small keyed cache (for example 4 entries, direct-mapped by font
pointers/identity, or an LRU) so both fonts stay cached. Do not change `Font`, glyph metrics, UV
formula or draw order. Gate: `load_path` and `text_stress` fixed-frame captures byte-identical;
`basic_shapes`/`batch_check`; Lane A memory check. Measure `load_path` `PROFILE=1` zones and
Studio `hotpaths` before/after (`tools/psp-profile.sh` with `PSP_PROFILE_SELF=1`).

### T2 — Per-glyph text emission and lookup fast path

Read `src/rtext.c` `DrawTextEx` (calls `TextLength`, `GetCodepointNext`, `GetGlyphIndex`,
`drawGlyphQuad`, `rlBegin/rlEnd`), `getGlyphIndexFast` (`IsFontValid` + cache identity checks per
character), `drawGlyphQuad` (four `rlTexCoord2f`/`rlVertex2f` pairs), and `src/platforms/rlpsp_batch.h`
`rlPspPushVertex`. Cache the font identity checks once per run, avoid redundant re-validation, and
consider a direct glyph-quad append to the batch that produces the same vertex bytes and order.
Do not change text layout/advance/UV math. Verification: plain `text_stress FRAMES=600 VSYNC=0`
`STAT avg` before/after (record baseline in §7 before editing); target ≥10 % or ≥0.3 ms/frame;
`text_stress`/`pad_api` fixed captures byte-identical; `basic_shapes`/`batch_check` raw identical;
Studio hotpaths before/after with sample counts and unknown recorded. If no exact win meets the
bar, record the negative and revert.

### T3 — Font-atlas load path

Read `LoadFontFromMemory` (`src/rtext.c:538`), `LoadFontData` (630) and `GenImageFontAtlas` (826),
plus the load-path zone split in `load_path/main.c`: raster 18.748 ms, pack 8.701 ms, full
`LoadFontFromMemory` `font_atlas` 51.769 ms (which repeats raster+pack plus the atlas upload and
the per-glyph `ImageFromImage` copies). Candidates: avoid the extra per-glyph image copies when
only atlas-based drawing is needed, reuse the fast 16-byte/texture upload, or tighten atlas
packing without changing `recs`/glyph pixels. Gate: identical fixed-frame `load_path` capture and
`text_stress`/text renders; identical atlas pixels/UVs; `basic_shapes`/`batch_check`; Lane A memory
check; target ≥10 ms reduction in `font_atlas` (or ≥20 %) on `PROFILE=1` load zones.

### T4 — Trig/soft-float parity and exact cleanup

The 2D showcase's 70.2 % user share is libm `sinf`/`cosf` (`TRIG_VFPU=0` default). Run the
existing opt-in `TRIG_VFPU=1` arm on both showcases with fixed frame indices (`CHECKSUM=1` for 3D;
the 2D showcase has deterministic frame-indexed scene) and record exact pixel-diff counts/hashes
and plain work (`2D` 9.668 → 3.223 ms; 3D Sprint 129 12.489 → 5.109 ms). Look first for exact
wins: eliminate redundant trig calls per particle/instance, cache per-frame values, and remove
double/`TextFormat`/soft-float helpers from HUD loops where the rendered output is unchanged
(capture gate outside the HUD as Sprint 129 does). Keep the library default libm and `TRIG_VFPU=0`;
record VFPU trig as an opt-in with its measured gain and pixel delta. No pixel-moving default
without a recorded decision.

### T5 — PNG decode and texture upload

Read `src/external/stb_image.h` inflate/Huffman (`stbi__parse_zlib`, `stbi__zhuffman_decode`) and
`tools/pspgu/gl_texture.c` `uploadTexelsFused`, `uploadShadowToVram`, `glTexSubImage2D`. Only
change paths that preserve the texel output exactly (`gd_pattern.raw` and fixed `texture_stress`
capture byte-identical). Candidate exact wins: reduce redundant copies/shadow work, tighten the
band/swizzle loop, or use the existing zlib (`-lz`) fast path if output is bit-identical. Verify
plain `texture_stress FRAMES=600 VSYNC=0` `STAT avg` and `load_path` decode/upload zones
before/after; target ≥15 % reduction in decode+upload or ≥1.5 ms per PNG; adopt only exact +
measured, else record negative.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| text glyph cache memory | stays within heap/32 MB profile; record BSS/heap delta | T1 ELF BSS +160 B / text +528 B; final load_path ELF BSS 2,230,704 B (+6,432 B vs baseline); Lane A RAM free 782,336 / max 524,288 B | `[measured: device]` |
| pixel parity | 0 differing pixels on all gate captures/hashes | all default gates byte-identical; opt-in VFPU diffs recorded (2D 42 px, 3D hashes) | `[measured: device]` |
| text_stress work (T2) | ≥10 % or ≥0.3 ms/frame reduction | 2.459 → 1.277 ms/frame (−48.1 %) | `[measured: device]` |
| font_atlas load (T3) | ≥10 ms or ≥20 % reduction of 51.769 ms | 52.026 → 39.632 ms (−12.394 ms, −23.8 %) | `[measured: device]` |
| texture decode+upload (T5) | ≥15 % or ≥1.5 ms per PNG | texture_stress −17.1 %; load decode+upload −2.663 ms (−16.1 %) | `[measured: device]` |
| audio / 3D merged files | unchanged in this sprint | untouched | `[practice]` |
| library/driver defaults | no pixel-moving default; driver exact upload change only | driver `b60` (`01e4d472…`), library `9590269c…`; library trig default libm | `[measured: device]` |

## 5b. Profiler plan

- **CPU attribution:** `tools/psp-profile.sh --lane b --prx <profile.prx> --elf <profile.elf>
  --module <name> --seconds 5 --rate 1000 --warmup 2 --out <dir>` on `load_path`,
  `text_stress`, `texture_stress`, `pad_api` before/after; record samples/user/kernel/unknown/dropped
  and top 20 symbols. Built with `PSP_PROFILE_SELF=1`, same flags otherwise as the plain copy.
- **Plain timing:** `text_stress`/`texture_stress` `FRAMES=600 VSYNC=0` `STAT avg=...` (read the
  work-like avg; no sampled number is a timing claim); `load_path` `FRAMES=600 VSYNC=0 PROFILE=1`
  `ZONE`/`FRAME` dump; `psp_2d_showcase`/`psp_showcase` plain `FRAMES=600|1200 VSYNC=1` and
  `VSYNC=0` where needed, with `TRIG_VFPU=0|1` as the control/change.
- **Fixed-frame capture gates:** build `FRAMES=1|2 VSYNC=1`, run to `DONE`, `pspsh -p 10000 -e
  "scrshot host0:/p10s56_<name>.raw"`, compare raw bytes; text fixtures use frame 0 (deterministic);
  `load_path FRAMES=2` covers custom+default font alternation; `texture_stress FRAMES=1` covers
  embedded PNG decode/upload; `basic_shapes`/`batch_check`/`texture_pattern` use existing references.
- **Native memory:** build/run on Lane A (`PSP_LARGE_MEMORY=0`) for cache/static-memory changes;
  record `RAM: free/max`, ELF/BSS delta and boot success.
- **Limits:** no cache-hit rates; sampled/instrumented builds never provide timing; Studio sampler
  shows no GE vertex-fetch bytes or ME internal time.

## 6. Measurements

Record lane, console, CPU/bus clock (Lane B 333/166, Lane A 222/111), library/driver hashes, exact
flags, plain timing row, capture hashes/diff counts, sample counts (samples/user/kernel/dropped),
unknown count and top-20 hotpaths per workload. Every table row states the workload window and
whether it is plain timing or structure-only attribution.

## 7. Exit criteria

- [x] T1 per-font glyph cache adopted with exact captures: `load_path` `textGlyphCacheEnsure` ≤1 %
      user samples (from 39.1 %), no pixel change, Lane A 32 MB check
- [x] T2 text emission/lookup exact win measured (≥10 % or ≥0.3 ms/frame on `text_stress`) or a
      recorded negative/revert
- [x] T3 font-atlas load reduced ≥10 ms (or ≥20 %) with identical captures, or a recorded negative
- [x] T4 trig parity/work evidence recorded; no pixel-moving default; library default remains libm
- [x] T5 PNG decode/upload exact win measured with `texture_pattern`/fixed captures unchanged, or a
      recorded negative
- [x] §7b gates pass; `mkdocs build --strict` passes; memory-map/phase docs updated; audio files
      untouched; lanes unlocked; commit/push

### 7b. Verification

- `basic_shapes` → 284 colours, raw capture byte-identical to `gl_bs.raw`
- `batch_check` → 613 colours, raw capture byte-identical to `t4_gl_bc.raw`
- `texture_pattern` → raw capture byte-identical to `gd_pattern.raw`
- `text_stress`/`load_path`/`pad_api`/`texture_stress` fixed-frame raw captures byte-identical
  before vs after (no diff outside allowed HUD region for T4 HUD-only changes)
- `psp_2d_showcase` / `psp_showcase` hashes unchanged for all default arms; opt-in `TRIG_VFPU=1`
  hashes recorded separately with pixel-diff counts
- `./tools/pspgu-build.sh --verify-install` clean; installed `libraylib.a` hash recorded
- Lane A 32 MB boot/heap check for any added cache/static memory; lanes unlocked

## 8. Result

Closed 2026-12-15. **Adopted:** per-font glyph cache, glyph lookup/emission fast path,
font-atlas/upload load path, and exact PNG/upload copies. **Kept opt-in:** VFPU trig
(`TRIG_VFPU=0`, library default libm). **No change:** audio files, 3D merged-path architecture,
and all default pixel-gate references.

### 8.1 Provenance

| item | value |
|---|---|
| Source | `master` @ `7c294c686` + Sprint 131 changes; driver pspgu **`b60`** (`01e4d47282465c2a…`), `./tools/pspgu-build.sh --verify-install` clean |
| Library | installed `libraylib.a` `9590269c481d1277…`, native `-O3`, `PSP_SinCos` / `PSP_VFPU_SINCOS=1`; audio libmeaudio default |
| Lanes | Lane B PSP Street 333/166 MHz, 64 MB; Lane A PSP-1000 222/111 MHz, 32 MB; locks released after runs |
| Studio | `tools/psp-profile.sh`, sampler `17b039d8…`; sampler drain fix committed/pushed in Studio (`6fa25ce`) |

### 8.2 Task results

**T1 — per-font glyph cache.** Replaced the single global `textGlyphCache` with a 4-entry
identity-keyed `RlTextGlyphCache` in `src/rtext.c`; `drawGlyphQuad`/`DrawTextEx`/
`DrawTextCodepoints` use the resolved cache entry. `load_path` `textGlyphCacheEnsure` fell from
80/199 user samples (40.2 %) to 0; the final `load_path` sample is 74 user samples / 4890 total /
0 unknown (100 % attributed). Fixed captures (`load_path`, `text_stress`, `pad_api`),
`basic_shapes` and `batch_check` are byte-identical. T1 ELF BSS +160 B, text +528 B; final
`load_path` ELF BSS 2,230,704 B (+6,432 B vs baseline) and Lane A boots at RAM free 782,336 B /
max 524,288 B.

**T2 — glyph lookup/emission fast path.** Added a 4-entry keyed glyph-index cache with validation
hoisted out of per-character loops, precomputed scale/padding in `DrawTextEx`, and a direct
`rlpspPushGlyphQuad` batch emitter that preserves the exact corner/arithmetic order with a generic
fallback. Plain `text_stress FRAMES=600 VSYNC=0` avg **2.459 → 1.277 ms/frame (−48.1 %, −1.182 ms)**.
Studio before/after (5 s, 1 kHz): user **729 → 338 samples** (samples 4886→4877, kernel
4157→4539, unknown 1→0); `rlPspPushVertex` 37.4 %/273 → 0.6 %/2, `GetGlyphIndex` 13.6 %/99 → not
top, `drawGlyphQuad` 12.3 %/90 → not top; remaining top: `DrawTextEx` 41.7 %, `memcpy` 29.6 %.
Fixed text/pad/load captures, `basic_shapes`, `batch_check` byte-identical.

**T3 — font-atlas load path.** Optimised `GenImageFontAtlas` packing (row `memcpy` with bounds
fallback, 32-bit gray→gray-alpha conversion, malloc for fully written buffers), `ImageFromImage`
malloc, and the fused 2-bpp/16-byte upload + direct-shadow swizzle. `load_path PROFILE=1` zones:
`font_pack` 8.657 → 5.247 ms, `font_atlas` **52.026 → 39.632 ms (−12.394 ms, −23.8 %)**,
`main_stall` **109.112 → 88.567 ms (−20.545 ms, −18.8 %)**; `load_path` capture and all text
renders byte-identical; Lane A check unchanged.

**T4 — trig/soft-float parity and exact cleanup.** Default libm vs `TRIG_VFPU=1` (2D/3D
showcase, fixed frame/checksum):

| arm | libm | `TRIG_VFPU=1` | delta | parity |
|---|---|---|---|---|
| 2D `FRAMES=600 VSYNC=1` | avg 19.960 ms / work 6.368 ms / 50.1 fps | avg 19.402 ms / work **3.166 ms** / 51.5 fps | work −3.202 ms (−50.3 %) | frame 0: 0 px; frame 60: 42 px (32 outside HUD), max Δ248 |
| 3D instanced 1500 `VSYNC=1` | avg 16.707 / work 8.694 ms / 59.9 fps | avg 16.707 / work **4.833 ms** / 59.9 fps | work −3.861 ms (−44.4 %) | inst 400 hashes libm `c548ce27/2e7b0b17/ba894810` vs VFPU `f2709a64/2e7b0b17/7c5505cb` (2/3 moved); capture frame 240 0 px |
| 3D merged 400 `CHECKSUM=1 VSYNC=0` | hashes `86b1e3c2/c4b13eb4/670d502c`, avg 22.169 / work 22.093 | same hashes, avg 22.167 / work 22.091 | none | byte-identical capture (merged path does not use VFPU trig) |

No exact HUD/format change was adopted; the library trig default stays libm and `TRIG_VFPU=0`.
Default showcase hashes after all Sprint 131 changes: merged 400 `86b1e3c2/c4b13eb4/670d502c`,
inst 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800
`d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff` — all unchanged from Sprint 129.

**T5 — PNG decode and texture upload.** Exact `stb_image` LZ77 copies (`memset` for dist 1,
`memcpy` for non-overlapping distances), direct shadow swizzle in `uploadShadowToVram` (no 8-row
band), direct-shadow/32-bit 2-bpp fused upload, and contiguous full-update `memcpy` in
`glTexSubImage2D` (driver `b60`). Plain `texture_stress FRAMES=600 VSYNC=0` **4.021 → 3.333
ms/frame (−17.1 %, −0.688 ms)**; Studio user **1072 → 878 samples** (samples 4882→4885, unknown
3→2): `stbi__parse_zlib` 310→205, `uploadTexelsFused` 70→30, `uploadShadowToVram` 57→49, remaining
top `memcpy` 283 (32.2 %) and `parse_zlib` 205 (23.3 %). `load_path` `decode_png` **7.743 → 6.251
ms**, `upload_png` **8.830 → 7.659 ms**, `upload_png2` 8.487 → 7.538 ms; decode+upload **16.573
→ 13.910 ms (−2.663 ms, −16.1 %)**. `texture_pattern` raw capture and fixed `texture_stress`
capture byte-identical.

### 8.3 Final gate matrix (T6)

| gate | result |
|---|---|
| `basic_shapes` / `batch_check` / `texture_pattern` | 284 / 613 / pattern, raw captures byte-identical to `gl_bs.raw`, `t4_gl_bc.raw`, `gd_pattern.raw` |
| Fixed-frame captures | `load_path` `FRAMES=2`, `text_stress` `FRAMES=1`, `pad_api` `FRAMES=2 FRAME_MS=16`, `texture_stress` `FRAMES=1` all byte-identical to pre-change baselines |
| Showcase default hashes | merged 400 and inst 400/700/800/1500 all match Sprint 129 baselines (see §8.2) |
| Opt-in trig | `TRIG_VFPU=1` diffs/hashes recorded in §8.2; not a default |
| Driver/library | driver `b60` `--verify-install` clean (`01e4d472…`); library `9590269c…` staged in `$PSPDEV/psp/lib` and headers/platforms staged |
| 32 MB Lane A | final `load_path` boots (`DONE`), capture matches Lane A T1 capture; RAM free 782,336 / max 524,288 B; ELF BSS +6,432 B vs baseline |
| Lanes | Lane A and Lane B free after runs |
| Docs | `mkdocs build --strict` passes; profiling guide, memory-map §4/§8/§15 and Phase 10 updated |
| Commit/push | Sprint 131 committed/pushed; Studio sampler fix committed/pushed (`6fa25ce`) |


## 9. Follow-ups

- **Audio `stb_vorbis` decode (R3):** 78.0 % of `audio_smoke MODE=music` user samples (~0.64 s CPU
  per 4.8 s). Owned by the audio workstream; open a separate sprint with the audio owner when the
  audio tree is free.
- **3D merged path (R6):** `psp_showcase` merged 400 cubes work 21.537 ms / 30.0 fps vs instanced
  1500 cubes 10.135 ms / 59.9 fps; renderer architecture follow-up after this wave.
- **VFPU trig adoption:** if the T4 pixel-parity evidence is accepted by the user, a later task can
  promote `TRIG_VFPU=1` in specific sample/benchmark configurations with updated baselines; the
  library default is not changed here.
- **Remaining text/texture CPU:** `text_stress` is now dominated by `DrawTextEx` (41.7 %) and
  `memcpy` (29.6 %); `texture_stress` by `memcpy` (32.2 %) and `stbi__parse_zlib` (23.3 %). These
  are the next candidates if another exact-win wave is opened.
- **Studio sampler fix:** committed in the Studio repo as `6fa25ce` (batched hostfs writes and
  duration enforcement).

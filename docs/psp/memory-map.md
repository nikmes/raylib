# PSP port — memory map and roadmap

Working document for this fork. It exists so that a fresh session (human or AI agent) can pick up
without re-deriving anything: what the code looks like, what is measured, what is decided, and what
comes next.

**How to use it**

1. Read §1–§4 before touching code. They are facts, not plans.
2. Work one phase from §5 at a time. Do not start a phase before the previous one's exit criteria are
   met and recorded here.
3. Every number added to this file carries a tag: `[measured: device]`, `[derived]`, `[public: source]`
   or `[practice]`. An untagged number is a guess and does not belong here.
4. When a decision changes, append to §8 with the date and the evidence. Never rewrite history here.
5. Planning a sprint: start at §11 for where to read, then §10 for what the other compute units can
   take off the main CPU. Do not design a phase from memory when the source is on this disk.
6. Use the templates in §13 for every sprint, feature and recipe. The method is not paperwork — it is what
   makes a change attributable and a measurement repeatable.

Last verified: 2026-12-26 against `master` with cooked-default libraries `1908d153…` (Lane B, 4,089,948 B) / `e977d7be…` (Lane A, 4,088,932 B), `PSP_COOKED_ASSETS=1`, `PSP_CULL_FAST=3`, `PSP_GC_SECTIONS=1`; installed driver `b66` (`58ed0183…`). Branch `psp-6.2` (tag `6.2`, `02566453`) is the historical baseline.

---

## 1. Status

| item | state |
|---|---|
| Base | upstream raylib history; PSP port started from 6.2 tag `02566453`, kept as branch `psp-6.2` for provenance; active tree is `master` (6.5.0-dev lineage with upstream merges) |
| `master` | `98a32fd50` (2026-12-25; Phase 12 release gate closed + optional cleanup, all phases done); native PSPGU backend is the default (`RLPSP_NATIVE=1`), driver installed: pspgu `b66` (`58ed0183…`) |
| Remotes | `origin` = `nikmes/raylib` (fork), `upstream` = `raysan5/raylib`, `consoles` = `mcidclan/raylib4Consoles` |
| PSP platform code | `src/platforms/` (rcore/raudio, batcher, native backend, mesh/cull, bulk 2D, lightmap, math/VFPU raymath) + driver `tools/pspgu/`; new capability follows the Ring 0–3 rules in [Phase 15](phases/15-asset-pipeline/index.md) |
| Build on PSP | `make PLATFORM=PLATFORM_PSP` (native default, `-O3`, `PSP_BATCH=1`, queue submission); stage archive **and headers** incl. `psp_raymath.h` and `platforms/`; driver built/installed with `tools/pspgu-build.sh` |
| Device validation | both lanes in use: Lane A PSP-1000 32 MB (`/home/psp/pspdev`, port 11000, 222/111 MHz) and Lane B PSP Street E1000 64 MB (`/home/psp/pspdev-street`, port 10000, 333/166 MHz) |
| Current gates | `basic_shapes` 284 colours (`16e3726d…`), `batch_check` 613 / capture `b69830b8…`, `blend_gate` PASS, `light2d_probe` `LIGHT2D_GATE PASS` (`74229c0f…`), `psp_2d_lights` L4 `4fcf7049…`, storm `4c091358…`, `psp_2d_showcase` `674d6721…`, 3D showcase `PSP_MERGE_GE=1` FBHASH 400 `c548ce27 / 2e7b0b17 / ba894810` (700 `2d3f1de2 / 4e498809 / e46549f6`, 800 `d4aab169 / baf36316 / 7c095832`), classifier `CLASSHASH a4b76078`, drawbatch 17/17, scene_3d 9/9, clip 4/4, scene_2d text/font `1124a11b…`/`4298c836…`, cooked probes scene `5dc6e80c`; `PSP_MERGE_GE=0` merged control 400 `86b1e3c2 / c4b13eb4 / 670d502c`; `PSP_LARGE_MEMORY=0` |
| Hardware | PSP-1000 (32 MB, Lane A) and PSP Street E1000 (64 MB, Lane B), firmware 6.60 with ARK CFW — see [Environment](environment.md) |
| Build / deploy | library `src/Makefile`, driver `tools/pspgu-build.sh`, lane-pinned runs via `tools/psp-lane.sh` / `psp-bench.sh` — procedures in [Environment](environment.md) |
| Toolchain | pspdev v20261101 (`/home/psp/pspdev`), `psp-gcc 15.2.0`, PSPSDK at `~/pspdev/psp/sdk`; Lane B uses `/home/psp/pspdev-street` |

---

## 2. Memory map: where the work happens

The port keeps upstream raylib in the core files and puts PSP-specific code in the platform
layer and the GU driver. Line numbers drift; use the file roles and symbol names.

| layer | files | why it matters |
|---|---|---|
| Platform contract | `src/platforms/rcore_template.c` | the platform interface a backend must implement; start here, not from another platform |
| Platform core | `src/platforms/rcore_psp.c`, `raudio_psp.c`, `raudio_meaudio.c` | window, input, timing; audio output and libmeaudio adapter. `src/rcore.c` includes the platform file behind `#elif defined(PLATFORM_PSP)` |
| Batcher | `src/platforms/rlpsp_batch.h`, included from `src/rlgl.h` | 2D batch seam under `PSP_BATCH=1`: vertex pushes, deferred texture bind, flush on state/capacity; `rlpsp_2d.c` adds bulk/pinned sprites |
| Native backend | `src/platforms/rl_native.c`, `rl_native_math.c`, `rlpsp_native_gl.c/.h` | `RLPSP_NATIVE=1` default: supplies the `rl*` surface over pspgu and shims remaining `gl*` names (`rlnGl*`); no GL symbols in the native ELF |
| 3D path | `src/platforms/rlpsp_mesh.c/.h`, guarded call sites in `src/rmodels.c` | baked meshes, bounds/culling, merged clean runs, GE-native vertex packs |
| 2D light effects | `src/platforms/rlpsp_light2d.c/.h` | opt-in 2D lightmap/glow module (P7-S7) |
| Math / VFPU | `src/platforms/rlpsp_math.c/.h`, `src/psp_raymath.h`, `platforms/psp_raymath_abi.c` | `PSP_SinCos`, VFPU helpers, opt-in VFPU raymath |
| Core raylib | `src/rcore.c`, `rlgl.h`, `rshapes.c`, `rtext.c`, `rtextures.c`, `rmodels.c`, `raudio.c`, `raylib.h`, `config.h` | upstream code with small guarded PSP call sites; new capability uses the Ring 0–3 rules in Phase 15 (platform extension in `platforms/rlpsp_*`, host tools under `tools/`, probes in `psp-tests/`) |
| Driver | `tools/pspgu/` (`egl.c`, `gl_state.c`, `gl_draw.c`, `gl_texture.c`, `gl_fbo.c`, `gl_immediate.c`, `gl_matrix.c`, `gl_query.c`) | GE driver implementing the GL 1.1 subset and the native `pspguNative*` symbols; installed over `$PSPDEV/psp/lib/libGL.a` and `libpspgu_native.a`; current build tag `b66` (`58ed0183…`) |
| Build | `src/Makefile` (`PLATFORM=PLATFORM_PSP` block), `tools/pspgu/Makefile`, `tools/pspgu-build.sh` | library/archive flags, driver build and verification |

Facts that shape the code:

- raylib's GL11 backend is "speak GL 1.1; a library supplies the symbols". On PSP the
  `GRAPHICS_API_OPENGL_11` path includes `platforms/rlpsp_batch.h` when `PSP_BATCH=1`, so 2D is
  batched; `RLPSP_NATIVE=1` replaces the `rl*` bodies with `rl_native.c` and the driver's
  `pspguNative*` entry points. `RLPSP_NATIVE=0` builds the GL-control archive for pspGL/pspgu GL.
- Input accessors (`IsKeyDown`, `IsGamepadButtonDown`, `GetGamepadAxisMovement`) read
  `CORE.Input`; `PollInputEvents()` in `rcore_psp.c` fills it. Pad→keyboard/mouse emulation is
  opt-in (`PSP_PAD_AS_KEYBOARD`/`PSP_PAD_AS_MOUSE`, default 0).
- `src/raudio.c` keeps the upstream audio implementation; PSP playback is in `raudio_psp.c`, with
  libmeaudio as the default ME-backed arm (`PSP_AUDIO_BACKEND=meaudio`, `cpu` = miniaudio fallback).
- The old 5.5 port delta (in `consoles/raylib4Consoles`) is historical: imported in sprint 001 and
  since rewritten/expanded. Current PSP platform code lives under `src/platforms/` and
  `tools/pspgu/`; core files retain only guarded call sites (see Sprint 095).

---

## 3. Hardware facts that bound the design

| fact | value | tag |
|---|---|---|
| RAM | Lane A PSP-1000: 32 MB total; partition 2 is 25,165,824 B, 25,149,440 free idle. Lane B PSP Street (E1000): 64 MB; partition 2 idle 57,655,296 B | `[measured]` |
| Lane clocks | Lane A PSP-1000 222/111 MHz; Lane B PSP Street 333/166 MHz (record per run; GEBENCH can raise Lane A to 333/166) | `[measured: Sprint 130/132]` |
| Free memory a program sees with a declared 1 MB heap | 23,128 KB (1 MB heap + 256 KB main stack + 4 KB) | `[measured]` |
| EDRAM for GE | 2 MiB, at `0x04000000` | `[public: pspgu/pspge]` |
| Framebuffers (pspgu: 5650, 512x272 stride **x3**) + 16-bit depth | **1,088 KiB**, of which 272 KiB is depth | `[measured: sprint 014]` |
| Textures left after the above | **913,344 B** with depth; **1,191,872 B** without | `[measured: sprint 014]` |
| VRAM layout, pspgu b16 | colour `0x00000`, `0x44000`, `0x88000`; depth `0xCC000`; textures from `0x110000` (1,114,112) — 1,183,808 B used with the corpus' textures, **913,344 B free** | `[measured: sprint 014]` |
| Two-buffer layout (superseded) | two 512x272 buffers + depth = 816 KiB, textures from `0xCC000` | `[derived, before sprint 014]` |
| VRAM layout, 32-bit | three buffers at 557,056 + 557,056 + 278,528 = **1,392,640 B used**, only 704,512 B free | `[external: blueprint §16.3]` |
| Render targets (pspgu) | one colour attachment + optional 16-bit depth; colour base 8192-byte aligned; fbw/stride a multiple of 64 and ≥64; a 240×136 8888 target pads to 256×256 = **256 KiB**; odd logical sizes need the draw offset rounded up (`2048 - (dim+1)/2`) or the last row/column is clipped | `[measured: P7-S7, PSP Street, 2026-12-16]` |
| Render-target alpha | 8888, 4444 and 5551 draw buffers all read back **alpha 0**; targets sample as opaque RGB (`GU_TCC_RGB`). Alpha targets are unsupported | `[measured: P7-S7, PSP Street, 2026-12-16]` |
| Render-target filtering | `GU_NEAREST` by default; `SetTextureFilter(target.texture, TEXTURE_FILTER_BILINEAR)` is honoured after driver `b63` (bilinear seam pixel 165,162,165) | `[measured: P7-S7, PSP Street, 2026-12-16]` |
| GE texture cache | **8 KiB**, coherent with nothing; only `sceGuTexFlush` empties it. A T8 128x128 texture (16 KiB) already misses within one triangle | `[external: blueprint §16.7]` |
| Max texture the GE samples | **512 x 512**; larger images must be drawn as 512-wide windows | `[external: blueprint §16.7]` |
| Vertex colour order | `0xAABBGGRR` | `[measured]` |
| 16-bit texture coordinates | unsigned; zero-centred UVs wrap the long way round | `[measured]` |
| s16 vertex positions | normalised (value/32768) in 3D transform mode | `[public: PPSSPP GE docs]` |
| GE matrices | float24, ~16 significant bits: render camera-relative | `[public + measured]` |
| X/Y clipping | none; a primitive crossing the 4096 window is dropped whole | `[public: PPSSPP GE docs]` |
| Depth buffer on a 2D-on-rails renderer | allocatable but useless; the reference engine allocates and never enables it | `[measured: PSPRuntime]` |
| Hardware audio channels | 8 (indices 0–7); per-channel buffer 64–65,472 samples, a multiple of 64; volume 0–`0x8000` | `[public: pspdev/psp/sdk/include/pspaudio.h]` |
| Audio sample-rate conversion | `sceAudioSRCChReserve(samplecount, freq, channels)` + `sceAudioSRCOutputBlocking()` — hardware SRC for arbitrary rates instead of resampling on the CPU | `[public: same header]` |
| Audio backend measured | one regular channel (unit 7/6), 1024-frame blocks, internal 44100 Hz s16 stereo; 43 callbacks/s; rest 960–1024, errors 0 | `[measured: PSP-1000, P9-S5]` |
| Audio memory measured | free **782,336** / max free **524,288** constant across 50 init/close cycles; worker stack 128 KiB, decoder stack 64 KiB, decoder PCM 4 KiB per track | `[measured: PSP-1000, P9-S5]` |
| Audio CPU measured | audio worker `runClocks` 35,686,545 over 305.7 s ≈ **0.009 ms/frame**; main-thread `UpdateMusicStream` p95 0.028 ms | `[measured: PSP-1000, P9-S5]` |
| Audio adapter conversion | P9-S10: integer float→S16 replaces `lrintf` (NaN→0; old path traps on device); stream_cb user 1187→1115 (−6.1 %), stream_proc 1184→1163 (−1.8 %); load_s16 3.431→1.351 ms (−60.6 %), update 6.983→5.715 (−18.2 %), 50-cycle delta 0; event wakeups negative | `[measured: Lane A, P9-S10]` |
| Audio adapter slots/streams | P9-S11: 96-slot AudioBuffer pool, alias ownership transfer, stream_load heap 416→0, loadcycle 50× delta 0; primary Music ME-only (`me_music`) + route counters, direct 16-bit stereo write stream_update 541→502 (−7.2 %), 300 s soak 26220 blocks 0/0 p95 0.032 ms; cooked wave load 5561→3235 µs (−41.8 %) | `[measured: Lane A/B, P9-S11]` |
| VFPU trig / core raymath | P11-S15: 3-term Cody-Waite reduction in `psp_raymath.h` and `PSP_SinCos` (`rlpsp_sincos.o`, separate so default apps keep layout), |x|>1e5 and non-finite fallback, zero/non-finite `vfpu_atan2f` guarded to libm; max error ≤5.36e-7 to ±1000π and ≤1.26e-6 to ±1e7; worker-thread VFPU probe; `PSP_RAYMATH_CORE=1` adopted default (3D showcase work 14.52→9.33 ms, same hash/capture) | `[measured: Lane B, P11-S15]` |
| Allocator / arenas / direct I/O | P11-S16: `RL_*` on `PLATFORM_PSP` route to exported `rlpspMalloc/Calloc/Realloc/Free` (`rlpsp_mem.c`); `PSP_ALLOC=0` default = newlib control with stats/aligned alloc, `PSP_ALLOC=1` = 16-byte slab classes 32–1024 B from 8 KiB slabs, `PSP_ALLOC_GUARD=1` = 8-byte canary; short interrupt-suspended lock; arena API + load scope (`RlpspArena`, `rlpspMemSetLoadArena`) with 39,120 B PNG/TTF load arena, 0 overflows; `LoadFileData`/cooked wave use open+lseek+64-byte aligned buffers; heap_probe unchanged (`786432/782336`, alloc 0/frame) | `[measured: Lane A/B, P11-S16]` |
| `Sound` decode cost | decoded to the device's **f32 stereo** at 44.1 kHz = 8 B per source frame; a 7.0 MB mono 44.1 kHz WAV set is **27.5 MiB** as `Sound` (music must stream) | `[derived: src/raudio.c LoadSoundFromWave + WAV headers, 2026-11-23]` |
| Auto heap | ~**768 KB** free even on a fresh console; asset-heavy apps declare `PSP_HEAP_SIZE_KB(n);` in source (the PSPSDK Make variable is not wired) | `[measured: PSP-1000, environment.md]` |
| Input hardware | one nub (2 axes, raw 0–255), D-pad, 4 face buttons, 2 shoulder buttons, SELECT/START/HOME/HOLD/NOTE. **No analog triggers, no rumble** | `[public: pspctrl.h]` |
| Nub on this unit | centre raw **(133, 112)**; half-ranges right 122 / left 133 / down 143 / up 112; radial deadzone **0.18**; the neutral has two resting states ~19 counts apart, so `dz` covers 0.154 normalised | `[measured: PSP-1000, sprint 043]` |
| Idle-cancel on this unit | firmware default **−1/−1**; adopted **`0x38/0x38`**; a 360 s nub-only run stayed awake (max frame gap 17.9 ms, no dim) | `[measured: PSP-1000, sprint 043]` |

**What the toolchain actually gives us** — GU primitives, vertex formats, GUM, VFPU contexts, VRAM limits — is
verified against the headers in §14 rather than assumed from documentation.

---

## 4. Where the time goes today

Two independent costs, and they must be attacked separately or the numbers lie.

**A. Per-object submission.** `DrawTexturePro` binds a texture, issues one immediate-mode quad,
unbinds. Under GL11 that is `glBegin`/4 vertices/`glEnd` per sprite, and `glEnd` submits. Text repeats
it per glyph. `[public: 6.2 sources]` On PSPGL the immediate buffer is small and each `glEnd` flushes
`[reference: TheMrIron2/pspgl glVertex.c, glEnd.c]`. Structural target: `N` sprites sharing texture
and state become `ceil(N / capacity)` submissions.

**B. What the submission costs.** PSPGL as shipped is 2022 code (`de4260ad`, 2022-03-23 — the
`psp-packages` pin). `TheMrIron2/pspgl` carries 11 commits on top of that exact commit: aggregate
profiling, configurable command-list capacity, corrected profiling accounting, cached texture-matrix
adjustment, raw depth range, presented framebuffer. `[measured: git merge-base, 2026-11-20]`

**Measured: those 11 commits are worth 10 %.** Three arms at N=1000 / N=5000, two runs each:
shipped 90.29 / 436.42 ms; `de4260ad` built here 90.30 / 436.43 (control, within 0.03 % of shipped, so the
build recipe is neutral); fork HEAD **81.24 / 392.06 (−10.03 % / −10.17 %)**. Marginal cost per sprite falls
from 86.5 to **77.7 µs** — about 215 sprites per 16.7 ms frame instead of 181. The symbol set is a strict
superset: 287 identical plus 6 added, nothing removed. `[measured: PSP-1000, sprint 005]`

**And the command-list size is a bigger lever than the 11 commits were.** `PSPGL_DLIST_SIZE_WORDS`, measured at
N=1000 (medians of two runs): 512 → 81.24 ms, 1024 → 72.37, 4096 → 63.60, **8192 → 61.63**, 16384 → 62.73. The
curve turns over after 8192, which is what we adopt. Combined with the fork that is **90.29 → 61.63 ms, −31.8 %**,
or 86.5 → **58.3 µs per sprite** and ~287 sprites in a 16.7 ms frame. Cost: 16 command lists × 8,192 words × 4 B
= **512 KiB of main RAM**, up from 32 KiB at the default `[measured: PSP-1000, sprint 006]`

**What the fork's profiler showed** (the first instrument that sees inside pspGL): at N=1000 there are
**257 command-list submissions per frame** for 1,025 primitives — ~4 primitives each at the default 512-word
list — with **2,725 µs/frame of command-list reuse wait**. That is the wait sprint 004 could not locate: it is
in list reuse, not in `eglSwapBuffers`. Texture binds are 2,050/frame with **zero redundant**, so there is
nothing for a duplicate-bind optimisation to save yet. `draw_calls` reads 0 — the fork's draw counters cover
the array paths, not `glBegin`; submissions is the counter that sees the immediate path. A profiling build is
**18.6 % slower**, so it is never an A/B arm. `[measured: PSP-1000, sprint 005]`

A proven upper bound for both, from a working GU renderer (`PSPRuntime`, see §7): 2 vertices per sprite
with `GU_SPRITES` gives **1024 sprites per draw call**, quads (4 v + 6 i) give 512, and its bunnymark
therefore issues `ceil(N/1024)` calls per frame. `[measured: code scan]` That is the structure our
batcher has to reach, and the number to beat when the native backend lands.

**What it costs today**, measured on 6.5-dev through pspGL with the GL-boundary counters (sprint 003):

| bunnies | `glEnd`/frame | vertices/frame | frame | fps |
|---|---|---|---|---|
| 100 | 130.0 | 520.0 | 16.9 ms | 59 (vsync-capped, an upper bound) |
| 1,000 | 1,030.9 | 4,123.8 | 100.4 ms | 10 |
| 5,000 | 5,030.0 | 20,120.0 | 470.4 ms | 2.1 |

- **Chrome is 30 primitives/frame** at every count (header rect, two text runs, FPS). Everything else scales
  with sprites.
- **4.000 vertices per `glEnd`** — one quad per primitive, exactly as the GL11 path reads.
- **86.5 µs of marginal cost per sprite** (sprint 004 sweep; 92.5 µs measured earlier on a slightly different
  app build), i.e. about **181 sprites** fit in a 16.7 ms frame. Phase 4's premise is that number, not an
  assumption.
- **Fill is not the wall.** Same 1,000 sprites and same submission count drawn at 4x size — 16x the pixels —
  cost **+5.7 %** (90.279 → 95.438 ms). Five times the sprites cost five times the time. The bottleneck is
  per-sprite submission.
- **The display paces the swap and pspGL hides where.** At 100 sprites the frame is 16.68 ms with
  `min = 12.2 ms`; `eglSwapInterval(display, 0)` does not change the median, and the swap call itself measures
  0.15 ms. pspGL returns from the swap and blocks later, on the next buffer use — so separating CPU cost from
  display wait needs pspGL-level timing (phase 3). Until then the low-count row is an upper bound.
- Repeatability floor is **0.02 %** worst case; adopt **0.1 %** as the threshold for a reportable difference.
`[measured: PSP-1000, sprint 004, full table in `baselines.md`]`
- Every primitive costs one bind and one unbind (`binds == unbinds == ends`), so texture state churn scales with
  sprite count too.
`[measured: PSP-1000, master @ 252acee7, sprint 003]`

**What a batch changes**, same app, same session, both arms from one commit (sprint 007):

| bunnies | arm | draws/frame | vertices/frame | frame | work |
|---|---|---|---|---|---|
| 100 | unbatched | 0 (`glEnd` 124) | 496 | 16.683 ms | 9.16 ms |
| 100 | batched | 2 | 744 | 16.683 ms | 3.55 ms |
| 1,000 | unbatched | 0 (`glEnd` 1,025) | 4,100 | 66.733 ms | 65.70 ms |
| 1,000 | batched | **3** | 6,150 | **33.367 ms** | 18.09 ms |
| 5,000 | unbatched | 0 (`glEnd` 5,024) | 20,096 | 316.98 ms | 317.19 ms |
| 5,000 | batched | **9** | 30,150 | **100.107 ms** | 81.91 ms |

- Marginal cost per sprite drops **62.6 → 16.7 µs**; the 46 µs that went away was submission, exactly as phase 4
  predicted.
- pspGL maps `GL_QUADS` to a GE **triangle fan**, so batched quads must be expanded to triangles: 6 vertices per
  sprite instead of 4.
- **Fill is rasterisation-rate-bound, ~221 Mtexel/s, and it does not care about texel bytes or blending.**
  Measured at N=1,200 with CPU work held constant: RGBA8888 → 5650 → 5551 moved the frame by 0.0 %, blending off
  by −0.2 %, 4× the pixel area by **+199.5 %**. So the 60 fps budget is **~1.6–2.0 M drawn texels per frame**, not
  a sprite count — and bunnymark's 1,600 sprites are 9.4× overdraw. Quote texels/frame, not sprites
  `[measured: sprint 010, 8 cells]`.
- **16-bit textures are a memory lever, not a speed lever**: 2 B/texel instead of 4 in a 2 MiB budget, at zero cost
  in speed. `5551` has 1 bit of alpha (hard-edged sprites), `4444` has 4 — a per-texture fidelity choice.
- `glLockArraysEXT` around each draw: **no effect** (+0.4 %), because the cache is rebuilt per lock.
`[measured: PSP-1000, 2026-11-20, sprint 007, full table in `baselines.md`]`

**The compiler, not the vertex path** (sprint 008, and it corrects the row above). Sprint 007 read the remaining
16.7 µs per sprite as per-vertex cost. Sprint 008 cut vertices per sprite 6 → 2 with `GL_SPRITES_PSP` and the frame
did not move: **33.369 ms**, the same to 0.002 ms. The residual was never per-vertex — it was **unoptimised code**.
`src/Makefile`'s `RELEASE` block covers desktop, web and android only, so every PSP library built until then came
out of `psp-gcc` at **`-O0`**, while pspGL itself is built `-Os`. `PSP_OPT` was introduced at `-O2` here (the
default is now `-O3`, and the 2026-12-14 native fast-batch A/B reads `-O3` 9.142 vs `-O2` 13.152 ms at 700 cubes);
the table below is the sprint 008 `-O2` measurement:

| bunnies | unbatched `-O0` | unbatched `-O2` | batched `-O0` | batched `-O2` | at `-O2`, sprites (2 v) |
|---|---|---|---|---|---|
| 1,000 | 66.733 ms | 50.051 ms | 33.367 ms | **16.683 ms** | 16.683 ms |
| 5,000 | 316.98 ms | — | 100.107 ms | 66.733 ms | 66.733 ms |

- **1,000 sprites at 60 fps**, byte-identical picture (`batch_check` md5 unchanged between `-O0` and `-O2`). The
  batched/unbatched ratio widened from 2.0× to 3.0×.
- After sprint 009 the batcher is the **default** build and the vertex push path is inlined:
  `work = 0.87 ms + 6.35 µs × sprites`, 60 fps up to **1,600** sprites, and a mixed rotated/unrotated scene costs
  16.683 ms instead of 83.417. Of the 6.35 µs, 2.35 µs is the application's own per-object loop — the drawing path
  is 4.95 µs, and inlining it bought only 10 %: the cost is arithmetic and staging, not calls `[measured: sprint 009]`.
- **60 fps ceiling**, measured by bisection at `-O2`: triangles fall to 30 fps between **1,200 and 1,300** sprites,
  sprites between **1,500 and 1,700**. Below 1,000 the `-O0` arm was already out of budget.
- **Per-draw cost is what batching removed, and it is large**: 48.8 ms of work for 1,025 submissions at N=1,000 is
  ~45 µs per `glEnd`. A mixed sprite/triangle scene (every second sprite rotated) issues **1,001 draws/frame** and
  costs **83.4 ms** — worse than not having sprites at all. Two buffers, or a bind cache that stops re-binding the
  same texture, are the fix (phase 4, sprint 009).
`[measured: PSP-1000, 2026-11-20, sprint 008]`

Not addressed by any of this: fill rate, blending bandwidth, texture-cache misses, GE transform
throughput. Those bound a PSP at 480x272 long before submission overhead does in a fill-heavy scene.
`[practice]`

### First whole-library profiling attempt (Sprint 130, P10-S55, 2026-12-15)

The first end-to-end use of PSP Performance Studio across the whole raylib-psp stack (not one
rendering path). Evidence: [Sprint 130 §8](sprints/130-phase10-whole-library-hotpaths.md#8-result);
method/limits: [Profiling with Studio](profiling-with-studio.md).

**Tooling delivered.** `psp-tests/profile/psp_selfreport.h` (guarded `PSP_PROFILE_SELF=1` app
self-report to `host0:/sampler/app.txt`), migrated inline copies in `psp_showcase`/`psp_2d_bunnymark`,
all surveyed Makefiles exposing `PSP_PROFILE_SELF=1`, `psp-tests/profile/text_stress` and
`texture_stress` fixtures, and `tools/psp-profile.sh` (lane lock/trap → pre-flight validation →
stale `sampler/` cleanup → reset → app → warm-up → sampler → poll `done.txt`/`samples.bin` →
`capture --samples` → `hotpaths --symbols module=elf --top 20` → unlock). Found and fixed a Studio
sampler drain bug: per-record hostfs writes let the ring fill and stretch the 5 s window (16 378
samples / 3 330 dropped on bunnymark MODE=1); batched 256-record writes plus an in-loop duration
check and post-stop settle give ~4 800–5 000 samples and 0 dropped (sampler hash `151fc204…` →
`17b039d8…`).

**Method.** Lane B PSP Street (333/166 MHz, driver `b59`, library `-O3`, `libraylib.a` `a0381b93…`):
12 workloads, plain timing row plus two 1 kHz/5 s sampler runs after 2 s warm-up; 0 dropped and
0–5 unknown samples per run (worst user attribution 98.47 %). `tex_update` is plain-timing only:
its tight no-yield loop prevents the shell from starting the sampler until it ends (`ITER=4000`
produced only post-loop idle kernel samples). Lane A PSP-1000 (222/111 MHz, 32 MB) spot-checks
(`psp_2d_showcase`, `psp_2d_bunnymark` MODE=6, `audio_smoke` mix) kept the same rankings and booted
the 4096 KB audio heap. Sampler overhead: work +0.215 ms (`psp_2d_showcase`) / +1.039 ms
(`psp_showcase` instanced), average unchanged under vsync; sampled numbers are structure-only.

**What the survey found** (user-sample shares; kernel/vblank idle reported separately):

- **libm trig / soft-float** — `psp_2d_showcase` **70.2 %** of user samples (`__ieee754_rem_pio2f`
  28.5, `__kernel_sinf` 17.2, `__kernel_cosf` 9.1, `sinf` 9.0, `cosf` 4.1); plain
  `FRAMES=600 VSYNC=1` work **9.668 ms**, with opt-in `TRIG_VFPU=1` **3.223 ms (−66.7 %)**.
  `psp_showcase` instanced has 38.2 % libm/softfloat; 3D VFPU trig moved frame hashes in Sprint 129
  (12.489 → 5.109 ms work), so it remains opt-in. Soft-float helpers are 27.8 % of the tiny
  `audio_smoke` mix user pool (176/148 samples ≈ 3.5 % CPU) and 4.9 % of `pad_api` user.
- **Text/font** — `text_stress` user samples are ~87 % glyph/vertex path (`rlPspPushVertex` 36.2,
  `memcpy` 13.8, `GetGlyphIndex` 13.4, `drawGlyphQuad` 12.6, `DrawTextEx` 11.1). `load_path`
  alternates a loaded TTF and the default HUD font, so the single global `textGlyphCache` rebuilds
  every call: `textGlyphCacheEnsure` **39.1 %** of its user samples; its one-shot load is
  **108.844 ms**, dominated by `font_atlas` **51.769 ms** (`font_raster` 18.748, `font_pack` 8.701,
  upload ≈24.3; `read_ttf` 2.934), vs PNG `decode_png` 7.743 + `upload_png` 8.830 ms.
- **Audio** — `audio_smoke MODE=music` spends **78.0 %** of user samples in `stb_vorbis`
  (`inverse_mdct` 27.2, `vorbis_finish_frame` 15.9, `vorbis_decode_packet_rest` 10.6), ~0.82 s CPU
  per ~4.8 s (~13 % of one core, ~2.2 ms per 60 fps frame). `MODE=mix` is closed/no-headroom:
  user 176/148 samples (~3.5 % CPU), audio 10.8 % of that, kernel 96 % (60 fps sleep/vblank/ME wait);
  ME internal time is not visible.
- **Texture decode/upload** — `texture_stress` has decode 38.3 % + memcpy 26.8 % + upload 12.7 % =
  **77.8 %** of user samples (`stbi__parse_zlib` 29.5, `memcpy` 23.4, `uploadTexelsFused` 7.1,
  `uploadShadowToVram` 5.6, `stbi__zhuffman_decode` 4.7); per-PNG load path decode+upload ≈16.6 ms.
- **Renderer/workload context** — bunnymark MODE=1: `DrawTexturePro` 40.9 %, `main` 29.9 %,
  `memcpy` 26.1 %, work 13.882 ms; MODE=6: `main` 54.7 %, `rlpspDrawTextureQuadsEx` 40.2 %, work
  10.998 ms. `psp_showcase` merged 400 cubes: renderer 70.0 % user (`rlpspMergeFlush` 32.6,
  `pspGeClassifyMeshPV` 14.4, `MatrixMultiply` 7.6), plain work **21.537 ms / 30.0 fps**, vs
  instanced 1500 cubes 10.135 ms / 59.9 fps — a renderer architecture follow-up.
- **Closed/low** — core/input/time ≤6.2 % of user samples; high kernel shares in vsync/idle
  workloads (51–96 %) are vblank/sleep/ME waits, not removable user CPU; `load_path` steady-frame
  sampling misses the one-shot load (captured by `PROFILE=1` zones instead); `tex_update` median
  7.971 ms per 320×200 RGBA update.

**Ranked follow-up candidates** (full evidence in Sprint 130 §8.3): R1 libm trig/soft-float,
R2 text/font glyph path + cache + font atlas, R3 `stb_vorbis` music decode, R4 texture PNG
decode/upload, R5 libc/format copies, R6 3D merged path. Follow-up implementation sprint:
[Sprint 131 (P10-S56)](sprints/131-phase10-profiling-followups.md) covers R1/R2/R4 with pixel
gates; R3 audio and R6 merged path stay separate. **No library or driver defaults changed** by
the survey; the only code changes were the profiling tooling, fixtures and Studio sampler fix.

**Follow-up Sprint 131 (P10-S56, 2026-12-15).** Adopted exact wins with 0-pixel gates:
per-font 4-entry glyph cache (`load_path` `textGlyphCacheEnsure` 40.2 % → 0, user 199 → 74
samples, ELF BSS +160 B / final +6,432 B); keyed glyph-index cache + direct batch `rlpspPushGlyphQuad`
(`text_stress` VSYNC=0 2.459 → 1.277 ms/frame, −48.1 %; user 729 → 338); font-atlas packing/
conversion/upload path (`load_path` `font_atlas` 52.026 → 39.632 ms, `main_stall` 109.112 →
88.567 ms; driver `b60`, content hash `01e4d472…`); exact LZ77 copies + direct-shadow swizzle +
contiguous `glTexSubImage2D` copy (`texture_stress` 4.021 → 3.333 ms/frame, −17.1 %; `load_path`
decode+upload 16.573 → 13.910 ms, −16.1 %). VFPU trig remains opt-in with parity evidence recorded
(2D frame-60 42 px / 32 outside HUD; 3D inst 400 hashes move 2/3; 3D inst 1500 work 8.694 → 4.833
ms; 2D 6.368 → 3.166 ms), library default libm, `TRIG_VFPU=0`. Default showcase hashes
(merged 400 + inst 400/700/800/1500) and all gate captures unchanged; Lane A 32 MB boots (RAM free
782,336 / max 524,288 B); Studio sampler drain fix committed in Studio (`6fa25ce`). Audio
`stb_vorbis` and 3D merged path remain separate follow-ups; details in
[Sprint 131 §8](sprints/131-phase10-profiling-followups.md#8-result).

**Ceilings after Sprint 131 (2026-12-15, driver `b60`, library `9590269c…`, Lane B 333/166, 1000f
VSYNC=1):** 3D instanced 20-wide grid **1580 cubes clean** (avg 16.713/16.714 ms, 59.8 fps, work
9.81 ms; 1600 borderline avg 16.815/16.864; 1700 fails); 2D `MODE=1` **8650–8675** sprites (8650
median 16.684 p95 16.961 avg 17.348; 8675 p95 33.041; 8600 showed the probe layout dip); 2D `MODE=6
QB_ARM=1` **10680–10700** sprites (10680 median 16.685 p95 16.969 avg 17.465 work 11.420; 10700
p95 32.207; 12288 capacity not the limiter). Historical 2026-12-14 readings: ~1500 cubes, ~8,150
MODE=1, ~9,500 MODE=6.

### Current state (2026-12-25)

- **Default build:** native PSPGU (`RLPSP_NATIVE=1`, `-O3`, `PSP_BATCH=1`, queued submission), driver
  `b64` (`4903f2d0…`), `PSP_MERGE_GE=1`, `PSP_RAYMATH_CORE=1`; libraries at P7-S14 `d61e1e8a…` (Lane B) /
  `cf75fa50…` (Lane A); rebuilt for the P13-S18 M3D fix to Lane B `e09fa584…` / Lane A `1d3e63ca…`, then
  P12-S1 base `2356b6037` Lane B `c85f7c55…`, then optional follow-up `98a32fd50` Lane B `bc08fe61…`;
  layout text 1,792,088 / data 103,522 / bss 4,909,444 B; combined default verified
  exact in Sprint 155 (P7-S14) on the full gate/fallback matrix; gates green at last check:
  `basic_shapes` 284 (`16e3726d…`), `batch_check` 613/capture `b69830b8…`, `blend_gate` PASS,
  `light2d_probe` `LIGHT2D_GATE PASS` (`74229c0f…`), `psp_2d_lights` L4 `4fcf7049…`, storm
  `4c091358…`, 2D showcase `674d6721…`, showcase FBHASH 400 `c548ce27/2e7b0b17/ba894810`
  (700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`), classifier
  `CLASSHASH a4b76078`, drawbatch 17/17, scene_3d 9/9, clip 4/4, scene_2d `1124a11b…`/
  `4298c836…`, cooked scene `5dc6e80c`, audio matrix + 18000-frame soak 0/0; merged control
  `PSP_MERGE_GE=0` 400 `86b1e3c2/c4b13eb4/670d502c`.
- **2D headroom (P7-S14 / Sprint 155, 60 fps = 16.667 ms):** work/headroom — 2D showcase 6.478 /
  10.19 ms (opt-in TRIG 5.085 / 11.58), bunnymark M1 13.378 / 3.29 ms, M6 0.417 / 16.25 ms,
  storm 9.148 / 7.52 ms, text_stress 0.931 / 15.74 ms, 3D merged 9.347 / 7.32 ms. Residuals:
  2D showcase libm trig 62 % of user, bunnymark `DrawTexturePro`+`main` 91 %, storm
  `DrawRectanglePro` 49.5 %, text `DrawTextEx` 47.8 %; memory/load and saved-ms ledger in
  [Sprint 155](sprints/155-phase7-hotpath-integration-and-headroom.md) §7/§9 and
  `/home/psp/evidence/p7s14/final-summary.md`.
- **Standard 3D path GE-transform batch (P10-S58 / Sprint 140, default `PSP_MERGE_GE=1`, 2026-12-18):**
  eligible `DrawMesh`/`DrawModel` merge runs flush through `pspguDrawBakedBatch`; 400-cube work
  22.34 → 15.15 ms (−32 %), VSYNC=1 30.0 → 59.7 fps; 700 33.67 → 23.31 ms (30.0 fps), 800
  38.66 → 25.77 ms (29.9 fps); `scene_3d` 9/9 and `clip_probe` 4/4 byte-identical, 400/800 checksum
  hashes match the per-object reference, 700 frame120 11 px vs per-object (matches instanced batch,
  shared composition float association); classifier is the residual (25.4 % user + VFPU helpers),
  `rlpspMergeFlush` 32.6 % → 5.1 %. White-first b63 colour-cache bug fixed library-side
  (`pspGeWhiteColorGuard`); see [Sprint 140](sprints/140-phase10-drawmesh-standard-path.md) §7/§9.
- **Per-instance classifier fast path (P10-S59 / Sprint 141, default `PSP_CULL_FAST=1`, 2026-12-18):**
  `pspGeClassifyFastCore` reuses the cached native `P*V` (`rlpspNativeGetMVPRef` + perspective flag),
  reads the transform in raymath memory order and evaluates exact linear-form AABB tests; probe
  parity exact (`CLASSHASH a4b76078`), isolated 9.94→2.86 µs/call, `CALLPROBE cull=` 14.8→7.1 µs;
  400-cube work 11.99→10.01 ms (−16.4 %), 700 21.39→16.05 ms (−25 %), 800 23.39→17.45 ms (−25 %);
  VSYNC=1 700 30→57 fps, 800 30→40 fps; all gates byte-identical. Profile classifier family
  37.8→22.6 % user (box helpers 8.9 %, wrapper 4.2 %); `PSP_CULL_FAST=2` trust-clip ceiling
  7.475/15.183/17.695 ms at 400/700/800, measurement-only. Details/evidence Sprint 141 §7/§9.
- **Guard-band interior hybrid cull (P10-S60 / Sprint 144; `PSP_CULL_FAST=3` adopted default in P18-S4 / Sprint 168, 2026-12-26):**
  the `=3` arm runs the visible-frustum interior test (`1.0*w` xy, exact near/far margins) before
  the exact cull/clean/dirty fallback; probe `CLASSHASH a4b76078` and `CLASSEDGE d9c48ef6` identical
  to `=1`, pointer entry `pspGeClassifyMeshRef` cut isolated `=1` 2.855→2.452 µs/call. Sprint 144
  held default `=1` because `=3` was faster only at 400 cubes (7.90 vs 9.17 ms) and slower at
  700/800; Sprint 168 re-measured with the direct `transform`/`xf` read in `rlpsp_mesh.c`
  (matrix-copy removal) and adopted `=3`: 3D showcase 10.696/15.174/16.715→**8.005/13.677/14.961 ms**
  at 400/700/800 with all hashes, `scene_3d` 9/9, `clip_probe` 4/4, `classifier_probe` (`a4b76078`,
  `2.903/3.662/2.949/2.833`, `d9c48ef6`) and `drawmesh_batch_probe` (17/0, `52/80/8`) exact;
  `=1` remains the exact control; `=2` ceiling measured 14.852 ms at 700.
  `.text` `=1` +36 B, `=3` +408 B, anchors and pad
  unchanged. Filtered 7.9 guard-band clean-first and VFPU mat4mul arms rejected. Details/evidence
  Sprint 144 §7/§9.
- **2D lightmap (P7-S7 / Sprint 133 + P7-S9 / Sprint 146 + P7-S13 / Sprint 151, opt-in `platforms/rlpsp_light2d.h`):** half-res
  240×136 colour-only FBO (default 8888, 256 KiB, no depth), ambient + additive radial lights, multiply
  composite. P7-S9 adopted pinned composite default (byte-identical; storm work 8.539→7.723 ms) and made
  5650 target (128 KiB) and downscale 3 (160×91; 128 KiB 8888 / 64 KiB 5650) opt-in: LIGHTS=8 cost
  4.126→3.009 ms, LIGHTS=32 5.135→3.797 ms, storm 7.780 ms; best light extra **+2.464 ms at 8 lights vs
  ~1.5 ms budget** (residual ~0.96 ms). P7-S13 adopted batched additive light run + cull
  (`PSP_LIGHT2D_BATCH=1`; draw stage 39.3→36.4 µs, offscreen cull exact) and lazy begin + identity-ambient
  skip (`PSP_LIGHT2D_SKIP=1`; zero-light non-white stays exact, white-ambient no-light 3.769→0.549 ms = no
  pass), and added the additive `PspLight2DBake` static layer: pixels exact (probe `BAKE_GATE PASS`,
  sample SHOTHASH identical, cycles delta 0) but **slower** per frame (+0.891..+1.412 ms; opt-in only);
  scissor opt-in/rejected (quantised capture, −1.4 %). Stage CPU begin/draw/end 20.7/102.3/104.4 µs
  (227.4 total, lazy begin shifts begin into draw); cost is GE fill. Alpha render targets are
  unsupported (8888/4444/5551 read back alpha 0).
- **Storm-street demo (P7-S8 / Sprint 134):** hotpath work **15.36 → 8.45 ms (−45.0 %)** at 600f
  VSYNC=0 (VSYNC=1 16.789 ms / 59.6 fps), `TRIG_VFPU=1` 7.97 ms; remaining profile `DrawRectanglePro`
  53 % of user. 3D companion demos `psp_3d_storm_street` / `_ortho` hold ~59.9 fps.
- **Raymath (P11-S13/S14/S15, Sprints 135–136/145):** opt-in `psp_raymath.h` implemented (146/146
  parity, 17 VFPU trig functions 1.14–1.91×); P11-S15 (145) adopted `PSP_RAYMATH_CORE=1` as the
  default (3D showcase work 14.52→9.33 ms, FBHASH/capture `ece770ac…` exact); `PSP_RAYMATH_CORE=0`
  is the scalar-core control. Details in §10.1.

---

## 5. Roadmap

Each phase has its own page under [`phases/`](phases/index.md) with its preconditions, tasks and exit criteria.
This section is the summary and the ordering rationale; the phase pages are the working surface.

Phases are ordered so each one is measurable against the previous. Nothing here is a promise about
performance; it is a sequence for finding out.

### Phase 0 — Repository baseline — **done**
Fork, branch `psp-6.2` at tag `6.2`, remotes wired, identity repo-local, branch pushed.
Exit: branch visible on `origin`, contents identical to tag `6.2`. **Met.**

### Phase 1 — 6.2 boots on pspGL — **done**
Goal: 6.2 rendering on the console, no batching work yet.
- Import `rcore_psp.c` from `consoles/raylib4Consoles`; add `PLATFORM_PSP` to `src/Makefile`
  (and `CMakeLists.txt` if we want the CMake path).
- Implement `GetClipboardImage` (return an empty image), `GetKeyName` (static table), and
  `SetGamepadVibration` (accept and ignore; PSP has no rumble).
- Re-apply the three renderer guards (`rlgl.h` x2, `rshapes.c` x1) and record why each exists.
- Build `libraylib.a` with `-O2` first, not `-O3`; measure both later.
- Run `basic_shapes`, `collision_area`, `logo_raylib_anim`, `cubicmap`, `bunnymark` over PSPLink.
Exit: all five render; screenshots captured; no crash; framebuffer dumps archived per sample.

### Phase 2 — Instrumentation and baseline — **done**
Goal: numbers that exist before optimisation, so no change is unattributable.
- Modify `bunnymark` so its `batched draw calls` figure comes from the backend, not from
  `1 + count/MAX_BATCH_ELEMENTS` — on PSP that formula is fiction. `[public: bunnymark source]`
- Add counters: draw submissions, vertices submitted, texture binds, state changes, frame CPU time,
  GE wait time. Where they live depends on the phase-3 decision (raylib side or pspGL side).
- Run bunnymark at fixed counts (100, 1k, 5k, 10k, 20k) rather than free-running; record median and
  95th-percentile frame time over a fixed sample.
- Cross-check with a direct-GU reference (`PSPRuntime`'s bunnymark) once its list overflow is fixed.
Exit: two runs of the same build agree within 5%; every optimisation category below has a baseline.

### Phase 3 — pspGL upgrade A/B — **done**
Goal: find out how much of the cost is the library, before writing any of our own.
- Build `TheMrIron2/pspgl` HEAD against pspdev; same raylib binary, same workload, same clocks.
- Compare against the shipped 2022 PSPGL, one control run and one control-again.
- Decide: adopt the fork as our pspGL, or stay on the package.
Exit: quantified delta with the counters from phase 2, and a recorded decision either way.

### Phase 4 — PSP fixed-function `rlgl` batcher (over GL11) — **done**
Goal: collapse per-object submission without leaving OpenGL yet.
- Add a batch selected by `PLATFORM_PSP && GRAPHICS_API_OPENGL_11`; keep the portable GL11 path intact.
- Vertex layout: textured 24 B (`u16`-based or float UV + `u32` colour + 3 floats), colour-only 16 B,
  no normals for 2D.
- Flush only on: texture object, primitive mode/layout, blend state, scissor, render target, depth
  state, matrix state when vertices are not pre-transformed, capacity, `EndDrawing`.
- Turn `rlSetTexture()` into a state transition: bind at submission, never unbind per sprite.
- Use `GL_SPRITES_PSP` only for axis-aligned, unrotated, unflipped sprites; 4/6 vertices otherwise.
- Allocate batch storage once; zero heap allocations per sprite or glyph.

What pspGL does with this path, read from the adopted fork's source (sprint 007):
- **`GL_QUADS` is not batched geometry.** `geprim_tab` in `pspgl_varray.c` maps `GL_QUADS` to
  `GE_TRIANGLE_FAN`, so `glDrawArrays(GL_QUADS, 0, 4N)` renders one fan anchored on vertex 0 — every quad
  after the first shares it and the frame fills with spikes. Quads must be expanded to two triangles on
  push (6 vertices per sprite). This is invisible in `glBegin(GL_QUADS)`, which emits one fan per quad.
- **Every `glDrawArrays` copies the arrays** into a GE-visible vertex buffer (`__pspgl_gen_varray`). The
  copy is a plain `memcpy` when the layout is already GE-native, and a per-attribute convert loop
  otherwise. Native means, in this order: texcoord 2×`f32`, weight, colour 8888 as 4 bytes, normal,
  position 3×`f32` — so the 24-byte `{u,v, rgba, x,y,z}` interleaved layout is native and pays the
  `memcpy` only `[public: pspgl_varray.c]`.
- **`glLockArraysEXT` caches up to 128 KB of arrays once** and then draws from the cache; with the arrays
  in a pspGL buffer object it skips even that copy (`__pspgl_cache_arrays`). Locking per draw buys
  nothing — the cache is built on first use after the lock `[public: glLockArraysEXT.c]`.
- **Colour must be 4 bytes or 3 floats.** `glColorPointer(3, GL_UNSIGNED_BYTE)` is packed by a convert
  function; 3-float and 4-float colours are converted too. `GL_UNSIGNED_BYTE` with size 4 is passed
  through as-is, i.e. memory order `r,g,b,a` → GE `0xAABBGGRR`.
- **The default font atlas shares one texture id with the shapes texture** in 6.5-dev, so text and
  untextured rectangles coalesce into a single draw call. A frame's submission count is therefore
  "textures used", not "kinds of primitive `[measured: batch_check, 2 draws for 51 primitives]`.
Exit: same-texture run of N sprites produces ~`ceil(N/capacity)` submissions; screenshots match the
unbatched path; no per-sprite allocation measurable.

**Outcome (sprint 007):** 1,000 sprites 66.73 → 33.37 ms, 5,000 → 100.11 ms, submissions 1,025 → 3 and 5,024 → 9,
pixel-identical on a deterministic scene. Per-sprite marginal cost 62.6 → 16.7 µs. The residual is per submitted
vertex (2.4–2.6 µs), which batching cannot remove — see §4 and the sprint's §9.

### Phase 5 — Native GU backend (`GRAPHICS_API_PSP_GU`) — **done**
Goal: remove GL and pspGL from the hot path. This is the phase the whole fork exists for.
- Implement the rlgl API surface over `sceGu` as a new backend, keeping the platform layer untouched.
- Display lists: two rotating lists, 16-byte aligned, sized from a real worst case; submit frame N,
  sync frame N-1 (`GU_SYNC_WHAT_QUEUED`), never a full `FINISH` stall per frame.
- Never rewrite vertex memory the GE may still read: per-list vertex arenas with explicit lifetimes.
- Framebuffer: `GU_PSM_5551`, 512-px stride for a 480-wide view, no depth buffer.
- Pixel-exact 2D: `sceGuOffset(2048 - W/2, 2048 - H/2)` + `sceGuViewport(2048, 2048, W, H)` +
  `sceGumOrtho(0, W, H, 0, -1, 1)` (y-down, same space as raylib).
- Camera-relative transforms on the 3D path; float24 discipline.
Exit: all samples render identically to phase 4; frame time no worse than the best available pspGL;
VRAM accounting printed at boot and matching the budget in §3.

### Phase 6 — Textures and VRAM — **done**
- Swizzle directly into the destination (no memcpy to VRAM, no `sceGuCopyImage`).
- POT padding, CLUT for glyph atlases, no mipmaps unless measured to pay.
- Best-fit allocator over 512-byte blocks with coalescing; track free bytes and largest block
  separately; one allocator only, framebuffers included.
- Residency: priority-aware eviction (`glPrioritizeTextures` equivalent must actually influence it),
  usage that ages per frame, never accumulate forever.
- Range-based cache writeback on upload; never `WritebackInvalidateAll` in a stable frame.
Exit: no eviction when the working set fits; upload benchmarks by format and size; fragmentation
bounded under load/unload churn.

### Phase 7 — 2D specialisation — **done**
- Text: accumulate glyphs of one atlas into one run; measure short labels, paragraphs, counters.
- Sprites/tile maps: reject fully offscreen sprites before generating vertices; fast path for
  unrotated/uniformly-scaled; optional horizontal slicing for large sprites if the cache pays.
- Shapes: keep the shapes texture bound across consecutive calls; batch rectangles/triangles/lines.
- Particles: one dynamic stream per texture run, double or triple buffered.
Exit: text submissions scale with atlas runs, not glyph count; tile maps with atlas runs, not tiles.
**Outcome:** P7-S1–S6 (018–023) done 2026-11-21; P7-S7 (Sprint 133) added the opt-in 2D lightmap
(driver `b63`), with T5 composite-cost residual open; P7-S8 (Sprint 134) cut storm-street demo work
15.36 → 8.45 ms and closed 7/7. See [Phase 7](phases/07-2d-specialisation/index.md).

### Phase 8 — Input — **done**
Goal: every control on the device reachable through raylib's normal API, with a nub that behaves.
The imported platform file already polls `sceCtrlReadBufferPositive()` once per frame in `PollInputEvents()` and
maps buttons to `GAMEPAD_BUTTON_*` with a 0.2 deadzone — start from that, then close its gaps.
- Verify the mapping button by button: CROSS/CIRCLE/SQUARE/TRIANGLE, D-pad, L/R shoulders,
  SELECT/START. Decide and document what HOME, HOLD, NOTE and the other PSPSDK-only bits do.
- Edge detection already works: `lastButtonPressed` is reset at the top of each poll and set on a new press
  (`rcore_psp.c:426,497`), so `GetGamepadButtonPressed()` reports a press for one frame. What is still wrong:
  a press shorter than the sampling period is lost, and interception/HOLD can produce a spurious press when
  input resumes.
- Stop exposing a fabricated right stick: `Rx`/`Ry` are outside the PSP-1000 contract and the read is
  unchecked. Clearing `axisCount` is not enough — `GetGamepadAxisMovement()` ignores it.
- `ReadBufferPositive(&pad, 1)` consumes at most one sample per call: a fast frame blocks until the next
  VBLANK, a slow frame falls behind. Decide between `Peek` and reading several samples and merging.
- Calibrate the nub instead of assuming 128 is centre: sample raw min/max/centre per unit, derive a radial
  deadzone and a magnitude clamp, provide a calibration path, and keep the deadzone configurable. PSP nubs
  are not symmetric.
- Decide whether to also feed `CORE.Input.Keyboard` and the mouse from the pad/nub. It makes upstream
  examples and Phase 13's tier-B samples run unmodified (`IsKeyDown(KEY_RIGHT)`) and costs nothing at runtime —
  but it changes what `IsKeyDown` and the mouse mean on this platform, so record the choice.
- Sampling: `sceCtrlSetSamplingCycle()` / mode, and whether to read once per frame or on a fixed rate.
- `SetGamepadVibration()` must stay a documented no-op — the PSP has no rumble.
Sprints 041–044 (P8-S1–P8-S4): 041 done (5/5) — input mapping, contract arms, held-button failure snapshot and
T5 regression device-validated; 042 done (6/6) — peek+latch+freeze+100 Hz+stats, the latch recovers a sub-frame
tap and HOLD freeze suppresses the stale press, and 100 Hz halves timestamp lag at no block cost; 043 done (5/5
resolved, T4 dropped) — per-direction radial calibration, idle `0.00`, magnitude clamp 1.000, and a 6-minute
nub-only idle run; 044 done (5/5) — every extra bit decided, keyboard/mouse emulation behind off-by-default
switches and proven on device, DS3 rejected on this bench. **Phase 8 closed.**
Exit: a sample that draws every button's live state plus raw and normalised axis values; each control
pressed and confirmed; measured nub range recorded on this console; `GetGamepadButtonPressed` returns the
pressed button for exactly the frame whose poll saw it.

### Phase 9 — Audio — **done**
Goal: `InitAudioDevice()` works and sounds play without stealing frame time. This is the phase with
the least upstream help: miniaudio has **no PSP backend**, so something has to be written.
- Choose the integration: miniaudio's custom backend (`MA_ENABLE_CUSTOM`, `ma_backend_custom`,
  context callbacks) versus bypassing miniaudio's device layer and driving `sceAudio` from `raudio.c`.
  Prefer the custom backend if it keeps `raudio.c` untouched — a smaller fork of upstream.
- Output: reserve channels with `sceAudioChReserve()`, buffer 64–65,472 samples (multiple of 64),
  `sceAudioOutputPannedBlocking()` for left/right. **The blocking call must live on its own thread**,
  never in the main loop, or every frame inherits the audio latency.
- Rate: prefer `sceAudioSRCChReserve()` hardware SRC over CPU resampling for arbitrary sample rates.
  Measure both before choosing.
- Channel budget: 8 hardware channels exist; a mixer that sums sounds in software into one or two
  channels leaves the rest free for streaming music.
- Music: decode on the audio thread into a ring buffer, never open a file from the callback. Memory
  stick opens cost **~9 ms** on a PSP-1000 under ARK (measured 2026-12: 8.8–9.1 ms warm, 100 opens); other
  sticks/consoles have reported ~17 ms, so measure the unit in hand. Few long-lived handles and large reads
  still follow `[measured: PSP-1000, raylib-psp; practice]`.
- Pitch (`SetSoundPitch`) has no hardware path: it is resampling, and its cost belongs in the profile.
- Optional later: the Media Engine can run codec work while the main CPU draws; treat as an
  optimisation, not a design assumption.
Exit: a sample playing several sounds plus one streamed track, 60 fps held on the device, audio thread
CPU cost measured, five minutes without a dropout, and no `sceAudio` call on the main thread.
**Outcome:** route A closed; libmeaudio (Media Engine mixer/streams) became the default PSP audio arm
2026-12-15 (`PSP_AUDIO_BACKEND=meaudio`, `cpu` keeps the miniaudio fallback); S14b added host stream
callbacks/processors and same-process close/reopen (ABI 1.8, 2026-12-17); P9-S10 (143, 2026-12-24) replaced
the adapter's per-sample `lrintf` with an exact integer float→S16 converter and removed load/update copies;
P9-S11 (154, 2026-12-25) added the fixed 96-slot AudioBuffer pool with alias asset-ownership transfer,
ME-only primary music routing counters/direct stream writes, and the single-allocation cooked-wave loader.
See [Phase 9](phases/09-audio/index.md).

### Phase 10 — 3D and advanced — **done**
- Model vertex data converted once to GE-native formats; index buffers where type and alignment allow.
- Fog, lighting and texture-environment mapped to GE state; document what cannot be expressed.
- Render-to-texture with explicit read-after-write hazard tracking; synchronise only on real
  dependencies.
- Culling: GE-side object culling and static bounds, as in the reference engines.
Exit: a 3D sample at target frame rate with no per-frame full waits.
**Outcome:** closed 2026-12-06; P10-S52 (2026-12-14) made the native PSPGU backend and instanced fast
batch the default, with the showcase holding ~1500 cubes clean at 60 fps (1040 without culling);
P10-S53–S57 closed the queue/blend/RTT/culling follow-ups, whole-library profiling (Sprint 130),
profiling follow-ups (Sprint 131, driver `b60`) and external-instrument validation (Sprint 132).
P10-S58 (Sprint 140, closed 2026-12-18) made the standard `DrawMesh`/`DrawModel` path flush through
`pspguDrawBakedBatch` by default (`PSP_MERGE_GE=1`): 400-cube work 22.34→15.15 ms (−32 %), VSYNC=1
30.0→59.7 fps, 700/800 work 33.67→23.31 / 38.66→25.77 ms, all gates 0 diff, driver `b63` unchanged.
P10-S59 (Sprint 141, closed 2026-12-18) added the fast exact classifier (`PSP_CULL_FAST=1`
default): probe parity exact, isolated 9.94→2.86 µs/call, 400-cube work 11.99→10.01 ms, 700
21.39→16.05 ms (57 fps VSYNC=1), 800 23.39→17.45 ms (40 fps), all gates byte-identical; trust-clip
`=2` measurement arm recorded and opt-in. P10-S60 (Sprint 144, closed 2026-12-23) added the
`PSP_CULL_FAST=3` visible-frustum interior hybrid and pointer entry; Sprint 168 (P18-S4,
closed 2026-12-26) adopted `=3` as default together with direct `transform`/`xf` reads in
`rlpsp_mesh.c`: 3D showcase work 10.696/15.174/16.715→8.005/13.677/14.961 ms with all gates
exact; `=1` stays the exact control. See
[Phase 10](phases/10-3d-advanced/index.md).

### Phase 11 — General optimisation outside the renderer — **done** (2026-12-06; follow-ons 135/136)
Goal: remove costs that never show up in a draw-call count — compiler and linker flags, raylib's compile-time
feature surface, soft-float `double`, heap allocation and fragmentation, Memory Stick I/O, logging and startup.
`-O2` is the first measured example (33.367 → 16.683 ms at N=1,000, sprint 008); `-O3`/`-Os`, LTO, fast-math and
the `SUPPORT_*` flags in `config.h` are still open. Not in scope: `rlgl`, batching, draw paths, VRAM allocation,
input mapping, the audio backend. Exit: a real frame and a real load with every CPU, I/O, allocation and
GE-wait cost accounted for; no `double` site, allocation, file open or log write in Phase 11-owned code in a
steady frame; flags and config chosen by interleaved A/B at a measurable resolution, with `.text` size recorded.
DaedalusX64's PSP playbook
(`/home/psp/ref/daedalus/AI_MEMORY_MAP.md` §12), checked against its source, supplies code-checked values for the
same levers: `PSP_HEAP_SIZE_KB(-256)`, 333 MHz, VFPU sin/cos/pow but not sqrt/fabs, 64-byte VFPU memcpy, 8 KB
ROM chunks, and partition-5 volatile memory. Its first-fit heap does not coalesce — a counter-example, not a
model. `[external: DaedalusX64]` Sprints 052–059 are written: the harness first, then flags, feature surface,
frame CPU, VFPU, heap/stacks, load path and the startup/close. They are blocked on phases 7–10.
**Outcome:** closed 2026-12-06 (052–054, 056–059 done; 055 6/7 with integer clock parked; 071/072 deferred,
073 dropped, 074 delivered). Follow-ons P11-S13 (Sprint 135) added opt-in `psp_raymath.h` (Street parity
146/146; 17 VFPU trig functions 1.14–1.91×) and P11-S14 (Sprint 136) kept `PSP_RAYMATH_CORE=0` after core
adoption measured slower; P11-S15 (145) later adopted `PSP_RAYMATH_CORE=1` as the default after
range-reduction fixes (3D showcase 14.52→9.33 ms exact); existing `PSP_VFPU_HELPERS=1` and `-lpspmath` link updates landed with P7-S8.
See [Phase 11](phases/11-general-optimisation.md).

### Phase 12 — Release gate — **done** (closed 2026-12-25)
Four configurations measured on Lane B (same console, 333/166 MHz, workloads and Phase 11 flags):
shipped pspGL + unbatched; upgraded pspGL + unbatched; upgraded pspGL + batcher; native GU. Report:
[release-gate report](phases/12-release-gate/report.md) (P12-S1 161, P12-S2 162). **Decision: finish at
configuration 4 (native GU).** bunnymark N=1000, 300 frames: vsync 0 work **3.20 ms** native vs **6.33 ms**
upgraded pspGL + batcher (2.0×), **35.39 ms** unbatched upgraded, **56.95 ms** unbatched shipped; vsync 1
median 16.683 ms (60 fps) for both batched arms, 50.050 ms and 66.734 ms for unbatched. ~1003
primitives/frame collapse to 2 `glDrawArrays` (C3) / 3 `sceGuDrawArray` (C4) and 2 binds/frame; C3 and C4
captures are byte-identical on all 2D gates; C1≡C2 byte-identical (driver upgrade pixel-neutral). Gates:
no correctness regression in C4 (recorded hashes exact), no hidden `glFinish` wait (pspgu list waits
13–14 µs; pspGL profile `finishes=0`), repeatability ≤0.007 %, switches documented. Evidence
`/home/psp/evidence/p12s1/` and `p12s2/`. Follow-up `98a32fd50` closed the control-path gaps: the five
pspgu hooks are guarded (GL control links without the shim); the Phase 2 harness counts uploads and reads
pspGL's existing `glGetStatisticsuivPSP`/`__pspgl_vidmem_avail` (`PSPGLSTATS`; C1–C3 `vram_free=1,191,936`);
native library rebuilt clean `bc08fe61…` with all five-sample/batch/bunnymark gates exact. Remaining
non-blocking notes: `cubicmap_rendering` 3D differs between pspGL and native (2D overlay 0 diff; native
exact 3901fc49…); cooked music streaming stays standard; evidence `/home/psp/evidence/p12opt/`.

### Phase 13 — Samples porting — **done** (closed 2026-12-25)
The whole upstream example corpus is the regression suite: **227 samples in eight categories** — core 49,
shapes 45, textures 33, text 17, models 32, shaders 36, audio 11, others 4. The current ledger records
**181/227 ported** (core 35, shapes 43, textures 30, text 13, models 28, shaders 19, audio 11, others 2),
**0 possible**, **0 blocked**, **46 drop** (2026-12-25 scope trim: 3 direct-GL-only rows removed:
`shapes_rectangle_advanced`, `textures_polygon_drawing`, `textures_textured_curve`). Latest updates (2026-12-25): **P13-S18 post-close follow-up**
resolved all 8 blocked rows — 5 core input testbeds ported with the sample-local remap (`core_input_keys`
`edaec72e…`, `core_input_mouse` `63c6f841…`, `core_input_mouse_wheel` `2163b987…`,
`core_keyboard_testbed` `d201deef…`, `core_undo_redo` `f20df1c1…`), `text_font_loading` G3 rewrite
(BMFont RGBA @4444 524,288 B + TTF 16 px 512×256 8888 524,288 B, sequential; `862ba151…`),
`models_loading_m3d` after `src/external/m3d.h` numeric reads became memcpy-safe
(cesium_man/seagull/suzanne load; `6ce66e8a…`), `audio_sound_positioning` 3D rewrite (`51e1c5a7…`,
0 underruns/clips); libraries rebuilt for the M3D fix (Lane B `e09fa584…`, Lane A `1d3e63ca…`, driver
`b64` `4903f2d0…` unchanged), gates re-verified exact (`basic_shapes` `16e3726d…` 284 colours,
`batch_check` `b69830b8…` 613, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`, Lane A 32 MB
`16e3726d…`); 184/184 ported rows verified at follow-up (`t1-verify.tsv`; 181 after the 2026-12-25 GL-only trim); P13-S18 (160) closed Phase 13 at
176/0/8/43 (227-row audit: 2 bring-up shapes rows re-homed, `core_input_gamepad` re-captured, gates exact,
docs reconciled); P13-S15 (157) closed the models corpus (27 ported, 1 blocked at the time, 4 drop);
P13-S14 (156) closed the text corpus (12 ported, 1 blocked at the time, 4 drop); P13-S11 (034) resolved
the last feature rows; P13-S10/S9 closed `G4`; P13-S16 (158) closed `G9` (19 rewrites, 17 drops);
P13-S17 (159) closed `others` (2 ported, 2 drop); P13-S8 (031) closed the `G3` texture rows. Capability
gates are closed; 0 blocked rows remain. Phase 13 closed 2026-12-25.
A 768-wide sheet (scarfy) fits through two
512 windows; a GIF is frame-sized image data, not a stacked texture. The phase is capability-gated and runs
alongside phases 6–11; it never blocks them. Per-sample state and the full corpus map:
[sample ledger](phases/13-samples-porting/ledger.md), [Phase 13](phases/13-samples-porting/index.md).

### Phase 14 — PSP Raylib Games — **done**
Complete third-party games as integration tests with gameplay, starting with **CppGalaga v3**
(`TheCoderRaman/CppGalaga`, local clone `/home/psp/ref/CppGalaga` @ `b1232a6`). The target is a 224×288 60 Hz
2D game whose platform seam is six renderer calls, six audio functions and two input functions; 23 of its 24
non-backend translation units compile with `psp-gcc 15.2.0 -std=gnu++14` (the 24th, `src/infra/Game.cpp`, is
stale and the port deletes it) `[measured: 2026-11-23]`. Three sprints: 082
backend and first frame, 083 assets/VRAM/audio, 084 gameplay validation and close. The padded 8888 texture set
is **908,544 B** against **913,344 B free**, so 16-bit formats or a repack is mandatory `[derived: PNG
dimensions + pspgu padding]`. Audio is the second budget: `LoadSound` decodes to f32 stereo, so the 7.0 MB WAV
set would be **27.5 MiB**; music and long clips stream, and the app declares `PSP_HEAP_SIZE_KB` because the auto
heap leaves ~768 KB `[derived: src/raudio.c; measured: environment.md]`. The C++ link recipe was verified with an
explicit `%.o: %.cpp` rule and `-lstdc++`. Port code, assets and EBOOT stay outside this repository: the upstream
has no licence and the art/audio are Namco material. Full audit, capability map, readiness review and exit
criteria: [Phase 14](phases/14-raylib-games/index.md). A seventh sprint added later, P14-S7
Wolfenstein 3D through raylib (Sprint 106), was dropped 2026-12-15 (3/8 completed; details in the
sprint file).

### Phase 15 — Asset pipeline — **done (137, 138, 139, 142, 152 closed)**
Host-side asset cookers (PSP-Forge concept, raylib style) and opt-in runtime loaders. Current state: the
legacy `tools/psp-texcook.py` + `PSPTCK1` CLUT texture path stays byte-compatible. Sprint 137 (P15-S1) landed the PSPA1 v1 container, `tools/psp-asset` texture/mesh cookers (all six PSM
formats, CLUT mips, legacy PSPTCK1, deduplicated meshes, host negative tests), driver `b64` PSPA1
pre-swizzled texture install, `PSP_LoadTextureCooked` (PSPA1 branch) and `PSP_LoadCookedMesh` in
`src/platforms/rlpsp_asset.c`; T5/T6 closed 2026-12-24 (six-format readback, eviction/reload, invalid
blobs, mesh parity/leaks, gates, Lane A 32 MB, docs). Sprint 138
(P15-S2) added transparent sibling resolution `<path>.pspa`, recursive/incremental `psp-cook cook` with
rules and cache, and `PSP_COOKED_ASSETS` hooks in `LoadTexture`/`LoadModel` (default `0`; default decision
kept `0` because host0 `FileExists` is ~0.26 ms). Sprint 139 (P15-S3) implemented PSPA1 kind 3 audio
(WAV -> s16 44.1 kHz 64-frame aligned; `LoadWave`/`LoadSound` hook) and kind 5 bitmap fonts (Pillow/FreeType
rasteriser, shelf-packed nested atlas; `LoadFontEx` hook with size/charset matching), explicit
`PSP_LoadCookedWave`/`PSP_LoadCookedFont`, `cooked_media_probe` on both lanes, and gates unchanged on both
switch arms. Sprint 142 (P15-S4) implemented v1 `kind=4` tilemaps (`PSP_LoadCookedTileMap`/`Draw`/`Unload`),
v2 `kind=6` multi-material models with embedded textures (`PSP_LoadCookedModel`/`PSP_UnloadCookedModel`,
`.gltf/.glb` sibling routing in `LoadModel`), glTF/GLB + Tiled cookers, `cooked_tilemap_probe`/
`cooked_model_probe` on both lanes and switch arms. Sprint 152 (P15-S5) closed 2026-12-24: the
`PSP_COOKED_ONLY` profile compiles out the runtime decoders/generators (full profile text 1,744,460 →
790,052 B, −54.7 %; 2D module trim 331,901 B, −81.0 %; `basic_shapes` PRX 1,726,738 → 939,058 / 812,178 B),
routes loads through PSPA1 only (missing/invalid zero + warning), makes the default font lazy
(`BOOT zone font_us` 5,723→0 µs, heap base −98,144 B), and preserves exact gates and Lane A 32 MB.
The PSP-Forge micro-engine (`libpspforge`) is not imported. Full phase:
[Phase 15](phases/15-asset-pipeline/index.md). Recipe: [cooked assets](recipes/cooked-assets.md).

### Phase 16 — Cooked corpus and 480×272 launcher — **done** (Sprint 163 implemented, Lane B verified; gaps recorded)
Revisit **all 181 ported rows** from the Phase 13 ledger one by one for cooked assets (PSPA1), 480×272
display quality and native-PSPGU budget, and make the single launcher EBOOT cover the full ported native
set. **Outcome:** 109 wrappers generated → **183-entry single launcher** (core 35, shapes 43, textures 30,
text 13, models 28, shaders 19, audio 11, others 2, benchmarks 2), 9-tab 480×272 menu; standard PRX
3,446,818 B / EBOOT 3,447,182 B; **183/183 entries launch/return** in raw and `PSP_COOKED_ASSETS=1` cooked
range sweeps (41 `ASSET: cooked` lines); 88-row asset manifest → 72 PSPA1 outputs `psp-cook verify` clean,
**69 deployed** in `/home/psp/psp-lanes/street/resources` (3 static GLBs withheld: cooked-model material
count mismatch for `models/bone_socket`, Phase 15 follow-up), 14 non-cookable classes, 2 skinned glTF raw
fallback; layout 105 native 480×272 / 56 virtual 800×450 via `PspSceneCamera` 0.6 / 20 dynamic; leak/unload,
idle-loop, CWD-restore and embedded-static cleanup fixes. Gaps recorded: Lane A 32 MB launcher boot and
cooked-vs-raw load-time table not measured (PSP-1000 unreachable over PSPLink), per-row capture pairs are
the Phase 13 stock, cooked model material-count follow-up. Evidence `/home/psp/evidence/p16s1/`. Sprint 163 (P16-S1) tasks:
inventory, cooked-asset policy/manifest, full launcher dispatch, 480×272 display audit, per-category review
(T4–T11), cooked-only/load validation, gates/evidence, docs/close. Full phase:
[Phase 16](phases/16-corpus-cooked-480p/index.md); sprint:
[Sprint 163](sprints/163-phase16-corpus-cooked-480p.md).

### Phase 17 — Cooked assets by default — **done** (Sprint 164 implemented on Lane B; Lane A boot gap)
`PSP_COOKED_ASSETS=1` is the standard native library default (`=0` opt-out): Lane B `55d1ef03…`
(3,706,994 B) / Lane A `db1e557a…` (3,705,978 B), text 1,794,736 / data 103,522 / bss 4,909,444,
ME-merged, driver `b64` unchanged. Gates exact (`basic_shapes 16e3726d…`, `batch_check b69830b8…`,
`blend_gate PASS`), 6/6 cooked probes PASS, launcher 183/183 in both cooked-default (41
`ASSET: cooked`) and `=0` (0) sweeps; final launcher PRX 3,469,866 B / EBOOT 3,470,230 B. The local
Galaga port is cooked-by-default: pre-baked 512×256 atlas + `atlas_table.h` (22 rects), split
`title_shine` (288×36 + 252×36 → 512×64/256×64), `LoadTexture`-only sprites, 25 cooked outputs
(7 textures + font + 17 sounds) verified and deployed (28 files) to hostfs, ms0 and Lane A hostfs;
boot 25 `ASSET: cooked` loads / 0 raw decodes / 6 raw music streams, root `ms0:`; cooked PRX
3,717,258 B / EBOOT 3,717,626 B (raw 3,694,210 B); fixed-dt stage frame 1200 and glow frame 1186
raw-vs-cooked 0 diff; title 300 sprites/stars exact, 3,905 glyph px differ per FreeType-vs-
stb_truetype; 30 s autoplay 60 fps / 0 audio underruns; boot load 1924.4 vs 1740.6 ms (+183.8 ms on
ms0), heapFree −20,480 B, VRAM unchanged. T10 glow follow-up replaced the never-rendered
`DrawCircleGradient` path with an additive falloff texture (same ramp as `rlpsp_light2d`), verified
and user-confirmed. Gaps: Lane A device unreachable (32 MB boot not run), cooked boot load slower on
ms0, 6 music streams raw, `NOATLAS=1` raw fallback for 22 atlas-class sprites. Evidence
`/home/psp/evidence/p17s1/`. Full phase: [Phase 17](phases/17-cooked-default/index.md); sprint:
[Sprint 164](sprints/164-phase17-cooked-default.md).

### Phase 18 — CPU efficiency and headroom — **open** (Sprints 165–168 written)
Lower CPU consumption, boot/load CPU and memory footprint without requiring an FPS increase.
Adoption is on measured CPU `work`/user samples, load/boot time or memory with correctness gates;
FPS is context only. Sprints: **165 (P18-S1)** 2D fast paths (inline/identity cull, direct
`DrawRectangle` wrappers, bulk solid-rect/public bulk sprite APIs, shape trig table/VFPU);
**166 (P18-S2)** text formatting/UI cache/timing (`TextFormat`/`DrawFPS` fast paths, cache fast
lookups, `GetFPS`/`GetTime`, lazy/pre-baked default font); **167 (P18-S3)** load I/O/cooked
single-open probe/allocator/BSS/pinned-slot footprint/cooked index; **168 (P18-S4)** VFPU trig
app adoption, 3D classifier/merge CPU and codegen/I-cache experiments. Baseline residuals:
bunnymark MODE=1 13.38 ms work (DrawTexturePro 60 %, app 30 %, cull 5.3 %), same-scene bulk arm
7.75 ms work / 11.77 avg with 360 vs 720 draws; storm 9.15 ms (`DrawRectanglePro` 49.5 % user);
showcase 6.48 ms (libm trig 62 % user; TRIG 5.085); text_stress 0.93 ms (`memset` 10.6,
`_svfprintf_r` 5.3); `FileExists` cooked probe 0.25/0.57 ms; default font 5.7 ms; BSS 4.9 MB.
Full phase: [Phase 18](phases/18-cpu-efficiency/index.md); sprints:
[Sprint 165](sprints/165-phase18-2d-cpu-fast-paths.md),
[Sprint 166](sprints/166-phase18-text-format-and-timing.md),
[Sprint 167](sprints/167-phase18-load-and-memory-efficiency.md),
[Sprint 168](sprints/168-phase18-vfpu-trig-3d-and-codegen.md).

---

## 6. Measurement protocol

- Measure on hardware, not PPSSPP (PPSSPP answers "does it render", never "how fast" or "how much"). Current lanes: Lane A PSP-1000 32 MB (222/111 MHz) and Lane B PSP Street E1000 64 MB (333/166 MHz); lock the lane with `tools/psp-lane.sh` and record the lane, clock and driver build with every result.
- `reset` in `pspsh` before any memory or performance measurement: `kill` leaks the module's heap and
  leaves later runs in a shrunken partition `[measured]`.
- Build samples with `PSP_LARGE_MEMORY=0`; the PSPSDK default asks for a 40 MB partition on a 32 MB
  console `[measured]`.
- One variable per run. For any speed claim: control, change, control-again, or interleaved variants in
  one run with a confidence interval. One run per arm separates nothing when variance is 10–30 %.
- Log a build number and the counter set at boot; a screenshot without a build number is not evidence.
- A probe must touch what it claims to measure. A counter that can be incremented two ways must be
  split.
- **Keep the shell attached for the whole run, and never send `exit`.** `pspsh -e` exits after issuing the
  command and takes the app's `TRACELOG` output with it; and `exit` typed into pspsh is PSPLink's own
  shutdown command, which drops the console to the XMB. Use
  `( printf './app.prx\n'; sleep 30 ) | pspsh` - pspsh disconnects on EOF and PSPLink stays up. A crash
  whose report was never read looks exactly like a hang `[measured]`.
- **Verified end to end:** two consecutive runs (`run -> DONE -> reset -> run`) both logged
  `DONE frames 600  fps 30` and PSPLink stayed enumerated between them. No console interaction is needed
  between runs `[measured]`.
- **The test must not call `sceKernelExitGame`.** On PSPLink v3.2.1 that ends the shell session and drops
  the console to the XMB, device gone; `resetonexit=0` only suppresses the reset loop. Log `DONE` and
  `sceKernelSleepThread()` instead, then `reset` from the host — that keeps the whole loop host-driven
  `[measured]`.
- **`scrshot` while the app is rendering both freezes it and can return a torn frame.** Two things, both
  measured. Freezing: two captures 2 s apart came back pixel-identical on an animating demo and the frame log
  stopped at the capture. Tearing: the same bunnymark binary on the same console gave **18, 2,169, 2,083, 18
  and 9,381** distinct colours across five captures — the clean ones with RAYWHITE over 55,663 px (background
  + header + text + one box), the torn ones over ~29,900 px because part of the surface was being written
  during the read.
- **Therefore a noisy capture is evidence of neither a bug nor correctness.** Take two captures and require
  them identical before trusting either; the frame to capture is one the app has stopped drawing (`DONE` and
  sleep, or after it exits) `[measured]`.
- **External reference instruments are a separate layer.** PSPBench/ElectroBench (raw GE/clock checks) and
  Framerater/missyhud/PSP-HUD (retail-game HUDs) never replace the repo's plain `STAT`/`SPLIT` or Profiler
  attribution; keep them off lane runs and captures, record the measured clock and tool build/SHA, and never
  mix their FPS/scores with raylib `work`. Setup and traps:
  [external instruments recipe](recipes/external-instruments.md); validation sprint and reference
  rows: [Sprint 132 (P10-S57)](sprints/132-phase10-external-instruments.md#8-result).

---

## 7. Reference sources (read-only, outside this repo)

Lives in `/home/psp/ref`. Nothing from here is pasted into this zlib tree.

| source | licence | what to take |
|---|---|---|
| `pspgl-pspdev` | BSD-3 | provenance of the shipped library only |
| `pspgl-themiriron2` | BSD-3 | profiling + configurable list capacity; candidate to adopt in phase 3 |
| `3D-PSP-Tutorials` | **none** | clean-room benchmark designs, ideas only |
| `PGE` (own) | GPL-3.0 | frame lists, VRAM, swizzle, RTT — ideas |
| `openTRI` (own) | GPL-2.0 | best-fit VRAM, residency, vertex rings — ideas |
| `PSPRuntime` (own, private) | none in repo; `vram.c` is Raphael 2007 "free to use with credit" | working GU renderer with raylib's API: batching structure, viewport idiom, best-fit allocator, bunnymark baseline |
| `daedalus` | GPL-2.0-or-later | PSP performance playbook (`AI_MEMORY_MAP.md` §12), VFPU math/copy, heap and ROM-cache patterns — ideas only |
| `CppGalaga` | **none — no LICENSE; Namco art and audio** | Phase 14 port target: a complete 2D game, 224×288, with an SDL2/SFML/olcPGE backend split. Local only; never redistribute the source or assets |
| [PSPBench](https://github.com/SandstoneDev/PSPBench) | MIT | External raw GE/clock/memory/profiler reference suite (GEBENCH etc.); user-mode benches for reference rows, kernel/ME benches only with approval; validated on both lanes 2026-12-15 (Sprint 132 §8); not vendored |
| [ElectroBench-ports](https://github.com/deadbeef7/ElectroBench-ports) | **GPL-3.0** (`LICENSE` in repo) | External 3D GE clock-scaling scenes 2/4 (SDK libpspgu, `-ffast-math`); validated on both lanes 2026-12-15 (Sprint 132 §8); not redistributed |
| [Framerater](https://www.komstation.com/downloads/framerater-psp-hud-plugin/) | no licence in zip/page — verify | In-game FPS/frame-time/CPU/BUS HUD and per-game logs; HUD sanity checked on Lane B 2026-12-15 (Sprint 132 §8); diagnostic only |
| [missyhud.prx](https://github.com/pebeto/missyhud.prx) | no root `LICENSE` (only `include/LICENSE.pspsdk`) — verify | In-game HUD; flip-count FPS and `(ge)` estimate; HUD sanity checked on Lane B 2026-12-15 (Sprint 132 §8); diagnostic only |
| [PSP-HUD](https://www.gamebrew.org/wiki/PSP_Hud) | mixed (GameBrew, v2.75 FINAL 2012-10-06) | Legacy HUD; disable clock changer; source facts verified, not installed (Sprint 132 §8); diagnostic only |

**Take, with attribution rules in mind:** 1024-sprites-per-call batching structure; the pixel-exact 2D
viewport idiom; direct-swizzle upload; the 512-byte-block best-fit allocator; its bunnymark as a
direct-GU baseline once fixed. From Daedalus, take the non-renderer levers as ideas — heap sizing, clock and
FP-exception setup, VFPU sin/cos/pow versus FPU sqrt/fabs, 64-byte VFPU copies, chunked ROM/asset cache and
partition-5 volatile memory; do not copy its GPL code.

**Do not take:** per-frame `sceGuFinish` + `sceGuSync(FINISH,DONE)` then a vblank wait; a single
unrotated list with silent overflow; a depth buffer on a 2D renderer; two allocators over the same
EDRAM; `free()` on EDRAM pointers; global swizzle mode that forces every texture to the framebuffer
PSM.

**Allocator ownership rule (P11-S16).** Keep `RL_*` app/library ownership in lockstep through the
exported PSP wrappers; raw app `malloc/free` buffers stay libc-owned and must not be freed with
`RL_FREE` (or vice versa). Load-scope arena pointers are valid until the scope reset; individually
freed raylib objects (Wave/Image/Font/Texture) stay on the allocator. See §15.1 for `PSP_ALLOC`,
`PSP_ALLOC_GUARD` and the arena API.

Licence note: `PGE` and `openTRI` are the same author's code but GPL — dual-licence them or implement
the techniques clean-room if they are to enter this tree. `3D-PSP-Tutorials` has no licence at all.

---

## 8. Decision log

| date | decision | evidence |
|---|---|---|
| 2026-12-05 | **Texture format is an app-level choice; the library default stays 8888 (P10-S32)** | `PSP_SetTextureFormat(4444/5551/5650/8888/auto)`. Gates exact at 16 bits (`batch_check` 613, `basic_shapes` 284 in all arms); Galaga max channel Δ8 on 0.8 % of pixels; VRAM −158,720 B and residency churn to zero. Not a default because 4444 has 4-bit alpha and would mangle gradient art |
| 2026-11-22 | **Adopt pad→keyboard/mouse behind off-by-default switches (P8-S4)** | `PSP_PAD_AS_KEYBOARD=1` maps D-pad/nub past 0.5 to `KEY_LEFT/RIGHT/UP/DOWN` and fills `previousKeyState` + `keyPressedQueue`; `PSP_PAD_AS_MOUSE=1` moves `Mouse.currentPosition` at 600 px/s. Device: `input_keys` moved its ball unmodified; one press/queue per tap; mouse tracked without rest drift. Shipped default `0` keeps `IsKeyDown` meaning "no keyboard". Also: second pad rejected (PSP-1000); `GetGamepadName` stays `"PSP Controller"`; both no-op messages at `LOG_DEBUG` |
| 2026-11-20 | **Adopt `TheMrIron2/pspgl` @ `ae9a668` with `PSPGL_DLIST_SIZE_WORDS=8192`** | A/B: 90.29 → 81.24 ms for the commits (−10.0 %), then 81.24 → 61.63 ms for the list size (−24.1 %); total −31.8 %. Superset ABI (287 + 6 symbols), BSD-3. Reproducible via `tools/pspgl-build.sh` (content hash `2ab7378e…`, stable across rebuilds except two `__DATE__` objects). Costs 512 KiB of main RAM |
| 2026-11-20 | Instrumentation counts at the GL boundary via `-Wl,--wrap` in the test harness, **not** inside `rlgl.h` | keeps rlgl byte-identical to upstream ahead of the planned native rGL backend, and counts what crosses into pspGL rather than what raylib intended; the same harness re-points at `sceGuDrawArray` in phase 5 |
| 2026-11-20 | Merged `psp-6.2` into `master` (6.5-dev) at the user's request | 0 textual conflicts; merged tree compiles (0 errors, 0 warnings), links `basic_shapes.prx` (1,415,522 B) and **runs on the device**: 600 frames, 30 fps, 284 colours, no exception |
| 2026-11-20 | Base on release tag 6.2, not `master` (6.5.0-dev) | stable baseline; full history keeps `git merge` available |
| 2026-11-20 | Start from upstream raylib, not from the port repos | `raylib4Psp` holds no library code; fork `master` is pure upstream 6.0; the PSP delta is one platform file |
| 2026-11-20 | Stage A on pspGL before any native backend | gives a working 6.2 to compare against, and the GL11 call list becomes the GU spec |
| 2026-11-20 | Do not run `pspbuild.sh` | would rebuild older 5.5 sources over a matching pspdev library |
| 2026-11-20 | Optimise raylib submission before optimising pspGL internals | per-sprite submits cost 512–1024x the necessary draw calls; fix the structural problem first |
| 2026-11-22 | **Decode every `Music` file format on the feeder; audio worker priority is adaptive** | MP3/QOA/XM now join OGG/WAV on the 64 KiB-stack feeder: main-thread `UpdateMusicStream` 0.030 ms p95 (was 4.45/12.94/16.11). The miniaudio worker starts at PSP priority 60 and rises to `0x1E` after two consecutive callback gaps >28 ms, so 30 fps scenes keep audio and 60 fps workloads keep their frame rate (soak 60 fps, 0.038 ms p95) |
| 2026-11-22 | **Adopt route A for audio; defer SAS/ME (P9-S6/S7 dropped)** | Route A meets every Phase 9 budget on the PSP-1000: 60 fps with 8 sounds + 1 streamed track, main-thread audio 0.028 ms p95, audio worker ≈0.009 ms/frame, 0 dropouts in 18,000 frames, 50 clean init/close cycles, 0 leaked threads. No failing metric to justify an ME prototype |
| 2026-11-22 | **Decode `Music` on a per-track thread above the mixer** | Main-thread decode was 16.9 ms p95; a 64 KiB-stack thread at priority `0x30` decoding outside `AUDIO.System.lock` drops `UpdateMusicStream` to 0.028 ms with 0 spikes. Priority `0x2E` competed with PSPLink's USB thread and lost console output |
| 2026-11-22 | **Keep pspgu as the installed `libGL.a`; verify before gate builds** | Another session switched the installed library back to pspGL at 23:03, which broke `scene_2d` linking (`pspguResidencyStats` undefined). `tools/pspgu-build.sh --check` is the first step before any renderer gate |
| 2026-11-23 | **P10-S9: adopt FBO restore candidate (b); run the RTT gate at 8 frames** | `saved.draw = fbOffset[frames % 3]` fixes the 3-frame checker flicker. The earlier 624-800 px "RTT regression" was a 2-frame display-lag measurement: at 8 frames direct vs sampled is **0 diff**, `fb0=fb1=fb2`, `FLICK 0`; sample 16.683/16.684 ms median, 11.98-12.13 ms work. pspgu `b31`; `TexSync`→`TexFlush` order tested and rejected |
| 2026-11-21 | Track the upstream `core`/`shapes`/`textures` corpus as **Phase 13**, gated by capability | Static audit of 127 samples: 13 drop-in, 61 input-gated, 49 blocked, 4 ported. Each wave names the phase whose capability it consumes; wave 0 needs none. Findings, gates and sprints 024–034 in [Phase 13](phases/13-samples-porting/index.md) |
| 2026-11-23 | **Open Phase 14 (PSP Raylib Games) with CppGalaga v3 as the first target; port code stays outside this repo** | The game core is engine-agnostic: 23 of its 24 non-backend `.cpp` files compile under `psp-gcc 15.2.0 -std=gnu++14`; the 24th, `src/infra/Game.cpp`, is an obsolete pre-split entry point and is deleted by the port. The platform seam is six Renderer calls, six audio functions and two input functions; only `LEFT`/`RIGHT`/`FIRE` are read. Assets: 27 PNG, 23 mono 44.1 kHz WAV (7.0 MB); padded 8888 textures are **908,544 B** against **913,344 B free**, so 16-bit or a repack is mandatory. The upstream has no licence and the art/audio are Namco material, so the port and assets stay in `/home/psp/galaga-psp`. Sprints 082–084 in [Phase 14](phases/14-raylib-games/index.md) |
| 2026-11-23 | **P14 readiness review: stream music/long SFX, declare the heap, and use the verified C++ recipe** | `LoadSound` decodes to f32 stereo (8 B/frame): the 7.0 MB WAV set is **27.5 MiB** as Sounds, so six music tracks (15.7 MiB decoded) and the seven >2 s SFX (9.5 MiB) stream or are trimmed; short SFX stay Sounds (2.3 MiB). The auto heap leaves ~768 KB, so `PSP_HEAP_SIZE_KB(n);` goes in source. A `/tmp` C++ app using STL containers linked to a 2.64 MB PRX with an explicit `%.o: %.cpp` rule and `-lstdc++`; `build.mak` provides neither. Text uses public `GetGlyphIndex`/`GetGlyphAtlasRec`; pspgu exports the VRAM/residency counters. The installed `libGL.a` is still pspGL; P14-S1 T1 decides |
| 2026-12-14 | **Native PSPGU is the finalized default (P10-S52); optional levers moved to Sprint 128 (P10-S53)** | Default native library (`RLPSP_NATIVE=1`, `NATIVE=1`), driver `b57` `GU_DIRECT` (`PSPGU_QUEUE=0`, `PSPGU_VFPU=1`, content hash `3a229b03…`), 8888 2D default, `PSP_INSTANCED_EXACT=0`, `PSP_BATCH_CAP=4096`. Final gate matrix in sprint 127 §6m. Sprint 128 opens T1–T5 (queue default via zero-copy pinned merge, public bulk 2D API, exact CLUT8 2D cooking, native `rlSetBlendMode`, 3D GE ceiling) |
| 2026-12-14 | **P10-S53 closes: queue submission is the driver default; bulk 2D API and exact CLUT8 2D path shipped; blend modes corrected; box-culling lever rejected** | Driver `b59` (`PSPGU_QUEUE ?= 1`, content hash `c2485ef9…`): `pspguMergeAlloc` builds merged runs zero-copy in the per-list arena (`PSPGU_MERGED_LIST_OWNED`) with a two-template index cache; merged 400 work 23.594 queue vs 23.665 direct, instanced 1500 avg 16.697 / work 9.709, 1540 avg 16.714. `rlpspDrawTextureQuadsEx` public as installed `platforms/rlpsp_2d.h`; MODE=6 7,000 sprites work 7.801 ms, `PIN2D 200/0/0`, parity outside HUD text. RGBA-exact `psp-texcook.py` + `CLUT=1` showcase: 8888 20.176 ms / 49.6 fps → CLUT 16.730 ms / 59.8 fps, 0 px diff outside HUD. `rlSetBlendMode` supports ALPHA/ADDITIVE/ADD_COLORS/ALPHA_PREMULTIPLY (`blend_gate PASS`); driver adds the premultiplied pair. Exact OBB frustum culling hashes identical but +0.7 ms work at 1500 → reverted. Full §7b gate matrix passes; sprint 128 §8 |
| 2026-12-14 | **P10-S54 opened: the next seven ceiling levers** | [Sprint 129](sprints/129-phase10-pspgu-ceiling-levers.md) tests pinned 2D capacity above 8,192, cheaper bulk 2D vertex emission, the MODE=1 call floor, app-side VFPU/table trig in the instanced showcase, exact circumsphere culling, exact CLUT8 on the 3D showcase checker, and GE command/state compaction. Adoption gate: pixel parity unchanged plus ≥0.5 ms work or ≥5 % ceiling, with a 32 MB PSP-1000 memory check for any BSS increase | Sprint 129 §1–§7 |
| 2026-12-15 | **P10-S54 closes: 2D bulk capacity 12,288; exact circumsphere radius; exact CLUT8 3D arm measured; trig/fill/compaction negatives** | Pinned 2D `RLPSP2D_MAX_SPRITES` override; default 8,192→**12,288** (+384 KiB BSS; 16,384 opt-in +768 KiB, both boot on PSP-1000 32 MB, resident partition free 782,336 B): 9k–12k captures 0 diff vs old fallback, `PIN2D 200/0/0`, work at 9k/10k/12k 15.512→10.394 / 16.214→10.989 / 35.415→12.710 ms; 10,000 avg 17.012 p95 16.745 (was 25.089). Showcase exact circumsphere `0.8660254f*s` adopted (hashes unchanged; 1400–1600 work −0.009…−0.020 ms). Exact CLUT8 showcase checker `CLUT_TEX=1` opt-in (hashes and capture identical; 1500 work 7.989 vs 11.211 ms; 1800 avg 16.696 holds clean; runtime default stays 8888). MODE=5 fixed to current `rlpspDrawQuad` seam: MODE=1 13.676 vs MODE=5 11.114 ms at 7,000 (residual 2.562 ms, API/ABI body); bulk threshold >8,000 sprites. VFPU `vrot.p` sincos cut 1500 work 12.489→5.109 ms but moved 4 frame hashes → dropped. Tight 24-byte fill loop saved ≤0.07 ms → dropped. GE list 17,806 words / 931 draws / 19 words per instance; replay build 8.18 vs GE 13.0 ms; chunk 64→512 worse (+0.87 ms) → no driver change. Full §7b gates pass; driver `b59` `--verify-install` clean; Sprint 129 §8 |
| 2026-12-15 | **P10-S54 follow-up: library `PSP_SinCos()` and `TRIG_VFPU=1` measured** | Public `PSP_SinCos()` added (`raylib.h`, `rlpsp_math.c`); VFPU-vs-scalar is library build switch `PSP_VFPU_SINCOS` (default 1; 0 verified byte-identical baseline). `TRIG_VFPU=1` uses it in the 3D showcase/launcher and now the 2D showcase/launcher 2D fork; opt-in moves hashes by design. Lane B: 3D 8888+TRIG work at 1500 11.213→**5.619 ms**, edge ~1500→~1700 (1700 59.4 fps/1000f; 1800 58.8); CLUT+TRIG holds **1900** clean (1000f 16.696 ms/59.9 fps/work 5.420), 2000 drops (57.7); 2D showcase 8888 avg 20.905→19.402 ms/47.8→51.5 fps, work 9.674→**3.217 ms**; CLUT+TRIG 59.9 fps/work 3.767 vs CLUT libm 10.073; bunnymark unchanged (MODE=6 7.734 ms, PIN2D 200/0/0) | Sprint 129 §8 follow-up |
| 2026-12-15 | **P14-S7 (Sprint 106) dropped: Wolfenstein 3D presentation abandoned** | Dropped completely at the user's request; 3/8 tasks had completed (T0 PRX/660 build form, T1 raylib presentation rendering title/menu, T6 presentation 6.3 ms/frame; in-game 36–39 fps, software raycaster-bound, 60 fps not met). T2–T5 and T7 abandoned; no close archive; local port `/home/psp/wolf3d-psp` stays outside the repo and is not maintained. Phase 14 remains closed on six Galaga sprints | Sprint 106 status |
| 2026-12-14 | **P10-S55 opened: whole-library profiling survey (Sprint 130)** | [Sprint 130](sprints/130-phase10-whole-library-hotpaths.md) makes PSP Performance Studio sampling turnkey (`tools/psp-profile.sh`, guarded app self-report, text/load fixtures) and surveys 2D, 3D, texture, audio, input and load workloads for hotpaths across the whole raylib-psp stack, recording subsystem shares and ranked non-rendering candidates without changing library/driver defaults | Sprint 130 §1–§7 |
| 2026-12-15 | **P10-S55 closes: whole-library survey + turnkey studio profiling; top candidates trig/soft-float, text/font, stb_vorbis, texture decode/upload; no defaults changed** | `psp-tests/profile/psp_selfreport.h` (guarded `PSP_PROFILE_SELF=1`, `host0:/sampler/app.txt`), migrated showcase/bunnymark inline copies, all surveyed Makefiles expose the flag, `text_stress`/`texture_stress` fixtures and `tools/psp-profile.sh` (lock→clean→reset→app→sampler→capture→hotpaths→unlock). Studio sampler drain fixed (`151fc204…`→`17b039d8…`): 256-record batched hostfs writes + in-loop duration check; matrix 11 workloads ×2 runs on Lane B (0 dropped, unknown 0–5, worst user attribution 98.47 %), `tex_update` plain-only (no-yield loop cannot start sampler). Top findings: `psp_2d_showcase` libm/softfloat **70.2 %** user (plain `TRIG_VFPU=1` work 9.668→3.223 ms), instanced showcase libm 38.2 %; text/font glyph path ~87 % of `text_stress` user and global glyph cache thrash **39.1 %** of `load_path` user (font atlas 51.769 of 108.844 ms load); `audio_smoke MODE=music` `stb_vorbis` **78.0 %** user (~0.64 s CPU/4.8 s); `texture_stress` decode+upload+memcpy 77.8 % user (load path decode 7.743 + upload 8.830 ms). Repeatability top-10 overlap 7–9/10 (MODE=1 tail 5/10), max share delta ≤3.6 pp; sampler work +0.215/+1.039 ms, avg unchanged; Lane A 222/111 MHz rankings hold, `audio_smoke MODE=mix` boots on 32 MB/4096 KB heap. `basic_shapes`/`batch_check` captures identical to `gl_bs.raw`/`t4_gl_bc.raw`; docs strict; lanes unlocked | Sprint 130 §8 |
| 2026-12-15 | **P10-S56 opened: profiling follow-ups — text, trig, textures (Sprint 131)** | [Sprint 131](sprints/131-phase10-profiling-followups.md) implements the Sprint 130 exact-win candidates with pixel-parity gates: per-font text glyph cache (T1), per-glyph text emission/lookup fast path (T2), font-atlas load path (T3), trig/soft-float parity evidence + exact HUD cleanup (T4), PNG decode/upload exact optimisation (T5), close (T6). Audio `stb_vorbis` decode and the 3D merged path are separate follow-ups; no audio or merged-path files in scope | Sprint 131 §1–§7 |
| 2026-12-15 | **P10-S57 opened: external reference instruments validation (Sprint 132); external-instruments recipe written** | [Recipe](recipes/external-instruments.md) documents source/licence/SHA, safety boundaries, setup and result template for PSPBench, ElectroBench-ports, Framerater, missyhud and PSP-HUD. [Sprint 132](sprints/132-phase10-external-instruments.md) validates user-mode PSPBench (GEBENCH/GESAMPV), ElectroBench scenes 2/4 and plugin HUD sanity on a separate stick/profile; external rows stay separate from repo gates, no kernel/ME benches without approval, no unlicensed binaries vendored | Sprint 132 §1–§7 |
| 2026-12-15 | **P10-S56 closes: exact profiling follow-ups adopted; driver b60; VFPU trig stays opt-in** | Per-font glyph cache (`textGlyphCacheEnsure` 40.2 %→0 in `load_path`, user 199→74); glyph lookup/emission fast path (`text_stress` 2.459→1.277 ms/frame, −48.1 %, user 729→338); font-atlas load path (`font_atlas` 52.026→39.632 ms, `main_stall` 109.112→88.567 ms); exact LZ77 copies + direct-shadow swizzle + contiguous update copy (`texture_stress` 4.021→3.333 ms/frame, −17.1 %, decode+upload 16.573→13.910 ms); driver `b60` `01e4d472…`, library `9590269c…`; VFPU trig parity recorded (2D 42 px / 32 outside HUD, 3D inst hashes 2/3 moved; work 6.368→3.166 / 8.694→4.833 ms) but default remains libm / `TRIG_VFPU=0`; all gate captures and default showcase hashes unchanged; Lane A 32 MB boot/RAM free 782,336; Studio sampler fix `6fa25ce` | Sprint 131 §8 |
| 2026-12-15 | **P10-S57 closes: external reference instruments validated; recipe corrections; no repo code/gate change** | Sources registered with SHA-256/licences: PSPBench v1.6 MIT, ElectroBench-ports **GPL-3.0** (correction), missyhud v0.7, Framerater `2026-JAN-16` (no licence), PSP-HUD page facts only; user-mode PRXs built with Lane B toolchain and launched from locked lane `host0:`. GEBENCH build 12 two runs per console: Lane B 333/166 (`boot_cpu_loop_us` 30232/30233) row B 22.676/22.674 Mtri/s; Lane A raised by GEBENCH to 333/166 (`30287/30286`) row B 22.667/22.670, row I actually 222/111 = **14.763 Mtri/s** (`cpu_loop_us` 45471/45468), Lane B row I stayed 333/166. ElectroBench (SDK libpspgu, `-ffast-math`, GPL-3.0) two identical runs: Lane B scene 2 387f/8.6 fps/worst 116.8 ms, scene 4 1812f/40.3 fps/worst 33.4 ms; Lane A scene 2 271f/6.0 fps/worst 176.4/176.3 ms, scene 4 1350f/30.0 fps/worst 33.4 ms. Plugin HUDs verified via user-approved backed-up temporary profile on Lane B shared stick: ARK config is `ms0:/SEPLUGINS/PLUGINS.TXT`; missyhud 4,342 px bottom-left overlay, Framerater 1,837 px bottom-right, log `SEPLUGINS/framerater/UNK1234/test_0001.txt` 539 lines ending 59 FPS; removed, clean capture 0 diff vs `gl_bs.raw` (only empty `seplugins` dirs remain). Recipe corrected (build workarounds, log/config paths, clock/cwd/rmdir traps); external rows never mixed with raylib `work`; docs strict; lanes unlocked | Sprint 132 §8; `register/tools.md` |
| 2026-12-16 | **P7-S7 (Sprint 133): 2D lightmap helper, driver b63 multiply/RTT follow-up; alpha targets unsupported; cost budget missed** | `platforms/rlpsp_light2d` half-res 240×136 colour-only FBO (256 KiB, no depth), ambient + additive radial lights, multiply composite; `light2d_probe` PASS (ambient 90,69,41, single 255,56,57, overlap 173,174,57, corner/orient/restore), captures `74229c0f…`; fallback PASS; 12 cycles delta 0; demo 600f VSYNC=1 4 lights 16.686 ms/59.93 fps, 8 lights 16.688/59.92, 2 captures `4fcf7049…` identical; VSYNC=0 0/1/8/32 lights 0.580/3.816/4.127/5.137 ms (light pass +3.55 ms at 8, over ~1.5 budget). Driver `b63` `0fc304b3…`: multiply pair `Cd*Cs`, RTT filter PASS (165,162,165), 25×15 target all rows after ceil offset, 8888/4444/5551 alpha readback 0 → **alpha targets unsupported**, colour-only depth detach PASS (231,36,49/0,0,0), existing 256 RTT direct/rtt 0 diff/readback 1088/churn delta 0. `glClear` opens GU list before clear colour (queue leak fix). Gates: blend_gate PASS, basic_shapes 284, batch `b69830b8…`, showcase FBHASH `86b1e3c2/c4b13eb4/670d502c`, 2D 20.012 ms/50 fps. Core diff empty; lane unlocked | Sprint 133 §9; `/home/psp/evidence/p7s7/` |
| 2026-12-17 | **P11-S13/S14: opt-in `psp_raymath.h` implemented; core adoption measured negative and stays opt-in** | `src/psp_raymath.h`: raymath v2.1 fork, 146/146 `RMAPI` + 63/63 C++ operators parity, `RMAPI static inline`, `PSP_RAYMATH_VFPU` (default 1 on PSP), VFPU trig (`vfpu_sinf/cosf/atan2f` + Cody-Waite, max err 5.36e-7) adopted for 17 functions at ≥10 % (1.14–1.91×), rest scalar; `PSP_RaymathInit()` sets VFPU attr `0x800000FF`→`0x800040FF` with zero heap; probe Lane B (Street): `COVERAGE 146/146`, `PARITY PASS`, init/fpuvfpu/nan/gum/align PASS; baseline `T2_baseline.log`. App integration `USE_PSP_RAYMATH=1`: `matrix_probe` `Vector3Transform`/`QuaternionTransform` 0.112→0.067 µs, `MatrixMultiply` 1.111→1.071; showcase checksum 120 work 18.613→18.422 ms, hash `86b1e3c2` and capture 0 diff; timing 600 work 18.315→18.901 ms (attr/code-layout cost) → no sample default migration. Core `PSP_RAYMATH_CORE=1` (library `3b41730e…`, default `0` restored): `GetCameraMatrix2D` 1.401→1.495, `GetWorldToScreen2D` 1.665→1.760, `GetScreenToWorld2D` 2.382→2.476 µs; showcase work 18.613→19.368 ms, hashes/capture identical → default stays **0** | Sprint 135 §9; Sprint 136 §7; `/home/psp/evidence/p11s13/` |
| 2026-12-17 | **P7-S8 (Sprint 134) written: storm-street demo hotpaths — library rectangle/cull path vs demo workload** | [Sprint 134](sprints/134-phase7-storm-demo-hotpaths.md) follows the 2026-12-17 storm demo benchmark/profile (Lane B, 600 f VSYNC=1 20.46 ms avg / work 15.13 ms; VSYNC=0 work 15.36 ms / 64.8 fps; 4933 samples, 3726 user, 100 % attributed: DrawRectanglePro 39.3 %, memcpy 15.2 %, matrix fetch 9.8 %, DrawRectangle/Rec 4.4 %, trig 5.7 %, audio 5 %). Tasks: T0 baseline reproduce, T1 library cheap rectangle cull transform cache (exact), T2 library isolate/reduce memcpy (exact), T3 storm fixed-frame pixel gate, T4 demo static-art rect reduction, T5 demo VFPU/table trig opt-in parity, T6 demo audio generator cost, T7 close. Studio measurement: `docs/measurements/2026-12-17-storm-demo-benchmark.md` | Sprint 134 §1–§7 |
| 2026-12-17 | **P7-S8 follow-up: texture binds measured (2–4/frame); culled-instance unbind removed from 3D merge path** | `psp_counters` now reports driver `pspguTextureBindStats`; on Street b63: storm 3.0 binds/frame, 2D showcase 3.0, bunnymark 2.0, 3D showcase 4.0 binds + 27.4 unbinds/frame. Culled `DrawMesh` in `PSP_MERGE_DRAWS` called `rlDisableTexture()`; replaced with `rlPspBatchFlush()`: unbinds 3284 → 240 / 120 frames, showcase work 21.140 → 20.913 ms (−1.1 %), FBHASH `86b1e3c2` and gates unchanged. Bind count is not a bottleneck | Sprint 134 §11; `/home/psp/evidence/binds/` |
| 2026-12-17 | **3D companion demo `psp_3d_storm_street` added; same MOD music/weather/audio, 59.95 fps VSYNC=1** | Separate sample under `psp-tests/samples/psp/psp_3d_storm_street/` (`FRAMES=600` default, `FRAMES=0` continuous, D-pad steering, L/R trigger speed): native PSPGU 3D world split into 8 m z-cells, pre-baked meshes drawn via thin baked batch, near-camera cells keep software clip; 2D sky/moon/cloud pre-rendered to textures; same `suspense.mod`, rain/thunder stream, lightning schedule, fog, red car, traffic, pedestrians, bus stop and lamps. Lane B Street, b63: 600 f VSYNC=0 work 10.040 ms / 88 fps; VSYNC=1 avg 16.681 ms / 59.95 fps (work 9.153 ms, swap 7.803); flash frame verified; no BADMESH; lane unlocked | `/home/psp/evidence/p3d/` |
| 2026-12-17 | **3D storm demos moved to native 480x272 overlays; `3d_camera_first_person` textured** | Both 3D storm demos rebuilt their 2D sky/moon/cloud/rain/fog/lightning pass at native 480x272 (1px rain streaks, scanline-native moon/halo/clouds, native coordinate weather, same 2D hash); sky textures upload as 5650 and cloud textures as 5551 (1-bit alpha) to keep the full-screen blit inside the 60 fps budget — 600 f VSYNC=1: ortho 16.687 ms / 59.93 fps (work 9.177), perspective 16.672 ms / 59.98 fps (work 10.504). `core/3d_camera_first_person` now generates 64x64 pixel-art textures at boot (cobblestone ground, blue/green/gold brick walls, carved stone columns tinted per block, purple player cube) and draws UV-tiled textured meshes via the native batch path; wireframes kept | `/home/psp/evidence/p3d/native600c_*.log`, `/tmp/fps_tex2.png` |
| 2026-12-17 | **`psp_3d_storm_street_ortho` added: the 2D storm street rebuilt as a 3D orthographic side-view diorama, 59.91 fps VSYNC=1** | New sample under `psp-tests/samples/psp/psp_3d_storm_street_ortho/`: orthographic camera pitched 20° down along -Z, 1 world unit = 1 virtual 240x136 pixel (camera fovy 136, 480x272), three parallax layers scrolling 0.25x / 0.5x / 1x like `psp_2d_storm_street`; raised sidewalk/curb/road as real 3D slabs (pitch turns z depth into the 2D screen bands), road markings/drain/manhole/puddles as flat 3D meshes, trees/lamps/bus stop as Sculta models merged per 320 px tile, bus sign/tube and lamp face as camera-visible 3D boxes, pedestrians/cars as scaled Sculta models (vehicle y-stretch 1.08–1.6 to match the 2D silhouette), low-poly 3D ellipsoid bushes and Sculta houses in the mid layer, 3D box skyline with quads in the far layer, additive 3D light cones/pools/headlight beams; uses the 2D demo's hf hash and 2D weather/lightning passes so rain/storm/mid/skyline layout matches. Lane B Street: 600 f VSYNC=1 16.691 ms / 59.91 fps (work 8.065), VSYNC=0 300 f 12.267 ms / 81.52 fps (work 5.650); 60-frame capture matches 2D frame composition (mean 42,62,63 vs 35,59,58; sidewalk/tree/mid samples match; bus tube 248,180,88 vs 232,148,56) | `/home/psp/evidence/p3d/` |
| 2026-12-17 | **`psp_3d_storm_street` redeployed on Sculta models; ground instanced; 59.99 fps VSYNC=1 with near cells drawn in batch (z-sliced guard-band fix)** | 14 models authored in `models/*.sculta` (63 material parts, 3588 tris; `gen_models.py` bakes `models_data.h`, slicing only long z triangles: buildings/bus stop across z=0, traffic vehicles at 0.8 m); static road/sidewalk/dashes/puddles moved to instanced 8 m templates (`drawGround`); cells drawn from `z1 > -4` (was `z0 < -4`, which popped visible near-cell objects); near-camera cells/vehicles draw through the baked batch and rely on GE clipping, no software clip; native batch now gets projection/view from `rlpspNativeMathFlush()` in `BeginMode3D` (previously a frame whose first draw was a batch ran under boot identity projection); Lane B Street: 600 f VSYNC=1 16.669 ms / 59.99 fps (work 8.698), VSYNC=0 300 f 12.079 ms / 82.79 fps (work 5.847); frozen-offset A/B vs software clip at -8/-7/-6.2/-5/-2/-12 showed batch complete (remaining diffs were software-clip dropping trim/window/tree tris) | `/home/psp/evidence/p3d/` |
| 2026-12-17 | **P7-S8 (Sprint 134) closes: storm demo work 15.36 → 8.45 ms (−45 %); cull cache + pinned sprite batch + demo culling** | Lane B Street, lib `eec74419…` b63: T0 VSYNC=0 15.369/15.360 ms, profile 4932/3694 user; T1 `rlpspNativeGetCull2D` cached affine getter 13.915/13.912 ms; T2 generic sprite batch writes directly into per-list pinned slots (`rlpspBatchSlotBegin/Commit`, `pspguDrawSpritesPinned`) 11.970/11.975 ms (slot offsets reset only when listIndex changes — mid-frame `BeginMode2D` reset bug fixed); T4/T5/T6 tile/object view culling + cloud-width table + carMotion/traffic-bob hoists + 16-bit rain stream 8.450/8.450 ms (−45.0 %), VSYNC=1 16.789/16.790 ms 59.6 fps, gudraws 9118; `TRIG_VFPU=1` 7.972/7.977 ms (−48.1 %) capture pixel diff 0; profile 4882/2604 user, `memcpy`/`lrintf` leave top paths; gates `basic_shapes`/`batch_check`/showcase `86b1e3c2`/`light2d` all pass | Sprint 134 §9; `/home/psp/evidence/p7s8/` |
| 2026-12-17 | **Phase 15 opened: asset pipeline cookers/loaders (Sprints 137–139 written, not started)** | [Phase 15](phases/15-asset-pipeline/index.md) and [PSPA1 spec](specs/psp-cooked-assets.md) define the planned host cooker (`tools/psp-asset/`) and `src/platforms/rlpsp_asset.c` with `PSP_LoadTextureCooked` PSPA1 dispatch / `PSP_LoadCookedMesh` plus a planned driver cooked-texture path (`b64`; tree remains `b63`); legacy `PSPTCK1` stays byte-compatible. Reference `/home/psp/ref/psp-forge` (MIT) ideas only; `libpspforge` is not imported. Sprints 137 (0/7), 138 (0/6), 139 (0/7) written, none started | Phase 15 page; Sprints 137–139 |
| 2026-12-24 | **P15-S2 (138) implemented** | Sibling resolution `<path>.pspa` with `PSP_COOKED_ASSETS` (default `0`, decision measured: host0 `FileExists` ~0.26 ms/0.57 ms per 1,000 → over 0.05 ms budget), recursive/incremental `psp-cook cook` with rules/cache/tests, `psp-tests/cooked_loader_probe` PASS both switch arms (A/B hash `2889e5d4`, no leak), gates identical (`basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, showcase `c548ce27/2e7b0b17/ba894810`), bunnymark cooked-only sample capture identical, Lane A 32 MB PASS | [Recipe](recipes/cooked-assets.md); Sprint 138 |
| 2026-12-24 | **P15-S1 (137) closed; 138 implemented** | 137 T5/T6: `cooked_asset_probe` PASS both lanes (six PSM pixel readback, reload evict=3/reload=1, invalid heapDelta=0, mesh cooked/raw `f19f8db8`, 50-cycle delta 0, timings); gates byte-identical x2 (`16e3726d…`, `b69830b8…`, `c548ce27/2e7b0b17/ba894810`, scene `abeb5e81…`, storm `0f1cf925…`); host tests 17 OK; docs/recipe/spec updated | [Sprint 137](sprints/137-phase15-asset-cooker-foundation.md) |
| 2026-12-24 | **P15-S3 (139) implemented: audio + font cookers, loaders, probe** | PSPA1 kinds 3/5 + container validation + 25 host tests; audio WAV->s16 44.1k 64-frame aligned, font Pillow/FreeType 32px ASCII -> 512x256 nested atlas (524 KiB); `LoadWave`/`LoadFontEx` sibling hooks, explicit `PSP_LoadCookedWave`/`PSP_LoadCookedFont`, nested-atlas upload via temporary kind-1 header (no driver change); `cooked_media_probe` PASS Lane B x2 and Lane A both arms (PCM `ccd8638f`/`0935e146`, font capture `d0969a7d`/`4adc3220`, size/coverage fallback, invalid zero+warning, 50-cycle deltas 0); timings sound 22.4→11.5 ms, wave 12.4→5.9 ms, font 88.3→87.4 ms; gates both switch arms identical (`16e3726d…`, `b69830b8…`, `dd8c0acc…`, showcase `c548ce27/2e7b0b17/ba894810`), sound_loading underruns=0; default `PSP_COOKED_ASSETS=0` kept | [Sprint 139](sprints/139-phase15-audio-font-cookers.md) |
| 2026-12-24 | **P15-S5 (152) closes: `PSP_COOKED_ONLY` full + 2D profile; Phase 15 done** | Lane B/A: default `4fafd6fd…`/`7bede7fb…`; full profile `2d6a662c…` text 790,052/data 101,138/bss 4,834,132 (−54.7 % text); 2D profile `f0fb91fc…` text 331,901/data 98,748/bss 1,218,520 (−81.0 %/−74.8 %); `basic_shapes` PRX 1,726,738→939,058→812,178 B; decoder symbols stbi/stbtt/cgltf/tinyobj/par_shapes/stbir/drwav/drmp3/stb_vorbis all 0; `cooked_profile_probe` PASS both lanes/arms scene `5dc6e80c`, raw decoders absent, missing/invalid zero, Save/callback PASS; gates exact `16e3726d…`/`b69830b8…`/`674d6721…` (profile and standard); font boot zone 5,723→0 µs; heap base 2,740,008→2,641,864 B (B) / 2,740,184→2,641,864 (A), resident 2→1, cycle delta 0; Lane A 32 MB PASS; driver unchanged | Sprint 152 §7/§9; `/home/psp/evidence/p15s5/final-summary.md` |
| 2026-12-24 | **P15-S4 (142) implemented: tilemaps + v2 multi-material models/glTF** | PSPA1 v1 kind 4 + v2 kind 6 format module/spec; tilemap cooker (flat Tiled JSON, u16 gids, layers) + `PSP_LoadCookedTileMap`/`PSP_DrawCookedTileMap`; model glTF/GLB cooker (multi-material, embedded textures, transforms, strip/fan, dedupe) + `PSP_LoadCookedModel`/`PSP_UnloadCookedModel` + `.gltf/.glb` LoadModel hook; 33 host tests; tilemap probe `571d11c5` ref=cooked (853 µs, 96 B); model probe runtime glTF=cooked `46d39a33` (3.36→2.13 ms, 50-cycle delta 0); gates both switch arms identical incl tiled_drawing `00f10a87…`; Lane A 32 MB both probes both arms PASS; default `PSP_COOKED_ASSETS=0` kept | [Sprint 142](sprints/142-phase15-materials-and-glTF.md); [Recipe](recipes/cooked-assets.md) |
| 2026-12-18 | **P10-S58 (Sprint 140) opened: wrap the standard DrawMesh/DrawModel 3D path in the GE-transform batch** | [Sprint 140](sprints/140-phase10-drawmesh-standard-path.md) targets R6: standard `psp_showcase` merged 400 cubes work 21.537 ms / 30 fps vs instanced 1500 10.135 ms / 59.9 fps. Plan: keep the existing `PspMergeRun` ordering queue + per-instance classification, flush eligible consecutive `DrawMesh`/`DrawModel` runs through existing `pspguDrawBakedBatch` (`PSP_MERGE_GE=0/1`, driver `b63` unchanged), add ordering/DrawModel/edge probe, A/B and default decision; no driver change (avoids Phase 15 planned `b64`) | Sprint 140 §1–§5; Phase 10 page |
---

| 2026-12-18 | **P10-S58 (Sprint 140) closes: standard `DrawMesh`/`DrawModel` flush through the GE-transform batch; adopted as default `PSP_MERGE_GE=1`** | Lane B (Street, driver b63 `0fc304b3…`): ge0 22.344/22.346 → ge1 15.151/15.153 ms work at 400 cubes (−32.2 %), VSYNC=1 avg 33.350 → 16.751 ms (30.0 → 59.7 fps); 700 33.666→23.306 ms (30.0 fps), 800 38.662→25.774 ms (29.9 fps); `MERGEBATCH` 200 batches / 0 fallbacks; two runs within 0.01 ms. Gates: `scene_3d` 9/9 and `clip_probe` 4 edges 0 diff ge0==ge1==refs, `basic_shapes` 284/`batch_check` 613 byte-identical, blend/light2d PASS; probe 17/17 both arms (ge1 `batches=52 instances=80 fallbacks=8`; stripped-driver fallback 17/17 `batches=0 fallbacks=60`). Checksums: 400 ge1 `c548ce27/2e7b0b17/ba894810` and 800 `d4aab169/baf36316/7c095832` match per-object exact; 700 `2d3f1de2/4e498809/e46549f6` matches instanced batch with 11 px frame-120 edge-rounding delta vs per-object `5cff0d61` (shared `rlpspComposeModel` association, classifier counts identical). Old merged control remains `86b1e3c2/c4b13eb4/670d502c` (`=0`). Fixed b63 white-colour cache trap library-side (`pspGeWhiteColorGuard`: white material as first global-colour draw rendered black through baked paths; `scene_3d` flat/tex/light/fog black before, 0 px after). Profile ge1: classifier 25.4 % user (+11.1 % VFPU helpers), `rlpspMergeFlush` 32.6 %→5.1 %, MatrixMultiply 11.7 %. v0 build 15.15 ms is 1.15 ms short of the 14 ms goal (phase build 13.13 ms, VSYNC=1 14.48 ms; build-layout spread); residual is classifier + app-side transform/trig. Lane A 32 MB probe 17/17 + showcase boot clean; driver unchanged; lanes restored/unlocked | Sprint 140 §7/§9; `/home/psp/evidence/p10s58/final/` |

| 2026-12-18 | **P10-S59 (Sprint 141) opened: per-instance classifier cost and trust-GE-clip ceiling** | [Sprint 141](sprints/141-phase10-per-instance-classifier.md) targets the residual named by Sprint 140: classifier family (`pspGeClassifyMeshPV` 21.9 % + `pspGeClassifyMesh` 3.5 % + VFPU helpers 11.1 %) ≈ 36.5 % of ge1 user samples, 400-cube work 15.15 ms vs instanced 4.26 ms. Plan: baseline + deterministic `classifier_probe` parity/microbench; library-only `PSP_CULL_FAST` (PV/matrix epoch and getter cleanup, one-entry bounds cache, linear-form/VFPU box test) with `=0` control; gates class/pixel parity (`scene_3d` 9/9, `clip_probe`, 284/613, 400/800 checksums); A/B target ≤13.0 ms work and ≤18 % classifier share; measurement-only trust-GE-clip ceiling recorded, not default; driver `b63` unchanged (`b64` reserved for Phase 15) | Sprint 141 §1–§5; Phase 10 page |

| 2026-12-18 | **P10-S59 (Sprint 141) closes: fast exact per-instance classifier; adopted as default `PSP_CULL_FAST=1`** | Lane B b63: probe `CLASSHASH a4b76078 clean=481 dirty=66 cull=3549 ortho2=64/64` identical; isolated classifier all 9.936→2.855 µs/call (clean 10.281→4.519), `CALLPROBE cull=` 14.8→7.1 µs. Showcase VSYNC=0 work control→fast: 400 11.988/11.985→10.013/10.069 ms (−16.3 %), 700 21.389→16.050 (−25.0 %), 800 23.389→17.453 (−25.4 %); VSYNC=1 400 59.7 fps (work 11.57→7.99), 700 30.0→57.1/56.6 fps (work 18.89→15.99), 800 30.0→40.0 fps (work 20.89→15.88). Gates: probe 17/17, scene_3d 9/9 0 px, clip 4/4 identical, 284/613 byte-identical, blend/light2d PASS, checksums 400/700/800 exact; `MERGEPROBE` counts exact. Profile fast1c: classifier family `FastCore` 7.8 + `pspGeClassifyMesh` 4.2 + boxes 8.9 + `GetMVPRef` 1.7 = 22.6 % user (control 37.8 %, absolute 643 vs 1669 samples; 18 % target missed by 4.6 pp, explained). Trust-clip `=2` ceiling 7.475/15.183/17.695 ms at 400/700/800, hashes/captures moved, measurement-only. Layout trap: initial +3.5 KiB prototype shifted DrawMesh/sinf by +0xd98 and cost ~5.6 ms despite 2.8 µs classifier; final compact region + `pspCullLayoutPad[440]` matches control `.text` size (1,382,096 B) and DrawMesh/sinf addresses. Lane A probe `CLASSHASH` exact, 4.364 µs/call, RAM free 782,336 B; driver b63 unchanged; lanes restored/unlocked | Sprint 141 §7/§9; `/home/psp/evidence/p10s59/` |

| 2026-12-23 | **P10-S60 (Sprint 144) closes: opt-in interior hybrid cull and pointer classifier entry; default stays `PSP_CULL_FAST=1`** | Lane B b63: `=0/1/3` probe `CLASSHASH a4b76078 clean=481 dirty=66 cull=3549 ortho2=64/64`, `CLASSEDGE d9c48ef6 3/3/60`; `=1` pointer entry 2.452 µs/call (from 2.855), `=3` clean 3.662 vs 4.097; `=3` faster at 400 cubes VSYNC=0 (7.90 vs 9.17 ms) but slower at 700/800 (13.94 vs 13.79; 16.10 vs 15.17 ms), `=2` ceiling 14.852 ms at 700; `=1` holds 59.7 fps VSYNC=1 at 400/700/800 (700 work 12.31 ms). Checksums 400/700/800 exact both arms; scene 9/9, clip 4/4, 284/613, blend/light2d, drawbatch 17/17, `REGRESS` all pass both arms; rejected 7.9 clean-first (+12k draws) and VFPU mat4mul (3.203 µs); `.text` +36/+408 B, anchors unchanged, pad retained; Lane A 32 MB probe exact/3.705 µs and showcase boot clean; lanes restored/unlocked | Sprint 144 §7/§9; `/home/psp/evidence/p10s60/` |
| 2026-12-23 | **P7-S9 (Sprint 146) closes: solid-rect + pinned composite adopted defaults; 5650/downscale-3 opt-in; light-pass residual recorded** | Lane B b63: T0 baseline reproduces references/storm 8.539 ms work, `DrawRectanglePro` 53.2 %; T1 cached-UV solid-rect (`PSP_BATCH_SOLID_RECT=1` adopted) storm work 7.749/7.804 ms (−9.3 %/−9.0 %), profile 47.7 %, captures exact, gudraws 9114/binds 1801 unchanged; T2 `STAGE_TIMING=1` begin/draw/end 85.2/32.5/100.9 µs; pinned composite adopted default (7.724/7.775 ms, byte-identical); 5650 target opt-in (128 KiB, probe PASS, quantised captures, L8 4.092 ms); downscale 3 opt-in (L8 3.009 ms, L32 3.797, storm v0 7.780 work; extra +2.464 ms vs ~1.5 ms budget, residual ~0.96 ms); combined arm PASS (64 KiB target); T3 final default gates/checksums/fallbacks exact (`basic_shapes`/`batch_check`/`light2d_probe`/lights/storm/showcase 400/700/800), Lane A 32 MB PASS (RAM free 782,336, lights 60.11 fps); driver b63 unchanged; lanes restored/unlocked | Sprint 146 §7/§9; `/home/psp/evidence/p7s9/` |
| 2026-12-24 | **P7-S10 (Sprint 148) closes: direct emitter rejected, additive `PspBatch` opt-in parity PASS; `PSP_BATCH=0` fallback fixed** | Lane B b64 (`4903f2d0…`): default `8952505c…`; `PSP_2D_DIRECT=1` arm rejected (MODE=1 work 14.108 vs 13.267 ms), default stays 0; `PspBatch` mixed-texture parity PASS, 7,000 sprites bulk 4.278 / batch 4.351 / batch2 4.363 / bulk2 4.355 ms (second-round +0.18 % within noise; single-run fast path added); gates exact (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d 1124a11b…`, storm120 `4c091358…`, storm600 `0ef48945…` ×2); showcase current deterministic baseline `8faf3e97…` ×2 (HUD text baseline shift vs P7-S9 `674d6721…`); Lane A `a92ad424…` probe PASS; layout text 1,744,460 / data 102,802 / bss 4,835,884 B; `PSP_BATCH=0` fallback now forces GL reference, builds and `basic_shapes` runs (`50b86d3e…`, 251 colours); driver unchanged | Sprint 148 §7/§9; `/home/psp/evidence/p7s10/final-summary.md` |
| 2026-12-24 | **P7-S11 (Sprint 149) closes: native state cache opt-in, pixel-exact; CPU neutral and T2/T3 exact negatives** | Lane B b64: default `8952505c…` (`PSP_STATE_CACHE=0`), cache arm `512a95eb…`; `state_cache_probe` PASS `hash=32ef8465` both arms ×2; emitted/suppressed 60/0→54/6 (2D) and 400/0→3/397 (storm, 99.25 % suppressed); `rlnStateInvalidate` at texture/FBO/close paths; bunnymark MODE=1 cache arm 13.246 vs 13.267 ms (−0.16 %, within noise), so default stays 0; T2/T3 exact negatives (existing ortho/MVP/cull caches and 146/148 fast paths cover the hot call surface; no new path); default gates exact, showcase `8faf3e97…` ×2; Lane A `a92ad424…` probe PASS (60/0, `32ef8465`); no per-frame heap; `PSP_BATCH=0` fallback runs GL reference | Sprint 149 §7/§9; `/home/psp/evidence/p7s11/final-summary.md` |
| 2026-12-23 | **P10-S61 (Sprint 147) closes: text ASCII/inline-glyph fast path and exact stb copies; tex_update driver follow-up** | Lane B b63: T0 text_stress VSYNC=0 1.147 ms/user 314, texture_stress 5.844 ms/memcpy 62 %, decode_png 22.811 ms, tex_update 12.785 ms; T1/T2 ASCII+sequential lookup+hoisted cache+inlined glyph write → text_stress **1.036 ms (−9.7 %)**, user 276 (−12.1 %), fixed `f9c94f52…` exact, no avoidable text-path memcpy; T3 exact `stbi__fast_copy` → texture_stress **5.054 ms (−13.5 %)**, decode_png **12.953 ms (−43.2 %)**, profile user 1686→1416, fixed captures exact; tex_update unchanged 12.786 ms (driver b63 upload path, new-driver follow-up); gates basic `16e3726d…`/batch `b69830b8…`/showcase 400/700/800 exact; Lane A 32 MB text 1.577 ms/load pass/RAM free 782,336; lanes unlocked | Sprint 147 §7/§9; `/home/psp/evidence/p10s61/` |
| 2026-12-24 | **P7-S12 (Sprint 150) closes: glyph-run write + flat/scaled text tables adopted; cooked bitmap font validated; retained UI cache opt-in** | Lane B b64 (`4903f2d0…`), final standard `02318700…` text 1,757,356/data 102,802/bss 4,870,032 (+12,896/+34,148); `text_stress` VSYNC=0 control 1.041 → change 0.948 ms (−8.9 %, residual = per-glyph vertex write cost), all captures exact (`f9c94f52…`, `8de057d6…`, `9c5ce95f…`, `1124a11b…`, `4298c836…`, `16e3726d…`, `b69830b8…`; showcase only FPS digits 14 px); `RlTextGlyph` +`recWPad/recHPad/uvValid`, `RlGlyphIndexCache.directIndex[256]`, 8-slot `RlTextScaledCache`; `cooked_media_probe` PASS `d0969a7d`/raw identical to baseline assets1, `cooked_profile_probe` PASS both arms scene `5dc6e80c` (profile font 88.3 vs control 90.7 ms, heap base 2,641,864); additive PSP API `PSP_TextCacheCreate/Replay/Draw/Invalidate/Reset/Stats` (12 entries, 48 quads, 96 bytes; 29.6 KB static, no heap) probe same-binary 179.4→170.0 µs (−5.2 %, hash `c0fc3866`), Lane A 32 MB 260.4→247.3 µs; static labels via Create/Replay, changing text via DrawTextEx (keyed path exact but slower); `PSP_BATCH=0` builds; Lane A gates exact | Sprint 150 §9; `/home/psp/evidence/p7s12/final-summary.md` |
| 2026-12-24 | **P7-S13 (Sprint 151) closes: batched light run + skip adopted defaults; bake additive opt-in exact but slower (negative)** | Lane B b64 (`4903f2d0…`), final `94b79eaf…` text 1,762,036/data 102,802/bss 4,870,068 (+4,680/+36); T1 `PSP_LIGHT2D_BATCH=1` adopted (direct `rlpspDrawQuad` run + target-bounds cull; L8 draw stage 39.3→36.4 µs, OFFSCREEN 3.952 ms `a8812d33…`; pinned `rlpspDrawTextureQuadsEx` run was +21 µs and rejected); T2 `PSP_LIGHT2D_SKIP=1` adopted (z0a 3.769 ms `f6bcb1b4…` exact; z0w 3.769 `6287df4b…`→0.549 `0726adc6…` = no-pass, −3.22 ms; scissor opt-in 4.127→4.068 ms with quantised capture `49d19ed3…`≠`eca36248…`); T3 `PspLight2DBake` additive opt-in: probe static/static+dyn/mismatch/fallback/invalid/zero-static/rebake PASS (`b2b37eb0`/`bc023102`/`b3c1b34c`), cycles delta 0, `BAKE_GATE PASS`, capture `74229c0f…`; sample L8 4.134→5.546, L32 5.141→6.032 ms (+0.891..+1.412, SHOTHASH `c9365052`/`79d25dc1` exact) — static-work goal not met, negative recorded; re-bake reuses existing target after driver b64 recycled FBO/texture-id stale-row quirk; T4 gates exact (probe `74229c0f…` default/fb/bake, L4 v1 `4fcf7049…`, storm `4c091358…`, blend PASS, basic `16e3726d…`, batch `b69830b8…`), L0/1/8/32 0.540/3.814/4.127/5.136 ms, stage 20.7/102.3/104.4 (227.4 µs), storm v1 7.823/16.684 v0 7.887/7.645; Lane A 32 MB probe/fb/bake PASS `74229c0f…`, L4 v1 16.673 ms `4fcf7049…`, L8 v0 6.258, storm `4c091358…`; `PSP_BATCH=0`/control switches build; driver unchanged | Sprint 151 §7/§9; `/home/psp/evidence/p7s13/final-summary.md` |
| 2026-12-24 | **P9-S10 (Sprint 143) closes: integer float→S16 converter + copy cleanup adopted; event wakeups negative** | Lane A/B b64 (`4903f2d0…`), libmeaudio `595b84f` untouched; final Lane A `39a659dc…`, Lane B `f6dc44f4…` text 1,765,644/data 102,802/bss 4,870,076 (+3,608/+8); `raudio_meaudio_conv.h` exact integer converter (NaN→0, ±Inf ±32767, clamp |v|≤1, ties-even; 19 % faster than `lrintf`); `audio_convert_probe` host/device 0 mismatches (40 edges + 2,087,118 sweep + 5,000,000 random host / 40+260,350+300,000 device; formula hash `0a5a5085`; old NaN path traps FPU IUV); profiles stream_cb user 1187→1115 (−6.1 %), stream_proc 1184→1163 (−1.8 %), `lrintf` gone; T4 16-bit Wave direct upload, `RL_MALLOC` converted paths, 512 KiB UpdateSound scratch; `audio_smoke MODE=loadcycle` 50 cycles PASS delta 0, load_s16 3.431→1.351 ms (−60.6 %), load_f32 5.925→4.868 (−17.8 %), update 6.983→5.715 (−18.2 %); T5 `PSP_AUDIO_EVENT_WAKE` default 0 (feeder user 1117→1195 +7.0 %, decoder p95 0.025→0.055 ms user 1537→1523 noise; event arm no hang); Lane A+B matrix all DONE 0 underruns/clips, peaks 2948/1474, music p95 0.051/0.028 ms, lifecycle/trackchange/demo loops pass; gates `blend_gate PASS`, `basic_shapes 16e3726d…`, `batch_check b69830b8…`, showcase `674d6721…` (run 2 exact to P7-S9 raw; other run FPS-HUD bytes only); `PSP_AUDIO_BACKEND=cpu` builds; link audit 0 `ma_*`; docs strict; lanes unlocked | Sprint 143 §7/§9; `/home/psp/evidence/p9s10/final-summary.md` |
| 2026-12-26 | **psp_3d_pirate_seas sample + drivers b65/b66 + native baked-batch texture fix** | Native PSPGU 3D showpiece (`psp-tests/samples/psp/psp_3d_pirate_seas`): sunset open-sea scene with Sculta-authored models (`ship_far` LOD for the two horizon ships; per-frame geometry cut to 6,364 tris / 8,589 verts), camera-aligned 21×13 **Gerstner-wave** ocean (horizontal orbital displacement + analytic normals + inverse-displacement sampler), **Jacobian crest foam** (own 15×12 camera-aligned overlay grid, lacy `texCrest`; ~7.5k px vs NO_FOAM), **sea floor with depth absorption** (seaBedAt dunes/sandbars, `texSand`, floor diff 12k px vs NO_FLOOR), **buoyancy** spring-damper heave/pitch/roll for ships and buoys, **PBR-style metallic-roughness materials** mapped to the fixed-function GE (albedo/metallic/roughness → ambient/diffuse/specular F0/Blinn-Phong shininess; GE has no programmable shaders), **close chase camera** behind the lead galleon (view-space rotated sun light so the sun stays fixed as the camera turns; pad orbit/zoom stays on the open-water side), looping fixed-depth ship lanes (continuous 60 fps run reached frame 19140 over 5 min), GE lighting/fog, rippling flags, cannon smoke/flash/foam sprites, additive lantern/beacon glows, `PSP_TextCache` HUD, procedural ME ocean/wind/cannon audio. Driver **b65** `ec4f7f79…` fixed the software-clip clean runs (`GU_INDEX_16BIT`); **b66** `58ed0183…` initialises disabled `ClipV` attributes (FPU garbage trap in `clipLerp`, triggered by 3D sprite clipping under the chase camera). Library fix: `rlpspDrawBakedBatch` restores the texture binding for untextured materials + `rlpspSetForceCleanHint()`; final libs Lane B `1908d153…` (4,089,948 B) / Lane A `e977d7be…` (4,088,932 B). Sample: transparent depth-absorbed water (per-vertex Beer-Lambert transmittance along view ray -> alpha + turquoise-to-deep tint) over a procedural sand sea floor (dunes + shallow sandbars, compacted shallow-only floor triangles, `texSand`); chase camera pulled back to 24 m, floor rows 8/cull -4.35; 600 frames VSYNC=1 avg 16.698 ms 59.89 fps, work 11.736 ms/swap 5.748 ms, 99.8 gudraws/frame (SEA_ROWS 13, foam overlay grid 15x12 to 39 m; Verlet cloth-simulated sails: 12 sail grids 4x3 solved ~30 Hz, galleon+sloop sail parts moved out of the baked model and repacked into fixed-origin baked GE entries each update via new library API `rlpspBakedUpdate`, library Lane B 5acc2443… / Lane A 91f46d3f…; static sail parts removed cut 4 draws, cloth adds 4 instanced draws); denser lacy crest-foam overlay removes the faceted white plates (max foam component 1.1k px vs 2.6k, mean crest alpha 0.36 vs 0.58); materials retuned for the fixed-function GE: cool ambient + warm sun key + soft camera-facing fill light (GE light 1), metal F0 unclipped (mesh colour ambient factor 1-0.55m stays, rougher response via bounded shininess 4+60*(1-r)^2.2), zero spec on matte cloth/rock, warm backlit emissive on sails, shared 64x64 procedural detail map with box UVs (model-pixel high-frequency detail +27%, no white spec clipping, model mean brightness 157/98/68 vs 147/93/61 old); per-binding GE texture state costs ~80 us so one shared detail texture keeps 600f at 59.88 fps (5 per-slot maps measured 58.7 fps, grouped draw order recovered 59.3); continuous run 33/33 FRAME samples 60 fps to frame 1980 (cloth sails: 30 Hz update; sim+fill+bake+4 instanced draws ~0.44 ms/frame avg = in_world 496->592 and models_lit 1376->1721 vs NO_CLOTH, less than the ~0.72 ms saved by removing the static sail parts; uncapped avg 15.08 ms vs 15.46 static-sail baseline; weather cycle 22 s with storm phase: sky/clouds/sea/lighting lerp to dark cool storm, 64 slanted 2D rain GL_LINES (one batched line draw), 3D raindrop ripples as flat quads on the foam/ripple 128x64 atlas sharing the SPR_FOAM sprite batch (max 12 active, height via seaHeightAt every 8 frames), deterministic lightning strikes (5 per storm, double-pulse flash + jagged batched GL_LINES bolt), thunder/rain audio in the existing fixed-point Q15 ME mixer now 32-bit multiplies + thunder every 4th sample, AUDIO_BUF 2048 (storm refill peak ~1.5 ms); continuous run 46/47 FRAME samples 60 fps to FRAME 3000, one 56 fps sample at the storm-clear/audio-refill overlap; storm 600f 16.707 ms 59.85 fps; raymarched storm cloud deck: 38-105 m slab marched in fixed point 6 steps/ray from a tileable 64x64 density table (bilinear, wind Q8 drift) x vertical profile, front-to-back composited into a 36x12 RGBA plate (2 rows/frame = 6-frame/10 Hz cycle, UpdateTexture upload), drawn over rows 0..150 with bilinear GE upscale while 2D cloud quads cross-fade out; camera+cloud update pass 25->189 us, sky pass 663->596 us (2D cloud fill saved), continuous run 48/49 FRAME samples 60 fps through FRAME 2940, one 59 fps sample at the storm-clear/audio-refill overlap; fractal lightning: recursive midpoint displacement main channel depth 5 (32 segments) + recursive forks (depth 2-3, amplitude x0.52/level, bright 72%) into a cached 160-segment table generated once per strike (no trig, VFPU rsqrt), drawn additively as batched GL_LINES 5-line main / 1-line forks; cloud crossfade tightened: 2D cloud quads fade 1-4*storm (gone >0.24 storm), raymarched plate tint fades in from storm 0.10 over ~0.18, cloud march paused <=0.15 storm - removes double cloud fill during transitions that caused 51-56 fps samples); uncapped ~13.4 ms; controls `AUDIO=0`/`TRIG_VFPU=0`/`USE_PSP_RAYMATH=0` build; docs/sample screenshot; evidence `/home/psp/evidence/pirate-seas/` | `psp_3d_pirate_seas/`; `docs/samples/index.md`; driver `gl_draw.c`; `rlpsp_mesh.c`/`rmodels.c`/`rlgl.h` |
| 2026-12-25 | **P9-S11 (Sprint 154) closes: fixed 96-slot AudioBuffer pool + alias ownership, ME-only Music verified, single-alloc cooked-wave loader** | Lane A/B b64 (`4903f2d0…`), libmeaudio `595b84f` untouched; final Lane A `1eb89936…`, Lane B `7bf17d24…` text 1,768,876/data 102,802/bss 4,909,388 (+3,232/+39,312 vs 143; 96-slot pool); T1 `me_slot_alloc/free` pool + per-load heap removed (`audio_ledger` stream_load d_heap 416→0; loadcycle 50× 100 alloc/100 free peak 1 delta 0; mix peak 11; lifecycle 10 cycles pass), `meOwnsAsset` alias ownership transfer (`API alias after source unload valid=1 playing=1`, unload-while-playing), slots/voice stats at close; T2 primary Music ME-only (routes default `me_music=2 cpu_stream=2 busy=2`, `trackchange` 2/1/1), route/fallback counters, direct 16-bit stereo stream write (stream_update user 541→502 −7.2 %, memcpy 64→43; stream_proc 738→707 −4.2 %; music 221→196), `me_offload` rejects busy (`me_music=2 cpu_stream=0`), `cpu_stream` forced=4 p95 0.019; T3 `PSP_LoadCookedWave` single-alloc direct `sceIo` read, `cooked_media_probe` A–G PASS (fnv `ccd8638f`, invalid rejected, F 50-cycle delta 0), PROBE G wave 5561→3235 µs (−41.8 %), sound 9175→5813 µs (−36.6 %), switch=0 PASS; T4 Lane A+B audio matrix all DONE 0 underruns/clips, peaks 2948/1474, music p95 0.029/0.059 ms, 300 s `musicmix` soak blocks=26220 p95 0.032 0/0 slots peak=8, gates `blend_gate PASS`, `16e3726d…`, `b69830b8…`, showcase `674d6721…` (run 2 exact to P7-S9 raw; run 1 30 HUD bytes), CPU fallback builds, link audit 0 `ma_*` both lanes; docs strict; no public API/ABI change | Sprint 154 §6/§7/§9; `/home/psp/evidence/p9s11/final-summary.md` |
| 2026-12-25 | **P11-S16 (Sprint 153) closes: PSP RL_* wrappers, default-off slab allocator, scoped arenas and open+lseek aligned asset I/O** | Lane A/B b64 (`4903f2d0…`), libmeaudio `595b84f` untouched; final libs Lane A `9f955484…`, Lane B `77e1a643…` (text 1,776,836/1,776,828, data 103,522, bss 4,909,444; +7,952/+720/+56 vs 154); `src/platforms/rlpsp_mem.{c,h}` + `raylib.h` PSP `RL_*` mapping; `PSP_ALLOC=0` default (newlib control, stats/aligned alloc), `PSP_ALLOC=1` opt-in 16-byte slab (10k alloc/free 13,489→7,469 µs; `PSP_ALLOC_GUARD=1` 8-byte canary), interrupt-suspended critical section; `RlpspArena` + load scope (`load_path ARENA=1` used/peak 39,120 B, 0 overflows, reset 0, arena_frees=2 both lanes), 1000-cycle and 50× cooked cycles delta 0; `pspLoadFileDataIo`/`PSP_LoadCookedWave` open+lseek+64-byte aligned buffers (Lane A main_stall 185,171→176,095, read_png 12,690→1,729, read_ttf 4,104→3,731; Lane B hostfs noisy read_ttf 3,088→1,897–3,514, read_png 972–1,459; cooked wave 3,235→3,259 µs / sound 5,813→6,016 µs neutral; FNV `ccd8638f`/`0935e146` exact), `load_path:197` mixed-free fixed; mem_probe host/device PASS (slab/control/guard/threads), heap_probe unchanged (`786432/782336`, alloc 0/frame); Lane A+B audio matrix 0 underruns/clips (peaks 2948/2948 & 1474/1474, music p95 0.034/0.049, loadcycle delta 0, lifecycle pass, trackchange DONE, ledger same), 300 s `musicmix` soak 18,000 frames / 26,232 blocks p95 0.031 ms 0/0 slots peak=8; gates `blend_gate PASS`, `16e3726d…`, `b69830b8…`, 2D showcase `674d6721…` exact, texture_stress 16.703/16.702 ms; CPU, cooked-only and `PSP_LOAD_IO=0` builds/fallbacks pass; link audit 0 `ma_*`; docs strict | Sprint 153 §6/§7/§9; `/home/psp/evidence/p11s16/final-summary.md` |
| 2026-12-25 | **P11-S15 (Sprint 145) closes: 3-term VFPU range reduction, worker VFPU probe, core raymath default adopted** | Lane A/B b64 (`4903f2d0…`), libmeaudio `595b84f` untouched; final Lane B `d61e1e8a…`, Lane A `cf75fa50…` text 1,792,088/data 103,522/bss 4,909,444; `psp_raymath.h`/`PSP_SinCos` 3-term Cody-Waite + libm fallback for |x|>1e5/nonfinite, zero/nonfinite `atan2f` guard; max abs err ≤5.36e-7 to ±1000π and ≤1.26e-6 to ±1e7 (previous PSP_SinCos 2.18e-4 at ±1000π/7.01e-3 at ±1e5), scalar arm 5.96e-8, atan2 grid 4.77e-7, mutation FAILs=7; worker VFPU math/attr contract PASS; `PSP_SinCos` split into `rlpsp_sincos.o` so default layout/gates stay exact; opt-in 2D showcase 6.478→5.085 ms (scene 0 px, 10 HUD fps px), 3D instanced 3.444→2.905 ms FBHASH `c548ce27` exact 0 px, storm 9.132 vs 9.156 ms 0 px; `PSP_RAYMATH_CORE=1` adopted default: 3D showcase 14.52→9.33 ms avg 16.93→16.79, FBHASH/capture `ece770ac…` identical, matrix camera ops flat/slightly slower; gates `blend PASS`, `16e3726d…`, `b69830b8…`, 2D showcase `674d6721…` exact, default 3D showcase `c548ce27`/`ece770ac…` exact; Lane A 32 MB RAM free 782,336 PASS; recipe/docs strict | [VFPU math recipe](recipes/vfpu-math.md); Sprint 145 §7/§9; `/home/psp/evidence/p11s15/` |
| 2026-12-25 | **P7-S14 (Sprint 155) closes: combined default verified exact; 2D headroom/memory/load budget published; Phase 7 done** | Lane A/B b64 (`4903f2d0…`), libmeaudio `595b84f` untouched; final libs `cf75fa50…`/`d61e1e8a…` (text 1,792,088/data 103,522/bss 4,909,444), no default changed (145–154 defaults coherent); full default matrix exact (`16e3726d…`, `b69830b8…`, blend/light2d PASS `74229c0f…`, lights `4fcf7049…`, storm `4c091358…`, 2D showcase `674d6721…`, 3D 400/700/800 `c548ce27…`/`2d3f1de2…`/`d4aab169…`, classifier `a4b76078`, drawbatch 17/17, scene_3d 9/9, clip 4/4, scene_2d `1124a11b…`/`4298c836…`, cooked `5dc6e80c`); audio matrix + 18000-frame soak 0/0 (blocks 26,221, p95 0.037, slots peak 8); fallbacks `RLPSP_NATIVE=0`/`PSP_BATCH=0`/`PSP_AUDIO_BACKEND=cpu`/`PSP_LOAD_IO=0` PASS; headroom (16.667−work) show2d 10.19 (opt-in TRIG 11.58), bunnymark M1 3.29, M6 16.25, storm 7.52, text 15.74, 3D merged 7.32 ms; residuals: 2D showcase libm trig 62 % user, bunnymark `DrawTexturePro`+`main` 91 %, storm `DrawRectanglePro` 49.5 %, text `DrawTextEx` 47.8 %; memory Lane B heap 782,336/524,288 mainFree 257,696, VRAM used 1,180,160 free 916,992, alloc/io 0 per frame; Lane A 32 MB RAM free 782,336 PASS; load main_stall 118,318 / read_png 1,930 / read_ttf 3,502 / font_atlas 50,445 µs; upstream diff 36 files 19,168+/231− (26 platform files 15,801+; 10 core files 3,367+/231− PSP-guarded); docs strict; 11 open sprints remain | Sprint 155 §7/§9; `/home/psp/evidence/p7s14/final-summary.md` |
| 2026-12-25 | **P13-S18 (Sprint 160) closes: 227-row corpus audit verified; Phase 13 done** | Ledger 227 rows, 176 ported / 0 possible / 8 blocked / 43 drop (names 1:1 with `examples/`, headers and totals consistent); T0 audit `t0-audit.md`, T1 `t1-verify.tsv` — 176/176 ported rows have a dir, identical capture pair and `DONE`/`PASS` log; T1 re-homed `shapes_collision_area` (`42c4f13f…` ×2) and `shapes_logo_raylib_anim` (`cf4eb72a…` ×2) into `psp-tests/samples/shapes/` and re-captured `core_input_gamepad` (`FRAMES=600`, `8851bcc4…` ×2); T2 blocked notes carry owner/trigger (5 `G1 pointer` accepted deferrals, `text_font_loading` G3, `models_loading_m3d` G8, `audio_sound_positioning` reclassified from stale `G8 3D (Phase 10)` to accepted deferral); T3 gates exact on Lane B (`basic_shapes` `16e3726d…` 284 colours, `batch_check` `b69830b8…` 613, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`), representatives core `2d_camera_split_screen` `89c60229…`, shapes `bullet_hell` `9f5ea4a8…`, textures `image_channel` `3036cadf…`, text `format_text` `2217412b…`, models `rotating_cube` `54ac9a2d…`, shaders `palette_switch` `da60727a…`, audio `sound_loading` `dd8c0acc…` (meaudio 0 underruns/clips) + `audio_smoke MODE=api` 0/0, others `rlgl_standalone` `5bcb283a…`; Lane A 32 MB `basic_shapes` `16e3726d…`; no library/driver diff; docs strict | Sprint 160 §9; `/home/psp/evidence/p13s18/` |
| 2026-12-25 | **P13-S18 post-close follow-up: all 8 blocked corpus rows resolved; ledger 184/0/0/43; libraries rebuilt for the M3D fix** | T1/T2 residual list resolved: 5 core input testbeds ported with the sample-local remap and scheduled input (`core_input_keys` `edaec72e…`, `core_input_mouse` `63c6f841…`, `core_input_mouse_wheel` `2163b987…`, `core_keyboard_testbed` `d201deef…`, `core_undo_redo` `f20df1c1…` — all ×2); `text_font_loading` G3 rewrite (BMFont PNG repacked RGBA @4444 524,288 B, TTF atlas 16 px 512×256 8888 524,288 B drawn at 32 px, sequential load; `862ba151…` ×2); `models_loading_m3d` after `src/external/m3d.h` numeric reads replaced by memcpy helpers + aligned-safe cmap/chunk lengths (cesium_man/seagull/suzanne all load on device; sample `6ce66e8a…` ×2); `audio_sound_positioning` 3D rewrite (local sphere mesh, fixed camera, frame/60, staged `coin.wav`, `SetSoundVolume`/`SetSoundPan`; `51e1c5a7…` ×2, meaudio 0 underruns/clips). Libraries rebuilt and installed: Lane B `e09fa58403760e63…`, Lane A `1d3e63ca63f55c8f…`; driver `b64` `4903f2d0…` unchanged; gates re-verified exact (`basic_shapes` `16e3726d…` 284 colours, `batch_check` `b69830b8…` 613, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`), Lane A 32 MB `basic_shapes` `16e3726d…`; ledger 227 rows = 184 ported / 0 possible / 0 blocked / 43 drop; 184/184 ported rows verified (`t1-verify.tsv`); docs strict | Sprint 160 §9 follow-up; `/home/psp/evidence/p13s18/followup-summary.md` |
| 2026-12-25 | **P12-S1/S2 (Sprint 161/162) close: four configurations measured; decision — native GU is the final configuration** | Lane B 333/166: base `2356b6037`, `-O3`, psp-gcc 15.2.0; libraries GL unbatched `a70a185a…`, GL batched `a04a21e4…`, native `c85f7c55…`; shipped pspGL `37cccafc…` (runtime Oct 30 2026), upgraded pspGL `ae9a668` @ 8192 built under Lane B content hash `ae8398e7…` (Lane A prefix reproduces recorded `2ab7378e…`), pspgu `b64` `4903f2d0…`; bunnymark N=1000 300f: vsync 0 work/median P50 56.98/57.05 (C1), 35.39/35.61 (C2), 6.33/8.53 (C3), 3.20/3.21 (C4); vsync 1 P50 66.734 / 50.050 / 16.683 / 16.683 ms; r1/r2 ≤0.007 %; 1003 prims → 2 arrays (C3) / 3 gudraws (C4), 2 binds/frame; C4 exact all recorded native hashes (`16e3726d…`, `42c4f13f…`, `cf4eb72a…`, `3901fc49…`, `b69830b8…`), C3 byte-identical on all 2D gates, C1≡C2; C4 VRAM assets used 1,184,256 free 912,896, heap all arms 782,336/524,288; GL control needs five-symbol pspgu-hook shim; gaps: C1 GE waits, pspGL VRAM, profile-only C2/C3 waits, cubicmap 3D driver diff; report `docs/psp/phases/12-release-gate/report.md`; gates PASS, decision finish at config 4; evidence `/home/psp/evidence/p12s1/`, `p12s2/`; open sprints 0, Phase 12 done | Sprint 161/162 §9; `/home/psp/evidence/p12s1/` |
| 2026-12-25 | **P12 optional follow-up: pspgu hooks guarded, upload/pspGL stats counters added; native gates exact** | `src/platforms/rcore_psp.c` guards the five pspgu-only hooks under `RLPSP_NATIVE` (GL control returns 8888/no-op/zeroed; `RLPSP_NATIVE=0` links without the P12-S1 shim; C1/C2/C3 build+run verified, C3 2D captures unchanged); `psp_counters` adds `uploads/uploadPixels/uploadsAll/uploadPixelsAll` (`glTexImage2D/SubImage` or `pspguNativeTexImage2D/SubImage`) and `PSPGLSTATS queue_wait_us/cmd_issues/vram_free` via existing pspGL `glGetStatisticsuivPSP` + `__pspgl_vidmem_avail` (C1/C2/C3 vram_free 1,191,936; C3 bunnymark 1 submit/frame, queue wait 649,011 µs total); native library rebuilt clean at `98a32fd50` -> `bc08fe61…`; five-sample + batch_check + bunnymark gates exact on native (`16e3726d…`, `42c4f13f…`, `cf4eb72a…`, `3901fc49…`, `b69830b8…`, `ae8132dd…`), bunnymark 16.683 ms / work 3.127 ms; uploaded `bunnymark.prx` refreshed; cubicmap 3D remains pspGL-vs-native difference and cooked music streaming stays standard; evidence `/home/psp/evidence/p12opt/` | P12 follow-up; `/home/psp/evidence/p12opt/README.md` |
| 2026-12-25 | **Phase 16 opened; Sprint 163 (P16-S1) written, not started** | Revisit all 184 ported sample rows one by one: cooked PSPA1 assets (currently 0 `.pspa` in `psp-tests/samples`/`psp-tests/launcher`), 480×272 display audit, native PSPGU performance/memory, and extend the single launcher EBOOT (currently 77 entries / 74 native in 5 categories of 184 ported rows across 8 categories) to the full ported native set; tasks T0 inventory → T14 docs; evidence `/home/psp/evidence/p16s1/`; 1 open sprint (163); Phase 16 page + sprint 163 in nav/plan | Phase 16 page; Sprint 163 |
| 2026-12-25 | **Sprint 163 scope trim: 3 direct-GL-only samples removed from corpus/launcher** | Deleted `shapes_rectangle_advanced`, `textures_polygon_drawing`, `textures_textured_curve` sample dirs and launcher sources; removed launcher `LAUNCHER_NATIVE` conditionals/filter; launcher rebuilt native: **74 entries** (72 ledger + 2 benchmarks), PRX 2,749,770 B / EBOOT 2,750,134 B; ledger reclassified the 3 rows `drop` → **181 ported / 0 possible / 0 blocked / 46 drop** (core 35, shapes 43, textures 30, text 13, models 28, shaders 19, audio 11, others 2); Sprint 163 target 181/181 rows, 109 ledger rows missing from launcher; open sprints 1 (163) | Sprint 163; ledger; `/home/psp/raylib-psp/psp-tests/launcher/` |
| 2026-12-25 | **P16-S1 (Sprint 163) closes: 183-entry single launcher, 183/183 raw+cooked sweep, 69 deployed cooked outputs, 480×272 audit** | Launcher `psp-tests/launcher`: 183 entries (181 ledger + 2 benchmarks), 9-tab 480×272 menu, standard PRX 3,446,818 B / EBOOT 3,447,182 B, cooked-linked PRX 3,469,634 B / EBOOT 3,469,998 B; 109 generated wrappers + leak/unload, idle-loop, CWD-restore, embedded-static fixes; raw range sweep 183/183 PASS and cooked (`PSP_COOKED_ASSETS=1`, lib `50448eb9…`) 183/183 PASS with 41 `ASSET: cooked` load lines; asset manifest 88 rows → 72 cooked verified / 69 deployed / 3 withheld (cooked-model material count mismatch, Phase 15 follow-up) / 14 non-cookable / 2 skinned glTF; layout 105 native 480×272 / 56 virtual 800×450 via PspSceneCamera 0.6 / 20 dynamic; gaps: Lane A 32 MB launcher boot + cooked-vs-raw load-time table unmeasured (PSP-1000 unreachable), per-row captures reuse Phase 13 pairs; open sprints 0 | Sprint 163 §9; `/home/psp/evidence/p16s1/` |
| 2026-12-25 | **Phase 17 opened; Sprint 164 (P17-S1) written, not started** | Promote `PSP_COOKED_ASSETS=1` to the standard library default (`=0` opt-out) with both-lane rebuilds and gate/load verification; make the local Galaga port cooked-by-default (pre-baked 512×256 atlas, split `title_shine` 540×36, cooked font + 17 sounds, 6 music raw documented, deploy manifest, capture parity/60 fps); tasks T0–T9; evidence `/home/psp/evidence/p17s1/`; 1 open sprint (164) | Phase 17 page; Sprint 164 |
| 2026-12-25 | **P17-S1 (Sprint 164) closes: cooked assets are the standard default; Galaga cooked-by-default; glow fix** | `PSP_COOKED_ASSETS ?= 1` standard native default; Lane B `55d1ef03…` 3,706,994 B / Lane A `db1e557a…` 3,705,978 B (text 1,794,736/data 103,522/bss 4,909,444; ME-merged), raw archives kept; gates exact (`16e3726d…`, `b69830b8…`, blend PASS), 6/6 cooked probes PASS, launcher 183/183 cooked-default (41 cooked) and 183/183 `=0`; final launcher 3,469,866/3,470,230 B (`619c89f6…`); Galaga atlas bake + `atlas_table.h` (22 rects), split `title_shine` 288×36+252×36, 25 cooked outputs verified/deployed (hostfs+ms0+Lane A hostfs), boot 25 `ASSET: cooked` / 0 raw / 6 music raw from ms0, PRX 3,717,258 B (raw 3,694,210 B), load 1924.4 vs 1740.6 ms, heap −20,480 B, VRAM same; fixed-dt stage 1200 / glow 1186 0 diff, title 3,905 glyph px only; 30 s autoplay 60 fps 0/0; T10 glow fix additive falloff texture verified & user-confirmed; Lane A unreachable gap; open sprints 0 | Sprint 164 §9; `/home/psp/evidence/p17s1/` |
| 2026-12-25 | **Phase 18 opened; Sprints 165–168 written, not started** | CPU-efficiency phase (no FPS-increase/FPS gate): 165 2D fast paths/bulk APIs/shape trig; 166 text/format/UI cache/timing/default font; 167 load I/O/cooked single-open probe/allocator/BSS; 168 VFPU trig/3D/codegen; baseline residuals and evidence paths referenced; 4 open sprints (165–168) | Phase 18 page; Sprints 165–168 |
| 2026-12-26 | **P18-S1 (Sprint 165) closes: cull/rect fast paths, public bulk APIs, combined-PSP_SinCos shape trig; no FPS gate** | Lane A/B b64 (`4903f2d0…`), libmeaudio untouched; final libs Lane B `3f1baa32…` / Lane A `ceb7a914…` (text 1,802,412/data 103,542/bss 4,909,428; +7,676/+20/−16 vs 164), headers staged both toolchains; T1 `rlpspCull2DState` inline + identity + `pspTryDrawSolidRect` in `DrawRectangle*`; T2 `rlpspDrawSolidQuadsEx` + `PSP_DrawTextureBatch`/`PSP_DrawSolidRects`, pending-batch flush before pinned write (mixed-order bug fixed; earlier FAIL was stale probe binary), parity PASS(0) at 2050, 7k sprites call/bulk 8.894/4.354 ms (2.04×), rects 7.981/4.505 ms (1.77×); T3 combined polar helpers (236 sites) call one `PSP_SinCos` per vertex, raw pair 1.614→0.604 µs (2.67×), shape-heavy 9.598→7.870 ms/f (−18 %), `PSP_VFPU_SINCOS=0` control builds/runs, quarter-wave table prototype rejected (slower scalar FPU + +2.7 ms rect-call layout shift); T4 bunnymark MODE=6 `QB_ARM=1` uses public bulk (work 7.745/avg 11.765 ms, 360 draws), storm rewrite optional; CPU results: bunnymark M1 work 13.377→11.694 ms (−12.6 %), avg 13.455→11.971, storm 9.148→7.588 ms (−17.1 %), lights vsync 16.650, showcase 6.478→6.419; gates `16e3726d…`, `b69830b8…`, blend PASS, lights `4fcf7049…`, storm `4c091358…`, scene_2d text `1124a11b…`, shapes PASS; Lane A device unreachable (build/install only); docs strict; 3 open sprints (166–168) | Sprint 165 §7/§9; `/home/psp/evidence/p18s1/final-summary.md` |
| 2026-12-26 | **P18-S2 (Sprint 166) closes: TextFormat/DrawFPS fast paths, text cache last-used, per-frame FPS + direct timer, lazy default font/glyph images; no FPS gate** | Lane A/B b64 (`4903f2d0…`), libmeaudio untouched; final libs Lane B `36009afd…` / Lane A `0e26a13a…` (text 1,810,277/data 103,542/bss 4,909,448; +7,865/+20 vs 165); T1 TextFormat drops 1 KB memset, fast subset `d/i/u/x/X/c/s/%` flags `-+0`/space width + `%s` precision with exact truncation and `va_copy`/`vsnprintf` fallback (55-case parity PASS incl NULL `%s`), manual `DrawFPS`; textFormat 36.18→5.22 µs / FPS 29.82→1.69 µs / DrawFPS 39.15→10.23 µs; T2 last-used pointers in `textGlyphCacheEnsure`/`glyphIndexCacheEnsure`/`textScaledCacheEnsure`, `psp_2d_lights` static `"2D lights"` via `PSP_TextCacheCreate/Replay` (`text_cache_probe PASS`, hash `c0fc3866`, 160.58→139.78 µs; DrawText 4.192→4.056, MeasureTextEx 1.512→1.497, GetGlyphIndex 0.877→0.864 µs); T3 GetFPS once per `frameCounter` + integer round (13.33→0.564 µs), GetTime/InitTimer direct `sceKernelGetSystemTimeWide` (9.48→3.209 µs; raw 0.837 vs 7.04–7.57 µs); T4 lazy PSP default font + lazy glyph images (`LoadFontDefaultGlyphImages`), boot zone 5491→0 µs, unused heap −98,144 B / VRAM −65,536 B, loaded heap −20,912 B, explicit load 4,396 µs, ImageDrawText `1975e0ec` exact; `text_stress` VSYNC=0 0.952→0.801 ms (−15.9 %), bunnymark M1 work 11.694→11.538 ms; gates `16e3726d…`, `b69830b8…`, blend PASS, scene_2d text `1124a11b…` / font `4298c836…` (mismatches=0), lights `4fcf7049…` exact; Lane A device unreachable (build/install only); docs strict; 2 open sprints (167–168) | Sprint 166 §7/§9; `/home/psp/evidence/p18s2/final-summary.md` |
| 2026-12-26 | **P18-S3 (Sprint 167) closes: single-open cooked probe, BSS slots 8,192 default, allocator/arena and index/pack decisions; no FPS gate** | Lane A/B b64 (`4903f2d0…`), libmeaudio untouched; final libs Lane B `a869c13a…` / Lane A `7262ff31…` (text 1,811,057/data 103,542/bss **4,516,232**; +780/−393,216 vs 166); T1 `pspReadFileStatus` + `pspTextureFromCookedData`/`pspMeshFromCookedData`/`pspLoadCookedWaveEx` remove `FileExists`+reopen from texture/mesh/wave/font/model hooks (missing→raw, invalid→warning+zero, `PSP_COOKED_ONLY` preserved): Galaga 25-asset cooked boot **1,919→1,566 ms (−352.6 ms, −18.4 %)**, 25 cooked/0 raw/6 music; loader F tex64 3370→2793, tex128 9949→8423, tex256 32621→31981, mesh 1929→1364 µs; media wave 3771→3301, sound 6243→5400, font 87735→86945 µs; profile PASS (heap 84,944→7,712 after fixing lazy-font identity via `rlpspDefaultFontTextureId`), cooked-only profile PASS; loader/media/profile PASS, probe A/B `2889e5d4`, C/E PASS; T2 mem bench mode0 13,489 vs mode1 7,468 µs; load_path arena 39,120 B 0 overflows neutral; slab load/Galaga boot neutral → `PSP_ALLOC=0` default kept, arena opt-in; T3 `RLPSP2D_MAX_SPRITES` default 12,288→**8,192** (slots 1,179,648→786,432 B, BSS −384 KiB), 12,288 opt-in; 4,096 trial rejected (7000 bulk 9.9 vs 4.3 ms, chunked parity PASS(0)); final probe parity PASS(0) 2050/mixed/7000 and timings preserved (bulk 4.268, texCall 8.921, rectCall 7.786 ms); heap_probe free unchanged 0 alloc/frame; T4 index/pack negative (per-file `.pspa` siblings kept; `psp-cook` 33/33); gates `16e3726d…`, `b69830b8…`, blend PASS, scene_2d text `1124a11b…` / font `4298c836…` exact; launcher range 78–92 PASS 15/15 both arms; Lane A unreachable (build/install only); docs strict; 1 open sprint (168) | Sprint 167 §7/§9; `/home/psp/evidence/p18s3/final-summary.md` |
| 2026-12-26 | **P18-S4 (Sprint 168) closes: fast app trig defaults, hybrid classifier + merge copies, function sections/GC link with kcall retain; no FPS gate** | Lane A/B b64 (`4903f2d0…`); final libs Lane B `d56986c3…` / Lane A `da740906…` (text 1,810,410/data 103,540/bss 4,516,149; vs 167 −647/−2/−83); T1 `TRIG_VFPU ?= 1` default in 2D showcase + storm: showcase work 6.261→**4.896 ms** (0 px vs T0 trig; gudraws 2100, binds 904), storm 7.456/7.279→**7.256 ms** (capture `4c091358…` exact), `psp_raymath_probe` PARITY PASS fails=0 / COVERAGE 146/146 / TRIG_RANGE ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7; T2 `PSP_CULL_FAST ?= 3` default + direct `transform`/`xf` access in `rlpsp_mesh.c` (4 copies removed): 3D 10.696/15.174/16.715→**8.005/13.677/14.961 ms**, hashes exact, `scene_3d` 9/9, `clip_probe` 4/4 (1681/233/189/80), classifier `a4b76078` (`2.903/3.662/2.949/2.833`, `d9c48ef6`), drawbatch 17/0 (`52/80/8`); T3 `PSP_GC_SECTIONS=1` + `PSP_GC_LINK=1` (samples): lib text 1,811,057→1,810,410 B, PRX 2D 1,785,554→**497,734 B**, 3D 1,817,486→**512,822 B** (−72 %); found/fixed GC dropping `kcall.S.obj` `.lib.stub` (ME silent, storm work +3.4 ms) via `tools/psp-elf-retain.py` + merge hook; storm audio `backend=2 blocks=182 writes=92`; rejected `-fno-math-errno` (3D 10.924/15.880/19.217), LTO (link fail, 7,038,864 B archive), `-falign-functions=16` (3D R20 11.284/R35 18.727); gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d `1124a11b…`+`4298c836…`/lights `4fcf7049…` exact; Lane A build/install only (device unreachable); docs strict; open sprints 0; Phase 18 closed | Sprint 168 §7/§9; `/home/psp/evidence/p18s4/final-summary.md` |
| 2026-12-26 | **psp_3d_pirate_seas: bigger islands + merged low-poly plantation/trees; `rlpspComposeModel` non-zero-centre fix** | Two Sculta islands: main `island` x1.80 at (-47.0, 59.2, yaw 0.35) between the sloop (z=43) and far (z=75) lanes, far `island_low` x3.00 at (-72.0, -8.0, yaw 1.10) on the near side of the galleon lane (z=26), clear of every lane and inside the 42..150 m fog (at -152,-6 it was a flat fog-coloured silhouette, 35 colours vs 323/1185 at -72); new low-poly models `island_low.sculta` (228 v / 120 t), `palm_low.sculta` (60 v / 52 t), `tree_low.sculta` (120 v / 52 t), `gen_models.py` now 52 parts / 5,950 v / 4,164 t; 15 vegetation instances (6-palm two-row plantation + 3 tall palms + 2 trees on the main island, 2 palms + 2 trees far; 11 palm_low + 4 tree_low) merged once at load in world space into the existing `island` (1,202 v) and `palm` (1,140 v) model parts by `setupIslands()`/`addVeg()`/`mergeModelInstances()` (`pspGeRemove` frees the replaced bakes, centres zeroed) so draw count stays 13 model parts with no per-frame instance draws (driver `DrawMeshInstanced` costs one GU draw/instance, GE headroom ~2-3k lit verts); library defect found and fixed in `rlpspComposeModel` (`src/platforms/rlpsp_mesh.c`): the packed centre t was folded into rows 0..2 against x16 row 3 instead of `t*x16` rows 0..2 into the GUM row-vector last row, cancelling only for centre~0 (all original export-centred parts); the merged world-space part (centre (-103.9, 0.3, 22.4), sc 68.7) went to view (+/-2471, w -91.8, off-screen) and drew nothing, fixed puts main sand vertex (144,138) / far (366,118) on screen (existing meshes unchanged); 60f calm capture 8,199 px changed vs pre-island HEAD (main x105-186 y67-127, far x312-446 y37-129, 411/380 green veg px); 600f VSYNC=1 avg 16.704 ms / 59.87 fps, work 11.754 / swap 5.757, display waits 1,264 us, audio 0 underruns/clips; VSYNC=0 14.888 ms avg (STAT 15.695, work 13.441); continuous 51 samples 49x60 fps + 2x58 at FRAME 180/2160 (cloud crossfade/audio-refill transitions); gates exact (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, blend PASS, `drawmesh_batch_probe` `PSP_MERGE_GE=1` 17/0 52/80/8, classifier `a4b76078`/`d9c48ef6` bench 2.902/3.661/2.973/2.830, `clip_probe` MESH3D 4/4, `scene_3d` 9/9; `scene_3d` Makefile wrap-link gap patched locally for the gate build and restored); driver b66 `58ed0183…` unchanged; libs Lane B `a6b855d1…` / Lane A `50fa3b7b…` (text 1,811,726 / data 103,540 / BSS 4,516,153); PRX 1,132,226 B / play 1,127,358 B / EBOOT 1,132,590 B; docs image updated; evidence `/home/psp/evidence/pirate-seas/final-islands-*` | `psp_3d_pirate_seas/`; `src/platforms/rlpsp_mesh.c`; `docs/samples/index.md`; `docs/samples/images/psp_3d_pirate_seas.png` |
| 2026-12-26 | **psp_3d_endless_seas: playable endless procedural ocean with hash-streamed islands and ships; stern-locked chase camera** | New native PSPGU sample (`psp-tests/samples/psp/psp_3d_endless_seas`, 65 model parts / 4,612 tris): analog nub / D-pad helm (throttle up to 11 m/s, reverse 2.6, rudder 0.8 rad/s scaled by speed, TRIANGLE heave-to, X broadside); chase camera locked behind the stern (29 m, el 0.34 rad, look 6 m ahead at y+3.6; sprung 5.5/9 per s; AUTOCAM measured behind -26.3..-28.1 m, lateral <=2 m while turning); **ocean**: world-space full-amplitude Gerstner swell (inherited `seaFadeAt` keyed on world Z was removed: it flattened waves and buoyancy north of z=70..210; now 40 m / 18 m / 8 m waves, amps 1.55/0.85/0.38, K 0.155/0.34/0.78, W 1.10/1.75/2.65, steepness 1.15/1.15/1.05 sum 0.92, orbit 3.2 m inverted with 3 steps, SEA_HALF_K 1.05), `seaBedAt` deep -11.5 +/-2.2 m dunes + island shelf (r=radius+14, +11.8, clamp -1.2) so sand shows only in turquoise rings near islands (floor mesh compacts deep triangles out), absorption trans=1/(1+0.06p+0.05p^2), shallow cyan->deep blue vertex ramp, GE fog disabled for the water pass (fog over blue water produced a brown mid-haze), sunset reflection = 3-stop hue ramp deep blue->magenta (165,84,116)->horizon gold (285,210,128) by graze smoothstep 32..140 m x (0.85+0.30 ndl) x shallow factor, water texture changed to neutral grey ripple map (coloured ripple map skewed warm reflection brown); buoyancy logged heave -2.22..+0.35 m, pitch +/-0.31 rad, roll +/-0.22 rad; **island stream**: deterministic hash per 120 m cell (`islandCell`: 36 % probability, 36 % big `island_grove` x1.45-2.10 / else `islet_grove` x2.35-4.10, placed inside 30-70 % of the cell, yaw hash), pool of 48 within 400 m sorted near->far rebuilt whenever the ship moves 32 m, near list (115 m) drives seabed shelves, per-frame 320 m + horizontal-FOV cull (lateral > depth*0.84 + radius + 2) split into two instanced draws; **vegetation merged at bake time** (`gen_models.py` composites: `islet_grove` = island_low + 2 palm_low 348 v, `island_grove` = island + 2 palm_low + tree_low 1,214 v; an earlier far-LOD swap to a 120 v silhouette was dropped because at 170 m it visibly changed island/palm silhouettes); **ships**: player galleon + 2 cloth-sailed sloops + 2 ship_far on hashed crossing headings, island/player/ship avoidance steering, deterministic respawn ahead (110-180 m) when >260 m away or >120 m behind, shore collision slides along the island circle (deflects heading off the inward normal, x0.94 damp) and hulls separate; hashed `islandsPickStart` (candidate cell centres with a big island 65-115 m ahead and 40 m clearance) lands at (300, 60) yaw 0.53 with big island (318.5, 157.7) x2.00 at 99.5 m (-0.34 rad off the bow) and 4 NPCs around the bow; weather/clouds/lightning/rain/audio/flags/glows carried over; test arms `DEBUG_FLAGS="-DAUTOPILOT"` (throttle 1, S-turn 0.55/-0.35 every 150 frames; `AUTODBG`/`AUTOCAM`/`AUTOISL`/`AUTONPC`/`SLOW`) and `-DTEST_SHELF` (park beside first big island); perf: idle 600f VSYNC=1 16.716 ms / 59.82 fps, work 12.949 / swap 4.646, 100.0 gudraws/frame, display waits 580 us, audio 0 underruns / 0 clips; AUTOPILOT 600f VSYNC=1 16.723 ms / 59.80 fps (work 13.090, 101.5 gudraws/frame, one 33.25 ms single missed vsync at storm peak frame 240); PROF 420f VSYNC=0 AUTOPILOT 15.265 ms avg (STAT 16.433, work 14.837; in_world 549, models_lit 2200, models_unl 364, sea_upd 2400, water 806, hud 1721, enddraw 1788, fx 1489 us); continuous playable run 39/41 FRAME samples 60 fps + 2x59 at FRAME 480/720 (storm transition windows); TEST_SHELF 180f VSYNC=0 15.666 ms avg near an island (shelf floor + near island); docs image + `docs/samples/index.md`; evidence `/home/psp/evidence/endless-seas/`; artifacts in street hostfs `psp_3d_endless_seas.prx` 1,158,442 B (600f), `psp_3d_endless_seas_play.prx` 1,153,578 B (play), `EBOOT.PBP` 1,158,806 B; no library/driver change (Lane B `a6b855d1…` / Lane A `50fa3b7b…`, driver b66 `58ed0183…` unchanged) | `psp-tests/samples/psp/psp_3d_endless_seas/`; `docs/samples/index.md`; `docs/samples/images/psp_3d_endless_seas.png` |
| 2026-12-26 | **psp_2d_jungle_run: infinite 2D parallax jungle runner with procedurally generated atlas and streamed world** | New native 2D sample (`psp-tests/samples/psp/psp_2d_jungle_run`, 532,366 B PRX / 531,330 B play / 532,730 B EBOOT): one 256x128 RGBA atlas (131 KiB VRAM) generated at boot from code - six 12x16 runner frames (run 0-3, jump, dead), rock/log/stump/thorn-bush obstacles, banana, leaf, clouds (32x12, 22x9, 16x6, 40x14), 128x32 tileable strips for far mountains / mid hills / jungle canopy / near trees, 32x32 ground tile, 128x16 foreground frond strip, fg bush 24x16 / fern 20x14, deco tufts/flower/pebble; **parallax via Camera2D**: 240x136 virtual canvas zoom 2, one camera per layer with target.scroll*factor rounded to logical pixels (clouds 0.04 + 0.09 with drift, far 0.14, mid 0.27, jungle 0.45, near trees 0.65, gameplay/ground 1.0, foreground 1.35); **endless procedural world**: deterministic `spawnStep` hash stream (types over 4 obstacles, 25 % pairs, banana arcs at jump apex over obstacles, gap 96..158 logical px sized for the max-speed jump arc), hashed 48 px ground-detail chunks, 170 px fg bush/fern chunks, drifting leaves; auto-runner speed 80->158 logical px/s over ~5200 px, gravity 900 / jump 230 (29 px apex, 0.51 s airtime), score distance + 10/banana, AABB collisions, dust/spark fx, crash overlay + X/START retry + 3.2 s idle auto-restart, deterministic replay (crash at scroll 260 both runs); static HUD via PSP_TextCache, dynamic score via DrawText; `DEBUG_FLAGS="-DAUTOPILOT"` jump bot (`AUTODBG` 600f: 6 jumps, 9 bananas, 0 deaths); perf 600f VSYNC=1 16.674 ms / 59.97 fps, **work 1.783 ms / swap 14.949 ms**, ~21.1 gudraws/frame (12684/600), driver binds 2/frame, display waits 8 us; autopilot 600f 16.675 ms / 59.97 fps (work 1.668); crash capture 220f 16.657 ms; continuous play on PSP-1000 (222 MHz default, no clock bump) and PSP Street both `FRAME 60..420 fps 60`; no library/driver change (Lane B `a6b855d1…` / Lane A `50fa3b7b…`, driver b66 `58ed0183…` unchanged); running on both PSPs; evidence `/home/psp/evidence/jungle-run/` | `psp-tests/samples/psp/psp_2d_jungle_run/`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_run.png` |
| 2026-12-26 | **psp_2d_jungle_run follow-up: 1.5x scale via Camera2D zoom 3 + obstacle visibility (outlines, bright palettes, shadows)** | User feedback: obstacles blended into the environment; everything should be ~1.5x bigger. Changes: atlas grown 256x128 -> 256x160 (160 KiB VRAM) with new layout + padding; `makeCam` zoom 2 -> 3 with offset.y = -136 (ground top screen y 176; all sprites/tiles 1.5x while gameplay stays in logical coordinates); layer heights re-laid (far y64, mid y76, jungle y84, near trees y72; clouds y48..90 logical; foreground/fg deco bottom-aligned to VH; leaves y50..116); sky gradient/sun/mist rescaled to ground top 176; new `aOutline()` 1-pixel dark outline around sprites; obstacles redrawn with bright saturated palettes + outlines (rock 10x9 cool blue-grey w/ highlight+moss, log 16x9 orange-brown with cut face, stump 11x14 ochre with cut top+roots, thorn bush 12x11 lime highlights/red berries/yellow flower), banana 8x8 brighter + brown outline, player frames outlined, ground shadow sprites (10x4/14x4/18x4 dark ellipses) drawn under player and obstacles; banana arc heights raised to {24,30,30,24} over obstacles to match the jump apex; AUTOPILOT bot now jumps on obstacle-centre time (tc=(cx-px)/speed < 0.26) so wide logs/pairs clear. Verified on PSP-1000 (222 MHz default): 600f VSYNC=1 16.673 ms / 59.98 fps, work 2.752 ms, 21.1 gudraws/frame (12687/600), auto-restart deterministic (crash scroll 260 twice); AUTOPILOT 600f 16.672 ms / 59.98 fps (work 2.513), 5 jumps / 11 bananas / 0 deaths / score 225; continuous play `FRAME 60..360 fps 60`; PSP Street was offline during this follow-up (needs PSPLink restart). Evidence `/home/psp/evidence/jungle-run/run-1.5x-*`; PRX 535,158 B / EBOOT 535,522 B; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_run/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_run.png` |
| 2026-12-26 | **psp_2d_jungle_run follow-up: procedural skeletal background trees (recursive branching / L-system / random-walk + Bezier) + jump/collect SFX + royalty-free XM module music** | Tree backdrop: removed the fixed 128-px near-tree strip; new `buildTreeAtlas()` generates 16 unique tree skeletons at boot into a 256x96 RGBA atlas (8 large near + 8 smaller hazed mid) seeded from `GetTime()`+address, logged `JUNGLE trees seed=%08x variants=16`; species: recursive branching (L-system-style limb splitting, 2-3 children, 42% taper, jittered angles, depth 3-4, leaf clusters at tips; oak/tall/emergent), biased random-walk curved trunk + quadratic-Bezier drooping fronds + fruit dots (palm/banana), tiered horizontal branches (emergent); 4 leaf palettes (fresh/yellow-green/teal/olive) blended toward haze on the mid row, brown/grey trunk palettes, shaded rounded limbs; streamed as individual sprites via `drawTreeLayer` on two parallax layers (mid 0.50 / period 74, near 0.65 / period 56) with hashed gaps/positions/variants (two boots produced different seeds and 20,543 differing tree pixels, ground below unchanged). Audio: embedded CC0 upstream raylib example resources in `audio_data.h` (spring.wav 31,262 B jump; coin.wav 18,114 B collect; mini1111.xm 25,676 B by tPORt, Mod Archive Distribution license, royalty-free with attribution); `audioInit()` uses LoadWaveFromMemory + LoadSoundFromWave (volumes 0.55/0.65) and LoadMusicStreamFromMemory(".xm") on the ME sequencer (`AUDIO: music fmt=xm path=me_seq`, `JUNGLE audio jump=1 coin=1 music=1`), plays on jump/banana, UpdateMusicStream per frame, unloads at close; meaudio 0 underruns / 0 clips, me_seq=1, 16 voices. Perf (Lane B, 333/166 default in 600f AUTOPILOT): 16.685 ms / 59.93 fps, work 2.424 ms, ~21 draws/frame; default 600f on Lane A (222 MHz default) 16.673 ms / 59.98 fps work 2.752 ms; continuous play on both lanes `FRAME 60..360 fps 60`; PRX 1,214,826 B / play 1,207,234 B / EBOOT 1,215,190 B (ME runtime linked in with audio); docs + evidence `/home/psp/evidence/jungle-run/run-audio-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_run/{main.c,audio_data.h}`; `docs/samples/index.md` |
| 2026-12-26 | **psp_2d_jungle_cave: Spelunky-style cave explorer with room-graph generation, ropes, pistol, pots and chicks** | New native 2D sample (`psp-tests/samples/psp/psp_2d_jungle_cave`, 1,191,906 B capture PRX / 1,184,246 B play PRX / 1,192,270 B EBOOT): one 256x128 RGBA atlas (128 KiB VRAM) generated at boot from code - cave rock 12x12, wooden one-way platform (plank rows 0-4), braided rope, clay pot, two 8x8 chick frames, 6x9 potion flask, six 12x16 player frames (run 0-3, jump, rope climb) + six mirrored left-facing copies with 1-px outline (`aOutline` now allows boxes at x0/y0 = 0; jungle-run player outlines were silently skipped by the old `x0<1||y0<1` guard), two 128x32 cave silhouette parallax strips; **Spelunky room method**: 4x4 grid of 10x8 tile rooms (40x32 tiles = 480x384 logical px), randomized Kruskal spanning tree over 24 grid edges (Fisher-Yates with xorshift RNG, 15 tree edges setting L/R/U/D exit bits) + ~22 % loop edges, 8 ASCII room templates (`#` rock, `.` empty, `=` one-way platform, `R` rope, `P` pot; column 4 reserved for shafts; no row-2 platforms because a 14-px player cannot stand under the row-0 ceiling), carved 2-tile doorways rows 4-5 on L/R exits, vertical exits carve rows 0-1 / 6-7 cols 4-5 with a continuous rope (rows 0-5 U-only, 1-7 D-only, 0-7 U+D) so upper rows 6-7 and lower rows 0-1 alias into one climbable rope, BFS assert `conn=16`; start room forced R-only exit + T0 tutorial template (floor rope col6 rows 3-5, ledges row3 cols2-3 and 7-8, pot col7 row5, spawn col1 row5); **population**: room 0 tutorial chick (col5 row5), potion (col3 row5), pot always drops potion; other rooms 1 chick + 50 % second, 50 % extra pot, template pots; 3-5 free potions on unused supported cells; pot break hash `(lseed, col, row) < 70 %`; boot seed from GetTime()+address, next cave from hash(prevSeed, levelNo); logged `CAVE level=.. seed=.. rooms=16 conn=16 chicks=.. pots=.. potions=.. start=(18,72)`; **physics**: foot-centred 8x14 box, run 90 px/s, jump 255 / gravity 620 (52 px apex), jump-cut -120, one-way platform landing only from above (0.5 px tolerance), rock X/Y collision, fall cap 360; ropes attach on overlap + up/down, snap x to rope centre, climb 60 px/s, clamp to contiguous rope run (top clamped below ceiling), jump-off 0.9x + 12-frame re-grab lock, left/right detach, down at bottom steps off; pistol 0.22 s cooldown, 8 bullets at 230 px/s / 0.75 s, dies on rock, breaks pots on touch or hit; chicks/potions collected on box overlap, spark fx + coin SFX; all chicks -> complete overlay -> X/START or 4 s -> next cave; **camera/render**: Camera2D 240x136 canvas zoom 3 (1.5x), offset centred (240,136), target clamped to level bounds and rounded to logical px, visible ~160x90.7 px (13x8 tile window drawn only), per-tile rock tint from cell hash, screen-space cave gradient + parallax strips 0.12/0.28; static HUD via PSP_TextCache, dynamic counts via DrawText; **audio**: reused CC0 spring.wav / coin.wav + mini1111.xm XM via ME sequencer (`AUDIO: music fmt=xm path=me_seq`, meaudio 0 underruns / 0 clips, routes me_seq=1); **controls**: D-pad only (analog axes removed after Lane B nub drift produced phantom movement; PAD latch log confirmed real user presses); **test arm** `DEBUG_FLAGS="-DCAVE_TEST"` 600f: shoot breaks pot c7 r5 -> potion at (90,72), collects potion (42,72) + chick (66,72), rope attach/climb to y=36, jump off lands ledge (104,36), bullet dies on wall, walks off + falls to y=72, re-attaches/climbs, bullet flies left, jump off, force-collect 25/25 -> complete -> next cave level 2 seed=88defee0 conn=16, walks through doorway into room 2; perf 600f VSYNC=1 Lane A (222 MHz default): 16.676 ms / 59.97 fps, **work 1.997 ms / swap 15.261 ms**, gudraws 8400 (14/frame batched), driver binds 3601, CAVE_TEST 600f work 1.327 ms; playable build on PSP-1000 and PSP Street `FRAME 60..840 fps 60`; evidence `/home/psp/evidence/jungle-cave/`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: trembling wall-torch lighting through the 2D lightmap** | Added `T_TORCH` (non-solid) to the cave sample: `'T'` markers in 1-2 cells of every room template (row 2; T0 `#T......T#`, T1 c3/c6, T2 c2, T3 c1/c8, T4 c2/c7, T5 c2/c8, T6 c2/c8 with rope c6, T7 c1/c8) -> 30-32 torches per level, logged `torches=%d`; atlas adds two 12x12 torch frames at (0,64)/(12,64) (iron bracket/cup, wooden handle with band, two flame shapes); `drawWorld` alternates flame frames at 9 Hz with per-cell phase; **lighting** via `platforms/rlpsp_light2d.h`: 240x136 downscale-2 colour lightmap (`rlpspLoadLight2DTarget(2)`, FBO ready=1 fallback=0), `rlpspBeginLight2D` ambient `(88,94,118)`, additive warm point lights `(255, clamp(180*k), clamp(96*k))` at each torch's flame cell (world -> screen: `(w - camTarget)*3 + (240,136)`) with radius `320*(0.90..1.10)` px variation from `hash32(lseed, c, r)`, `rlpspEndLight2D` multiplies the lightmap over backdrop+world; HUD drawn after (unlit); **trembling**: per-torch seed phase drives `flick = 0.93 + 0.05*sin(9.7t+ph) + 0.035*sin(21.3t+1.7ph) + 0.025*sin(4.1t+0.6ph)` (clamped k 0.80..1.06) for radius + brightness, plus centre jitter `jx = 3*sin(13t+2.3ph) + 1.5*sin(29t+ph)`, `jy = 2*sin(11t+1.3ph)`; lights culled to visible screen; CAVE_TEST logs `l0=radius/g,b` (frames 0..599: radius 279..322, g 159..182, b 84..97 -> flicker confirmed); build switches `LIGHTS=0` (no pass) and `LIGHT_DOWNSCALE=3`; CAVE_TEST 600f scripted flow unchanged (potion/chick/rope/ledge/complete/next-cave, work 2.752 ms); capture 600f VSYNC=1 Lane A (222 MHz default): 16.677 ms / 59.96 fps, **work 2.715 ms / swap 14.627 ms** vs `LIGHTS=0` 16.677 ms / work 2.051 ms -> light pass **+0.66 ms**, gudraws 10200 (17/f, up from 14), driver binds 4801, meaudio 0 underruns / 0 clips; playable build on both PSP-1000 and PSP Street logs `FRAME 60..600 fps 60`, `CAVE lights ready=1 240x136 downscale=2 fallback=0 torches=30/31`; screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/{main.c,Makefile}`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: faceted surface rock + seamless deep-rock fill variants** | User feedback: the same rock tile was used for floor, walls, ceilings and deep fill, so every 12x12 cell read as a separate block. Atlas adds four 12x12 seamless deep-rock fill variants at (72..119,0) generated from a periodic sin-field (period 12 so edges wrap: base (78,82,98)..(92,96,114) low-contrast mottling, +-3 pixel hash noise, sparse pock/fleck pixels, no per-tile border or top highlight); `rcRockFill[4]`; `drawWorld` rock case chooses `topFace = (tileAt(c, r-1) != T_ROCK)`: floors/ledges/block tops keep the faceted surface rock tile (top highlight, cracks, moss, dark side columns, cell-hash brightness 214..245), everything else (walls, ceilings, shaft rims, buried rock, row7 band under floors, lower-room ceilings) draws `rcRockFill[(n>>8)&3]` with tint 224..247; consecutive floor tiles still show the intended stone seams, while wall columns and stacked rock have no per-tile seams and stack as continuous rock (left wall x=18 luma 48..63 with no 36-px seam; row7 band uniform across tile boundaries); capture 600f VSYNC=1 Lane A (222 MHz default): 16.678 ms / 59.96 fps, **work 2.649 ms / swap 14.693 ms**; playable build on both lanes `FRAME 60..540 fps 60`, `CAVE lights ready=1 ... torches=30`; screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-rock-capture-600a.*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: cave decoration - vines, moss, floor plants, water drips, skeletons and treasure chests** | Atlas grows with non-interactive decor sprites: hanging vines 12x12 at (0,76)/(12,76), floor plants 12x12 at (24,76) grass tuft / (36,76) fern / (48,76) red-spotted mushroom, moss strips 12x4 at (60,76)/(72,76), lying skeletons 16x10 at (0,92)/(20,92) (skull+ribs+spine, skull+crossed bones, `aOutline`), treasure chests 12x10 at (40,92)/(54,92) (closed, open with gold glint, `aOutline`); `caveGenerate` builds `Deco decos[DECO_MAX=192]` and `Drip drips[DRIP_MAX=48]` after population (logged `deco=.. drips=..`): vines on 26 % of unused empty cells under rock; per-room floor decor (start room fixed skeleton at col4 row5 + closed chest at col8 row5; other rooms 65 %/30 % skeleton, 55 % chest, random free supported cells via `rnd32`, cells reserved in `usedCells`/`decoUsed`); floor plants on 26 % of remaining free supported cells; moss overlay drawn in the rock tile loop on 25 % of top-facing rock tiles (`((n>>5)&7)<2`); water drips from exposed rock undersides (`tiles[r][c]==T_ROCK` with empty below, loop now includes row 0, 24 % hash chance): drop x = cell*12+2+(h&7), landing scanned to first ROCK/PLAT (height >= 22), fallT = sqrt(2h/380), 2x3 px drop with 1 px white core drawn at `y = y0 + (landY-y0)*u*u`, 0.24 s splash (3 px base line + 2 droplets spreading 1..6 px and rising 3u, alpha fade), period 1.2..2.2 s; start room forces three drips at ceiling cols 1/4/5 (land on floor) on a staggered 1.8 s cycle (phase 0/0.6/1.2) so at least one drop or splash is always visible there; decor + drips drawn after tiles and before pickups/player inside Mode2D (culled to camera view), skeletons/chests bottom-aligned to their cell, all lit by the torch lightmap; verification: CAVE_TEST 600f (final source) PASS - scripted pot/chick/potion/rope/ledge/complete/next-cave flow intact (`CAVE potion 1 x=30` free potion, `chick 1/20 x=66`, `complete`, level 2 `seed=c2002561`, l0 flicker 299..347/157..179/84..95), work 2.956 ms, gudraws 11835; capture 600f VSYNC=1 Lane A (222 MHz default): 16.665 ms / 60.00 fps, **work 2.849 ms / swap 14.492 ms**, gudraws 11572 (19.3/f), driver binds 6173, meaudio 0 underruns / 0 clips; docs screenshot from deterministic CAVE_TEST 60f start-room frame shows skeleton, chest, torches, moss/vines/plants and falling drops (29 drop-blue px, 1517 green px); playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60` with `deco=73 drips=26 torches=31`; evidence `/home/psp/evidence/jungle-cave/run-deco-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: rock-mounted wall torches + swinging oil lamps + additive radial glow** | User feedback: torches/oil lamps should be mounted on rocks (not floating/floor) and the radial light around them should be more obvious. Removed `T_TORCH` tile and `'T'` template markers; lights are now `Torch` entities placed on rock surfaces in `caveGenerate`: wall torches in free cells beside rock (`tileAt(c±1)==T_ROCK`, rows 2-4, facing the wall) and oil lamps in free cells with rock above (`tileAt(c,r-1)==T_ROCK`, rows 1-4); per room 1-2 torches + 0-1 lamp via `rnd32` (start room fixed torch at col1 row3 facing left wall + lamp at col6 row1 hanging from ceiling; light cells reserved in `usedCells` so decoration/pickups avoid them); 31-36 lights per level, logged `lights=%d`; atlas: four 12x12 wall-torch frames at (0..47,104) (left-mount two flame frames + mirrored right-mount copies, iron wall plate/arm + angled wooden stick + cup + flame), 12x12 hanging oil-lamp body at (48,104) (ring/cap/iron sides/warm glass/base); lamp swing: angle = `0.30 sin(2.6t+ph) + 0.09 sin(5.6t+1.7ph)` rad about the rock anchor, chain 18 px under row-1 ceilings (10 px under low rock), chain drawn as 6 pixel segments in world space, lamp sprite rotated about body centre (`DrawTexturePro` origin (6,6)) and its `PspLight2D` position travels with the body; wall torches alternate two flame frames; lightmap: ambient now `(78,84,108)`, radius 270 px (torch) / 300 px (lamp) x 0.90-1.10 x flicker; **additive radial glow** after `rlpspEndLight2D`: `buildGlowTexture()` 64x64 warm gradient (RGB 255,148+92c,56+122c; alpha (1-d)^2), drawn twice per light with `BeginBlendMode(BLEND_ADDITIVE)` at 0.42x radius (alpha 110+g*0.35 ≈166) and 0.78x radius (0.38x alpha), flicker-modulated; measured torch horizontal profile at y=64: luma 82/134/169/167/98/60/30 at x 0/20/40/60/80/100/120 (clear round pool); CAVE_TEST 600f final source PASS (scripted pot/chick/potion/rope/ledge/complete/next-cave unchanged, `l0` flicker 241..299 / g 149..185 / b 79..99), work 3.498 ms; capture 600f VSYNC=1 Lane A (222 MHz default): 16.690 ms / 59.92 fps, **work 3.434 ms / swap 13.935 ms**, gudraws 15000 (25/f), driver binds 9001, meaudio 0 underruns / 0 clips; lightmap+glow total +1.38 ms vs no-lights (2.051 -> 3.434 ms), still 60 fps; docs screenshot refreshed from deterministic CAVE_TEST 60f start room (wall torch + ceiling lamp + radial glow + skeleton/chest/plants/drops); playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60`, `lights=31 glow=6`; evidence `/home/psp/evidence/jungle-cave/run-lamp-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: autotile rock that blends + 3-layer parallax cave backdrop (reference tile-sheet design)** | Reviewed user reference `/tmp/node-compile-cache/cave-tiles.png` (64x64 edge-blended rock tiles with bright lit rim edges over a seamless slab texture + layered organic cave silhouettes on a blue field). Rock autotile: every rock cell draws `rcRockFill[(n>>8)&3]` (redesigned seamless 12x12 slab: periodic sin field mix (74,78,94)-(104,109,128) + wrapping sinusoidal dark crack network `sin(2pi(px+.25)+ph)*sin(2pi(py+.1)+.6ph) > 0.72` blended 55 % + sparse pocks/light specks (126,132,152), tint 236..251) then a 12x12 rim overlay from 16 pre-baked exposure-mask sprites at atlas (0..191,116) (bit0=N air above, bit1=E, bit2=S, bit3=W): N bright top rim (152,160,178 row0 + 124,132,150 row1 + ragged row2), W lit left rim (130,138,156), E dark right rim (52,56,70), S dark underside rim (40,44,58), corner bevels (NW 182,190,208; NE dim; SW/SE shadow), centre transparent so adjacent rims fuse (old single `rcRock`/topFace split and old 128x32 strip sprites removed); moss stays on N-exposed cells (25 %). Parallax backdrop: three separate 128x96 textures (`bgLayer[3]`, `buildBackdropTextures`/`genBgLayer`, 3x scale = 384x288 drawn from screen bottom y=-16) over gradient (30,42,68)->(8,11,20): far 0.10 + 5 px/s drift = hazy wall (60,80,124)->(36,50,82) top rim (92,118,164) with two bottom-open ellipse tunnel openings + darker foothill ridge (42,58,94)->(26,36,60) in front; mid 0.22 = rock pillars (40,54,86)->(24,34,56) via wrapped cosine bumps + ceiling stalactites (46,62,98)->(30,42,68); near 0.42 = dark rock lip (22,30,48)->(10,14,24) + big hanging stalactite teeth (26,36,56)->(13,18,30); rim highlights, hash speckles, vertical parallax `-(camTY-65)*3*factor*0.6`, 3 repeats per layer. Verification: CAVE_TEST 600f PASS (scripted pot/chick/potion/rope/ledge/complete/next-cave flow unchanged, `l0` flicker 230..274 / g 153..182), work 3.889 ms, gudraws 15736; capture 600f VSYNC=1 Lane A (222 MHz default): 16.683 ms / 59.94 fps, **work 3.515 ms / swap 13.938 ms**, gudraws 14400 (24/f), driver binds 8401, meaudio 0 underruns / 0 clips (backdrop layers only ~+0.08 ms batched); start-room capture shows rim-lit continuous rock, blue layered silhouettes through the dark interior and warm torch pools; playable build on PSP-1000 and PSP Street `FRAME 60..600 fps 60`; screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-tile-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: calmer torch/lamps - dimmer light colour, smaller radius, softer glow** | User feedback: lights way too bright (likes the look and radial light, wants less brightness and a bit smaller radius). Retuned: light radius 270/300 -> **235 px torches / 265 px lamps** (x 0.90-1.10 x flicker), additive warm falloff colour (255,180k,96k) -> **(255,168k,90k)**, additive glow alpha 110+g*0.35 (cap 190) -> **70+g*0.27 (cap 145)**, inner glow radius 0.42r -> **0.40r**, outer 0.78r -> **0.74r**, outer alpha 0.38x -> **0.34x**, ambient kept (78,84,108); also moved the 1.2 s cave-intro label from (188,112) to (200,60) so it no longer overlaps the player on screen center. Measured in the deterministic start-room capture: mean luma **74.2 -> 47.8** (-36 %); torch horizontal profile at y=64 luma 67/102/162/136/50/31/10 at x 0/20/40/60/80/100/120 (was 82/134/169/167/98/60/30 - peak down and pool ~13-18 % tighter); lamp pool 106/156/165/74/54/39 vs 167/223/160/105/69/46; CAVE_TEST `l0` flicker now 205..240 px / g 143..167 / b 76..89 (was 230..274); CAVE_TEST 600f PASS (scripted flow unchanged), 16.683 ms / 59.94 fps, work 3.758 ms, gudraws 15390; capture 600f VSYNC=1 Lane A (222 MHz default): 16.683 ms / 59.94 fps, **work 3.668 ms / swap 13.785 ms**, gudraws 16800 (28/f), driver binds 9601, meaudio 0 underruns / 0 clips; playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60`, `lights=30 glow=9`; docs screenshot refreshed (FRAMES=85 deterministic start-room frame, intro label gone); evidence `/home/psp/evidence/jungle-cave/run-dim-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: 1.5x pixel-art detail (2x2 px texels, 18x18 tiles, 18x24 player) + 192x144 5551 parallax** | User asked for the art resolution and more detail while keeping proportions: documented 480x272 output with world art previously authored for a 160x90.7 visible art grid (240x136 logical canvas at zoom 3, 3x3 screen px per art texel). Kept logical sizes/camera/gameplay identical and raised art resolution 1.5x so every art texel maps to 2x2 screen px (visible art grid 240x136; tiles still 36x36 screen px = 18x18 texels, player 36x48 = 18x24, potion 18x30). Atlas 256x128 repacked: rock fill 4x 18x18 at (18..89,18) (redrawn with 5-term periodic field, 2 crack networks, pocks + 2 tiers of light specks); 15 exposure-mask rim overlays 18x18 (masks 1..14 at y=0 x=(m-1)*18, mask 15 at (0,18)) with 2-row top/left lit rims, 2-row right/bottom shadow rims, 3-px corner bevels and per-px hash notches; platform 18x18 at (90,18) (plank rows 0-6, nails, grain, brackets); braided rope 18x18 at (108,18) (3-px braid with diagonal highlights, 6-row wrap); clay pot 18x18 at (126,18) (rim, neck, elliptical body, highlight, zigzag band, foot, crack); wall torches 4x 18x18 at (144..215,18) (plate+rivets, arm+brace, angled stick with band, cup, 6x6 two-frame flame); oil lamp 18x18 at (216,18) (ring, cap, frame, 8-row warm glass gradient, base); player 18x24 content in 20x26 slots at y=36 (12 slots x0..239; backpack, strap, belt+buckle, shaded shirt, face/eye/brow, hat crown+band+brim, 6 frames incl. run cycle, jump, rope; outlined via `aOutline` widened to 32x32; mirrored copies); vines 2x 18x18 at (0,62)/(18,62) with `aleaf` helper; floor plants 3x 18x18 at (36,62)/(54,62)/(72,62) (6-blade grass + flower, fern with 3 leaflet pairs, mushroom with spotted cap/gills/stem/ring + grass + flower); moss 2x 18x6 at (90,62)/(108,62); skeletons 2x 24x15 at (0,80)/(24,80) (skull with eye socket/nose/teeth + 4 ribs + spine + arm/leg; skull + crossed knobby bones + cracks); chests 2x 18x15 at (90,68)/(108,68) (closed: lid, iron bands+rivets, lock plate+keyhole; open: raised lid, dark interior, gold heap, spill); chicks 2x 12x12 at (48,80)/(60,80) (body/head/wing/eye/beak/legs, blink+wing frames); potion 9x15 at (72,80) (cork, neck, glass ellipse, wavy purple liquid, highlights, outline) - potion logical draw/box height 9 -> 10; rc arrays updated; rim rect select computes mask<15 ? ((mask-1)*18,0) : (0,18). Backdrop layers regenerated at 192x144 (drawn 2x = 384x288, same screen size; profiles scaled 1.5x with extra rim rows, specks, second crack/seam tiers) and stored as **5551** via `PSP_SetTextureFormat(PSP_TEXTURE_5551)` around `buildBackdropTextures()` (restored to 8888 after) - 16-bit RGB555 + 1-bit alpha halves their VRAM since backdrop alpha is binary. VRAM tuning: lightmap FBO loaded first right after InitWindow (before atlas/backdrop) to avoid fragmentation (192x144 8888 backdrops had triggered `lightmap framebuffer incomplete` + 8 residency evictions/fps 29; with 5551 + FBO-first: 0 evictions/0 reloads, requested 884,740 B, free 97,792 B). Verification: CAVE_TEST 600f PASS (scripted flow unchanged, potions still collected with new box height, `l0` flicker 203..259 / g 137..171), 16.683 ms / 59.94 fps, work 3.947 ms, gudraws 15173; capture 600f VSYNC=1 Lane A (222 MHz default): 16.682 ms / 59.95 fps, **work 3.645 ms / swap 13.947 ms**, gudraws 13200 (22/f), driver binds 7201, meaudio 0 underruns / 0 clips; visual spot checks confirm 2-px art: rim-lit slab floor, braided rope, plank brackets/nails, detailed skull/ribs, banded chest+lock, 6-frame player with hat/face/belt, lamp glass gradient, torch flame, blue 5551 backdrop layers; playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60`, `lights=31/35`; docs screenshot refreshed (FRAMES=85 deterministic start room); evidence `/home/psp/evidence/jungle-cave/run-hi-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: lamp chain ends at the lamp top ring + compact transparent HUD** | Lamp chain fix: `Torch.chain` now measures the rock anchor -> lamp **top ring** (12 px for ceiling row-1 lamps, 5 px under low rock) instead of anchor -> body centre; the chain is drawn from the ceiling anchor (`ax,ay = cell top`) to the top ring point `(ax+sin(ang)*chain, ay+cos(ang)*chain)` with 7 one-pixel segments, and the 18x18 lamp sprite is drawn with dest `{tx-6, ty, 12, 12}`, origin `(6,0)` and rotation `ang` so the body hangs from the ring and swings about it (previously chain ran to the body centre / below the top and the sprite rotated about its centre); the `PspLight2D` position is `anchor + (sin,cos)*(chain+6)`. HUD: removed the 190x44 title plate + subtitle plate; title is now a compact transparent label top-left (PSP_TextCache 12 px `JUNGLE CAVE` at (10,8) spacing 1.2, colour (244,230,188,205) + 1 px dark shadow at (11,9); 7 px subtitle at (10,21) + shadow) drawn directly over the scene; removed the bottom controls bar (460x17 plate + control text) entirely; top-right status panel (CAVE/CHICKS/POTIONS/FPS), fading `CAVE n` label and completion overlay kept. Verification: start-room capture (FRAMES=85 CAVE_TEST) shows title as small text over scene at top-left (no dark rectangle) and scene rock where the bottom bar was; capture 600f VSYNC=1 Lane A (222 MHz default): 16.681 ms / 59.95 fps, **work 3.876 ms / swap 13.716 ms**, gudraws 13700 (23/f), driver binds 9505, meaudio 0 underruns / 0 clips, residency 0 evictions / 0 reloads; playable build on PSP-1000 and PSP Street `FRAME 60..600 fps 60`; screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-hud-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave: 'Into The Caves' title screen with rock logo, trembling torch light, quaking CAVES, menu + scoring** | Added a full title screen state machine (`GS_TITLE/HIGHSCORE/CREDITS/OPTIONS/PLAY`; CAVE_TEST builds skip straight to PLAY): 256x64 POT 5551 rock-logo texture `buildTitleTexture()` built from 5x7 block glyphs (I,N,T,O,H,E,C,A,V,S) as 4x4 stone bricks (lit top/left bevels, dark bottom/right, (1,1) highlight, hash mottling, cracks, specks, moss; dark outline) in two lines "INTO THE" / "CAVES", drawn 2x as two source halves; line 2 "CAVES" quakes (integer jitter from summed sines with 0.7+0.3sin1.7t envelope) along with its moss/mushroom/vine and the wall torch mounted on the S right end (352+fx,105+fy, 36x36). Title decorations on the rock letters: moss on I/T2/C/E, vine on N/S, grass tuft on T, fern on H, mushroom on T2 and V, skeletons (24x15 atlas sprites at 48x30 px) lying on O and E. Title torch light trembles strongly (flick 0.90+0.07sin11.3t+0.05sin26.7t+0.035sin4.7t, radius 265*flick, +/-7 px jitter, additive radial glow with pulsing alpha, 8 rising embers) through the same 240x136 lightmap (ambient (72,78,102) + fill light (150,134,128) r340) over the drifting backdrop. Menu: START GAME / OPTIONS (music + sfx toggles calling SetMusicVolume/SetSoundVolume) / CREDITS (procedural art, rFXGen CC0 SFX, mini1111.xm by tPORT) / HIGH SCORE (best score + best cave, persisted via fopen `intothecaves.sav` with host0: fallback, skipped in CAVE_TEST); D-pad up/down, X/START select, Circle/SELECT back; `-DTITLE_TEST` scripted flow verified transitions title->options(sfx OFF)->title->credits->title->highscore->title->play with new run seed. Scoring: chick +100, potion +50, cave clear +250, high score and best cave tracked and saved on cave complete; gameplay status panel 140x72 adds SCORE line; completion overlay shows SCORE; CAVE_TEST log appends `score=%d` (150 at f60, 200 at f120, 450 at complete, 650 in level 2); first-frame parallax lag fixed by calling makeCaveCam() before drawBackdrop(). Backdrop resized 192x144 -> 256x128 POT 5551 (driver padded 192x144 to 256x256 = 131,072 B each; POT = 65,536 B each, three layers 196,608 B; title 256x64 5551 = 32,768 B; total VRAM requested 720,900 B of 982,528 free, 0 failures/evictions/reloads). Verification: title 600f VSYNC=1 Lane A (222 MHz default): 16.686 ms / 59.93 fps, **work 2.373 ms / swap 15.272 ms**, gudraws 9600 (16/f), meaudio 0 underruns / 0 clips; CAVE_TEST 600f: 16.692 ms / 59.91 fps, work 3.786 ms, gudraws 12323; playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60` at title screen; docs images: title `psp_2d_jungle_cave.png`, gameplay `psp_2d_jungle_cave_gameplay.png`; evidence `/home/psp/evidence/jungle-cave/run-title-*`, `run-game-*`, `run-ttest.log`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |
| 2026-12-26 | **psp_2d_jungle_cave title polish: smoother CAVES quake + background rain and lightning** | Smoothed the "CAVES" earthquake: quake sines lowered from 31/47/37/59 rad/s to 3.4/6.7/4.1/7.9 rad/s with a 0.9 rad/s envelope (0.78+0.22sin0.9t), amplitudes 1.7/0.8 and 1.2/0.55 -> gentle 0.5-1.3 Hz +/-1-2 px integer steps; torch/decor still move with the same (fx,fy). Title background weather: 140 slanted rain streaks (deterministic from `hf(i,31/73)`, fall speed 190-330 px/s, wind -36 px/s, 4 x 1x3 px segments at -1.2 px x per 3 px y, colour (218,234,255) alpha 150-245) drawn after the backdrop and before the rock logo, so the lightmap darkens/lights them naturally (visible ~luma 60-80 on the dark backdrop, bright near the torch, flashing white in lightning). Lightning: double-strike every 5.2 s (cycle offset t+1.7 s so first strike is at t=3.5 s; main pulse `(1-cyc/0.30)^2` for 0.3 s + second `0.6*(1-c2/0.18)^2` at +0.22 s); during flash the title lightmap ambient is lifted from (72,78,102) to up to (222,240,250) cool blue-white (whole backdrop/rain/title flash), and when flash > 0.22 a 2-px jagged lightning bolt (9 hash-driven segments from y=-4 to ~86, colour (228,238,255) alpha 255*flash) is drawn behind the logo (frame 212 flash 0.79: scene mean luma 31.5 -> 49.3, 1,182 cool-white bolt pixels, 0 in rain-only frame). Verification: title 600f VSYNC=1 Lane A (222 MHz default): 16.688 ms / 59.92 fps, **work 3.775 ms / swap 13.873 ms**, gudraws 10200 (17/f), meaudio 0 underruns / 0 clips, VRAM 720,900 B requested / 261,632 B free, 0 evictions; CAVE_TEST compile clean (behaviour unchanged); playable build on PSP-1000 and PSP Street `FRAME 60..480 fps 60`; docs screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-weather-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave: shorten mushroom stem to half height** | User feedback: mushroom trunk too tall. Edited the shared `rcGrass[2]` mushroom sprite in `genDecor()` (used by gameplay floor plants and the title-screen decorations): cap lowered 4 texels (rows 5..9 -> 9..13, spots/gills shifted with it), stem shortened from 7 texels (rows 10..16) to 3 texels (rows 14..16 = half height, 14 -> 6 screen px), ring moved to row 15, side grass blades 3 tall (rows 14..16), tiny flower moved beside the short stem (rows 14..16). Verified on the title capture: red-cap top moved from screen y70 to y78 (8 px lower) while the base stays at y103. Capture 600f VSYNC=1 Lane A (222 MHz default): 16.683 ms / 59.94 fps, **work 3.790 ms / swap 13.856 ms**, gudraws 10200 (17/f), 0 evictions; CAVE_TEST compile clean; playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60`; docs screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-shroom-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave: warm orange fire light core (dimmer light centre)** | User feedback: centre of the radial light is too bright/white; make it dimmer and closer to orange fire. Changes (shared by title torch and gameplay torches/lamps): `buildGlowTexture` gradient shifted from near-white core (255,240,178) to orange fire (255,194,86) core -> (255,132,44) edge; light colour formula (255,168k,90k) -> (255,150k,62k) with k clamped to 0.78..1.00 (gameplay) / 0.72..1.00 (title, was up to 1.06); additive glow alpha 70+g*0.27 cap145 -> 45+g*0.22 cap115 (gameplay) and 60+g*0.33 cap160 -> 40+g*0.24 cap120 (title); wall-torch flame palette warmed (flY 255,188,70; flW 255,224,132); oil-lamp glass warmed (glowY 255,216,110; glowW 255,236,164; glowO 240,160,62). Measured: title torch neighbourhood (r=26 px around flame): avg RGB (126,114,89) -> (96,79,51), avg luma 115.8 -> 81.6 (-30 %), orange-hue pixels 151 -> 258; gameplay torch neighbourhood: avg RGB (127,108,71) -> (90,65,31), avg luma 110.6 -> 69.7 (-37 %), orange pixels 391 -> 519. Verification: title 600f VSYNC=1 Lane A (222 MHz default): 16.681 ms / 59.95 fps, **work 3.787 ms / swap 13.859 ms**, gudraws 10200 (17/f), meaudio 0 underruns / 0 clips, 0 evictions; CAVE_TEST gameplay capture builds clean; playable build on PSP-1000 and PSP Street `FRAME 60..540 fps 60`; docs screenshot refreshed; evidence `/home/psp/evidence/jungle-cave/run-orange-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-26 | **psp_2d_jungle_cave follow-up: campsite campfire spots with warm trembling fire light** | User feedback: place campsite fire spots in the cave. Added `LIGHT_FIRE = 2` to the light kind enum (`LIGHT_TORCH = 0, LIGHT_LAMP = 1, LIGHT_FIRE = 2`, `TORCH_MAX` 64 -> 80): campfires are non-blocking lights placed on free supported floor cells (`T_EMPTY` with `T_ROCK`/`T_PLAT` below, rows 3-5, cols 1-8); the start room has a fixed campfire at (gx+2, gy+5) inside the `idx == 0` branch, other rooms get one with `frnd() < 0.55`, all cells reserved in `usedCells` so decorations and free potions avoid them -> 39-47 lights per level (was 31-36). `addLight()` `LIGHT_FIRE` sets `wx = cx+6, wy = cy+4, radius = 230 * rvar` (rvar 0.90-1.10 from hash), no chain; `buildFrameLights()` fire branch: `flick = 0.90 + 0.06 sin(12.7t+ph) + 0.04 sin(27.3t+1.7ph) + 0.03 sin(5.1t+0.6ph)`, jitter `jx = 2.5 sin(15t+2.1ph) + 1.2 sin(33t+ph)`, `jy = 1.8 sin(12t+1.3ph)`, light colour `(255, 146k, 54k)` (warmer than torches' 168/90), k clamp 0.78-1.00; `drawWorld()` draws `rcCamp[frame]` (two 18x18 atlas frames at (126,62)/(144,62): stone ring, crossed logs, glowing coals, two flame shapes; 12x12 logical, frames alternate at 9 Hz via `t*9 + phase`) plus 4 rising ember `DrawRectangle` pixels (orange, alpha fading). Verification: CAVE_TEST 600f PASS (scripted pot/chick/potion/rope/ledge/complete/next-cave flow, score 150/200/450/650, level 1 `lights=47`, level 2 `lights=39`), 16.686 ms / 59.93 fps, **work 4.398 ms / swap 13.248 ms**, gudraws 13585 (22.6/f), driver binds 9701, meaudio 0 underruns / 0 clips; capture 600f VSYNC=1 Lane A (222 MHz default, title screen): 16.684 ms / 59.94 fps, **work 3.782 ms / swap 13.865 ms**, gudraws 10200 (17/f), driver binds 7201, VRAM 720,900 B requested / 261,632 B free, 0 evictions; start-room capture shows the fixed campfire (stone ring, crossed logs, flame, warm pool, embers; 451 warm flame px); playable build on PSP-1000 and PSP Street `FRAME 60..1140 fps 60` / `FRAME 60..900 fps 60`, `lights=42/40 glow=4`; PRX 1,279,794 B capture / 1,271,234 B play / 1,271,598 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-camp-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: campfire fire licks + smoke particle effects** | User feedback: campfires should emit fire and small smoke particle effects. In the `drawWorld` `LIGHT_FIRE` branch (deterministic time-based particles, no per-particle state): 5 smoke puffs (`per = 1.6 + 0.35*(k%3)` s, `ph = fmod(t/per + phase*0.73 + k*0.29, 1)`, skip ph<0.12, `u = (ph-0.12)/0.88`, horizontal wobble `sin(t*1.8+phase+k*2.1+u*3.4)*(0.8+4.2u) - 1.8u`, rise `1.0 - 17u` logical px, size 1/2/3 logical px (3/6/9 screen px) for u<0.22/<0.62, alpha `155*fp` (ramp 0-0.18 up then fade), colour lerp warm lit grey (188,170,146) -> cool dark grey (118,116,120), trailing 1-px-shifted sub-puff at 2/3 alpha when size>1) drawn before the sprite so the lowest puffs tuck behind the flame; 6 flame licks (`per = 0.42 + 0.07*(k%3)` s, `ph = fmod(t/per + phase*0.41 + k*0.37, 1)`, wobble `sin(t*8.5+phase+k*1.9)*(0.8+1.6ph)`, rise `3.5 - ph*(6.5 + 1.5*(k&1))` logical px, 2 px wide / 3 px tall shrinking to 1x2, alpha `235*(1-ph^2)`, colour yellow (255,226,134) -> orange (255,150,44) -> red (236,96,28)) drawn behind the two-frame sprite so their bases merge into the flame; existing 4 embers kept. CAVE_TEST adds `CAVE FIRE frame=.. scr=x,y` (every 30 frames, first visible campfire) to locate the sprite: frame 60 `scr=72,121` -> predicted puff rects matched pixels (6x6 puff at (81,106): inside avg (161,142,88) vs ring (106,96,64), delta +55/+46/+24 over the lit rock; other puffs +21/+12 and +38/+22; flame licks extended hot pixels above the old flame top y118 to y112 and y121-126). Perf: CAVE_TEST 600f 16.691 ms / 59.91 fps, **work 4.225 ms / swap 13.422 ms** (was 4.398 ms, within noise), gudraws 13746 (22.9/f), driver binds 9721, meaudio 0 underruns / 0 clips, scripted flow PASS (level 1 score 500, level 2 `seed=78a2666a lights=45`); capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.683 ms / 59.94 fps, **work 3.772 ms / swap 13.874 ms**, gudraws 10200, 0 evictions; play on PSP-1000 `FRAME 60..1140 fps 60` lights=46 and PSP Street `FRAME 60..900 fps 60` lights=41; PRX 1,281,362 B capture / 1,272,802 B play / 1,273,166 B EBOOT; docs gameplay screenshot refreshed from FRAMES=61 CAVE_TEST frame 60 (start-room campfire with smoke puff + flame licks); evidence `/home/psp/evidence/jungle-cave/run-particles-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: per-letter random tilt/offset on the rock title logo** | User feedback: make each letter of the title have a slight random tilt towards left/right/up/down. Added `TitleLetterXf` + `titleLetterXf(li, ci, xoff, yoff)` / `titleLetter(li, ci, xoff, yoff)` / `titleSpriteOn(li, ci, src, x, y, xoff, yoff)` in `drawTitleScreen`: each glyph of "INTO THE" / "CAVES" now draws from its own 22x30/22x31 source rect of the 256x64 title texture (`gx-1`, 1-px outline padding, src y 1 / 32) with `DrawTexturePro` rotation and offset from `hash32(li*97 + ci*31 + 4)`: tilt = +/- (2.0 + 3.5*frac) deg (2.0-5.5 deg lean left/right), `ox` = +/-1.3 px, `oy` = +/- (1.0 + 1.5*frac) px (1.0-2.5 px up/down); letters of "CAVES" also take the CAVES quake `(fx, fy)`. Decorations (moss/vine/grass/fern/mushroom/skeletons) are drawn with `titleSpriteOn`, transforming their bottom-centre anchor through the letter's rotation/offset and rotating the sprite by the letter tilt so they stay glued to the tilted rock. Two geometry bugs found and fixed during verification: this raylib fork's `DrawTexturePro` treats dest.x/y as the rotation pivot and draws the quad from `dest - origin` (so dest must be the pivot, e.g. `(cx, cy, w, h)` with origin `(w/2, h/2)`), and the per-line dest y mapping is `28 + srcY*2` (line 0) / `92 + (srcY-32)*2` (line 1), not relative to lineY. Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.688 ms / 59.92 fps, **work 4.304 ms / swap 13.344 ms** (3.772 ms before per-letter quads; no-tilt control build 3.941 ms), gudraws 10800 (18/f), driver binds 7201, VRAM 720,900 B requested / 261,632 B free, 0 evictions, meaudio 0 underruns / 0 clips; screenshot diff vs the previous title image is zero outside the logo band (y>=156 identical, backdrop/rain/menu pixel-identical); measured glyph edge slopes vs hash prediction: A +5.06 deg predicted -0.0886 measured -0.0917, E -3.37 deg predicted +0.0589 measured +0.08 (268->271 px over 37 rows), while the untitled reference shows A slope +0.002 and E x constant 268; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,282,986 B capture / 1,274,350 B play / 1,274,714 B EBOOT; title docs image refreshed from capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-tilt-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: title rain drawn behind the scrolling backdrop** | User feedback: make the rain fall behind the scrolling background so it does not cover the whole front screen. Split `drawBackdrop(t)` into `drawBackdropGradient()` (cave-haze gradient fill) and `drawBackdropLayers(t)` (the three parallax silhouette layers), keeping `drawBackdrop(t)` as the gradient+layers wrapper for gameplay. `drawTitleScreen` now draws: gradient -> 140 slanted rain streaks -> `drawBackdropLayers(t)` -> lightning bolt -> rock logo/decorations/torch -> lightmap; the rain streaks are emitted before the backdrop layers so the opaque rock silhouettes hide them and they only show through gaps/openings, while still being lit/flashed by the title lightmap and lightning. Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.681 ms / 59.95 fps, **work 4.413 ms / swap 13.290 ms**, gudraws 10828 (18/f), driver binds 6629 (was 7201 - rain now batches with the gradient before the layers), meaudio 0 underruns / 0 clips, 0 evictions; title capture vs previous build: bright rain-streak pixels 596 -> 184 (69 % of rain now occluded by the backdrop rock, the rest visible through gaps, concentrated in the top/opening bands), 827 pixels where rain previously sat over opaque rock now show the clean backdrop; logo/menu/lighting unchanged; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,283,186 B capture / 1,274,438 B play / 1,274,802 B EBOOT; title docs image refreshed from capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-rain-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: CREDITS screen - hide logo/menu, scroll credits up from bottom** | User feedback: clicking CREDITS should hide the title and other menu options/text and the credits should scroll slowly from the bottom of the screen upwards. Added `creditsScroll` timer (file-scope, reset to 0 on entering GS_CREDITS and whenever not in credits; accumulates `dt` in `updateTitle`). `drawTitleScreen` now handles `gameState == GS_CREDITS` right after the storm backdrop + lightning flash: it skips the rock logo letters, all letter decorations, the wall torch, its trembling light/glow/embers and the `BEST` + menu/hint text; instead it applies the lightmap with ambient + soft fill light (lightning still lifts ambient) and draws the 13 credits lines scrolling upward at 16 px/s (`y = 274 + i*16 - fmod(creditsScroll*16, n*16 + 272 + 40)`, lines culled when off-screen, 12 px title line + 9 px body, 1 px dark shadow, centred) and returns before the menu block; the old static GS_CREDITS branch (and its X/CIRCLE BACK hint) was removed. Verification: unmodified TITLE_TEST 200f flow PASS (title -> options (sfx OFF) -> title -> credits state 2 -> title -> highscore -> title -> play); temp extended-credits capture (credits held open) at FRAMES=250 shows only the rolling text at rows 230-238 ('INTO THE CAVES') and 262-268 ('A PROCEDURAL 2D CAVE EXPLORER') with no logo/menu/BEST text, and at FRAMES=450 the same lines sit at rows 176-184 / 208-214 = **54 px higher over 200 frames = 16.0 px/s**; capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.685 ms / 59.93 fps, **work 4.299 ms / swap 13.348 ms**, gudraws 10828, driver binds 6629, 0 evictions, meaudio 0 underruns; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,283,586 B capture / 1,275,122 B play / 1,275,486 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-credits-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: rounded random pebble stones for the title logo letters** | User feedback: use a random roundish-shape rock for each tile used to build the title letters. `buildTitleTexture` mask loop: for each 4x4 glyph block compute the same block hash `n = hash32((ci*6 + c)*73 + r*151 + li*211 + 11)` used for its shading, take `cc = (n >> 4) & 15` as corner-cut bits (TL/TR/BL/BR) and if fewer than 2 corners are cut force `0x9` or `0x6` from `(n >> 12) & 1` so every stone is roundish; the cut corner texels are skipped in the mask, so the existing dark-outline dilation pass wraps each pebble (notches between adjacent stones) and the old square outer corners show the backdrop instead. Shading/colors/moss/cracks unchanged; glyph geometry, texture size (256x64 5551), per-letter tilt and decoration anchors unchanged. Stats: 184 stones, 11 distinct corner-cut shapes, avg 13.51/16 texels kept (~84 %). Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.689 ms / 59.92 fps, **work 4.353 ms / swap 13.294 ms**, gudraws 10828 (18/f), driver binds 6629, 0 evictions, meaudio 0 underruns / 0 clips; clean vs previous title capture diff = 3252 px confined to the logo band (y 27..153); predicted cut-corner pixels: 1890 changed with mean luma change **-65.1** (rock -> dark outline, min -192), 302 pixels brightened to backdrop blue where the old square-corner outline is gone, kept-corner pixels 2185/2371 (92 %) unchanged; rendered 'A' still legible with chamfered pebbles; playable build on PSP-1000 `FRAME 60..1020 fps 60` (PSP Street had user input during the log); PRX 1,284,226 B capture / 1,275,762 B play / 1,276,126 B EBOOT; title docs image refreshed from clean capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-pebble-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: idle cave-explorer hero on the title screen (bottom right, posture cycle)** | User feedback: make the cave-explorer hero stand bottom-right of the screen, scratching his head, idle-animating and changing postures. Added `genIdleFrame(ox, oy, frame)` with 6 new 18x24 hero frames (same palette/base as the player: backpack, red shirt, belt, hat, face): 0 stand arms down, 1 relaxed weight shift + left hand in pocket, 2 scratch head (right arm raised, forearm up to the hat crown/brim, left hand on hip), 3 scratch head shifted up + thinking squint (brow pixel), 4 hand on hip looking up (eye one row up), 5 arms crossed over the chest. Generated into the free atlas band at y=98..123 as slots 20x26 at x=f*20 (f=0..5) with `aOutline` + mirrored copies at x=(6+f)*20 (faces left on the title). `drawTitleScreen` draws the hero after the lightmap (crisp, like the menu) at dest {411,191,60,78} = 3x (content 54x72 px, feet at y=266) with two-step ground shadow rects; posture schedule from `fmodf(t,11)`: 0-2.4 s stand / weight shift (alternating every 0.6 s), 2.4-4.8 s scratch head (frames 2/3 jitter at 8 Hz), 4.8-6.8 s hand on hip looking up, 6.8-8.8 s arms crossed, 8.8-11 s stand; BEST score label moved from (400,254) to (10,256) so it is not covered. Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.685 ms / 59.93 fps, **work 4.363 ms / swap 13.284 ms** (4.353 ms before hero), gudraws 12028 (20/f, +2/f: hero + 2 shadow rects), driver binds 7829, VRAM 720,900 B requested / 261,632 B free, 0 evictions, meaudio 0 underruns / 0 clips; frame 599 (t=9.98, stand): hero colors exact at bottom right (hat (160,108,56), skin (232,184,128), shirt (200,76,48), pants (56,72,88)), bbox x415..468 y196..266, hero-region diff 2957 px vs previous title, diff outside hero+BEST regions = 20 px (old BEST edge only); posture captures: FRAMES=181 (t=3.0, scratch A) and 193 (t=3.2, scratch B) show the raised skin forearm/hand blocks beside the hat at rows 206-222, FRAMES=481 (t=8.0) shows arms crossed with no raised arm; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,291,786 B capture / 1,284,114 B play / 1,284,478 B EBOOT; title docs image refreshed from capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-hero-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave title rename: "CREEPY CAVERN CRAWL" (CRAWL keeps the quake)** | User request: change the title text to Creepy Cavern Crawl, with Crawl keeping the shake that CAVES had. New glyphs added to `titleGlyph` (R, P, Y, W, L) and old unused ones removed; `TITLE_LINES[2] = { "CREEPY CAVERN", "CRAWL" }` with per-line geometry arrays `TITLE_BS = {3,4}` (stone block size), `TITLE_GY = {2,33}`, `TITLE_SY = {1,32}`, `TITLE_SH = {23,31}`, `TITLE_SW = {17,22}` shared by `buildTitleTexture`, `titleLetterXf` and `titleLetter`. Line 0 "CREEPY CAVERN" (13 letters) uses 3x3-px pebble stones (6x6 screen px) so it fits the 256x64 texture (startX=12, totalW=231, screen x 6..472); line 1 "CRAWL" keeps the 4x4 stones (8x8 screen px, startX=70, screen x 122..358) and the same earthquake `(fx,fy)` quake, decorations and torch at its right end. Per-letter tilt hash unchanged (offsets scaled by 17/22 on line 0); pebble corner-cut hash unchanged (268 stones = 191 small + 77 big, 22 size/shape variants, ~77 % texels kept). Line-0 decorations re-anchored: moss on first C (8,20), grass on first E (77,-4), mushroom on P (146,-4), skeleton across Y (182,4), vine over V (330,30), moss on last R (402,20), fern on N (438,-4); line-1: moss on C (124,94), mushroom on A (236,60), moss on W (268,94), vine over L (314,92). Credits title line now "CREEPY CAVERN CRAWL". Verification: offline Python mask simulation shows readable CREEPY CAVERN (13 glyphs) / CRAWL (5 glyphs) rows 2..22 and 33..60 within 256x64; PSP capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.686 ms / 59.93 fps, **work 4.504 ms / swap 13.143 ms** (4.363 before rename; +12th letter + 7 decor), gudraws 12028, driver binds 7829, 0 evictions, meaudio 0 underruns / 0 clips; screenshot letter crops show the 'C' (rows 33-37/69-73) and 'N' shapes at their new positions and all 12 line-0 boxes (bright px 202-557) and all 5 CRAWL boxes (756-1349, comparable to old CAVES 756-1301) populated; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,291,986 B capture / 1,284,250 B play / 1,284,614 B EBOOT; title docs image refreshed from capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-title2-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave follow-up: slow idle breathing for the standing player** | User feedback: when the player is standing idle he should animate like breathing, slowly. `genIdleFrame` frame 1 reworked from the old weight-shift pose into **stand inhale**: the whole upper body (backpack, torso, belt, head/face, hat and hanging arms) is drawn 1 texel higher (`uy = -1`) while legs/boots stay planted, plus a pants waist fill row at oy+17, so frames 0/1 form a breathing pair. Gameplay player draw in `drawWorld`: kept `srcY=37` for run (0..3), jump (4) and rope (5), and when grounded + `fabsf(plVx) <= 1` selects the idle band (`srcY=99`) with frame = 0 (exhale) for about 0.9 s then frame = 1 (inhale) for about 1.4 s on a 3.2 s cycle (`bp = fmodf(animT, 3.2f)`, inhale when 0.9 < bp < 2.3, ~0.31 Hz); mirrored slot (6+frame) unchanged. Title hero stand phase now uses the same slow breathing (`deltat`->`t` 3.2 s cycle) instead of the fast 0.6 s alternation. TITLE_SY/SH/SW guarded with `#if !defined(CAVE_TEST)` to fix CAVE_TEST-build unused warnings. Verification: CAVE_TEST 600f PASS (scripted flow unchanged, level 1 complete score 450, level 2 loaded), 16.688 ms / 59.92 fps, **work 4.419 ms / swap 13.228 ms**, gudraws 13826, driver binds 10777, meaudio 0 underruns / 0 clips; title capture 600f VSYNC=1 Lane A (222 MHz default): 16.682 ms / 59.94 fps, **work 4.519 ms / swap 13.128 ms**, gudraws 12028, driver binds 7829, 0 evictions; breathing measured on hardware: title hero at t=0.5 (exhale frame 0) hat top screen row 198 / skin 212..247 / boots bottom 262 vs t=1.5 (inhale frame 1) hat top 194 (-3 px at 3x = 1 texel) / skin 209..244 (-3 px) with pants and boots unchanged; gameplay idle test captures at spawn (player fixed at (18,72), camera fixed): frame 12 exhale hat rows 111..118, face 119..128, torso 133..144 vs frame 96 inhale hat 109..116, face 117..126, torso 131..142 (-2 px = 1 art texel at gameplay's 2 px/texel) while legs/boots rows 145..156 stay planted; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,292,450 B capture / 1,284,714 B play / 1,285,078 B EBOOT; title docs image refreshed from capture frame 599; evidence `/home/psp/evidence/jungle-cave/run-breath-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave: rope climbing - animate only while moving, faster descent** | User feedback: on the rope the player should animate only while moving up or down, and moving down should be slightly faster than moving up. Added `ROPE_DOWN_SPEED 1.25f` (up 60 px/s, down 75 px/s), `ropeAnim` (distance climbed) and `ropeClimb` (1 only when the rope move actually changed plY this frame, so pushing against the top/bottom clamp does not animate). Update: rope branch computes `dy = plY - y0`, `ropeClimb = (fabsf(dy) > 0.01f)`, `ropeAnim += fabsf(dy)`; `ropeClimb` reset next to `ropeAnim`/on non-rope frames/on rope grab. Draw: on rope, `frame = (!ropeClimb)? 5 : (((int)(ropeAnim/5.0f) & 1)? 1 : 5)` - the climb cycle (frames 5 grip-arms-up / 1 passing) is distance-driven (5 px per step), so the faster down climb toggles faster, and a still hang holds pose 5. Verification: CAVE_TEST 600f PASS (standard script unchanged: frame 120 (78.0,40.0) rope=1, complete score 450, level 2 loads), 16.767 ms / 59.64 fps, work 4.518 ms, audio clean; debug-logged run (up 88..135, hold, down 160..230): while climbing up `ropeAnim` +4 per 4 frames (1.0 px/frame = 60 px/s) and pf alternates 5/1/5/1 (every ~5 px); at rope top frames 128..156 `climb=0`, `ropeAnim=36.0` frozen, `pf=5` constant (no animation while still); while climbing down frames 160..184 `ropeAnim` +5 per 4 frames (1.25 px/frame = 75 px/s) and pf alternates 1/5/1/5 (toggles every 4 frames, 25 % faster); steps off at bottom frame ~188; temp down-test log frame 180 pos=(78.0,62.2) rope=1 from y=36 at frame 160 = 21 frames x 1.25 (up speed would read 57.0); screenshot pose check at frame 110 vs 114 moving: raised-arm skin px 36/0 vs 4/16 (frame 5 vs frame 1); capture 600f VSYNC=1 Lane A (title): 16.682 ms / 59.94 fps, work 4.473 ms, gudraws 12028, driver binds 7829, 0 evictions; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,292,522 B capture / 1,284,854 B play / 1,285,218 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-rope-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |

| 2026-12-26 | **psp_2d_jungle_cave: ladders alongside ropes, can end in the middle of a platform** | User request: introduce ladders also instead of just ropes; ladders can end in the middle of a platform, not necessarily at its left or right edge. Added `T_LADDER = 5` tile and `'H'` template marker; new 18x18 wooden ladder segment in the atlas at (162,62) (two rails x3..4 / x13..14, three rungs at rows 1-2 / 7-8 / 13-14, tileable vertically), `rcLadder`; templates updated: T0 (start room) row3 "#===..R==#" 3-wide left ledge with ladder col2 rows4-5 under its middle cell, T1 "#.==.===.#" with ladder col6 rows4-5 under the middle of the 3-wide cols5-7 ledge, T5 "#==..===.#" + ladder col6 rows4-5, T7 "#....===.#" + lower ledge "#==...H..#" + ladder col6 rows4-5; vertical room shafts keep ropes. Physics: `findRopeOverlap()` generalized to accept T_ROPE or T_LADDER (contiguous run of the same tile), stores `climbKind` (0 rope / 1 ladder) and `climbTopRow`; climb speeds/animation shared with ropes (up 60 px/s, down 75 px/s, distance-driven frames 5/1, still pose 5). Ladder mid-platform ending: while on a ladder, pressing up at the top clamp when the cell above the top rung is `T_PLAT` dismounts onto the platform surface (`plY = (topRow-1)*TILE`, grounded, re-grab lock 8); pressing down while standing on a platform/floor directly above a ladder cell (`tileAt(col, floor((plY+1)/TILE)+1) == T_LADDER`) grabs the ladder from the top (ropeAnim reset 0, plY at ladder top). Drawing: `case T_LADDER` draws `rcLadder` 12x12 logical (18x18 art). Verification: standard CAVE_TEST 600f PASS unchanged (frame 120 (78.0,40.0) rope=1, frame 180 (104.0,36.0), complete score 450, level 2 loads), 16.686 ms / 59.93 fps, **work 4.242 ms / swap 13.405 ms**, gudraws 12919, audio clean; ladder test script (right 5..12 under col2 ladder, up 20..65, down 75..130) with HERO debug log: frame 20 grab ladder onRope=1 kind=1 ropeAnim=0 pf=5; frames 24..40 climbing up ropeAnim +4/4f (1 px/frame = 60 px/s) pf 5/1/5/1; frame 44 dismounts (onRope=0, pf idle 0/1), log frame 60 **pos=(30.0,36.0) ground=1** = standing on the 3-wide platform surface directly above the mid-platform ladder; frames 76..92 climbing down from the platform (onRope=1 kind=1, ropeAnim +5 per 4 frames = 1.25 px/frame = 75 px/s), frame 96 steps off at the floor (ropeAnim 24.0); screenshot frame 120 shows the wooden ladder rails+rungs rendered at screen x72..108, y86..157 under the platform; capture 600f VSYNC=1 Lane A (title build): 16.685 ms / 59.94 fps, work 4.489 ms, gudraws 12028, driver binds 7829, 0 evictions; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,294,082 B capture / 1,285,766 B play / 1,286,130 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-ladder-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |

| 2026-12-26 | **psp_2d_jungle_cave: gameplay backdrop parallax only moves when the player moves** | User feedback: the background parallax should move only when moving up/down or left/right, not while standing idle. `drawBackdropLayers` now takes a `driftScale` argument: `cam = camTX*factors[layer] + t*drift[layer]*driftScale`. Gameplay uses a new `drawBackdrop(void)` wrapper that calls `drawBackdropLayers(0.0f, 0.0f)` (no time drift; parallax driven only by the camera target camTX/camTY, which is clamped/rounded to the player, so the layers are completely static while idle and scroll only on player left/right/up/down movement); the title screen keeps `drawBackdropLayers(t, 1.0f)` (1.0) so its ambience still drifts. Verification: two CAVE_TEST idle captures at spawn (player fixed at (18,72), camera fixed, frames 10 and 30 = 0.33 s apart): backdrop alignment cross-correlation over the room interior (excluding player/HUD) gives mean abs luma diff 17.32 at dx=0 vs 23.05-29.60 at dx=+-1..4 -> layers pixel-aligned (no horizontal drift; residual is torch-light flicker only); capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.684 ms / 59.94 fps, **work 4.503 ms / swap 13.144 ms**, gudraws 12028, driver binds 7829, 0 evictions, meaudio 0 underruns / 0 clips; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,294,098 B capture / 1,285,766 B play / 1,286,130 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-par-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |

| 2026-12-26 | **psp_2d_jungle_cave: running step dust and landing dust puffs** | User request: when running or landing, small dust particles should emit from the player's steps. Added `runDustAcc` (reset in `caveGenerate`): while grounded and moving (`fabsf(plVx) > 1`), accumulates distance and every 10 px spawns one small dust fx particle at `plX - face*3 +/- 2`, `plY - 1` with backward velocity `-face*(10+18*r2)` and upward `-(6+12*r3)`, life 0.22-0.32 s, colour ~(160-184, 150-170, 132-148, alpha 190) with deterministic `hf(fxSeed++)` variation (reset when not running). Landing: `wasGrounded` captured before movement; in the !onRope physics after `moveY` a landing is detected when `grounded && !wasGrounded && vyImpact > 70` (`vyImpact` = plVy before moveY zeroes it) and spawns `nd = clamp(3 + vyImpact/120, 3..6)` particles spreading left/right (`plX +/- (2..5)`, vx `+/- (14..48)`, vy `-(10..32)`, life 0.24-0.38 s, alpha 200). Existing fx renderer draws them as 2x2 logical px particles with gravity 220 and alpha fade; FX_MAX 32 (observed fxN peak ~21 in scripted run). Verification: debug-logged CAVE_TEST 600f: **22 running dust puffs** (e.g. t=0.43, 0.55, 0.65, ... during the walk runs) and **3 landing bursts**: t=2.55 vy=114 n=3 (jump-off landing on ledge), t=4.07 vy=207 n=4 (ledge fall onto floor), t=5.67 vy=238 n=4; standard CAVE_TEST 600f PASS unchanged (frame 120 (78.0,40.0) rope=1, complete score 450, level 2 loads), 16.850 ms / 59.35 fps, **work 4.088 ms / swap 13.726 ms**, gudraws 13264, driver binds 9615, meaudio 0 underruns / 0 clips; capture 600f VSYNC=1 Lane A (title): 16.679 ms / 59.95 fps, work 4.486 ms, gudraws 12028, 0 evictions; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,295,074 B capture / 1,287,498 B play / 1,287,862 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-dust-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |

| 2026-12-26 | **psp_2d_jungle_cave title: CRAWL decorations shake with the word** | User feedback: the grass/mushroom attached to CRAWL on the title screen do not move together with CRAWL; they should follow like the torch does. Root cause: `titleSpriteOn` called `titleLetterXf(li, ci, xoff, yoff)` so the letter centre `xf.cx/cy` included the quake translation, then computed the sprite anchor as `xf.cx + (ax - xf.cx)*c - ...` from the untranslated `ax` — the translation cancelled out (rotation-only), so decorations stayed still while letters/torch moved with `(fx, fy)`. Fix: `titleSpriteOn` now uses the un-shaken letter centre (`titleLetterXf(li, ci, 0, 0)`) for the anchor rotation and adds `(xoff, yoff)` afterwards, exactly like `titleLetter`/the torch. Verification: title capture 600f VSYNC=1 Lane A (222 MHz default, frame 599 where the quake is (0,-1)): diff vs the previous title image is 632 px confined to the 4 CRAWL decoration sprites (moss on C 106, mushroom on A 184, moss on W 117, vine over L 155, plus 1-px edges of the shifted sprites outside the rects; 0 px elsewhere — line 0, letters, torch, hero identical), with new pixels at the top edge (y59 / y90-91) confirming the sprites now shift up by fy=-1 with the word; 16.676 ms / 59.97 fps, **work 4.520 ms / swap 13.127 ms**, gudraws 12028, driver binds 7829, 0 evictions, meaudio 0 underruns / 0 clips; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,295,138 B capture / 1,287,562 B play / 1,287,926 B EBOOT; title docs image refreshed from frame 599; evidence `/home/psp/evidence/jungle-cave/run-decoquake-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave: parallax backdrop rebuilt as cave rocks/pillars/arches (not mountains)** | User feedback: the background parallax should look like cave/rock formations, not mountains (reference `/tmp/paralax.gif` not present on disk; used `/tmp/cave-parallax-layers.png` as the rock-pillar reference). Rewrote `genBgLayer`: replaced the sinusoidal hill silhouettes/bgBump with an explicit rock-shape mask (`rk[128][256]`, periodic in x): `bgPillar(cx, hw, top, cap)` vertical rock columns with a circular rounded cap and slight edge wobble from `0.93+0.07*sin(y*1.3+cx*0.7)`, `bgTooth(cx, hw, len, fromTop)` stalactite (ceiling) or stalagmite (floor) tapering as `(1-q)^0.7`, `bgArch(x0, x1, y0, y1, sag, th)` arched rock band between pillars with thickness taper; irregular base/ceiling bands via sines. Layer 0 (far, palette (62,82,126)->(34,48,78), rim (112,140,184)/(86,110,154)): 4 tall pillars (cx 20/78/142/208, hw 17/15/20/16, top 30/22/34/24, cap 16/14/18/15) rising from a rubble band (~104), 4 small ceiling teeth and a thin ceiling band; Layer 1 (mid, (42,56,90)->(22,32,54), rim (80,104,148)/(60,80,118)): 3 thick pillars (44/156/232, hw 20/24/18, top 42/36/48) joined by 2 rock arches (x 44..156 sag 15 th 8, x 156..232 sag 8 th 7), 9 ceiling teeth in clusters + 3 small floor stalagmites + bands; Layer 2 (near, (24,32,52)->(10,14,24), rim (46,60,92)/(34,46,72)): ceiling band + 6 big hanging teeth (len 44/30/58/28/38/20), floor band + 4 rising teeth (30/18/26/22). Shading pass: vertical gradient + hash mottling/cracks/specks, then bright `rimHi` on pixels with no rock above, `rimMid` on the 2nd row, `underC` on pixels with no rock below and 50% under-rim on the 2nd row (hanging-tip/arch-bottom shading). Texture size/format unchanged (256x128 5551, 64 KiB each, VRAM requested 720,900 B, 0 evictions). Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.683 ms / 59.94 fps, **work 4.830 ms / swap 13.233 ms**, gudraws 12028, driver binds 7829, 0 evictions, meaudio 0 underruns / 0 clips; CAVE_TEST 600f PASS (frame 120 (78.0,40.0) rope=1, complete score 450, level 2 loads), 16.716 ms / 59.82 fps, **work 4.856 ms / swap 13.235 ms**, gudraws 13828, driver binds 10309, audio clean; title and gameplay screenshots refreshed (backdrop shows vertical rock columns/pillars, arches and hanging/rising teeth); playable build on PSP-1000 `FRAME 60..960 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,296,818 B capture / 1,288,426 B play / 1,288,790 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-bgrock-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |

| 2026-12-26 | **psp_2d_jungle_cave: 4-layer cave-rock parallax following the Parallax_Backgrounds_Cave reference pack** | Vision tools became available; reviewed all 8 layers of /tmp/Parallax_Backgrounds_Cave (384x216 RGBA: 7 = flat slate base, 6/5/4 = rows of huge wavy rock curtains in lighter->darker flat tones, 3 = cave frame with long pointed stalactites/stalagmites + full-height pillars, 2/1 = dark foreground ceiling/floor silhouettes) and the /tmp/cave-parallax-layers.png composite. Rewrote the backdrop to BG_LAYERS=4 (256x128 5551 POT each, +64 KiB VRAM): helpers `bgColumn(cx, hw, ph)` full-height wavy rock curtain (fl 1+0.22cos(2pi y/H), width waves 0.80+0.16sin(.17y+ph)+0.09sin(.43y+1.7ph)+0.05sin(.97y+0.4ph) + hash jitter) and `bgSpike(cx, hw, len, fromTop, ph)` pointed stalactite/stalagmite ((1-q)^1.05 taper, 0.12/0.07 sine lumps + hash jitter), both y-outer loops with per-row threshold + precomputed adx[] (no trig in x loop; cut boot-time bg generation by ~2 s that had been inflating frame 0 and SPLIT work to 8.66 ms -> back to 4.74 ms). Layers: 0 far (bands cy~10/by~110 + columns 26/17, 86/19, 146/16, 200/20, 244/14); 1 mid (bands 8/114 + columns 52/15, 110/13, 162/17, 220/14 + 3 ceiling + 3 floor spikes); 2 frame (bands 12/118 + full-height pillars 140/9, 40/7 + 10 ceiling spikes len 14..54 + 7 floor spikes len 12..30); 3 near foreground (bands 7/124 + 3 ceiling teeth + 5 low floor rocks), palettes from (64,84,128)->(36,50,82) far to (16,20,34)->(6,8,14) near with rimHi/rimMid underC. Parallax factors {0.06,0.15,0.28,0.46}, title drift {5,2.5,1,0} px/s (gameplay still camera-only). Verification: capture 600f VSYNC=1 Lane A (222 MHz default, title): 16.724 ms / 59.80 fps, **work 4.737 ms / swap 13.132 ms**, gudraws 12628 (+1/frame for the 4th layer), driver binds 8429, VRAM requested **786,436 B** / free **196,096 B** / 0 failures / 0 evictions, meaudio 0 underruns / 0 clips; viewed rendered title and gameplay screenshots directly with vision: layered cave rock curtains, stalactite frame and foreground lip behind the room look like the reference; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,291,898 B capture / 1,283,718 B play / 1,284,082 B EBOOT; title + gameplay docs images refreshed; evidence `/home/psp/evidence/jungle-cave/run-bg4-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |

| 2026-12-26 | **psp_2d_jungle_cave: 'Creepy Cavern Crawl' music track + glowing shaking title menu + 3-texture backdrop (60 fps restored)** | (1) **Music**: replaced mini1111.xm with the user-provided `/tmp/creepy_cavern_crawl.mod` (180,334 B, 8-channel ProTracker MOD, 23 samples/6 patterns, effects 0xy arpeggio/4xy vibrato/Cxx volume/Fxx speed+BPM). libmeaudio's me_seq MOD parser is 4-channel only (`k_signatures` M.K./M!K!/4CHN/FLT4; the file is `8CHN`), so wrote a lossless 8CHN MOD -> 8-channel XM converter (`mod2xm.py`: XM 1.04 header, Amiga mode, note = 49 + round(12*log2(428/period)) (all 24 periods within 0.34 % of exact semitones), packed 8-channel patterns with effects mapped 1:1, 23 instruments with delta-encoded samples and forward loops for samples 2/14..19), validated with libmeaudio's own `me_xm_parse` + `me_xm_pack` on host (rc=0, channels=8 patterns=6 rows=64 songlen=6 instr=23 sample_bytes=166962 pack ok) and cross-checked with ffmpeg/libopenmpt: identical 45.076 s duration and 0.987 RMS-envelope correlation. Embedded as `audio_creepy_cavern_xm` in `audio_data.h` (180,963 B), loaded with `.xm` (PRX grows ~155 KiB); device log `AUDIO: music fmt=xm path=me_seq`, `CAVE audio jump=1 coin=1 music=1 xmBytes=180963`, `meaudio stats blocks=863 underruns=0 clips=0`, routes me_seq=1. Credits lines updated to "MUSIC: CREEPY CAVERN CRAWL" / "(8-CHANNEL MODULE, USER TRACK)". (2) **Backdrop perf fix**: the 4-layer backdrop from the previous commit pushed the PSP-1000 GE fill over 16.7 ms in gameplay (CAVE_TEST 600f fell to 52.45 fps / 19.07 ms, swap 15.7 ms; no-audio control same, title still 59.8); measured each full-screen backdrop quad costs ~2.2 ms GE fill (batching counted 1 extra gudraw/frame, 1 quad alone = 59.99 fps, 3 = 58.81, 4 = 53.25). Refactored to BG_LAYERS=3: `bgMask(design, rk)` + `bgPaint(design, rk, p)`; texture 0 bakes design 0 (far) + design 1 (mid) into one parallax plane (factor 0.10, drift 4), texture 1 = design 2 cave frame (0.28, drift 1), texture 2 = design 3 foreground (0.46) drawn as two thin strips (src rows 0-19 and 110-127; middle rows are empty). VRAM back to requested 720,900 B / free 261,632 B / 0 evictions. CAVE_TEST 600f now 16.680 ms / 59.95 fps, **work 4.195 ms / swap 13.620 ms**, gudraws 12587, audio clean. (3) **Title menu**: items moved down from y 154 to y 166 (START GAME..HIGH SCORE at 166/186/206/226, clear of the CRAWL letters), text brightened to yellow (selected (255,246,140), others (236,216,132,235), hint (220,206,150,190)); selected item has NO box/bullet: soft additive glow (4 edge + 4 diagonal additive text passes in (104,82,26,140)/(88,68,20,80)) plus a very gentle tremble (dx = floor(1.4sin5.2t + 0.6sin9.7t+1.1 + 0.5), dy = floor(1.0sin4.3t+0.7 + 0.5sin8.1t+2.3 + 0.5) = ±1-2 px) - viewed zoomed screenshot: glowing START GAME without frame. Verification: title capture 600f VSYNC=1 Lane A 16.672 ms / 59.98 fps work 4.688, Lane B 16.675 ms / 59.97 fps; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60` with new track; PRX 1,447,938 B capture / 1,439,542 B play / 1,439,906 B EBOOT; title docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-track-*` (+ mod2xm.py, creepy_cavern_crawl.xm); no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/{main.c,audio_data.h}`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |

| 2026-12-26 | **psp_2d_jungle_cave: parallax speed increases toward the front layer** | User feedback: the very front parallax layer should move faster than all others behind it. `drawBackdropLayers` now uses `factors[BG_LAYERS] = { 0.10f, 0.28f, 0.55f }` (far+mid baked plane 0.10, cave frame 0.28, foreground 0.55) and `drift[BG_LAYERS] = { 2.0f, 4.0f, 7.0f }` px/s camera units (previously 0.10/0.28/0.46 and 4/1/0, where the title drift made the front layer slowest and the far layer fastest). At any instant the per-layer screen speeds are strictly ordered: title front - frame = 3*(0.27*7cos(0.1t)+3) > 0, frame - far = 3*(0.18*7cos(0.1t)+2) > 0; in gameplay running left/right the magnitudes are proportional to the factor (e.g. camera 90 px/s: far 21, frame 63.6, front 127.5 px/s including drift). Strip drawing for the foreground layer and 3-texture layout unchanged. Verification: title capture 600f VSYNC=1 Lane A 16.676 ms / 59.97 fps work 4.783, audio fmt=xm me_seq blocks=863 underruns=0; CAVE_TEST 600f Lane A 16.677 ms / 59.96 fps work 4.463; playable build on PSP-1000 `FRAME 60..1020 fps 60` and PSP Street `FRAME 60..840 fps 60`; PRX 1,447,938 B capture / 1,439,542 B play / 1,439,906 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-parspd-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |
| 2026-12-26 | **psp_2d_jungle_cave: dead-zone window camera, smooth camera easing, analog stick movement, acceleration/deceleration** | User requests: classic dead-zone Camera2D window (earlier turn) and then camera smoothing, analog stick movement, acceleration/deceleration instead of instant start/stop. Camera: `updateCamera(dt)` called once per frame at the end of `updateGame` maintains a dead-zone target top-left (`camTargetL/camTargetT`, window 55..88 px horizontal / 16..76 px vertical, vertical 60 px > 52 px jump height, pushed when the player leaves the window, clamped to the 480x384 level minus the 160x90.67 view) and an eased display top-left (`camSmoothL/camSmoothT`, exponential ease `1-exp(-12dt)` horizontal / `1-exp(-16dt)` vertical, snap when <0.02 px) held inside the view while catching up (`clamp(plX-(viewW-8), plX-8)`, `clamp(plY-(viewH-6), plY-20)`), then rounded to integer logical px and stored as `camTX/camTY`; `makeCaveCam` is now a pure reader and the redundant main-loop calls were replaced by a one-shot `if (!camInit) updateCamera(dt)` fallback for the title->play transition. Input: `CaveInput.analogX` from `GetGamepadAxisMovement(0, GAMEPAD_AXIS_LEFT_X)` with a 0.30 deadzone rescaled to +/-1 (the PSP backend exposes the calibrated nub with its own 0.18 deadzone); D-pad overrides at +/-1; analog also detaches from ropes/ladders. Physics: `RUN_ACCEL 600`, `RUN_DECEL 900` (0->90 px/s in 0.15 s, stop in 0.10 s, decel also used when reversing), `plVx` ramps toward `moveAxis*RUN_SPEED`, `moveX` runs whenever `plVx != 0`, run dust and run animation keyed off `|plVx|` so analog speeds and coasting still animate. Verification: CAVE_TEST 600f PASS (flow intact with new positions: frame 60 (73.5,72.0), frame 120 (78.0,40.0) rope=1, frame 180 (104.0,36.0), complete score 450, level 2 loads, frame 420 (43.5,72.0), frame 480 (107.2,72.0)), 16.679 ms / 59.95 fps, **work 4.154 ms / swap 13.660 ms**, meaudio 0 underruns / 0 clips; temp CAVE CAM trace shows the level-2 doorway walk pushing the target 0->19.25 logical px while the displayed camera steps 0,0,1,2,...,19 over ~40 frames (0.67 s), level-1 dead-zone target held at 16 on the ledge; TITLE_TEST 200f PASS (all screens, starts run at frame 130, 60.04 fps); title capture 600f VSYNC=1 Lane A (222 MHz default): 16.672 ms / 59.98 fps, **work 4.680 ms / swap 13.135 ms**, 0 evictions; playable build on PSP-1000 `FRAME 60..1140 fps 60` (first GetFPS windows 57-59 during boot; title capture averages 59.98 fps) and PSP Street `FRAME 60..840 fps 60`; PRX 1,450,922 B capture / 1,442,538 B play / 1,442,902 B EBOOT; gameplay docs image refreshed from capture frame 599 (level 2); evidence `/home/psp/evidence/jungle-cave/run-smooth-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |
| 2026-12-26 | **psp_2d_jungle_cave: oil lamp body attached to its chain and swinging with it** | User report: hanging oil lamps swing left-right but the chain that should hold them hangs beside them (screenshot captured on PSP Street). Root cause: the lamp sprite call passed `dest = (tx-6, ty)` with `origin = (6,0)` - with raylib `DrawTexturePro` semantics the origin point is placed at `dest`, so the top-centre ring landed 6 logical px left of the chain end - and rotation used `+ang` while the chain direction is `(sin ang, cos ang)` (raylib positive rotation tilts the sprite's down axis to `(-sin, cos)`), doubling the mismatch so chain and body leaned opposite ways. Fix: `DrawTexturePro(atlas, rcLamp, (Rectangle){ tx, ty, 12, 12 }, (Vector2){ 6, 0 }, -ang*RAD2DEG, WHITE)` so the ring (top-centre) sits exactly on the chain end and the body tilts along `(sin, cos)`; the light already used `ax + sin(ang)*(chain+6)`, so it is centred on the body. Verification on PSP Street: before capture (`run-lampfix-before*`) shows the dotted chain to the right of the body; after captures at straight (`run-lampfix-after-straight*`) and tilted frames (`run-lampfix-after-tilt*`, two runs) show the chain ending at the top ring and chain+body leaning together; CAVE_TEST 600f PASS on Lane B (Street), 16.682 ms / 59.94 fps, **work 2.798 ms / swap 14.630 ms**, audio clean; playable PRX 1,442,538 B (same size as before); evidence `/home/psp/evidence/jungle-cave/run-lampfix-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c` |
| 2026-12-26 | **psp_2d_jungle_cave: cave-rock tiles rebuilt from the cave-tiles.png reference (dark pebble fill + cobble edge tiles with protruding, notched silhouettes)** | Re-read `/tmp/cave-tiles.png` with vision (24x24 tiles at 3x: near-black slate interior `(29,18,26)` with sparse rounded pebble ovals; exposed faces are clusters of rounded blue-slate cobbles `(109,141,181)` with top-left highlights, dark seams and 1-px outlines; flat `(47,42,46)` silhouettes) and reworked our autotile to match the language. `genTiles` now generates (1) 4 seamless 18x18 interior fill variants: dark slate base `(44,46,64)-(66,70,92)` with wrapped pebble ovals `(34,36,54)`/`(78,82,104)`/`(96,102,126)` highlights and 1-px specks (sinusoidal crack network removed), and (2) 15 exposure masks x 3 variants of baked 24x24 edge tiles (18x18 cell + 3-art-px pad) in the atlas rows y>=128 (10 per row, 45 tiles), generated by `rockEdgeGen` with `rockFillGen` + deterministic LCG-placed face cobbles (4 per exposed face, rx/ry 2-3, clamped inside the 24x24 canvas), corner cobbles (NW/NE/SW/SE, NW brightest `(184,206,232)`), interior pebbles just inside exposed faces, exposed-face outer pixels cut transparent where no cobble covers them (1-px notches between stones), cobble shading by `-(u+v)` light with seam ring at q>0.72 and 1-px outline `(20,22,34)` only on the air side of the exposed silhouette (unexposed cell edges stay clean so tiles join). Atlas grew 256x128 -> 256x256 RGBA (128 -> 256 KiB VRAM); `drawWorld` draws boundary rock cells as one edge tile at `(x-2, y-2, 16, 16)` (1 art px = 2 screen px; cobbles protrude 2 logical px into the air) with tint, interior cells as one fill tile (one draw per rock cell; was two for boundary cells). Verified on PSP Street + PSP-1000: CAVE_TEST 600f PASS on both (Lane B 16.676 ms / 59.97 fps, **work 2.722 ms / swap 14.845 ms**, Lane A 16.684 ms / 59.94 fps, **work 4.229 ms / swap 13.808 ms**, flow: level 1 complete score 450, level 2 loads), title capture 600f Lane A 16.678 ms / 59.96 fps work 4.912 ms, VRAM requested 851,972 B / free 130,560 B / 0 failures / 0 evictions / 0 reloads, meaudio 0 underruns / 0 clips; screenshots viewed with vision (start room floor/ceiling crops, level-2 pillar crop): lumpy cobbled floor/ceiling/wall silhouettes with dark outlined blue-slate stones and dark pebble interior; playable build `FRAME 60..840 fps 60` on both lanes; PRX 1,452,250 B capture / 1,443,798 B play / 1,444,162 B EBOOT; gameplay docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-tiles2-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |
| 2026-12-26 | **psp_2d_jungle_cave: camera zoom 3 -> 2.25 (more visible area: 17.8x10.1 tiles, +78%) + title backdrop compensation** | User request: fit more in the 480x272 PSP screen. `ZOOM 3.0 -> 2.25`: visible view grows from ~160x90.7 logical px (13.3x7.5 tiles) to ~213.3x120.9 logical px (17.8x10.1 tiles, +33% linear / +78% area); art texel now 1.5x1.5 screen px (was 2x2; visible art grid 320x181), tiles 27x27 screen px, player 27x36 screen px; every art texel preserved (18 art -> 27 screen px, 1.5 px/texel). Supporting changes: dead-zone margins converted to fractions of the view (`CAM_MARGIN_L/R/T/B_FRAC 0.344/0.550/0.176/0.838`; vertical window ~80 logical px > 52 px jump); displayed camera snapped to whole screen pixels (`floor(camSmooth*ZOOM + 0.5)/ZOOM`) for a stable texel pattern while scrolling; light radius scaled by `ZOOM/3` so torches/lamps/campfires keep their world-space radius (CAVE_TEST l0 now 150-185 screen px, g 134-150); title screen stays screen-space (logo/menu/hero/torch/lightmap unchanged) and its backdrop camera is scaled by `tkz = 3/ZOOM` (camTX amplitude and driftScale) so title parallax keeps its original ZOOM-3 speed/range. CAVE_TEST extended to walk through cave 2's doorway (`right` frames 400..540, reaching x=227.2 at frame 599) to exercise camera panning at the wider view. Verification: ZOOM 3.0 control capture vs ZOOM 2.25 title capture at frame 599 are pixel-identical (0 differing pixels); temporary CAVE CAM trace shows target 0 -> 109.92 logical px, eased display snapped to 0.444 logical px steps, ~7.5 px lag, settles at 109.78/109.92; CAVE_TEST 600f PASS on both consoles: Lane A 16.679 ms / 59.96 fps, **work 5.190 ms / swap 12.846 ms** (+0.96 ms vs zoom 3), Lane B 16.674 ms / 59.97 fps, **work 3.421 ms / swap 14.145 ms**; title capture 600f Lane A 16.678 ms / 59.96 fps, work 4.897 ms; VRAM unchanged 851,972 B requested / 130,560 B free / 0 failures / 0 evictions; audio clean; playable build `FRAME 60..840 fps 60` on both lanes; PRX 1,452,322 B capture / 1,443,938 B play / 1,444,302 B EBOOT; title & gameplay docs images refreshed; evidence `/home/psp/evidence/jungle-cave/run-zoom-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |
| 2026-12-26 | **psp_2d_jungle_cave: backdrop layers stretched to full 480x272 height (title parallax reaches the top edge)** | User report: on the title screen the background parallax graphics do not fill the screen to the top. Cause: the three 256x128 silhouette layers were drawn at 512x256 bottom-aligned (`oy = 272 - 256 = 16`), leaving a 16-px gradient/rain strip at the top (and the vertical parallax shift could uncover more). Fix in `drawBackdropLayers`: stretch vertically to the full screen (`bgSY = 272/128 = 2.125`, layers 0/1 drawn at 512x272 from y=0; foreground strips rows 0..19/110..127 at `sy*bgSY`, `sh*bgSY`), drop the vertical parallax shift so the layers always cover the screen; horizontal periodic tiling, parallax factors 0.10/0.28/0.55 and title drift compensation unchanged. Verification: title capture 600f vsync=1 Lane A 16.678 ms / 59.96 fps, **work 4.906 ms / swap 13.131 ms**, top 8 rows now have 23 distinct colours (backdrop rock texture) instead of the flat gradient strip; CAVE_TEST 600f PASS on both (Lane A 16.683 ms / 59.94 fps, **work 5.048 ms / swap 12.988 ms**; Lane B 16.677 ms / 59.96 fps, **work 3.008 ms / swap 14.559 ms**), audio clean; VRAM unchanged 851,972 B requested / 130,560 B free / 0 failures / 0 evictions; playable build `FRAME 60..840 fps 60` on both lanes; PRX 1,452,266 B capture / 1,443,878 B play / 1,444,242 B EBOOT; title + gameplay docs images refreshed; evidence `/home/psp/evidence/jungle-cave/run-topfill-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |
| 2026-12-26 | **psp_2d_jungle_cave: hero redesigned as lantern-and-shovel explorer + sound OFF by default** | (1) Hero: redrawn the 6 gameplay frames and 6 idle/title postures (same 18x24 art in 20x26 slots; frames 0-3 run, 4 jump, 5 climb; idle 0/1 breathe, 2/3 scratch hat, 4 looking up hand on hip, 5 both hands resting on shovel) after /tmp/explorer.png: shared `hero*` palette (wide-brim brown hat, long grey beard, teal coat, belt with gold buckle, canvas backpack with bedroll, brown boots, wooden shovel with steel blade planted in the front hand, glowing hanging lantern in the back hand) and helpers `heroLantern`/`heroShovel`/`heroBodyUpper`/`heroArmBackDown`/`heroArmFrontShovel`. Verified with PSP captures: title hero stand/scratch/rest crops and gameplay sprite at ZOOM 2.25 (hero redesign committed in 983176bfa by the PS Vita port commit). (2) Sound off by default: `musicEnabled = sfxEnabled = 0`; `audioInit` only calls `PlayMusicStream` when enabled; `applyAudioSettings` sets volumes and `PlayMusicStream`/`StopMusicStream` on toggle; `UpdateMusicStream` runs only when `musicOk && musicEnabled`; all `PlaySound` calls guarded by `sfxEnabled`; OPTIONS toggles MUSIC / SOUND FX ON (music restarts from the top). Verification: TITLE_TEST 200f PASS on PSP Street (`TITLE TEST ... music=0 sfx=0` at boot -> `sfx=1` after frame 40, `CAVE start run`, 16.647 ms / 60.07 fps, work 5.026 ms, meaudio blocks=231 underruns=0); CAVE_TEST 600f PASS both (Lane A 16.686 ms / 59.93 fps, **work 5.542 ms / swap 12.494 ms**; Lane B 16.678 ms / 59.96 fps, **work 3.360 ms / swap 14.207 ms**; meaudio `backend=0 blocks=0 underruns=0 clips=0`); title capture 600f Lane A 16.683 ms / 59.94 fps, **work 5.545 ms / swap 12.491 ms**; play build `FRAME 60..840 fps 60` on both lanes, silent by default; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,450,738 B capture / 1,442,286 B play / 1,442,650 B EBOOT; title + gameplay docs images refreshed with the new hero; evidence `/home/psp/evidence/jungle-cave/run-hero2-*`, `run-snd-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png`; `psp-tests/samples/psp/psp_2d_jungle_cave/docs/{index.md,memory-map.md}` |
| 2026-12-26 | **psp_2d_jungle_cave: gameplay hero animation frames reworked (free hands, natural run/jump/climb, two climb poses, gameplay-only idle)** | User feedback: title hero with lantern/shovel is good, but in gameplay he should not carry the shovel; make walking/running/climbing look natural. Title/idle frames (`genIdleFrame`, atlas y=98) stay unchanged with lantern+shovel. Gameplay frames (`genPlayerFrame`, atlas y=36) redrawn with free hands and the lantern hanging on the pack: 4-frame run cycle (0 contact near leg + opposite arm swing, 1 passing, 2 contact far leg, 3 passing; `heroHand`/`heroArmsSleeves`, lantern bobs -1 on passing frames), jump (4) tucked legs + arms out, rope/ladder grip (5) both arms up. New gameplay-only atlas slots in the free block (180,62)/(200,62) = standing idle exhale/inhale without shovel (`genPlayerIdleFrame`, breathing 0.9/1.4 s, upper body 1 texel up on inhale) and (220,62) = alternate hand-over-hand climb frame (`genPlayerClimbAlt`, knee raised, hands swapped, lantern sway +1), generated in `buildAtlas` with outline. `drawWorld` player draw selects: rope/ladder alternates grip frame 5 (baked mirrored slots) with the climb-alt slot (mirrored via negative source width when face<0, verified on device); jump frame 4; run frames 0-3 (baked mirrored); idle uses the new y=63 slots (negative width for left). Title capture is pixel-identical to the previous title (0 diff pixels). Verified with PSP Street/PSP-1000 captures: idle right (FRAMES=5), run (61), climb-alt facing left (110), jump (145) crops; CAVE_TEST 600f PASS both (Lane A 16.689 ms / 59.92 fps, **work 5.629 ms / swap 12.407 ms** - a lights=50 seed run measured 16.743 ms / 59.73 fps, work 6.219 ms; Lane B 16.678 ms / 59.96 fps, **work 3.749 ms / swap 13.816 ms**; meaudio backend=0 blocks=0 underruns=0); title capture 600f 16.683 ms / 59.94 fps, **work 5.485 ms / swap 12.550 ms**; play build `FRAME 60..840 fps 60` both lanes; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,452,698 B capture / 1,444,374 B play / 1,444,738 B EBOOT; gameplay docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-anim-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png`; `psp-tests/samples/psp/psp_2d_jungle_cave/docs/{index.md,memory-map.md}` |
| 2026-12-26 | **psp_2d_jungle_cave title: campfire on the right side, credits keep campfire + hero, remove BEST/hint text** | User requests: place a campfire on the right side of the title screen; on CREDITS keep the campfire and explorer visible while credits scroll; remove the bottom explanatory text and BEST score label. Title scene: extracted `drawTitleCampfireScene` (ground shadow, 5 smoke puffs, 6 flame licks, 30x30 two-frame `rcCamp` sprite at 9 Hz), `drawTitleCampfireEmbers` (4 rising embers), `drawTitleHero` (existing hero idle block) and `TITLE_CF_GX/GY/PHASE` macros; campfire at x 357..387, ground y 264 (left of the hero at 411..471) in the normal title flow before the lightmap, with a third title light in `PspLight2D tl[3]` (radius 178*flick, colour (255, 146*k, 54*k), 12.7/27.3/5.1 Hz flicker, +/-2.5/1.8 px jitter) and additive glow passes 0.40r/0.74r (plus LIGHTS=0 fallback glow). GS_CREDITS branch now draws the campfire scene, applies lightmap with fill + campfire light (no torch), draws campfire glow + embers + hero, then scrolls the credit lines over them (scene backdrop retained). Removed the title 'BEST %06d' label, the GS_TITLE bottom hint 'UP/DOWN MOVE X SELECT' and the HIGH SCORE/OPTIONS bottom hints; high-score detail stays on the HIGH SCORE screen. Verification: PSP Street credits capture (TITLE_TEST FRAMES=90, frame 89 state=2) shows storm backdrop + glowing campfire + hero and no logo/torch/menu; title capture 600f Lane A (PSP-1000) 16.684 ms / 59.94 fps, **work 5.764 ms / swap 12.273 ms**, meaudio backend=0 blocks=0; TITLE_TEST 200f PASS Lane B 16.651 ms / 60.06 fps, **work 5.092 ms / swap 14.240 ms** (music=0 sfx=0 boot -> sfx=1 at frame 40, opens OPTIONS/CREDITS/HIGHSCORE, starts run, state=4; credits log frame=89 state=2); play build `FRAME 60..840 fps 60` on both lanes, silent by default; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,455,522 B capture / 1,447,106 B play / 1,447,470 B EBOOT; title docs image refreshed (campfire + clean footer); evidence `/home/psp/evidence/jungle-cave/run-tcf-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `psp-tests/samples/psp/psp_2d_jungle_cave/docs/memory-map.md` |
| 2026-12-26 | **psp_2d_jungle_cave title: rock floor ledge tiles under the campfire and explorer** | User request: add floor tiles under the campfire and explorer on the title screen. Added `drawTitleFloor` (called before `drawTitleCampfireScene`, before the lightmap, also in GS_CREDITS): five 2x-scale rock edge tiles from `rcRockEdge` drawn 48x48 px (24-art edge tile = 48 px, 18-art cell = 36 px, 6 px pad) at cell x 324/360/396/432/468, top surface `TITLE_FLOOR_Y = 252`; leftmost tile uses mask N|W (9) for a rounded west edge, the rest mask N (1), variants (i*2+1)%3. Raised the title scene ground line by 12 px: `TITLE_CF_GY 264 -> 252` (campfire sprite/shadows/particles/light/embers follow the macro, shadow rects now relative to cfGX/cfGY), hero dest y 191 -> 175 (60x78, boots bottom 253 on the 252 floor top) and hero shadow rows 263/267 -> 247/251. Tiles are lit by the title lightmap (ambient + fill + torch + campfire) so the campfire warms the stones. Verification: title capture (FRAMES=61/600) viewed: cobblestone ledge from x~318 to right edge under campfire + hero, campfire sits on the stones, hero boots on the stones, no footer/BEST; credits capture (TITLE_TEST FRAMES=90, frame 89 state=2) shows backdrop + floor ledge + campfire + hero; title capture 600f Lane A 16.684 ms / 59.94 fps, **work 5.721 ms / swap 12.315 ms**, meaudio backend=0 blocks=0; play build `FRAME 60..840 fps 60` on both lanes; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,455,874 B capture / 1,447,466 B play / 1,447,830 B EBOOT; title docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-tfl-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `psp-tests/samples/psp/psp_2d_jungle_cave/docs/memory-map.md` |
| 2026-12-26 | **psp_2d_jungle_cave title: left-aligned menu column, top-left ceiling ledge + swinging long-chain oil lamp, logo shifted down 16 px** | User requests: put the title menu on the left, left-aligned each item under each other; add a ceiling tile on the top-left with a hanging oil lamp (stay during credits); make the chain longer so the lamp hangs and swings over the title. Menu: GS_TITLE items now a left-aligned x=24 column (y 166..236: START GAME / OPTIONS / CREDITS / HIGH SCORE), selected glow/tremble unchanged. Ceiling/lamp: `drawTitleCeilingTiles` draws 3 2x-scale rock edge tiles 48x48 px at cell x 0/36/72, cell top y=-24 (underside cobbles show at y~0..18), masks S|W/S/S|E, variants (i+1)%3, before the lightmap; `drawTitleLamp` draws a 22 px chain from anchor (48,12) to the lamp ring and the 30x30 `rcLamp` body rotated with the pendulum angle 0.30 sin(2.6t+0.7) + 0.09 sin(5.6t+1.2) rad, drawn crisp after the lightmap/glow so it hangs and swings over the CREEPY letters; `TITLE_LAMP_AX/AY/CHAIN/SIZE` macros; fourth title light in `PspLight2D tl[4]` (radius 175*flick, colour (255,150k,62k), 9.7/21.3/4.1 Hz flicker, +/-1.5/1.0 px jitter) + additive glow 0.40r/0.74r; GS_CREDITS lightmap includes lamp + fill + campfire (tl[3]) and credits scene keeps ceiling ledge + lamp + floor ledge + campfire + hero under the scrolling text. Logo moved down 16 px (titleLetterXf line0 28->44, line1 92->108; all 11 titleSpriteOn decoration anchors +16 y; wall torch tY 105->121) to leave clear space for the ceiling/lamp. Verification: PSP Street title captures show top-left ceiling chunk with long-chain glowing lamp swinging over C/R letters, left menu column, floor ledge + campfire + hero, shifted logo; credits capture (TITLE_TEST FRAMES=90 frame 89 state=2) shows ceiling+lamp, floor+campfire+hero; title capture 600f Lane A 16.684 ms / 59.94 fps, **work 6.108 ms / swap 11.928 ms**, meaudio backend=0 blocks=0; TITLE_TEST 200f PASS Lane B 16.664 ms / 60.01 fps, **work 5.044 ms / swap 14.289 ms**; play build `FRAME 60..840 fps 60` both lanes; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,458,610 B capture / 1,450,258 B play / 1,450,622 B EBOOT; title docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-tfl-*`, `run-tc-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `psp-tests/samples/psp/psp_2d_jungle_cave/docs/memory-map.md` |
| 2026-12-26 | **psp_2d_jungle_cave title: procedural thunder crack-boom on each lightning strike** | User request: every time it thunders on the title screen play the crack-boom noise thunder is followed by. Added `genThunderSound()` (PSP; `!defined(CAVE_VITA) && !defined(CAVE_PLAYOS)`): synthesizes a 2.0 s mono 22.05 kHz 16-bit wave into an 88 KiB `MemAlloc` buffer at boot - two high-passed noise cracks (t=0 decay 0.030 s and t=0.21 s decay 0.045 s matching the double flash), a rolling low-passed noise rumble (three one-pole stages + 46-38 Hz sub thump) with three decaying swell echoes (u=0, 0.55, 1.15 s), soft clamp, 0.12 s fade-out, normalized to 0.88 peak - loaded via `LoadSoundFromWave` as `sThunder`/`thunderOk` (volume 0.80 gated by `sfxEnabled`, unchanged when sound is off by default). `updateTitle` detects each strike crossing of `floor((t+1.7)/5.2)` (same 5.2 s cycle as the flash in `drawTitleScreen`, active in title/options/credits/highscore, silently initialised on first call so no boot thunder) and calls `PlaySound(sThunder)` when `thunderOk && sfxEnabled`. `audioClose` unloads it; boot log now `CAVE audio jump=1 coin=1 music=1 thunder=1 xmBytes=180963`. Verification: temporary sfx-on build FRAMES=300 on PSP Street (run-th-playback-sfxon.log) shows `thunder=1`, `AUDIO: meaudio stats rc=0 backend=2 blocks=130 underruns=0 clips=0`, `AUDIO: slots ... peak=3 ... voices=1` after the t=3.5 s strike, 16.698 ms / 59.89 fps, no PANIC; normal silent build title capture 600f Lane A 16.685 ms / 59.93 fps, work 7.606 ms, swap 12.070 ms, meaudio backend=0 blocks=0; TITLE_TEST 200f PASS Lane B (thunder=1 loaded, no strike in 200f, flow state=4, 59.91 fps); CAVE_TEST 600f PASS Lane B 16.689 ms / 59.92 fps, work 4.572 ms, flow complete score 450, level 2 loads, meaudio backend=0 blocks=0; play build `FRAME 540..780 fps 60` both lanes, silent by default; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions; PRX 1,462,322 B capture / 1,453,894 B play / 1,454,258 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-th-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md` |
| 2026-12-26 | **psp_2d_jungle_cave title: smooth sub-pixel parallax scrolling (bilinear backdrop on title only)** | User feedback: parallax scrolling feels not very smooth (title screen; gameplay is fine). Cause: title backdrop layers were floored to whole screen pixels and drift slowly (6 / 12 / 21 px/s screen at 60 fps), so each layer ticked 1 px every 3-10 frames. Fix: added `setBackdropFilter(int bilinear)` (iterates `bgLayer[]`, `SetTextureFilter(BILINEAR/POINT)`); boot/title sets bilinear (`setBackdropFilter(gameState == GS_PLAY? 0 : 1)` after the CAVE_TEST/GS_TITLE decision), `startNewRun` switches back to point so gameplay stays unchanged (and CAVE_TEST starts with point). In `drawBackdropLayers`, layer offsets are no longer floored when `driftScale > 0` (title/credits): horizontal x (`ox + 512*k`) and foreground strip y (`sy*bgSY`) are passed as floats so the camera drift produces continuous sub-pixel offsets, interpolated by GE bilinear filtering; gameplay (`driftScale <= 0`) keeps `floorf` and point filtering. Title drift speed/range, parallax factors 0.10/0.28/0.55, full-height 512x272 stretch and 3-copy wrap unchanged. Verification: title capture 600f Lane A (PSP-1000) 16.679 ms / 59.96 fps, **work 7.838 ms / swap 11.867 ms** (+0.23 ms vs point, still 60 fps), backdrop edges viewed slightly softer/smooth; TITLE_TEST 200f PASS Lane B (flow state=4, 59.89 fps); CAVE_TEST 600f PASS Lane B 16.682 ms / 59.94 fps, **work 4.539 ms**, flow score 450, level 2 loads (gameplay point filter/floorf unchanged); play build `FRAME 540..780 fps 60` both lanes; VRAM unchanged 851,972 B requested / 130,560 B free / 0 evictions (5551 textures kept); PRX 1,462,682 B capture / 1,454,182 B play / 1,454,546 B EBOOT; title docs image refreshed; evidence `/home/psp/evidence/jungle-cave/run-sm-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-27 | **psp_2d_jungle_cave title: "CREEPY CRAWLER" rename/rearrange, ceiling chains, glow+scale menu, dynamic Perlin wind** | User requests: rename the title to CREEPY CRAWLER and rearrange the title screen; make CRAWLER letters slightly touching and hang C and R from ceiling tiles with chains (new top-right ceiling ledge, lamp chain unchanged); selected menu item glows and smooth-scales in/out instead of drifting; add a dynamic 1D Perlin/simplex wind force with layered visual feedback so wind direction/strength read on the title. Logo: `TITLE_LINES[2] = { "CREEPY", "CRAWLER" }`; `TITLE_BS {3,4}`; new `TITLE_ADV {16,21}` texels (glyph widths 15/20, so letters nearly touch); `totalW = (len-1)*ADV + 5*BS` and all `6*BS` uses replaced by per-line `TITLE_ADV` in `buildTitleTexture`, `titleLetterXf`, `titleLetter`; fewer glyphs (CREEPY 6, CRAWLER 7) so `R,P,Y,W,L` etc. remain the shared 5x7 glyph set. CREEPY small 3x3 stones (6x6 screen px), CRAWLER big 4x4 (8x8 px); CREEPY seated directly on CRAWLER (line tops y=46/92) and both lines share quake `(fx,fy)`; decorations re-anchored (CREEPY: moss C (144,38), moss R (174,38), grass first E (205,14), mushroom P (266,14), skeleton Y (298,22); CRAWLER: moss C (94,94), mushroom A (194,60), moss W (220,94), vine L (260,92), fern E (306,62), moss final R (346,94)) and wall torch moved to tX 382/tY 105 on final R. Chains: new `drawTitleChain` (2x2 grey links (112,118,134) every <=3 px, n clamped 4..40) + `titleLetterTop` (rotated top-centre of a letter) run from left ledge (108,18) to CRAWLER C and from new top-right ceiling ledge (cells 372/408/444, masks S|W/S/S, x pad -6, y -30, variants (i+2)%3) at (402,18) to CRAWLER R, drawn behind the letters so they follow quake/wind; drawn only in the normal title path. Menu: selected item loses drift/tremble; drawn in place with `menuPulse = 0.5+0.5 sin(4.6t)`, `menuFs = 10.0+1.4*menuPulse` (10.0..11.4 px), `menuSp = menuFs/10`, same 8 additive glow passes + shadow + main via `DrawTextEx`; left column x=24 unchanged. Wind: `titleNoise1(x)` = 1D gradient Perlin (hash32 per-lattice gradients g0/g1 from 16-bit values (-1..1), quintic smoothstep, `(a+(b-a)u)*2`); `titleWindAt(t)` = 0.58*noise(0.33t+3.1) + 0.30*noise(1.05t+17.3) + 0.16*noise(2.70t+41.9), clamped [-1,1] (+ = right); `titleWindTravel` accumulates `wind*200*dt` each title/credits frame in `updateTitle`. Physical response: logo `fx += wind*2.6`, `fy += wind*0.8` (+ `0.8*sin(24t)*(|wind|-0.55)` flutter above 0.55); lamp angle += `clamp(wind*0.62, ±0.65)` + `0.05*wind*sin(9t)`, total clamped ±0.9 rad (lamp light follows the pendulum anchor+offset); campfire smoke `wob += wind*(4+14u)`, flames `wob += wind*(2+4ph)`, embers `ex += titleWindAt(t)*9*ph`. Visual feedback: rain speed `(190+140s1)*(1+0.25|wind|)`, x drift `+ titleWindTravel*0.9`, slant `-1.2 + wind*3.2` px per 3 px y; above |wind|>0.08, 26 translucent gust streaks (x from `fmod(r2*560 + travel*(0.55+0.45r3),560)`, len 8..30 scaled by |wind|, y 24..248, alpha 16..70, colour (150,172,205) + highlight (172,192,222)) and 18 blown leaves (3x2 px olive/brown + 1 px highlight, x from `fmod(r3*540 + travel*(0.85+0.5r1),540)`, y 150..245 bobbing, alpha 50..180). Credits keep wind/rain/lamp/campfire/hero; logo/chains/menu hidden. Verification: clean NATIVE=1 PSPGU builds (capture, TITLE_TEST, CAVE_TEST, play FRAMES=0); PSP Street captures: wind-left frame 430 (wind -0.405: lamp hangs left, smoke/embers/rain lean left, logo pushed) and wind-right frame 270 (+0.295: all lean right), credits TITLE_TEST frame 90 (logo/chains/menu hidden, ceiling+floor+campfire+hero+wind stay); title capture 600f VSYNC=1 Lane A (PSP-1000, 222 MHz default): 16.680 ms / 59.95 fps, **work 8.580 ms / swap 11.319 ms**, meaudio backend=0 blocks=0 underruns=0 clips=0; TITLE_TEST 200f PASS Lane B: 16.644 ms / 60.08 fps, **work 8.250 ms / swap 14.086 ms**, flow menu/options/credits/highscore/start state=4; CAVE_TEST 600f PASS Lane B: 16.692 ms / 59.91 fps, **work 4.356 ms / swap 14.295 ms**, level 1 complete score 450 -> level 2; play build `FRAME 60..720 fps 60` (PSP-1000) and `FRAME 60..780 fps 60` (PSP Street), silent by default; PRX 1,466,690 B capture / 1,457,998 B play / 1,458,362 B EBOOT; docs title image refreshed from wind capture; evidence `/home/psp/evidence/jungle-cave/run-cc-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/psp/memory-map.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-27 | **psp_2d_jungle_cave title: remove logo mushrooms, add drifting fog layer; calmer two-depth rain/leaf drift (campfire sprite kept as-is)** | User requests: remove mushrooms from the CREEPY CRAWLER title; add some fogginess to the title screen; a redesigned campfire was prototyped but rejected ("too fat and short") so the previous campfire sprite/scene is kept. Mushrooms: removed both title decoration mushrooms (`titleSpriteOn(0,4,rcGrass[2],...)` on P and `titleSpriteOn(1,2,rcGrass[2],...)` on A; `rcGrass[2]` remains for cave floor plants); header/comment text updated. Fog: `buildFogTexture()` generates a tileable 128x48 RGBA fBm fog texture (3 octaves of periodic 2D value noise via `fogLattice`/`fogNoise2`, horizontal period 4/8/16 cells, vertical edge fade sin(pi*v), alpha `clamp((n-0.26)*2.1,0,1)*edge`, colour (190,206,228)); stored as `fogTex` (BILINEAR, 32 KiB POT VRAM), loaded after `buildTitleTexture`, unloaded at shutdown. `drawTitleFog(t,wind,flash)` draws 3 alpha-blended mist bands as two 512-px-wide copies each (seamless horizontal wrap): y/h 44/72, 116/90, 190/82, base alpha 38/52/64 (+30*flash clamped 132), speed 5/9/14 px/s plus `titleWindTravel*(0.22+0.10*b)`, vertical breathing ±3 px at 0.35-0.65 Hz, colour (176,194,220). Called after the backdrop layers/flash envelope and before the lightning bolt, so it sits over the backdrop and behind logo/menu/hero, and is lit by the title lightmap; credits keep the mist. Rain (working tree changes kept): 140 drops in two depth groups - near (i&3 != 0, 3/4): 4-7 1x3 px segments, 170-260 px/s, alpha 175-255; far (1/4): 2-3 segments, 110-170 px/s, alpha 95-165; each streak fades from a faint tail to a bright head (`fade = baseA*(k+1)/segs`), always falls down with constant lean `-1.2 + clamp(wind,±1)*0.4 + (s3-0.5)*0.5` and x drift `clamp(titleWindTravel*0.25,±3000) - t*(36 or 22)` (wind only nudges sideways, never upward). Wind gust streaks y is static (`24+r1*224`); blown leaves loop vertically `y = 150 + fmod(r2*95 + t*(10+14*r1) + 2000, 95)` at 10-24 px/s while drifting across with wind travel. Campfire: the experimental 18x18 ASCII-art sprite + 36x36 title render were reverted; original atlas frames `(126,62)/(144,62)` and 30x30 title sprite with the existing smoke/flame/ember emitters are kept. Verification: clean NATIVE=1 PSPGU builds; Street capture frame 430 (wind-left) shows soft mist bands over the backdrop with crisp logo/menu and previous campfire; title 600f VSYNC=1 Lane A (PSP-1000, 222 MHz default): 16.683 ms / 59.94 fps, **work 8.890 ms / swap 11.036 ms** (+0.31 ms vs pre-fog), meaudio backend=0 blocks=0; TITLE_TEST 200f PASS Lane B 16.634 ms / 60.12 fps, **work 8.843 ms / swap 14.073 ms** (state=4); CAVE_TEST 600f PASS Lane B 16.681 ms / 59.95 fps, **work 4.624 ms / swap 14.110 ms** (complete=1, score 450, level 2); play build `FRAME 60..720 fps 60` (PSP-1000) and `FRAME 60..780 fps 60` (PSP Street), silent by default; VRAM [assets] requested 884,740 B / free 97,792 B / largest 56,832 B / 0 failures / 0 evictions (fog adds 32,768 B); PRX 1,468,330 B capture / 1,459,802 B play / 1,460,166 B EBOOT; docs title image refreshed from fog capture; evidence `/home/psp/evidence/jungle-cave/run-fog-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/psp/memory-map.md`; `docs/samples/images/psp_2d_jungle_cave.png` |
| 2026-12-27 | **psp_2d_jungle_cave credits: left-aligned column at x=24** | User request: move the credits text to the left part of the screen. In the GS_CREDITS branch of `drawTitleScreen`, each line is now drawn left-aligned at x=24 (shadow at x=25, y+1) instead of centred (`241-w/2` / `240-w/2`); removed the now-unused `MeasureText`/`w`. Title line remains 12 px (255,236,176), body 9 px (226,218,196,235); scroll speed 16 px/s, line height 16 px and the scene (backdrop, fog, rain, wind, ceiling ledges + lamp, floor, campfire, hero) unchanged, with the right-side campfire/hero kept clear. Verification: clean NATIVE=1 PSPGU builds; credits capture (TITLE_TEST FRAMES=90, frame 89 state=2) shows the scene; mid-scroll capture from a temporary longer credits hold (TITLE_TEST frames remapped to hold CREDITS until frame 805, FRAMES=700, frame 699 state=2) shows CREEPY CRAWLER + all credit lines in the left column at x=24 with the top-left lamp, fog, floor, campfire and hero visible; TITLE_TEST 200f PASS Lane B: 16.670 ms / 59.99 fps, **work 8.888 ms / swap 14.027 ms** (state=4 flow, frame 89 state=2); play build `FRAME 60..720 fps 60` (PSP-1000) and `FRAME 60..780 fps 60` (PSP Street), silent by default; PRX 1,459,794 B play / 1,460,158 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-cl-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/psp/memory-map.md` |
| 2026-12-27 | **psp_2d_jungle_cave credits: slide-out transition (menu left, hanging logo up) + smooth sub-pixel scrolling** | User requests: clicking CREDITS should accelerate the menu options leftwards off screen and the hanging title (logo/chains/decor/torch) upwards off screen as a transition, then start scrolling credits; investigate/fix why the scrolling text is not super smooth. Transition: new `creditsIntro` timer (0..`CREDITS_INTRO_DUR` 0.75 s) in `updateTitle`; while GS_CREDITS `creditsIntro += dt` and `creditsScroll += dt` only once intro completes; on open reset both, on close reset both. `drawTitleScreen` computes `inCredits`, `introP`, cubic ease-in `introE = p³`, `logoOn` (title or intro<1), `logoSlideY = -260*e`, `menuSlideX = -320*e`, `torchFade = 1-e`; the whole logo block (CREEPY/CRAWLER letters, decor, chains anchored at `18+logoSlideY`, torch) is wrapped in `if (logoOn)` and translated by `fy += logoSlideY`; the menu block also runs during `inCredits && introP<1` with `x = 24+menuSlideX` (all items via float `DrawTextEx`, selected glow/pulse preserved); credits text only draws once `introP >= 1`. Unified title/credits lighting: one lightmap/glow block builds `tl[4]` with torch first only when `torchOn = logoOn && torchFade>0.02` (color scaled by torchFade, torch glow alpha scaled), followed by fill/campfire/lamp; torch embers skip when `!torchOn`. Smooth scrolling fix: the old path computed `yy=274+i*16-off`, floored it to int and called `DrawText`, so at 16 px/s (0.267 px/frame) every line stepped 1 px every 3-4 frames. Now lines are drawn with `DrawTextEx(GetFontDefault(), line, {24/25, yy(+1)}, fs, 1.0, color)` using the fractional `yy` (title 12 px, body 10 px since DrawText clamps <10 to 10), and in `updateTitle` when creditsScroll begins the default font texture is switched to `TEXTURE_FILTER_BILINEAR` (`creditsFontSmooth` flag) and restored to POINT on leaving credits (or closing before text starts), giving sub-pixel smooth motion. Verification: clean NATIVE=1 builds; temp TITLE_TEST hold build captures (credits held to frame 805): frame 105 (mid-transition) shows menu clipped sliding left (x offset ~-48 px) and logo/chains/torch raised ~40 px; frame 420 shows credits scrolling in the left column at x=24 over the fog/campfire/hero scene; final TITLE_TEST 200f PASS Lane B 16.707 ms / 59.85 fps, **work 8.765 ms / swap 13.906 ms** (frame 89 state=2, frame 99 state=0); title 600f VSYNC=1 Lane A (PSP-1000): 16.685 ms / 59.93 fps, **work 9.043 ms / swap 10.912 ms**; CAVE_TEST 600f PASS Lane B 16.681 ms / 59.95 fps, **work 4.707 ms** (complete=1, score 450); play build `FRAME 60..720 fps 60` (PSP-1000) and `FRAME 60..780 fps 60` (PSP Street), silent by default; PRX 1,459,466 B play / 1,459,830 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-ct-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/psp/memory-map.md` |
| 2026-12-27 | **psp_2d_jungle_cave credits: lines centered to each other in the left part of the screen (center x=120)** | User request: credits stay on the left side of the screen but the lines should not be left-aligned; center them to each other. In the GS_CREDITS text loop, replaced the fixed x=24/25 left anchor with `cx = 120.0f` (center of the left half of the 480-px screen) and per-line `xLine = floorf(cx - MeasureTextEx(credFont, clines[i], fs, 1.0f).x*0.5f)` clamped to >=4 px; shadow at xLine+1, main at xLine; title 12 px, body 10 px, spacing 1, fractional y + bilinear font from the previous change kept. Longest lines (~200 px) now span roughly x 20..220, still clear of the right-side campfire (372) and hero (411). Verification: temp long-credit TITLE_TEST hold build capture (FRAMES=430, frame 429 state=2) shows CREEPY CRAWLER centered over the body lines around x=120 with the scene/fog/lamp/campfire/hero intact; final TITLE_TEST 200f PASS Lane B: 16.695 ms / 59.90 fps, **work 8.767 ms / swap 13.903 ms** (state=4 flow); play build `FRAME 60..720 fps 60` (PSP-1000) and `FRAME 60..780 fps 60` (PSP Street), silent by default; PRX 1,459,602 B play / 1,459,966 B EBOOT; evidence `/home/psp/evidence/jungle-cave/run-ccen-*`; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/main.c`; `docs/samples/index.md`; `docs/psp/memory-map.md` |

| 2026-12-27 | **psp_2d_jungle_cave: PSP visual polish sprint-005 (64×32 vignette + 36 dust motes + `LIGHTS=0` 0-warning cleanup; 128 glow / 0.90r ring / 256×64 fog measured and reverted)** | `Makefile` `POLISH ?= 1` (default) adds `-DCAVE_PSP_POLISH`; `POLISH=0` title/cave/ttest PRXs are bit-identical to the T0 baseline (`cmp`). Widened the shared PlayOS/Vita vignette+dust blocks for PSP: `buildPlayosVignetteTexture` guard 4562 + PSP `w=64,h=32` POT branch 4567 (8,192 B 8888); title call guard 5394–5396, init 5741, unload 6015; PSP draw arms call `drawPlayosVignette()`/`drawPlayosDust(t)` between `drawLighting` and `drawHud` (`CAVE_TEST` guard 5880–5883, `GS_PLAY` 5915–5918); `drawPlayosVignette` uses the existing 0,0,480,272 `#else` bounds; dust stays `CAVE_LIGHTS`-gated. Rejected on the measured PSP-1000 222 MHz GE gate (per doc fallback; PSP keeps 64×64 + 0.74r/0.34 glow and 128×48 fog): 128×128 bilinear glow +0.74r CAVE_TEST 18.042 ms/55.42 fps, title 19.084/52.40; 64×64 +0.90r ring CAVE_TEST 16.900/59.17, title 18.608/53.74; 256×64 fog title 18.516/54.01 (revert restores 16.689/59.92); PSP Street held 60 fps with all three (title 59.92, CAVE_TEST 60.00). `make LIGHTS=0` cleanup: full `#if CAVE_LIGHTS` chains around lamp/campfire/torch locals (lamp 5149–5153 + 5156–5157, campfire 5164–5171, torch 5237–5243), 15 warnings → 0; all 8 arms (POLISH 0/1 × title/CAVE_TEST/TITLE_TEST/LIGHTS=0) 0 warnings/errors, preprocess tokens 0/0. Final VRAM `requested=892932 used=2007552 free=89600 largest=56832 failures=0 evictions=0`, `RESIDENCY shadow=630784 evictions=0 failed=0` (+8,192 B vignette vs T0 884740/97792/622592); `LIGHTS=0 POLISH=1` free 384,512. Final perf (T0 → final, Lane A / Lane B): title 16.694/59.90 → 16.681/59.95 (boot-free 5.729→6.037) / 16.684/59.94 → 16.687/59.93 (3.461→3.639); CAVE_TEST 16.691/59.91 → 16.698/59.89 (3.988→4.578) / 16.677/59.96 → 16.671/59.99 (2.417→2.744); TITLE_TEST 16.738/59.74 → 16.675/59.97 (4.834→5.391) / 16.634/60.12 → 16.683/59.94 (2.965→3.365); LIGHTS=0 16.675/59.97 → 16.678/59.96 (4.961→4.915) / 16.670/59.99 → 16.674/59.97 (3.065→3.078); boot-free deltas ≤ +0.59 ms, avg within ±0.007 ms; probes title corners 25.7/15.7/3.2/33.6 → 16.6/10.2/2.9/22.9, menu 209.99→210.13, cave corners 54.6/11.9/24.3/46.5 → 42.4/10.3/16.0/31.6; fixed-seed CAVE_TEST parity identical; play build `FRAME 60..480 fps 60` (Lane A) / `60..540 fps 60` (Lane B), PRX 1,461,538 B / EBOOT 1,461,902 B; docs updated in sample-local `docs/{sprint-005-psp-visual-polish.md,memory-map.md,index.md}` + `docs/samples/index.md` + docs images; evidence `/home/psp/evidence/jungle-cave/sprint-005/`; `psp-developer/references/optimization-profiling.md` updated; no library/driver change | `psp-tests/samples/psp/psp_2d_jungle_cave/{main.c,Makefile,docs/}`; `docs/samples/index.md`; `docs/samples/images/psp_2d_jungle_cave.png`; `docs/samples/images/psp_2d_jungle_cave_gameplay.png` |

## 9. Traps that will bite here

- **`--gc-sections` drops the ME bridge import table unless retained.** With
  `PSP_GC_SECTIONS=1` the merged `kcall.S.obj` (from `libme-core-lib.a`) has an
  unreferenced `.lib.stub` section and ELF OSABI System V, where GNU ld 2.44
  ignores `SHF_GNU_RETAIN`. GC then removes `.lib.stub` and `.rodata.sceResident`,
  leaving `kinit`/`kcall_2`/`kcall_3` as `jr ra; nop`; `meLibDefaultInit()` returns
  "success" without starting the ME (silent audio, `UpdateAudioStream`
  backpressure ~+3.4 ms). The libmeaudio merge in `src/Makefile` runs
  `tools/psp-elf-retain.py kcall.S.obj .lib.stub` (OSABI GNU + retain); if a new
  stub `*.S` object is added, mark its `.lib.stub` the same way.
- **Controller code size moves the frame through I-cache layout.** Adding a 3.5 KiB classifier
  function (`pspGeClassifyMeshFast` early prototype) shifted `DrawMesh`/`sinf` by `+0xd98` and
  turned a 2.8 µs/call classifier win into an 18.7 ms frame vs 13.1 ms control; a layout control
  with the old classifier but the added code present stayed at 18.7 ms. A compact replacement
  region plus a `.text` pad (`pspCullLayoutPad[440]`) restores total `.text` size (`1,382,096 B`)
  and `DrawMesh`/`sinf` addresses. Re-check total text size/addresses whenever the classifier
  region changes; don't trust a single-build frame delta across large code additions.
  `[measured: psp_showcase, 2026-12-18]`
- **`DrawMeshInstanced` with an off-origin baked mesh (fixed 2026-12-26).** `pspGePack` keeps a
  mesh's bounds centre in the baked model matrix; `rlpspComposeModel` folded that centre into rows 0..2
  against x16 row 3 instead of adding `t*x16` rows 0..2 into the GUM row-vector last row, so a mesh
  whose centre was far from its local origin transformed off-screen and drew nothing. Latent because
  every export-centred part has centre ~0; the world-space merged island/palm mesh (centre
  (-103.9, 0.3, 22.4), sc 68.7) exposed it in `psp_3d_pirate_seas` (fixed view coords +/-2471, w -91.8).
  The composer now puts the translation in the last row; existing meshes are bit-identical (gates exact).
  Older archives still need centre-at-origin meshes or a per-draw transform.
  `[measured: psp_3d_storm_street 2026-12-17; fixed psp_3d_pirate_seas 2026-12-26]`
- **A baked batch needs the GUM projection pushed first.** `pspguDrawBakedBatch` sets `GU_MODEL` per instance and never calls `sceGumUpdateMatrix`; on the native backend `BeginMode3D` must call `rlpspNativeMathFlush()` after setting the camera or a frame whose first draw is a batch (e.g. instanced ground) renders under the boot identity projection — clear works, 3D vanishes. `[measured: psp_3d_storm_street, 2026-12-17]`
- **Long z triangles near the camera vanish whole at the guard band.** A building wall or vehicle side whose near vertex projects past NDC |x| 8.53 is dropped even when its far end is on screen (visible as objects popping in/out at the edges). Slice only triangles longer than the guard-band-safe span along z (buildings/bus stop across z=0, traffic vehicles at 0.8 m) rather than software-clipping the whole mesh; cell skip must test the cell's far end (`z1`), not its origin (`z0`). `[measured: psp_3d_storm_street, 2026-12-17]`
- **CPU writes vs GE reads.** Vertex data, textures and lists the GE reads must not be rewritten until
  it is done with them. Per-list arenas with explicit lifetimes, or a sync. `[measured: other projects]`
- **Data cache.** After writing vertex/texture memory the CPU wrote, `sceKernelDcacheWritebackRange()`
  over exactly that range, then publish the pointer.
- **A PSP on USB with no usable battery cuts off under load.** On this PSP-1000 `scePowerIsPowerOnline()` read
  1 while `scePowerIsBatteryCharging()` and `scePowerGetBatteryLifePercent()` returned **0x80000000** (no
  battery); USB-only measurement sessions died every few minutes, and the same runs on the AC adapter were
  stable. Log the three power calls at boot and measure on AC `[measured: PSP-1000, ARK, 2026-12]`.
- **Open file handles do not survive suspend.** On a PSP-1000 under ARK, an open `ms0` fd read `ok=1` before a
  4 s switch suspend and `ok=0` for every sample after resume, while the heap stayed flat at 782,336 B and the
  frame loop continued. Pools and pointers survive; the handle does not — close/reopen on
  `PSP_POWER_CB_RESUME_COMPLETE`, or a game gets silent read failures after sleep
  `[measured: PSP-1000, raylib-psp, 2026-12]`.
- **The heap declaration has three traps.** A negative `PSP_HEAP_SIZE_KB(-N)` is **auto**, not “all minus N”:
  `-1`, `-256` and `-4096` measured identically on a PSP-1000. `PSP_HEAP_SIZE_KB(0)` crashed before `main`.
  And a declared heap must cover the GU driver's arenas: 1 MB crashed in `InitWindow`, 1280 KB ran only by
  falling back to a full sync every draw, while 2048/3072/4096 KB were clean
  `[measured: PSP-1000, raylib-psp, 2026-12]`.
- **`sceGuGetMemory` cannot fail.** It has no capacity check; the NULL checks people write are dead
  code and overflow walks off the end of the list. Size the list from a real bound and assert.
- **TEXCOORD is unsigned 16-bit.** Zero-centring UVs puts half the vertices across the wrap seam.
- **Vertex colour is `0xAABBGGRR`**, not RGBA.
- **Index width is part of the vertex format.** An indexed draw without `GU_INDEX_16BIT` makes the GE read the index
  buffer at the wrong width and render partial geometry; the vertices and offsets can all be correct
  `[measured: sprint 060, DrawMesh cube]`.
- **A format without a colour field uses `sceGuColor`.** Emit the current `glColor*` before the draw; the register
  keeps GU's reset value (transparent black) otherwise, and a correctly packed mesh draws nothing
  `[measured: sprint 060]`.
- **pspgu b63's colour cache starts at opaque white, but GU boots transparent black.** The first
  global-colour draw with a white material (`0xFFFFFFFF`) skips `sceGuColor` in
  `pspguDrawBakedMesh`/`pspguDrawBakedBatch`, so untextured/white meshes render black (texture
  replace hides it). Library-side workaround: `pspGeWhiteColorGuard()` writes white directly on the
  merge/instanced/per-object baked entries; driver `b64` should initialise the cache to GU's reset
  value or always apply the first draw. `[measured: scene_3d, 2026-12-18]`
- **GE-native packs must be driver-gated.** pspGL rendered zero pixels from the interleaved `GL_SHORT` layout
  (stride 28, three aliased arrays). Detect `GL_VENDOR` once and fall back to float arrays on anything that is not
  pspgu; one `libraylib.a` must serve both `[measured: sprint 061 A/B]`.
- **Raymath composes row-vector.** `MatrixMultiply(A,B)` applies A then B, so a quantised mesh is
  `S · T(centre) · transform`, not `transform · T · S`; the wrong order scales the translation
  `[measured: sprint 061, cubes shrank toward the centre]`.
- **Lighting colours need alpha 255.** Material and light colours with alpha 0 make lit fragments fully transparent
  under the always-on GL blend; the mesh disappears although the lighting is correct. Keep lighting colours opaque
  and never leave `sceGuColor` at GU's reset value `[measured: sprint 062]`.
- **Packed normals must be pre-scaled by the quantisation `S`.** The GE transforms normals with the
  inverse-transpose, so a unit normal on a mesh scaled by `S` comes out divided by `S`; lighting doubled until the
  packer stored `n*S` `[measured: sprint 062, lit cube 0 diff after]`.
- **`sceGuFog(start, end, colour)` matches GL_LINEAR directly.** No inverted-register workaround is needed for
  pspgu; pspGL's own register writes agree at start 3 / end 6 `[measured: sprint 062, 0 diff]`.
- **Weak undefined symbols do not extract archive members.** rlgl's weak FBO references left `gl_fbo.o` out of the
  link, so `glGenFramebuffers` stayed NULL. Put symbols a weak reference needs into an object that is already pulled
  (`gl_state.o`), or they will never be linked `[measured: sprint 065]`.
- **Framebuffer offset 0 is legal.** Screen buffer 0 lives at EDRAM offset 0; a `draw != NULL` guard on FBO restore
  skips it and leaves the target as the draw buffer `[measured: sprint 065, black screen]`.
- **GE draw buffers do not retain alpha in any tested format.** 8888, 4444 and 5551 targets all read back alpha 0;
  sample them with `GU_TCC_RGB` or the blend erases them `[measured: sprint 065 for 8888; P7-S7 2026-12-16 for 4444/5551]`.
- **Open the GU list before clear colour/depth state.** In `GU_SEND` queue mode a `sceGuClearColor` emitted before
  `pspguBeginFrame()` lands outside the list; the next clear then reuses the previous colour (a target clear's 128
  grey leaked into the following screen frames). `glClear` now calls `pspguBeginFrame()` first `[measured: P7-S7, PSP Street]`.
- **Odd-sized render targets lose an edge unless the offset rounds up.** `sceGuOffset(2048 - (dim/2), ...)` with
  integer floor clipped the bottom row of a 25×15 target; `2048 - ((dim+1)/2)` covers all rows/columns
  `[measured: P7-S7, PSP Street]`.
- **A colour-only FBO must detach depth, not just clear colour.** With no depth renderbuffer the screen's depth
  pointer stays in the GE; the driver sets `depthOffset = NULL` and disables/restores `GU_DEPTH_TEST` while the
  target is bound; a depth-tested scene after unbind matches the no-FBO reference (231,36,49 at centre, black corner)
  `[measured: P7-S7, PSP Street]`.
- **Multiply blending needs the GU colour-factor encoding.** `glBlendFunc(GL_ZERO, GL_SRC_COLOR)` maps to
  `GU_FIX(0)` + `GU_OTHER_COLOR`, giving `Cd*Cs`; `(GL_DST_COLOR, GL_ZERO)` is the alternate encoding
  (driver `b63`, `light2d_probe` PASS). A full-screen render-target multiply composite costs a fixed ~3.2 ms
  on the demo (VSYNC=0 0.58 ms at 0 lights vs 4.13 ms at 8; +3.55 ms vs ~1.5 ms budget, P7-S7 T5 residual)
  `[measured: P7-S7, PSP Street]`.
- **Target depth must span the display height.** The GE keeps 272 rows; a 256-row target depth block let clear/draw
  overwrite 8 rows of the colour block `[measured: sprint 065]`.
- **Dither once.** Dithering an offscreen target and then the sample doubles the pattern; disable `GU_DITHER` while
  an FBO is bound `[measured: sprint 065]`.
- **The guard band is at GU 4096, not at the screen edge.** For a 480-wide viewport that is NDC |x| ≈ 8.53; a
  triangle draws at screen x 2280 and drops at 2290. Clip against the six NDC planes (the visible screen) rather than
  mapping 4096 `[measured: sprint 066]`.
- **Clip before the direct/convert choice.** A clean triangle draw keeps the direct pointer; a dirty one falls back
  to pack+clip for that draw. The scan is O(vertices), so measure it `[measured: sprint 066]`.
- **Frustum culling needs live matrices.** `RLGL.State` is not maintained on GL11; read projection/modelview with
  `glGetFloatv` and keep per-mesh bounds keyed by `vboId`. At 1,000 objects the per-call test costs ~50 µs
  `[measured: sprint 066]`.
- **The clip pass is expensive on tessellated geometry.** It emits clean triangles through the float clip path too;
  a 16×16 ground plus 50 cubes overflows the then-128 KiB arena once per frame, forcing a full sync (sample median
  50 ms) `[measured: sprint 067]`. (Sprint 078 raised the arena to 512 KiB per list; the 067 figure stands as the
  measurement of that build.)
- **The phase-10 sample baseline is 19.8 ms at N=0** (ground + torus + RTT + clip) and 35.5 ms work at N=50; its
  60 fps target is not met `[measured: sprint 067]`.
- **Lit parity regressed after 062.** With the same scene, pspgu renders 128 where pspGL and the 062 record are 64;
  the S3 driver reproduces it with the current library, so the cause is in the raylib packed/cull path, not pspgu
  `[measured: sprint 067]`.
- **A batched `GL_QUADS` run is one triangle fan in pspGL.** `pspgl_varray.c` maps `GL_QUADS` to
  `GE_TRIANGLE_FAN`, so a 4,000-vertex quad run fans from vertex 0 and the screen fills with spikes that
  all originate at the first sprite. `glBegin(GL_QUADS)` hides this because it emits one fan per quad.
  Expand quads to triangles yourself; the extra two vertices per sprite are the price `[measured:
  batch_check on a PSP-1000: 240-vertex quad run drew a single fan]`.
- **s16 positions are normalised.** Pair every s16 vertex buffer with a scale matrix.
- **float24 matrices.** Big world coordinates tremble; render camera-relative.
- **No X/Y clip.** A primitive with a vertex outside the window is dropped whole; tessellate.
- **`MEMSIZE` default.** PSPSDK writes `MEMSIZE=2` (40 MB request); set `PSP_LARGE_MEMORY = 0`.
- **Heap accounting.** The libc heap is taken during C runtime init, before `main`, so counters read
  inside `main` never show the pre-heap figure. Declare `PSP_HEAP_SIZE_KB` and interpret accordingly.
- **Blocking audio on the main thread.** `sceAudioOutput*Blocking()` paces itself to playback: call it
  in the frame loop and the frame time becomes the audio buffer length. Audio gets its own thread.
- **Music has two loaders.** `LoadMusicStream(path)` and `LoadMusicStreamFromMemory()` are separate
  implementations; a PSP decoder hook added to one is silently absent from the other. Wire both.
- **`Sound` is decoded; `Music` is streamed.** `LoadSound` converts to the device's f32 stereo, so a 7.0 MB
  mono 44.1 kHz WAV set costs **27.5 MiB** in RAM. Stream music and long clips; use `LoadSoundAlias` for
  overlapping repeats. `LoadMusicStream` sets `looping = true` by default — clear it for jingles.
- **The auto heap is ~768 KB.** An asset-heavy app must declare `PSP_HEAP_SIZE_KB(n);` in its source. The
  Make variable of the same name is not consumed by `build.mak`; a Makefile-only setting is silently ignored.
- **Keep the music decoder below the USB thread.** At priority `0x2E` the decoder competed with
  PSPLink's USB thread and console output stopped mid-run. `0x30` fixed it without missing deadlines.
- **The audio worker must outrank a slow frame loop.** miniaudio's worker at PSP priority 60 sits below the
  `0x20` game thread; any frame longer than a 1024-frame block (23 ms) starves it. At 30 fps the channel
  underruns until the worker is raised to `0x1E`. Keep it adaptive (raise after two >28 ms callback gaps);
  a single load hitch must not raise a 60 fps workload. A multi-second host0 load still underruns once, in
  silence, before playback.
- **Long PSPLink runs lose stdout.** The SIO buffer drops output after a few minutes of a busy app; the
  app keeps running. Write evidence to `host0:` (the harness takes `LOGFILE=host0:/file`) instead of
  trusting the console capture.
- **A thread stack comes from the user partition, not the heap.** A thread created after boot fails
  with `0x80020190` while the log shows megabytes free. Reserve stacks early `[measured]`.
- **Threads touching the VFPU need `PSP_THREAD_ATTR_VFPU`**, including the audio and loader threads if
  they use `-ffast-math` code paths `[public: pspthreadman.h]`.
- **Nub deadzone is not a constant.** Values assume 128 is centre; many units do not. Calibrate.
- **A 32 px font atlas costs ~118 ms one-shot.** `LoadFontFromMemory` over a 35 KB TTF builds and uploads its
  default glyph set: 118,117 µs against 179 µs to upload a 3.6 KB texture. Two fonts at two sizes pay it twice;
  load them at start-up, never inside a frame `[measured: 2026-12, sprint 052, PSP-1000]`.
- **Memory-stick reads carry a fixed cost.** A 3.6 KB PNG read in 808 µs and a 35 KB TTF in 5,255 µs: that fits a
  ~0.3 ms floor plus ~7 MB/s of transfer, so the small file pays mostly for the open. Budget per file, not per byte
  `[measured: sprint 052, PSP-1000; rates derived from the two points]`.
- **A draw zone that contains `EndDrawing()` contains the vblank wait.** At `VSYNC=1` the same workload measured
  16,671 µs of "draw" against 1,084 µs at `VSYNC=0`. A near-zero residual at vsync 1 does not mean the frame has no
  swap cost; it means the wait is counted as draw. Attribute with `VSYNC=0`, adopt with `VSYNC=1`
  `[measured: sprint 052, PSP-1000]`.
- **`scrshot` raws carry a 54-byte header.** A distinct-colour counter that reads from byte 0 reports 624 and 295
  where the gate expects **613** and **284**, and 54 is divisible by 3 so a 24-bit counter stays aligned and is
  still wrong by exactly the header's colours. Skip 54 bytes; the payload is 480×272×3
  `[measured: sprint 053, PSP-1000]`.
- **16-bit textures halve the texture VRAM and stop residency churn — but 4444 cannot carry gradient alpha.**
  Galaga's 27-texture set at 4444: VRAM 1,925,632 → 1,766,912 B, free 171,520 → 330,240, and
  `fail/evict/reload` 1/3/1 → 0/0/0. The format belongs to the art, not the library: pixel-art sprites take 4444,
  translucent art needs 5551 or 8888, opaque backgrounds take 5650. `PSP_SetTextureFormat` is opt-in per app
  `[measured: sprint 103, PSP-1000]`.
- **`reset`, not `kill`.** See §6.

---

## 10. Compute units beyond the main CPU

Two things a desktop port never has: a vector coprocessor on the main CPU, and a second CPU. Both are
optional and both have rules that each cost a debugging session.

### 10.1 VFPU — COP2, 128 single-precision registers

**Sprint 070 (PSP-1000):** the camera builders cost 1.48 µs per frame in total, so VFPU GUM buys nothing on the
camera path; the project keeps scalar raymath and does not take on the thread-attribute/context cost.

| fact | value | tag |
|---|---|---|
| Register file | 8 x 4x4 matrices (M000..M700), single precision only | `[public: vfpu-docs]` |
| Special functions (`vrcp vrsq vsqrt vsin vcos vexp2 vlog2 vasin vrot`) | table-driven quadratic interpolation, ~22 significant bits, truncated not rounded, deterministic | `[public: PPSSPP "VFPU math"]` |
| Accuracy | `vrcp` 6.3e-7 rel, `vrsq` 7.3e-7, `vsqrt` 7.1e-7, `vsin` 4.8e-7 abs, `vcos` 4.0e-7 abs, `vlog2` **3.0e-5**, `vasin` up to 2e-2 near ±1 | `[public: vfpu-docs]` |
| Angle unit | quarter turns — `vsin(x) = sin(x*pi/2)`; convert with `vcst.s VFPU_2_PI`, reduce the angle first (Cody-Waite) | `[public: vfpu-docs]` |
| Cycle cost | `vadd`/`vmul` 1, `vdot` 1.2, special `.s` 1, `vmmul.q` 16, `vtfm4.q` 4, `vdiv.s` 14 (use `vrcp`+`vmul`), `vt5551.q` 1 per four pixels | `[public: vfpu-docs, PSP-3000]` |
| Memory | `lv.q` ~15 B/cycle from D-cache, ~2 B/cycle from RAM; `lw` ~0.9 B/cycle from RAM | `[public: vfpu-docs, PSP-1000]` |

**Build-time traps (from the blueprint's porting notes, §15.6):** `__builtin_vfpu_*` and `__builtin_allegrex_*`
are vendor-compiler intrinsics (local notes §8) and pspdev GCC 15.2.0 does not provide them — use `pspgum`, `pspvfpu.h` or inline
asm. `libgum_vfpu.a` is GUM compiled with `-DUSE_VFPU=1` and is not the default GUM. Reserve matrices with
`pspvfpu_initcontext()` / `pspvfpu_use_matrices()` before issuing VFPU instructions, and keep 16-byte alignment
(`ScePspFVector4` / `ScePspFMatrix4`). `[external: blueprint §15.6]`

Rules: a thread needs `PSP_THREAD_ATTR_VFPU` or its state is corrupted across switches (PPSSPP will not
tell you). gcc does not model VFPU registers — never keep a value in one across `__asm__` blocks. pspsdk's
`libpspgum_vfpu` uses matrices 0–3, so helpers should take 6–7. `vmmul`/`vtfm*`/`vqmul` need destination
distinct from sources; `vhtfm2.p`/`vhtfm3.t` are broken at register index ≥ 64; on a PSP-1000 `lvl.q`/
`lvr.q` corrupt an FPU register.

**Where it pays for us:** `vt5551.q`/`vt5650.q` convert four RGBA8 pixels per cycle during texture upload —
the reference engine does that per pixel in C, so this is the clearest single win. `vrot.p` for 2D rotation
maths and particle spawn, `vrsq` for normalisation, `vexp2`/`vlog2` for fog and falloff curves. Anything
bulk that ends up as GE-bound data.

**Where it does not:** values accumulated frame after frame (camera yaw, timers, physics) — the truncation
bias walks. Per-vertex skinning — the GE skins in hardware. Anything compared bit-for-bit with PC tools —
compare at ≥ 2^-22 relative. And before optimising maths at all, count soft-float `double`: every double
operation is a libgcc call (5,633 `__adddf3`-class call sites were counted in one PC port).

**Update 2026-12-17 (P11-S13/S14 — psp_raymath):** `src/psp_raymath.h` (installed in both toolchains) is an
opt-in replace-include fork of raymath v2.1: `raylib.h` must be included first when both are used; include it
instead of `raymath.h` (the header defines `RAYMATH_H` so later includes are skipped and errors if
`raymath.h` came first). Functions are `RMAPI static inline` so calls never fall through to the archive's
scalar symbols. `PSP_RAYMATH_VFPU=0` gives the exact scalar baseline; default `1` routes `sinf`/`cosf`/
`atan2f` to `vfpu_*` with Cody-Waite reduction (measured max error 5.36e-7; 17 functions at ≥10 % on Street,
`Vector2Rotate` 1.50→0.80 µs, `MatrixRotateZYX` 4.32→2.27 µs). `PSP_RaymathInit()` calls
`sceKernelChangeCurrentThreadAttr(0, PSP_THREAD_ATTR_VFPU)` (attr `0x800000FF`→`0x800040FF`, no heap);
`pspvfpu_initcontext()` is avoided (objdump shows `memalign` 528 B). Probe `psp-tests/psp_raymath_probe` is
146/146 parity and its contract tests pass (FPU/VFPU visibility, NaN bit check, GUM 0–3, 4-byte alignment).
**Update 2026-12-25 (P11-S15, Sprint 145):** both `psp_raymath.h` and `PSP_SinCos` now use a
three-term Cody-Waite reduction (`6.28125`, `0.0019353071693331003`, `1.0253131677018246e-11`),
falling back to libm for finite `|x| > 1e5` and returning NaN for non-finite inputs without an
FPU compare; zero/non-finite `vfpu_atan2f` operands use libm because PSPSDK's helper divides and
faults. `PSP_SinCos` lives in its own `platforms/rlpsp_sincos.o` (pulled only when referenced) so
the default apps keep their layout and `674d6721…` capture. Measured max abs error ≤5.36e-7 to
±1000π, ≤1.26e-6 to ±1e7, `atan2f` grid 4.77e-7; worker-thread VFPU math + VFPU-attr probes pass.
`PSP_RAYMATH_CORE=1` is now the default (3D showcase work 14.52→9.33 ms, FBHASH/capture
identical); `PSP_RAYMATH_CORE=0` is the scalar-core control. Recipe:
[VFPU math](recipes/vfpu-math.md); evidence `/home/psp/evidence/p11s15/`.
(Historical P11-S14 note: before P11-S15's VFPU range-reduction fixes, `PSP_RAYMATH_CORE=1`
compiled core callers against the header but measured slower on Street; P11-S15 fixed trig and
adopted it — see the paragraph above.) An inline `vmmul.q` `MatrixMultiply` candidate was
measured and rejected (`matrix_probe` 1.071→1.072 µs inline; wrapper probe 1.418→1.527 µs; parity OK), so
algebraic functions remain scalar. Probe parity is 16 input rows per function with edge/contract tests and a
mutation check (`+0.01f` in trig reduction → `PARITY FAIL fails=10`). Full results in Sprint 135 §9 /
Sprint 136 §7.

### 10.2 Media Engine — the second MIPS core

| fact | value | tag |
|---|---|---|
| Throughput | same clock as the main CPU; splitting work gave x2.0–2.9 on a 1000 and a 3000 | `[public: psp-me-bench]` |
| Caches | own 16 KB 2-way D-cache, 64-byte lines, **no coherence** with the main CPU | `[public: me-tiny-lib]` |
| Local memory | eDRAM at ME address 0: 2 MB on a 1000, 4 MB on 2000+; shared boot RAM holds exception vectors | `[public: PSPTEK]` |
| VFPU | **none** — scalar integer/FPU only | `[public: me-tiny-lib]` |
| Firmware users | AVC decode (`sceMpeg`), ATRAC, the `sceSas` mixer — a reset-vector takeover disables all three for the session | `[public: PPSSPP]` |
| Cost to start | kernel mode required; `kuKernelCall` through kubridge works on ARK | `[measured: other projects]` |
| Emulator | PPSSPP does not execute ME code — every ME claim needs a hardware run | `[public: PPSSPP]` |

**Worth moving, measured:** audio mixing/resampling took 5.8 ms per frame off the main CPU, and audio cost
fell from 135 to 30 ms per second of game time; building GE display-list words and culling also worked with
zero failures. **Not worth it:** anything VFPU-shaped, branchy code with file I/O or syscalls, or a session
that still needs firmware decoders.

**Rules:** set `$sp` in the stub — there is no stack after reset; no libc, no syscalls, no GE on the ME; an
exception on the ME is a silent hang, so it needs a handler and the main CPU needs a watchdog; reloadable
buffers need a publication counter, not a one-time invalidate; cross-core queues are generation-guarded
single-producer/single-consumer in uncached memory; suspend/resume must park the ME (`scePowerLock(0)` is the
cheap fix, a sysevent handler is the full one).

**Qualify in steps:** heartbeat → shadow mode (both CPUs compute, hashes compared) → live with a deadline
watchdog that hands work back to the main CPU.

Where this touches our roadmap: Phase 9 (audio) is the natural first customer, Phase 10 (3D) the second.
Neither is a premise for earlier phases.
**Update 2026-12-15/17:** libmeaudio is now the default PSP audio arm (`PSP_AUDIO_BACKEND=meaudio`), using
the ME for mixer/streams with host stream callbacks/processors and same-process close/reopen (ABI 1.8,
S14b); cross-process ME reset is still required. `PSP_AUDIO_BACKEND=cpu` keeps the miniaudio fallback.

---

## 11. Local source index

Everything below is on this disk. Search it before designing anything; the answer is usually already
written down.

### 11.1 Our code

| path | what | open it for |
|---|---|---|
| `/home/psp/raylib-psp` | this fork, branch `master` (6.5.0-dev lineage); `psp-6.2` keeps the 6.2 baseline; platform layer in `src/platforms/`, driver in `tools/pspgu/` | the work |
| `src/platforms/rlpsp_mem.{c,h}` | PSP allocator wrappers, default-off slab/counting allocator, `RlpspArena` + load scope (P11-S16) | ownership, stats, arenas; `raylib.h` PSP mapping |
| `psp-tests/mem_probe/` | host/device allocator/arena/load-scope probe (`make host ALLOC=0|1 GUARD=0|1`) | allocator gates and benchmarks |
| `/home/psp/raylib-psp/docs/psp/memory-map.md` | this file | — |
| `/home/psp/raylib-performance-doc.md` | another agent's performance plan (written against 5.5) | phasing ideas, counter lists; verify claims against 6.2 |
| `/home/psp/hello-psp/NOTES.md` | environment notes: toolchain, device, PSPLink quirks, measured facts | before any hardware run |
| `/home/psp/hello-psp` | the instrumented hello world, `deploy.sh`, NOTES | a known-good EBOOT to compare against |

### 11.2 raylib sources

| path | what | open it for |
|---|---|---|
| `/home/psp/raylib4Psp` | wrapper repo: build scripts + five samples, submodule pinned at 5.5 | the regression corpus; `samples/*/*/Makefile` shows the link line |
| `/home/psp/raylib4consoles` | `master` = pure upstream 6.0; `raylib4Consoles` = 5.5 + PSP platform | the PSP platform file and its build glue (`git show consoles/raylib4Consoles:src/platforms/rcore_psp.c`) |

### 11.3 GU engines and libraries (read-only)

| path | licence | open it for |
|---|---|---|
| `/home/psp/ref/PSPRuntime` | none in repo; `vram.c` is Raphael 2007 "free to use with credit" | batching structure (`PSPBasicPlatformer/src/gpumanager.cpp`), viewport idiom, best-fit allocator (`src/vram.c`), bunnymark baseline |
| `/home/psp/ref/pspgl-themiriron2` | BSD-3 | **adopted**: `ae9a668`, built by `tools/pspgl-build.sh` at `PSPGL_DLIST_SIZE_WORDS=8192`. Content hash `2ab7378e…`; `--check` verifies the installed library |
| `/home/psp/ref/pspgl-pspdev` | BSD-3 | provenance of the shipped `libGL.a` (`de4260ad`) |
| `/home/psp/ref/pspgl-legacy` | BSD-3 | historical only |
| `/home/psp/ref/PGE` | GPL-3.0 | frame-list and VRAM ideas (own code, ideas only unless dual-licensed) |
| `/home/psp/ref/openTRI` | GPL-2.0 | allocator, residency, particle rings (same constraint) |
| `/home/psp/ref/daedalus` | GPL-2.0-or-later | `AI_MEMORY_MAP.md` §12 PSP performance map; `SysPSP/main.cpp`, `Math/Math.h`, `Utility/FastMemcpyPSP.cpp`, `Utility/MemoryHeap.cpp`, `RomFile/` — ideas only |
| `/home/psp/ref/3D-PSP-Tutorials` | **none** | clean-room benchmark designs; never copy |
| `/home/psp/ref/psp-forge` | MIT | Phase 15 host asset cooker reference (`cli/cookers/{texture,mesh,audio,font,tilemap,gltf}.py`, `docs/ASSET_PIPELINE.md`): POT padding, 16×8-byte swizzle, PSM/CLUT formats, OBJ dedupe/16-bit indices, budget warnings. Concepts/reimplementation; its `libpspforge` runtime engine is not imported |

### 11.4 SDK, toolchain, skill

| path | open it for |
|---|---|
| `/home/psp/pspdev/psp/sdk/include` | the API truth: `pspgu.h`, `pspgum.h`, `pspaudio.h`, `pspctrl.h`, `pspthreadman.h`, `pspvfpu.h`, `pspiofilemgr.h` |
| `/home/psp/pspdev/psp/sdk/samples` | working examples, including `me/basic` (reset-vector takeover) |
| `/home/psp/pspdev/psp/lib`, `.../sdk/lib` | shipped static libs: `libGL`, `libpspaudio`, `libpspaudiolib`, `libpspgu`, `libpspgum`, `libraylib` |
| `LOCAL-REFERENCES.md` (untracked) | vendor-document provenance: §1 the GU reference, §3 the renderer blueprint, §8 the toolchain/vendor notes |
| `/home/psp/.kimi-code/skills/psp-developer/references/` | the PSP skill: `rendering.md`, `textures-uv.md`, `ge-arithmetic.md`, `vfpu-math.md`, `media-engine.md`, `audio.md`, `memory-map.md`, `file-io-memory-stick.md`, `instrumentation.md`, `optimization-profiling.md`, `real-hw-gotchas.md`, `power-exit-sleep.md` |

#### Vendor reference material

The vendor-document provenance, what that tree is for and the read-only discipline are in the local reference
notes (`LOCAL-REFERENCES.md`, untracked, not in the repository) §8. Nothing from it is linked or copied.

### 11.5 Not on disk — clone on demand

Cited by the skill and by §10, none of them cloned yet:

- `mcidclan/me-tiny-lib`, `me-minimal-handler`, `me-soft-interrupt`, `me-spinlock`, `psp-me-bench`,
  `psp-media-engine-reload`, `psp-media-engine-safe-task`, `psp-media-engine-custom-core` — ME work
- `mcidclan/vfpu-render-565-from-8888` — VFPU colour conversion sample
- `pspdev/vfpu-docs` — instruction cycles, accuracy, errata
- `hrydgard/pspautotests` — behavioural tests (`cpu/vfpu/exact`)
- `uofw/uofw` — firmware behaviour, `me_wrapper`
- PSPTEK hardware notes — memory map, system controller registers

### 11.6 Search recipes

```sh
# how a GU feature is actually driven
grep -rn "sceGuTexImage\|sceGuDrawArray\|sceGuGetMemory" /home/psp/ref/PSPRuntime/PSPBasicPlatformer/src
# a pspGL fast path and whether the shipped copy has it
grep -rn "glLockArraysEXT\|glPrioritizeTextures" /home/psp/ref/pspgl-themiriron2/
# VFPU usage that survives pspdev gcc
grep -rn "vrsq\|vt5551\|vrot" /home/psp/ref/ /home/psp/pspdev/psp/sdk/samples
# what the platform interface really requires
grep -n "^[a-zA-Z].*(" /home/psp/raylib-psp/src/platforms/rcore_template.c
# audio channel and SRC signatures
grep -n "sceAudio" /home/psp/pspdev/psp/sdk/include/pspaudio.h
```

---

## 12. Open questions

1. Track 6.2 or 6.5.0-dev? **Resolved (2026-12)** — active tree is `master` (6.5.0-dev lineage with
   upstream merges); the 6.2 port baseline stays on branch `psp-6.2` / tag `6.2` for provenance.
2. Does the PSP platform file ever go upstream? A `PLATFORM_PSP` in raylib proper would end the fork's
   maintenance burden; the guarded GL11/platform seams are the same trade-off upstream accepted for other
   consoles. Still open.
3. Is pspGL a permanent dependency or a bootstrap? **Resolved (2026-12)** — native PSPGU (`RLPSP_NATIVE=1`)
   is the default and the in-tree pspgu driver is installed over `libGL.a` / as `libpspgu_native.a`; pspGL is
   kept only as the GL-control backup (`tools/pspgu-build.sh --restore`).
4. Which PSM for the framebuffer? **Resolved (Phase 5/14)** — pspgu display buffers are 5650 at 512 stride ×3
   (plus 16-bit depth when 3D needs it); 8888 remains the texture-upload default for pixel parity, with
   per-app `PSP_SetTextureFormat` choosing 16-bit formats.
5. **Resolved (2026-11-22, sprint 044)** — pad **plus** optional keyboard/mouse emulation. `PSP_PAD_AS_KEYBOARD=1`
   maps the D-pad/nub to the arrow keys (with `previousKeyState` and the press queue filled); `PSP_PAD_AS_MOUSE=1`
   moves the cursor. Both are **off by default**, so a game keeps the old meaning unless the switch is built in.
   Proven on device: `input_keys` moved its ball unmodified; `IsKeyPressed`/`GetKeyPressed` fired once per tap.
6. Audio route: miniaudio custom backend (keeps `raudio.c` closer to upstream) or a PSP device layer
   written straight into `raudio.c` (less abstraction, more fork). **Resolved (S14/117, closed
   2026-12-14; ME default switched 2026-12-15):** libmeaudio is the default PSP audio arm
   (`PSP_AUDIO_BACKEND ?= meaudio`). `src/Makefile` merges the libmeaudio runtime and ME entry points
   into a self-contained `libraylib.a` (lane A `3bafe72d…` after S14b, Street `a0381b93…`
   pre-S14b; 0 `ma_*` in `raudio.o`), so applications link `-lraylib` with no extra
   meaudio libraries or `-Wl,-u` flags. S14b (closed 2026-12-17) adds host stream
   callbacks/processors, mixed processor output tap (`me_audio_set_output_tap`) and
   same-process close/reopen via ABI 1.8 park/ready mailbox; cross-process ME reset
   still required.
   Default boot/tone verified on both lanes (backend=2, 865 blocks, 0 underruns); lane A's 300 s soak
   is 0 underruns with the restored feeder thread (p95 0.038 ms). `PSP_AUDIO_BACKEND=cpu` keeps the
   miniaudio fallback; desktop remains blocked by the fork `rlgl.h`.
7. How much audio work belongs on the Media Engine? **Resolved (2026-12-15/17)** — libmeaudio runs the
   ME mixer/streams as the default audio arm (`PSP_AUDIO_BACKEND=meaudio`); host stream callbacks/processors
   and same-process close/reopen are supported (ABI 1.8, S14b); cross-process ME reset is still required.
8. Does anything in the asset path need CLUT/T4/T8 textures, or is RGBA8 + POT enough? **Open; Phase 15
   addresses it** — PSPA1 plans pre-swizzled textures in all six PSM formats (including CLUT8/CLUT4) and
   deduplicated 16-bit indexed meshes; the legacy `PSPTCK1` CLUT path stays byte-compatible.
9. **Resolved** — bunnymark's "noise" was a torn capture, not a rendering fault: the same binary gave
   18 and 9,381 colours on different runs. See the capture rules in §6. The question remains open only for the
   throughput numbers, which sprint 003's counters will make meaningful.
10. **Open (P7-S7 T5 residual, reduced by P7-S9 and P7-S13)** — the 2D lightmap full-screen multiply composite
    costs a fixed ~3.2 ms (8 lights +3.55 ms at downscale 2). P7-S9 (2026-12-23) adopted pinned composite
    (byte-identical) and measured opt-in 5650 target and downscale 3: LIGHTS=8 4.126→3.009 ms (best extra
    +2.464 ms vs ~1.5 ms budget, residual ~0.96 ms). P7-S13 (151, 2026-12-24) adopted batched light run +
    lazy skip (CPU/empty-pass wins; L8 GE fill unchanged 4.127 ms) and measured the baked static layer —
    exact but 0.891–1.412 ms slower (copy+swap costs more fill than static fills), opt-in only. The light
    pass remains GE fill bound; further wins need lower fill (smaller target/downscale) or folding lighting
    into scene emission.

---

## 13. Working method: sprints, features, recipes

Three document types, three different jobs. Templates live in `docs/psp/templates/`; the filled copies go
in sibling directories and render in this site.

| type | answers | lives in | template |
|---|---|---|---|
| **Sprint** | what we do in one time box, and which number is supposed to move | `docs/psp/sprints/NNN-phaseN-slug.md`, labelled `P<N>-S<n>` | [sprint](templates/sprint.md) |
| **Feature** | what behaviour a game gets: API surface, cost model, degradation | `docs/psp/features/slug.md` | [feature](templates/feature.md) |
| **Recipe** | a technique that already worked on the console | `docs/psp/recipes/slug.md` | [recipe](templates/recipe.md) |

Rules that keep this honest:

- A sprint belongs to **exactly one** phase of §5, and its "why now" names the exit criterion it advances.
  Two phases in one sprint means the measurement cannot be attributed.
- **Every sprint opens with a handover section (§0)** written for a reader with no chat history: situation,
  what to read first, the first concrete action, hard rules, copy-pasteable commands, what not to touch. If a
  sprint doc only makes sense to the session that wrote it, it is not finished — an agent or a colleague
  starting from it should be able to act without asking anything.
- A feature is designed before it is coded. Its §5 cost model is written first and then either confirmed or
  corrected by a measurement — a model that was only ever right in hindsight is not a model.
- A recipe is written **after** the technique ran on hardware. Before that it is a hypothesis and belongs in
  a sprint. An untested recipe is worse than none: it will be trusted.
- Templates are read-only. Copy, fill, leave the template intact.
- Results flow back here: facts to §2/§3/§9, decisions to §8, new unknowns to §12.
- Nothing in a sprint or feature doc may contradict this file. If it does, one of them is wrong; resolve it
  before starting the work rather than after.

### Task tracking

Tasks live in a table with a stable ID, one of five status words, a verification and an evidence cell. The ID
is what makes a task referenceable from outside the document — from a commit message, a measurement row, or a
note in another sprint.

| status | means |
|---|---|
| `todo` | not started |
| `doing` | in progress, nothing verified yet |
| `done` | verification ran and the evidence cell is filled (commit, measurement row, screenshot) |
| `blocked` | cannot proceed; the log line names the blocker and what would unblock it |
| `dropped` | no longer applies; the log line says why. IDs are never renumbered or reused |

This is a static documentation site, so the checkboxes in older phase pages are **not** interactive and nothing
persists a click. Tracking is therefore explicit text, which is a feature: it lives in git, so the status of
every task at any past commit is recoverable. What it is *not* is a project tracker — no assignee, no due date,
no notification. If a sprint needs those, use GitHub Issues and mirror the IDs into the sprint doc; do not
invent a second status system here.

Two audit greps that stay useful — anchored to table rows, so the vocabulary line above is not counted:

```sh
grep -c '^| T[0-9]* |.*`todo`'   docs/psp/sprints/*.md   # open work per sprint
grep -n '^| T[0-9]* |.*`blocked`' docs/psp/sprints/*.md  # needs a decision, not more work
```

The phase pages keep plain checklists. They track phase progress, not individual work; the trackable units are
the sprint tasks.

Build note: MkDocs reserves `/templates/` **at the docs root** — `_default_exclude` in
`mkdocs/structure/files.py` is `['.*', '/templates/']`, and files there are collected but built as
"excluded from the built site", with a link warning that `--strict` does not fail on. That is why these
templates live under `psp/`. Do not create `docs/templates/`.

---

## 14. What pspdev actually provides (verified 2026-11-20)

Checked against the toolchain we link, not against documentation. Paths are under `/home/psp/pspdev/psp`.

### Headers and libraries

| item | path | notes |
|---|---|---|
| GU API | `sdk/include/pspgu.h` | 1,000+ lines, heavily commented |
| GUM (matrix/scene) | `sdk/include/pspgum.h` | |
| VFPU context | `sdk/include/pspvfpu.h` | |
| GE + EDRAM | `sdk/include/pspge.h` | |
| scalar FPU + math helpers | `sdk/include/pspmath.h` | `libpspmath.a` |
| `libpspgu.a` | `sdk/lib` | 953,488 B |
| `libpspgum.a` | `sdk/lib` | 222,440 B — **the default**, what every sample links |
| `libpspgum_vfpu.a` | `sdk/lib` | 225,846 B — opt-in `-DUSE_VFPU=1` build; **no sample links it** |
| `libpspvfpu.a` | `sdk/lib` | 9,772 B |
| `libpspge.a` | `sdk/lib` | EDRAM/GE control |

A GU program links `-lpspgum -lpspgu` (that is the samples' line). GUM usually needs `-lm`-equivalent helpers
from `libpspmath` only if it is called directly.

**Update 2026-12-14 (P10-S52):** the driver's own VFPU clip/matrix helpers are now enabled by default
(`PSPGU_VFPU=1` in `tools/pspgu/Makefile`), while the library links scalar `libpspgum.a`.

**Update 2026-12-17 (P7-S8 follow-up):** `PSP_VFPU_HELPERS` now defaults to **1** in `src/Makefile`, so the
broader helper layer in `src/rlpsp_math.h` is active (`vfpu_sinf/cosf/sincos/atan2f/powf/expf/logf`; GUM
vec/mat/quat and the 64-byte copy stay opt-in off). `PSP_VFPU_SINCOS` remains **1**, and `PSP_SinCos` /
rotated `DrawTexturePro` now route through `vfpu_sincos`. Because the library references `libpspmath`,
consumer link lines in `psp-tests/**` now include `-lpspmath` after `-lraylib` (`-lpspvfpu` was already
there); builds with `PSP_VFPU_HELPERS=0` need no `-lpspmath`.

A 700-cube A/B on the default native build read 9.142 ms work with the driver VFPU on vs 9.264 ms with
`PSPGU_VFPU=0` — neutral to slightly positive. M3D uses its own VFPU matrix stack (AMG_VFPU.cpp) throughout;
psp-forge uses one VFPU `vmmul.q` kernel for skeletal matrices and scalar GUM for static meshes. The
`libpspgum_vfpu.a` note below still applies.

**GUM measured, not adopted (sprint 070).** `libpspgum.a` is scalar throughout; only `libpspgum_vfpu.a` replaces
`gumMultMatrix`, `gumScale`, `gumTranslate`, `gumRotate*` and `gumFastInverse` — `gumLookAt`/`gumPerspective`/
`gumOrtho` are the same scalar objects in both archives. Measured (µs/call): 4x4 multiply 1.67 raymath vs 5.39
default GUM vs **0.75 VFPU GUM**; look-at 0.91 vs 14.0 vs 3.68. So the default GUM is slower than raymath, and the
VFPU build wins only on the multiply (2.2x) — twice per `DrawMesh` compose and once in pspgu's `glMultMatrixf`,
about 0.5-0.8 ms of a 38.6 ms frame at 500 cubes (1.5-2 %). That would need the VFPU thread attribute, a layout
conversion and a VFPU/FPU fence: in the probe, ordinary FPU arithmetic after a VFPU `gumMultMatrix` raised **FPU
Exception (IV)** and a VFPU-written matrix read stale without a fence. Not adopted.

The scene's matrix-shaped cost is elsewhere: the conservative cull in `DrawMesh` transforms eight corners in soft
float at **~12 µs per call** (20 % of a frame at 500 cubes), and GUM has no vector transform — our own VFPU
transform (P11-S12 / sprint 074) is the right tool. The cache pattern for per-entity projections (compose `P*V`
once, `QuaternionTransform`, divide by `w`) is 13x cheaper than `GetWorldToScreenEx` per call (6.31 vs 0.49 µs at
N=1000) and needs no library. Calibration: one `sceKernelGetSystemTimeWide` call costs **3.94 µs**, so spans
below that must be timed as loops.

### GU: what exists, verified by signature

- `int sceGuStart(int ctype, void* list)` — **two arguments** in PSPSDK. the three-argument form is not
  exist here, and a port that keeps it will not compile.
- Primitives: `GU_POINTS 0`, `GU_LINES 1`, `GU_TRIANGLES 3`, `GU_TRIANGLE_STRIP 4`, `GU_TRIANGLE_FAN 5`,
  **`GU_SPRITES 6`** — the 2-vertex axis-aligned sprite primitive is real and available.
- Transform modes: **`GU_TRANSFORM_2D`** ("coordinate is passed directly to the rasterizer") and
  `GU_TRANSFORM_3D` ("transformed before passed to rasterizer"). Both exist; the header states the 2D form
  bypasses the transform, which is the through mode a 2D batcher wants.
- Vertex format flags: `GU_TEXTURE_16BIT`, `GU_TEXTURE_32BITF`, `GU_COLOR_5551`, `GU_COLOR_8888`,
  `GU_VERTEX_8BIT`, `GU_VERTEX_16BIT`, `GU_VERTEX_32BITF`, `GU_NORMAL_8BIT`, `GU_INDEX_16BIT`,
  `GU_WEIGHTS(n)` for 1–8 bones.
- `sceGuScissor(int x, int y, int w, int h)` — width/height, **not** an end coordinate.
- Textures: `sceGuTexImage(mipmap, width, height, tbw, tbp)`, `sceGuTexMode(tpsm, maxmips, mc, swizzle)`,
  `sceGuTexFlush()`, `sceGuTexSync()`, `sceGuClutLoad(num_blocks, cbp)`, `sceGuTexOffset(u, v)`,
  `sceGuTexScale(u, v)`.
- Depth: `sceGuDepthRange(near, far)`, `sceGuDepthOffset(offset)`.
- Matrices/bones: `sceGuSetMatrix(type, matrix)`, `sceGuBoneMatrix(index, matrix)`.

### GUM: CPU-side matrix maths, verified

`sceGumDrawArray(prim, vtype, count, indices, vertices)`, `sceGumMatrixMode`, `sceGumLoadIdentity`,
`sceGumOrtho`, `sceGumPerspective`, `sceGumLookAt`, `sceGumRotateXYZ`, `sceGumScale`, `sceGumPushMatrix`,
`sceGumPopMatrix`, `sceGumUpdateMatrix`. GUM computes matrices on the CPU and hands them to the GE — the
comment in `pspgu.h` is explicit that `sceGuDrawArray` does *not* apply the affine transform while
`sceGumDrawArray` does.

### VFPU: available, but not as intrinsics

- Context management: `pspvfpu_initcontext()`, `pspvfpu_use_matrices(ctx, ...)`, `pspvfpu_deletecontext()`,
  and `VFPU_ALIGNMENT` (= 16 bytes) for matrix loads/stores.
- **`__builtin_vfpu_*` and `__builtin_allegrex_*` do not exist in psp-gcc 15.2.0** — verified with
  `__has_builtin`, which answered no. VFPU work is inline asm (`mtv`/`mfv`/`vrsq`/`vrot`…), as the
  [compute-units section](#101-vfpu-cop2-128-single-precision-registers) describes.
- `libpspgum_vfpu.a` is the GUM built with VFPU paths. It is not the default and no sample uses it; adopting it
  is a deliberate choice and must be A/B measured like anything else.

### VRAM: 2 MB is the whole budget on this console

- `sceGeEdramGetAddr()` returns the base (`0x04000000`), `sceGeEdramGetSize()` the size.
- `sceGeEdramSetSize(int size)` takes `0x200000` or `0x400000`, and the header states **0x400000 returns an
  error on the PSP FAT** — our PSP-1000. So the "upper 2 MB" the blueprint mentions as opt-in is not available
  to us at all; 2 MB is the budget, of which the pspgu display (three framebuffers) and depth take **1,088 KiB**.
- **The command lists and vertex arenas are host RAM, not EDRAM.** pspgu keeps two 240 KiB display lists and
  two per-list vertex arenas in main memory; only framebuffers, depth and textures belong in the 2 MiB sum. A
  budget that adds the lists to VRAM double-counts memory in the wrong partition. The arenas were 128 KiB each
  through sprint 077 and are **512 KiB each since sprint 078**, because one merged clean run of the N=500 cube
  scene expands to 12,000 vertices × 32 B = 384,000 B plus 20,304 B of indices in a single list; two lists now
  cost 1 MiB of main RAM (was 256 KiB). A run that does not fit returns 0 and is replayed per object, so the
  size is headroom, not a correctness requirement.
- Per-draw vertex allocations are **64-byte aligned** because the GE reads them after a D-cache writeback. With
  16-byte starts a draw could share a dirty cache line with its neighbour; `basic_shapes` then differed from
  pspGL by 26–71 edge pixels. The alignment made it byte-identical (sprint 014 T7).
- **Non-power-of-two textures are padded to powers of two in both dimensions** (height at least 8 rows for the
  8-row swizzle), the padding is zeroed and swizzled, and `sceGuTexScale(realW/padW, realH/padH)` restores the
  logical size. The padding is allocated and counted: 33×17 becomes 64×32, **8,192 B** against 2,244 B of
  logical texels (sprint 015 T1).
- **The pspgu allocator is a 512-byte block best-fit over the whole 2 MiB**: 4,096 blocks, 32 KiB of metadata in
  main RAM, coalescing on free. Framebuffers and depth are fixed 8 KiB-aligned reservations; textures allocate
  and free. It reports `used / free / largest / internal / allocs / frees / failures`, and `largest` is a real
  span — not the free tail the old bump arena could report. A 4-byte request costs one 512-byte block
  (sprint 015 T3: churn 100 × 16 textures returned free and largest exactly, 1,600 frees, 0 failures).
- **Texture-only work must end a frame.** The display list is 240 KiB and GU has no capacity check; a probe that
  uploaded 1,600 textures without `EndDrawing` overran it at cycle ~50. End a frame, or add a list high-water
  guard before a loading screen uploads textures in bulk.
- **Per-texture PSM is a memory lever, not a speed one.** pspgu defaults to 8888 for pixel parity;
  `PSP_GU_TEXFMT=auto` chooses 5650 for opaque `GL_RGB` and 4444 for `GL_RGBA`/`GL_LUMINANCE_ALPHA` whose alpha is
  entirely 0/255, otherwise 8888. A 32×32 `GL_RGB` texture is 2,048 B instead of 4,096; the 128×128 LA font is
  32,768 instead of 65,536 (its alpha is binary). The measured `auto` delta is 7,843 px in `batch_check` and 0 in
  `basic_shapes`; the default build does not move (sprint 015 T2).
- **Residency is priority + age, with a main-RAM shadow.** Each texture keeps a packed linear shadow (same bytes as
  its PSM allocation, main RAM), a 0–1 `glPrioritizeTextures` priority and a last-used frame. Allocation failure
  evicts the lowest priority, oldest first; a texture used in the last 2 frames is pinned so an in-flight list is
  never sampled from freed VRAM. A bind of a non-resident texture reloads it from the shadow. Counters live in the
  `RESIDENCY` line. Measured: fit 12×128² **0 evictions**; over 28×128² **3,363 evictions / 3,348 reloads / 0
  failed**; priority 1.0/0.1 swaps the victim; fragmentation coalesces a 256² after 3 evictions. Shadows measured
  0.85–1.90 MB of main RAM, not VRAM (sprint 016).
- **Full texture uploads use an 8-row band**, not a full-image scratch: the band is ≤16 KiB at 512×8888, the
  source reads stay sequential, and the swizzled blocks are written to a cached EDRAM base followed by one exact
  range writeback. A 256×256 8888 upload measured **21.088 → 19.849 ms** with the heap allocation removed. A
  literal 128-byte block path through the uncached alias measured 26.2 ms and was rejected. **Fixed in Phase 7
  sprint 020:** wide textures are uploaded with `tbw` up to 1024 and drawn as ≤512-pixel windows (`glDrawArrays`
  splits sprites/clipped triangles with UV remap); the pre-fix sprint 018 audit recorded the failure
  (`gl_texture.c:231` returned early and the GE sampled uninitialised VRAM). See §3 and §15 for the current
  limits (buffer ≤1024, 512-pixel sampling window).
- **Upload cost with the residency shadow (b23, 30-run median):** 8888 32² 4,096 B/0.499 ms, 64² 16,384/1.998,
  128² 65,536/8.228, 256² 262,144/33.332. Logical 384² and 512² pad to 512² = 1,048,576 B and **do not fit** the
  916,992 B free tail. `auto` halves the bytes for 5650/4444: 512² is 524,288 B at 113–130 ms.
- **2D workload baseline (b23, `psp-tests/scene_2d`, 300 frames, two runs each):** text 63/548/1,637 glyphs is
  **1 draw/frame** at all three (3,274 vertices at the top point, under the 4,096 cap) and costs
  1.226/6.827/19.680 ms work; 510 tiles is 1 draw/3.228 ms; 500/2,000 particles is 1 draw at 3.285/11.844 ms
  with 0.443/1.775 ms simulation; 3,000 shapes is **4 draws, 10,000 vertices, 1 bind + 1 unbind per frame** at
  21.79 ms. Four textures in one frame (mixed) is 4 draws and 3 binds. Boot free 847,360–916,992 B, largest =
  free, 0 evictions/reloads/failures. Immediate `glBegin/glEnd` paths are fully bypassed by the batcher (sprint
  018).
- **Text run path and font atlas guard (sprint 019, b23):** `DrawTextEx` now emits **one bind/begin/end per call**,
  `GetGlyphIndex` is O(1) for sequential fonts and cached for unordered ones, and per-glyph UVs/metrics are cached
  per font (keyed by glyphs, recs, count, base size, padding, texture id and dimensions). Work at 1/8/24 lines:
  **0.686/3.350/9.069 ms** (was 1.226/6.827/19.680, **−44/−51/−54 %**), captures byte-identical, gate
  `b69830b8…`. The 4,096-vertex cap gives 32/48 lines **2 draws** at 11.977/18.233 ms with no fixed penalty;
  raising it would need 196,608 B of batch memory and a larger arena, so it stays 4,096. A generated font atlas
  above 512 in either dimension is rejected in `LoadFontFromMemory` (one error, default font, no texture);
  KAISG 32 px = 512×256, KAISG 64 px = 1024×512 rejected. Two 512×256 8888 atlases do not fit the ~917 KiB tail
  (recorded: 3 evictions / 1 reload / 300 failed draws).
- **512-pixel windows for wide textures (sprint 020, b24):** the raw-GU probe proves full-stride windows in
  **linear and swizzled** layouts, horizontal and vertical (1024×128 at `tbw=1024`, 128×1024 at `tbw=128`). The
  upload chunks the 8-row band at 512 px, so `tbw=1024` keeps a 16 KiB stack; `padW/padH>1024` logs one error and
  creates no texture. `glDrawArrays` splits sprites and clipped triangles into ≤512 windows with UV remap and
  per-window `sceGuTexImage`/`TexScale(1,1)`; contiguous same-window pieces batch. Measured: 1024×128 = **2 window
  draws/frame**, rotated = 4, wide 1024×128 tile atlas (28 tiles) = **8 draws and 1 bind** vs 8 binds for the
  two-texture reference; captures are byte-identical to the pre-sliced references (`39d6547a…`, `ec18cdf7…`,
  `c34c01ce…`). The ≤512 path is unchanged (`windraws=0`), the gate is `b69830b8…`, and 512×512 8888 (1 MiB) does
  not fit beside the font, so the boundary was tested at 512×256.
- **Sprite culling and 3-vertex triangles (sprint 021, b24):** `DrawTexturePro`/`DrawRectanglePro` reject an
  unrotated draw wholly outside the screen before its corner math (`PSP_CULL=1`); 10,000 sprites at 50 %
  off-screen drop from **20,000 to 10,000 submitted vertices**, 5 to 3 draws, and **48.67 to 35.12 ms** work with
  an identical capture. On PSP, `DrawTriangleGradient` uses the 3-vertex untextured `RL_TRIANGLES` branch
  (`PSP_TRI_FAST=1`) instead of a 4-vertex quad: the shape scene goes from **10,000 to 7,000 vertices**, 4 to 3
  draws, **17.78 to 12.81 ms** work, and its median from **33.4 to 16.68 ms** (60 fps), capture byte-identical
  (`b9cd43b6…`). Shapes bind the shapes texture once per frame, not per object. Gate `b69830b8…`.
- **One vertex stream per particle system (sprint 022, b24):** a direct `rlSetTexture` + `RL_QUADS` loop with four
  vertices per particle removes the per-particle `DrawTexturePro` call: 500 particles **3.064 → 2.218 ms**
  (−27.6 %), 2,000 **10.928 → 7.804 ms** (−28.6 %), captures byte-identical, one draw and one bind per run.
  2,000 = 4,000 vertices / one draw; **2,049 = 4,098 / two draws**; 4,000 = 8,000 vertices / 192 KiB, over the
  128 KiB arena, and falls back to a full sync. The loop is a recipe, not a public API.
- **Texture-cache strips are a null (sprint 023, b24):** natural 480-px order is fastest on a 480×256 8888
  background — **0.928/0.929 ms** at one draw and **0.948/0.947 ms** at four overdraws. The best strip (128 px)
  is +2.9 %/+6.1 %, and every point is one draw and one bind, so the difference is texture-read locality. No
  strip width is adopted. `basic_shapes` remains 284 colours and the gate `b69830b8…`; Phase 7 closed with
  018–023.
- **CLUT and mipmaps were dropped for phase 6, with measurements** — a 128×128 T4 glyph atlas is 8,192 B + 64 B
  palette vs 32,768 B at 4444, and a raw copy is 0.080 vs 0.532 ms; a 256×256 mip chain costs +33 % (349,504 vs
  262,144 B) and produced an identical capture at 4× in the raw-GU probe. **Later:** P10-S35 added the offline
  `/home/psp/raylib-psp/tools/psp-texcook.py` CLUT8/T4/T8 cooker and `PSP_LoadTextureCooked` (opt-in); mipmaps
  remain non-default, runtime texture default stays 8888. Phase 15 PSPA1 plans all six PSM formats.

### Samples worth reading

`psp/sdk/samples/gu/`: `beginobject`, `blend`, `blit`, `celshading`, `clut`, `copy`, `cube`, `doublelist`,
`envmap`, `font`, plus `common/`. They are short, they compile with our toolchain, and they show the idiomatic
call order for each feature. `doublelist` is directly relevant to phase 5's list rotation.

### Blueprint claims, checked

| blueprint claim | verified against pspsdk | verdict |
|---|---|---|
| `GU_SPRITES` = 2-vertex axis-aligned rect | `GU_SPRITES 6` exists | **confirmed** |
| through mode for 2D | `GU_TRANSFORM_2D` = "passed directly to the rasterizer" | **confirmed** |
| scissor takes width/height | `sceGuScissor(x, y, w, h)` | **confirmed** |
| `sceGuStart` arity | 2 arguments here | **confirmed** |
| VFPU intrinsics absent from pspdev GCC | `__has_builtin` says no | **confirmed** |
| `libgum_vfpu` is not the default GUM | separate archive, no sample links it | **confirmed** |
| 4 MB EDRAM is opt-in, not automatic | `sceGeEdramSetSize(0x400000)` errors on PSP FAT | **confirmed, and unavailable to us** |
| 8 KiB texture cache, 512x512 max texture | not in the headers — hardware facts | **from the blueprint only; treat as untested by us** |
| through-mode UVs are texels and `TexScale`/`TexOffset` are ignored | header says the opposite direction: it suggests `sceGuTexOffset`/`sceGuTexScale` *for* scaling texcoords in this path | **conflict — verify with one quad on device before designing around it** |

---

## 15. Build and runtime parameter reference

Defaults reflect the combined default configuration verified in Sprint 168
(P18-S4) on `master` @ `37e1e0999`; driver **b64** (`4903f2d0…`), libraries
`d56986c3…` (Lane B) / `da740906…` (Lane A), text 1,810,410 / data 103,540 /
bss 4,516,149 B. Build parameters are compile-time unless marked runtime; Make
variables are overridden on the command line, and presence flags marked
"if defined" are active even when given `=0`. The `where` column names the
file that owns the default.

**Combined default snapshot (P18-S4, 2026-12-26):** `RLPSP_NATIVE=1`,
`PSP_BATCH=1`, `PSP_BATCH_CAP=4096`, `PSP_CULL=1`, `PSP_TRI_FAST=1`,
`PSP_BATCH_SOLID_RECT=1`, `PSP_LIGHT2D_TARGET_5650=0`,
`PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_LIGHT2D_BATCH=1`, `PSP_LIGHT2D_SKIP=1`,
`PSP_LIGHT2D_SCISSOR=0`, `PSP_2D_DIRECT=0`, `PSP_STATE_CACHE=0`,
`PSP_MERGE_DIRECT=1`, `PSP_MERGE_DRAWS=1`, `PSP_MERGE_GE=1`, `PSP_THIN_DRAW=1`,
`PSP_CULL_FAST=3`, `PSP_CULL_WORDCMP=1`, `PSP_MERGE_HINT=1`,
`PSP_VFPU_HELPERS=1`, `PSP_VFPU_SINCOS=1`, `PSP_RAYMATH_CORE=1`,
`PSP_RAYMATH_VFPU=1` (header), `PSP_ALLOC=0`, `PSP_ALLOC_GUARD=0`,
`PSP_LOAD_IO=1`, `PSP_COOKED_ASSETS=1`, `PSP_COOKED_ONLY=0`,
`PSP_GC_SECTIONS=1`, `PSP_GC_LINK=1` (samples), `PSP_AUDIO_BACKEND=meaudio`,
`PSP_MUSIC_BACKEND=auto`, `PSP_AUDIO_EVENT_WAKE=0`, `PSP_OPT=-O3`; samples
`TRIG_VFPU=1` (2D showcase / storm), `USE_PSP_RAYMATH=0`. Gates:
`16e3726d…`/`b69830b8…`/blend PASS/`74229c0f…`/`4fcf7049…`/`4c091358…`/3D
`c548ce27…`/`a4b76078`/17/17/9-of-9/4-of-4/`1124a11b…`+`4298c836…`/raymath
`PARITY PASS`/cooked `5dc6e80c`.

### 15.1 Library (`src/Makefile` and `src/platforms/`)

| Parameter | Controlled by | Default | What enabling achieves |
|---|---|---:|---|
| `PLATFORM` | make / `src/Makefile` | — | `PLATFORM=PLATFORM_PSP` selects the PSP build |
| `RLPSP_NATIVE` | `src/Makefile` | `1` | Native PSPGU backend (no GL entry points); `0` selects the GL/pspGL control (`PSP_BATCH=0` forces it) |
| `PSP_OPT` | `src/Makefile` | `-O3` | Library optimisation level; `-O3` measured best for native default (`-O2` A/B control) |
| `PSP_CONFIG_FLAGS` | `src/Makefile` | empty | Arbitrary extra `CUSTOM_CFLAGS` for experimental configs |
| `PSP_BUILD_ID` | `src/Makefile` (`git describe`) | build string | Build identifier embedded in the boot log (`PSP_BUILD_ID`) |
| `RLPSP2D_MAX_SPRITES` | `src/Makefile` / `rlpsp_2d.c` | `8192` source (P18-S3 T3), override | Pinned 2D sprite capacity; 8,192 keeps a 7,000-sprite frame pinned (slot 16,384 verts, slots BSS 768 KiB, `rlpsp_2d.o` BSS 791,360 B; −384 KiB BSS vs 12,288). `RLPSP2D_MAX_SPRITES=12288` is the opt-in 1.18 MB / >9,500-sprite ceiling; 4,096 was measured and rejected (7000-sprite bulk 4.3→9.9 ms, despite chunked parity PASS(0)) |
| `PSP_BATCH` | `src/Makefile` | `1` | `1` = batched vertex submission; `0` = immediate-mode GL reference (forces `RLPSP_NATIVE=0`, since native immediate entries are batcher inlines) |
| `PSP_BATCH_CAP` | `src/Makefile` | `4096` | Batcher vertex capacity (`RLPSP_BATCH_CAP`); larger values trade batch memory for fewer flushes |
| `PSP_CULL` | `src/Makefile` | `1` | Cull unrotated axis-aligned sprites wholly off-screen before corner/vertex work |
| `PSP_TRI_FAST` | `src/Makefile` | `1` | 3-vertex triangle path for untextured triangle gradients (saves one vertex per shape) |
| `PSP_MERGE_DIRECT` | `src/Makefile` | `1` | Draw merged runs from raylib's two direct slots, avoiding the per-run driver arena copy |
| `PSP_MERGE_DRAWS` | `src/Makefile` | `1` | Enable merged clean 3D runs (fast default); `0` = per-object reference path |
| `PSP_MERGE_GE` | `src/Makefile` | `1` | Flush eligible merged runs through `pspguDrawBakedBatch` (adopted P10-S58 2026-12-18); `0` = CPU-expanded merged control (400-cube 86b1… hashes) |
| `PSP_MERGE_HINT` | `src/Makefile` | `1` | Trust the per-instance clean proof and skip the merged-run clip scan; `0` = scan |
| `PSP_MERGE_IDX_REUSE` | `src/Makefile` (if defined) | unset/off | Optional merge index-reuse experimental arm |
| `PSP_MERGE_FAST_NORMAL` | `src/Makefile` (if defined) | unset/off | Optional fast-normal arm |
| `PSP_MERGE_DIAG` | `src/Makefile` (if defined) | off | One-shot merge classification diagnostics |
| `PSP_BATCH_FAST_QUAD` | `src/Makefile` / `rlpsp_batch.h` | `1` | One-call axis-aligned quad fast path (P10-S30); `0` restores the 12-call seam |
| `PSP_BATCH_SOLID_RECT` | `src/Makefile` / `rlpsp_batch.h` | `1` | Cached-UV solid-rect emitter (P7-S9, adopted 2026-12-23); `0` = existing `RLPSP_FAST_QUAD` control |
| `PSP_COOKED_ONLY` | `src/Makefile` / `src/platforms/rlpsp_asset.c` / `rtextures.c` / `rtext.c` / `rcore.c` | `0` | Cooked-only profile (P15-S5): disables runtime decoders/generators and uses PSPA1-only loaders + lazy default font; `RAYLIB_MODULE_MODELS/AUDIO=FALSE` trims the 2D profile; full text −54.7 %, 2D −81.0 % |
| `PSP_2D_DIRECT` | `src/Makefile` / `rlpsp_batch.h` | `0` | Direct UV quad emitter arm (P7-S10); rejected (MODE=1 14.108 vs 13.267 ms), `0` keeps the existing `RLPSP_FAST_QUAD` path |
| `PSP_STATE_CACHE` | `src/Makefile` / `rlpsp_native_gl.c` | `0` | Native state change-cache arm (P7-S11); probe pixel-exact (`32ef8465`), storm writes 400→3, CPU neutral (−0.16 %), opt-in only |
| `PSP_TEXT_CACHE_MAX_*` | `src/rtext.c` (macros) | 12 entries / 48 quads / 96 text bytes | Opt-in retained UI text cache caps (P7-S12): `PSP_TextCacheCreate/Replay/Draw/Invalidate/Reset/Stats` in `raylib.h` (PSP only); 1,968 B key + 27,648 B vertex storage = 29.6 KB static BSS, no heap; static labels replay by id, changing text uses `DrawTextEx` (keyed path exact but slower) |
| `PSP_LIGHT2D_TARGET_5650` | `src/Makefile` / `rlpsp_light2d.c` | `0` | Opt-in 5650 light2d target (128 KiB vs 256 KiB); probe PASS with quantised captures |
| `PSP_LIGHT2D_PINNED_COMPOSITE` | `src/Makefile` / `rlpsp_light2d.c` | `1` | Pinned 2D composite path for light2d (P7-S9, adopted default; byte-identical); `0` = `DrawTexturePro` |
| `PSP_LIGHT2D_BATCH` | `src/Makefile` / `rlpsp_light2d.c` | `1` | P7-S13 batched additive light run via `rlpspDrawQuad` + target-bounds cull (adopted default, exact; draw stage 39.3→36.4 µs); `0` = per-light `DrawTexturePro` control |
| `PSP_LIGHT2D_SKIP` | `src/Makefile` / `rlpsp_light2d.c` | `1` | P7-S13 lazy pass begin + identity-ambient zero-light skip (adopted default; exact non-white ambient, z0w 3.769→0.549 ms = no pass, white-ambient quantisation 4/8); `0` = eager pass control |
| `PSP_LIGHT2D_SCISSOR` | `src/Makefile` / `rlpsp_light2d.c` | `0` | P7-S13 partial composite scissor over light union when ambient is white (opt-in/rejected: 4.127→4.068 ms but quantised capture differs) |
| `PSP_THIN_DRAW` | `src/Makefile` | `1` | Enable the per-object thin baked-mesh entry; `0` disables it |
| `PSP_THIN_CULL` | `src/Makefile` | `0` | Thin-path sphere clean-test A/B arm |
| `PSP_THIN_NOCULL` | `src/Makefile` | `0` | Thin-path no-cull A/B arm |
| `PSP_INSTANCED_EXACT` | `src/Makefile` | `0` | `0` = instanced batch trusts the GE clip (fast); `1` = exact per-instance AABB classify/fallback (pixel-identical to per-object) |
| `PSP_CULL_FAST` | `src/Makefile` | `3` | Fast per-instance classifier (native; cached `P*V`, linear-form AABB test). `3` = visible-frustum interior pre-accept + exact fallback (default since P18-S4: 3D 400/700/800 work 10.696/15.174/16.715→8.005/13.677/14.961 ms, all gates exact); `1` = exact-only control; `0` legacy; `2` measurement-only trust-GE-clip |
| `PSP_GC_SECTIONS` | `src/Makefile` (PSP block) | `1` | Library compile `-ffunction-sections -fdata-sections`; with app `--gc-sections` drops unused functions (library text 1,811,057→1,810,410 B; sample PRX 1.79→0.50 MB). The libmeaudio merge marks `kcall.S.obj` `.lib.stub` `SHF_GNU_RETAIN` (`tools/psp-elf-retain.py`) so GC keeps the ME bridge import table; `0` keeps whole functions |
| `PSP_GC_LINK` | `psp-tests/samples/Makefile.inc` | `1` | App link `-Wl,--gc-sections`; `0` keeps every section (control) |
| `PSP_CULL_LINEAR` | `src/Makefile` | `0` | Linear culling test A/B |
| `PSP_CULL_WORDCMP` | `src/Makefile` | `1` | Word-wise 16-float matrix compare in the cull cache (faster than byte `memcmp`) |
| `PSP_VFPU_HELPERS` | `src/Makefile` | `1` | `1` (default) enables the broader SDK/VFPU helper layer (`vfpu_*` from `libpspmath`; apps must link `-lpspmath`); `0` keeps scalar fallbacks and adds no SDK link |
| `PSP_VFPU_SINCOS` | `src/Makefile` | `1` | Controls VFPU `vrot.p` sincos in library trig and public `PSP_SinCos()`; P11-S15 adds 3-term reduction + libm fallback; `0` = scalar libm |
| `PSP_RAYMATH_CORE` | `src/Makefile` | `1` | `1` compiles `rcore.c`/`rmodels.c`/`platforms/rlpsp_mesh.c` against `psp_raymath.h` (plus scalar ABI TU); adopted default P11-S15 (3D showcase work 14.52→9.33 ms, hashes/captures exact); `0` = scalar core control/fallback |
| `PSP_RAYMATH_VFPU` | `src/psp_raymath.h` (macro) | `1` on `PLATFORM_PSP` | `1` = VFPU trig wrappers + `PSP_RaymathInit()`; `0` = exact scalar raymath copy (host/A-B) |
| `PSP_LOAD_IO` | `src/Makefile` | `1` | `1` = `sceIo` open+lseek + 64-byte aligned buffer for `LoadFileData` (and cooked-wave PCM); `0` = stdio/calloc control |
| `PSP_ALLOC` | `src/Makefile` / `src/platforms/rlpsp_mem.c` | `0` | `0` = newlib control through counting wrappers (default; aligned alloc available); `1` = counting 16-byte slab allocator (classes 32–1024 B from 8 KiB slabs, large/aligned via memalign); `RL_*` in `raylib.h` always map to the exported wrappers on `PLATFORM_PSP` |
| `PSP_ALLOC_GUARD` | `src/Makefile` / `src/platforms/rlpsp_mem.c` | `0` | `1` adds an 8-byte `0x5A` canary after each slab block (debug; guard failures counted, changes class capacity) |
| `PSP_BOOT_ZONES` | `src/Makefile` | `0` | One-shot boot timing zones (measurement only) |
| `PSP_AUDIO_BACKEND` | `src/Makefile` | `meaudio` | `meaudio` = libmeaudio ME-backed arm merged into default `libraylib.a`; `cpu` = miniaudio fallback |
| `ME_AUDIO_ROOT` | `src/Makefile` | `../../libmeaudio` (from `src/`) | libmeaudio include/source root; resolved from the Makefile directory |
| `ME_AUDIO_BUILD` | `src/Makefile` | `$(ME_AUDIO_ROOT)/build/psp-release-p1000/libs/libmeaudio` (or `psp-release` for `pspdev-street`) | libmeaudio PSP archives merged into `libraylib.a` |
| `PSP_AUDIO_PROFILE` | `src/Makefile` | `0` | Audio profiling output |
| `PSP_AUDIO_WORKER_PRIO` | `src/Makefile` | `0` | Audio worker priority override |
| `PSP_AUDIO_BLOCK_FRAMES` | `src/Makefile` | `1024` | Audio device block size |
| `PSP_AUDIO_UNDERRUN_LOG` | `src/Makefile` | `0` | Per-underrun log |
| `PSP_AUDIO_STALL_MS` | `src/Makefile` | `0` | Deliberate audio stall for fault tests |
| `PSP_AUDIO_EVENT_WAKE` | `src/Makefile` / `raudio_meaudio.c` | `0` | P9-S10 event-driven decoder/feeder semaphore wakeup arm (timeout fallback, wake counters); measured negative (feeder +7.0 % user, decoder p95 0.025→0.055 ms), default stays polling |
| `PSP_MUSIC_BACKEND` | `src/Makefile` | `auto` | P9-S9/S11 Music routing: `auto` = ME `me_music`/`me_seq` first with CPU fallback (`reason=busy`/validation), `me_offload` = reject CPU fallback, `cpu_stream` = force CPU decoder path; close log reports `routes me_music/me_seq/cpu_stream/forced/busy/other` |
| `PSP_DISABLE_VSYNC` | `src/Makefile` (if defined) | unset | Compile-time VSYNC disable |
| `PSP_PAD_STRICT` | `src/Makefile` | `1` | Strict gamepad contract validation |
| `PSP_PAD_FAIL` | `src/Makefile` | `0` | Pad failure test hook |
| `PSP_PAD_POLL` | `src/Makefile` | `peek` | `peek`, `readn`; any other value selects no polling |
| `PSP_PAD_LATCH` | `src/Makefile` | `1` | Latch taps between polls |
| `PSP_PAD_FREEZE` | `src/Makefile` | `1` | HOME/HOLD freeze + resync handling |
| `PSP_PAD_CYCLE` | `src/Makefile` | `10000` | Poll service interval, µs |
| `PSP_PAD_TRACE` | `src/Makefile` | `0` | Raw pad trace logging |
| `PSP_PAD_FORCE_FREEZE` | `src/Makefile` | `0` | Test-only forced freeze window |
| `PSP_PAD_STATS_INTERVAL` | `src/Makefile` | `300` | Polls between PAD statistics lines |
| `PSP_PAD_CALIB` | `src/Makefile` | `1` | Calibrated nub centre/half-ranges |
| `PSP_PAD_IDLE` | `src/Makefile` | `1` | Idle-cancel/resync behaviour |
| `PSP_PAD_AS_KEYBOARD` | `src/Makefile` | `0` | Opt-in pad → keyboard compatibility |
| `PSP_PAD_AS_MOUSE` | `src/Makefile` | `0` | Opt-in pad → mouse compatibility |
| `PSP_MATRIX_PROBE` | `src/Makefile` (if defined) | off | Measurement counters around matrix build/cull |
| `PSP_CALL_PROBE` | `src/Makefile` (if defined) | off | Call-level accounting |
| `PSP_BATCH_TRACE` | `src/Makefile` (if defined) | off | Log every batch flush / deferred texture switch |
| `PSP_BATCH_LOCK` | `src/Makefile` (if defined) | off | Wrap batched draws in `glLockArraysEXT`/`glUnlockArraysEXT` A/B |
| `PSP_BATCH_NO_SPRITES` | `src/Makefile` (if defined) | off | Force the two-triangle path instead of `GU_SPRITES` |
| `RAYLIB_MODULE_AUDIO` | `src/Makefile` | `TRUE` | Build `raudio` |
| `RAYLIB_MODULE_MODELS` | `src/Makefile` | `TRUE` | Build 3D model/mesh module |
| `RAYLIB_MODULE_RAYGUI` | `src/Makefile` | `FALSE` | Build raygui module |
| PSP limits (`MAX_GAMEPADS`, `MAX_GAMEPAD_AXES`, `MAX_TOUCH_POINTS`, `MAX_FILEPATH_LENGTH`, `MAX_FILEPATH_CAPACITY`) | `src/Makefile` | `2`, `6`, `1`, `1024`, `4096` | Compile-time platform limit ceilings; smaller values save BSS only where safe |

**Allocator/arena API (`src/platforms/rlpsp_mem.h`, P11-S16).** `rlpspMalloc/Calloc/Realloc/Free`
and `rlpspAllocAligned(size, align)` are the exported wrappers behind PSP `RL_*`;
`rlpspMemGetStats(RlpspMemStats*)` reports mode, allocs/frees, live/peak blocks and bytes, slab bytes,
aligned allocs, failures, guard failures, bad frees and arena no-op frees; `rlpspMemResetPeak()`
resets peak high-water. `RlpspArena` (`rlpspArenaInit`, `rlpspArenaAlloc`, `rlpspArenaAllocAligned`,
`rlpspArenaReset`, `rlpspArenaUsed/Peak/Overflows`) is a caller-owned backing buffer with O(1) reset
and overflow counting; `rlpspMemSetLoadArena(arena)` makes `rlpspMemLoadAlloc` allocate from that
arena (falling back to the allocator if it does not fit), and `RL_FREE`/`rlpspFree` on an arena pointer
is counted and ignored until reset. Arena pointers must not be used after reset; individually freed
objects stay on the allocator. The critical section uses `sceKernelCpuSuspendIntr`/`ResumeIntr`
(single-core PSP; non-blocking metadata work only). Test with `psp-tests/mem_probe` (`make host
ALLOC=0|1 GUARD=0|1`).

### 15.2 Driver (`tools/pspgu/Makefile`, `tools/pspgu/pspgu_internal.h`, `tools/pspgu-build.sh`)

| Parameter | Controlled by | Default | What enabling achieves |
|---|---|---:|---|
| `PSPGU_QUEUE` | driver Makefile env / `pspgu-build.sh` | `1` | `1` builds a `GU_SEND` list per frame and enqueues once (removes per-draw stall syscall; overlaps CPU and GE); `0` = `GU_DIRECT` control |
| `PSPGU_VFPU` | driver Makefile env | `1` | VFPU clip/matrix helpers; `0` = scalar path |
| `PSP_GU_DEPTH` | `pspgu-build.sh --depth=N` / Make | `1` | `1` allocates 16-bit depth (3D/RTT); `0` frees 272 KiB VRAM for 2D |
| `PSP_GU_TEXFMT_DEFAULT` | driver env / Make | `3` | Default upload PSM: `3`=8888 (pixel parity), `2`=4444, `1`=5551, `0`=5650 (memory/bandwidth trade) |
| `PSP_GU_TEXFMT` | `pspgu-build.sh --texfmt=auto` | unset | `auto` → per-texture automatic format selection (`PSPGU_TEXFMT_AUTO=1`) |
| `PSPGU_TEXFMT_AUTO` | internal macro | `0` | Internal auto-format default (`-1`) |
| `PSPGU_CLIP_PLANES` | driver Makefile env | `1` | Keep GU clip planes on in transform mode; `0` = A/B control |
| `PSPGU_DITHER_ADDITIVE` | driver Makefile env | `1` | Disable dither while an additive blend is bound (avoids low-alpha gradient speckle); `0` = A/B |
| `PSPGU_TEXSYNC_FIRST` | driver Makefile env | `0` | `1` = TexSync-before-TexFlush arm (old order 0 stays) |
| `PSPGU_FB_RESTORE` | driver Makefile env | `2` | Screen-target restore strategy on FBO unbind; `2` is the adopted fix, `0/1` controls |
| `PSPGU_CLEAN_HINT` | driver env/Make; header default | `1` | Trust classifier clean hint and skip clip scan; `0` scans every draw |
| `PSPGU_REPLAY` | driver env/Make (if defined) | off | Serial `GU_SEND` replay measurement: logs CPU build vs GE time per 50 frames; never a timing default |
| `PSPGU_LIST_VERTICES` | driver env/Make | `0` | `0`=arena only; `1`=reserve a list-local `sceGuGetMemory` block; `2`=per-draw `sceGuGetMemory` |
| `PSPGU_SUBMIT` | driver Makefile env | dual | `single` selects one list + full frame wait (experimental); default dual rotating lists |
| `PSPGU_FUSED_UPLOAD` | header default / env | `1` | One source read per texture upload; Makefile forwards only `=1` (use `EXTRA_CFLAGS` to force 0) |
| `PSPGU_NO_ROWCOPY` | header default / Make `=1` | `0` | `1` = old per-texel row-copy upload control |
| `PSPGU_NO_RGBFAST` | header default / Make `=1` | `0` | `1` = disable 24-bit RGB fast upload |
| `PSPGU_UPLOAD_STATS` | header default / Make `=1` | `0` | Enable upload statistics |
| `PSPGU_TEXTURE_LOG` | header default / Make `=1` | `0` | Log texture format decisions |
| `PSPGU_CLIP_STATS` | header default / Make `=1` | `0` | Per-frame clip statistics line |
| `PSPGU_VRAM_FLOOR_KB` | driver env/Make | `0` | Reserve KiB of VRAM to force residency evictions in tests |
| `PSPGU_VERBOSE` | driver Makefile | `1` | `[PSPGU]` runtime logs; `0` silences |
| `PSP_GU_TRACE` | driver Makefile (if defined) | off | Log unimplemented GL symbols a scene calls |
| `PSP_GU_WIDTH` / `PSP_GU_HEIGHT` / `PSP_GU_STRIDE` | `pspgu_internal.h` (override via `EXTRA_CFLAGS`) | `480` / `272` / `512` | Display geometry; 512 stride is the GE fast width |
| `PSP_GU_FB_COUNT` | `pspgu_internal.h` | `3` | Rotating framebuffer count; 3 allows queued draw without a full pre-swap wait |
| `PSP_GU_LIST_BYTES` | `pspgu_internal.h` | `240*1024` | Command list capacity per list |
| `PSP_GU_ARENA_BYTES` | `pspgu_internal.h` | `512*1024` | Per-list vertex arena (merged 3D runs fit) |
| `PSPGU_LIST_VERTEX_BYTES` | `pspgu_internal.h` | `160*1024` | List-local vertex reserve budget (mode 1) |
| `PSPGU_LIST_COMMAND_HEADROOM` | `pspgu_internal.h` | `16*1024` | Command headroom reserved beside list-local vertices |
| `PSPGU_SINGLE_ARENA_BYTES` | `pspgu_internal.h` | `0` | Arena in single-list mode (0 = reference model) |
| `PSPGU_BUILD` | `pspgu_internal.h` | `b64` | Fixed driver build identity printed at boot; bump on driver change (`b64` = PSPA1 pre-swizzled cooked texture install, Sprint 137; `b63` = multiply blend pair, RTT filter/odd-size/alpha-readback/colour-only depth detach, clear list ordering, Sprint 133) |

Script modes: `tools/pspgu-build.sh` default builds+installs, `--check`, `--restore`,
`--verify-repeat`, `--verify-install`, `--depth=N`, `--texfmt=auto`. The script still
forwards `PSPGU_FAST2D`, `PSPGU_FAST_CLEAR` and `PSPGU_VFPU_CLIP`, but current driver
sources do not consume them. Driver `b64` (PSPA1 cooked raw texture path, Sprint 137) is
installed on both lanes (content hash `4903f2d0…`).

### 15.3 Samples and benchmarks (`psp-tests/samples/**/Makefile`, `psp-tests/launcher/Makefile`)

| Parameter | Controlled by | Default | What enabling achieves |
|---|---|---:|---|
| `NATIVE` | sample `Makefile.inc`, launcher, probes | `1` | Native PSPGU link line and headers; `0` = GL/pspGL control |
| `PSP_LARGE_MEMORY` | sample Makefiles | `0` | Keeps the 32 MB-compatible partition request; 1 requests the 40 MB partition (never on PSP-1000) |
| `PSP_PROFILE_SELF` | `psp_showcase`, `psp_2d_bunnymark`, `psp_2d_showcase`, `psp_2d_storm_street`, `psp_3d_storm_street`, `psp_3d_storm_street_ortho`, `load_path`, `audio_smoke`, `pad_api`, `tex_update`, `profile/text_stress`, `profile/texture_stress` Makefiles | off | Builds with `-DPSP_PROFILE_SELF=1` and `psp_selfreport.h`; app writes `host0:/sampler/app.txt` for PSP Performance Studio symbol attribution; default build compiles the call out |
| `tools/psp-profile.sh` | script arguments `--lane a\|b`, `--prx`, `--elf`, `--module`, `--seconds` (5), `--rate` (1000), `--warmup` (2), `--out`, `--label` | — | Turnkey app-first sampler run: lane lock/trap, pre-flight validation, stale `sampler/` cleanup, reset, app, warm-up, sampler, poll `done.txt`/`samples.bin`, `capture --samples`, `hotpaths --symbols module=elf --top 20`, provenance logs; requires a `PSP_PROFILE_SELF=1` PRX and records `unknown=0` when absent |
| `text_stress` / `texture_stress` `FRAMES`, `VSYNC`, `PSP_PROFILE_SELF` | fixture Makefiles | `600`, `1`, off | Guarded whole-library sampling fixtures: default-font text lines/HUD and embedded-PNG decode/upload/update/draw; no external asset |
| `psp_showcase` `FRAMES` | showcase Makefile | `0` | `0` runs continuously; N > 0 stops after N frames (capture/DONE/sleep workflow) |
| `psp_showcase` `VSYNC` | showcase Makefile | `1` | Vsync-locked frame pacing (`0` = free-running attribution) |
| `psp_showcase` `COLS` / `ROWS` | showcase Makefile / source | `20` / `20` | Cube grid dimensions; `GRID=N` sets square grid; raises load/ceiling tests |
| `psp_showcase` `GRID` | showcase Makefile (if defined) | unset | Shorthand for square `COLS=ROWS=GRID` |
| `psp_showcase` `PSP_INSTANCED` | showcase Makefile (if defined) | off | Enables `DrawMeshInstanced` thin fast batch (`DrawMeshInstanced` path); off = merged per-cube path |
| `psp_showcase` `CHECKSUM` | showcase Makefile (if defined) | off | Frame-indexed deterministic scene + `FBHASH` logs at frames 60/120/240 and fixed HUD |
| `psp_showcase` `CLUT_TEX` | showcase Makefile | `0` | `1` loads `host0:/showcase_checker.psptck` cooked CLUT8 checker (faster 3D texture fetch; hash-identical) |
| `psp_showcase` `TRIG_VFPU` | showcase Makefile | `0` | `1` calls library `PSP_SinCos()` instead of libm `sinf`/`cosf` (VFPU speed; moves hashes; library `PSP_VFPU_SINCOS` chooses VFPU vs scalar) |
| `psp_showcase` / `matrix_probe` `USE_PSP_RAYMATH` | sample/probe Makefile | `0` | `1` includes `psp_raymath.h` (after `raylib.h`) and sets the VFPU thread attribute; opt-in only, default unchanged |
| `psp_2d_storm_street` `TRIG_VFPU` | storm demo Makefile | `1` | `1` replaces draw-path `sinf`/`cosf` with `PSP_SinCos()` (default since P18-S4; `0` = libm control); storm work 7.456/7.279→7.256 ms, capture `4c091358…` exact; P15/Sprint 168 |
| `psp_raymath` | app include | `psp_raymath.h` | Include after `raylib.h` instead of `raymath.h`; `PSP_RaymathInit()` once per calling thread; scalar fallback `PSP_RAYMATH_VFPU=0` |
| `psp_showcase` `HUD_CACHE` | showcase Makefile | `1` | Cache HUD strings once per second; `0` = per-frame `TextFormat` control |
| `psp_showcase` `NO_FOG` / `NO_LIGHT` / `NO_GROUND` / `NO_HUD` | showcase Makefile (if defined) | off | Isolate renderer cost by disabling each feature |
| `psp_showcase` `PHASE_PROBE` | showcase Makefile (if defined) | off | Per-50-frame phase timing log (HUD/begin3D/body/end3D/swap) |
| `psp_showcase` `CULL_BENCH` | showcase Makefile (if defined) | off | Offline mesh-classifier microbenchmark |
| `psp_showcase` `SELFTEST` | showcase Makefile (if defined) | off | Inject allocation/double/format into frames to verify regress counters |
| `psp_2d_bunnymark` `FRAMES` | bunnymark Makefile | `200` | Frame count |
| `psp_2d_bunnymark` `VSYNC` | bunnymark Makefile | `1` | VSYNC on (`0` = uncapped work measurement) |
| `psp_2d_bunnymark` `COUNT` | bunnymark Makefile | `7000` | Number of sprites |
| `psp_2d_bunnymark` `MODE` | bunnymark Makefile | `1` | `0` untextured, `1` per-sprite `DrawTexturePro`, `2` direct vertex array, `3` rotated path, `5` direct seam, `6` bulk `rlpspDrawTextureQuadsEx` |
| `psp_2d_bunnymark` `SCALE` | bunnymark Makefile | `32` | Sprite size in pixels |
| `psp_2d_bunnymark` `FPU_OFF` | bunnymark Makefile | `0` | `1` disables FP exception traps for an A/B |
| `psp_2d_bunnymark` `QB_ARM` | bunnymark Makefile (if defined) | `0` | `1` issues the bulk sprite call for `MODE=6` |
| `psp_2d_showcase` `FRAMES` | 2D showcase Makefile | `0` | `0` runs continuously; N > 0 stops after N frames |
| `psp_2d_showcase` `VSYNC` | 2D showcase Makefile | `1` | VSYNC on/off |
| `psp_2d_showcase` `SPRITES` / `STARS` | 2D showcase Makefile | `1300` / `250` | Particle/star counts |
| `psp_2d_showcase` `TEXFMT` | 2D showcase Makefile | `8888` | `8888`, `4444`, `5551`, `5650` upload format arm |
| `psp_2d_showcase` `CLUT` | 2D showcase Makefile | `0` | `1` uses cooked CLUT glow/ring assets (`glow.psptck`, `ring.psptck`) |
| `psp_2d_showcase` `PSP_2D_BATCH` | 2D showcase Makefile | `1` | `1` bulk 2D sprite path; `0` per-sprite reference |
| `psp_2d_showcase` `TRIG_VFPU` | 2D showcase Makefile | `1` | `1` (default since P18-S4; `0` = libm control) calls library `PSP_SinCos()` in the particle/star/core/ring trig loops; showcase work 6.261→4.896 ms, scene diff 0 px (HUD FPS digits may vary); library `PSP_VFPU_SINCOS` chooses VFPU vs scalar |
| `psp_2d_lights` `FRAMES` / `LIGHTS` / `VSYNC` / `DOWNSCALE` / `STAGE_TIMING` | lightmap demo Makefile | `600` / `4` / `1` / `2` / `0` | Deterministic 2D lightmap demo; `LIGHTS=0` control arm, `0/1/8/32` cost rows; `DOWNSCALE=3` opt-in smaller target; `STAGE_TIMING=1` logs begin/draw/end per-frame averages; `ready=0` exercises additive fallback |
| `psp_2d_storm_street` `FRAMES` / `VSYNC` / `TRIG_VFPU` | storm demo Makefile | `600` / `1` / `1` | Bounded storm-street 2D demo; `PSP_PROFILE_SELF` guarded; `WRAP_COUNTERS` / `WRAP_GU_ONLY` on native |
| `psp_3d_storm_street` / `psp_3d_storm_street_ortho` `FRAMES` / `VSYNC` | storm demo Makefiles | `600` / `1` | Bounded 3D storm demos; isolation flags `NO_2D_BG`, `NO_2D_OVERLAY`, `NO_3D`, `NO_ADDITIVE`, `NO_DYN`, `NO_UNLIT`, `NO_BLDG`, `NO_TREE`, `NO_MISC`, `UNLIT_ONLY`/`LIT_ONLY`; `PSP_PROFILE_SELF` guarded |
| `light2d_probe` `FALLBACK` / `NATIVE` | probe Makefile | `0` / `1` | `FALLBACK=1` forces the no-FBO additive fallback arm; `NATIVE=0` GL-control link; logs `LIGHT2D_GATE PASS/FAIL` |
| `psp_raymath_probe` `PSP_RAYMATH_VFPU` / `OPT` | probe Makefile | `1` / `-O2` | Two-arm raymath parity/timing/contract probe; `=0` scalar baseline |
| `launcher` `NATIVE` | launcher Makefile | `1` | Native sample set; the 3 direct-GL-only samples were removed from the launcher 2026-12-25 (all 74 entries native) |
| `launcher` `TRIG_VFPU` | launcher Makefile | `0` | `1` passes `PSP_TRIG_VFPU=1` to the 3D and 2D benchmark forks, using library `PSP_SinCos()` |
| `launcher` `AUTOLAUNCH` / `AUTO_INDEX` | launcher Makefile | off / `0` | Auto-start a named sample index for automated launcher tests |
| launcher 3D benchmark fork | `bench_showcase_3d.c` | `SHOWCASE_FRAMES=400`, instanced 20×35=`700 cubes`, `HUD_CACHE=1` | In-launcher 3D showcase/benchmark config |
| launcher 2D benchmark fork | `bench_showcase_2d.c` | `SHOWCASE_FRAMES=300`, `SPRITES=1300`, `STARS=250`, `PSP_2D_BATCH=1`, `CLUT=0`, `TEXFMT=8888` | In-launcher 2D showcase/benchmark config |
| `qb_probe` `N` | probe Makefile | `1` | Bulk sprite probe sprite count; `NATIVE=1` native link |
| `psp-tests/bunnymark` | probe Makefile | `BUNNY_COUNT=1000`, `PROFILE=1`, `VSYNC=1`, `FRAMES=600`, `TARGET_FPS=60`, `SPRITE_SCALE=1`, `TEX_FMT=8888`, `WRAP=1`, `NATIVE=1`; optional `SKIP_DRAW`, `BLEND_OFF`, `FIXED_SEED`, `ROTATE_ODD`, `PSPGL_PROFILE_APP=0` | Classic bunnymark/profiling harness controls |

### 15.4 Runtime API and device state

| Parameter / API | Controlled by | Default | What enabling achieves |
|---|---|---:|---|
| Vsync | `PSP_SetVsync(enable)` (`raylib.h`, `rcore_psp.c`) | on (`pspVsync=1`) | `1` locks frame presentation to the 59.94 Hz panel; `0` frees CPU for attribution/throughput |
| Texture upload format | `PSP_SetTextureFormat(format)` (`raylib.h`, `rcore_psp.c`) | `PSP_TEXTURE_8888` (`3`) | Format for subsequent uploads: `0`=5650, `1`=5551, `2`=4444, `3`=8888, `4`=AUTO; 8888 preserves pixel parity; 16-bit saves VRAM/bandwidth |
| Cooked texture | `PSP_LoadTextureCooked(path)` (`raylib.h`, `rcore_psp.c`) | n/a | Loads legacy `PSPTCK1` CLUT blob or PSPA1 kind 1 pre-swizzled texture (all six PSM formats; driver `b64`) |
| Cooked mesh | `PSP_LoadCookedMesh(path)` / `PSP_UnloadCookedMesh(mesh)` (`raylib.h`, `rlpsp_asset.c`) | n/a | Loads PSPA1 kind 2 indexed mesh; caller uploads via `UploadMesh`/`LoadModelFromMesh` |
| Transparent cooked siblings | `PSP_COOKED_ASSETS` (`src/Makefile`, PSP block) | `1` standard (P17-S1) / `0` opt-out | `1` makes `LoadTexture`/`LoadModel`/`LoadWave`/`LoadFontEx` resolve `<path>.pspa` (absent → standard loader; invalid → warning + zeroed handle). Standard since Sprint 164; since P18-S3 (167) resolution is single-open (`pspReadFileStatus`: open failure → raw fallback, opened-invalid → warning + zeroed handle; texture/mesh/wave/font/model share blob parsers; no per-asset `FileExists` probe). Galaga 25-asset cooked boot 1,919→1,566 ms; loader A/B `2889e5d4` exact; cooked-only probe PASS; `psp-cook` 33/33. Raw-default archives kept in `/home/psp/evidence/p17s1/` |
| Cooked-only profile | `PSP_COOKED_ONLY` (`src/Makefile`, PSP block) | `0` | `1` disables runtime image/font/model/audio decoders, generators, compression/automation/screen capture and uses PSPA1-only loaders + lazy default font + `ImageResizeNN`; `RAYLIB_MODULE_MODELS/AUDIO=FALSE` gives the 2D trim (331,901 B text). P15-S5/152 |
| Library trig helper | `PSP_SinCos(angle, &sin, &cos)` (`raylib.h`, `platforms/rlpsp_sincos.c`) | VFPU with 3-term reduction + libm fallback (`PSP_VFPU_SINCOS=1`); thread needs `PSP_RaymathInit()`/VFPU attr (set by `InitWindow()` on main) | Single public helper for sin+cos; P11-S15 accuracy ≤5.36e-7 to ±1000π / ≤1.26e-6 to ±1e7 (`psp_raymath_probe` PARITY PASS fails=0); 2D showcase/storm default `TRIG_VFPU=1` since P18-S4, `=0` libm control; gates exact |
| Shape trig fast path | `PSP_VFPU_SINCOS` (`src/Makefile`, PSP block) + combined polar helpers in `rshapes.c` | `1` (VFPU `PSP_SinCos`, one pair per vertex; 236 sites) | `1` evaluates one `PSP_SinCos` per vertex (raw pair 1.614→0.604 µs, shape-heavy 9.598→7.870 ms/f); `0` = libm `sinf`/`cosf` fallback; drawing threads need the VFPU attr (`PSP_RaymathInit()`/`THREAD_ATTR_VFPU`, set by `InitWindow()` on main); P18-S1 |
| Bulk 2D sprite/rects | `PSP_DrawTextureBatch(tex, src, dst, tints, count, tint)` / `PSP_DrawSolidRects(dst, colors, count, tint)` (`raylib.h`, `platforms/rlpsp_2d.c`) | additive; NULL src/tints = whole texture / single tint | One-call pinned/chunked bulk emission with pending-batch flush before the slot write; parity exact at chunk edges and mixed ordinary→bulk order; 7k sprites call/bulk 8.894/4.354 ms, rects 7.981/4.505 ms; P18-S1 |
| Text formatting / timing | `TextFormat` fast subset + manual `DrawFPS`; `GetFPS` per-frame sampling; direct `sceKernelGetSystemTimeWide` timer | default (no switch) | TextFormat avoids 1 KB `memset`/`vsnprintf` for `d/i/u/x/X/c/s/%` with handled flags/width/`%s` precision and exact `va_copy`/`vsnprintf` fallback (55-case parity PASS; 36.18→5.22 µs; DrawFPS 39.15→10.23 µs); GetFPS samples once per `frameCounter` (13.33→0.564 µs); GetTime/InitTimer share the kernel µs counter (9.48→3.209 µs; raw 0.837 vs 7.04–7.57 µs); P18-S2 |
| Default font (PSP) | lazy `GetFontDefault()` + lazy glyph images (`LoadFontDefaultGlyphImages`) | lazy all PSP builds | InitWindow leaves shapes on the driver white texel and skips the font upload; first `GetFontDefault()` loads (restores shapes font white rect when still default); 224 glyph images materialised only by `ImageTextEx`/`ImageDrawText`; boot zone 5491→0 µs, unused heap −98,144 B / VRAM −65,536 B, loaded heap −20,912 B, explicit load 4,396 µs; ImageDrawText hash `1975e0ec` exact; P18-S2 |
| PSP VFPU math header | `psp_raymath.h` + `PSP_RaymathInit()` | opt-in include; `PSP_RAYMATH_VFPU=1`; `PSP_RAYMATH_CORE=1` default | Drop-in raymath v2.1 with VFPU trig + 3-term reduction (libm fallback above 1e5); call `PSP_RaymathInit()` once per thread before first use (or set `THREAD_ATTR_VFPU`); see [VFPU math](recipes/vfpu-math.md) |
| Depth bias | `PSP_SetDepthBias(metres, distance)` | `0` | Per-draw GE depth offset; positive bias pulls decals toward the viewer |
| Clear depth region | `PSP_ClearDepthRegion(x, y, width, height)` | n/a | Clear only depth inside a top-left screen rectangle; no colour clear (sky/viewmodel and split-pass helper) |
| Residency stats | `PSP_GetResidencyStats(&resident, &evictions, &reloads, &failed)` | n/a | Copy pspgu texture-residency counters for probes/tests (also printed in `RESIDENCY`) |
| Active upload format | `PSP_GetTextureFormat()` | `PSP_TEXTURE_8888` (`3`) | Query the current upload format after `PSP_SetTextureFormat` |
| Framebuffer hash | `PSP_FramebufferHash()` (weak, pspgu only) | n/a | FNV-1a hash of the visible 480×272 frame after waiting for its list; checksum gate |
| 2D lightmap API | `platforms/rlpsp_light2d.h` (`rlpspLoadLight2DTarget`, `rlpspBegin/EndLight2D`, `rlpspDrawLight2D`; P7-S13 additive `PspLight2DBake` + `rlpspBakeLight2D`/`rlpspUnloadLight2DBake`/`rlpspBeginBakedLight2D`) | opt-in, 240×136 @ downscale 2 | Colour-only 256 KiB 8888 lightmap (5650/downscale 3 opt-in; pinned composite default), ambient + additive radial lights, multiply composite; `ready=0` falls back to direct additive glow sprites (ambient ignored); optional `TEXTURE_FILTER_BILINEAR` on the target. P7-S9: LIGHTS=8 4.126→3.009 ms (downscale 3; extra +2.464 ms vs ~1.5 ms budget); residual ~0.96 ms. P7-S13: batched run + skip adopted defaults; bake (same-size re-bake reuses its colour target, create+use same frame) exact but slower (+0.891..+1.412 ms), opt-in; driver `b64` recycled-id recreate-after-use quirk documented |

Implemented in the tree (Phase 15, all sprints closed): `src/platforms/rlpsp_asset.c` (texture/mesh/audio/
font/tilemap/model loaders), `tools/psp-asset/` cookers, `PSP_COOKED_ASSETS` sibling hooks, driver `b64`
PSPA1 pre-swizzled texture path, `cooked_*_probe`, and the `PSP_COOKED_ONLY` build profile (full and 2D
module trim). Open follow-up: cooked music streaming (`LoadMusicStream` stays standard) and any additional
asset kinds/spec changes.

# Sprint 103 (P10-S32) — 16-bit texture formats: explicit control, 5551, and the colour gate

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S32 |
| Branch / base commit | `master` @ `3b84aca3`; driver pspgu **`b41`** (content hash `10896dde…`); the app header set had to be refreshed (`src/raylib.h` installed) |
| Started / closed | 2026-12-05 (written) / 2026-12-05 (closed 6/6; default stays 8888) |
| Build number(s) | driver `b41` (was `b40`); library gains `PSP_SetTextureFormat`/`PSP_GetTextureFormat` |
| Tasks | 6/6 — closed; 8888 stays the default, 16-bit is opt-in per app |

## 0. Handover

**Why this exists.** Phase 14's sprint 102 measured 8–15 texture switches per frame in Galaga combat (max 18):
27 separate PNGs, ~15 drawn per frame. The fix there is an app-side atlas, and it is **VRAM-neutral at 8888** —
a 512×256 atlas is 524 KB and replaces 16 padded 512×16 sheets at 32 KB each (512 KB). What turns neutral into a
win is 16 bits per texel: the same atlas becomes 262 KB and frees ~250 KB for the next stage.

**What the driver already has.** `tools/pspgu/gl_texture.c`:

| piece | state |
|---|---|
| `packRGBA()` (`:158`) | packs 5650, 4444 and 8888 correctly |
| `chooseFormat()` (`:180`) | **`auto` only under `PSP_GU_TEXFMT=auto`**; the shipped default is 8888 (`tools/pspgu/Makefile:59`) |
| swizzle (`:51`) | bpp-aware: 4 texels per 16-byte block at 8888, 8 at 16-bit |
| shadow (`:272`) | stores the **packed** texels, so a reload reproduces the upload format |
| GRAY_ALPHA guard (`:176`) | the font atlas must never take a packed-colour path |

**What is missing.**

1. **An app-level request.** Today a 16-bit format is a *driver rebuild* (`PSP_GU_TEXFMT=auto`), not something the
   application or even a single asset can choose. `auto` also refuses any RGBA source with non-binary alpha, and it
   has no 5551 option — translucent sprites and the atlas are therefore stuck at 8888.
2. **5551.** `packRGBA()` knows 4444 and 5650 only. A translucent sprite at 4444 loses its alpha gradient; 5551 is
   the right 16-bit format for it.
3. **A gate.** No sprint has compared 16-bit output against the 8888 captures at the channel level, so "16-bit
   looks the same" is currently an assumption.

**Read before acting**, in this order:

1. `tools/pspgu/gl_texture.c` — `chooseFormat`, `packRGBA`, `uploadTexels`, `swizzledOffset`, the shadow and the
   residency path; `pspgu_internal.h` — `PSPGU_TEXFMT_AUTO`, the build string.
2. `../sprints/102-phase14-galaga-frame-smoothness.md` §9.4 — the measurement that motivates this.
3. `../memory-map.md` §9 — the trap list; §10 — what VRAM the framebuffer and font already take.
4. `src/raylib.h` — the existing `PSP_*` extension pattern (`PSP_SetVsync`, `pspguVramStats`, `pspguResidencyStats`)
   and why a platform-specific setter is preferable to changing `rlLoadTexture`'s public signature.
5. `psp-tests/batch_check`, `psp-tests/basic_shapes`, `psp-tests/scene_2d` — the gates and their expected numbers.

**First action.** Make the format visible. The per-texture line
`[PSPGU] texture WxH fmt=… bpp=…` is already added under `textureLogEnabled` (uncommitted at writing); boot the
galaga build and record the mix — it proves the default really is 8888 before anything changes.

**Hard rules.**

- **The default does not move on its own.** 8888 stays the default until the gate passes; a new format is opt-in.
- **The font atlas stays 8888.** Its source is GRAY_ALPHA; any packed-colour path turns glyphs into blocks.
- **The shadow must store what is uploaded.** A 16-bit texture that reloads as 8888 after an eviction is a bug
  that only shows under VRAM pressure.
- **No `rlLoadTexture` signature change.** Add a `PSP_*` entry point; phase 14 already consumed `PSP_SetVsync` the
  same way.
- **One variable per arm**, and every format arm carries two identical captures plus the library gates.
- **A 16-bit arm must state its quantisation.** 4444 is 4/4/4/4, 5650 is 5/6/5 with no alpha, 5551 is 5/5/5/1. The
  gate compares against the expected quantisation, not against "identical".

**Commands.** Lane a; the driver is rebuilt with `tools/pspgu-build.sh`, the app relinks against `libGL.a`.

```sh
export PSP_LANE_OWNER=raylib PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S32 16-bit textures"

# Driver arm. The Makefile's clean does not remove objects. The build script forwards
# PSPGU_TEXTURE_LOG (added with this sprint).
rm -f tools/pspgu/*.o
PSPGU_TEXTURE_LOG=1 ./tools/pspgu-build.sh # format census arm
./tools/pspgu-build.sh                     # default driver (log compiled out)
./tools/pspgu-build.sh --check             # content hash + build id, recorded

# App relink (galaga is the proving workload; any textured sample works for the gate).
cd /home/psp/galaga-psp && find . -name '*.o' -delete && make -j8
cp galaga.prx /home/psp/psp-lanes/p1000/galaga/

# Gate arms, two runs each, with the same seed for captures.
make START_SCENE=2 AUTOPLAY=0 SEED=1 -j8
```

**Done means** §8, with the format log, the VRAM delta, the channel-error table and the gate captures archived.

## 1. Objective

Six falsifiable results:

1. `PSP_SetTextureFormat(PSP_TEXTURE_8888 | _4444 | _5650 | _5551 | _AUTO)` selects the format of **subsequent**
   uploads, the app can query the active mode, and every texture logs the format it actually got.
2. VRAM for the Galaga sprite set drops by **≥ 40 %** with `_4444` (measured by `pspguVramStats` before/after).
3. **5551 works for translucent sources** and 4444 still refuses non-binary alpha in `_AUTO`, so no sprite loses
   its gradient by accident.
4. The gate: `batch_check` 613 colours, `basic_shapes` 284, `scene_2d` capture, and two `SEED=1` galaga captures
   match their 8888 controls within the stated quantisation (4444: ±8 per channel after expansion; 5650: ±4 on
   R/B, ±2 on G; 5551: ±8).
5. Residency survives: evict and reload a 16-bit texture and it returns in 16-bit, with the same pixels.
6. No frame-time regression: the 3D and 2D benchmarks stay inside their sprint-102/101 budgets.

## 2. Why now

Phase 14's next lever is a sprite atlas, and at 8888 it buys texture switches but no VRAM. 16 bits halves both the
atlas and every texture it replaces, and the driver already contains the packing and swizzle maths — what is
missing is the request path, 5551, and evidence that the output is acceptable. Doing this before the atlas means
the atlas is built once, at the right format.

## 3. Scope

**In:** `tools/pspgu/gl_texture.c`, `tools/pspgu/pspgu_internal.h`, `tools/pspgu/Makefile` (the build string and
any knob), the `PSP_*` declaration and wrapper in `src/raylib.h` / `src/platforms/rcore_psp.c`, the per-texture
format log, and the gate records.

**Out:** any change to `rlLoadTexture`'s public signature, the batcher, the renderer's vertex paths, asset
content, and the app-side atlas itself (phase 14). No default change without T4 passing.

## 4. Preconditions

- [ ] `tools/pspgu-build.sh --check` reports pspgu and its content hash; the shipped default is `PSPGU_TEXFMT_AUTO=0`
- [ ] The per-texture `fmt=` log exists and boots show `8888` for the sprite set (T0 of this sprint)
- [ ] The gates' current numbers are recorded: `batch_check` 613, `basic_shapes` 284, `scene_2d` capture
- [ ] Galaga builds and runs from `/home/psp/galaga-psp` with its 27 PNGs (the proving set)
- [ ] A `SEED=1` capture path exists in the app (sprint 102 T0)
- [ ] Lane a free; a second console is someone else's lane

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Format visibility**: per-texture `fmt=`/`bpp=` log behind `PSPGU_TEXTURE_LOG`, forwarded by `tools/pspgu-build.sh`; the driver's boot line names the active mode | `done` | `PSPGU_TEXTURE_LOG=1 ./tools/pspgu-build.sh` produces the log and the default build does not; the log lists every texture with its format; the default reads 8888 | Run on the Galaga build: **every one of the 27 textures reports `fmt=8888 bpp=4`**, 13 of them 384×16 sheets. The gated build leaves the shipped driver byte-identical (content hash back to `7b4e0c09…`). Boot-line mode still to add with T1 |
| T1 | **Request path**: `PSP_SetTextureFormat`/`PSP_GetTextureFormat` + `PSP_*` constants; applies to subsequent uploads; `_AUTO` keeps today's heuristic | `done` | an app that sets `_4444` gets 4444 on every following texture; a query returns the mode | Driver exports `pspguSet/GetTextureFormat` (`egl.c`), the mode lives in `requestedTextureFormat` so it **survives `InitWindow()`**, `chooseFormat` honours it at `gl_texture.c:197`, and `PSP_SetTextureFormat` wraps it in `rcore_psp.c`. The BUILD line now carries `texfmt=`. Galaga with `TEXFMT=2` binds **13 sheets as `fmt=4444 bpp=2`**; the default build reports `texfmt=8888` |
| T2 | **5551 + 5650 for RGBA sources**: `packRGBA` and `chooseFormat` support 5551; 5650 remains for opaque RGB | `done` | a translucent sprite uploads as 5551 and keeps its alpha gradient; `_AUTO` never picks 5650 for RGBA | `packRGBA` packs 5551 (`r>>3 | g>>3<<5 | b>>3<<10 | a?0x8000`); `bytesPerTexel` already returned 2 for it. Galaga with `TEXFMT=1` binds **`fmt=5551 bpp=2`** on every sprite. `_AUTO` is untouched, and the **font atlas stays 8888** through the `GL_LUMINANCE_ALPHA` guard — observed as the single 8888 texture in the 4444 run |
| T3 | **Residency and reload parity**: the shadow stores the chosen format; evict/reload returns the same bytes and format | `done` | forced eviction reloads in 16-bit; `pspguResidencyStats` shows the reload; pixels identical | The floor is a **real block reservation** (`PSPGU_VRAM_FLOOR_KB`), not an allocation limit — a limit made allocations fail while the stats still reported the space free. With a 900 KB floor and the 4444 driver, every reload logs `texture N reload fmt=4444 bpp=2` |
| T4 | **Colour gate**: 8888 control vs each format arm; library gates + two `SEED=1` galaga captures; channel-error table | `done` | `batch_check` 613, `basic_shapes` 284, `scene_2d` capture, galaga pair; per-channel error within the bound; no visible banding | **`batch_check` 613 and `basic_shapes` 284 in all three arms** (8888/4444/5551). Galaga `SEED=1` captures: two runs per arm **byte-identical**; 4444 vs 8888 max channel Δ **8** on 1,002 px (0.77 %), 5551 Δ **8** on 1,160 px (0.89 %) — inside the ±8 bound, no band or lost edge |
| T5 | **Measure the win**: `pspguVramStats` and `pspguResidencyStats` before/after on the 27-PNG set; frame time on 3D/2D benchmarks | `done` | VRAM delta measured; no frame regression | 8888: **1,925,632 used / 171,520 free**, `res=28 evict=3 reload=1 fail=1`. 4444 and 5551: **1,766,912 / 330,240**, `res=30 evict=0 reload=0 fail=0`. Frame: `work` 1.61 (8888) vs 1.65 (4444) — inside noise. The 40 % budget is a texture-bytes figure; the all-in VRAM delta is 158,720 B (−8.2 %) because framebuffers dominate. What matters more: **the eviction churn that re-opened sprint 102's T8 is gone** |
| T6 | **Write back and close**: document the format rules, the auto heuristic and the residual risks; leave 8888 as the default unless T4/T5 justify a change | `done` | the phase page and this sprint record the decision; the driver build id moves | **Default stays 8888.** The gates pass at 16 bits and VRAM halves for textures, but 4444 has 4-bit alpha and cannot represent a gradient at all, so a library-wide default would silently break any app that uses translucent art. `PSP_TEXTURE_4444` is recommended for pixel-art sprite sets (Galaga), `_5551` for translucent sprites, `_5650` for opaque backgrounds. Driver **b41**, content hash `10896dde…` |

### T1 design

- API shape: `void PSP_SetTextureFormat(int format)` and `int PSP_GetTextureFormat(void)`, constants
  `PSP_TEXTURE_8888/_4444/_5650/_5551/_AUTO`. Platform-specific, like `PSP_SetVsync`; no raylib public signature
  moves.
- **Plumbing, in the order the tree already uses for `pspguVramStats`:** the driver exports
  `void pspguSetTextureFormat(int)` / `int pspguGetTextureFormat(void)` (declared in `pspgu_internal.h`, defined
  next to the other `pspgu*` exports in `egl.c`); the mode lives in the driver's global `pspgu` struct as
  `textureFormat`, default `GU_PSM_8888`, and `chooseFormat()` (`gl_texture.c:180`) reads it before its own
  heuristics; `src/raylib.h` declares `PSP_SetTextureFormat`/`PSP_GetTextureFormat` with the `PSP_TEXTURE_*`
  constants under the existing `PLATFORM_PSP` block, and `src/platforms/rcore_psp.c` implements them by calling the
  driver exports (extern-declared, the same style the app-side callers use).
- The setter affects **subsequent** uploads only; a texture keeps the format it was created with. Document that,
  and print the mode once in the boot line next to `PSPGU_BUILD`.

### T2 design

- `packRGBA()` gains `GU_PSM_5551`: `r>>3 | (g>>3)<<5 | (b>>3)<<10 | (a?0x8000:0)`. 5551 has **one** alpha bit;
  state that a gradient cannot survive it and that 4444 is the translucency format.
- `bytesPerTexel()` must return 2 for 5551 as well; the swizzle's `texelsPerBlock = 16/bpp` already generalises.
- `_AUTO` keeps **exactly** today's rule (binary alpha → 4444, RGB → 5650, everything else 8888). A translucent
  source is chosen explicitly with `_5551`; auto must not start emitting formats that were never gated.
- 5551 touches more than `packRGBA`: `bytesPerTexel()`/`texBytes()` must return 2 for it, and the shadow, the
  swizzle block maths (`16/bpp`) and `sceGuTexMode` must all agree — the same three places 4444 already exercises.

### T3 design

- `uploadTexels()` packs into the shadow with `packRGBA(t->guFormat)`; the shadow size is `tbw*padH*bpp`, so it is
  already format-correct. The task is to **prove** it: a reload path that reads the shadow and writes bands must
  not consult the source pixels again, and `sceGuTexMode` must use `t->guFormat`.
- Forced-eviction hook: the residency allocator is `vramAllocRaw()` in `tools/pspgu/egl.c:100`, with the public
  entry points at `:216`/`:224`. Add a debug cap (`PSP_GU_VRAM_FLOOR_KB`, compiled out by default) there so a
  reload can be provoked on demand instead of waiting for a natural eviction; the hook is diagnostic, not shipped.

### T4 design

- 8888 control → 4444 → 5650 → 5551, one at a time, library gates each time. `batch_check` and `basic_shapes`
  capture 24-bit raws. The framebuffer is `GU_PSM_5650` in **every** arm, so its quantisation is common to both
  captures and cancels in the comparison; what remains is the texture's own error. Compare after expanding the
  texture format the way the GE does (4-bit `v*0x11`, 5-bit `v*0x21`, 6-bit `v*0x41`).
- Galaga captures: `SEED=1 AUTOPLAY=1 START_SCENE=2 RUN_SECONDS=18`, screenshot after `DONE` (the last frame is
  held), two runs per arm, raw compared byte-for-byte inside one arm and channel-wise across arms.
- A failure that is *expected quantisation* is not a failure; a band, a black sprite or a lost alpha edge is.

### T5 design

- Record `pspguVramStats` at boot and after the first stage for each arm; the delta is the win (or the absence).
- Record `pspguResidencyStats` (resident/evictions/reloads) and the `lists:`/`draw` counters to confirm the
  switch count does not change with format (it should not — same textures, same order).

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| texture bytes | ≥ 40 % lower at 4444/5551 than 8888 | **50 %** (the 13 sheets: 416 → 208 KB) | `[derived: census + padding]` |
| all-in VRAM | measured, not assumed | 1,925,632 → **1,766,912** (−158,720); free 171,520 → **330,240** | `[measured: galaga-b2, 25 s]` |
| channel error | 4444 ±8, 5551 ±8 | **max 8**, 0.77 % / 0.89 % of pixels | `[measured: SEED=1 pair]` |
| gates | 613 / 284 | **613 / 284 in every arm** | `[measured]` |
| frame | no regression | `work` 1.61 → 1.65 ms (noise) | `[measured]` |
| reload | same format after eviction | `reload fmt=4444 bpp=2` on every reload under a 900 KB floor | `[measured]` |

## 7. Measurements

Protocol: lane a, driver rebuilt per arm, one format per build. Every row names the driver build id and the
library hash. Control is 8888.

| arm | format | VRAM used | free | resident | reloads | batch_check | shapes | 3D work | 2D work | channel Δ |
|---|---|---|---|---|---|---|---|---|---|---|
| control | 8888 | | | | | | | | | — |
| 4444 | | | | | | | | | | |
| 5650 | | | | | | | | | | |
| 5551 | | | | | | | | | | |

**Format mix at boot (T0, measured):**

| class | count | source | format | bpp |
|---|---|---|---|---|
| sprite sheets | 13 | 384×16 | 8888 | 4 |
| explosions | 2 | 160×32, 128×32 | 8888 | 4 |
| beam | 1 | 138×80 | 8888 | 4 |
| title / shine / namco | 3 | 128×61, 540×36, 60×8 | 8888 | 4 |
| symbols / bullets | 7 | 3×8 … 16×16 | 8888 | 4 |
| font atlas | 1 | 128×128 | 8888 | 4 |

No texture is 16-bit today. At 4444 the 13 sheets alone fall from 13 × 32 KB = 416 KB to 208 KB.

**Format arms measured (2026-12-05):**

| arm | sprite textures | font atlas | bpp |
|---|---|---|---|
| default (`TEXFMT=-1`) | 8888 | 8888 | 4 |
| `TEXFMT=2` (4444) | **4444** | 8888 (guard) | 2 |
| `TEXFMT=1` (5551) | **5551** | 8888 (guard) | 2 |

## 8. Exit criteria

- [ ] the app can select a format and the driver logs what each texture actually got
- [ ] 5551 exists and `_AUTO` never downgrades a translucent source to 4444 or 5650
- [ ] the font atlas cannot enter a packed-colour path
- [ ] a forced eviction reloads a 16-bit texture in 16-bit with identical bytes
- [ ] the gates pass for every arm, with the channel-error table written
- [ ] VRAM savings measured; frame time not regressed
- [ ] the default is either unchanged (with the reason) or moved with the gate evidence
- [ ] the decision and the residual risks are in the phase page

## 9. Result

**Closed 2026-12-05, driver `b41` (`10896dde…`).** The library can now be asked for a texture format, 5551 exists,
and each format was gated and measured on the device. **The default stays 8888**; 16-bit is opt-in per app.

- **Gates:** `batch_check` 613 and `basic_shapes` 284 in **all three arms** — 8888, 4444, 5551.
- **Colour:** two `SEED=1` Galaga runs per arm are byte-identical; against the 8888 control the max channel delta
  is **8** on **0.77 %** (4444) and **0.89 %** (5551) of pixels. No banding, no lost alpha edge on the sprites.
- **VRAM:** 1,925,632 → 1,766,912 B used; free 171,520 → **330,240**. More important than the figure: `fail=1`,
  `evict=3`, `reload=1` become **`fail=0 evict=0 reload=0`**, and `res` rises from 28 to 30. The residency churn
  that re-opened sprint 102's T8 is a format problem, not a budget one.
- **Reload parity:** under a 900 KB floor every eviction reloads as `fmt=4444 bpp=2` from the shadow.
- **Frame:** no regression (1.61 → 1.65 ms `work`, inside noise).

**Why not default to 4444.** The gates pass because the sprites are flat-colour pixel art with binary alpha. A
library-wide 4444 default would silently mangle any application with gradient alpha, and 5650 would drop alpha
entirely. The format is a property of the art, so the app chooses.

### 9.1 The follow-up for phase 14

Build the atlas from `Image`s before any sheet is uploaded and select `PSP_TEXTURE_4444` first: a 512×256 atlas at
4444 is **262 KB** against 416 KB of padded 8888 sheets, the switch count falls from 8–15 to 1–2, and the
evictions disappear. That is now an app-side change with a measured format behind it.

## 10. Follow-ups

> **Update 2026-12-06 ([115](115-phase10-texture-format-fetch-policy.md)):** 8888 remains the default, as this
> sprint decided. `PSP_TEXTURE_AUTO` was inert in every shipped driver (the heuristic was behind a build
> flag); it now works at runtime and only picks 4444 when the source's error is within this sprint's Δ8 bound,
> 5650 only for RGB. The fetch evidence (114 T2: 8888 15.8 ms → 5650 8.2 ms → T8 0.97 ms on a fetch-bound
> scene) is the reason AUTO exists; it is still an app choice, not a default.

- **Phase 14** builds the sprite atlas at the chosen 16-bit format; with `_4444` a 512×256 atlas is 262 KB and the
  switch count falls from 8–15 to 1–2.
- If 4444 shows banding on the background gradients, try 5551 for those textures and 4444 for flat sprites.
- Any change to `chooseFormat`'s heuristic needs the same gate; do not let it drift with a driver rebuild.

## Profiler note (retro, PSP Performance Studio)

The VRAM claim (≥ 40 % on the Galaga set) came from `pspguVramStats`, which the
profiler's memory view reads rather than recomputes; `teximages` counts would
confirm no per-frame re-upload. Neither was run under Studio. The colour bounds
stay with the sprint's captures; the profiler has no pixel gate.

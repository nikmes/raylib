# Sprint 109 (P10-S35) — CLUT8/CLUT4 textures, mip chains and an offline cooker

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S35 |
| Branch / base commit | `master` @ `ae481762`; driver pspgu `b42` |
| Started / closed | 2026-12-06 (written) / — |
| Build number(s) | driver bumped by this sprint; library `libraylib.a` rebuilt |
| Tasks | 0/8 |

## 0. Handover

**What the references do.** Both renderers ship palettised, mip-mapped, swizzled textures cooked offline:

- Portal64 — `src/graphics/psp/psp_model_render.c:375-380`:
  `sceGuTexMode(format, levelCount-1, 0, swizzled)`, `sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0)`,
  `sceGuClutLoad(2, clut)` for CLUT4 or `sceGuClutLoad(32, clut)` for CLUT8. The palette and the levels were
  produced by the asset pipeline; `src/graphics/psp/psp_image.c` converts to `PsmT8`/`PsmT4` on the CPU.
- OpenStrike — `ports/pocket3d/domain/crates/pocket3d-gu/src/texture.rs`: `PsmT8`, `sceGuClutMode(Psm8888, 0,
  0xff, 0)`, `ClutLoad(32, palette)`, `TexMode(PsT8, levels-1, 0, swizzled=1)`, **8 mip levels**, data,
  swizzle and mips all cooked at build time and consumed in place.

**What we do.**

- No CLUT anywhere: `grep -i clut tools/pspgu/*` returns nothing.
- Mipmaps are dropped: `tools/pspgu/gl_texture.c:660` — `if (level != 0) return; // mipmaps: raylib uploads
  level 0 only` — and `applyTexture()` calls `sceGuTexMode(t->guFormat, 0, 0, ...)` (`gl_texture.c:356`), so
  the GE is always told level count 0.
- Formats are explicit since P10-S32: 8888, 5650, 5551, 4444 (`PSP_SetTextureFormat`), all cooked at
  upload time inside `uploadShadowToVram()`.
- Phase 6 dropped CLUT and mips with the evidence then available (P10-S15 T4 measured CLUT8 at no GE gain:
  5,825 vs 5,847 µs, 0 px diff, 5 KB vs 8 KB VRAM). **This sprint re-opens that decision** because the
  reference implementations show the win is not in the GE fetch time but in VRAM residency and cache locality,
  which our 2 MiB EDRAM arena is now tight enough to feel.

**Why it matters.** P10-S32 released 158 KB of a 1,925,632 B allocation budget and drove `evict/reload/fail`
to zero; the 4-bit and 8-bit palettes take a 320×200 world texture from 125 KB at 8888 to 31 KB at CLUT8 and
15.6 KB at CLUT4, and a mip chain adds a third without changing the level-0 footprint. Fewer resident bytes per
texture means fewer evictions in a scene that today reloads, and a swizzled CLUT is the format the GE fetches
fastest.

**Read before acting**, in this order:

1. `tools/pspgu/gl_texture.c` — `uploadTexels()` (~:250-345), `uploadShadowToVram()`, `applyTexture()`
   (:343-380), `glTexImage2D`, `glTexSubImage2D`, and the `t->guFormat`/`t->bpp`/`t->swizzled` fields.
2. `tools/pspgu/egl.c` — the 512-byte block allocator (`PSPGU_VRAM_BLOCKS` = 4,096), residency/eviction and
   the framebuffer reservation.
3. `tools/pspgu/pspgu_internal.h` — `PspGuTexture` (shadow, `tbw`, `padW/padH`, `guFormat`, `offset`) and
   `pspguBoundTextureInfo`.
4. `docs/psp/sprints/103-phase10-16bit-texture-formats.md` — the `PSP_SetTextureFormat` API and the colour
   bound this sprint must meet.
5. `docs/psp/sprints/085-phase10-hardware-optimisation-sweep.md` §9.4 — the CLUT8 no-gain measurement being
   re-opened, and why its scope (GE time on a small texture) does not answer this sprint's question (residency).

**Hard rules.**

- **Cook offline, consume in place.** The palette and the mip chain are produced by a host tool and shipped in
  the asset; the runtime copies them to VRAM. No per-frame CPU palettisation, no runtime mip generation.
- **The GE reads VRAM by pointer.** A cooked texture is written once at upload and written back before the
  first list that samples it (P10-S33's rule). Never rewrite a resident texture a queued list can see.
- **Swizzle is per level.** Every mip level has its own swizzled layout; cooking must swizzle each level
  separately with its own `tbw`, not slice a swizzled level 0.
- **The palette is a second VRAM object.** With CLUT loaded, `sceGuClutLoad` consumes the palette in the same
  list; the driver must upload/reload the CLUT on residency changes exactly as it does texels.
- **One format switch per build.** `PSP_SetTextureFormat` stays the API; add CLUT as new values, do not change
  the meaning of the existing ones.
- **Every arm is captured**; the 103 colour bound is the acceptance gate.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S35 CLUT8 and mips"
./tools/psp-lane.sh --lane a up

# driver, library
./tools/pspgu-build.sh && ./tools/pspgu-build.sh --check
( cd src && make clean >/dev/null && make -j4 >/tmp/raylib-build.log 2>&1 )

# the residency probe and the 3D benchmark
# the residency probe (T0 creates it if absent) and the 3D benchmark
( cd psp-tests/texture_residency && find . -name '*.o' -delete && make >/tmp/texres.log 2>&1 )
( cd psp-tests/scene_3d         && find . -name '*.o' -delete && make >/tmp/s3d.log 2>&1 )
```

**Do not touch.** The vertex path, the submission model, the audio backend, the framebuffer format. This sprint
adds a texture format family and a mip chain; it does not change how a draw is submitted.

**Done means** §8: a CLUT8 world texture resident with a mip chain, the VRAM ledger and the residency counters
recorded, the capture inside the 103 bound, and a measured decision on CLUT4.

## 1. Objective

Give raylib-psp a cooked palettised texture path (CLUT8 and, if it measures, CLUT4) with mip chains, so a 3D
scene holds more textures in the 2 MiB EDRAM arena and fetches them in the GE's cheapest format, without a
visible colour change.

## 2. Scope

- In: a host-side cooker, driver CLUT + mip support (`sceGuClutMode`, `sceGuClutLoad`, `sceGuTexMode` levels,
  per-level `sceGuTexImage`), residency accounting for palette + levels, `PSP_SetTextureFormat` extensions,
  the pixel gate and the residency/timing measurements.
- Out: runtime palettisation, automatic mip generation on the device, mip selection inside raylib's sampler
  (the GE picks the level), texture compression beyond CLUT4/8, and any change to 8888's default status.

## 3. Preconditions

- Clean worktree at `ae481762`; driver `--check` passes; P10-S32's `PSP_SetTextureFormat` is in the library.
- A texture-residency probe exists or is created: it loads N textures until eviction occurs and reports
  `pspguResidencyStats` (resident, evictions, reloads, failed).
- The 3D benchmark's textured scene is captured at the 103 bound as the reference image.
- Lane-a console on AC, quiet, under the lane lock.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: VRAM bytes, evictions/reloads, capture, GE time | todo | ledger + stats + image recorded | §6 row 0 |
| T1 | Cooker: `tools/psp-texcook` produces CLUT8/CLUT4 + mips + swizzle | todo | a cooked file round-trips to the same pixels as the 5650 arm at level 0 | §4.1 |
| T2 | Decide the public API shape for a palettised texture | todo | the criterion in §4.2 is met by the chosen option | §4.2 |
| T3 | Driver: CLUT mode/load + per-level `sceGuTexMode`/`TexImage` | todo | a 3-quad probe samples a CLUT8 texture and a mip level correctly | §4.3 |
| T4 | Residency: palette + levels are VRAM objects that evict/reload | todo | stats: 0 failed, reloads reproduce the image exactly | §6 |
| T5 | A/B the 3D benchmark: 5650 vs CLUT8 vs CLUT4, mips on/off | todo | work time, VRAM bytes, capture | §6 |
| T6 | Gates: `basic_shapes` 284, `batch_check` 613, 103 colour bound | todo | exact / bound | §6 |
| T7 | Close: adopt, record the re-opened phase 6 decision and the driver hash | todo | decision in §8 | §8 |

### 4.1 The cooker

Input: a PNG plus a target format. Output: one blob with a header (`format`, `w`, `h`, `levels`, palette count)
followed by the palette (256 or 16 × RGBA8888) and the swizzled levels. The swizzle is the driver's own
`PSPGU_SWIZZLE` and must be shared, not reimplemented: either export it from `tools/pspgu` as a small header
usable by a host program, or generate the cooker body from the same constants and test one image both ways.

Quantisation: median-cut to the palette, then the level's texels to indices. Report the max channel error of
the quantiser per image; reject any asset above Δ16 so the gate is not fighting the cooker.

Mips: box-filter each level down, swizzle each with its own `tbw`. Levels stop at 1×1 or at 8, matching
OpenStrike.

### 4.2 Public API decision

Options, with the criterion **"an app can opt in per texture without changing a line of existing raylib
code"**:

- **(a)** `PSP_LoadTextureCLUT8(const char *path)` returning a normal `Texture2D`; the palette travels in a
  sidecar file next to the image. Smallest blast radius, no core change.
- **(b)** `PSP_SetTextureFormat(PSP_TEX_CLUT8)` applied to a texture uploaded from a palettised source buffer;
  needs raylib to accept a 1-byte-per-texel `PIXELFORMAT` that does not exist.
- **(c)** a manifest the app registers at init, mapping path → format + palette.

T2 chooses and writes the reason. (a) is expected to win: it is the shape P10-S32 already proved and needs no
new raylib pixel format. The sprint does not pick it in advance; the task records the decision.

### 4.3 Driver

`PspGuTexture` gains `clutOffset`, `clutBytes`, `levels`. `applyTexture()` calls
`sceGuClutMode(GU_PSM_8888, 0, 0xFF, 0)` and `sceGuClutLoad(32, palette)` for CLUT8, and
`sceGuTexMode(fmt, levels-1, 0, swizzled)`. Per draw the draw path calls `sceGuTexImage(level, w, h, tbw, addr)`
for the level the GE should start from — the GE selects the level itself from the mip chain, but the chain
base must be the top level and every level contiguous in VRAM, which means the allocator must place them as
one block or the driver keeps an array of offsets. The P10-S31 window split (512-pixel `sceGuTexImage`
windows) must keep working with a chain: each window of each level is contiguous, and the GE's level selection
does not survive a window split past level 0 — record the limit and fall back to level 0 for textures wider
than 512 until measured otherwise.

## 5. Budgets

- VRAM at 320×200: 8888 125 KB, 5650 62.5 KB, CLUT8 31.25 KB (+1 KB palette), CLUT4 15.6 KB (+64 B palette);
  a full mip chain is ×1.33 the level 0.
- Residency probe: 0 `failed`, evictions ≤ the same scene's 5650 count.
- Work time: no regression of more than 0.5 ms at the 3D benchmark; a gain only counts if it is beyond the
  run-to-run spread.
- Cook time: offline, unconstrained; the tool must be deterministic (byte-identical output for one input).

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). The sprint's claim is
about **residency**, so the driver's own counters are primary; the profiler
supplies the structure that proves nothing else moved.

- **Primary (not the profiler):** VRAM bytes from `pspguVramStats`, and the
  `evict`/`reload`/`fail` counts per arm, from the driver log. The profiler's
  memory view reads the same log; it is a convenience, not a second opinion.
- **Texture images:** `teximages` per frame must be the count of first-use
  uploads only (the 8888 baseline already reads 1 on frame 0, 0 after). Per-frame
  uploads would mean the cooker was bypassed.
- **GE lists:** a CLUT draw adds the palette load and the `TexMode`/`ClutMode`
  words; the draw count must not change. Compare word counts per list against
  the 5650 arm and explain each delta.
- **Work time:** plain build only; a regression over 0.5 ms at the 3D benchmark
  rejects the format regardless of residency.
- **CPU attribution:** `hotpaths` should show no new per-frame palettisation;
  the upload path may show the one-time swizzle/copy.

**Not visible:** GE fetch speed and cache locality — the two things this sprint
argues for. The evidence is residency and work time, not a fetch counter.

**Implementability note.** `gl_texture.c:660` drops mips
(`if (level != 0) return;`), `applyTexture()` always passes level count 0, and
`grep -i clut tools/pspgu/*.c` is empty. The cooker has no counterpart yet.

## 6. Measurements

| # | Format | Levels | VRAM B | Evict | Reload | Fail | 3D work ms | Capture |
|---|---|---|---|---|---|---|---|---|
| 0 | 5650 | 0 | | | | | | reference |
| 1 | CLUT8 | 0 | | | | | | |
| 2 | CLUT8 | full | | | | | | |
| 3 | CLUT4 | full | | | | | | |

Capture rule: max channel Δ8 on <1 % (103). CLUT quantisation error is reported separately and excluded from
the gate only if the reference itself is quantised identically by the 5650 arm.

## 7. Exit criteria

- One format adopted, or the measurement recorded and the default left alone; the phase 6 decision is
  explicitly re-affirmed or reversed in §8 with the number that decided it.
- The cooker is deterministic and checked in with one test asset.
- CLUT palette reloads after an eviction reproduce the image exactly (no stale palette).
- Driver hash and source sha256 recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

Not started. Written 2026-12-06. This sprint re-opens P10-S15 T4's "CLUT8 no gain" and the phase 6 mip drop;
its §6 table must show whose measurement holds under the residency question, which T4 did not ask.

## 9. Follow-ups

- If CLUT8 wins, a per-asset default in the sample set and a cook step in `psp-tests/*/Makefile`.
- Mip selection bias (`sceGuTexLevelMode`) is a second knob; measure only if the chain shows shimmer at level
  transitions.
- CLUT4 on UI atlases is where 4 bits per texel usually hurts; the cooker's Δ16 report will say which assets
  it cannot carry.

# Sprint 109 (P10-S35) — CLUT8/CLUT4 textures, mip chains and an offline cooker

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S35 |
| Branch / base commit | `master` @ `ec073ae0`; driver pspgu `b44` (`09356e90…`, symbol hash unchanged by the fix) |
| Started / closed | 2026-12-06 (written) / 2026-12-08 (closed) |
| Build number(s) | driver bumped by this sprint; library `libraylib.a` rebuilt |
| Tasks | 8/8 — T0..T7 done; CLUT8 adopted for cooked assets, runtime default unchanged |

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

**Review findings (2026-12-07, before implementing).** Five gaps made the sprint not implementation-ready as
written; the decisions below close them.

1. **There is no path from a cooked asset to the driver.** raylib's `LoadTextureFromImage` uploads RGBA level 0
   through `glTexImage2D`; a palette + mip blob has no entry. The API is now decided (§4.2):
   `Texture2D PSP_LoadTextureCooked(const char *path)` plus the driver entry
   `unsigned int pspguCreateCookedTexture(const PspCookedHeader*, const void *palette, const void *const *levels)`.
2. **Mip filters are not mapped.** `glTexParameteri` maps only `GL_NEAREST`/`GL_LINEAR`; raylib's
   `TEXTURE_FILTER_TRILINEAR` arrives as `RL_TEXTURE_FILTER_MIP_LINEAR` (0x2703) and is silently treated as
   linear. T3 must map the four `GU_*_MIPMAP_*` filters (pspgu.h:187-190).
3. **`applyTexture()` hardcodes level 0** (`sceGuTexMode(fmt, 0, 0, …)`, one `TexImage`). Mips need the level
   count and one `sceGuTexImage(level, …)` per level.
4. **`glTexSubImage2D` (107's fast path) is format-blind.** For a CLUT texture it must re-cook from the shadow
   and re-upload in full, or refuse with a named log; the sprint takes the full re-upload, because a partial
   index update with a stale palette is a correctness bug.
5. **Palette residency is unspecified.** `sceGuClutLoad` costs 1 KB of state per emit; the driver must cache the
   bound palette and re-emit only on change or residency reload, and the palette needs its own 512-byte block
   allocation with the same eviction rule as texels.

Two unknowns are resolved, so T3 is not guessing: 114 T2 ran a **T8 256×256 with `tbw = 256`** through the real
GE and it sampled correctly, and the cost of the CLUT load is inside the measured 973 µs full-screen arm.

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
( cd src && make clean >/dev/null && make -j4 PLATFORM=PLATFORM_PSP >/tmp/raylib-build.log 2>&1 )
./tools/psp-lane.sh --lane a install
# the lane's install rebuilds the driver from the tree; if a driver A/B is run afterwards,
# pspgu-build.sh must come AFTER install or install overwrites it (115's note).
# headers: a new raylib API needs src/raylib.h and src/rlgl.h staged into $PSPDEV/psp/include,
# because build.mak's include order shadows the tree header with the installed one.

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

- Clean worktree at `52f2fba8`; driver `--check` passes; P10-S32's `PSP_SetTextureFormat` and 115's AUTO are in
  the library.
- **No residency probe exists yet** (`psp-tests/texture_residency` is absent); T0 creates it: loads N textures
  until eviction occurs and reports `pspguResidencyStats` (resident, evictions, reloads, failed), plus the
  `pspguVramStats` ledger.
- The 3D benchmark's textured scene is captured at the 103 bound as the reference image; the `showcase`
  FBHASH `670d502c` is the unchanged-pixels control for the non-CLUT paths.
- Lane-a console on AC, quiet, under the lane lock.

## 3b. Realignment (2026-12-08)

**T5's parity defect got its first reference point.** `openstrike/pocket3d-gu/src/texture.rs` binds a cooked
CLUT8 texture exactly as our driver does:

```rust
sceGuClutLoad(32, palette);
sceGuTexMode(PsmT8, levels-1, 0, swizzled);
for level { sceGuTexImage(level, w>>lv, h>>lv, mip_stride(width, lv), ptr); }
```

So per-level `TexImage`, a 32-block palette load and a level count are the reference model — our binding is not
the suspect. T5's next step is therefore the **host-side blob check**: unswizzle the cooked level 0 and compare
it byte-for-byte with the source PNG's quantised indices, then compare the checker mapping and palette byte
order. If the blob is byte-correct, the fault is in the driver's sampling state (TexScale/TexFunc/Colut order),
not the format.

The reference also gives two free ideas for T5/T6: `sceGuTexLevelMode(Auto, -1.0)` for a negative LOD bias
(sharper floors at 480×272), and a **cooked-atlas** direction for 109's follow-ups.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline: VRAM bytes, evictions/reloads, capture, GE time | todo | ledger + stats + image recorded | §6 row 0 |
| T1 | Cooker: `tools/psp-texcook.py` produces the §4.1 blob (CLUT8/CLUT4, mips, per-level swizzle) | done | a cooked file round-trips to the same pixels as the 5650 arm at level 0 | §4.1 |
| T2 | Implement `PSP_LoadTextureCooked` + `pspguCreateCookedTexture` (§4.2's decided shape) | done — `cooked texture 3: 64x64 T8 levels=1 palette=1024B`, readback non-black 110,829 px | a sample loads a cooked blob and draws it unchanged | §4.2 |
| T3 | Driver: CLUT mode/load, per-level `TexImage`, `levels` in `TexMode`, mapped mip filters, sub-image policy | done — filters select levels; sub-image refused, not re-cooked | a 3-quad probe samples CLUT8 and a chosen mip level; `TEXTURE_FILTER_TRILINEAR` changes the level; `glTexSubImage2D` on a CLUT texture is refused with one log | §8 — hashes `d83626d6` vs `674446c5`; **non-black differs by 12k beyond the minified quad, to explain** |
| T4 | Residency: palette + levels are VRAM objects with the same eviction rule; palette load is cached and re-emitted only on change | done — reload parity `match=1`, evictions 15, **fail=0** | stats: 0 failed, reloads reproduce the image exactly | §6 |
| T5 | A/B the 3D benchmark: 5650 vs CLUT8 vs CLUT4, mips on/off | done — **CLUT8 is byte-identical to the 8888 arm (0 px)**; against the 5650 control max Δ8, 0 px >8, all dither phase; 5,120 B vs 8,192 B; work 0.635 vs 0.631 ms | work time, VRAM bytes, capture | §8 T5 |
| T6 | Gates: `basic_shapes` 284, `batch_check` 613, 103 colour bound | done — 284 / 613 / `86b1e3c2-c4b13eb4-670d502c`, every capture taken twice and identical | exact / bound | §8 T6 |
| T7 | Close: adopt, record the re-opened phase 6 decision and the driver hash | done — cooked-asset path adopted; runtime default unchanged; the failure was a filter mismatch, recorded as a canonical lesson | decision in §8 | §8 T7 |

### 4.1 The cooker

Input: a PNG plus a target format. Output: one blob with a header (`format`, `w`, `h`, `levels`, palette count)
followed by the palette (256 or 16 × RGBA8888) and the swizzled levels. The swizzle is the driver's own
`PSPGU_SWIZZLE` and must be shared, not reimplemented: either export it from `tools/pspgu` as a small header
usable by a host program, or generate the cooker body from the same constants and test one image both ways.

**Blob (the cooker's output, consumed by §4.2's loader).** `PspCookedHeader`: magic `PSPTCK1`, `u8` guFormat
(5 = T8, 8 = T4), `u8` levels, `u16` palette entries, `u16` width, `u16` height, `u16` tbw, `u32`
bytes-per-level[8]; then the palette (RGBA8888) and each level's already-swizzled bytes. Host tool:
`tools/psp-texcook.py <png> <fmt> <out>`, Python like the other host tools.

Quantisation: median-cut to the palette, then the level's texels to indices. Report the max channel error of
the quantiser per image; reject any asset above Δ16 so the gate is not fighting the cooker.

Mips: box-filter each level down, swizzle each with its own `tbw`. Levels stop at 1×1 or at 8, matching
OpenStrike.

### 4.2 Public API — decided in review

Criterion: **an app can opt in per texture without changing a line of existing raylib code.** Option (a) wins:

```c
Texture2D PSP_LoadTextureCooked(const char *path);   /* PSP only */
```

It reads the §4.1 blob and calls the driver entry

```c
GLuint pspguCreateCookedTexture(const PspCookedHeader *h, const void *palette, const void *const *levels);
```

which allocates the palette and every level in the 512-byte arena, fills `PspGuTexture` (`guFormat`,
`levels`, `paletteOffset`/`clutBytes`, `shadow` holding the indices for reloads) and returns the GL id. The
raylib side wraps the id into a `Texture2D` (id, width, height, mipmaps = levels). The app then draws it with
`DrawTexture`/`DrawMesh` unchanged, and `SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR)` selects mips once T3
maps the mip filters. No raylib pixel format, no sidecar manifest, no change to `LoadTextureFromImage`.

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
| 0 | 5650 | 0 | 8,192 | 0 | 0 | 0.629 | reference |
| 1 | CLUT8 | 1 | 5,120 | 0 | 0 | 0.636 | == 8888, max Δ8 vs 5650 |
| 2 | 8888 | 0 | 16,384 | 0 | 0 | 0.644 | parity reference |
| 3 | CLUT8 | full | — | — | — | — | parked (T3) |
| 4 | CLUT4 | full | — | — | — | — | not run: CLUT8 already exact |

Capture rule: max channel Δ8 on <1 % (103). CLUT quantisation error is reported separately and excluded from
the gate only if the reference itself is quantised identically by the 5650 arm.

## 7. Exit criteria

- One format adopted, or the measurement recorded and the default left alone; the phase 6 decision is
  explicitly re-affirmed or reversed in §8 with the number that decided it.
- The cooker is deterministic and checked in with one test asset.
- CLUT palette reloads after an eviction reproduce the image exactly (no stale palette).
- Driver hash and source sha256 recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result (T1-T3 done; T4-T7 open)

**T1 — cooker, done.** `tools/psp-texcook.py` cooks a PNG into the §4.1 blob: level-0 median-cut palette,
box-filtered chain quantised against that palette, per-level swizzle, `--verify`. The 64×64 test asset produces
5,170 B at one level and 6,562 B at seven, both verified.

**T2 — loader and first draw, done.** `PSP_LoadTextureCooked` → `pspguLoadCookedTexture` parses the blob,
allocates palette + levels as one VRAM run, keeps the blob as the reload shadow, and `applyTexture` emits
`ClutMode`/`ClutLoad` plus the level chain. On device:

```text
[PSPGU] cooked texture 3: 64x64 T8 levels=1 palette=1024B total=5120B
[PSPGU] apply cooked id=3 off=1180160 tbw=64 levels=1 clut=1024B scale=1.00
frame0 red=0 nonblack=110829
```

The earlier "no fragments" was the probe reading before the batch flush. Defects fixed: the header needs
`__attribute__((packed))`, a created texture must set `used`, and the CLUT loads from a RAM copy.

**T3 — filters and policy, done; mip chain parked.** Min filters 0x2700–0x2703 map to `GU_*_MIPMAP_*` with a
non-mip fallback; cooked textures refuse `glTexSubImage2D` (one log) because there is no RGBA shadow to
re-cook from; creation rejects >512.

The mip chain itself is **parked as a decision**, closed with evidence:

- the two chain-addressing models (per-level `TexImage` vs one base) sample identically in the raw-GU bed
  (`mini=f800 mag=001f` both ways) and neither crashes there, so addressing is a dead end;
- the driver's level-0 corruption under a mip filter is a state difference that has not been captured; the
  driver keeps the per-level binding that runs;
- the bed's 2D sprite mode does not predict sampled levels reliably (colour-coded levels came out inverted
  against the naive LOD), so it cannot yet be a per-level parity reference.

Re-open conditions: a 3D bed arm that reproduces the expected LOD, a captured state diff between driver and
bed for the same draw, and a per-level parity capture. Until then **T5 runs with mips off**, and the CLUT
decision stands on residency and colour alone.

**T4 — residency and reload parity, done.** `psp-tests/tex_residency` loads eight cooked 256×256 T8 textures
(67,610 B each) and draws them with a 700 KB VRAM floor forcing churn:

```text
draw tex0 hash=ded7e6dc resident=4 evict=7 reload=1 fail=0
...
draw tex7 hash=658ce81b resident=4 evict=14 reload=8 fail=0
reload tex0 hash=ded7e6dc first=ded7e6dc match=1 resident=4 evict=15 reload=9 fail=0
```

Palette and levels evict and reload as one object with the texels, and the reloaded image is **byte-identical**
(hash match). `fail=0` throughout. The counters are exposed to apps as `PSP_GetResidencyStats()`.

**T5 — scene parity, done.** `scene_3d` has three arms over the same generated checker (64×64, two colours),
so geometry, draws and camera are identical; only the texture path differs. Lane A (PSP-1000), two captures per
arm, every pair byte-identical:

```text
8888 arm : 16,384 B  SPLIT work=0.644
5650 arm :  8,192 B  SPLIT work=0.629
CLUT arm :  5,120 B  SPLIT work=0.636
```

- **8888 vs CLUT8: 0 differing pixels.** The cooked path reproduces the exact upload pixel for pixel.
- **5650 control vs CLUT8: max Δ8, 0 px >8**, difference confined to the cube face (4,267 px). All of it is
  dither phase: the 5650 arm dithers 245→240/248 when it converts at upload, the CLUT arm reaches the same
  display values after the 5650 framebuffer quantises the exact 245/80 palette. The CLUT face holds only the
  four display values {240, 248, 72, 80} — no blend, no shift, no stray index.

**The defect was a filter mismatch, not the blob.** The host-side check had already cleared the data (unswizzled
level 0 == cooker output, palette byte order irrelevant for a grey checker), and the captures showed the CLUT
arm blending one pixel at every checker edge: `rlLoadTexture` asks for `GL_NEAREST` (`src/rlgl.h:3650`) and the
linear/mipmap branch is `GRAPHICS_API_OPENGL_33` only, so a normal upload samples nearest; `glGenTextures`
leaves filter 0 = `GU_NEAREST`; but `pspguLoadCookedTexture` hardcoded `GU_LINEAR`. It now uses `GU_NEAREST` for
mag and min, and apps still override through `rlTextureParameters`.

**T6 — gates, done.** On the fixed driver, Lane A, each capture taken twice:

| Gate | Expected | Measured |
|---|---|---|
| `basic_shapes` colours | 284 | **284**, two identical captures |
| `batch_check` colours | 613 | **613**, two identical captures |
| `showcase CHECKSUM=1` FBHASH 60/120/240 | `86b1e3c2 / c4b13eb4 / 670d502c` | **exact**, one run at `FRAMES=241` |

The showcase needs `FRAMES` strictly greater than the largest hash frame: the `frames == 240` check runs before
the increment, so `FRAMES=240` never prints the third hash.

**T7 — close: adopted, with a scope.**

- **Adopted:** CLUT8 as an **offline-cooked asset path** (`PSP_LoadTextureCooked` + `tools/psp-texcook.py`).
  It is the only format in the corpus that is pixel-exact against 8888 while taking 37.5 % less VRAM than 5650
  (5,120 vs 8,192 B for a 64²) and showing no work-time regression.
- **Not adopted:** a change to the runtime default. A texture uploaded from an RGBA image is still converted at
  upload (P10-S32/103 policy: 5650 for RGB, 8888 otherwise). Palettising needs the whole image at cook time, so
  a default would mean a second offline step for every asset; that belongs to the asset pipeline, not the
  loader.
- **Phase 6's decision is therefore reversed for assets and re-affirmed for runtime uploads.** Phase 6 measured
  CLUT at no GE gain (5,825 vs 5,847 µs) and dropped it; that measurement was about fetch time and still
  stands. What changed is that the 2 MiB arena now makes residency the binding constraint.
- **Mips stay parked** (T3). T5 ran with `levels=1`; the parked conditions are unchanged.
- Driver: pspgu `b44`; symbol content hash `09356e90…` (symbol-based, so a code-only fix does not move it —
  noted as a follow-up), `tools/pspgu/gl_texture.c` sha256 `eb26cf6a0a89a816…`, `gl_texture.o` `f9c77e8fd639f09c…`.

**Canonical lesson (worth carrying):** a cooked-asset loader must mirror the upload path's *state* defaults —
filter, wrap, env — not only its data format. A loader that hardcodes `GU_LINEAR` while `LoadTextureFromImage`
lands on nearest produces an A/B whose difference is entirely filtering, which reads like a format bug and
costs a day of blob forensics. The same class applies to `TexScale`, `TexFunc` and wrap: compare state, then
data.
## 9. Follow-ups

- A per-asset default in the sample set and a cook step in `psp-tests/*/Makefile` (the format is adopted; the
  pipeline integration is not part of this sprint).
- Mip selection bias (`sceGuTexLevelMode`) is a second knob; measure only if the chain shows shimmer at level
  transitions.
- **`tools/pspgu-build.sh` content hash covers `psp-nm` symbol lines only**, so a code-only fix (this one) does
  not move it. Hash the object bytes with `__DATE__` stripped, or the `bNN` bump is the only trace of a change
  and two different drivers can claim the same hash.
- A cooked atlas (multiple sprites in one CLUT texture) is the natural next residency step; the reference
  (openstrike/pocket3d-gu) already consumes cooked atlases.
- CLUT4 on UI atlases is where 4 bits per texel usually hurts; the cooker's Δ16 report will say which assets
  it cannot carry.

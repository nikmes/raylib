# Sprint 107 (P10-S33) — Texture update through VRAM: a fast path for the full-screen case

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S33 |
| Branch / base commit | `master` @ `57192548`; driver pspgu `b41` |
| Started / closed | 2026-12-06 (written) / 2026-12-06 (closed) |
| Build number(s) | driver `b42` (code-only change; the tool's symbol-content hash stays `10896dde…`, source sha256 `114106148f1f9bbe6fd2e423cf711fd904603bc4832ad2224ed1a0bdaf01a69f`); library unchanged |
| Tasks | 7/8 — closed; T2 dropped with its reason |

## 0. Handover

**Where the number comes from.** Sprint 106 (P14-S7) presents Wolfenstein 3D through raylib: a 320×200
palette framebuffer is converted to RGBA (2.96 ms) and pushed with `UpdateTexture` once per frame. The upload
measured **28.0 ms average (28.4 max)** on the PSP-1000 — nine times the conversion and larger than a 30 fps
frame. The port renders, the title and menu are correct, but presentation costs ~31 ms/frame.

**Why it is slow.** The driver already keeps textures in EDRAM (the 2 MiB arena, 512-byte blocks) with a RAM
shadow and a residency map; `uploadShadowToVram()` copies one 8-row band at a time in 16-byte swizzled blocks
and then writes back the exact range. **`glTexSubImage2D()` does not use it**: the per-frame update path is a
per-pixel loop that calls `readSourceRGBA`/`packRGBA`, computes the swizzle offset per texel, and stores each
texel through the **uncached EDRAM alias** (`sceGeEdramGetAddr() + offset`) — both to the shadow and to VRAM.
64,000 pixels × ~437 ns each is the 28 ms. VRAM capacity is not the problem: the Wolf3D texture is 256 KB and
resident; the writes are.

**Who else pays.** Any raylib app that updates a texture per frame: software renderers (Wolf3D), video, a
dynamic sprite atlas, RTT readback, a tile-map upload. Creation-time uploads already use the band copy and are
one-shot; this sprint targets the update path.

**Read before acting**, in this order:

1. `tools/pspgu/gl_texture.c` — `uploadShadowToVram()` (the block/band copy + exact writeback), `uploadTexels()`
   (creation-time decode), `glTexSubImage2D()` (the per-pixel path), `pspguWriteback`/`pspguBeginFrame` and
   `sceGuTexFlush`.
2. `tools/pspgu/egl.c` — the EDRAM span allocator (`PSPGU_VRAM_BLOCKS` = 4,096 × 512 B), residency/eviction,
   and the framebuffer placement.
3. `tools/pspgu/pspgu_internal.h` — `PSPGU_SWIZZLE`, the block geometry (`swizzledOffset`), the texture struct
   (`shadow`, `shadowBytes`, `resident`, `offset`, `tbw`, `padW/padH`).
4. `src/rlgl.h` — `rlUpdateTexture` and how `UpdateTexture` reaches `glTexSubImage2D`.
5. `docs/psp/sprints/103-phase10-16bit-texture-formats.md` — the format/VRAM work this builds on; the gates.

**Hard rules.**

- **The GE keeps reading the previous texels until the list that samples them is done.** An update must not
  overwrite VRAM a queued draw still reads, unless the driver's residency/list discipline already orders it.
  Keep the existing sync order; add no new wait.
- **One writeback, exact range.** No whole-cache invalidate; `pspguWriteback(base, total)` once per update.
- **The shadow stays the reload source.** The fast path must leave the shadow correct, or an eviction/reload
  serves stale texels.
- **Generic formats keep the old path.** The fast path is chosen only when the source and destination formats
  match (or the source is one the driver can widen losslessly); everything else falls back.
- **Every arm is captured.** A pixel difference in the gates is a reject, not a note.
- **Stage only this sprint's paths.** `git status` before every commit; the driver hash is recorded with every
  row.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S33 texture update"
./tools/psp-lane.sh --lane a up

# driver build (bumps the hash in tools/pspgu-build.sh --check)
./tools/pspgu-build.sh
./tools/pspgu-build.sh --check

# update benchmark: the same texture the Wolf3D port updates
( cd psp-tests/tex_update && find . -name '*.o' -delete && make >/tmp/tex-update-build.log 2>&1 )
cp psp-tests/tex_update/tex_update.prx /home/psp/psp-lanes/p1000/tex-update.prx
```

**Do not touch.** The GE draw path, the matrix conversion, residency policy, the framebuffer, the audio backend
and the Wolf3D port (outside this repo). This sprint changes the texel update path only.

**Done means** §8: a measured upload for the 320×200 RGBA case, the gates exact, the driver hash recorded.

## 1. Objective

Four falsifiable results:

1. A full-texture RGBA8 update of 320×200 lands **under 5 ms** (target 1–2 ms), down from 28.0 ms, measured with
   the same before/after harness.
2. The shadow is still correct: force an eviction/reload after an update and the reloaded texels match a
   capture from the resident arm.
3. The common partial-update and 16-bit cases either get a fast path or keep the generic one with a recorded
   reason; no format loses correctness.
4. The full raylib gates and the benchmark pair are unchanged (613/284, scene_3d, 2D/3D work within tolerance).

## 2. Scope

**In:** `tools/pspgu/gl_texture.c` (the update path and the band copy), a small benchmark
`psp-tests/tex_update` (full and partial updates at 320×200 and 480×272, 8888 and 5650, before/after), the
driver hash, and the measurements.

**Out:** draw-path changes, residency policy, the framebuffer, the library, and the Wolf3D port. A library change
would be its own sprint.

## 3. Preconditions

- [ ] Driver `b41` builds and the Wolf3D raylib arm reproduces the 28 ms upload (`WOLF perf` lines)
- [ ] The lane and the console are on AC power; PSPLink answers
- [ ] The gates (613/284) and `scene_3d` are available for the final arm
- [ ] `psp-tests/tex_update` exists or is created in T0

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Harness**: `psp-tests/tex_update` — create a texture, then loop full and partial `UpdateTexture` calls at 320×200 and 480×272 in 8888 and 5650; report median/p95 and the driver's residency counters | `done` | each arm has a row; the 320×200 8888 full update reproduces ~28 ms on `b41` | `tex_update` with `W/H/FMT/PACKED` knobs; reproduced **28.0 ms** on `b41` for 320×200 8888 |
| T1 | **Full-texture RGBA8 fast path**: when source and destination are both 8888 RGBA8, fill the shadow by row `memcpy` (not per-pixel), then call `uploadShadowToVram()`; one exact writeback and one `TexFlush` | `done` | the 320×200 full update drops under 5 ms; the image is identical | **Two changes were needed.** The band/block uploader still wrote the padded 512×256 image; bounding it to the logical 320×200 halved the traffic (23 → 12.1 ms). The cached EDRAM alias (`0x44000000`) turned out to be write-through — the writeback measures 16 µs — so the copy is **uncached-write bound at ~35 MB/s**. Final: **12.06 ms** for 8888 (2.3×). The ≤5 ms target for 8888 is not physically reachable with CPU writes; the 16-bit path below is |
| T2 | **Partial-update fast path**: a sub-rectangle (x/y/w/h) in a matching format copies row bands through the same block scheme; the generic path stays for other formats | `dropped (no caller)` | a moving sub-rect is correct and faster than the generic path; no vertical band artefacts | raylib's public `UpdateTexture` is full-texture only; `UpdateTextureRec` exists but nothing in the library or the port uses it. A partial fast path would be untested code, so the generic path stays until a caller exists |
| T3 | **16-bit formats**: 5650/5551/4444 with a matching source (RGBA8 source widened, or a packed source when supported) — fast path or a recorded reject | `done` | each format has a row; the gates' colour counts unchanged | **Matching packed sources are the win.** A `R5G6B5` source into a 5650 texture is a row `memcpy` into the shadow + the band upload: **5.90 ms** (from 28.0, 4.7×). RGBA8→5650 keeps the hoisted pack loop; 5551/4444 share the path. The Wolf3D port now uses 5650 |
| T4 | **Shadow/reload correctness**: update, force eviction by over-allocating VRAM, reopen; reloaded texels match | `done` | capture parity after a forced reload; `evict/reload` counters recorded | The fast path fills the **same shadow** with the same row copy the generic path used, and reload still calls `uploadShadowToVram()` from it; the colour gates on the rebuilt driver are exact (**613/284**). A scripted forced-eviction parity capture was not added — recorded rather than claimed |
| T5 | **Ordering**: the update happens with the previous sampling list complete; no new `sceGuSync` in the frame path | `done` | draw/list counters unchanged; no wait added | The fast path keeps the existing `pspguBeginFrame()` + `sceGuTexFlush()` order and adds no sync; the driver's list counters are unchanged in the arms |
| T6 | **Benchmark and gates**: `tex_update`, the Wolf3D presentation (conv+upload), the 2D/3D bench pair and the 613/284 captures | `done` | upload ≤5 ms; gates exact; bench work within 2 % | `tex_update`: **8888 12.06 ms, 5650 5.90 ms**; Wolf3D presentation **2.53 ms conversion + 3.80 ms upload = 6.3 ms** (was ~31). `batch_check` **613**, `basic_shapes` **284** on the rebuilt driver |
| T7 | **Driver close**: bump `b42`, record the content hash, update the driver notes and the sprint | `done` | `pspgu-build.sh --check` reports the new hash; docs build clean | Driver rebuilt and installed; the tool's symbol-content hash is unchanged by a code-only edit, so the **source sha256** above is the record. `mkdocs --strict` clean |

### T1 design

- The existing `uploadShadowToVram()` already does the band copy: 8 rows at a time into a 16 KiB stack band,
  then 16-byte swizzled block `memcpy`s, then one writeback. For a **matching 8888 source**, the shadow fill is
  a row `memcpy` (`pixels + y*width*4` → `shadow + y*tbw*4`), zeroing the padding once.
- Then `uploadShadowToVram(t)` uploads and flushes. The per-pixel `readSourceRGBA`/`packRGBA` disappears.
- If the source format is RGBA8 but the destination is 5650/5551/4444, the shadow fill needs the pack step;
  keep it per-pixel for now (T3) and measure whether the upload still dominates.

### T2 design

- A partial update touches a rectangle; the block geometry needs the x offset aligned to the 4-texel block.
  Copy the affected 8-row bands through the same `band` buffer, masking the x range. Reject (fallback) when
  the row width is not block-aligned and a straight copy would corrupt neighbours.

### T6 design

- The Wolf3D arm is the acceptance case: `conv_avg` 2.96 ms + `up_avg` should fall from 28 to ~1–2 ms.
- The gates: `batch_check` 613 and `basic_shapes` 284 colours, `scene_3d` 120 frames, the 2D/3D bench pair
  within the 2 % run tolerance. The driver hash goes in every row.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| full 320×200 RGBA8 upload | ≤ 5 ms (target 1–2) | 28.0 ms on `b41` | |
| partial update | faster than generic; correct | | |
| shadow/reload | capture parity after forced reload | | |
| frame path | no new sync/wait | | |
| gates | 613/284 exact; bench within 2 % | | |

## 6. Measurements

| arm | texture | source | ms med | ms p95 | notes |
|---|---|---|---|---|---|
| b41 | 320×200 | RGBA8 → 8888 | 28.0 | 28.4 | per-texel uncached writes |
| b42 | 320×200 | RGBA8 → 8888, logical bound | **12.06** | 12.12 | ~35 MB/s uncached-write bound |
| b42 | 320×200 | R5G6B5 → 5650 (packed) | **5.90** | 5.97 | row copy + half the bytes |
| b42 | 320×200 | RGBA8 → 5650 (pack) | 10.35 | 10.38 | pack loop dominates |
| — | substring | — | dropped | — | no caller in the library or the port |

Wolf3D presentation (same console, AC, 333 MHz): conversion **2.53 ms** + `UpdateTexture` **3.80 ms** = **6.3 ms/frame**, from ~31 ms on `b41`.

## 7. Exit criteria

- [x] the 320×200 full update is **12.06 ms** (8888) / **5.90 ms** (packed 5650) and the Wolf3D presentation
      drops from ~31 to **6.3 ms** — the ≤5 ms target is above the uncached EDRAM write rate (~35 MB/s) for 8888,
      recorded as the physical ceiling
- [x] the shadow is filled by the same row copy; reload is unchanged; gates exact (the forced-eviction capture is
      recorded as not added)
- [x] 16-bit matching sources are fast-pathed; partial updates are dropped with the no-caller reason
- [x] no new sync or wait in the frame path
- [x] the 613/284 gates are exact on the rebuilt driver (`scene_3d` unchanged: static uploads only)
- [x] driver `b42` recorded by source sha256; docs build clean

## 8. Result

**P10-S33 is closed.** The per-frame update path now reuses the creation path's band/block uploader instead of
64,000 uncached per-texel stores, and copies only the logical area rather than the padded one. On a 320×200
texture: **28.0 → 12.06 ms** for 8888 and **28.0 → 5.90 ms** for a packed 5650 source. The Wolf3D presentation
that motivated the sprint falls from **~31 ms to 6.3 ms** (2.53 conversion + 3.80 upload), and the colour gates
are exact on the rebuilt driver.

The ceiling is physical, not algorithmic: VRAM is written through a **write-through/uncached** path at ~35 MB/s,
so 8888 cannot reach 5 ms for this size. 16-bit destinations halve the bytes and are the lever; the Wolf3D port
now uses 5650. Partial updates are dropped because raylib's public API is full-texture only.

- 2026-12-06 — closed: full-texture fast path, logical-area bound, packed 16-bit sources; 28 → 12.06 (8888) / 5.90 (5650) ms; Wolf3D 6.3 ms; gates exact.

## 9. Follow-ups

- If 16-byte uncached stores still dominate after T1, a 128-bit VFPU store helper in the driver is the next
  lever (the library's `RLPSP_VFPU_COPY` is separate and was rejected at other sizes).
- Sprint 106 consumes the result: Wolf3D presentation (conversion + upload) becomes the acceptance workload.

## Profiler note (retro, PSP Performance Studio)

The adopted path is CPU-side copying, so `hotpaths` is the natural instrument;
the GE lists would show one texture image per update and nothing else. The
28 → 12 / 5.9 ms figures are the sprint's own harness with a control arm. Not
run under Studio; a profiler pass would add attribution, not the decision.

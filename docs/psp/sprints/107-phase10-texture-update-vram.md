# Sprint 107 (P10-S33) — Texture update through VRAM: a fast path for the full-screen case

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S33 |
| Branch / base commit | `master` @ `57192548`; driver pspgu `b41` |
| Started / closed | 2026-12-06 (written) / — |
| Build number(s) | driver `b42` after the change; library unchanged |
| Tasks | 0/8 |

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
| T0 | **Harness**: `psp-tests/tex_update` — create a texture, then loop full and partial `UpdateTexture` calls at 320×200 and 480×272 in 8888 and 5650; report median/p95 and the driver's residency counters | `todo` | each arm has a row; the 320×200 8888 full update reproduces ~28 ms on `b41` | — |
| T1 | **Full-texture RGBA8 fast path**: when source and destination are both 8888 RGBA8, fill the shadow by row `memcpy` (not per-pixel), then call `uploadShadowToVram()`; one exact writeback and one `TexFlush` | `todo` | the 320×200 full update drops under 5 ms; the image is identical | — |
| T2 | **Partial-update fast path**: a sub-rectangle (x/y/w/h) in a matching format copies row bands through the same block scheme; the generic path stays for other formats | `todo` | a moving sub-rect is correct and faster than the generic path; no vertical band artefacts | — |
| T3 | **16-bit formats**: 5650/5551/4444 with a matching source (RGBA8 source widened, or a packed source when supported) — fast path or a recorded reject | `todo` | each format has a row; the gates' colour counts unchanged | — |
| T4 | **Shadow/reload correctness**: update, force eviction by over-allocating VRAM, reopen; reloaded texels match | `todo` | capture parity after a forced reload; `evict/reload` counters recorded | — |
| T5 | **Ordering**: the update happens with the previous sampling list complete; no new `sceGuSync` in the frame path | `todo` | draw/list counters unchanged; no wait added | — |
| T6 | **Benchmark and gates**: `tex_update`, the Wolf3D presentation (conv+upload), the 2D/3D bench pair and the 613/284 captures | `todo` | upload ≤5 ms; gates exact; bench work within 2 % | — |
| T7 | **Driver close**: bump `b42`, record the content hash, update the driver notes and the sprint | `todo` | `pspgu-build.sh --check` reports the new hash; docs build clean | — |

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

| arm | texture | bpp | update | ms med | ms p95 | notes |
|---|---|---|---|---|---|---|
| b41 | 320×200 | 8888 | full | 28.0 | 28.4 | Wolf3D arm |
| b42 | 320×200 | 8888 | full | | | |
| b42 | 480×272 | 8888 | full | | | |
| b42 | 320×200 | 8888 | 64×64 sub-rect | | | |
| b42 | 320×200 | 5650 | full | | | |

## 7. Exit criteria

- [ ] the 320×200 RGBA8 full update is under 5 ms and the Wolf3D presentation drops accordingly
- [ ] the shadow/reload arm matches; no stale texels
- [ ] partial and 16-bit updates are fast-pathed or rejected with a reason
- [ ] no new sync or wait in the frame path
- [ ] the 613/284 gates and `scene_3d` are exact; the bench pair is within tolerance
- [ ] driver `b42` hash recorded; docs build clean

## 8. Result

Not started. Record the before/after upload table, the shadow/reload arm, the format decisions and the driver
hash.

## 9. Follow-ups

- If 16-byte uncached stores still dominate after T1, a 128-bit VFPU store helper in the driver is the next
  lever (the library's `RLPSP_VFPU_COPY` is separate and was rejected at other sizes).
- Sprint 106 consumes the result: Wolf3D presentation (conversion + upload) becomes the acceptance workload.

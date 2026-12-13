# Sprint 116 (P10-S42) — Texture upload path: decode, swizzle, and the cost of both

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S42 |
| Branch / base commit | `master` @ `6d136360`; driver pspgu `b45` (`09356e90…`) |
| Started / closed | 2026-12-08 (written), reviewed 2026-12-09 / 2026-12-13 (closed) |
| Build number(s) | driver **b46** (`aa1ef235…`): row-copy + fused upload, no double zeroing |
| Tasks | 7/7 — T0..T6 done; 8888 target missed by 7 %, recorded |

## 0. Handover

**Why this sprint.** [115](115-phase10-texture-format-fetch-policy.md) went looking for the *conversion*
cost of a 16-bit upload and found something larger: loading a 256×256 RGBA texture costs **35.9 ms** at
8888 and **26.9 ms** at 5650 on the PSP-1000 (`psp-tests/texture_pattern UPLOAD_PROBE=1`). The conversion
is not the cost — 5650 is 9 ms *cheaper*. At ~0.55 µs per texel, a scene with 50 256² textures spends
1.8 s in `LoadTextureFromImage`, and a 64² texture already costs 3.1 ms.

**Where the 36 ms goes (scoping probe, 2026-12-08).** A raw-GU probe replicated the driver's three phases
for a 256×256 8888 texture (`psp-tests/upload_split`, in the tree):

| phase | what it does | µs |
|---|---|---|
| decode | per-texel `readSourceRGBA` + `packRGBA` into the shadow | 4,115 as a plain 4-byte copy |
| swizzle | 8-row bands → 16-byte block memcpys into EDRAM | 5,036 |
| writeback | one `sceKernelDcacheWritebackRange` over the image | 14 |
| flat memcpy | the same bytes, one contiguous EDRAM copy | 3,642 |

The probe's decode is a copy; the **driver's** decode calls two switched functions per texel
(`readSourceRGBA`, `packRGBA`, `gl_texture.c:355-368`), which is where the other ~26 ms lives. So the split
is roughly **decode ≈ 26-30 ms, swizzle ≈ 5 ms, writeback ≈ 0**, and the first fix is to stop paying a
per-texel function call when the source and destination are the same 4-byte format.

**The code path.**

```
LoadTextureFromImage          (rtextures.c:4486)
  rlLoadTexture               (rlgl.h:3514)  -> glGenTextures, glTexImage2D, rlTextureParameters
    glGenTextures             (gl_texture.c:617)  reserve a slot
    glTexImage2D              (gl_texture.c:722)  chooseFormat, malloc shadow, memset, uploadTexels,
                                                  uploadShadowToVram, applyTexture
      uploadTexels            (gl_texture.c:343)  per-texel decode into the shadow + memset
      uploadShadowToVram      (gl_texture.c:257)  banded swizzle copy into EDRAM + one writeback
      applyTexture            (gl_texture.c:384)  TexMode/TexImage/TexFlush into the list
UnloadTexture                 (rlgl.h) -> glDeleteTextures (frees shadow, 0.3-0.5 ms)
```

**The 052/053 contradiction, stated precisely.** [052 T5](052-phase11-measurement-harness.md) and
[053](053-phase11-compiler-and-linker.md) time `psp-tests/load_path`'s `upload_png` zone — the same
`LoadTextureFromImage` call on the same asset, `host0:/loadpath/logo.png`, which is **256×256** — at **179 µs
and 193 µs** on pspgu **`b40`**. Today's probe on `b45` reports **35.9 ms** for the same size.

That is not a "different texture" question. 256 KB written to uncached EDRAM in 179 µs is **1.4 GB/s**, which
the console does not have; the flat-copy floor measured today is 71 MB/s (3.6 ms for the same bytes). So the
b40 zone cannot have contained the work the current probe measures — most likely the VRAM copy happened
outside the timed region (on first bind/draw), or the image on the lane was smaller then. The path itself has
not moved since: the banded upload and the per-texel pack both date to 2026-11-21 (`ae4b098c`, `2bfd9f6c`),
before 052 ran, and P10-S33 (`c154af92`) only made *updates* cheaper.

T0 settles it by re-running `psp-tests/load_path` **today** and comparing its `upload_png` row with
`texture_pattern`'s `UPLOAD_PROBE` number on the same 256² image: if both report tens of milliseconds, the
old figure was an artefact; if load_path still reports hundreds of microseconds, its zone is measuring the
wrong thing and must be fixed before its numbers are cited again.

**Read before acting.**

1. `tools/pspgu/gl_texture.c` — `uploadTexels` (:343), `uploadShadowToVram` (:257), `glTexImage2D` (:722),
   `readSourceRGBA` / `packRGBA`, and the `t->tbw`/`padW`/`copyW` rules.
2. `tools/pspgu/egl.c` — the 512-byte block allocator, `pspguWriteback`, and why the destination is uncached.
3. `psp-tests/texture_pattern/main.c` — `UPLOAD_PROBE`: the raylib-level timing this sprint must move.
4. `psp-tests/gu_bed/README.md` — the measurement discipline (serial replay, CPU/GE separate, control both
   ends) and `tools/psp-lane.sh`.

**Hard rules.**

- **Pixels do not move.** The gates are `basic_shapes` 284, `batch_check` 613, showcase FBHASH
  `86b1e3c2 / c4b13eb4 / 670d502c`, and the `scene_3d` capture at 0 diff. A faster packer that changes a
  texel is rejected, not tuned.
- **The 4444 bound stays.** 115's rule — 4444 only when alpha is binary and the source error is ≤8 per
  channel — is not in scope to change.
- **Upload is load-time.** The frame must not move; a change that shifts frame time is rejected even if it
  is faster at load.
- **One variable per arm.** Same scenes, same build otherwise; the driver is a variable (rebuild it per arm
  and record the driver hash).
- **No change to the swizzle formula** unless T3 proves it faster *and* byte-identical against the reference
  image. The reference is the driver's own current output, captured before the change.

## 1. Objective

Cut the cost of `LoadTextureFromImage` by finding and removing the per-texel work that dominates it, with
pixel-identical output: target **256² 8888 ≤ 10 ms** (from 35.9) and **256² 5650 ≤ 12 ms** (from 26.9),
64² ≤ 1 ms (from 3.1). Missing the target is a recorded result; shipping a pixel change is not.

## 2. Scope

**In:** `tools/pspgu/gl_texture.c` (`uploadTexels`, `uploadShadowToVram`), a fast path for
same-format copies, a branch-outside-the-loop packer for 5650/4444, and the measurement probe.

**Out:** the format policy (115), the CLUT cooker and mips (109), residency (T4 of 109), the allocator, the
2D batcher, and any API change.

## 3. Preconditions

- Lane A (PSP-1000) free; driver `b45`; library at `6d136360`.
- **The driver is statically linked into every app** (`-lGL` resolves to the installed `libGL.a`): each arm
  rebuilds the probe *and* the gate apps, not only the library. `psp-lane.sh install` rebuilds the driver
  with default flags, so an instrumented or variant driver must be installed **after** it, and the installed
  driver restored before the next ordinary build.
- `texture_pattern UPLOAD_PROBE=1` reproduces the baseline: 256² 8888 ≈ 35.9 ms, 5650 ≈ 26.9 ms, 64² ≈ 3.1 ms.
- A capture reference exists for every gate scene at the current build.

## 3b. Realignment (2026-12-08)

- The scoping probe already splits the cost, so T1 is a confirmation, not a discovery: decode dominates.
- The probe belongs in the tree (`psp-tests/upload_split`) so the split can be re-run without `/tmp`.
- 053's 193 µs is a contradiction to explain, not a number to preserve.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and the 052/053 contradiction.** Capture the three probe numbers and the four gate scenes; re-run `load_path` today and compare its `upload_png` row with the probe on the same 256² image; `git log` the upload path | done — `load_path` 31.8/31.9 ms (two uploads) vs probe 10.8 ms idle; the difference is the list wait; 179/193 µs **withdrawn** | both probes measure the same call; the gap is explained | §8 T0 |
| T1 | **Split the driver, not a copy.** The scoping probe is in `psp-tests/upload_split`; add `PSPGU_UPLOAD_STATS=1` — wired through `tools/pspgu/Makefile` **and** `pspgu-build.sh`'s explicit env-forwarding list, which does not pass unknown variables — printing decode/swizzle/writeback µs per upload | done — `UPLOADSTAT … decode=… copy=… row=…` and `UPLOADALL prep/upload/apply/total` | phases sum to the raylib total (±) | §8 T1 |
| T2 | **Same-format fast path.** Only **RGBA→8888** is an identity copy (RGB→5650 still needs packing, and belongs to T3): copy rows into the shadow at the `tbw` pitch instead of per-texel `readSourceRGBA`+`packRGBA`, padding still zeroed | done — decode **23.2 → 4.0 ms** (`row=0` vs `row=1`); `calloc`→`malloc` and the conditional memset removed two 256 KB zeroing passes; fused path added (T2d) | 8888 total **36.6 → 10.8 ms**; 0 diff | §8 T2 |
| T3 | **Packer without per-texel calls.** For 5650/4444, hoist the format branch out of the loop and pack 2 texels per iteration; no change to the 4444 bound rule | done — 5650 **27.7 → 10.9 ms**, decode 8.4 → 6.5 ms | 256² 5650 ≤ 12 ms; 0 diff | §8 T3 |
| T4 | **Swizzle copy granularity.** Build 128-byte block rows in the band buffer and copy per block instead of per 16-byte block-row; byte-identical output required | **rejected with numbers** — gathered 128-byte blocks measured **8.4 ms vs 7.5 ms** (+0.9); the uncached write path already combines the 16-byte stores | 0 diff either way; the 16-byte form kept | §8 T4 |
| T5 | **Gates.** All four gate scenes at the adopted changes, plus upload re-measure at 64²/256²/512² | done — 284 / 613 / FBHASH `86b1e3c2-c4b13eb4-670d502c` / scene 0 diff / work **0.621 ms** (109: 0.629-0.644) | exact; frame unmoved | §8 T5 |
| T6 | **Close.** Record the adopted set, the driver hash, the before/after table, and update 053/115 with dated pointers | done — b46 `aa1ef235…`; pointers in 053 and 115 | decision in §8 | §8 |

### 4.1 Why a same-format fast path is safe

`uploadTexels` decodes the source to RGBA and re-packs it to `guFormat`. When the source is already the
destination format (the common case: raylib hands the driver RGBA8888), the round trip is the identity
function applied one texel at a time. A row copy produces the same shadow bytes by construction — but only
if the *row pitch* is handled: the shadow is `tbw`-wide and the source is `width`-wide, so each row is a
`width*4`-byte copy at `y*tbw*4`. The padding stays zeroed by the existing `memset`.

### 4.2 Why the swizzle copy is the second target

For a 256-wide 8888 texture the current loop issues `rows` 16-byte memcpys per 16-byte block — 16,384
small copies per image. The destination block layout is 128 bytes (8 rows × 16 B) contiguous per block, so
the band buffer can be assembled per block and copied with one 128-byte `memcpy` per block. The output must
be compared byte-for-byte against the pre-change driver on the same texture (the reference capture is not
enough: it is 5650-quantised).

### 4.3 What is explicitly not the problem

The writeback is 14 µs; `malloc`+`memset` of the shadow is one 256 KB allocation and one memset; the
residency allocator copies nothing at upload. Do not touch them unless T1's instrumented build says
otherwise. And respect the floor: 256 KB into uncached EDRAM costs at least ~3.6 ms on this console, so a
"fast" upload target below that is a contradiction, not an ambition.

## 5. Budgets

- Target: 256² 8888 ≤ 10 ms, 5650 ≤ 12 ms, 64² ≤ 1 ms (from 35.9 / 26.9 / 3.1).
- Swizzle phase: ≥20 % off in T4. **The ceiling is the EDRAM write floor**: one flat 256 KB memcpy measured
  3.6 ms (71 MB/s), and the banded swizzle is 5.0 ms, so the whole realistic win in this phase is ~1.4 ms.
  A claim above the floor is a measurement error, not a success.
- Frame time: unmoved inside the run spread; a gain there is not the claim.
- Upload runs: 30 iterations per arm, median and min/max, so a single slow first iteration cannot flatter
  the result.
- Gates exact (284 / 613 / hashes), captures 0 diff.

## 5b. Profiler plan (PSP Performance Studio)

The claim is load-time CPU, so the profiler's role is to prove nothing else moved.

- **teximages:** one per first use, as now; the upload count must not change.
- **GE lists:** the upload adds no draw and no list words; a change in draw or list count is a defect.
- **Frame time:** unmoved; the 3D and 2D benchmarks are the control arms.
- **CPU attribution:** the load path may appear in the load profile; it must not appear in the frame's
  hotpath list. If it does, the fast path has been put in the wrong place.

**Implementability note.** The decode loop and the banded copy are both self-contained static functions in
`gl_texture.c`; the probe can call the driver's own `uploadTexels` only through `glTexImage2D`, so the
instrumented build (`PSPGU_UPLOAD_STATS`) is what separates them inside the driver. The fast path is a
branch at the top of `uploadTexels` — no API change.

## 6. Measurements

| # | Arm | Driver | 256² 8888 | 256² 5650 | 64² 8888 | Gates / pixels |
|---|---|---|---|---|---|---|
| 0 | baseline (`b45`) | `09356e90…` | 35.9 ms | 26.9 ms | 3.1 ms | 284 / 613 / hashes / 0 diff |
| 1 | instrumented, split | `b45`+stats | decode 23.2 / copy 7.5 | decode 8.4 / copy 3.7 | — | sums to the raylib total |
| 2 | `upload_split` probe | — | decode 4.1 / swizzle 5.0 / wb 0.01 | — | — | reproduces the scoping probe |
| 3 | same-format row copy | `b45` | **12.1** (decode 4.0) | 26.9 | 1.56 | 0 diff |
| 4 | packer without per-texel calls | `b45` | 12.1 | **10.9** (decode 6.5) | 1.56 | 0 diff |
| 5 | block-granular swizzle | `b45` | **rejected**: copy 7.5 → 8.4 | — | — | 0 diff |
| 6 | fused row copy + swizzle, **adopted** | **b46** | **10.76** (min 10.69) | 10.95 | 1.48 | 284 / 613 / hashes / 0 diff |

Capture rule: 0 diff. A format-bound scene is not in scope here; the number to move is the load.

## 7. Exit criteria

- The before/after table is complete for 64²/256²/512² at 8888 and 5650, with the split per phase.
- Every gate exact, every capture 0 diff, frame time unmoved.
- Any adopted change carries its driver hash and a one-line note in 053 and 115.
- If the target is missed, the split says where the remaining time is and the sprint closes with that
  number; it does not reopen 115's policy to compensate.
- Docs strict; commit and push.

## 8. Result

**Closed 2026-12-13 on driver `b46` (`aa1ef235…`).** 256² 8888 **35.9 → 10.76 ms** (min 10.69), 5650
**26.9 → 10.95**, 64² **3.1 → 1.48**. The 8888 target (≤10 ms) is **missed by 0.76 ms (7 %)**, recorded
rather than tuned: the remaining time is the copy itself, at the EDRAM write floor plus the block scatter.

**T0 — the 052/053 figure is withdrawn, and the first explanation was wrong.** `load_path`'s `upload_png` read
31.8 ms while `texture_pattern` read 10.8 ms, and this sprint first blamed a mid-session list wait. The
[P10-S43 follow-up](118-phase10-upload-24bit-and-call-site.md) disproved that with the same image at three
call sites (idle, between frames, inside a frame): **7.2-7.5 ms each**. The real difference was the source
format — `logo.png` decodes to **R8G8B8**, which had no fast path and paid the per-texel loop (21.3 ms on
Lane B), while the probe's image is RGBA. 179 µs for 256 KB is still impossible (1.4 GB/s), so the 052/053
zone also measured something else; its number is withdrawn in 053.

**T1 — the split, instrumented in the driver.** `PSPGU_UPLOAD_STATS=1` (wired through the Makefile and
`pspgu-build.sh`'s forwarding list) prints `UPLOADSTAT <w>x<h> <psm> decode=… copy=… row=…` and
`UPLOADALL … prep/upload/apply/total`. It is what attributed the work below; the scoping probe stays as the
from-below bound.

**T2 — identity copy, and the double zeroing.** The per-texel `readSourceRGBA`+`packRGBA` path cost
**23.2 ms** of decode for an RGBA→8888 upload; a row copy at the `tbw` pitch costs **4.0 ms**. Two 256 KB
zeroing passes went with it: `calloc` became `malloc` (the shadow is written, and the no-pixel path memsets),
and the memset now runs only when padding exists. The **fused** variant (T2d) builds each 8-row band once
from the source and writes both the shadow and the swizzled blocks from it, removing a second read of the
image: 12.1 → **10.76 ms**, 0 diff.

**T3 — the packer.** 5650/4444 hoist both format switches out of the loop and write two texels per 32-bit
store: decode 8.4 → **6.5 ms**, total 27.7 → **10.95 ms**. The 4444 bound from 115 is untouched.

**T4 — rejected with a number.** Gathering the eight 16-byte block writes into one 128-byte copy per block
measured **8.4 ms against 7.5 ms** (+0.9): the uncached write path already combines the stores, and the
stack gather only adds a copy. The 16-byte form is kept, and the rejection is in the code as a comment so it
is not retried.

**T5 — gates on `b46`.** `basic_shapes` 284, `batch_check` 613, showcase FBHASH
`86b1e3c2 / c4b13eb4 / 670d502c`, `scene_3d` capture **0 diff**, 3D work **0.621 ms** (109's spread
0.629-0.644) — the frame did not move. `texture_pattern` renders 0 diff against the pre-change driver.

**T6 — closed.** Driver b46; pointers dated 2026-12-13 in [053](053-phase11-compiler-and-linker.md) (its
upload figure withdrawn) and [115](115-phase10-texture-format-fetch-policy.md) (its follow-up closed).

## 9. Follow-ups

- 512×512 8888 is 1 MB; if the fast path makes it cheap, the residency floor from [109](109-phase10-clut8-mipmaps.md)
  can be re-baselined.
- If T3's packer is still the bottleneck at 5650, a VFPU pack (4 texels per iteration) is the next step;
  measure before writing it.
- Background loading (a loader thread doing the copy while the main thread draws) is a different question
  and belongs in a streaming sprint, not this one.
- **The mid-session wait does not exist** (disproved by [118](118-phase10-upload-24bit-and-call-site.md)):
  idle, between frames and inside a frame all measured 7.2-7.5 ms for the same RGBA upload. What looked
  like a wait was the RGB source path; 118 fixes it and prices the shadow write.
- The shadow write is ~4 ms of the adopted 10.8. Deferring it to eviction (it is only the reload source)
  would need a residency change; out of scope here.

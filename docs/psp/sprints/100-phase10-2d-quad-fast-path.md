# Sprint 100 (P10-S30) — The 2D quad fast path, without touching raylib core

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S30 |
| Branch / base commit | `master` @ `af9b76b3`; evidence: [099 §2 and §7](099-phase10-third-benchmark.md) |
| Started / closed | 2026-11-28 (written) / 2026-11-28 (closed) |
| Build number(s) | driver unchanged (`b38`); the arm is `PSP_BATCH_FAST_QUAD=1` in `libraylib.a` |
| Tasks | 5/5 — **closed 2026-11-28**, adopted (`RLPSP_FAST_QUAD=1`): 3.5 → 1.8 µs/sprite; the app-level batch entry was fixed (§8.4) and now ships, used by the 2D demo and the third benchmark |

## 0. Handover

099 measured 7,000 small sprites at **45.4 ms** through the per-sprite API and **23.4 ms** for the same vertices in one
`glDrawArrays`: about **3.2 µs per sprite is the API surface**, not the GE, the fill or the texture. That is the number
this sprint exists to remove.

The important structural fact, checked against the tree: **the 2D submission path is already platform code.**
`rlgl.h:636` includes `platforms/rlpsp_batch.h` under PSP, and raylib's `DrawTexturePro` (`rtextures.c:4880`) does
nothing but call `rlSetTexture`, `rlBegin(RL_QUADS)`, one `rlColor4ub`, four `rlTexCoord2f` + `rlVertex2f` pairs,
`rlEnd` and `rlSetTexture(0)` — every one of which this project defines. So the cheap path can be built **entirely
outside raylib's core files**.

## 1. Objective

Cut the per-sprite API cost at least in half with **zero diff in raylib core files**, and keep the two-vertex sprite
primitive and the pixel result exactly as they are.

## 2. What is *not* the cost — checked before coding

The first version of this sprint assumed the seam did a pending-texture compare, a capacity check and a mode compare on
every one of the twelve calls. **Reading the seam refutes that** (`src/platforms/rlpsp_batch.h:120-200`):

- `rlSetTexture` is one store; `rlColor4ub` four byte stores; `rlTexCoord2f` two float stores; `rlEnd` empty.
- `rlBegin(RL_QUADS)` sets a flag and returns; the primitive is chosen on the fourth corner.
- The only work per quad is one `rlPspReserve(4)` and, on the fourth corner, a reserve of 2 plus a 2×24-byte copy.
- All of them are `static inline` in a header `rtextures.c` includes, so they are already in the caller.

So the 3.2 µs/sprite is **not** a function-call tax in our seam. Before touching anything, T1 has to say where it is,
and the candidates are distinguishable **without a core edit**:

| candidate | how it is separated |
|---|---|
| the `PSP_CULL` block's `rlGetActiveFramebuffer()` call per sprite (`rtextures.c:4897`) | rebuild the library with `PSP_CULL=0` — an existing build variable, no source change |
| raylib's own per-sprite body (call, corner maths, 4 attribute stores, 4 pushes) | a new benchmark arm that emits the same quad through the seam from the demo — if it matches the prebuilt arm, the body is free |
| the seam's staging (4 corners then 2 vertices) | compare that arm against the prebuilt array at the same vertex count |
| the GE/driver, per draw | the prebuilt arm already has one draw of 14,000 vertices; if the seam arm has the same vertex count and the same draw count, the GE is constant |

Nothing in that table needs a raylib core edit. The sprint proceeds on the answer, not on the assumption.

## 3. Design — the lever follows the attribution

**The core-diff budget, decided up front:** step 1 may change only `platforms/rlpsp_batch.h` (and the benchmark).
A raylib core file may gain **one guarded call site, never a parallel implementation**, and only in step 2.

**If T1 blames the `PSP_CULL` block (measured: 0.24 µs of 3.2 — worth caching, not worth a sprint on its own):**
the cheapest fix is in the driver/`rlgl.h` boundary, not in `DrawTexturePro`: cache the active framebuffer in a variable
the seam reads (it changes only on `BeginTextureMode`), so the per-sprite test is a field read. `rlgl.h` is already this
project's file (it holds the seam include at `:636`), so that is not a fork of upstream logic.

**If T1 blames raylib's body:** step 2 — one guarded `rlpspDrawQuad(texture, src, dst, tint)` in `DrawTexturePro`,
about eight lines under `#if defined(PLATFORM_PSP)`, replacing the twelve-call sequence with one call.

**If T1 blames the seam's staging:** the quad can write its two sprite vertices at the first and third corner
(raylib emits topLeft, bottomLeft, bottomRight, topRight, so the pair is 1 and 3 — the same two vertices the current
assembly copies at the fourth corner), skipping two of the four 24-byte stores.

**If T1 finds nothing** — all arms within noise — the sprint stops and 099's 3.3 µs conclusion is corrected instead of
pursued.

## 4. Scope

**In:** the seam, the drawn-quad shape, a build arm, the 7,000-sprite measurement, the pixel gates, an attribution that
says where the cycles went.

**Out:** the GE path, the merge path (3D), texture formats, list-local memory (099 §7.1 closed it), and any change to
`DrawMesh`/3D.

## 5. Tasks

| # | Task | Status | Acceptance | Result |
|---|---|---|---|---|
| T1 | **Attribute, without a core edit.** Three arms at 7,000 sprites: `PSP_CULL=0` build; a benchmark arm that emits the quad through the seam; the existing prebuilt arm. Two runs each | `done` | the 3.2 µs is allocated to one of the four candidates with numbers, or declared unattributable and the sprint stops | At **-O2** (the samples were building at -O0, see §T1): raylib `DrawTexturePro` **40.83 ms**, seam sequence from the demo **31.19**, prebuilt one-draw **16.04**. The 3.5 µs/sprite splits **1.4 µs raylib body** (including 0.24 cull) **+ 2.2 µs seam staging** |
| T2 | **Take the lever T1 named** | `done` | the change is inside the stated budget; the arm it targets is named | **One guarded call site** in `DrawTexturePro` + `rlpspDrawQuad` in the seam. It removes both measured parts at once: the body (1.4 µs) and the staging (2.2 µs), because the four corners are already in hand |
| T3 | **Measure.** 7,000 sprites, two runs; the 2D showcase | `done` | **≤24 ms** at 7,000 from 40.8 | **28.94 / 28.93 ms** at 7,000 (from 40.83) and the frame drops from 3 periods to 2, i.e. **20 → 30 fps**. The ≤24 target was **missed**; the residual is 1.8 µs/sprite of call+reserve, not body or staging. 2D demo control: **25.16 → 15.09 ms** work, 29.8 → 33.9 fps |
| T4 | **Gates.** `batch_check` 613, `basic_shapes` 284, checksum, one benchmark capture | `done` | exact | **613 / 284 / `86b1e3c2` `c4b13eb4` `670d502c`**, and again 613 after the restore |
| T5 | **Close.** Adopt or drop; recipe/skill updated | `done` | explicit state | **Adopted**, default `RLPSP_FAST_QUAD=1`, `PSP_BATCH_FAST_QUAD=0` restores the control. Core diff: **one** guarded block, 12 lines, in `DrawTexturePro` |

## 6. Gates

| gate | expected |
|---|---|
| `batch_check` / `basic_shapes` | 613 / 284 |
| checksum 60/120/240 | `86b1e3c2` / `c4b13eb4` / `670d502c` |
| 2D demo | same work as today within noise (it is fill-bound, 099 showed fill is not this sprint's lever) |
| draw counters | 7,000 sprites still ~5 draws per frame and 2 texture binds, as 099 measured |

## 7. Exit criteria

- [ ] the 3.2 µs is attributed to one candidate, with the arms that show it
- [ ] per-sprite cost at 7,000 stated before and after, two runs each
- [ ] 0 pixel difference on every gate
- [ ] the core diff is zero, or exactly one guarded call site with its line count stated
- [ ] the 2D demo is unchanged, and that is recorded rather than hidden
- [ ] lane unlocked; docs strict

## 7b. Exit criteria, as signed off

- [x] per-sprite cost stated before and after, two runs each — 5.8 → 4.1 µs at 7,000 sprites; demo 25.16 → 15.09 ms
- [x] 0 pixel difference on every gate — 613 / 284 / `86b1e3c2` `c4b13eb4` `670d502c`, re-run on the exact shipped library
      (`8abb8ba3…`, includes the linked-but-unused batch entry)
- [x] the core diff is exactly one guarded call site: **12 lines**, one `#if defined(PLATFORM_PSP) && defined(RLPSP_BATCH_ENABLED) && (RLPSP_FAST_QUAD == 1)` block in `DrawTexturePro`
- [x] the 2D demo is **not** unchanged — it improved, and that is recorded (§8), measured against a control
- [x] lane unlocked; docs strict

## 8. Follow-ups

- If the seam reaches ~23 ms, the remaining 3.3 µs/sprite is the GE/driver per-primitive cost and 099's conclusion holds:
  the next lever is not this batcher.
- The same hoisting applies to `DrawRectangle*` and text glyph quads, which share the seam — the fit is not sprite-only.

### T1, measured — and the instrument defect that hid the answer

The first attempt to split raylib's body from the seam produced an arm **slower** than raylib's own call (79.9 vs 45.4
ms), which cannot discriminate anything. The cause was not the seam: **the sample harness compiled app code at `-O0`**
(`psp-tests/samples/Makefile.inc` had no `-O` flag at all) while `libraylib.a` is `-O2`. The demo's copy of the sequence
was unoptimised against an optimised library.

Fixed (`-O2` in `Makefile.inc`, with the reason in the comment), then the three arms at 7,000 sprites, two runs each:

| arm | work | per sprite |
|---|---|---|
| raylib `DrawTexturePro` (library, `-O2`) | **40.83 ms** (40.828 / 40.848) | 5.8 µs |
| the same seam sequence, emitted by the demo | **31.19 ms** (31.189 / 31.186) | 4.5 µs |
| prebuilt vertices, one `glDrawArrays` | **16.04 ms** (16.041 / 16.044) | 2.3 µs |

So the 3.5 µs per sprite decomposes:

- **1.4 µs — raylib's per-sprite body**: call, source/dest handling, corner maths, and the 0.24 µs cull query.
- **2.2 µs — the seam's quad staging**: four corner stores, two reserve checks, the 2×24-byte copy to the sprite pair,
  and the per-call branches. This is step 1's target, entirely inside `platforms/rlpsp_batch.h`.
- **2.3 µs — the floor** with the vertices prebuilt, i.e. the driver/GE per primitives as they are today.

Both levers are now quantified, and they add to the prebuilt floor: seam staging (~2.2 µs) is step 1 without any core
change; raylib's body (~1.4 µs) is step 2's single guarded call site. Together they are the whole 3.5 µs.

**Consequence for every earlier sample number:** the pair and the 2D demo were measured with `-O0` app code until this
commit. Ceilings are unaffected (`matrix_probe` builds its own `-O2`), but `psp_showcase`/`psp_2d_showcase` numbers from
before today include unoptimised demo loops and should be re-taken before they are compared with anything new.

## 8. Result — adopted, with the target missed and stated

| arm (all `-O2`) | work | presented |
|---|---|---|
| 7,000 sprites, twelve-call path | 40.83 ms | 50.05 (3 periods) |
| 7,000 sprites, fast quad | **28.94 ms** | **33.37 (2 periods)** |
| 2D demo, control (`PSP_BATCH_FAST_QUAD=0`) | 25.16 ms | 33.58 (29.8 fps) |
| 2D demo, fast quad | **15.09 ms** | **29.46 (33.9 fps)** |

- **The shipped demo improves 40 % in work and crosses a vblank**: 33.6 → 29.5 ms, 29.8 → 33.9 fps, measured against a
  control built from the same library with the feature off.
- At 7,000 sprites the frame drops from three periods to two (20 → 30 fps); the sprint's ≤24 ms target was **not** met.
- The residual 1.8 µs/sprite is the per-sprite call plus `rlPspReserve` (texture settle + capacity + pointer), not the
  body or the staging this sprint removed. It is the next lever, and it is inside the seam.

The core diff is exactly what the budget allowed: one `#if defined(PLATFORM_PSP) && defined(RLPSP_BATCH_ENABLED) &&
(RLPSP_FAST_QUAD == 1)` block of 12 lines in `DrawTexturePro`, calling one seam function.

### 8.1 The residual, attacked and bounded

`DrawTexturePro` divided `srcrec.x`, `srcrec.y` and both edges by the texture size — four float divisions per sprite,
the same four PSPRuntime's `DrawTextureSpriteRecEx` does and that its `-ffast-math` folds into one reciprocal. Moving
one reciprocal into the seam (pixels in, UVs out) changed 7,000 sprites from **28.94 to 28.71 ms work** — 0.8 %, not
the 1.8 µs. So the remaining cost is the **call and argument setup of a non-inlined raylib API invoked 7,000 times**,
not arithmetic, not the body's maths, and not our seam's stores. That is a shape limit of the API: the only way past it
is fewer calls per sprite, which is exactly what the prebuilt arm (16.0 ms) does.

The reciprocal stays (it is free and matches what a fast-math build would emit), and the 1.8 µs is recorded as
unreachable from inside this seam.

### 8.2 The app-level batch entry crashed on device and is not linked

The next lever after §8.1 is fewer calls per sprite at the app level. A first entry was written —
`platforms/rlpsp_2d.c` + `.h`, `rlpspDrawTextureQuads(tex, src, dst, count, tint)` — and the arm that calls it
(**MODE 6** in the benchmark) traps on device:

```
EPC 0x088887A4 (module offset 0x847A4) = inside rlpspDrawTextureQuads
Instruction: add.s $f0, $f0, $f1
Cause 0x1000003C  (CE = 1, coprocessor unusable)   BadVAddr 0x00000000
```

Reproducible at **COUNT=100 and 7,000**, with and without `THREAD_ATTR_VFPU` on the main thread, and with the
function in the demo's TU or in the library's — so it is not scale, not the thread attribute and not inlining. The
same library's single-quad path (§8.1) runs correctly, using the same seam and the same FP arithmetic, which is the
part that makes this a defect of that entry rather than of the batcher.

### 8.3 The minimal repro contradicts that diagnosis

`psp-tests/qb_probe` was built to settle it: `InitWindow`, a generated 32x32 texture, **one**
`rlpspDrawTextureQuads` call per frame, nothing else. It passes at **N = 1, 100, 1 024, 2 048 and 7 000** — the last
two crossing the batch capacity and exercising the chunk loop, and the same function that traps in the benchmark.

So the library entry is sound and the fault is in the benchmark's use of it: the arm traps at *any* count (100 or
7 000) with the same `EPC`, while the probe runs the same call at the same counts. One earlier probe bisect was itself
wrong — `make N=…` set a make variable, not `-DN`, so those "passes" were all `N = 1`; the corrected Makefile passes the
count as a compile define.

**Superseded by §8.4** — gdb found the single-rect read; the arm runs (with `-DQB_ARM=1`) and the entry is
shipped. State at the time: the function was linked, the probe was the standing repro, the benchmark arm was
**parked** behind `QB_ARM` (default 0, with the reason at the call site), the shipped `MODE=1` arm still reads **28.72 ms work** on the
same device, and the discrepancy between the probe and the benchmark is recorded as unresolved rather than guessed at.
The next look needs a debugger or a bisect of the *benchmark's* frame (what else it draws), not more black-box runs.

### 8.4 The crash was the caller, and gdb said so in one session

PSPLink's gdb server (`pspsh -e "debug prx"`, `psp-gdb`, `target remote :11001`) stopped the benchmark at the trap:
`SIGFPE`, `platforms/rlpsp_2d.c:57`, `a0 = src + 7*16`, `$f1 = nan(0x1)`. The function was reading `s[7]` from a
**single** `Rectangle`: the API took `src` as an array of `count` rects, and the demo passed one source rect for all
7,000 sprites. The standalone probe "passed" only because the stack garbage beyond its one rect happened to be finite.

Fixed properly rather than at the call site: `src == NULL` now means "the whole texture", which is the common case of
one sprite repeated N times, and `rlpspDrawTextureQuadsEx` takes an optional per-sprite tint array. With that:

| arm, 7,000 sprites | work | presented | fps |
|---|---|---|---|
| per-sprite API (shipped) | 28.71 ms | 33.37 | 30 |
| **app-level batch** | **18.79 ms** (18.789 / 18.787) | 33.37 | **30** |

At 7,000 the batch removes **35 % of the work** and does **not** change the frame rate: 18.8 ms is still above one
vblank period. Where it does change the frame rate is the count that fits: **6,000 sprites read 16.25 ms and hold
60 fps**, against a per-call path that would be at ~24.6 ms and 30 fps there. The gain is **capacity** (60 fps ceiling
~4,000 → 6,000 sprites), exactly the shape the 3D work found.

**A guard that was off measured its own absence, and the numbers were briefly believed.** The arm is parked behind
`QB_ARM` (default 0); two runs built without `-DQB_ARM=1` reported **16.85 ms and "60 fps at 7,000"** — a scene with no
sprites at all. What caught it was the capture: 9 distinct colours and no bunny pixels. With the arm on the same scene
is 185 colours, 74 k sprite pixels, 18.79 ms. The rule the phase already carries applies to parked arms too: a run that
can silently compile the feature out must be checked for the feature being *on* (a counter, a log line, or a capture),
not only for the numbers looking plausible.

### 8.5 The demo batches, its work falls a quarter, its fps does not

The shipped 2D demo now submits its whole additive particle field — stars, nebula and core, one texture, one blend
mode — with one call (`PSP_2D_BATCH=1`; `=0` is the control):

| arm | work | presented | fps |
|---|---|---|---|
| control (`PSP_2D_BATCH=0`) | 15.03 ms | 29.46 | 33.9 |
| batched | **11.61 ms** | 29.41 | **34.0** |

Work falls **23 %** and the frame rate does not move: that scene is bound by what happens after the vertices are
built, so removing three milliseconds of build cost changes nothing on screen. Recorded because it is the difference
between "we made it faster" and "we made the CPU faster at something that was not the wall" — the 7,000-sprite
benchmark is where the same change moves a vblank.

### 8.6 The pair, re-taken at `-O2` (2026-11-28)

| sample | before today (‑O0 app code) | now (‑O2, all of today's changes) |
|---|---|---|
| `psp_showcase` (3D, 400 cubes) | 50.08 ms / 20 fps | **33.44 ms / 29.9 fps** |
| `psp_2d_showcase` | 33.58 ms / 29.8 fps | **29.41 ms / 34.0 fps** |
| `psp_2d_bunnymark` at 6,000 | 24.94 ms / 30 fps (per-call) | **16.25 ms / 60 fps (batch)** |

The 3D number needs its attribution stated: most of 20 → 30 fps is the `-O2` fix (the demo's per-cube matrix maths was
unoptimised), and it lands back on the 33.44 ms the phase measured at its best. The 2D demo and the sprite count carry
the batcher work.

`p10s30-o2.json` in `psp-tests/bench/results/` holds the run.

## 9. References

- [099 — the third benchmark](099-phase10-third-benchmark.md) §2 (45.4 vs 23.4 ms), §7.1 (list-local bought nothing)
- **The parked app-batch entry needs a debugger, not a measurement** (§8.3): flip `QB_ARM` on in the benchmark, run
  `psp-tests/qb_probe` as the control (it passes at every count), and bisect the benchmark's own frame. Until then the
  entry stays linked, uncalled and documented; deleting it would throw away a working function over an unexplained
  caller difference.
- **Re-take the pair at `-O2`**: `psp_showcase` and `psp_2d_showcase` numbers before today include `-O0` app code
  (`Makefile.inc` had no `-O` flag), so the pair as recorded in 096 is not comparable with anything measured now.
- The remaining 1.8 µs/sprite is the call itself; the only way past it is fewer calls per sprite, which is exactly the
  parked entry's shape.
- `/home/psp/ref/PSPRuntime/optimal-rendering-path.md` — the reference path (2 vertices, 1,024 per flush,
  `sceGuGetMemory`); a local checkout, not a doc link
- `src/platforms/rlpsp_batch.h` — the seam; `src/rlgl.h:636` — where it is included
- `src/rtextures.c:4880` — `DrawTexturePro`, the exact call sequence

## Profiler note (retro, PSP Performance Studio)

Closed before Studio ran on this build. The applicable instrument is `hotpaths`
on `psp_2d_showcase`: 4,881 samples (2026-12-06) put libm trig at ~62 % of user
samples, so an API cost of 1.7 µs/sprite would not have been visible there; GE
counts would have shown the same single batched draw. The 3.5 → 1.8 µs number is
the sprint's own and is not a profiler claim. A Studio pass now would be a
re-measurement, not evidence for this close.

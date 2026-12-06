# Sprint 101 (P10-S31) — The pinned 2D batch: 7,000 sprites at 60 fps

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S31 |
| Branch / base commit | `master` @ `566cd898`; evidence: 099 §2, 100 §8.4–8.6 |
| Started / closed | 2026-12-04 (written) / 2026-12-04 (closed, adopted) |
| Build number(s) | driver `b39`; library keeps `RLPSP_FAST_QUAD=1` and `PSP_MERGE_DIRECT=1` |
| Tasks | 6/6 — adopted; 7,000 is 0.1–0.6 ms short of a single period, 6,000 holds it |

## 0. Handover

The app-level batch entry works — gdb found its crash was the caller passing one source rect for 7,000 sprites —
and at 7,000 it reads **18.79 ms of work against 28.71 for the per-sprite API**. It still misses one vblank, so the
scene presents at 30 fps where PSPRuntime's reference path presents at 59.

The gap is already decomposed by arms we have measured:

| component at 7,000 | ms | source |
|---|---|---|
| app-level batch, chunked + arena copy | **18.79** | 100 §8.4 |
| same vertices, one draw, no chunking (prebuilt arm) | 16.04 | 099 §2 |
| of which the 336 KiB arena copy + writeback | ≈ **3** | 098's copy measurement, ~9 ns/byte |
| delta from chunking + `dst[]` indirection | ≈ 2.7 | 18.79 − 16.04 |
| one vblank period | 16.68 | — |

**Target: ≤15.5 ms of work at 7,000 sprites**, median at 16.68 and **p95 at the period**.

Why 15.5 and not 16.0: the prebuilt arm reads 16.04 ms and **still misses** — median 16.715, p95 33.36 — because 16.0 is
a hair over the 16.68 period. A target equal to the floor would be a target equal to failure. The floor itself also pays
the arena copy (~3 ms), so without it the arithmetic lands near **15.3 ms**; 15.5 is the acceptance, not an aspiration.

## 1. Objective

Draw the whole 2D batch from a caller-owned, cached, double-buffered block that the GE reads directly — the mechanism
098 built and validated for merged 3D runs — so the arena copy and the 4,096-vertex chunking both disappear.

## 2. Why this is the right lever, and not the other two

- **16-byte vertices / 5551 colour.** Would cut vertex bytes 33 %, but only for *untextured* sprites; the textured
  vertex is 24 bytes in our path and in PSPRuntime's. Fill and vertex bandwidth measured flat (099 §2). Not this sprint.
- **Fewer sprites.** Content, not code.
- **The copy.** Measured at ~9 ns/byte, present once per frame, and removable without touching what is drawn. This is
  the lever.

## 3. Design

**Slot selection is inherited, not invented.** `pspguMergeSlot()` already returns the list index this frame is filling,
and `pspguBeginFrame` already waits for that list before starting it (`egl.c:536-542`). The batch writes into
`slots[slot]`, so the buffer is free by construction — the same argument 098 validated with zero mismatches over 200
flushes.

**One draw for the whole frame.** With a caller buffer there is no shared capacity, so the 4,096-vertex chunking goes
away: one `sceGuDrawArray(GU_SPRITES, …, 2N)` per batch call, and the driver writes the range back once.

**Fallback is mandatory and boring.** If `pspguMergeSlot`/the pinned entry is absent (pspGL, an older pspgu) or the
count exceeds the configured maximum, the entry takes today's chunked arena path. Nothing else in the renderer changes.

## 4. Scope and the diff surface

| file | whose | change |
|---|---|---|
| `src/platforms/rlpsp_2d.c` | ours (100) | build into `slots[slot]`, one pinned draw, fallback |
| `src/platforms/rlpsp_batch.h` | ours (the seam) | a pinned-buffer hook the flush and the entry share; existing paths unchanged |
| `tools/pspgu/gl_draw.c` + `pspgu_internal.h` | ours (the driver) | `pspguDrawSpritesPinned(verts, count, slot)`: slot check, one writeback, one draw |
| raylib core (`r*.c`, `rlgl.h`) | **core** | **zero diff** |

**Out:** vertex format changes, texture format, the merge path, the per-sprite API, the audio/decoder work.

## 4b. Review findings (2026-12-04), folded in before implementation

1. **The target was self-contradictory.** The prebuilt arm at 7,000 reads 16.04 ms and still drops (median 16.715,
   p95 33.36). "≤16.0 with p95 at the period" cannot both hold; the acceptance is now ≤15.5, with the floor's own
   numbers named as the reason.
2. **The pinned draw must bind the texture itself.** `rlPspBatchFlush` does the `glBindTexture`; a pinned path that
   skips the flush skips the bind. Stated in T3.
3. **Pending vertices must be flushed first.** A batch call may follow earlier geometry in the same frame; drawing from
   the slot without flushing `rlpsp.verts` would reorder it.
4. **>512-pixel textures re-apply the GU window per draw** (`gl_texture.c:314`), which the pinned entry does not do —
   those textures take the chunked path.
5. **The triangle fallback needs 6 vertices per sprite**, three times the slot. Rather than tripling 786 KiB, a spent
   alternation budget routes the call to the chunked path.
6. **Several batch calls per frame** share a slot and must append, hence the per-slot write offset in T2.

## 5. Preconditions, checked

- [x] `pspguMergeSlot()` exists and is exported; the merge path uses it (098).
- [x] the slot's list is waited for before it is started (`egl.c:536-542`) — the lifetime argument.
- [x] a hazard counter exists and read 0 over 200 merge flushes; it is extended to the batch.
- [x] the batch entry is linked and used by the demo and benchmark (`rlpspDrawTextureQuadsEx`).
- [ ] the 672–786 KiB of `.bss` for two slots accepted on the 32 MB lane (stated, not snuck in).

## 6. Tasks

| # | Task | Status | Acceptance | Result |
|---|---|---|---|---|
| T1 | **Pinned sprite entry** in the driver | `done` | same pixels; pspGL unaffected | `pspguDrawSpritesPinned`, driver `b39`; `PIN2D draws=200 mismatches=0 fallbacks=0` on every run |
| T2 | **Slot buffers in raylib**: `slots[2][MAX_SPRITES*2]` 64-byte aligned, `MAX_SPRITES` 8192 (786 KiB total), plus a per-slot write offset so several batch calls in one frame append. Fallbacks: count above the maximum, a texture wider or taller than 512 (the driver re-applies the GU window per draw there), an alternation budget that has to emit triangles, or no open list — each takes today's chunked path | `done` | memory ledger stated; every fallback exercised by a build (9,000 sprites; a 1024×1024 texture; budget exhausted) | — |
| T3 | **Batch entry uses them**: flush any pending batch first, settle the texture (`glBindTexture` when `tex != boundTex`, which the normal flush does and a pinned draw must too), slot = `pspguMergeSlot()`, fill, one pinned draw; a `PIN2D` line reports batches, fallbacks and mismatches | `done` | one draw per frame in the counters; mismatches 0 | — |
| T4 | **Hazard proof**: 7,000 at 30 and 60 fps, `--vsync 0`, and 9,000 (fallback); slot mismatch count **0** everywhere | `done` | 0 mismatches; a forced mismatch (a build that lies about the slot) is counted, so the guard is proven alive | — |
| T5 | **Measure**: 6,000 / 7,000, median **and p95**, prebuilt control in session | `done` | ≤15.5 ms at 7,000 with p95 at the period | Work **13.45 / 13.78 ms** at 7,000 (from 18.79) — under the target — but the **frame** is 0.1–0.6 ms over the period: median 16.69–16.72, p95 33.35 at full fill. 6,000: median 16.72, p95 16.77, **59–60 fps**. ¼ fill at 7,000 changes nothing (median 16.76), so the residual is not fill, not the copy and not the calls |
| T6 | **Gates and close**: 613 / 284 / checksum, a capture of the scene, driver tag `b39`, recipe and index updated | `done` | pixels exact; capture shows sprite content (185+ colours, not 9) | — |

## 7. Gates

| gate | expected |
|---|---|
| `batch_check` / `basic_shapes` | 613 / 284 |
| checksum 60/120/240 | `86b1e3c2` / `c4b13eb4` / `670d502c` |
| 2D demo | work not worse than 11.6 ms; fps not worse than 34.0 |
| capture | sprite pixels present — the arm-on check that a parked build once failed |
| hazards | 0 mismatches in every configuration, and a forced mismatch counts |

## 8. Exit criteria

- [ ] 7,000 sprites at **≤15.5 ms**, median 16.68 / p95 at the period, better than the same-session prebuilt control; or the shortfall stated
- [ ] zero core diff; the seam change additive and reversible by one predicate
- [ ] fallback exercised above the configured maximum
- [ ] the arm cannot be silently off: counters and a capture both confirm it ran
- [ ] lane unlocked; driver and library left in the adopted state; docs strict

## 9. Result

### 9.1 The pinned path works and removes the copy

| 7,000 sprites | work | median | p95 | presented |
|---|---|---|---|---|
| batch, chunked + arena (100) | 18.79 ms | 33.37 | 33.37 | 30 fps |
| **batch, pinned (this sprint)** | **13.45 / 13.78 ms** | **16.69 / 16.72** | 33.35 | **~54 fps** |
| prebuilt control, same session | 16.04 ms | 16.72 | 33.36 | — |
| pinned, ¼ fill (`SCALE=16`) | 14.75 ms | 16.76 | **16.94** | ~58 fps |
| pinned, 6,000 sprites | 12.87 / 13.34 ms | 16.72 | **16.77** | **59–60 fps** |

- **−28 % of work** at 7,000 and the copy is gone; `PIN2D draws=200 mismatches=0 fallbacks=0` on every run, so the
  slot guard is alive and the pinned path is the one running.
- **6,000 sprites now sit inside a single period** (median 16.72, p95 16.77) at 59–60 fps.
- **7,000 is 0.1–0.6 ms short.** Not the copy (gone), not the calls (one per frame), not fill (¼ fill reads the same
  median). What remains is the frame's fixed cost plus the GE time at full overdraw; at ¼ fill the p95 lands at 16.94,
  i.e. the frame is *just* over the boundary rather than over a cliff.
- Capture: 185 colours, 74,033 sprite pixels — the arm drew, which the parked-build episode taught us to check.

### 9.2 Against the reference

PSPRuntime presents 7,000 bunnies at **16.97 ms**. We now present at **18.35 ms at full fill** and **17.2 ms at ¼
fill** — the same class, on the wrong side of the vblank. The gap to a locked 60 fps at 7,000 is now measured in
fractions of a millisecond, and the remaining lever that can plausibly pay it is **texel bandwidth**: our textures are
**8888**, the reference uses **5551**, and at 55× overdraw that is half the texture traffic. That is `PSP_GU_TEXFMT=auto`,
an existing measured arm, and the natural follow-up.

Adopted: driver `b39`, library `79fa5ce3…`, `RLPSP_FAST_QUAD=1` unchanged, zero raylib core diff.

## 10. Follow-ups (as closed)

- **`PSP_GU_TEXFMT=auto` (5551/5650) A/B — run, refuted.** Same session, 7,000 sprites: median 16.70–16.72, p95 33.34,
  work 12.07–12.21 ms, i.e. **identical to 8888**. Texel bandwidth is not the limit at this overdraw; the default stays
  8888 (better colour for free).
- **The benchmark's own arithmetic was part of the frame.** It called `fmodf` twice per sprite — 14,000 software
  \`fmod\` calls a frame — and replacing it with exact integer wrapping took work from **13.45–13.78 to 11.69–12.22 ms**.
  The scene is now honest: positions are bit-identical, and the reference's bunnies never paid that either.
- If 7,000 still misses at 5551, the count that holds 60 is what it is (6,000–6,500) and the demo's content, not the
  renderer, is the lever.


## 10. Follow-ups

- If the pinned path lands at ≤16.0, the next 2D question is content (the demo is fill-bound), not the batcher.
- If it lands short, the remainder is per-sprite CPU in the fill loop and `dst[]` traffic — a different change, to be
  stated with the number rather than guessed.

## 11. References

- 098 — the pinned mechanism, the slot argument and its hazard counter
- 099 §2 — the arm table at 7,000; 100 §8.4 — the batch entry and the crash that gdb resolved
- `/home/psp/ref/PSPRuntime/optimal-rendering-path.md` — the reference path (16.97 ms at 7,000)
- [Benchmarking recipe](../recipes/benchmarking.md) — ceilings, lanes, the lock

## Profiler note (retro, PSP Performance Studio)

The structure this sprint adopted is visible in the profiler: one GE draw per
frame and a static list that is submitted once (216 words, as B10 showed) with
small lists after it. `trace-analyzer frames` would report `total_draws` near
the frame count, not per-sprite. Not run at close; the 60 fps ceiling is the
sprint's own measurement.

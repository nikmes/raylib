# Sprint 121 (P10-S46) — Does the GE fetch faster from EDRAM? A vertex-source A/B in the bed

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S46 |
| Branch / base commit | `master` @ `44148df54`; driver pspgu `b49` (byte hash `0f74fdd4…`) |
| Started / closed | 2026-12-13 (written) / — |
| Build number(s) | the bed only; no driver or library change |
| Tasks | 0/5 |

## 0. Handover

**Why this spike.** [112](112-phase10-static-vram-relocation.md) placed baked geometry in VRAM and lost
**+51 % work** (175.26 vs 115.85 ms), because the baked draw reaches the driver as a client array and the
merge/expansion path re-reads it per draw. The named blocker is a **direct-pointer draw path** — the shape
[114](114-phase10-raw-gu-revalidation.md)'s bed already uses, where `sceGuDrawArray` gets the interleaved
pointer untouched.

That fix removes the penalty. It does **not** answer whether the GE fetches the same vertices *faster* from
EDRAM than from main RAM, and that is the number that decides whether VRAM geometry is a performance lever, a
RAM-relief measure, or dead. Nobody has measured it: 114 varied formats, draw counts, indices and layouts, never
the source address.

**The experiment.** In the bed, one mesh, one command stream, two buffers: the existing main-RAM
`mesh20` and a byte-identical copy in a reserved EDRAM block. Serial replay (`GU_SEND` →
`sceGeListEnQueue` → `sceGeListSync`) as in 114, 80 samples per arm, control first and last, pixels hashed
and diffed. The only variable is the pointer.

**What each outcome means, before the work:**

| result | consequence |
|---|---|
| EDRAM neutral | VRAM geometry is a **RAM-relief** measure only (~491 KB per 491 KB mesh, 6.9 ms once). It becomes a clean choice after the direct-pointer path, not a speed lever. 112's code stays dormant |
| EDRAM faster | a real lever. The relocation sprint waits for the direct-pointer redesign and then adopts placement behind `PSPGU_MESH_VRAM`, with a frame-level A/B (EDRAM bandwidth is shared with the framebuffer, textures and depth) |
| EDRAM slower | drop the idea; delete the dormant path |

**Read before acting.**

1. `psp-tests/gu_bed/README.md` — the rules (serial replay, CPU and GE separate, control both ends,
   non-background proves the arm rendered).
2. `psp-tests/gu_bed/main.c` — `add_arm`, `build_arm`, `send_and_wait`, `read_back`, the EDRAM layout at
   init (`draw` at 0, `disp` at `FB_BYTES`, `depth` at `2*FB_BYTES`), and `run_arm`.
3. [114](114-phase10-raw-gu-revalidation.md) §8 — the 20-byte mesh's numbers: 9,600 vertices,
   GE p50 1,241 µs, hash `e14adaa5`, non-bg 34,052.
4. [112](112-phase10-static-vram-relocation.md) §8 — why the raylib path lost, and the 6.9 ms relocation.

**Hard rules.**

- **Same bytes, same commands.** The EDRAM buffer is a `memcpy` of `mesh20`; the arm's format, count, state
  and matrices are identical to the main-RAM arm. A difference in any of those invalidates the A/B.
- **The EDRAM block must not overlap the framebuffer, display buffer or depth buffer.** The bed's three
  reservations end at `3*FB_BYTES` (816 KiB); reserve above it and print the offset and size in the run log.
- **Copy once, then never touch it.** The CPU writes the block before the first timed sample and does not
  read or write it during the arm. If a cache operation is needed, it is one `sceKernelDcacheWritebackRange`
  before the arm starts, not per sample.
- **The control must hold.** First and last arms are the main-RAM arm; a drift beyond 1 % invalidates the
  block (114's session rule).
- **A sign adopted across two sessions.** One session can show a 2-3 % difference by drift; adoption needs the
  same sign twice, or a spread that separates the arms within one session (report min/max).
- **The bed is the instrument, not the app.** No raylib, no pspgu, no library change.

## 1. Objective

Measure whether the GE fetches an identical interleaved vertex buffer faster from a reserved EDRAM block than
from main RAM, with pixel-identical output, and record the verdict that decides 112's fate.

## 2. Scope

**In:** two arms in `psp-tests/gu_bed` (main RAM, EDRAM), the EDRAM reservation and one copy, the timing and
pixel evidence, the verdict.

**Out:** the raylib draw path, the direct-pointer redesign itself, the driver, textures, index buffers, and any
frame-level claim (that is the follow-up if the single-draw result is promising).

## 3. Preconditions

- Lane A (PSP-1000) or B; the bed is console-agnostic, but the numbers are compared **within** one lane.
  Check the lane's lock before working; do not take another owner's lane.
- `psp-tests/gu_bed` reproduces 114's self-test: 28 B f32 1,553 µs vs 20 B s8 1,241 µs, ratio 0.799,
  hash `e14adaa5`, non-bg 34,052.
- The bed's EDRAM budget: three framebuffer-sized reservations (816 KiB of 2 MiB); the 192,000-byte mesh
  copy fits with >1 MiB to spare.

## 3b. Realignment (2026-12-13)

- 112 closed **rejected**; its code and probe stay behind `PSPGU_MESH_VRAM=0`.
- The redesign is a **prerequisite for adoption**, not for this measurement: the bed bypasses the driver, so
  it answers the fetch question today.
- The direct-pointer path is the same one 114 measured; its CPU numbers are the reference for what the
  redesign must reach.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Reserve the EDRAM block and copy the mesh once.** Compute the layout, assert the block is above `3*FB_BYTES`, copy `mesh20` (9,600 × 20 B), one writeback, log offset/size | todo | the EDRAM arm renders the same non-bg count as the main-RAM arm; the log names the offset | §6 row 0 |
| T1 | **Two arms, one variable.** Add `mesh20_vram` arms that differ only in the pointer passed to `sceGuDrawArray`; control first and last | todo | the arm table shows the two buffers and identical formats/counts | §6 rows 1-3 |
| T2 | **Timing.** 80 samples per arm, serial replay; report GE p50/min/mean and CPU p50 | todo | control-first vs control-last within 1 %; the EDRAM arm's spread reported | §6 rows 1-3 |
| T3 | **Pixels.** Settled frame per arm, hash and max-channel diff against the main-RAM arm | todo | hash equal, diff 0, non-bg 34,052 | §6 rows 1-3 |
| T4 | **Verdict and record.** Faster / neutral / slower with the number; two sessions if the sign is close; the consequence written into 112 and the redesign note | todo | one line in §8 and a pointer from 112 | §8 |

## 5. Budgets

- Control first vs last: within **1 %**; otherwise the block is invalid.
- Samples: 80 per arm after warm-up (114's rate).
- Pixels: **0 diff**, hash equal.
- A neutral result is a valid outcome; do not tune the arm to find a difference.
- Runtime: the bed's arms are ~1.2 ms each; 80 × 4 arms is well under a minute.

## 5b. Profiler plan

The bed is its own instrument: serial replay separates CPU list build from GE execution, and the control pair
proves the session. No Studio pass is needed for this question; if the EDRAM arm wins, the follow-up's
frame-level test is where the profiler's work time and EDRAM contention enter.

## 6. Measurements

| # | Arm | Source | GE p50 µs | GE min | CPU p50 µs | Hash | Non-bg | Diff |
|---|---|---|---|---|---|---|---|---|
| 0 | setup | — | — | — | — | — | — | block above `3*FB_BYTES`, copy once |
| 1 | s8normals_20 | main RAM | | | | | 34,052 | reference |
| 2 | s8normals_20_vram | EDRAM | | | | | | 0 required |
| 3 | control, last | main RAM | | | | | | — |

Report the delta and its sign. A 2-3 % difference with overlapping spreads is "neutral, not separated".

## 7. Exit criteria

- Both arms ran, pixels identical, control held.
- The verdict states faster/neutral/slower with GE p50 and the spread, and whether it held over two sessions.
- 112's §9 and the rl-native design note carry the consequence (RAM-relief vs lever vs dead).
- Docs strict; commit and push.

## 8. Result

Not started. Written 2026-12-13.

## 9. Follow-ups

- **If EDRAM wins:** a frame-level test must follow, because the GE's vertex fetch shares EDRAM bandwidth
  with the framebuffer, the z-buffer and textures. A single-draw win can invert in a full frame; that test
  belongs to the relocation sprint, after the direct-pointer path lands.
- **Index buffers:** 114 measured indexed draws 3.2× slower; relocating indices would move a slow path, not
  make a fast one. Do not add an index arm here.
- **Two sessions:** if the first session's sign is within the spread, repeat before writing a verdict that
  changes 112.

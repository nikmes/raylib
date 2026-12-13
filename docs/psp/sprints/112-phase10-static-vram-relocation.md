# Sprint 112 (P10-S38) — Relocating static geometry and textures into spare VRAM

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S38 |
| Branch / base commit | `master` @ `571307c7a`; driver pspgu `b49` at the experiment, `b50` after the removal |
| Started / closed | 2026-12-06 (written) / 2026-12-13 (closed — **rejected**, default off) |
| Tasks | 7/7 — relocation works, adoption rejected (+51 % work); the path is **removed** after P10-S46 |

## 0. Handover

**What the reference does.** OpenStrike places a whole cooked map's static data in memory the caller owns —
on PSP, the composition's unused VRAM — once, at load, with a bounded fallback:

- `ports/pocket3d/domain/crates/pocket3d-gu/src/world.rs:97` — `World::new_cached(map, storage)`:
  - `pocket3d_bsp::cooked::texture_cache::relocate(&mut map, storage)` copies **complete mip chains** into the
    arena and returns the used bytes and the aligned tail; oversized textures keep their original storage and
    no residency changes happen per frame.
  - the remainder takes **static geometry**: `map.verts` is copied to the 16-byte-aligned tail if it fits
    whole, else left in main RAM — "never replace only part of a buffer".
  - then the **index cache** (`cache.indices`, u16) is copied the same way.
  - **one** `sceKernelDcacheWritebackRange(base, used + geometry)` covers the whole relocation.
- `draw()` then renders the relocated vertices and indices by pointer; `cached_indices` is preferred over the
  main-RAM copy.
- The culling is separate and is not adopted here: PVS + frustum (`pocket3d_bsp::vis`), facing tests per group.

**What we do.** Textures already live in EDRAM: the 512-byte block allocator (`tools/pspgu/egl.c`, 4,096
blocks over 2 MiB) with a **`fixed` class** for framebuffer/depth reservations (`vramAllocRaw(bytes, align,
fixed)`, `pspgu_internal.h:64-70`), a RAM shadow per texture, and residency/eviction driven by the draw. But
**geometry never goes to VRAM**: a baked mesh is `memalign(64)`'d in main RAM (`rlpsp_mesh.c`, `pspGeBake`),
the merged-run slots are main-RAM caller buffers (P10-S28), the 2D batch slots are main RAM (P10-S31), and the
arena is a 512 KiB main-RAM block.

**Review 2026-12-13: the allocator half already exists.** `vramAllocRaw` marks a block `fixed`, `vramFreeRaw`
refuses to free a fixed block, only free spans are handed out, and eviction scans *textures* — so a static run
cannot be taken by the texture path. T1 is therefore a thin wrapper plus tests, not a new allocator design.

**Review 2026-12-13: the cache premise was wrong.** This sprint said to copy "through the cached alias and
write back once (the P10-S33 lesson)". [107](107-phase10-texture-update-vram.md) T1 measured the EDRAM alias as
**write-through at ~35 MB/s** and a writeback of **16 µs**; 015's "cached base" was the 8-row *band buffer*, not
the destination. The relocation copy is uncached-write bound: a 512 KiB move is **~15 ms**, and the writeback is
kept only because it is free. No cached fast path exists to claim.

**Why it matters.** VRAM is 2 MiB and, on a 320×200 scene with a handful of textures, mostly empty: two
framebuffers and a depth buffer are ~816 KiB at 512 stride, leaving ~1.2 MiB. Main RAM is the tight resource
on a 32 MB PSP-1000, where the heap and the user partition fight (P10-S12's ledger). Moving static, never-
rewritten geometry into that idle VRAM frees main RAM and puts the vertex stream on the memory the GE reads
directly — the same reason the reference does it. The cost is known: P10-S33 measured VRAM CPU writes at
~35 MB/s write-through, so a 512 KiB relocation is ~15 ms **once at load**, not per frame.

**Read before acting**, in this order:

1. `tools/pspgu/egl.c` — the block allocator, `pspguVramAlloc/Free`, the fixed reservations (framebuffers,
   depth), and how eviction picks a victim.
2. `tools/pspgu/pspgu_internal.h:300-340` — the allocator contract, `pspguVramFree` ignoring fixed
   reservations, and the residency struct.
3. `src/platforms/rlpsp_mesh.c` — `pspGeBake` (:750-830), the `pspGe` table, and where a keyed mesh is
   released (`UpdateMeshBuffer`, mesh unload).
4. `tools/pspgu/gl_draw.c:1680-1860` — the merged and baked draw entries; what a "pinned" pointer means today.
5. `docs/psp/sprints/088-phase10-submission-models.md` and `098-phase10-merged-copy-removal.md` — the two
   cached-slot mechanisms and the rotation hazard.
6. `/home/psp/ref/openstrike/ports/pocket3d/domain/crates/pocket3d-gu/src/world.rs:95-160`.

**Hard rules.**

- **Relocation is a one-time copy with one writeback.** Never a per-frame copy, never a per-draw writeback. If
  a buffer changes, it stops being a relocation candidate.
- **Whole buffers only.** A mesh either moves entirely or stays; a half-relocated buffer is two code paths and
  a lifetime bug.
- **The GE reads it by pointer; the CPU must not touch it.** A relocated mesh is immutable for its lifetime.
  `UpdateMeshBuffer` must drop the relocation and rebuild (the bake already drops and rebuilds).
- **The allocator is shared with the framebuffers.** A relocation must never evict a framebuffer or the depth
  buffer; `pspguVramFree`'s fixed-reservation rule must be enforced at allocation, not trusted.
- **Bounded with fallback.** If the block does not fit, the mesh stays in main RAM and the log says so; no
  partial placement.
- **The load cost is measured.** A relocation that saves RAM but adds 15 ms to loading is fine; one that adds
  it to a level transition needs its own number.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a status            # free? then lock; up only if the bridge is down
./tools/psp-lane.sh --lane a lock --purpose "P10-S38 VRAM relocation"
./tools/psp-lane.sh --lane a up

./tools/pspgu-build.sh && ./tools/pspgu-build.sh --check
( cd src && make clean >/dev/null && make -j4 >/tmp/raylib-build.log 2>&1 )
# the relocation probe is created in T0; the 3D benchmark is the existing scene
( cd psp-tests/vram_reloc && find . -name '*.o' -delete && make >/tmp/vr.log 2>&1 )   # T0
( cd psp-tests/scene_3d  && find . -name '*.o' -delete && make >/tmp/s3d.log 2>&1 )
```

**Do not touch.** The 2D batcher, the texture *residency policy*, the framebuffer placement, the depth clear,
the submission model. This sprint adds a placement option for immutable geometry and measures it.

**Done means** §8: a static mesh's vertices resident in VRAM, the main-RAM ledger reduced by the same bytes, the
GE fetch measured against a main-RAM control, no eviction of a fixed reservation, and the gates exact.

## 1. Objective

Let a baked, immutable mesh (and, where it fits, a packed index buffer) be relocated once into spare VRAM, so
static world geometry stops consuming main RAM and is fetched from the memory the GE reads natively.

## 2. Scope

- In: an allocator request for an aligned, main-RAM-optional block; relocation at bake time with one writeback;
  a `pinned` flag on the baked-mesh entry that the draw path uses without a copy; unload; a fallback; the fetch
  and RAM measurements; a residency log line.
- Out: moving textures (already in VRAM), a PVS/cluster system, per-frame geometry updates, mip relocation
  (that is 109), and any change to the two-list submission or the arena.

## 3. Preconditions

- Clean worktree at `01e1fe01a`; driver `--check` passes (`b48`, byte hash `c5c3a7ca…`).
- Lane A holds whichever driver is installed; check `psp-lane.sh --lane a status` first, and do not take a
  lane another session holds. Lane A is the 32 MB model whose RAM ledger matters.
- The 3D benchmark's baked meshes are stable between frames (the bake cache key proves it) and `UpdateMeshBuffer`
  drops the bake.
- A VRAM ledger readout exists (`pspguVram*` + `pspguResidencyStats`) and reports used/reserved/coalesced.
- Lane-a console on AC; the 32 MB model is the one whose RAM ledger matters, and lane a is that model.

## 3b. Realignment (2026-12-08)

- **Recorded VRAM facts for this console** (default driver, no floor): boot reservation **1,114,112 B** (three
  272 KiB colour buffers + 272 KiB depth), free **982,528 B**. With `PSPGU_VRAM_FLOOR_KB=700` the probe saw
  free 265,728 B, which is how 109 T4 forced evictions.
- The allocator unit is the **512-byte block** (`PSPGU_VRAM_BLOCKS` = 4,096). A relocated mesh must be one
  contiguous run; the arena floor in §5 is the constraint that keeps textures livable.
- **Coordinate with 109**: its palette + level runs share the same allocator, so 112's "spare VRAM" figure
  must be taken after 109's texture arena is in place, not from the default-driver number.
- The adopted vertex format is the **20-byte s8-normal** one (108); relocation applies to baked meshes only,
  and the model matrix stays `Scale(32768/K) · Translate(centre)`.
- The measurement is a ledger delta plus a work-time A/B; the raw-GU bed (114) is the precedent for isolating
  GE-fetch effects.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline and the probe: VRAM ledger, main-RAM ledger, 3D work, gates; a **generated mesh big enough to measure** | done — `psp-tests/vram_reloc`: unindexed 64×64 grid, 24,576 vertices (491,520 B bake), 8 draws/frame, 60 frames; heap via `mallinfo`, VRAM via `pspguVramFreeBytes` | ledger + gates; the samples' ≤ 11 KB meshes are below the noise | §6 row 0 |
| T1 | Allocator: `pspguVramAllocStatic` wrapper + the three tests | done — `vramAllocRaw(bytes, 512, 1)`; `pspguVramFreeStatic` lifts the fixed flag; a full arena returns `PSPGU_VRAM_INVALID` | full arena refuses, no eviction; churn leaves the run intact | §6 rows 3-4 — `ARENA chunks=24 … fell_back=1` |
| T2 | Bake: relocate with one `memcpy`, log `vram=1/0` and the copy rate; fallback kept | done — 491,520 B in **6.9 ms** (≈71 MB/s), one writeback, `vram=1/0` in the log | rate within the 107 band; fallback logged | §6 row 1 |
| T3 | Draw: the baked path consumes the VRAM pointer with no copy and no writeback | **disproved** — the driver's merge/expansion path reads the vertices per draw, so a VRAM source is read through the uncached alias and no GE fetch happens from it | work time is the evidence; no counter says zero | §6 row 2 |
| T4 | Lifetime: unload, `UpdateMeshBuffer`, 100 relocate/free cycles | done — `CHURN cycles=100 vram_a=425472 vram_b=425472 ok=1` | ledger returns to its start | §6 row 4 |
| T5 | A/B: main RAM vs VRAM on the probe mesh | done — **115.85 vs 175.26 ms** (+51 %); heap −1,278,064 vs −786,528 (the bake's bytes) | one build, one variable | §6 row 2 |
| T6 | Close: record the decision, driver hash, ledger | done — **rejected**; `PSPGU_MESH_VRAM` defaults to 0 (main RAM), the code kept for a future direct-pointer path | decision in §8 | §8 |

### 4.1 Allocator

Most of the mechanism exists. `vramAllocRaw(bytes, align, 1)` already marks a run `fixed`; the map is
initialised with the framebuffer/depth reservations, only free spans are selected, and `vramFreeRaw` refuses a
fixed block. Eviction iterates the texture table, so a static run is invisible to it.

What to add:

- `unsigned int pspguVramAllocStatic(unsigned int bytes)` — `vramAllocRaw(bytes, 512, 1)`, returning
  `PSPGU_VRAM_INVALID` on failure. One line, exported so raylib can declare it `__attribute__((weak))`.
- The tests: (a) a full arena returns `PSPGU_VRAM_INVALID` and **does not evict** anything; (b) freeing a
  static offset logs the refusal; (c) a texture churn after a static allocation leaves its bytes untouched
  (hash the block before and after).

The bridge is the standard one: `rlpsp_mesh.c` declares the symbol weak and falls back to main RAM when it is
absent (an older driver), exactly as `pspguMergeSlot` is handled.

### 4.2 Relocation at bake

After the existing `memalign(64)` bake, request VRAM. If it fits, copy the vertex bytes to the VRAM block with
one `memcpy` (the EDRAM alias is write-through at ~35 MB/s per 107; a writeback is 16 µs and is kept because it
is free), record `verts` as the VRAM address, and free the main-RAM buffer. If it does not fit, keep the
main-RAM buffer and log `vram=0`. The bake cache key must include the placement so a re-bake cannot hand back a
stale VRAM pointer after an unload. Log the measured copy rate once per bake.

### 4.3 Draw

The baked draw hands the packed pointer to `sceGuDrawArray` unchanged (`gl_draw.c`, the client-array path), so
a VRAM-resident buffer is the same contract and the only difference is the address. **No draw-path writeback
touches it**: `pspguWriteback`'s VRAM skip is a list-local rule (`PSPGU_LIST_VERTICES`, addresses ≥
`0x40000000`), not a general one, and the baked path does not call it. T3's verification is therefore "the
draw issues no writeback and no copy for a VRAM-resident mesh" — assert it with a counter, and a regression
shows as a log line rather than a hang.

### 4.4 Lifetime

Unload frees the VRAM block; `UpdateMeshBuffer` drops the bake (it already does for the RAM case) and the next
bake re-relocates; eviction never sees a static block. A test that frees and re-locates 100 times must end with
the ledger where it started.

## 5. Budgets

- Main RAM: **−N bytes** exactly, where N is the relocated mesh size; the ledger is the proof.
- Load cost: **~35 MB/s** measured by 107, so 512 KiB ≈ **15 ms**; log the per-bake rate and the total.
- Frame cost: VRAM-resident vertices must not be slower than main RAM. A regression over 0.5 ms rejects the
  placement for that mesh class.
- VRAM: the relocation must leave the texture arena ≥ 512 KiB or it is not worth taking; the log reports the
  remainder.
- Gates exact; no new sync.

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). Two exact numbers and
one honest timing question.

- **Main RAM delta:** the ledger, before/after, must equal the relocated mesh
  bytes. Record both, plus the VRAM arena remainder from the log (floor 512 KiB).
- **Work time A/B:** plain builds, VRAM-resident vertices against the same mesh
  in main RAM. This is the only claim that needs timing, and it may legitimately
  come out neutral: then §8 says "no slower", not "faster".
- **Load cost:** the one-time relocation is measured once (≤ 20 ms per 512 KiB
  at ~35 MB/s) and logged per bake; it must never appear in a frame.
- **GE structure:** draws, vertices and list words identical — the pointer
  changes, the commands do not. A word-count difference means the draw path
  changed and must be explained.
- **`hotpaths`:** the bake and dcache writeback appear once at load; nothing new
  in the frame loop. Reuse of a relocated buffer is a pointer read, not code.

**Not visible:** whether the GE fetches VRAM faster than main RAM. Infer from
work time and say it is an inference.

**Implementability note.** Baked meshes are `memalign(64)`'d in main RAM
(`rlpsp_mesh.c:781`), and the VRAM block allocator is 4,096 × 512 B
(`pspgu_internal.h:313`) — both cited entry points exist.

## 6. Measurements

| # | Placement | Mesh B | VRAM used | Main RAM | 3D work ms | Load ms | basic_shapes | batch_check |
|---|---|---|---|---|---|---|---|---|
| 0 | main RAM (shipped default) | 491,520 | 0 | −1,278,064 (heap, incl. arrays) | **115.85** | — | 284 | 613 |
| 1 | VRAM | 491,520 | 491,520 | −786,528 (491,536 less = the bake) | **175.26** | 6.9 ms per bake | 284 | 613 |
| 2 | VRAM, full arena | 491,520 requested | 0 used by it | — | — | refused | 284 | 613 |

Gates on the shipped default (`PSPGU_MESH_VRAM=0`): `basic_shapes` 284, `batch_check` 613, showcase
FBHASH `86b1e3c2 / c4b13eb4 / 670d502c`, `scene_3d` capture **0 diff**, work 0.590 ms.

## 7. Exit criteria

- One arm adopted or the measurement recorded; the ledger shows the expected delta and the texture arena keeps
  its floor.
- The full-arena arm refuses with a log line, not an evicted framebuffer.
- 100 relocate/free cycles return the ledger to its start.
- Driver hash recorded; docs strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

**Closed 2026-12-13 on driver `b49` (`0f74fdd4…`) — relocation works, adoption is rejected.**

The mechanism is real and exact:

- a 491,520 B bake relocates in **6.9 ms** (≈71 MB/s, one `memcpy`, one writeback);
- the main-RAM ledger drops by exactly the bake's bytes when resident (−786,528 vs −1,278,064 heap),
  and VRAM shows the same 491,520 B in use;
- **100 unload/rebuild cycles return the ledger to its start** (`vram_a = vram_b = 425,472`);
- with the arena filled to the last 512-byte block, the bake **refuses and falls back** (`vram=0`, no
  eviction, `free_before = free_after = 0`), and nothing else in the arena is disturbed.

**Why it is rejected: the draw path copies.** The baked draw reaches the driver as a client array, and the
merge/expansion path reads those vertices per draw. With the source in VRAM, every draw reads it through the
uncached alias, so the GE never fetches from VRAM and the CPU pays more: **175.26 ms against 115.85 ms**
(+51 %) for 8 draws of 65,536 triangles. The premise this sprint was written on — "the GE reads it by
pointer, the CPU must not touch it" — is not true of the current submission model.

`PSPGU_MESH_VRAM` defaulted to **0** at first; after
[121](121-phase10-vertex-source-bed.md) measured the GE fetching the same buffer **13 % slower from EDRAM**
(1,403 vs 1,240 µs), the allocator, the bake path, the raylib bridge and the probe were **deleted**. The bed
keeps the two arms as the re-runnable evidence.

**Gates on the shipped default:** 284 / 613 / hashes / `scene_3d` 0 diff / work 0.590 ms.

## 9. Follow-ups

- **Closed by measurement, not by the redesign.** The submission-path blocker was real for the +51 %, but
  121 showed the underlying fetch is 13 % slower from EDRAM even with no driver in the way, so a
  direct-pointer draw cannot make placement a win. The path is removed; only an application-level RAM trade
  would justify bringing it back, and that starts by re-running the bed.
- If VRAM-resident vertices win later, the merged path (P10-S28's two slots) is the next candidate; it is
  written per frame, so it is *not* static and would need rotation across three VRAM slots.
- Index buffers are the cheapest follow-up (2 B per index, read-only) if the vertex arm lands.
- A PVS/cluster system is the reference's other half and is deliberately out of scope; it is a phase 11+
  question.

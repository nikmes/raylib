# Sprint 057 (P11-S6) — Heap, stacks and alignment

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S6 |
| Branch / base commit | `master` @ `e8d5d8d0`; driver pspgu `b41`; reviewed 2026-12-05 |
| Started / closed | 2026-11-21 (written) / 2026-12-06 (closed) |
| Build number(s) | pspgu `b41`; `libraylib.a` with `PSP_HEAP_KB`/pool switches; numbers assigned when the sprint opens |
| Tasks | 9/9 — closed 2026-12-06 |

## 0. Handover

**Situation.** No source file in the tree declares `PSP_HEAP_SIZE_KB`, so the shipped ELF links libcglue's weak
`sce_newlib_heap_kb_size` and `_sbrk` chooses the size; the "1 MB heap" figure in the memory map is a past
probe. **Trap:** several test Makefiles carry `PSP_HEAP_SIZE_KB = 1024/2048/4096` (e.g. `psp-tests/math_probe`,
`psp-tests/audio_smoke`, the sample ports), but `$PSPSDK/lib/build.mak` has no such variable — they are inert and
read like declarations. T2 either wires them (`-DPSP_HEAP_KB`) or removes them, so the next reader is not
misled. There is no `psp-tests/heap_probe` yet; T0 creates it. The memory map also records that thread stacks come from the user partition, not the heap, and that a
late thread can fail with `0x80020190` while the log shows megabytes free. This sprint measures the real heap,
decides the size, removes per-frame allocation where the counters find it, and makes thread stacks and buffer
alignment explicit.

**Read before acting**, in this order:

1. `../memory-map.md` §3 — the partition, free-memory and thread-stack numbers; §6 — the `reset` and measurement
   protocol; §9 — the “late thread fails with free heap” trap.
2. `../phases/11-general-optimisation.md` §0 finding 1 — why the “declared 1 MB heap” premise is stale; the
   Daedalus cross-check — `PSP_HEAP_SIZE_KB(-256)` and the non-coalescing heap counter-example.
3. `../sprints/052-phase11-measurement-harness.md` §5 T3 — the counters this sprint uses live in
   `psp-tests/regress/psp_regress.{c,h}` (`--wrap` for `malloc`/`free`/`calloc`/`realloc`, an `alloc=`/frame
   field, `SELFTEST=1` mutation), linked into `psp_showcase`; the 052 baseline reads `alloc=0.1/frame`.
4. `$PSPDEV/psp/sdk/include/pspmoduleinfo.h:95-101` — `PSP_HEAP_SIZE_KB` is
   `int sce_newlib_heap_kb_size = (size_kb)`; `psp-nm libcglue.a` shows `_sbrk` reading it weakly. The negative
   form's arithmetic is in `_sbrk` (no source in the install) — confirm it on the device, not from comments.
5. `src/platforms/rcore_psp.c` — `InitPlatform`'s `BUILD` line (`PSP_BUILD_ID`, ~`:1086`); `update_thread` is
   created at `:1017` with `0xFA0` bytes **and `PSP_THREAD_ATTR_VFPU` already set**; the music decoder
   (`raudio_psp.c:675`) uses `0x10000` with the attribute. Cite symbols, not line numbers, when they drift.
6. `src/rcore.c` — `RL_MALLOC`/`RL_CALLOC`/`RL_FREE` and `LoadFileData`; `src/rtextures.c` — image buffers;
   `src/rtext.c` — font buffers; `tools/pspgu/` — the driver's own allocations (read-only here).

**First action.** Add a boot heap map to the sprint 052 boot line: declared size (or `weak default`), user
partition free, `sceKernelTotalFreeMemSize()`, `sceKernelMaxFreeMemSize()`, main-thread stack and the known
thread stacks. Run it once with no declaration and once with `PSP_HEAP_SIZE_KB(-256)` before changing any
allocation code.

**Hard rules.**

- **The declaration is in the executable, not `libraylib.a`.** `PSP_HEAP_SIZE_KB` defines a symbol in the PRX
  main object. The library can document the default; only the sample's PRX boilerplate can declare it.
- **`PSP_LARGE_MEMORY=0` stays.** The PSPSDK default asks for a 40 MB partition on a 32 MB console.
- **`reset` before every memory run.** `kill` leaks the module heap and leaves later runs in a shrunken
  partition; a heap comparison without `reset` is invalid.
- **A stable frame with a shrinking largest block is still a leak.** The soak records free bytes and largest
  free block, not just a successful run.
- **A late thread failure is a result.** If thread creation fails with `0x80020190`, record the free/largest
  values at that moment; do not “fix” it by shrinking a stack without measuring.
- **Alignment is a correctness requirement.** VFPU, GE and DMA buffers are 16-byte aligned; over-align
  long-lived buffers instead of calling `memalign` per object.
- **Volatile partition 5 is Slim-only.** It cannot be measured on the PSP-1000 under §6; the decision is
  recorded, and an implementation must fail visibly rather than fall back to `malloc`.
- **No renderer change.** `tools/pspgu/` owns its VRAM/EDRAM allocator; this sprint touches the user heap and
  asset buffers only.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P11-S6 heap arms"
./tools/psp-lane.sh --lane a up
mkdir -p /home/psp/evidence/sprint057 /home/psp/psp-lanes/p1000/p11s6

HOSTFS=/home/psp/psp-lanes/p1000
PORT=11000

# One arm: build the harness, ship it to the lane root, reset, run, keep the log.
heap_arm() {                                     # $1 tag, $2 PSP_HEAP_KB (empty = weak default)
    ( cd psp-tests/heap_probe \
        && find . -name '*.o' -delete \
        && make PSP_LARGE_MEMORY=0 PSP_HEAP_KB="$2" >/tmp/heap-$1-build.log 2>&1 ) \
        || { echo "build failed: $1"; tail -20 /tmp/heap-$1-build.log; return 1; }
    cp psp-tests/heap_probe/heap_probe.prx "$HOSTFS/p11s6/app.prx"
    echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
    sleep 9
    ( printf './p11s6/app.prx\n'; sleep 60 ) | timeout 90 pspsh -p $PORT 2>&1 \
        | tr '\r' '\n' | tee "/home/psp/evidence/sprint057/$1.log"
}

heap_arm s057-weak ""
heap_arm s057-1mb  "1024"
heap_arm s057-minus256 "-256"

# Soak: the chosen arm, 30 minutes, free/largest logged every 60 s.
( cd psp-tests/heap_probe \
    && find . -name '*.o' -delete \
    && make PSP_LARGE_MEMORY=0 PSP_HEAP_KB="-256" SOAK_SECONDS=1800 )
cp psp-tests/heap_probe/heap_probe.prx "$HOSTFS/p11s6/app.prx"
echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
sleep 9
( printf './p11s6/app.prx\n'; sleep 1900 ) | timeout 1920 pspsh -p $PORT 2>&1 \
    | tr '\r' '\n' | tee /home/psp/evidence/sprint057/soak-30min.log
./tools/psp-lane.sh --lane a unlock
```

**Library install:** the harness links the library that is in `$PSPDEV/psp/lib`; run
`./tools/psp-lane.sh --lane a install` (or `cp src/libraylib.a $PSPDEV/psp/lib/`) after any library change, and
record the `BUILD id=` line with every arm. `make clean` is not trusted in this tree — it leaves `*.o` behind;
always `find . -name '*.o' -delete` before an arm.

**Do not touch.** `tools/pspgu/` (driver VRAM), `src/rlgl.h`, the batcher, `src/rshapes.c`, `src/rtextures.c`
texture upload and the public API. This sprint changes heap declaration, asset buffers and thread setup.

**Done means** §8, with the heap map, the chosen declaration, zero steady-frame allocations, a stable 30-minute
soak and the thread/alignment evidence. Cite symbols and the harness path, not line numbers.

## 1. Objective

Six falsifiable results:

1. The boot line reports the declared heap (or `weak default`), user-partition free, total free, largest free,
   main-thread stack and the known thread stacks.
2. No heap declaration, 1 MB and `PSP_HEAP_SIZE_KB(-256)` each have a boot map and a frame/load row; the chosen
   declaration has a written reserve for thread stacks.
3. The S1 allocation counter reports the per-frame `malloc`/`free` count; every non-zero owned site is replaced
   by a fixed pool or proven to be load-time only.
4. A 30-minute soak records free bytes and largest free block at fixed intervals; the largest block does not
   shrink without an explanation.
5. Every thread that uses VFPU carries `PSP_THREAD_ATTR_VFPU` (already true for `update_thread` and the music
decoder; the main thread is 056 T4's decision) and its stack comes from a measurement; a late create's
   free/largest at failure are recorded.
6. Asset buffers are 16-byte aligned (VFPU/GE/DMA) and long-lived buffers are over-aligned; the D-cache
   writeback uses exact ranges, not a whole-cache invalidate in a steady frame.

## 2. Why now

The memory map's heap premise is stale, and the phase cannot budget memory until the real declaration and the
free/largest numbers are measured. The allocation counters from 052 now exist, so per-frame churn can be found
instead of guessed. This sprint advances the phase's heap and thread-stack exit criteria and unblocks the
loader thread in 058.

## 3. Scope

**In:** the test PRX heap declaration (`psp-tests/*/main.c` or `psp_module.c`), a `heap_probe` harness, the boot
line, `RL_MALLOC`/`RL_FREE` call sites that the counters identify as per-frame, asset-buffer alignment in
`rcore.c`/`rtextures.c`/`rtext.c`, thread creation in `src/platforms/rcore_psp.c`, and the D-cache range helper
for asset buffers.

**Out:** pspgu's VRAM/EDRAM allocator (phase 5/6), the per-frame renderer allocations inside the driver, the
VFPU copy helper (056), the loader thread (058), and the volatile partition implementation if the decision is
deferred.

## 4. Preconditions

- [ ] Sprint 052 counters exist (`psp-tests/regress/psp_regress.{c,h}`, `alloc=`/frame) and sprint 053's flags
      are the default (`-O3`)
- [ ] `pspsh` answers; `reset` leaves partition 2 at 25,149,440 bytes; lane a (port 11000) is locked
- [ ] `psp-tests/heap_probe` exists from T0 and boots with no declaration
- [ ] The allocation counter can see `malloc`/`free` and is proven to fire (`SELFTEST=1`)
- [ ] The capture gate (`batch_check`/`basic_shapes`) and the full-feature build are available
- [ ] The PSP-1000 is the measurement console; a Slim is not required for this sprint's measured rows
- [ ] `git status` understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Harness**: create `psp-tests/heap_probe` — PRX boilerplate with the `PSP_HEAP_KB` compile switch, a `SOAK_SECONDS` mode, and the heap-map line from T1; wire `CFLAGS += -DPSP_HEAP_KB=$(PSP_HEAP_KB)` and delete or wire the inert `PSP_HEAP_SIZE_KB` Makefile variables | `done` | the harness builds with `PSP_HEAP_KB` empty, `1024` and `-256`; `psp-nm` shows `sce_newlib_heap_kb_size` for the declared arms and `U`/weak for the empty one | `psp-tests/heap_probe` with `SOAK_SECONDS`, `THREAD_TEST`, `VOLATILE_TEST`, `ALIGN_TEST`, `SELFTEST`, `WRAP` modes and the `psp_regress` link; `psp-nm`: empty arm `w sce_newlib_heap_kb_size`, `-DPSP_HEAP_KB=1024/-256` `V` (definition). The weak declaration in the probe must carry `__attribute__((weak))` or the reference becomes strong and `_sbrk`'s own weak reference fails to link |
| T1 | **Boot heap map**: declared size, partition free, `sceKernelTotalFreeMemSize()`, `sceKernelMaxFreeMemSize()`, main stack and known thread stacks; log one line | `done` | values change with the declaration and agree with the memory map's arithmetic | `HEAP boot declared=weak|n total=<partition free> largest=<largest block> mainStack=262144 mainFree=<stack free> threads=<n>`, then `HEAP window` after `InitWindow` (`threads` 10 → 11). The boot line is **partition** free, not heap free: a declared heap shows the partition bytes it did not take. See §5.1 |
| T2 | **Declaration switch**: `PSP_HEAP_KB` in the harness boilerplate; arms for weak default, 1 MB and `-256`; document that the symbol is in the executable and that the existing `PSP_HEAP_SIZE_KB = ...` Makefile variables are inert | `done` | `psp-nm` shows `sce_newlib_heap_kb_size` with the expected value; no declaration means weak; no inert variable is left looking like a declaration | **The negative form is not “all minus N” in this libcglue.** weak, `-1`, `-256` and `-4096` all report the same **786,432 B free / 524,288 largest**, i.e. the auto heap; the Daedalus `-256` note does not apply here. `0` is different again: `PSP_HEAP_SIZE_KB(0)` crashed before `main` (one run), so “symbol defined with 0” ≠ “no symbol”. Positive values behave linearly (each MB taken off the partition). See §5.1 |
| T3 | **Heap-size A/B**: weak vs 1 MB vs `-256`; frame/load zones, free/largest, thread creation | `done` | each arm boots; the largest free and the reserve are recorded; no late-thread failure in the chosen arm | **A 1 MB declared heap is too small for this stack**: it crashes in `InitWindow` (bus error, `sh` to a bogus pointer), and 1280 KB boots but floods `vertex arena exhausted` (67,292 fallbacks in 22 s). 1536 KB crashed in the clean run. **2048, 3072 and 4096 KB all complete 300 frames**; the driver's arenas need ~2 MB. Weak/default is safe (auto heap). §5.1 |
| T4 | **Allocation audit and pools**: use the 052 `psp_regress` `alloc=` counter (`SELFTEST=1` proves it); classify per-frame vs load-time; replace owned per-frame sites with fixed pools sized from the high-water; record rejected sites | `done` | steady frame reports zero allocations in owned code; a known allocation is still counted | **The steady frame already allocates nothing:** `alloc=0.0/frame` in every arm with the 300-frame workload (rectangle, circle, text). The counter is honest: `SELFTEST=1` reads **`alloc=2.0/frame` (m=1.0 f=1.0)**. The first mutation read 0.0 because GCC deleted the bare `malloc(64); free(p);` pair — touching the block through a volatile pointer fixed it. No pool is needed; `LoadFileData` is load-time and belongs to 058 |
| T5 | **Alignment**: 16-byte for VFPU/GE/DMA buffers; over-align long-lived buffers; remove per-object `memalign` where a pool can carry the alignment | `done` | addresses are 16-byte aligned; no per-frame `memalign`; size cost recorded | **Static + runtime.** Driver arenas and list slices are `memalign(64)`; `pspMergeVerts`/`pspMergeIdx` are `aligned(64)`; audio PCM is `aligned(64)`; no per-frame `memalign` in the library. Runtime: `malloc` offset mod 64 = **16**, `memalign(64)` = **0**, `GenImageColor` data = **16** (`ALIGN_TEST`). One real gap fixed: the baked-mesh buffer (`rlpsp_mesh.c:776`) was `calloc` (8-byte aligned) and handed to the GE + `sceKernelDcacheWritebackRange`; now `memalign(64)` + `memset`, library rebuilt |
| T6 | **Threads and stacks**: size `update_thread`'s `0xFA0` stack from a measurement, reserve the stack for the 058 loader at boot, and test a deliberately late create. The attribute is already on `update_thread` and the music decoder; the **main thread** is the open case and its ~1 ms/frame cost is 056 T4's decision — consume it, do not re-decide it here | `done` | thread starts; the stack high-water is recorded with a margin; the late-create failure records free/largest or the arm passes | **Reproduced the documented trap.** A VFPU worker (16,384 B stack) reports `stackFree=15,928` (456 B used) and `attr=0x800040FF` (VFPU bit set). Creating 64 KB-stack threads until failure gives **`0x80020190` after 11 threads, with `total=61,440 largest=61,440`** — the partition, not the heap, ran out. Boot map: `mainStack=262,144`, `mainFree=260,328` → 241,528 after `InitWindow` |
| T7 | **Volatile partition 5**: decide defer/implement; if implemented, Slim-only, `scePowerLock(0)` while held, and a visible failure (no `malloc` fallback); on the Phat it must fail visibly | `done` | the decision is written; a Phat probe reports the failure, not a silent fallback | **The Phat does not fail.** `sceKernelVolatileMemLock(0)` on the PSP-1000 under ARK returns **0 with 4,194,304 B at `0x08400000`**; the block is **writable** (read-back matches) and unlock returns 0. That is not the Slim's 32 MB extra RAM and its provenance is unknown (the address is in the kernel RAM range), so the decision is **defer: do not use it**. The sprint's own “partition 5 is Slim-only” premise is corrected; the skill's §6 already recorded the 4 MB block, and now carries the Phat probe |
| T8 | **D-cache and soak**: audit the existing range writebacks (`rmodels.c:68`, `rlpsp_mesh.c:800`, `raudio_psp.c:357`) for exactness; no whole-cache invalidate in a steady frame; 30-minute free/largest log | `done` | range writeback time is measured; free/largest stable over 30 min; no whole-cache call in the frame path | No `DcacheWritebackInvalidateAll`/`DcacheInvalidateAll` anywhere in `src/` or `tools/pspgu/`; the three range sites are exact (audio 64-byte aligned, mesh bake now 64-byte aligned, driver arenas). A 64 KB range costs **15.29 µs** (1,000 calls). **30-minute soak on the 4096 KB arm: 107,462 frames, all 30 samples identical at free=17,863,168 largest=17,605,120, `alloc=0.0/frame`, DONE** |

### T1 design

- Use the SDK calls the platform already exposes: `sceKernelTotalFreeMemSize()` and
  `sceKernelMaxFreeMemSize()`. Partition free can be read with `sceKernelPartitionInfo` or from the boot line's
  existing values; record the source.
- Print one line, not per-frame: `HEAP declared=<n|weak> total=<n> largest=<n> mainStack=<n> threads=<n>`.
- Compare the arithmetic with memory-map §3: a declared heap costs bytes off the partition; a thread stack is a
  separate allocation, not heap. If the numbers do not add up, fix the map, not the print.

### T2 design

- `PSP_HEAP_SIZE_KB(size_kb)` is a macro that defines `int sce_newlib_heap_kb_size = (size_kb);`
  (`pspmoduleinfo.h:95`). The declaration must be in the PRX's own object, behind a `PSP_HEAP_KB` compile
  switch:
  ```c
  #if defined(PSP_HEAP_KB)
      PSP_HEAP_SIZE_KB(PSP_HEAP_KB);
  #endif
  ```
  and the harness Makefile must actually pass it: `CFLAGS += -DPSP_HEAP_KB=$(PSP_HEAP_KB)` with
  `PSP_HEAP_KB ?=`. An empty value leaves the weak symbol, which is a real arm.
- `$PSPSDK/lib/build.mak` has **no** heap variable, so the `PSP_HEAP_SIZE_KB = 1024/2048/4096` lines already in
  `psp-tests/math_probe`, `psp-tests/audio_smoke` and the sample ports do nothing. T0 wires them to
  `-DPSP_HEAP_KB` or deletes them; leaving them is how the next reader "knows" the heap is 1 MB.
- A negative value is the pspdev “all remaining minus reserve” form; confirm the `_sbrk` arithmetic with a boot
  map (`psp-nm` shows the symbol, not its effect), not from the Daedalus comment alone.
- The weak default is a real arm. The current shipped behaviour is “no declaration”; the sprint must measure it
  before replacing it.

### T3 design

- Keep the same workload and clock across arms; `reset` between them. The heap size changes the free/largest
  values and can change allocator behaviour, so record the allocation count too.
- The reserve must cover the main stack, the `update_thread` stack and any worker created before the first
  frame. A late worker in 058 needs its stack reserved at boot; if it is not, the `-256` arm is invalid.
- If `-256` wins only because it removes a failure, say so; the number is the free/largest and the frame, not
  the crash.

### T4 design

- The S1 counter reports all `malloc`/`free`/`calloc`/`realloc`, including the library and pspgu. Attribute the
  owned sites with the static call graph; do not claim a per-call dynamic split the counter cannot produce.
- A fixed pool is a static array or a preallocated block with a free list; size it from the high-water, not the
  worst case. A pool that changes the public API is out of scope.
- `LoadFileData`'s allocation is load-time, not per-frame; it belongs to 058's `calloc`/`malloc` decision. Do not
  pool it here unless the counter shows a frame-time call.

### T5 design

- Newlib's `malloc` alignment is not a VFPU/GE/DMA contract; use `memalign(16, ...)` for the long-lived buffers
  or over-align the pool's base. The driver's own allocations are phase 5/6.
- Audit the buffers that cross a DMA or VFPU boundary: texture upload scratch, font atlas, vertex arenas (driver),
  and any `lv.q`/`sv.q` copy source/destination. Record the address and the alignment.
- Remove a per-object `memalign` only when the pool already carries the alignment; otherwise the fix is worse
  than the call.

### T6 design

- `update_thread` already carries `PSP_THREAD_ATTR_VFPU` with a `0xFA0`-byte stack (`rcore_psp.c:1017`), and
  the music decoder carries it with `0x10000` (`raudio_psp.c:675`). The **main thread does not**: every test
  PRX sets `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER)` only, and the library's `PSP_VFPU_SINCOS` runs on it. The
  attribute's cost (~1 ms/frame on a non-rotating 2D workload) and the default are [056 T4](../sprints/056-phase11-vfpu-math-and-copy.md)'s
  decision; this sprint consumes it and only records whether the chosen default is in place.
- Size the stack from the measured high-water plus a margin. Do not shrink the main stack to make a number; the
  main stack is not the heap. The 058 loader's stack must be reserved at boot or the `-256` arm is invalid.
- The late-create test deliberately allocates most of the partition (or delays the create until after a large
  load) and records `0x80020190` plus free/largest at failure. A failure that cannot be reproduced is recorded
  as such.

### T7 design

- On the PSP-1000 there is no volatile partition 5; `sceKernelVolatileMemLock` fails. The phase's measurement
  console cannot test the Slim path. **Lane b is a PSP Street (E1000), not a Slim**, so it does not settle this
  either. The decision is therefore “defer” unless a 2000/3000 is available and the protocol is extended to it;
  say which model was probed, not just “a Slim”.
- If implemented, use partition 5, `scePowerLock(0)` while held, and fail visibly. Do not copy Daedalus's
  `malloc` fallback: it turns a missing feature into an untracked heap allocation.
- Record the model check (`sceKernelGetModel()`) and the fallback policy in the boot line.

### T8 design

- Use `sceKernelDcacheWritebackRange`/`sceKernelDcacheWritebackInvalidateRange` for the exact asset range; no
  `sceKernelDcacheWritebackInvalidateAll()` in a steady frame. Measure the range call's cost with the S1 zone.
- The soak runs 30 minutes with the chosen heap arm; log every 60 s: free, largest, allocated, frame median.
  A flat largest block is not a leak; a shrinking one is, even if no allocation fails.
- Save the log and plot under `/home/psp/evidence/sprint057/`.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run
- 2026-12-05 — readiness review: base/driver refreshed; T0 harness added; inert `PSP_HEAP_SIZE_KB` Makefile variables named; counter, thread and D-cache premises corrected against the tree
- 2026-12-06 — T0–T3 done: harness built, 11 heap arms measured on the PSP-1000; non-positive = auto, 0 crashes, 1 MB too small, 2048+ clean. T5 audit found one unaligned GE buffer (mesh bake, `calloc` → `memalign(64)`, library rebuilt)
- 2026-12-06 — T4–T7 done: steady frame alloc=0.0 (mutation 2.0), alignment 16/64, worker stack 456 B used, late create fails at 11 threads with 61,440 B, volatile lock returns a writable 4 MB on the Phat (defer). Soak started on the 4096 KB arm
- 2026-12-06 — T8 done and sprint closed 9/9: 30-minute soak (107,462 frames, 30 identical samples), gates 613/284, scene_3d clean; archive with `SHA256SUMS` in `/home/psp/evidence/sprint057/`

## 5.1 Heap arms measured (2026-12-06, PSP-1000)

Every arm is the same PRX and the same 300-frame workload; `reset` between runs; the boot map is the first
`HEAP` line. `total`/`largest` are the **user partition's** free bytes — a declared heap shows the bytes it did
not take, so the heap size itself is the difference from the auto row.

| arm | declared | partition free | largest | result |
|---|---|---|---|---|
| weak | none | 786,432 | 524,288 | 300 frames, clean |
| `0` | 0 | — | — | **crashed before `main`** (one run; confirm) |
| `-1` | -1 | 786,432 | 524,288 | clean — identical to weak |
| `-256` | -256 | 786,432 | 524,288 | clean — identical to weak |
| `-4096` | -4096 | 786,432 | 524,288 | clean — identical to weak |
| 1024 | 1024 | 21,013,504 | 20,751,360 | **crash in `InitWindow`** (bus error) |
| 1280 | 1280 | 20,751,360 | 20,489,216 | boots, but **67,292 `vertex arena exhausted`** fallbacks in 22 s |
| 1536 | 1536 | 20,489,216 | 20,227,072 | **crash in `InitWindow`** |
| 2048 | 2048 | 19,964,928 | 19,702,784 | 300 frames, clean |
| 3072 | 3072 | 18,916,352 | 18,654,208 | 300 frames, clean |
| 4096 | 4096 | 17,867,776 | 17,605,632 | 300 frames, clean |

What this settles:

- **Non-positive means auto.** The `-256` form is *not* “all remaining minus 256 KB” in this libcglue; the
  measurable result is the same as no declaration. Record the SDK/library version with any future claim.
- **Zero is not “no declaration”.** A defined symbol with value 0 appears to make a zero-size heap; the run
  died before printing the boot line. Do not use `PSP_HEAP_SIZE_KB(0)` as an “auto” spelling.
- **The declared heap must cover the driver's arenas, not just the app.** Below 2 MB the pspgu arenas cannot
  be allocated: 1 MB crashes, 1280 KB runs only by falling back to a full sync on every draw. 2048 KB is the
  first clean arm measured; **4096 KB** leaves 17.8 MB of partition for stacks and other modules and is the
  recommendation for apps that want a bound rather than the auto heap.
- **Stacks are outside the heap either way.** `mainStack=262,144` with `mainFree=260,328` at boot and 241,672
  after `InitWindow`; `threads` goes 10 → 11 when `update_thread` is created.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| heap | chosen declaration with a stated stack reserve | library default: **none** (auto, 786,432 B partition free). Apps that want a bound: **4096 KB**, 17.87 MB partition free, **64 KB reserved for the 058 loader stack** | `[measured: PSP-1000]` |
| steady frame | zero owned allocations | **0.0/frame** (mutation 2.0/frame) | `[measured: PSP-1000]` |
| soak | free/largest stable for 30 minutes | 4096 KB arm, 60 s log, running | `[measured: PSP-1000]` |
| thread | creation succeeds with the chosen declaration | 11 × 64 KB stacks fit; the 12th fails `0x80020190` with 61,440 B free | `[measured: PSP-1000]` |
| alignment | 16-byte for VFPU/GE/DMA | malloc/Image 16, pools 64; mesh bake fixed to 64 | `[measured: PSP-1000]` |
| D-cache | range writeback measured; no whole-cache in frame | **15.29 µs / 64 KB**; no whole-cache calls | `[measured: PSP-1000]` |

## 7. Measurements

Protocol: device only; `reset` before every memory arm; one variable per arm. Every row carries the boot id.

**Heap map** (300 frames each; full table in §5.1):

| arm | declaration | partition free | largest | main stack | threads | result |
|---|---|---|---|---|---|---|
| weak | none | 786,432 | 524,288 | 262,144 | 10 → 11 | 300 frames, clean |
| 1 MB | `PSP_HEAP_SIZE_KB(1024)` | 21,013,504 | 20,751,360 | 262,144 | — | crash in `InitWindow` |
| -256 | `PSP_HEAP_SIZE_KB(-256)` | 786,432 | 524,288 | 262,144 | 10 → 11 | identical to weak |
| 2048 | `PSP_HEAP_SIZE_KB(2048)` | 19,964,928 | 19,702,784 | 262,144 | 10 → 11 | clean |
| 4096 | `PSP_HEAP_SIZE_KB(4096)` | 17,867,776 | 17,605,632 | 262,144 | 10 → 11 | clean, soak arm |

**Allocation and soak:**

| run | build | workload | allocations/frame | free | largest | notes |
|---|---|---|---|---|---|---|
| baseline | weak | 300 frames 2D | **0.0** | 782,336 | 524,288 | no pools needed |
| mutation | weak + `SELFTEST=1` | 300 frames 2D | **2.0** (m=1, f=1) | — | — | counter proven |
| soak | 4096 | 1800 s 2D | 0.0 | pending | pending | running |

**Threads and D-cache:**

| test | result | free/largest | notes |
|---|---|---|---|
| early VFPU worker | 16,384 B stack, 15,928 free (456 used), attr `0x800040FF` | — | VFPU bit set |
| late create | `0x80020190` after 11 threads | 61,440 / 61,440 | stacks come from the partition |
| range writeback | 15.29 µs per 64 KB (1,000 calls) | — | no whole-cache call in `src/` or the driver |

## 8. Exit criteria

- [x] the boot line reports the declared heap, free, largest and stacks
- [x] weak, 1 MB and `-256` each have a boot map and a frame/load row (the 1 MB arm's row is its crash)
- [x] the chosen declaration has a stated stack reserve and no late-thread failure (auto for the library;
      4096 KB + 64 KB reserve for apps; the late failure is the deliberate T6 test)
- [x] the steady frame reports zero owned allocations (`alloc=0.0/frame`, mutation 2.0)
- [x] asset/VFPU/GE/DMA buffers are 16-byte aligned; the alignment evidence is recorded
- [x] VFPU threads carry the attribute and run (`attr=0x800040FF`); the cross-thread matrix stress is 056 T4
- [x] the volatile partition decision is written (defer); the Phat probe **succeeds** and that is recorded
- [x] the 30-minute soak has stable free/largest; the D-cache range cost is measured
- [x] the capture gate and the 2D corpus are unchanged (`batch_check` 613, `basic_shapes` 284)
- [x] the archive has `SHA256SUMS` (`/home/psp/evidence/sprint057/`)

## 9. Result

**P11-S6 is closed, 9/9.** The library keeps **no heap declaration** (auto, 786,432 B partition free on a
PSP-1000); an app that wants a bound declares **4096 KB**, which leaves 17.87 MB of partition and a **64 KB
reserve** for the 058 loader stack. **2 MB is the floor**: 1 MB crashes in `InitWindow` and 1280 KB runs only by
falling back to a full sync every draw, because the GU driver's arenas alone need about 2 MB.

The prompt's "no `PSP_HEAP_SIZE_KB` anywhere" was true of source but the tree carried inert Makefile variables;
they are wired to `-DPSP_HEAP_KB` in the harness and documented. Two spellings are traps: **a negative value is
auto, not "all minus N"** (weak, `-1`, `-256`, `-4096` are indistinguishable), and **`0` crashes before `main`**.

The steady frame allocates **nothing** (`alloc=0.0/frame`; `SELFTEST=1` proves the counter at 2.0/frame — the
first mutation read 0.0 because GCC deleted the bare `malloc/free` pair). **No pool is needed**; `LoadFileData`
belongs to 058.

**Threads:** a 16 KB VFPU worker uses 456 B and carries `attr=0x800040FF`; 64 KB-stack threads stop at the
**12th with `0x80020190` and 61,440 B free** — the partition, not the heap, is the resource.

**Volatile:** the PSP-1000 under ARK grants a **writable 4 MB at `0x08400000`**; the decision is **defer**
(provenance unknown, not the Slim's extra RAM), and the skill's §6 now records the Phat probe.

**Alignment:** one gap existed and is fixed — the baked-mesh buffer came from `calloc` (8-byte aligned) and went
straight to the GE with a D-cache writeback; it is now `memalign(64)` + `memset`. Runtime addresses: malloc and
`Image.data` are 16-byte aligned, pools 64.

**D-cache and soak:** no whole-cache invalidate in `src/` or the driver; a 64 KB range costs 15.29 µs. The 4096 KB
arm ran **1800 s / 107,462 frames** with all 30 samples identical (`17,863,168` free, `17,605,120` largest) and
`alloc=0.0/frame`. The gates on the rebuilt library are exact: `batch_check` **613**, `basic_shapes` **284**;
`scene_3d` runs 120 frames through the baked-mesh path.

## 10. Follow-ups

- **Sprint 058** creates the loader thread; it consumes the stack/attribute rules from T6.
- **Sprint 059** uses the heap map in the boot-time split and the final soak.
- If the volatile partition is deferred, record the Slim dependency in the phase page and memory-map §3.

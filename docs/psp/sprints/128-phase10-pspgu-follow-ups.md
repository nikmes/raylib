# Sprint 128 (P10-S53) — PSPGU follow-ups: optional levers

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S53 |
| Branch / base commit | `master` @ `4873ba6b0` (source unchanged since `ee72a3cab`); driver pspgu `b57` baseline → `b59` final |
| Started / closed | 2026-12-14 (written, reviewed) / 2026-12-14 |
| Build number(s) | driver `b58` (zero-copy queue merge), `b59` (queue default + native blend modes, content hash `c2485ef9f01eccbb2c7f13eb48a71e9916b307820670764c233b948513f0e957`); library default native `-O3` |
| Tasks | 6/6 done |

## 0. Handover

**Situation.** The native PSPGU backend is the default (`RLPSP_NATIVE=1`, `NATIVE=1`) and finalized on
driver `b57` (`PSPGU_QUEUE=0`, `PSPGU_VFPU=1`, content hash
`3a229b0362d500cdee2041cf1ef5556f775b202368a9509ba959665da60fedd8`). All parity gates pass byte-for-byte
and the instanced 3D showcase holds the panel refresh at ~1500 cubes; 2D bunnymark runs 7,000 sprites
at ~59.7 fps. Five optional levers were deliberately left opt-in or unexplored; this sprint measures each
one and keeps only those that are exact and pay for themselves.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §8 and the `P10-S52` update — the recorded defaults and evidence.
2. [Sprint 127](127-phase10-thin-instanced-path.md) §6i–§6m — ceiling numbers, the queue prototype,
   the queue default decision, and the PSPForge 2D review. §6k is the exact queue-copy problem;
   §6l is the 2D review and the 7.112 ms pinned-bulk reference.
3. Source, in this order:
   - `tools/pspgu/egl.c:587-790` (`pspguBeginFrame`/`pspguEndFrame`, two-list rotation, queue
     enqueue) and `:874-960` (`pspguArenaAlloc`, `pspguArenaRoom`, `pspguArenaReset`);
   - `tools/pspgu/gl_draw.c:1937-2100` (`pspguMergeSlot`, `pspguDrawSpritesPinned`,
     `pspguDrawMergedArraysPinned*`, the `PSPGU_QUEUE` arena copy);
   - `tools/pspgu/pspgu_internal.h:160-220,418-430` (arena/queue defaults, merge flags);
   - `src/platforms/rlpsp_mesh.c:701-1160` (merge slots, `pspMergeBuild`, `rlpspMergeFlush`);
   - `src/platforms/rlpsp_2d.c` and `.h` (`rlpspDrawTextureQuadsEx`, `rlpsp2dFrameEnd`);
   - `src/platforms/rl_native.c:585-600` (`rlSetBlendMode`), `tools/pspgu/gl_state.c:160-195`
     (`glBlendFunc`), `src/rlgl.h:2398-2432` (`rlSetBlendMode` under GL11);
   - `tools/psp-texcook.py`, `tools/pspgu/gl_texture.c:1369-1475` (`pspguLoadCookedTexture`),
     `src/platforms/rcore_psp.c:465-495` (`PSP_LoadTextureCooked`), and
     `psp-tests/samples/psp/psp_2d_showcase/main.c:65-110` (procedural glow/ring generators);
   - `src/Makefile:600-670,750-785,1020-1030` (library default flags).

**First action.** Confirm the installed baseline on Lane B: `./tools/pspgu-build.sh --check` should
report `content hash: 3a229b03…`; then run the 400-cube merged and 2D bunnymark baselines in §7b.

**Hard rules.**

- **Pixels do not move** on any adopted default. Every gate in §7b must stay byte-identical.
- **One variable per run; one lane, one session.**
  `export PSP_LANE_OWNER=studio-1; /home/psp/raylib-psp/tools/psp-lane.sh --lane b lock --purpose "<task>"`
  and unlock on every exit path. Check status before locking and never share a console.
- **PSP-gated and PSP-only.** New code lives under `PLATFORM_PSP && GRAPHICS_API_OPENGL_11`; the
  native ELF keeps zero undefined `gl*` symbols; `pspgu-build.sh --verify-install` must be clean after
  every driver change. Remember `--verify-install` rebuilds with the current environment, so run it
  with the same `PSPGU_QUEUE` value as the installed build.
- **A default flips only with a full gate sweep**, not just the benchmark arm. Unsupported or
  pixel-moving experiments are recorded as rejected with numbers.
- **No new renderer.** Each task extends the measured driver/raylib seam; do not revive rejected
  levers (alpha test >0, depth-clear skip, 5650 showcase texture, front-to-back ordering,
  `GU_TRANSFORM_2D` 16-byte vertices, 16-byte s8 positions from 085 T4).
- **Rebuild flags are part of the measurement.** Defaults are library `PSP_OPT=-O3`,
  `PSP_BATCH=1`, `PSP_MERGE_DRAWS=1`, `PSP_MERGE_DIRECT=1`, `PSP_INSTANCED_EXACT=0`. Record the
  `BUILD ... opt=` line and the driver content hash in every result row. Clean stale objects whenever
  a Makefile variable changes (`rm -f *.o *.elf *.prx`): Make does not track `CFLAGS` changes.
- **Device access needs approval.** Do not run `pspsh`/`psp-lane.sh run` until the user has approved
  the session. Do not use `psp-tests/samples/run_sample.sh` on Lane B: it hardcodes
  `PSPDEV=/home/psp/pspdev` and `HOSTFS=/tmp/s3`.

**Commands.**

```sh
# Lane B setup (PSPDEV / HOSTFS / PSP_PORT from the lane tool; street symlink is fine)
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status
$L --lane b lock --purpose "P10-S53 T1"
eval "$($L --lane b env)"          # PSPDEV=/home/psp/pspdev-street, HOSTFS=/home/psp/psp-lanes/street, PSP_PORT=10000
export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp

# Driver baseline / arms
./tools/pspgu-build.sh --check
./tools/pspgu-build.sh                       # default: PSPGU_QUEUE=0 PSPGU_VFPU=1
PSPGU_QUEUE=1 ./tools/pspgu-build.sh         # queue arm
PSPGU_QUEUE=1 ./tools/pspgu-build.sh --verify-install

# Library rebuild + stage when library sources change
(cd src && rm -f *.o platforms/*.o libraylib.a && make PLATFORM=PLATFORM_PSP -j8) \
  | tee /tmp/lib-build.log                   # record the "BUILD ... opt=" line
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/" # rlgl.h/rlpsp_2d.h include "platforms/..."

# Build, run, capture one sample or probe (PRX must be in the lane host root)
rm -f psp-tests/samples/psp/psp_showcase/*.o psp-tests/samples/psp/psp_showcase/*.elf \
      psp-tests/samples/psp/psp_showcase/*.prx
make -C psp-tests/samples/psp/psp_showcase PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1
cp psp-tests/samples/psp/psp_showcase/psp_showcase.prx "$HOSTFS/psp_showcase.prx"
$L --lane b run psp_showcase.prx 35           # after DONE, app sleeps and framebuffer stays
# Capture only after the log says DONE (size must be 391734 B):
timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_shot.raw"
cmp -s a.raw b.raw && echo identical
```

`psp-bench.sh` is optional for timing rows (`PSP_DEVICE_APPROVED=1`, `HOSTFS=/home/psp/psp-lanes/street`,
`PORT=10000`, `--driver pspgu --keep-driver`), but it rebuilds the driver and hard-codes sample frame
counts, so it cannot run the 1500-cube/instanced or MODE=6 arms. Use the explicit commands above for
all table rows and gates.

**Do not touch.** Other phases, the public desktop ABI, audio, input, the merged-vs-instanced
decision, the exact guard-band default (`PSP_INSTANCED_EXACT=0`), and any already-rejected lever in
§6i/§6l.

## 1. Objective

Decide five open PSPGU levers with device evidence: either make the queued submission model default
without regressing the merged path, ship a public bulk 2D sprite entry, establish whether exact CLUT8
cooking speeds up the 2D fill path without changing pixels, make additive/custom blend modes work on
the native backend, and establish whether any pixel-identical 3D lever raises the ~1500-cube 60 fps
ceiling. Each task ends adopted (`done` with gates) or rejected (`done`/`dropped` with numbers).

## 2. Why now

The finalization pass (127 §6m) closed the backend with two performance levers still opt-in or
unexposed and two correctness/policy questions open: `PSPGU_QUEUE=1` cuts 3D instanced CPU work
22–40 % but penalizes the merged path +18 %; the pinned bulk 2D entry renders 7,000 sprites at
7.112 ms CPU but is parked as a private API; `TEXFMT=4444` reaches 59 fps on the 2D showcase by
quantising colour; and the native `rlSetBlendMode` silently ignores additive blending. Closing them
leaves Phase 10 with no known unmeasured defaults.

## 3. Scope

**In:** zero-copy pinned merge runs under `PSPGU_QUEUE` using the existing per-list arena; the
queue-default decision; public exposure and integration of the pinned bulk 2D path; an exact
RGBA-preserving CLUT8 cooking measurement on the 2D fill path; native `rlSetBlendMode` mapping with a
pixel gate; bounded 3D GE-ceiling experiments; close-out gates and docs.

**Out:** new texture compression formats, mipmaps, `DrawMeshInstanced` redesign, per-object path
changes, 2D `GU_TRANSFORM_2D`/16-byte vertices, changes to the exact guard-band default
(`PSP_INSTANCED_EXACT=0` stays), and any change that moves default pixels.

## 3b. Preconditions

- [ ] Clean tree at the base commit; no uncommitted source changes.
- [ ] Lane B free; lock held; `usbhostfs_pc` serving `-b 10000` with root
      `/home/psp/psp-lanes/street`; `tools/psp-lane.sh --lane b check` clean (no attached pspsh).
- [ ] `./tools/pspgu-build.sh --check` reports pspgu driver content hash `3a229b03…` (b57) and both
      `libGL.a` and `libpspgu_native.a` installed; `libraylib.a` matches the default native build.
- [ ] Installed headers staged in `$PSPDEV/psp/include` including `platforms/` (`rlpsp_2d.h`,
      `rlpsp_batch.h`, `rlpsp_native_gl.h`, ...), `pspgu_native.h`, `pspgu_baked.h`.
- [ ] Lane B assets present in `$HOSTFS`: `textures/bunnymark/wabbit_alpha.png`, `cook7.psptck`,
      `gl_bs.raw`, `t4_gl_bc.raw`; reference captures for the §7b gates saved under
      `build/gates/p10s53/` before any code change.
- [ ] User has approved the device session (`PSP_DEVICE_APPROVED=1` where scripts require it).

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Zero-copy per-run pinned merge buffers under `PSPGU_QUEUE` via the driver's per-list arena, then the queue-default decision | `done` | queue merged ≤ direct +2 %, instanced gains retained, `MERGEHZ mismatches=0`, `arena_overflows=0`, full gates identical → flip `PSPGU_QUEUE` default | merged 400 work queue 23.594 vs direct 23.665 ms (same session; earlier copy arm 24.832 vs direct 21.073); instanced 1500 avg 16.697 work 9.709, 1540 avg 16.714 work 9.795; `MERGEHZ slots=200 mismatches=0`; default `PSPGU_QUEUE ?= 1`, driver `b59` |
| T2 | Public bulk 2D sprite API: install/document `rlpspDrawTextureQuadsEx`, fix `qb_probe`, make MODE=6 a true parity arm | `done` | `qb_probe` builds against installed headers and runs; 7,000 sprites MODE=6 ≤ 8.0 ms CPU, `PIN2D 200/0/0`, capture parity with MODE=1 | `QB ok`; MODE=6 200f work **7.801 ms**, `PIN2D draws=200 mismatches=0 fallbacks=0`; MODE=1 vs MODE=6 diff 147 px all inside HUD mode text (bbox x110–149, y8–17), **0 outside HUD**; header staged as `platforms/rlpsp_2d.h` |
| T3 | Exact RGBA-preserving CLUT8 cooking on the 2D fill path | `done` | CLUT capture diff 0 vs 8888 (outside HUD text); measure avg/work vs 8888/4444; adopt only if exact and faster | RGBA-exact cooker + 128-px padded glow (`{0,0,96,96}` src rect); arm run 8888 avg **20.176** / work 7.984 / 49.6 fps vs CLUT avg **16.730** / work 8.336 / **59.8 fps**; diff 20 px all inside HUD text (bbox x132–141, y29–35), **0 outside**; CLUT stays opt-in (`CLUT=1`), runtime default 8888 |
| T4 | Native 2D `rlSetBlendMode` correctness | `done` | new `blend_gate` probe: ALPHA unchanged, ADDITIVE/ADD_COLORS/ALPHA_PREMULTIPLY match CPU model; unsupported logs once; existing gates identical | `BLENDGATE PASS`: ALPHA diff 1, ADDITIVE/ADD_COLORS diff 3, ADDITIVE_HALF diff 1, ADDCOLORS_HALF diff 3, PREMULT_HALF diff 1 (5650 quantisation); alpha restored after `EndBlendMode`; driver `b59` adds the premultiplied pair |
| T5 | 3D GE ceiling levers | `done` | bounded pixel-identical experiments; adopt only ≥5 % ceiling or ≥0.5 ms work gain with hashes unchanged, else record negative | **negative**: tight oriented-box frustum culling kept all four hashes (`c548ce27…`, `2d3f1de2…`, `d4aab169…`, `f8ce38c7…`) but at 1500 cubes read work 11.966 / avg 16.846 ms vs old sphere 11.230 / 16.780 in the same session; 1600 avg 17.498 vs 16.781 earlier; reverted, not adopted |
| T6 | Close: full default gate sweep, docs, install, commit/push | `done` | §7b full matrix on the shipped defaults; docs strict build; `--verify-install`; memory-map updated | all §7b gates pass (see §8); driver `b59` `--verify-install` clean, hash `c2485ef9…`; zero `gl*` in 12 native ELFs; staged headers; docs strict |

### Task log (append-only)

- 2026-12-14 — sprint written, all tasks `todo`
- 2026-12-14 — implementation-readiness review folded in: T1 design fixed to per-list arena reuse;
  T2 MODE=6 tint parity and installed-header path; T3 RGBA/POT cooking constraints; T4 blend flush
  and driver pair table; T5 baselines separated; §7b made runnable.
- 2026-12-14 — T1 `done`: `pspguMergeAlloc` + `PSPGU_MERGED_LIST_OWNED` (driver `b58`), two-template
  index reuse cache added after `MERGEX` showed the per-run index rebuild was the remaining queue
  cost; merged queue at parity with direct; `PSPGU_QUEUE ?= 1` default flipped (driver `b59`).
- 2026-12-14 — T2 `done`: installed `platforms/rlpsp_2d.h`, native `qb_probe`, MODE=6 per-bunny
  tints and bulk-loop hoist; 7.801 ms CPU / `PIN2D 200/0/0`.
- 2026-12-14 — T3 `done`: RGBA-exact palette path in `psp-texcook.py`, padded POT generator
  (`gen_assets.py`), opt-in `CLUT=1` showcase arm; pixel-exact outside HUD, 59.8 fps.
- 2026-12-14 — T4 `done`: blend mapping in `rl_native.c`/`rlgl.h`, premultiplied driver pair,
  `blend_gate` passes.
- 2026-12-14 — T5 `done` (negative): oriented-box culling pixel-identical but slower; source
  reverted.
- 2026-12-14 — T6 `done`: final queue-default b59 gate matrix and docs.

### T1 — Queue default via zero-copy per-run merge buffers

**Problem.** Under `PSPGU_QUEUE=1`, `pspguDrawMergedArraysPinned*` (`tools/pspgu/gl_draw.c:2073-2100`)
copies each merged run into the per-list arena because a queued list is read at `pspguEndFrame()` while
raylib's `pspMergeVerts[2]`/`pspMergeIdx[2]` (`src/platforms/rlpsp_mesh.c:757-761`) hold one run per
list slot and the next run in the same frame overwrites it. The 400-cube showcase has two runs (cool
and warm, ~200 cubes each: 4,800 verts × 32 B = 153.6 KiB + 7,200 indices × 2 B = 14.4 KiB, ~336 KiB
for both) and the copy costs +18 % work on the merged path (400 cubes: queue 24.832 vs direct
21.073 ms, VSYNC=0 100f). The instanced path uses `pspguDrawBakedBatch`, does not copy, and gains
22–40 % (400 4.976→3.470, 700 7.210→4.881, 800 7.881→5.350, 1500 12.398→9.622 ms).

**Design (decided — reuse the driver's per-list arena, do not add buffers).** The driver already owns
a 512 KiB arena per list (`PSP_GU_ARENA_BYTES`, `tools/pspgu/egl.c:330-355`), reset and guarded by
the same two-frame rotation as the list (`pspguBeginFrame` waits for the list's previous GE run
before reusing it). That arena already holds the current copy; write the run there directly instead
of copying:

1. **Driver (`tools/pspgu/gl_draw.c`, `pspgu_internal.h`, `pspgu_native.h`):**
   - add `void *pspguMergeAlloc(unsigned int bytes)`: under `PSPGU_QUEUE` call `pspguBeginFrame()`
     then return `pspguArenaAlloc(bytes)`; under `PSPGU_QUEUE=0` return `NULL` so the direct path and
     its baseline stay untouched;
   - add flag `PSPGU_MERGED_LIST_OWNED 2u`; in `drawMergedArraysPinnedImpl`, when the flag is set,
     skip the `pspguArenaAlloc`/`memcpy` block and draw from the caller's pointers after
     `pspguWriteback(verts, vb)` and `pspguWriteback(indices, ib)`. Keep the existing copy path when
     the flag is absent (old raylib/new driver compatibility);
   - export `pspguMergeAlloc` from both archives (it is `pspgu*`, so the native rename header leaves
     its name alone); declare it in `pspgu_native.h` (installed contract, `--verify-install` checks
     the header) and in raylib as a weak extern so an older driver still links and falls back;
   - bump `PSPGU_BUILD` in `pspgu_internal.h:94`.
2. **Raylib (`src/platforms/rlpsp_mesh.c`):**
   - in `rlpspMergeFlush`, when `pspMergeDirectAvailable()` and the new weak symbol exists, allocate
     `vb = instances*vc*PSP_MERGE_STRIDE` and `ib = instances*ic*2` via `pspguMergeAlloc` (vertices
     first, then indices; both 64-byte aligned from the arena), build the run directly into those
     pointers, and pass the new flag. Refactor `pspMergeBuild` to take explicit vertex/index
     pointers instead of indexing `pspMergeVerts[slot]`/`pspMergeIdx[slot]`;
   - **disable the slot index-reuse cache for arena buffers**: the existing `lastSrc/lastInstances`
     cache is keyed to the persistent slot buffer; a fresh arena range each frame must rebuild its
     indices. Keep the cache for the static-buffer path. Measure the index-write cost (it is ~29 KiB
     per 400-cube frame);
   - fallback order when `pspguMergeAlloc` returns `NULL` (arena full or old driver): use the current
     static-buffer + pinned copy entry; if that also returns 0, `pspMergeReplay` runs per object. Keep
     the static buffers as the fallback (net static RAM delta **0 B**; the arena is already
     allocated);
   - ordering: `pspguMergeAlloc` opens the list; call it before `pspguMergeSlot()` and assert the
     slot equals `pspgu.listIndex` via the existing `MERGEHZ` mismatch counter.
3. **Capacity/lifetime checks:** the 400-cube scene uses ~336 KiB of the 512 KiB arena (leaving room
   for the ground/HUD and other arena draws). In all runs check the driver's `lists:` line for
   `arena_overflows=0` and the `MERGEHZ slots=<n> mismatches=0` line (printed at 200 flushes; two
   runs/frame means ≥100 frames). `scene_3d` multiple-run arms exercise the same overwrite case that
   the queue copy fixed in §6k.

**Files.** `tools/pspgu/gl_draw.c`, `tools/pspgu/pspgu_internal.h`, `tools/pspgu/pspgu_native.h`,
`tools/pspgu-build.sh` (only if header install/verify needs a line), `src/platforms/rlpsp_mesh.c`,
`src/platforms/rlpsp_mesh.h` if the weak declaration belongs there.

**Measurement protocol.** Same lane/session, alternating builds, clean objects between arms:
- merged control: `psp_showcase` **without** `PSP_INSTANCED`, `COLS=20 ROWS=20 FRAMES=100 VSYNC=0`;
  record `SPLIT work` and `MERGEPROBE`/`MERGEHZ`. Baseline: direct 21.073, queue 24.832.
- instanced: `PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1` (work 12.398 direct, 9.622
  queue; avg 16.697); borderline sweep 1540/1560/1600 with 1000 frames to confirm the edge stays
  ≥ 1540.
- gates: the full §7b matrix on the queue arm.

**Decision rule.** If gates are byte-identical, `mismatches=0`, `arena_overflows=0`, queue merged work
≤ 21.48 ms, and instanced gains hold, flip `PSPGU_QUEUE ?= 1` in `tools/pspgu/Makefile`, rebuild,
run the §7b matrix on the new default, update `environment.md` and [memory-map](../memory-map.md) §8
with the new driver build/hash, and record the result. Otherwise leave `0`, record the measured gap,
and keep the queue opt-in.

### T2 — Public bulk 2D sprite API

`rlpspDrawTextureQuadsEx` (`src/platforms/rlpsp_2d.c:59`, header `src/platforms/rlpsp_2d.h`) renders
7,000 sprites at 7.112 ms CPU / 4.355 ms GE wait (`PIN2D draws=200 mismatches=0`) versus 13.304 ms for
the `DrawTexturePro` loop. Its header still carries the stale sprint-100 "unresolved trap" note; the
test `psp_2d_bunnymark` MODE=6 uses a uniform tint instead of the MODE=1 per-bunny colour; and
`qb_probe` still links the GL libraries. Work:

1. **Header (decided: additive platform API, no `raylib.h` change).**
   `src/platforms/rlpsp_2d.h` is the public PSP header; it is installed with the rest of
   `src/platforms/` at `$PSPDEV/psp/include/platforms/rlpsp_2d.h` and documented as
   `#include "platforms/rlpsp_2d.h"`. Rewrite the stale status block: the b57 native pinned-2D matrix
   fix (`sceGumUpdateMatrix` under `PSPGU_NATIVE_BUILD`) resolved the black-frame path; describe the
   contract (axis-aligned, unmirrored, one texture; `src` NULL = full texture; `tints` NULL = single
   tint; `count` chunked on the fallback path) and the flush/ordering behavior. Update internal
   consumers (`psp_2d_showcase`, `psp_2d_bunnymark`, `qb_probe`) to include `"platforms/rlpsp_2d.h"`
   and drop the `-I.../src/platforms` dependency for that header.
2. **`qb_probe` (`psp-tests/qb_probe/Makefile`).** Add `NATIVE ?= 1`; use the default native link line
   from `psp-tests/samples/Makefile.inc` (`-lraylib -lpng -lz -lpspgu_native -lpspgum -lpspgu
   -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpthread -latomic`); remove the
   direct-GL `-lglut -lGLU -lGL` line; build against installed headers (no local `src/platforms`
   include, and remove the `-I../../src` / `-I../../src/platforms` paths) so it proves the installed
   API. It should log `QB begin`, `QB after first draw`, `QB ok`.
3. **Parity arm in `psp-tests/samples/psp/psp_2d_bunnymark/main.c`.** MODE=6 currently passes
   `(Color){200,200,200,255}` with `tints = NULL`, so it cannot be pixel-identical to MODE=1, which
   uses per-bunny `bc[i]`. Add `static Color btint[COUNT]`, fill `btint[i]` from `bc[i]` in the loop,
   and call `rlpspDrawTextureQuadsEx(tex, NULL, qdst, btint, COUNT, WHITE)`. Update the stale
   "PARKED: traps on device" comment. Keep the call guarded by `QB_ARM`.
4. **Integration check.** Confirm the existing frame-end reset path (`rlPspBatchFrameEnd` in
   `src/platforms/rcore_psp.c:1495` calls `rlpsp2dFrameEnd` before `SwapScreenBuffer`) works for two
   pinned calls/frames and that `rlpspDrawTextureQuadsEx` flushes a pending `RLPspBatch` run before
   binding/drawing, restores `rlpsp.mode = RLPSP_GL_SPRITES` and leaves `rlpsp.boundTex`/`pendingTex`
   coherent for following `DrawText`/`DrawRectangle` calls.
5. **Benchmark + gate.** MODE=6 `QB_ARM=1` VSYNC=0 200f work target ≤ 8.0 ms CPU (per-sprite tints
   add one read per channel over the 7.112 ms uniform-tint reference); VSYNC=1 FRAMES=1000 avg
   ~16.78 ms; log `PIN2D draws=200 mismatches=0 fallbacks=0`. For parity, build MODE=1 and MODE=6
   with `FRAMES=2 VSYNC=0`, run, capture after DONE, and `cmp` the raws (same scene, same frame).

**Files.** `src/platforms/rlpsp_2d.h` (comment/API), `psp-tests/qb_probe/Makefile`,
`psp-tests/samples/psp/psp_2d_bunnymark/main.c` (+ Makefile only if include path changes),
`psp-tests/samples/psp/psp_2d_showcase/main.c` (include path only).

### T3 — Exact CLUT8 on the 2D fill path

The 2D showcase is GE fill/texture-fetch bound: default 8888 avg 19.622 ms / 51.0 fps; `TEXFMT=4444`
drops it to 16.949 ms / 59.0 fps but quantises colour. The showcase assets are **procedural**, not
PNG files: `genGlow(96)` (white with alpha ramp) and `genRing(128)` (white with alpha ring), with
unique RGBA counts **186** and **231** respectively; bunnymark's `wabbit_alpha.png` 32×32 has **15**
unique RGBA colours. Two facts block the naive plan:

- `tools/psp-texcook.py` currently calls `img.convert("RGB")` and writes palette alpha 255 — it
  **drops alpha**. It also rejects non-power-of-two sizes, and glow is 96×96 (not POT).
- The driver's cooked loader accepts a 256-entry RGBA8888 palette (`GU_PSM_T8`) and pre-swizzled
  levels; it cannot take a 96-wide swizzled CLUT block directly.

Work:

1. **Cooker (`tools/psp-texcook.py`):** add an exact RGBA palette path: when the image has
   ≤ `entries` unique RGBA colours, build the palette from those exact RGBA values (deterministic
   order) and map every texel with zero error; keep the existing median-cut path for opaque images
   with >256 colours and report the max channel error (including alpha). Update the docstring/CLI
   description to match the implementation (`<in.png> <out.psptck> [--levels N] [--verify]`), and
   have `--verify` re-read the blob and ideally confirm the RGBA round trip.
2. **Showcase assets:** add a reproducible host generator step (a small script under
   `psp-tests/samples/psp/psp_2d_showcase/` using the same formulas as `genGlow`/`genRing`, or a
   `tools/` helper) that writes `glow128.png` (the 96×96 glow drawn at top-left of a 128×128 canvas
   padded with transparent black; POT) and `ring128.png`; cook both with
   `tools/psp-texcook.py --levels 1 --verify` into `glow.psptck` / `ring.psptck` staged in `$HOSTFS`.
   Glow must be sampled with a `{0,0,96,96}` source rectangle so the padded border is never sampled;
   confirm the normalized UVs give identical nearest samples to the 96×96 8888 upload (add a
   `Rectangle bsrc[]` array filled with `{0,0,96,96}` for the bulk call; ring is 128×128 full).
3. **Showcase CLUT arm:** add a build switch (`CLUT=1`, default off) that loads the two cooked
   textures with `PSP_LoadTextureCooked` instead of generating them, leaving the default 8888 arm
   (and the 4444 arm) unchanged. Verify the cooked path works on the default native library
   (`PSP_LoadTextureCooked` calls `pspguLoadCookedTexture` directly; nearest filter matches default
   uploads).
4. **Measure:** build default (`TEXFMT=8888`), `TEXFMT=4444`, and `CLUT=1` showcase arms at the same
   `FRAMES=300 VSYNC=1` settings; capture each after DONE. Requirements: default vs CLUT capture
   **diff 0** (byte-identical); record avg/work/swap and VRAM if logged. If CLUT8 is not faster than
   8888 (the sprint 109 3D arm showed no GE gain), record the negative result; if it matches the 4444
   speed without moving pixels, record it as the recommended offline asset path for the showcase and
   leave the library runtime default 8888. Do not change the default showcase arm in this sprint
   without an explicit decision recorded in §8.

**Files.** `tools/psp-texcook.py`, `psp-tests/samples/psp/psp_2d_showcase/main.c` + `Makefile`, new
asset generator (host script) and generated PNGs/`.psptck` staged to `$HOSTFS`.

### T4 — Native `rlSetBlendMode`

`rl_native.c:593` is a no-op and `rlgl.h`'s `rlSetBlendMode` is compiled only for GL33/ES2, so
`BeginBlendMode(BLEND_ADDITIVE)` never changes the GE blend factors even though the driver's
`glBlendFunc` (`tools/pspgu/gl_state.c:160-195`) supports `(SRC_ALPHA, ONE)` and `(ONE, ONE)` via
`GU_FIX`. Also, a pending 2D batch is emitted later with the *current* blend state, so changing the
blend mode must flush pending batch vertices and merged 3D runs before changing factors.

Work:

1. **Driver (`tools/pspgu/gl_state.c`):** add the premultiplied pair `(ONE, ONE_MINUS_SRC_ALPHA)`:
   `src = GU_FIX, srcfix = 0xFFFFFFFF; dst = GU_ONE_MINUS_SRC_ALPHA` (the same fixed-one encoding
   already used for `GL_ONE`). Keep the existing `(SRC_ALPHA, ONE_MINUS_SRC_ALPHA)`, `(SRC_ALPHA,
   ONE)` and `(ONE, ONE)` branches; unknown pairs should not silently pretend — log once and use the
   alpha default as today.
2. **Native shim (`src/platforms/rl_native.c:593`):** implement the `rlBlendMode` mapping using
   `pspguNativeBlendFunc` (never `glBlendFunc` — the native ELF must keep zero `gl*` symbols). Flush
   first: pending 2D batch via `rlPspBatchFlush()` (when `RLPSP_BATCH_ENABLED`) and merged runs via
   `RLN_MERGE_FLUSH()`. Mapping: `RL_BLEND_ALPHA` → `(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)`;
   `RL_BLEND_ADDITIVE` → `(GL_SRC_ALPHA, GL_ONE)`; `RL_BLEND_ADD_COLORS` → `(GL_ONE, GL_ONE)`;
   `RL_BLEND_ALPHA_PREMULTIPLY` → `(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`. Unsupported modes
   (`MULTIPLIED`, `SUBTRACT_COLORS`, `CUSTOM`, `CUSTOM_SEPARATE`) log once (`TraceLog` warning) and
   leave the current factors unchanged. Note `rlSetBlendFactors*`/`rlSetBlendEquation*` remain no-ops
   under GL11 and are out of scope.
3. **GL11 parity (`src/rlgl.h:2398-2432`):** add the same PSP-only switch under
   `PLATFORM_PSP && GRAPHICS_API_OPENGL_11` calling `glBlendFunc` (flush the 2D batch first; the
   function already calls `RLPSP_MERGE_FLUSH()`), keeping the native and GL11 builds in step.
4. **Probe (`psp-tests/blend_gate/`):** new Makefile patterned on `psp-tests/colour_gate/Makefile`
   (`NATIVE ?= 1`, native libs) and `main.c` patterned on colour_gate: draw a fixed background quad,
   then overlapping quads under `BLEND_ALPHA`, `BLEND_ADDITIVE`, `BLEND_ADD_COLORS`,
   `BLEND_ALPHA_PREMULTIPLY`, and one unsupported mode. Use 5650-representable base colours (as
   colour_gate does: 248/0/0 etc.) and read pixels with `LoadImageFromScreen()`; compare each result
   against the CPU model within the 5650 quantisation tolerance (≤8 per channel; measured diff
   ≤3), verify `EndBlendMode()` restores alpha within the same frame,
   and log `BLEND <mode> PASS|FAIL` plus `BLENDGATE PASS|FAIL` and `DONE`.
5. **Trap to record:** the default `psp_2d_showcase` arm (`PSP_2D_BATCH=1`) never calls
   `BeginBlendMode` (only `EndBlendMode` at line 278), so fixing `rlSetBlendMode` does not move its
   pixels. The `PSP_2D_BATCH=0` arm does call `BeginBlendMode(BLEND_ADDITIVE)` and will now actually
   render additive; treat that as the intended correctness fix and archive its new capture; do not
   silently change the default arm's pixels.

**Files.** `tools/pspgu/gl_state.c`, `src/platforms/rl_native.c`, `src/rlgl.h`, `psp-tests/blend_gate/`
(new `Makefile`, `main.c`), `tools/pspgu/pspgu_internal.h` (`PSPGU_BUILD` bump).

### T5 — 3D GE ceiling

Baselines (driver `b57`, default native library, lane B; keep the arms distinct):

- **Instanced culled** (`PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1`): avg **16.697 ms**,
  work **12.398 ms**, swap 4.299 ms; `PSPGU_QUEUE=1`: work **9.622 ms**, avg 16.697 ms. Clean 60 fps
  ceiling **~1500 cubes**; borderline 1520 direct / ~1560 queue; 1600 avg 16.781 (~5 misses), 1700
  avg 17.364. §6m's 300-frame CHECKSUM arm read avg 16.899 / work 15.254 / swap 1.644 (different
  arm; do not compare across arms).
- **Merged** (`no PSP_INSTANCED`, `COLS=20 ROWS=20 FRAMES=100 VSYNC=0`): work 21.073 ms direct
  (queue 24.832 before T1).
- Frame hashes (instanced culling, `CHECKSUM=1 VSYNC=0`): 400 `c548ce27/2e7b0b17/ba894810`, 700
  `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`, 1500
  `f8ce38c7/dbe347bf/c56011ff`. Merged 400: `86b1e3c2/c4b13eb4/670d502c`.

Test only pixel-identical levers, one variable per run, at most three candidates (drop a candidate
that cannot beat the noise and record its number):

1. **Exact frustum culling in `psp_showcase`** (app-side, `src` change): replace the conservative
   bounding sphere (`radius 0.9*s`) with a tight 8-corner/AABB frustum test for each cube. Culling
   an instance whose box is fully outside the frustum cannot change any pixel, so hashes must stay
   identical; measure the reduced instance count and re-sweep 1400–1700 at 1000 frames VSYNC=1.
   This is the most likely pixel-identical ceiling gain.
2. **GE-side command/state compaction** in `pspguDrawBakedBatch` (`tools/pspgu/gl_draw.c`): check
   whether the per-instance `sceGuSetMatrix(GU_MODEL)` + `sceGuDrawArray` command stream can be
   compacted or issued without redundant state, measuring GE time and list bytes at 1500 (queue).
   Do not retry front-to-back ordering or 5650; both were rejected for pixel movement.
3. **Vertex/format ideas only if a new format is proven pixel-identical on a probe first**; do not
   retry the rejected 16-byte s8 position layout (085 T4: renders nothing) or `GU_TRANSFORM_2D`.
   Record a negative result rather than adopting a moving-pixel arm.

**Adoption rule.** Adopt only with all four instanced hashes and the merged 400 hash unchanged, full
§7b gates passing, and either a ≥5 % higher clean cube ceiling (≥1575 cubes at panel refresh, two
consecutive 1000-frame runs) or ≥0.5 ms less work at 1500. Otherwise drop with the measured number.

### T6 — Close

Restore the shipped defaults (including any T1 queue default decision), bump `PSPGU_BUILD`, clean
rebuild `libraylib.a` + driver, re-stage headers, `--verify-install`, run the full §7b matrix on the
shipped default, record results in §7 and §8, update `environment.md`,
`recipes/benchmarking.md` if build/run defaults change, [memory-map](../memory-map.md) §8, and the
Phase 10 sprint table status. Commit and push.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| 2D 7,000 sprites frame | ≤ 16.7 ms (60 fps) | 16.749 ms MODE=1 (59.7 fps); 7.112 ms MODE=6 CPU | `[measured: device]` |
| 3D 1500 cubes frame | ≤ 16.7 ms at panel refresh | 16.697 ms instanced culled, work 12.398 | `[measured: device]` |
| merge-path work regression under queue | ≤ +2 % vs direct 21.073 ms (≤ 21.48 ms) | +18 % today (24.832) | `[measured: device]` |
| static RAM delta from pinned runs | ≤ 0 B (reuse per-list arena; keep fallback buffers) | — | — |

## 5b. Risks

- **Queue buffer lifetime:** zero-copy buffers must live in the driver's per-list arena and be written
  back; never point a queued list at a raylib static buffer that a later run overwrites. Validate
  with `MERGEHZ mismatches=0`, `arena_overflows=0`, and all multi-run `scene_3d` arms.
- **Stale index cache:** `pspMergeBuild`'s `lastSrc/lastInstances` reuse is keyed to the persistent
  slot; a fresh arena range needs rebuilt indices. A stale cache shows up as scrambled geometry with
  unchanged command counts.
- **Pending-batch blend state:** changing blend factors without flushing the pending 2D batch/merged
  runs recolours already-submitted quads; T4 must flush before the driver call.
- **Cooker alpha/POT:** the current cooker drops alpha and rejects 96×96; T3 needs exact RGBA palettes
  and a padded POT canvas with a matching source rectangle or the capture will differ or sample the
  wrong texels.
- **Build hygiene:** Make does not track `CFLAGS`; always clean between arm switches. Never run
  `psp-bench.sh` without noting it rebuilds/restores the driver and cannot pass instanced/MODE=6
  flags. `--verify-install` uses the current environment's `PSPGU_QUEUE`.

## 6. Measurements

Record every run with lane, driver build/content hash, library `BUILD ... opt=` line, frame count,
cube grid / arm (`PSP_INSTANCED`, `PSP_2D_BATCH`, `MODE`, `QB_ARM`, `TEXFMT`, `CLUT`), and `VSYNC`.
Control → change → control on the same lane. Use the exact commands in §7b.

- 3D merged: `psp_showcase` no `PSP_INSTANCED`, `COLS=20 ROWS=20 FRAMES=100 VSYNC=0` (direct vs
  queue control/change, T1).
- 3D instanced: `PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1` (and the 1400–1700 sweep for
  T5; 400/700/800 for work and hashes).
- 2D: `psp_2d_bunnymark` MODE=1 and MODE=6 `QB_ARM=1` at VSYNC=0/1; `psp_2d_showcase` default 8888,
  `TEXFMT=4444`, and `CLUT=1`.
- Parity: §7b.

## 7. Exit criteria

- [ ] each of T1–T5 is `done` with either an adopted change and full gates, or a recorded negative
- [ ] final default build passes the full §7b matrix
- [ ] `tools/pspgu-build.sh --verify-install` clean; `PSPGU_BUILD` and content hash recorded
- [ ] `mkdocs build --strict` passes; sprint, environment and memory-map updated
- [ ] Lane B unlocked

### 7b. Verification

Run on Lane B with the environment from §0 (`eval "$($L --lane b env)"`; use
`timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/<name>.raw"` only after the log says `DONE`; raw
captures are 391,734 bytes; `cmp -s` proves byte identity).

```sh
# --- basic_shapes: expect capture unique colours = 284, diff 0 vs $HOSTFS/gl_bs.raw
rm -f psp-tests/basic_shapes/*.o psp-tests/basic_shapes/*.elf psp-tests/basic_shapes/*.prx
make -C psp-tests/basic_shapes NATIVE=1
cp psp-tests/basic_shapes/basic_shapes.prx "$HOSTFS/"
$L --lane b run basic_shapes.prx 14
timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_bs.raw"
python3 - "$HOSTFS/p10s53_bs.raw" <<'PY'
import sys
d=open(sys.argv[1],'rb').read()
b=d[len(d)-480*272*3:]
print('unique colours', len({b[i:i+3] for i in range(0,len(b),3)}))   # expect 284
PY
cmp -s "$HOSTFS/p10s53_bs.raw" "$HOSTFS/gl_bs.raw" && echo "bs identical"

# --- batch_check: expect 613 colours, diff 0 vs $HOSTFS/t4_gl_bc.raw
rm -f psp-tests/batch_check/*.o psp-tests/batch_check/*.elf psp-tests/batch_check/*.prx
make -C psp-tests/batch_check NATIVE=1
cp psp-tests/batch_check/batch_check.prx "$HOSTFS/"
$L --lane b run batch_check.prx 14
timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_bc.raw"
# unique colours 613; cmp -s "$HOSTFS/p10s53_bc.raw" "$HOSTFS/t4_gl_bc.raw"

# --- colour_gate: log must contain UNLIT/LIT/HUD/TEXTURED/COLOURGATE all PASS
rm -f psp-tests/colour_gate/*.o psp-tests/colour_gate/*.elf psp-tests/colour_gate/*.prx
make -C psp-tests/colour_gate NATIVE=1
cp psp-tests/colour_gate/colour_gate.prx "$HOSTFS/"
$L --lane b run colour_gate.prx 20

# --- scene_3d: nine arms; each build must be cleaned first; capture after DONE and compare
#     against the pre-change reference stored under build/gates/p10s53/scene_<arm>.raw.
#     arms: "both", "flat", "tex", LIGHT=ge, FOG=linear, TEXENV=replace/decal/add, TEX5650=1
for arm in both flat tex light fog treplace tdecal tadd tex5650; do
  case $arm in
    both)    vars="SCENE=both";;
    flat)    vars="SCENE=flat";;
    tex)     vars="SCENE=tex";;
    light)   vars="SCENE=both LIGHT=ge";;
    fog)     vars="SCENE=both FOG=linear";;
    treplace)vars="SCENE=tex TEXENV=replace";;
    tdecal)  vars="SCENE=tex TEXENV=decal";;
    tadd)    vars="SCENE=tex TEXENV=add";;
    tex5650) vars="SCENE=both TEX5650=1";;
  esac
  rm -f psp-tests/scene_3d/*.o psp-tests/scene_3d/*.elf psp-tests/scene_3d/*.prx
  make -C psp-tests/scene_3d NATIVE=1 $vars
  cp psp-tests/scene_3d/scene_3d.prx "$HOSTFS/"
  $L --lane b run scene_3d.prx 16
  timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_scene_${arm}.raw"
  cmp -s "$HOSTFS/p10s53_scene_${arm}.raw" "build/gates/p10s53/scene_${arm}.raw" && echo "$arm identical"
done

# --- rtt_probe: six modes; log readback diff=1088, churn created=12 delta=0; captures identical
for mode in direct rtt readback depth churn size; do
  rm -f psp-tests/rtt_probe/*.o psp-tests/rtt_probe/*.elf psp-tests/rtt_probe/*.prx
  make -C psp-tests/rtt_probe NATIVE=1 MODE=$mode
  cp psp-tests/rtt_probe/rtt_probe.prx "$HOSTFS/"
  $L --lane b run rtt_probe.prx 16
  timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_rtt_${mode}.raw"
  cmp -s "$HOSTFS/p10s53_rtt_${mode}.raw" "build/gates/p10s53/rtt_${mode}.raw" && echo "rtt $mode identical"
done

# --- texture_pattern: diff 0
rm -f psp-tests/texture_pattern/*.o psp-tests/texture_pattern/*.elf psp-tests/texture_pattern/*.prx
make -C psp-tests/texture_pattern NATIVE=1
cp psp-tests/texture_pattern/texture_pattern.prx "$HOSTFS/"
$L --lane b run texture_pattern.prx 16
timeout 15 pspsh -p "$PSP_PORT" -e "scrshot host0:/p10s53_pattern.raw"

# --- cooked_probe: requires $HOSTFS/cook7.psptck; trilinear hash c4228525 / nonblack 54523
rm -f psp-tests/cooked_probe/*.o psp-tests/cooked_probe/*.elf psp-tests/cooked_probe/*.prx
make -C psp-tests/cooked_probe NATIVE=1
cp psp-tests/cooked_probe/cooked_probe.prx "$HOSTFS/"
$L --lane b run cooked_probe.prx 16

# --- psp_showcase hashes (CHECKSUM=1 FRAMES=241 VSYNC=0; clean before each rebuild)
# merged 400 (no PSP_INSTANCED, COLS=20 ROWS=20): 86b1e3c2 / c4b13eb4 / 670d502c
# instanced: 400 COLS=20 ROWS=20 -> c548ce27 / 2e7b0b17 / ba894810
#            700 COLS=20 ROWS=35 -> 2d3f1de2 / 4e498809 / e46549f6
#            800 COLS=20 ROWS=40 -> d4aab169 / baf36316 / 7c095832
#           1500 COLS=20 ROWS=75 -> f8ce38c7 / dbe347bf / c56011ff
# build: make -C psp-tests/samples/psp/psp_showcase CHECKSUM=1 FRAMES=241 VSYNC=0 \
#        [PSP_INSTANCED=1] COLS=20 ROWS=<N>
# run:   expect three FBHASH lines at frames 60/120/240 and DONE frames 241

# --- timing arms
# 400 merged:   CHECKSUM/FRAMES not set; COLS=20 ROWS=20 FRAMES=100 VSYNC=0
# 1500 instanced: PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1
# 2D bunnymark: MODE=1 / MODE=6 QB_ARM=1, FRAMES=2 VSYNC=0 for capture parity,
#               FRAMES=200 VSYNC=0 for work, FRAMES=1000 VSYNC=1 for frame rate;
#               expect PIN2D draws=200 mismatches=0 fallbacks=0 in MODE=6 200f logs.
#               The captures differ only in the HUD mode text (0 pixels outside
#               x 4..240, y 4..20, checked by scrshot raw diff; MODE=6 work 7.801 ms).
# 2D showcase: FRAMES=300 VSYNC=1 default 8888, TEXFMT=4444, CLUT=1; compare CLUT raw vs 8888 raw

# --- native ELF audit: zero undefined gl* references
for f in psp-tests/basic_shapes/basic_shapes.elf psp-tests/batch_check/batch_check.elf \
         psp-tests/rtt_probe/rtt_probe.elf psp-tests/texture_pattern/texture_pattern.elf \
         psp-tests/cooked_probe/cooked_probe.elf psp-tests/scene_3d/scene_3d.elf \
         psp-tests/samples/psp/psp_showcase/psp_showcase.elf \
         psp-tests/samples/psp/psp_2d_showcase/psp_2d_showcase.elf \
         psp-tests/samples/psp/psp_2d_bunnymark/psp_2d_bunnymark.elf; do
  n=$(psp-nm -u "$f" | awk '$2 ~ /^gl/ {n++} END{print n+0}'); echo "$f undefined-gl=$n"
done
```

Reference captures for the gate loop should be created at the start of the session (before code
changes) by running the same capture commands into `build/gates/p10s53/`; the recorded finalization
values are in sprint 127 §6m. `build/gates/` is ignored output and must not be committed.

## 8. Result

Sprint closed 2026-12-14; final defaults: native library `-O3`, driver **`b59`** with
`PSPGU_QUEUE=1` (content hash
`c2485ef9f01eccbb2c7f13eb48a71e9916b307820670764c233b948513f0e957`, `--verify-install` clean),
2D runtime format 8888, `PSP_INSTANCED_EXACT=0`.

- **T1 — queue default (adopted).** `pspguMergeAlloc` (driver `b58`) hands out per-list arena storage
  under `PSPGU_QUEUE`; raylib builds each merged run directly there with
  `PSPGU_MERGED_LIST_OWNED`. When `MERGEX` showed the remaining queue delta was the disabled index
  cache, a two-template index cache was added and copied into the arena (fresh range each frame).
  Same-session 400-cube merged A/B (VSYNC=0, 100f, PRX rebuilt per driver arm): direct **23.665 ms**
  vs queue **23.594 ms** work; `MERGEHZ slots=200 mismatches=0`, `arena_overflows=0`. Earlier copy
  arm was 24.832 vs 21.073 ms in its own session (session drift recorded; absolute work at 1500 also
  varied 9.709→11.23 across sessions). Instanced queue: 1500 avg **16.697** / work **9.709** ms,
  1540 avg **16.714** / work 9.795 (~1 miss); final default re-run 1500 avg 16.798 / work 11.233 ms
  (same-session old-culling control 16.780 / 11.230). `PSPGU_QUEUE ?= 1` is now the driver default;
  `PSPGU_QUEUE=0` keeps the direct control.
- **T2 — public bulk 2D API (adopted).** `rlpspDrawTextureQuadsEx` is staged/public as
  `platforms/rlpsp_2d.h`; `qb_probe` builds natively against the installed headers and logs `QB ok`.
  `psp_2d_bunnymark` MODE=6 now carries per-bunny tints (`btint[]`); 7,000 sprites, 200f VSYNC=0:
  work **7.801 ms** (3.666 swap), `PIN2D draws=200 mismatches=0 fallbacks=0`; MODE=1 work 13.702 ms
  in the same session. MODE=1 vs MODE=6 capture diff is 147 pixels, all inside the HUD mode text
  (bbox x110–149, y8–17), **0 pixels outside the HUD**.
- **T3 — exact CLUT8 2D cooking (measured positive, opt-in).** `tools/psp-texcook.py` now uses an
  exact RGBA palette when the image has ≤256 unique RGBA colours (alpha preserved); `gen_assets.py`
  reproduces the showcase's procedural glow/ring in float32, pads glow to 128×128 (sampled via
  `{0,0,96,96}` source rect), and the showcase has `CLUT=1`. 300f VSYNC=1: 8888 avg **20.176** /
  work 7.984 / 49.6 fps vs CLUT avg **16.730** / work 8.336 / **59.8 fps**. Capture diff: 20 pixels,
  all inside the HUD FPS text (bbox x132–141, y29–35), **0 outside the HUD** — pixel-exact. The
  runtime/library default stays 8888; the offline CLUT arm is opt-in (`CLUT=1`).
- **T4 — blend modes (adopted).** `rlSetBlendMode` maps ALPHA, ADDITIVE, ADD_COLORS and
  ALPHA_PREMULTIPLY (flush pending 2D batch + merged runs first); the driver adds the premultiplied
  `(ONE, ONE_MINUS_SRC_ALPHA)` pair via fixed-one encoding. `blend_gate` all PASS: ALPHA diff 1,
  ADDITIVE/ADD_COLORS diff 3, ADDITIVE_HALF diff 1, ADDCOLORS_HALF diff 3, PREMULT_HALF diff 1
  (5650 quantisation), alpha restored after `EndBlendMode`; unsupported modes warn once.
- **T5 — ceiling experiments (negative).** Exact oriented-box culling kept all four instanced hashes
  identical but cost more than it saved: 1500 cubes work 11.966 / avg 16.846 ms vs the same-session
  old-sphere control 11.230 / 16.780; 1600 avg 17.498 vs 16.781 earlier. Reverted; the showcase
  keeps the `0.9*s` sphere frustum culling. No other candidate adopted.
- **T6 — final gates (all pass on b59 default).** `basic_shapes` **284** and `batch_check` **613**,
  captures byte-identical to `gl_bs.raw` / `t4_gl_bc.raw`; `colour_gate` UNLIT/LIT/HUD/TEXTURED/
  COLOURGATE PASS; `scene_3d` 9 arms identical to `fin_scene_*.raw` (`tex5650` is `SCENE=both`);
  `rtt_probe` six modes identical to `queue3_rtt_*.raw` (`readback diff=1088`, churn
  `created=12 ... delta=0`); `texture_pattern` identical to `gd_pattern.raw`; `cooked_probe`
  trilinear/bilinear `c4228525 / 54523`, capture identical to `gd_cooked_native2.raw`; showcase
  hashes: merged 400 `86b1e3c2/c4b13eb4/670d502c`, instanced 400 `c548ce27/2e7b0b17/ba894810`,
  700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`, 1500
  `f8ce38c7/dbe347bf/c56011ff`; 2D MODE=1 work 13.702 ms, MODE=6 7.801 ms with `PIN2D 200/0/0`;
  12 native ELFs have zero undefined `gl*`; `pspgu-build.sh --verify-install` clean; library
  `BUILD opt=-O3`; staged headers include `platforms/rlpsp_2d.h`; docs strict build passes.

**Post-close follow-up — bunnymark 60 fps ceiling sweep (b59 default, Lane B, `psp_2d_bunnymark
VSYNC=1`):**

- **MODE=1 (DrawTexturePro loop):** 8,100 sprites, 1000f: avg **16.847 ms**, median 16.684,
  p95 16.741, worst 33.342, work 15.562, swap 1.285. 8,150 (300f) still holds the period
  (avg 16.948, p95 16.744); 8,200 drops (p95 **33.352**, avg 18.732) and 8,500/9,000 sit at half
  rate. **Ceiling ≈ 8,150 sprites.**
- **MODE=6 (bulk `rlpspDrawTextureQuadsEx`, `QB_ARM=1`):** 9,400 (1000f) avg 16.897, median
  16.684, p95 16.744, work 15.941; 9,500 (300f) avg 17.229, p95 16.751, work 16.028; 9,600 drops
  (p95 **33.062**, avg 18.622), and 10,000 fails. **Ceiling ≈ 9,500 sprites** (8,001+ uses the
  chunked batcher fallback past `RLPSP2D_MAX_SPRITES=8192`).
- **Correction — the apparent 8,190–8,192 cliff was a benchmark array-layout artifact.** At
  COUNT≈8190–8192, `psp_2d_bunnymark`'s `bx/by/bvx/bvy/qdst/btint` arrays landed at ~32 KiB
  strides / the same 64-byte offset, thrashing L1 in the app's per-sprite setup loop (a 4096-byte
  slot-buffer alignment shift did not change it; padding the arrays did). Adding `BUNNY_PAD 16`
  removes it: 8,190 and 8,192 now hold 60 fps (300f avg **16.747 / 16.753 ms**, median
  16.706/16.707, p95 16.726, work 11.324/11.433, `PIN2D 200/0/0`); 7,000 work is 7.734 ms;
  MODE=1 vs MODE=6 capture diff is still 147 px all in HUD text (0 outside). No driver/library
  cap or chunking was needed; the pinned path is back to the single-draw form.

## 9. Follow-ups

- Carried from Sprint 127 §9: per-object path remains opt-in (`PSP_MERGE_DRAWS=0`), exact guard-band
  classifier opt-in (`PSP_INSTANCED_EXACT=1`), 2D texture default 8888, `PSP_BATCH_CAP=4096`.
- Any task dropped here should be listed with its measured negative and the next phase it would
  belong to.

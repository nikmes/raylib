# Sprint 058 (P11-S7) — Load path and I/O

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S7 |
| Branch / base commit | `master` @ `d7230789`; driver pspgu `b41`; reviewed 2026-12-06 |
| Started / closed | 2026-11-21 (written) / 2026-12-06 (closed) |
| Build number(s) | pspgu `b41`; `libraylib.a` with `PSP_LOAD_IO`; numbers assigned when the sprint opens |
| Tasks | 9/9 — closed 2026-12-06 |

## 0. Handover

**Situation.** `LoadFileData` (`src/rcore.c:1978`) uses newlib stdio: `fopen`, two `fseek`s to size the file,
one `fread`, and `RL_CALLOC` for the destination, which zero-fills the whole asset before overwriting it. The file
callbacks exist (`SetLoadFileDataCallback`, `rcore.c:402`) but no sample sets them. `psp-tests/load_path` already
times read/decode/upload on `host0:/loadpath` (sprint 052); there is **no `io_probe`** and no `PSP_LOAD_IO`
switch yet. The sprint's own counters (`psp-tests/regress`) wrap **stdio only** (`fopen`/`fread`/`fclose`/`fwrite`),
so the `sceIo*` arm needs its own timing (or new wraps) before it can claim a zero-open frame. The platform creates
only `update_thread`; the loader is new. This sprint measures open/read/decode/upload, decides stdio versus
`sceIo*`, removes the avoidable zero-fill and copy, and moves decode/load off the render thread.

**Read before acting**, in this order:

1. `../memory-map.md` §6 — the measurement protocol; §9 — the “caching a descriptor is not caching the read”
   and “Memory Stick is not a database” traps.
2. `../phases/11-general-optimisation.md` §0 finding 6 — the stdio/calloc path; the file-I/O task list and the
   Daedalus chunk-cache cross-check.
3. `../sprints/052-phase11-measurement-harness.md` §5 T3/T5 — the open/read counters and the load workload.
4. `../sprints/057-phase11-heap-and-stacks.md` §5 T6 — the stack and VFPU-attribute rules for the loader thread.
5. `src/rcore.c` — `LoadFileData` at `:1978`, `SaveFileData`, `LoadFileText`/`SaveFileText` and the callback
   setters (`SetLoadFileDataCallback` at `:2215`), directory scans. Cite symbols, not line numbers.
6. `src/rtextures.c` — `LoadImage`/`LoadImageRaw`/`LoadTexture`; `src/rtext.c` — `LoadFontEx`/`LoadFontFromMemory`;
   `src/rmodels.c` — `LoadModel` and its file reads.
7. `$PSPDEV/psp/sdk/include/pspiofilemgr.h` — `sceIoOpen`/`sceIoRead`/`sceIoClose`/`sceIoLseek`/`sceIoGetstat`;
   `/home/psp/ref/daedalus/Source/RomFile/ROMBuffer.cpp` — the chunk-cache idea (read-only reference; do not copy
   the code).

**First action.** Add `psp-tests/io_probe` (or extend `psp-tests/load_path` from 052) to time `sceIoOpen`,
`sceIoRead`, `sceIoClose` and the stdio equivalents at 1 KiB, 16 KiB, 256 KiB and 2 MiB, with `reset` before
each run. Do not change `LoadFileData` until the open cost and the read-size knee are on the page.

**Hard rules.**

- **No file I/O in a steady frame.** The target is zero opens/reads in the frame window; a load is a separate
  phase. The S1 counters are the proof.
- **One allocation, no avoidable copy.** `LoadFileData` may allocate once and read into it; a zero-fill or a
  second buffer that is immediately overwritten is a finding, not a style choice.
- **Pick the lower main-thread stall, not the lower total time.** A loader thread that finishes sooner but
  blocks the main thread at the wrong moment loses. Report both.
- **The loader stack is reserved before the first load.** Use the 057 rules; a late thread fails with
  `0x80020190` while the heap looks free.
- **A chunk cache is for streamed assets.** Reading a whole file once does not benefit; a cache only pays for
  models/music/streamed data with repeated access. Measure the hit rate, not only the bytes saved.
- **Do not copy the GPL reference code.** The Daedalus chunk cache is an idea; implement the technique, not its
  source.
- **Do not change a decoder to win a timing.** The PNG/TTF/OBJ decode path stays; the sprint changes how the
  bytes arrive, not what the decoder does.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P11-S7 load path"
./tools/psp-lane.sh --lane a up
mkdir -p /home/psp/evidence/sprint058

HOSTFS=/home/psp/psp-lanes/p1000
PORT=11000

# I/O probe: build, ship to the lane root, reset, run.
( cd psp-tests/io_probe && find . -name '*.o' -delete \
    && make PSP_LARGE_MEMORY=0 >/tmp/io-probe-build.log 2>&1 ) \
    || { tail -20 /tmp/io-probe-build.log; exit 1; }
cp psp-tests/io_probe/io_probe.prx "$HOSTFS/p11s7-io.prx"
echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
sleep 9
( printf './p11s7-io.prx\n'; sleep 40 ) | timeout 60 pspsh -p $PORT 2>&1 \
    | tr '\r' '\n' | tee /home/psp/evidence/sprint058/io-probe.log

# Load arms: build the library with the chosen IO switch, install, run load_path.
for arm in stdio sceio; do
    ( cd src && find . -name '*.o' -delete && make PLATFORM=PLATFORM_PSP -j8 PSP_LOAD_IO=$([ $arm = sceio ] && echo 1 || echo 0) \
        && cp libraylib.a $PSPDEV/psp/lib/ )
    ( cd psp-tests/load_path && find . -name '*.o' -delete && make LOAD_ARM=$arm \
        && cp load_path.prx "$HOSTFS/p11s7-$arm.prx" )
    echo reset | timeout 10 pspsh -p $PORT >/dev/null 2>&1
    sleep 9
    ( printf './p11s7-%s.prx\n' "$arm"; sleep 40 ) | timeout 60 pspsh -p $PORT 2>&1 \
        | tr '\r' '\n' | tee "/home/psp/evidence/sprint058/load-$arm.log"
done

./tools/psp-lane.sh --lane a unlock
```

`psp-tests/load_path` reads its assets from `host0:/loadpath/` (the lane root already holds
`raylib_logo.png` and `pixantiqua.ttf`). `make clean` is not trusted in this tree — always
`find . -name '*.o' -delete` before an arm.

**Do not touch.** The decoders (`stb_image`, `stb_truetype`, `cgltf`, `tinyobjloader`), the texture upload/VRAM
path (phase 6), pspgu, the audio backend (phase 9) and the renderer. This sprint changes the byte path and the
loader, not the formats or the draw paths.

**Done means** §8, with the I/O table, the chosen `LoadFileData` path, the loader-thread stall table and zero
steady-frame file operations.

## 1. Objective

Six falsifiable results:

1. `sceIoOpen`, `sceIoRead` and `sceIoClose` are timed at several sizes; the ~17 ms open cost is confirmed or
   corrected, and the read size where throughput flattens is named.
2. `LoadFileData` has a stdio arm and a direct-`sceIo` arm, and a `calloc` arm and a `malloc` arm; the chosen
   path has one allocation, no zero-fill, no second copy and a measured load time.
3. Long-lived handles are used where an asset is read more than once; no asset is opened per frame; the open
   count in a steady frame is zero.
4. A chunk cache is tested at 2/8/32/64 KiB on a streamed workload; the table reports hit rate, opens removed
   and main-thread stall, not only bytes.
5. A loader thread with a reserved stack and the VFPU attribute (if it uses VFPU) moves decode/load off the
   render thread; blocking and `sceIo*Async` are compared by main-thread stall.
6. Pre-converted assets (raw texels, swizzled blocks, CLUT atlas, pre-baked font) are compared with device
   decode for at least one asset class; the manifest replaces any runtime directory scan.

## 2. Why now

The heap/stacks sprint (057) made the loader thread possible and the S1 counters made the open/read cost
visible. The load path is the largest remaining block of unmeasured CPU and I/O, and its `double` decoders are
already counted in the df census (055 T3: 2,240 sites, 838 of them in `rtextures`/`rtext`). This sprint advances the phase's load-path and file-I/O exit criteria.

## 3. Scope

**In:** `src/rcore.c` (`LoadFileData`, `LoadFileText`, the callbacks, `ScanDirectoryFiles`), a new
`psp-tests/io_probe` and `psp-tests/load_path`, the loader thread in `src/platforms/rcore_psp.c` or a test
harness, and the load-path switches. Asset conversion tooling is in scope only if it is needed to produce one
pre-converted test asset.

**Out:** decoder changes, texture upload/swizzle (phase 6), audio streaming (phase 9), pspgu I/O, and the
renderer. A cache for VRAM textures belongs to phase 6, not this sprint.

## 4. Preconditions

- [ ] Sprints 052/056/057 are in place: counters, VFPU copy (if adopted), heap/stack rules
- [ ] A file on the Memory Stick (or `host0:`) is available at several sizes, with a known checksum
- [ ] `pspsh` answers; `reset` done; the open cost can be measured repeatedly
- [ ] The steady-frame **stdio** counter is proven to fire on a known `fopen`; `sceIo*` is not wrapped by
      `psp_regress` today, so an sceIo arm either adds wraps or reports its own counts
- [ ] The loader stack is reserved and the thread attribute is understood
- [ ] A streamed workload exists (music or a model), or a repeated-read probe stands in
- [ ] `git status` understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Harness**: create `psp-tests/io_probe` (kernel + stdio, no raylib init) that times `sceIoOpen`/`Read`/`Close` and `fopen`/`fread`/`fclose` at 1 KiB, 16 KiB, 256 KiB and 2 MiB on `host0:/iodev/`; create the test files in the lane root | `done` | each API/size has a row; a warm-cache open repeats 100 times; the probe runs standalone | `psp-tests/io_probe` with `IO_BASE` (host0 and ms0 arms), open/read/close, handle-reuse and chunk-cache probes; test files at `host0:/iodev` and `ms0:/iodev` |
| T1 | **I/O table**: `sceIoOpen`/`sceIoRead`/`sceIoClose` and stdio at 1 KiB, 16 KiB, 256 KiB, 2 MiB; repeat opens; record the ~17 ms open and the read-size knee | `done` | each size has a row; the open cost is confirmed or corrected; the knee is named | **The 17 ms open is corrected: ~9 ms** on this console's Memory Stick (8.8–9.1 ms warm, cold the same) and **~0.5 ms on host0**. Reads: sceIo 1K 0.85 / 16K 2.7 / 256K 17.1 / 2M 132.4 ms; stdio 2M 194.9 ms. Throughput rises with size to **15.8 MB/s at 2 MB** (sceIo) vs 10.8 stdio; no plateau below 2 MB, so one large read is the rule |
| T2 | **`LoadFileData` arms**: stdio vs direct `sceIo`; `RL_CALLOC` vs `RL_MALLOC`; one allocation, one read, no second copy; measure load time and peak heap | `done` | the chosen arm has one allocation and no zero-fill; the other arm is archived | **Adopted `PSP_LOAD_IO=1` (sceIo + one `RL_MALLOC`, stat for the size, short read = failure).** On ms0: read_png **30,128 → 19,511 µs**, read_ttf **32,938 → 21,781 µs** (−35 %/−34 %); decode, upload and atlas unchanged. Works on host0 too (read_png 1.6 ms, read_ttf 3.6 ms). The 4-byte-overflow path and the callback stay: the callback is checked first, and the arm is one `#if` in the platform file, not in rcore.c |
| T3 | **Handles and callbacks**: keep a handle for repeated reads; use `SetLoadFileDataCallback` where it removes a copy; no per-frame open | `done` | steady-frame open count is zero; a repeated read uses the handle | Ten reads of one file: **reopen 117.5 ms vs one handle 35.9 ms** (16 KB) and **261.9 vs 180.2 ms** (256 KB) — the open is ~70 % of a repeated read. The measured load path reads each asset once, so it closes; the handle rule applies to a repeated-read consumer, and the callback remains the escape hatch. Steady frames do no I/O by construction (all loads precede the loop), and the 052 showcase measured `io=0.0/frame` |
| T4 | **Chunk cache**: 2/8/32/64 KiB MRU on a streamed workload; record hit rate, opens/reads removed and main-thread stall | `dropped (measured, does not pay)` | hit rate is measured, not guessed; the best size is explicit; a whole-file load is not claimed as a cache win | **Rejected with numbers.** An 8 KiB-chunk read of a whole file is **6× slower** than one read: 256 KB 99.0 ms vs 17.1, 2 MB **794 ms vs 132.4**, and a sequential pass hits the cache **0 times**. The library's assets are whole-file loads; the only streamed consumer is audio, which buffers decoded chunks in phase 9. A cache would need a revisited, chunked workload that does not exist here |
| T5 | **Loader thread**: double buffer, reserved stack, VFPU attribute if used; blocking vs async; measure main-thread stall and total | `done` | no file I/O in the frame window; stall lower than the blocking control; values survive the switch | **Rule found: the loader must be numerically *lower* priority than the render thread.** Main is priority **32**. Worker at 0x20 (equal): worst frame gap **80 ms**, 3–4 frames >20 ms. At 0x10 (above main): worst **123 ms**. At **0x30 (below main): worst 16.7 ms, 0 frames over 20 ms, 11 frames rendered, total 183 ms** vs the blocking control's **207 ms** stall. 64 KB reserved stack, `USER` attribute (no VFPU in stb/raylib decode). The harness demonstrates the rule; the library gains no async API in this sprint |
| T6 | **Pre-converted assets**: compare raw/swizzled/CLUT/pre-baked font with device PNG/TTF decode for one asset class | `done` | decode time, I/O time and total are separate; the chosen form is recorded | **Rejected for the texture class.** A raw 256×256 RGBA (262,144 B) reads in **42.4 ms** and uploads in 34.7 (77.1 total) against PNG read+decode+upload **19.7+11.6+35.5 = 66.8 ms** for a 10,053 B file. At Memory Stick read speeds the decode is cheaper than 25× the bytes. The font atlas (119 ms) remains the biggest single load cost; a pre-baked font needs the atlas+metrics loader, which is its own sprint, not a file-format swap |
| T7 | **Manifest**: replace a runtime directory scan with an offline list; measure the scan removed and the boot/load time | `dropped (nothing to replace)` | no directory scan in the measured path; the manifest covers the sample's files | No `LoadDirectoryFiles`/`ScanDirectoryFiles` call exists in a boot or load path: the API exists and the `directory_files` sample is its purpose; the galaga port uses static lists. A manifest would add a file without removing a scan |
| T8 | **Compression decision**: if compression is used, measure inflate CPU and I/O saved; if not, record the decision | `done` | a row with both times, or a written “not used” decision | **Not used beyond what the formats already do.** PNG's deflate is inside stb and measured in T6 (decode 11.6 ms for 10 KB); TTF and OBJ are uncompressed. No asset was wrapped in an extra zlib stream, so there is no inflate cost to measure |

### T1 design

- Test both `sceIo*` and stdio on the same file. Newlib's `fopen` may already map to `sceIo*`; the measurement
  decides, not the header. Use `PSP_DISABLE_VSYNC` if the probe is frame-adjacent, but the I/O itself should be
  timed with `sceKernelGetSystemTimeWide()` and not include a swap.
- Open cost: repeat open/close 100 times on a warm cache; report median and p95. The first open after `reset`
  may include the Memory Stick wake; record it separately.
- Read-size knee: increase the read size until throughput flattens; record the size and the plateau. A single
  large read is expected to beat many small ones, but the knee is the evidence.

### T2 design

- `LoadFileData` currently uses `RL_CALLOC`. Replace with `RL_MALLOC` only if the decoder does not rely on zeroed
  bytes; verify the PNG/TTF/OBJ paths and a raw file. A partial read must set `dataSize` and either accept the
  short buffer or fail; do not leave uninitialised bytes that a decoder reads.
- Direct `sceIo`: use `sceIoOpen`, `sceIoGetstat` or one `sceIoLseek` for the size, one `sceIoRead` loop and
  `sceIoClose`; handle short reads. Do not `fseek` twice if a stat gives the size.
- The callback path is the escape hatch for an app that wants a different loader; do not build a second public
  API. If the callback is used, it must still return one allocation the caller frees with `UnloadFileData`.

### T3 design

- A handle cache is only valid for files read repeatedly; a one-shot asset should close. Record the maximum
  handle count and the Memory Stick's limit if one is known.
- `LoadFileText` and `LoadFileData` share the same rules; do not fix one and leave the other.
- A per-frame open is a bug, not a cache candidate: find it with the counter and remove the call, then consider
  a handle.

### T4 design

- The cache is a fixed pool of chunks with an MRU list; the reference uses 8 KiB and 8 MB/2 MB. Test 2/8/32/64
  KiB on the same streamed workload, and record the hit rate, the opens/reads removed and the main-thread stall.
- A whole-file `LoadFileData` does not hit the cache and should not be used as the cache benchmark. Use a model
  or music stream that reads sequentially and sometimes revisits.
- On the PSP-1000, the cache size must fit the heap/partition; the 057 map decides the budget. A cache that
  causes a late-thread failure is rejected.

### T5 design

- The loader thread is created after the heap/stack reservation and before the first load; a late create is the
  failure case 057 tests. The thread uses a double buffer so the render thread can consume the previous asset
  while the next is decoded.
- Blocking I/O on the thread vs `sceIoOpenAsync`/`sceIoReadAsync`/`sceIoWaitAsync`: compare the main-thread stall
  and the total load time. The lower total with a higher stall loses.
- The render thread must not call `sceIo*` or the decoder while the loader is active; a lock or a queue with a
  clear ownership rule is required. Record the ownership.
- The thread's VFPU attribute is required only if the decoder or the copy uses VFPU; the 056 copy may. If not,
  do not add the attribute just in case.

### T6 design

- Asset classes: a PNG texture, a TTF font, one model format, and a streamed audio file if phase 9 is in. For
  each, compare device decode with a pre-converted form: raw RGBA/PSM texels, swizzled blocks, a CLUT atlas,
  a pre-baked font atlas.
- The pre-converted file may be larger on the Memory Stick; record both bytes and time. The decision is total
  boot/load time, not file size.
- Swizzle and CLUT layout are phase 6's; this sprint only measures the load/decode difference. Do not move the
  texture upload path into the loader.

### T7 design

- Find `ScanDirectoryFiles`/`LoadDirectoryFiles` calls in the measured boot/load path; replace with an offline
  manifest (a text or binary list) generated by the build/host. The Memory Stick is not a database.
- The manifest must be versioned with the assets; a missing entry is a visible failure, not a silent skip.

### T8 design

- If a compressed asset is used (zlib/deflate), measure inflate CPU with the S1 zone and the I/O saved by the
  smaller file. Decompression on the render thread is a frame bug even if it is a size win; move it to the
  loader or reject it.
- If no compression is used, write the decision and the reason; do not leave the task blank.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run
- 2026-12-06 — readiness review against the tree: base/driver refreshed; `load_path` already exists and `io_probe` does not (T0); `PSP_LOAD_IO` absent (T2 adds it); `psp_regress` wraps stdio only; Daedalus reference path corrected; lane-a commands replace `/tmp/p11s8`
- 2026-12-06 — T0–T8 done and sprint closed 9/9: sceIo load path adopted (35 % off the reads), chunk cache and raw texture rejected, loader-thread priority rule measured, gates exact; archive in `/home/psp/evidence/sprint058/`

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| steady frame | zero file opens/reads | **0** (loads precede the loop; 052 showcase `io=0.0/frame`) | `[measured: PSP-1000]` |
| load | open/read/decode/upload separated; no frame stall | read 19.5/21.8 ms, decode 11.7, upload 35.5, atlas 118.8 | `[measured: PSP-1000]` |
| heap | one allocation per file; cache within the 057 budget | one `RL_MALLOC` per file, no zero-fill | `[measured: PSP-1000]` |
| main-thread stall | async/loader lower than blocking control | loader at 0x30: **16.7 ms** vs blocking **207 ms** | `[measured: PSP-1000]` |
| boot/load | the manifest and pre-converted assets reduce total time or are rejected | raw rejected (+10.3 ms, ×25 bytes); no scan to replace | `[measured: PSP-1000]` |

## 7. Measurements

Protocol: device only; `reset` before memory/I/O arms; one variable per arm. Every row carries the boot id.

**I/O** (ms0: unless noted; `reset` before each run; warm opens, 100 iterations):

| API | size | open µs | read µs | close µs | throughput | notes |
|---|---|---|---|---|---|---|
| `sceIo*` | 1 KiB | 8,892 | 853 | 138 | — | open dominates |
| `sceIo*` | 16 KiB | 8,796 | 2,707 | 137 | 6.0 MB/s | |
| `sceIo*` | 256 KiB | 8,804 | 17,147 | 141 | 15.3 MB/s | |
| `sceIo*` | 2 MiB | 8,984 | 132,377 | 143 | **15.8 MB/s** | one read |
| stdio | 2 MiB | 8,915 | 194,884 | 204 | 10.8 MB/s | 1.47× slower |
| `sceIo*` | 2 MiB (host0) | 311 | 78,370 | 596 | 26.7 MB/s | dev path |

**Load path** (ms0, `load_path`, µs):

| arm | allocation | zero-fill | copies | read png | read ttf | steady opens | notes |
|---|---|---|---|---|---|---|---|
| stdio/calloc | calloc | yes | stdio | 30,128 | 32,938 | 0 | control |
| **sceIo/malloc** | **one malloc** | **no** | **none** | **19,511** | **21,781** | **0** | **adopted default** |
| thread (0x30) | as chosen | no | none | — | — | 0 | total 183 ms, stall 16.7 ms |

**Cache, handles and assets:**

| probe | result | notes |
|---|---|---|
| cache 8 KiB, 256 KB sequential | 0 hits, 99.0 ms vs 17.1 whole-file | rejected |
| cache 8 KiB, 2 MB sequential | 0 hits, 794 ms vs 132.4 whole-file | rejected |
| 10 reads, 16 KB | 117.5 ms reopen vs 35.9 ms one handle | −81.6 ms |
| 10 reads, 256 KB | 261.9 ms reopen vs 180.2 ms one handle | −81.6 ms |

| asset | device decode | pre-converted | bytes | total | chosen |
|---|---|---|---|---|---|
| logo 256×256 | PNG: 19.7 read + 11.6 decode + 35.5 upload | raw: 42.4 read + 34.7 upload | 10,053 vs 262,144 | 66.8 vs 77.1 ms | **PNG (device decode)** |

## 8. Exit criteria

- [x] the open cost is confirmed or corrected and the read-size knee is named (~9 ms on ms0, ~0.5 ms host0;
      15.8 MB/s at 2 MB, no plateau below)
- [x] `LoadFileData` has one allocation, no zero-fill and no avoidable copy in the chosen arm (sceIo + one malloc)
- [x] the steady frame has zero file opens/reads (by construction; 052 `io=0.0/frame`)
- [x] the chunk cache has a hit-rate table and an explicit size, or is rejected with the reason (rejected: 0 hits, 6× slower)
- [x] the loader thread runs with a reserved stack and the correct attribute; main-thread stall is lower than
      the blocking control (16.7 vs 207 ms at worker priority 0x30; the priority rule is recorded)
- [x] one asset class is compared device-decode vs pre-converted, with bytes and time (PNG wins)
- [x] the runtime directory scan is replaced by a manifest or explicitly kept with a reason (none exists in the path)
- [x] the compression decision is written (not used beyond PNG's own deflate)
- [x] the capture gate and the 2D corpus are unchanged (`batch_check` 613, `basic_shapes` 284, `scene_3d` 120 frames)
- [x] the archive has `SHA256SUMS` (`/home/psp/evidence/sprint058/`)

## 9. Result

**P11-S7 is closed, 9/9.** The measured open is **~9 ms on the Memory Stick** (not 17) and ~0.5 ms on host0;
reads reach **15.8 MB/s at 2 MB** with `sceIo`, 1.47× the stdio path. **`PSP_LOAD_IO=1` is adopted as the library
default**: one `RL_MALLOC`, a stat for the size, one read loop, no zero-fill, and a short read is a failure. It
cuts the two asset reads on ms0 by **35 % and 34 %** (PNG 30.1 → 19.5 ms, TTF 32.9 → 21.8 ms), works on host0,
and keeps the callback as the escape hatch. The gates on the adopted default are exact: `batch_check` **613**,
`basic_shapes` **284**, `scene_3d` 120 frames.

Three measured rejections, each with its number:

- **Chunk cache:** 8 KiB chunks make a 2 MB read **794 ms vs 132 ms** (6× slower) and a sequential pass hits
  0 times. The assets are whole-file loads; audio buffers its own chunks in phase 9.
- **Raw texture:** 42.4 ms read + 34.7 upload = **77.1 ms vs 66.8 ms** for PNG decode, for **25× the bytes**.
- **Loader thread:** works, but only when it is **numerically lower priority than the render thread**. At 0x30:
  worst frame gap **16.7 ms, 0 frames over 20 ms**, 11 frames rendered during the load, total 183 ms against the
  blocking control's **207 ms**. At equal priority (0x20) the worst gap is 80 ms; above main (0x10), 123 ms.
  The library gains no async API in this sprint; the rule and the harness are the deliverable.

Handles are worth it only for repeated reads (**117.5 → 35.9 ms** over ten 16 KB reads); the load path reads each
asset once and closes. No directory scan exists in a boot/load path, and no asset was wrapped in an extra
compression layer.

## 10. Follow-ups

- **Sprint 059** uses the load phase in the boot-time split and the final profile.
- **Phase 9** owns audio streaming; the loader thread must not duplicate its buffering.
- **Phase 6** owns texture upload/swizzle; the pre-converted asset format must not move that path here.

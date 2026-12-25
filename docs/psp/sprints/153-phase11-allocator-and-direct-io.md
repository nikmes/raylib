# Sprint 153 (P11-S16) — PSP allocator, scoped arenas and direct asset I/O

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation](../phases/11-general-optimisation.md) |
| Sprint | P11-S16 |
| Branch / base commit | `master` @ `675d5cb04` (154 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…` unchanged; libmeaudio `main` @ `595b84f` (ABI 1.13/API 58; working tree's uncommitted S16e/S16f docs + metracker edit — leave); defaults `RLPSP_NATIVE=1`, `PSP_LOAD_IO=1`, `PSP_AUDIO_BACKEND=meaudio`, `PSP_COOKED_ONLY=0`, `PSP_COOKED_ASSETS=0` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 |
| Build number(s) | baseline Lane A `1eb89936…`, Lane B `7bf17d24…` (text 1,768,876 / data 102,802 / bss 4,909,388 B); final Lane A `9f955484…`, Lane B `77e1a643…` (text 1,776,836/1,776,828 / data 103,522 / bss 4,909,444 B; +7,952 text / +720 data / +56 bss vs 154); slab arm Lane B `1c70e6c5…`; cooked arm probe `e1f1070c…` |
| Tasks | 6/6 done |
| Status | **Closed 2026-12-25** — RL_* PSP wrappers + default-off counting/slab allocator (PSP_ALLOC=0 control, intr-locked, aligned alloc), scoped arena API + load arena, open+lseek aligned LoadFileData/cooked-wave I/O, mixed-free fix; host/device probes PASS, Lane A+B audio matrix 0/0, gates exact, Lane A 32 MB clean |

## 0. Handover

**Situation.** raylib allocations go through the macros in `src/raylib.h`
(`RL_MALLOC`/`RL_CALLOC`/`RL_REALLOC`/`RL_FREE`), backed by newlib on the
PSP heap; with the auto heap the program sees ~768 KB, so apps declare
`PSP_HEAP_SIZE_KB`. File loads use `LoadFileData`, with the existing
`PSP_LOAD_IO=1` `pspLoadFileDataIo` fast path. Profiles show load-path
CPU/memory in decode+upload+memcpy and heap churn during level loads. This
sprint adds a PSP allocator layer with counting, aligned/slab allocation and
load/frame-scope arenas, plus direct/aligned `sceIo` reads and fewer opens,
keeping raylib's ownership/free contract and the desktop allocator fallback.

**Read before acting**, in this order:

1. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md) and
   [Sprint 131](131-phase10-profiling-followups.md) — load/texture profiles,
   memcpy shares, heap/allocator constraints, `PSP_HEAP_SIZE_KB` facts.
2. [memory-map.md](../memory-map.md) §7/§8/§11/§15 — measured heap facts
   (`auto heap ~768 KB`, `kill` leaks, `PSP_HEAP_SIZE_KB(1024)` cost, current
   `RLPSP2D_MAX_SPRITES` BSS), I/O switches and startup notes.
3. [environment.md](../environment.md) — Lane A/B heap/partition baselines,
   `pspsh`/`modinfo`, PSPLink workflow, `PSP_HEAP_SIZE_KB`.
4. `src/raylib.h` (`RL_MALLOC`/`RL_CALLOC`/`RL_REALLOC`/`RL_FREE`,
   `SetLoadFileDataCallback`, `LoadFileData`), `src/rcore.c`
   (`LoadFileData`/`SaveFileData`/`pspLoadFileDataIo`/`PSP_LOAD_IO`),
   `src/platforms/rlpsp_asset.*` (P15 runtime/P15-S5),
   `src/platforms/raudio_meaudio.c` (allocations/threads),
   `tools/pspgu/gl_texture.c` (upload memory expectations; read-only),
   `psp-tests/heap_probe`, `load_path`, `texture_stress`, `audio_smoke`.

**Readiness audit (2026-12-25).** Verified on `675d5cb04` + driver `b64` + libmeaudio `595b84f`; evidence `/home/psp/evidence/p11s16/readiness-summary.md` and `readiness-{a,b}-*`. Keep these facts pinned while implementing:

- **Lane B baseline (`7bf17d24…`).** `heap_probe`: boot `declared=weak total=786432
  largest=524288 mainStack=262144 mainFree=260328 threads=9`; window `total=782336
  largest=524288 mainStack=262144 mainFree=257696 threads=10`; `REGRESS frames=300
  df=117.9/frame alloc=0.0/frame io=0.0/frame`. `load_path` (fixture
  `host0:/loadpath/{logo.png,pixantiqua.ttf}`): `main_stall_us=115848`, `read_png=1188`,
  `decode_png=12932`, `upload_png=7864`, `upload_png2=7742`, `read_ttf=3088`,
  `font_raster=23902`, `font_pack=8779`, `font_atlas=49979`. `texture_stress`
  (`FRAMES=600 VSYNC=1`): `avg=16.705 ms`, `59.9 fps`. `audio_smoke` matrix (from 154
  close): all modes DONE 0 underruns/clips, music p95 0.029/0.059 ms, loadcycle 50× delta 0,
  `audio_ledger` stream_load heap 0 / warmup 65,552 / after_600 0, slots pool=96.
- **Lane A 32 MB baseline (`1eb89936…`).** `heap_probe`: same heap numbers (threads 10/11),
  `REGRESS frames=300 df=80.1/frame alloc=0.0/frame io=0.0/frame`. `load_path`:
  `main_stall_us=185171`, `read_png=12690`, `read_ttf=4104`, `font_atlas=75550`. Lane A
  audio matrix/32 MB from 154 close (0 underruns/clips). Lane A hostfs reads are much slower
  than Lane B — use same-lane control→change.
- **RL_* wiring/audit.** `src/raylib.h:131-146` defines default libc `RL_MALLOC/CALLOC/REALLOC/
  FREE` when not pre-defined; no PSP hook exists. Call-site counts: `rcore.c` 23C/2R/22F,
  `rtextures.c` 2M/46C/38F, `rtext.c` 5M/30C/25F, `rmodels.c` 1M/195C/1R/85F, `raudio.c`
  1M/23C/1R/28F, `rcore_psp.c` 1M/2F, `rlpsp_asset.c` 12M/5C/22F, `rl_native.c` 2C,
  `raudio_meaudio.c` 3M/9C/1R/28F, `raudio_psp.c` 2C/4F (CPU fallback). Library and apps must
  agree on the mapping (PSP header mapping to exported wrappers with app/library lockstep, or
  runtime wrapper; raw app `malloc/free` buffers stay libc-owned). **Mixed-free trap:**
  `psp-tests/load_path/main.c:197` calls `free(recs)` on `GenImageFontAtlas` recs allocated
  with `RL_MALLOC` (`src/rtext.c:890`) — T0/T1 must fix this and audit the rest.
- **Threads.** Audio adapter `RL_*` calls are main/API paths; `PspMusicDecoderThread` /
  `StreamFeederThread` bodies use stack buffers + `me_stream_write`; libmeaudio/pspgu/newlib
  do not exchange `RL_*` pointers; audit `raudio_psp.c` (CPU fallback) before overriding.
  `mallinfo()` is unusable on PSP; `sceKernelTotalFreeMemSize/MaxFreeMemSize` are partition
  truth; auto heap ~768 KB (782,336/786,432), `PSP_HEAP_SIZE_KB(n)` is source-only,
  1024 KB costs 1,465,856 B, 1 MB/1280 KB traps, 2048/3072/4096 clean, `kill` leaks heap.
- **I/O.** `PSP_LOAD_IO ?= 1`; `pspLoadFileDataIo` (`src/platforms/rcore_psp.c:72-107`) =
  `sceIoGetstat` + `RL_MALLOC` + `sceIoOpen` + read loop + `sceIoClose` (one stat + one open
  per `LoadFileData`); callback (`SetLoadFileDataCallback`) is checked first; `UnloadFileData`
  is `RL_FREE`; `PSP_LOAD_IO=0` is stdio/calloc control. `load_path` does 2 `LoadFileData`
  loads (`logo.png`, `pixantiqua.ttf`); `texture_stress` has no per-frame file I/O; cooked
  `PSP_LoadCookedWave` (154) uses stat+open+header+payload `sceIo`. T3 levers: open-first size
  via `sceIoLseek` (drop the stat path lookup), aligned read buffers via T1, fewer opens where
  the P15-S5 profile allows; keep callbacks/fallback.
- **Probes/commands.** Probes: `psp-tests/heap_probe` (`PSP_HEAP_KB` Make switch, `SOAK_SECONDS`,
  `THREAD_TEST`, `SELFTEST`, `WRAP=1` default), `psp-tests/load_path` (`PROFILE=1`,
  `LOAD_FRAMES=120`, `VSYNC=1`, `RAW=0`; needs `$HOSTFS/loadpath/` files on both lanes),
  `psp-tests/profile/texture_stress` (`FRAMES=600 VSYNC=1`). Build
  `(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8)` under the lane env/PATH and install
  with `./tools/psp-lane.sh --lane X install`; copy public headers if `raylib.h` changes (T1).
  Gates from 154: `basic_shapes 16e3726d…`, `batch_check b69830b8…`, showcase `674d6721…`
  (run 2 exact, other run 30 FPS HUD bytes). Lanes are free.

**First action.** Run T0 per the readiness audit: confirm driver `b64` and baseline libs
(`1eb89936…`/`7bf17d24…`), rebuild under the lane env, archive `heap_probe`/`load_path`/
`texture_stress`/`audio_smoke` baselines on both lanes, and complete the RL_* caller/thread
and mixed-free audit (fix `load_path:197` as part of T1) before editing.

**Hard rules.**

- **Free/ownership contract.** Every `RL_MALLOC`/`RL_CALLOC`/`RL_REALLOC`
  must remain freeable by `RL_FREE` and vice versa for both raylib and app
  code, across modules and threads (audio/ME/decoder threads, main thread).
  Arena allocations must only back documented scopes/objects with no
  individual free or with explicit scope end; no mixing with libc/newlib
  `free` on non-libc pointers.
- **Exact behaviour.** Loaded bytes, lengths, return values, error paths,
  callbacks (`SetLoadFileDataCallback`), alignment expectations and all gate
  pixels stay identical. `PSP_LOAD_IO=0`, standard allocator build remains a
  working control/fallback.
- **Memory safety.** Aligned allocations satisfy GE/DMA alignment
  (16/64 as required); no double free, overflow, use-after-reset; 32 MB Lane A
  boot/load with baseline-or-better partition free; no leaks across
  load/unload cycles; no per-frame heap in steady gameplay.
- **No hidden thread races.** Audio/ME threads run concurrently: allocator
  paths used by them need locking/per-thread arenas or must stay on newlib;
  never introduce a lock that can block the audio callback/main frame
  unboundedly.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p11s16/`; do not touch driver, asset
  cookers/format, audio adapter internals, lighting/text internals or
  `examples/plants/`.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"      # Lane A: --lane a
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 content 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p11s16_build.log 2>&1
sha256sum src/libraylib.a
./tools/psp-lane.sh --lane b install              # copies libraylib.a + rebuilds pspgu
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"        # if PSP headers change (T1 raylib.h)

# fixtures: load_path needs $HOSTFS/loadpath/{logo.png,pixantiqua.ttf} (present both lanes)
make -C psp-tests/heap_probe clean && make -C psp-tests/heap_probe NATIVE=1
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1
make -C psp-tests/profile/texture_stress clean && make -C psp-tests/profile/texture_stress NATIVE=1 FRAMES=600 VSYNC=1
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=api
# (repeat audio_smoke modes as needed: mix/update/stream STREAM_ARM=update|callback|processor/music/loadcycle/lifecycle)
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P11-S16 PSP allocator and asset I/O"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <prx> 16        # heap_probe/load_path/texture_stress
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), P15-S1..S4 cookers/format
specs, P15-S5 profile semantics (coordinate hooks), `src/platforms/raudio_meaudio.c`
internals (P9-S11 / 154), text/lighting/3D internals, public API behaviour,
`examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Introduce a PSP allocator layer (counting/statistics, aligned slab
allocation, load-scope and frame-scope arenas) and a direct/aligned file-read
path that reduces heap churn, fragmentation, file opens and load CPU while
keeping the raylib allocation/free contract, thread safety, loaded data and
pixels exact. Measure heap peak, partition free, load times and file I/O on
Lane A/B; adopt only measured wins.

## 2. Why now

Phase 15 (P15-S5) and the 2D/audio fast paths will load and retain more
cooked assets; without an allocator/memory strategy, per-load heap churn and
fragmentation cap the 32 MB PSP and add load latency. The load path is already
the dominant one-shot cost (`load_path`), and Phase 11's allocator/I/O/startup
remit is the natural owner of this work.

## 3. Scope

**In:** `src/raylib.h` (`RL_*` allocator macros override guards; no API
behaviour change), new `src/platforms/rlpsp_mem.{c,h}` (allocator layer/
arenas/stats), `src/platforms/rlpsp_asset.*` hooks (P15/P15-S5 ownership
where agreed), `src/rcore.c` (`LoadFileData`/`pspLoadFileDataIo`/I/O paths),
`src/Makefile` switches, probes/tests (`heap_probe`, `load_path`, new arena/
allocator probe), docs/results.

**Out:** driver changes, audio adapter changes (154), PSPA1 format/cookers,
changing public raylib memory ownership semantics, replacing newlib wholesale,
asset compression/streaming design, 3D/lighting/text internals,
`examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` verified; baseline library hashes
      (`1eb89936…`/`7bf17d24…`), text/bss, heap/partition/load tables and gate
      captures archived.
- [x] `heap_probe`, `load_path`, `texture_stress`, `audio_smoke`,
      `basic_shapes`, `batch_check` build/run on Lane B; Lane A 32 MB
      baseline recorded.
- [x] Allocation caller/thread audit completed at T0 (RL_* counts per file,
      audio/libmeaudio/pspgu thread ownership, mixed-free `load_path:197`
      found).
- [x] P15-S5 (152) closed: profile interface (`PSP_COOKED_ONLY`/
      `PSP_COOKED_ASSETS`) and cooked hooks known.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, allocation audit and I/O trace.** On Lane B at `d1a211ca9` build current library; run `heap_probe`, `load_path`, `texture_stress`, `audio_smoke`; measure heap peak/free, partition free, load times, file open/read counts and sizes; audit `RL_MALLOC`/`RL_FREE` call sites and threads (main/audio/ME/libmeaudio/driver), size/alignment distribution; record `.text`/anchors. | `done` | baseline tables and allocation/thread audit archived; no code change | `/home/psp/evidence/p11s16/readiness-summary.md`, `readiness-{a,b}-*` |
| T1 | **PSP allocator layer with counting and alignment.** Implement `rlpsp_mem` (aligned alloc, size classes/slabs, stats/counters, leak/peak queries, optional poisoning/guards in debug switch); wire `RL_MALLOC/RL_CALLOC/RL_REALLOC/RL_FREE` under a documented default-off PSP switch with newlib as control; handle thread safety (lock/thread-local or per-thread arena) and realloc/free semantics exactly. | `done` | allocator probe on host/device passes alignment/size/realloc/free/thread tests; gates unchanged with switch off/on; heap peak/count data recorded; no deadlock in audio smoke | `src/platforms/rlpsp_mem.{c,h}`, `src/raylib.h` PSP mapping, `psp-tests/mem_probe`; host slab/control/guard PASS; device mem_probe PASS modes 0/1; heap_probe unchanged; `PSP_ALLOC=1` Lane A gates exact (`16e3726d…`, `b69830b8…`, showcase `1940d7a2…`) and loadcycle PASS 0/0 |
| T2 | **Load-scope and frame-scope arenas.** Add arena APIs (create/reset/destroy, alignment, peak/high-water, overflow detection) and integrate with the load path/cooked asset data where ownership is clear (level-scoped assets, file buffers, transient decode scratch); ensure individually freed raylib objects stay on the allocator; reset scopes at level change/frame end; keep fallback paths; measure heap/fragmentation/load. | `done` | 50× load/unload cycles leak 0; peak heap/fragmentation reduced or documented; audio smoke streams unaffected; gates unchanged | `rlpspArena*` + `rlpspMemSetLoadArena/LoadAlloc`; `load_path ARENA=1` both lanes arena used/peak 39,120 B, 0 overflows, reset 0, `arena_frees=2`; mem_probe 1000-cycle leak 0; cooked probe F 50× delta 0; frame-scope allocation already 0/frame (documented negative) |
| T3 | **Direct/aligned file I/O.** Review `pspLoadFileDataIo`/`LoadFileData` and stdio use; use aligned `sceIo` reads and reduce open/seek overhead (coordinate P15-S5 bundles/manifest); evaluate async prefetch only if measured beneficial and safe; keep callbacks, error returns and `PSP_LOAD_IO=0` fallback. | `done` | loaded bytes identical; load_time/file-open counts reduced; no new blocking/stall; fallbacks pass | `rcore_psp.c` open+lseek+64-B aligned buffer; `rlpsp_asset.c` cooked wave open+lseek+aligned PCM; `load_path` read_ttf ~1900–3514 vs 3088 baseline, read_png 972–1459 vs 1188 (noise), Lane A main_stall 185171→176095, read_png 12690→1729; `PSP_LOAD_IO=0` fallback PASS; cooked wave 3235→3259 µs, sound 5813→6016 µs (neutral residual) |
| T4 | **Gates, memory and stability.** Run `heap_probe`, `load_path`, `texture_stress`, `audio_smoke` all modes, `basic_shapes` 284/capture, `batch_check`, showcase/2D scene captures (unchanged), 50× cycles, audio thread safety/close, Lane A 32 MB boot/load (partition free ≥ baseline), `.text`/anchors and control→change→control timings. | `done` | all gates 0 diff; leaks 0; audio/thread tests pass; Lane A PASS | Lane B+A: blend PASS, `16e3726d…`, `b69830b8…`, 2D showcase `674d6721…` exact; texture_stress 16.703/16.702 ms; full audio matrix 0/0 peaks 2948/2948 & 1474/1474; 300 s `musicmix` soak blocks=26232 p95=0.031 0/0 slots peak=8; Lane A heap 786432/782336; `PSP_ALLOC=1` Lane A gates exact + loadcycle PASS; layout/anchors recorded |
| T5 | **Adoption, docs and close.** Adopt switches only on measured gain; document allocator/arena ownership rules, switches and stats in `memory-map.md` §7/§8/§11/§15, `environment.md` if needed, docs/recipes if a verified technique emerges; update Phase 11 page, task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | docs strict; evidence archived; decisions recorded; lanes free | `PSP_ALLOC=0` kept default (control wrappers + aligned alloc), `PSP_ALLOC=1` opt-in; `PSP_ALLOC_GUARD=0`; `PSP_LOAD_IO=1`; docs updated; evidence `/home/psp/evidence/p11s16/final-summary.md` |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `675d5cb04` + driver `b64` + libmeaudio `595b84f`: Lane B/A baselines archived (`heap_probe` weak heap total 786432/782336, largest 524288, mainFree 257696, REGRESS alloc/io 0/frame; `load_path` B main_stall 115848, read_png 1188, decode_png 12932, upload_png 7864, read_ttf 3088, font_raster 23902, font_atlas 49979 / A main_stall 185171, read_png 12690, font_atlas 75550; `texture_stress` 16.705 ms/59.9 fps; audio_smoke matrix from 154), RL_* call-site/thread audit pinned (counts per file; audio threads use stack/libmeaudio own heap; `raudio_psp.c` CPU fallback audit), mixed-free trap `load_path/main.c:197` (`recs` is `RL_MALLOC` from `GenImageFontAtlas`) and `raylib.h` app/library mapping decision pinned, `PSP_LOAD_IO`/stat+open facts pinned; commands corrected (lane install, fixtures, switch names); evidence `/home/psp/evidence/p11s16/readiness-summary.md`. Status → ready for implementation.
- 2026-12-25 — implemented T0–T5 on Lane B (primary) + Lane A (32 MB), driver `b64` unchanged. T1: `src/platforms/rlpsp_mem.{c,h}` counting/aligned slab allocator (16-byte aligned classes 32–1024 B from 8 KiB slabs, large/aligned via memalign, stats/peak/leaks, `PSP_ALLOC_GUARD` 8-byte canary, interrupt-suspended critical section), `raylib.h` routes default PSP `RL_*` to exported wrappers, `PSP_ALLOC` default 0 (newlib control), mixed-free `load_path:197` fixed to `RL_FREE`; host slab/control/guard PASS, device mem_probe PASS both modes incl. thread test (10k alloc/free 13,489 µs control vs 7,469 µs slab with intr lock), heap_probe identical (`total=786432/782336`, `largest=524288`, `mainFree=257696`, alloc/io 0/frame). T2: `RlpspArena` API + load-scope `rlpspMemSetLoadArena/LoadAlloc`, `load_path ARENA=1` reports used/peak 39,120 B, 0 overflows, reset 0, arena_frees=2 on both lanes; 1000-cycle leak 0; steady frame 0 alloc/frame (frame-scope negative). T3: `pspLoadFileDataIo` open-first + `sceIoLseek` + 64-byte aligned buffer, `PSP_LoadCookedWave` open+lseek+aligned PCM; Lane A main_stall 185171→176095 and read_png 12690→1729, Lane B read_ttf ~1900–3514 vs 3088 baseline while read_png 972–1459 is hostfs-noisy; cooked probe PASS FNV exact, cooked wave 3235→3259 µs / sound 5813→6016 µs (neutral residual), `PSP_LOAD_IO=0` fallback PASS, standard probe switch=0 PASS. T4: Lane A+B full audio matrix DONE 0 underruns/clips (peaks 2948/2948 & 1474/1474, music p95 0.034/0.049, loadcycle delta 0, lifecycle pass, trackchange DONE, ledger same), 300 s `musicmix` soak rows below, gates `blend_gate PASS`, `16e3726d…`, `b69830b8…`, 2D showcase `674d6721…` exact, Lane A 32 MB heap unchanged; CPU and cooked-only builds rc=0; `tools/psp-meaudio-build.sh` link audit 0 `ma_*`; final libs Lane A `9f955484…` / Lane B `77e1a643…` text 1,776,836/1,776,828 data 103,522 bss 4,909,444 (+7,952 text/+720 data/+56 bss vs 154). T5: default `PSP_ALLOC=0` (slab opt-in), docs updated; evidence `/home/psp/evidence/p11s16/final-summary.md`. Status → Closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| correctness | loaded bytes/return values and all command/load gate captures unchanged | cooked FNV `ccd8638f`/`0935e146` and font hash `d0969a7d` unchanged; raw probe A–G PASS; `basic_shapes 16e3726d…`, `batch_check b69830b8…`, 2D showcase `674d6721…` exact; blend PASS; `PSP_LOAD_IO=0` and standard switch=0 PASS | final |
| heap | peak/fragmentation and allocation count reduced, or documented; no leak; Lane A 32 MB free ≥ baseline | heap_probe boot/window identical (`786432`/`782336`, largest `524288`, mainFree `257696`, alloc/io `0/frame`); load arena moves 39,120 B of file buffers off the heap with 0 overflows; 1000-cycle and 50× cooked cycles delta 0; Lane A identical | final |
| load/I/O | `load_path`/`texture_stress` load time and file opens reduced (target ≥10 % or measured residual) | stat lookup removed (open+lseek, 1 open per load); Lane A main_stall −4.9 %, read_png −86 %, read_ttf −9.1 %; Lane B read_ttf −12 % to +14 % across runs (hostfs noise) while read_png is noise, main_stall neutral; cooked wave/sound +0.7 %/+3.5 % neutral residual | final |
| threads | no audio underruns/deadlock/close regression; thread-safe ownership | mem_probe device thread test PASS both allocator arms; Lane A+B audio matrix all modes 0 underruns/clips; lifecycle 10 cycles pass; loadcycle 50× delta 0 | final |
| layout | `.text`/anchors recorded per arm; no unresolved hot shift | final Lane B `77e1a643…`/Lane A `9f955484…`: text 1,776,828/1,776,836 (1,776,836), data 103,522, bss 4,909,444 (+7,952/+720/+56 vs 154); anchors from Lane A `basic_shapes.elf`: text 1,405,204 / data 103,884 / bss 2,253,280; `LoadFileData=0x17908`, `UnloadFileData=0x17a8c`, `LoadTexture=0xf84c8`, `LoadFont=0x9e2f8`; new `rlpspArenaAlloc=0x2340c`, `rlpspMalloc=0x2360c`, `rlpspFree=0x23878`, `rlpspAllocAligned=0x23928`, `rlpspMemLoadAlloc=0x23a3c` | final |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control (154) | Lane B `7bf17d24…` | heap_probe / load_path / texture_stress | heap, load ms, frame ms | boot 786432/782336, mainFree 257696; main_stall 115848, read_png 1188, read_ttf 3088, font_atlas 49979; 16.705 ms | readiness baseline |
| control (153) | Lane B `77e1a643…` `PSP_ALLOC=0` | heap_probe | heap / alloc | boot 786432/782336, largest 524288, mainFree 260328/257696, alloc=0 io=0/frame | identical to 154 |
| change (loader) | Lane B `77e1a643…` | load_path ctrl ×2 | main_stall / read_png / read_ttf | 118456/115669; 1459/972; 3514/1897 | open+lseek+64-B aligned; hostfs noise, read_ttf mostly better |
| change (arena) | Lane B `77e1a643…` | load_path ARENA=1 | arena used/peak/overflows, reads | 39120/39120/0, `arena_frees=2`, reset 0; read_png 1229, read_ttf 2856 | png+ttf from arena, reset safe |
| change (arena) | Lane A `9f955484…` | load_path ARENA=1 | arena used/peak, reads | 39120/39120/0; main_stall 176139 vs ctrl 176095; read_png 1919 vs 1729 | same behaviour |
| Lane A ctrl | Lane A `9f955484…` | load_path / heap_probe | main_stall/reads/heap | main_stall 176095 (185171 baseline), read_png 1729 (12690), read_ttf 3731 (4104), font_atlas 76683; heap 786432/782336, alloc=0 | 32 MB clean |
| allocator | Lane B `77e1a643…` | mem_probe device | tests / bench | PASS failures=0; 10k alloc/free 13,489 µs (control) | thread test ok, live=0 |
| allocator slab | Lane B `1c70e6c5…` `PSP_ALLOC=1` | mem_probe device | tests / bench | PASS failures=0; 10k alloc/free 7,469 µs; slab=49,152 B in probe | opt-in; intr lock |
| allocator slab gates | Lane A `f5855739…` `PSP_ALLOC=1` | basic/batch/showcase/loadcycle | hashes / cycles | `16e3726d…`, `b69830b8…`, showcase `1940d7a2…`; loadcycle 50× delta 0, 0 underruns/clips | gates unchanged with switch on |
| allocator host | host build | mem_probe slab/control/guard | tests | PASS all three; guard failures=1 after canary corrupt | host parity |
| cooked | Lane B cooked arm | cooked_media_probe switch=1 | PROBE A–G / G | PASS; wave 3259 µs (baseline 3235), sound 6016 µs (5813), font 84097 µs (85761) | FNV exact, 50× delta 0 |
| fallback | Lane B `PSP_LOAD_IO=0` | load_path | reads | main_stall 122487, read_png 2988, read_ttf 6567 | stdio/calloc PASS |
| audio | Lane A/B `9f955484…`/`77e1a643…` | audio_smoke matrix + ledger | underruns/clips/peaks/lifecycle | all DONE 0/0; peaks 2948/2948 & 1474/1474; music p95 0.034 ms B / 0.049 ms A; loadcycle delta 0; lifecycle pass; trackchange DONE; ledger stream_load 0/warmup 65552/after_600 0 | 300 s soak below |
| soak | Lane B `77e1a643…` | `audio_smoke MODE=musicmix COUNT=8 FRAMES=18000` | 300 s stability | measured=18000 p95=0.031 ms max=6.717 ms spikes=50 blocks=26232 underruns=0 clips=0 slots peak=8 allocs=8 frees=8 used=0 | 0/0 after 5 min |
| gates | Lane A/B | blend/basic/batch/2D-showcase/texture_stress | hashes / frame | blend PASS; `16e3726d…`; `b69830b8…`; showcase `674d6721…` (both runs exact to P7-S9 raw); texture 16.703 B / 16.702 A | Lane A showcase stable `1940d7a2…` |

## 8. Exit criteria

- [x] Allocator layer and scoped arenas are safe, thread-correct, leak-free,
      and measurably reduce heap peak/allocation churn on the load path (or
      record an exact negative). — probe PASS both modes/threads, 1000-cycle
      delta 0, load arena holds 39,120 B with 0 overflows; steady frame is
      already 0 alloc/frame so frame-scope gain is recorded as negative; slab
      arm is 1.8× faster than newlib wrappers in the microbench but stays opt-in.
- [x] Direct I/O reduces load time/open count with identical data and working
      callbacks/fallbacks. — stat lookup removed (open+lseek, aligned buffers),
      identical bytes/FNV/gates, `PSP_LOAD_IO=0` and switch=0 fallbacks PASS;
      Lane A read gain large, Lane B hostfs timing noisy and cooked loader neutral.
- [x] All gates, audio/thread stability, Lane A 32 MB, layout and docs checks
      pass; evidence archived; lanes free. — blend/basic/batch/showcase exact,
      Lane A+B audio 0/0, Lane A heap unchanged, link audit 0 `ma_*`, CPU and
      cooked-only builds rc=0, `mkdocs --strict` clean.

## 9. Result

Closed 2026-12-25. The default PSP build now routes `RL_MALLOC`/`RL_CALLOC`/
`RL_REALLOC`/`RL_FREE` through exported wrappers in `src/platforms/rlpsp_mem.{c,h}`
(`src/raylib.h` maps them under `PLATFORM_PSP`; a pre-defined macro still wins),
which keeps app and library ownership in lockstep. `PSP_ALLOC=0` remains the
default: newlib is the backing allocator, with counting statistics and
aligned allocation; `PSP_ALLOC=1` selects the counting 16-byte-aligned slab
allocator (classes 32..1024 B from 8 KiB chunks, large/aligned via memalign,
optional 8-byte canary under `PSP_ALLOC_GUARD=1`). Both arms share an
interrupt-suspended critical section (single-core PSP; no semaphore round-trip);
device mem_probe handshake, alignment, calloc, realloc, guard, arena, load-scope
and two-thread tests pass, with 1000-cycle and 50× cooked cycles showing zero
leak. The microbench used to compare allocator arms is 13,489 µs
(control wrappers) vs 7,469 µs (slab) for 10,000 alloc/free pairs, but the
slab arm stays opt-in because the default-heap numbers and gates are already
identical and no frame workload allocates per frame.

`RlpspArena` (`rlpspArenaInit/Alloc/AllocAligned/Reset/Used/Peak/Overflows`)
plus `rlpspMemSetLoadArena`/`rlpspMemLoadAlloc`/`rlpspMemIsArenaPtr` provide
O(1)-reset scopes. `LoadFileData`'s `pspLoadFileDataIo` and
`PSP_LoadCookedWave` now open first and size with `sceIoLseek` (dropping the
separate `sceIoGetstat` path lookup), read into 64-byte aligned buffers, and
`load_path ARENA=1` keeps the PNG/TTF stream buffers in a 64 KiB caller arena
(used/peak 39,120 B, 0 overflows, 2 no-op arena frees, reset to 0) while
individually owned raylib objects stay on the allocator. Lane A's slow hostfs
shows the clearest load gain (main_stall 185,171→176,095 µs; read_png
12,690→1,729 µs); Lane B hostfs timing is noisy (read_ttf 3,088→1,897–3,514;
read_png 972–1,459), and the cooked-wave/sound loader is neutral within noise
(3,235→3,259 / 5,813→6,016 µs) with identical FNV `ccd8638f`/`0935e146`.
`load_path:197` now frees `recs` with `RL_FREE`. All Lane A+B audio modes are
0 underruns/clips with peaks 2948/2948 and 1474/1474, lifecycle 10 cycles pass,
trackchange DONE, ledger unchanged, 300 s soak (18,000 frames, 26,232 blocks, p95 0.031 ms, 0 underruns/clips, slots peak 8); gates
`blend_gate PASS`, `16e3726d…`, `b69830b8…`, 2D showcase `674d6721…` (both runs
byte-identical to P7-S9 raw) and Lane A 32 MB heap are unchanged; CPU,
cooked-only and `PSP_LOAD_IO=0` arms build/run; `tools/psp-meaudio-build.sh`
reports 0 `ma_*`; final libs Lane A `9f955484…` / Lane B `77e1a643…` (text
1,776,836/1,776,828, data 103,522, bss 4,909,444). Evidence
`/home/psp/evidence/p11s16/final-summary.md` and `impl/`.

## 10. Follow-ups

- Audio fixed voice/stream memory/ownership integration is P9-S11 (154).
- 65,536 B `RlpspArena` + frame-scope arenas have no measured steady-frame win
  (profiles are already 0 alloc/frame); revisit per-level arenas only when an
  asset-heavy port shows load churn, using the `PSP_ALLOC=1` stats hook.
- The default stays `PSP_ALLOC=0`; re-evaluate `PSP_ALLOC=1` (slab + guard)
  if a future workload makes allocator metadata/fragmentation measurable.
- Combined hotpath adoption/headroom is P7-S14 (155).

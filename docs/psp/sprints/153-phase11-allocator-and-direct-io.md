# Sprint 153 (P11-S16) — PSP allocator, scoped arenas and direct asset I/O

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation](../phases/11-general-optimisation.md) |
| Sprint | P11-S16 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_LOAD_IO=1`, `PSP_AUDIO_BACKEND=meaudio` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | library rebuild per arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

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

**First action.** Run T0 on Lane B at `d1a211ca9`: verify driver `b63`, build
the default library and record sha256/`.text`/anchors; run `heap_probe`,
`load_path`, `texture_stress`, `audio_smoke` modes; measure partition free/
peak heap, file open/read counts and load times; add/enable a counting
allocator build or audit `RL_MALLOC` call sites/thread ownership; archive
before editing.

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
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p11s16_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

make -C psp-tests/heap_probe clean && make -C psp-tests/heap_probe NATIVE=1
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1
make -C psp-tests/profile/texture_stress clean && make -C psp-tests/profile/texture_stress NATIVE=1
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P11-S16 PSP allocator and asset I/O"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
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

- [ ] Lane A/B free; driver `b63` verified; baseline library hash, `.text`/
      anchors, heap/partition/free/load tables and gate captures archived.
- [ ] `heap_probe`, `load_path`, `texture_stress`, `audio_smoke`,
      `basic_shapes`, `batch_check` build/run on Lane B; Lane A 32 MB
      baseline recorded.
- [ ] Allocation caller/thread audit completed at T0 (main/audio/decoder/
      libmeaudio/libpspgu users and sizes).
- [ ] P15-S5 (152) profile interface known; if not landed, scope to the
      standard load path and re-baseline in P7-S14 (155).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, allocation audit and I/O trace.** On Lane B at `d1a211ca9` build current library; run `heap_probe`, `load_path`, `texture_stress`, `audio_smoke`; measure heap peak/free, partition free, load times, file open/read counts and sizes; audit `RL_MALLOC`/`RL_FREE` call sites and threads (main/audio/ME/libmeaudio/driver), size/alignment distribution; record `.text`/anchors. | `todo` | baseline tables and allocation/thread audit archived; no code change | `/home/psp/evidence/p11s16/t0-*` |
| T1 | **PSP allocator layer with counting and alignment.** Implement `rlpsp_mem` (aligned alloc, size classes/slabs, stats/counters, leak/peak queries, optional poisoning/guards in debug switch); wire `RL_MALLOC/RL_CALLOC/RL_REALLOC/RL_FREE` under a documented default-off PSP switch with newlib as control; handle thread safety (lock/thread-local or per-thread arena) and realloc/free semantics exactly. | `todo` | allocator probe on host/device passes alignment/size/realloc/free/thread tests; gates unchanged with switch off/on; heap peak/count data recorded; no deadlock in audio smoke | probe logs |
| T2 | **Load-scope and frame-scope arenas.** Add arena APIs (create/reset/destroy, alignment, peak/high-water, overflow detection) and integrate with the load path/cooked asset data where ownership is clear (level-scoped assets, file buffers, transient decode scratch); ensure individually freed raylib objects stay on the allocator; reset scopes at level change/frame end; keep fallback paths; measure heap/fragmentation/load. | `todo` | 50× load/unload cycles leak 0; peak heap/fragmentation reduced or documented; audio smoke streams unaffected; gates unchanged | probe logs |
| T3 | **Direct/aligned file I/O.** Review `pspLoadFileDataIo`/`LoadFileData` and stdio use; use aligned `sceIo` reads and reduce open/seek overhead (coordinate P15-S5 bundles/manifest); evaluate async prefetch only if measured beneficial and safe; keep callbacks, error returns and `PSP_LOAD_IO=0` fallback. | `todo` | loaded bytes identical; load_time/file-open counts reduced; no new blocking/stall; fallbacks pass | timings/logs |
| T4 | **Gates, memory and stability.** Run `heap_probe`, `load_path`, `texture_stress`, `audio_smoke` all modes, `basic_shapes` 284/capture, `batch_check`, showcase/2D scene captures (unchanged), 50× cycles, audio thread safety/close, Lane A 32 MB boot/load (partition free ≥ baseline), `.text`/anchors and control→change→control timings. | `todo` | all gates 0 diff; leaks 0; audio/thread tests pass; Lane A PASS | evidence |
| T5 | **Adoption, docs and close.** Adopt switches only on measured gain; document allocator/arena ownership rules, switches and stats in `memory-map.md` §7/§8/§11/§15, `environment.md` if needed, docs/recipes if a verified technique emerges; update Phase 11 page, task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | docs strict; evidence archived; decisions recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| correctness | loaded bytes/return values and all command/load gate captures unchanged | — | — |
| heap | peak/fragmentation and allocation count reduced, or documented; no leak; Lane A 32 MB free ≥ baseline | — | — |
| load/I/O | `load_path`/`texture_stress` load time and file opens reduced (target ≥10 % or measured residual) | — | — |
| threads | no audio underruns/deadlock/close regression; thread-safe ownership | — | — |
| layout | `.text`/anchors recorded per arm; no unresolved hot shift | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | heap_probe, load_path, texture_stress, audio_smoke | heap peak/free, load ms, opens, captures | | |
| change | | heap_probe, load_path, texture_stress, audio_smoke | heap peak/free, load ms, opens, captures | | allocator/arenas/io |
| control again | | heap_probe, load_path, texture_stress, audio_smoke | heap peak/free, load ms, opens, captures | | |

## 8. Exit criteria

- [ ] Allocator layer and scoped arenas are safe, thread-correct, leak-free,
      and measurably reduce heap peak/allocation churn on the load path (or
      record an exact negative).
- [ ] Direct I/O reduces load time/open count with identical data and working
      callbacks/fallbacks.
- [ ] All gates, audio/thread stability, Lane A 32 MB, layout and docs checks
      pass; evidence archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Audio fixed voice/stream memory/ownership integration is P9-S11 (154).
- Combined hotpath adoption/headroom is P7-S14 (155).

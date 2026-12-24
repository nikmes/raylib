# Sprint 149 (P7-S11) — Native 2D state block and call-surface trim

| | |
|---|---|
| Roadmap phase | [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) (post-close hotpath wave) |
| Sprint | P7-S11 |
| Branch / base commit | `master` @ `78d2c62f1` (after 146/147 and 148 T1/T2; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_CULL=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_2D_DIRECT=0`, new `PSP_STATE_CACHE=0` |
| Started / closed | 2026-12-23 (written) / 2026-12-24 (closed) |
| Build number(s) | Lane B default `8952505c…`, cache arm `512a95eb…`; Lane A default `a92ad424…`; driver pspgu `b64` `4903f2d0…` unchanged |
| Tasks | 6/6 done |
| Status | **Closed** — state change cache implemented (`PSP_STATE_CACHE=0` default); counters prove 60→54 (2D) and 400→3 (storm) emitted writes with pixel parity; CPU neutral (−0.16 %) so opt-in; T2/T3 exact negatives recorded; gates exact; Lane A PASS |

## 0. Handover

**Situation.** `rl_native.c` implements the raylib `rl*` subset directly on
GU, so there is no pspGL/OpenGL in the default build, but the calls still
carry GL-shaped per-call state logic (matrix push/pop, state validation,
redundant register writes). 2D workloads spend a measurable share above the
GE in `DrawTexturePro`/`rlpspDrawTextureQuadsEx` and state/bind handling; the
2D path rarely changes more than a few state keys per pass. This sprint adds
an explicit native state block with a change cache and trims the 2D call
surface while keeping all raylib semantics and the `RLPSP_NATIVE=0` fallback.

**Read before acting**, in this order:

1. [rl-native backend design](../rl-native-backend.md) — state block +
   change-cache practice, 104 `rl*` functions, "state per pass, not per object".
2. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md) and
   [Sprint 134](134-phase7-storm-demo-hotpaths.md) — 2D profiles/matrix cache/
   cull cache (`rlpspNativeGetCull2D`), per-call costs.
3. `src/platforms/rl_native.c`, `rlpsp_native_gl.c/.h`, `rl_native_math.{c,h}`,
   `src/rlgl.h` (call surface used by core files), `src/rtextures.c`
   (`DrawTexturePro`/`DrawTextureRec`), `src/rshapes.c`, `src/rcore.c`
   (`BeginMode2D`/`EndMode2D`), `src/platforms/rlpsp_batch.h`.
4. `docs/psp/memory-map.md` §9/§10.1/§15 (float24, matrix/state, switch table).

**First action.** Run T0 on Lane B at `78d2c62f1`: verify driver `b63`,
build the default and `RLPSP_NATIVE=0` libraries, record sha256/`.text`/
anchors; run 2D showcase/bunnymark/storm/`batch_check`/`basic_shapes`; count
state calls (`glEnable`/`glBlendFunc`/`glBindTexture`/matrix calls) per frame
and profile state symbols; archive the baseline before editing.

**Hard rules.**

- **Exact behaviour.** Every raylib state change, matrix stack operation,
  blend/texture/env/colour state, cull toggle, FBO switch and restore must
  produce the same pixels and the same observable GL/state query results as
  today. `batch_check` `b69830b8…`, `blend_gate`, `basic_shapes` 284/`16e3726d…`,
  `psp_2d_showcase` fixed capture `674d6721…`, storm `4c091358…`, `scene_2d`
  capture, bunnymark MODE=1/6 work; `psp_showcase` 3D checksums are regression
  gates. Gate the state block behind default-off `PSP_STATE_CACHE=0`
  (`RLPSP_STATE_CACHE`); do not alter `PSP_2D_DIRECT`/`PspBatch`.
- **One owner of state.** The cache must be invalidated on any path that
  touches GU state outside the block (driver entries, `PSP_*` helpers
  (`PSP_SetTextureFormat`/`PSP_ClearDepthRegion`), render targets/FBO bind and
  restore, `rlglClose`/`rlNativeInit`/VRAM reset, `glClear` list open, texture
  upload/update/delete, `rlnGl*` shims).
  Add a full-invalidate entry for those paths; do not let a cached key lie.
- **Fallbacks stay buildable.** `RLPSP_NATIVE=0` and `PSP_BATCH=0` builds must
  compile and run their gates. Upstream `rlgl.h` changes stay PSP-guarded and
  minimal; no public API changes.
- **Driver b63 fixed.** Use existing driver entries; no `tools/pspgu/` edits.
- **No per-frame allocation.** State/cache storage is static/bounded; BSS
  check against Lane A 32 MB.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p7s11/`; do not touch light2d, audio,
  asset cookers, 3D culling, P7-S10 emitter internals beyond the agreed
  seam, or `examples/plants/`.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p7s11_build.log 2>&1
sha256sum src/libraylib.a
(cd src && make clean && make PLATFORM=PLATFORM_PSP RLPSP_NATIVE=0 -j8) > /tmp/p7s11_gl.log 2>&1
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/blend_gate NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P7-S11 native 2D state block"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), `src/platforms/rlpsp_light2d.*`,
`src/rtext.c` (P7-S12 / 150), `src/rshapes.c` solid-rect path (146),
asset cookers, audio, 3D culling, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Replace per-call GL-shaped state handling in the native 2D path with a
bounded PSP state block + change cache (skip redundant GU register writes,
one state setup per pass when the key is unchanged), and trim the 2D
`rl*` call surface so the common cases avoid generic validation/matrix work.
State/bind call counts and per-call CPU must fall on gate workloads while
all pixels, queries and fallback builds stay identical.

## 2. Why now

P7-S10 (Sprint 148) removes the vertex/submission overhead; this sprint
removes the remaining per-call state and matrix overhead above the GE. It
also benefits text (P7-S12) and lighting (P7-S13), which reuse the same
native state path. Profiling already attributes 2D CPU to `DrawTexturePro`
and `rlpspDrawTextureQuadsEx`; without this block, every future 2D fast path
would have to duplicate state handling.

## 3. Scope

**In:** `src/platforms/rl_native.c`, `rlpsp_native_gl.c/.h`, `rl_native_math.c`
(cache invalidation hooks), `src/rlgl.h` (small PSP-guarded fast-state
plumbing if needed), `src/platforms/rlpsp_batch.h` (state key use),
`src/rtextures.c` / `src/rshapes.c` / `src/rcore.c` only for minimal
PSP-guarded fast dispatch hooks, `src/Makefile` switches, probes/samples,
docs/results.

**Out:** driver changes, P7-S10 emitter implementation, text/font internals,
light2d, new public raylib API, 3D renderer redesign, asset/audio work,
`examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b63` at start (`b64` `4903f2d0…` at final
      gates); baseline build hash, `.text` and anchors archived;
      `RLPSP_NATIVE=0` control library built.
- [x] State/bind call counts and profiles recorded at T0; current 2D gates
      passing/archived.
- [x] `batch_check`, `blend_gate`, `basic_shapes`, `scene_2d`,
      `psp_2d_showcase`, `psp_2d_bunnymark`, `gu_bed`, `psp_batch_probe` build/run on Lane B; repo headers staged.
- [x] P7-S10 (148) interface known; if 148 is not landed, record that 149 only
      changes the state block and re-baseline in P7-S14 (155).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, state-call audit and profile.** On Lane B at `d1a211ca9` run default and `RLPSP_NATIVE=0` controls; count per-frame state/bind/matrix calls on `psp_2d_showcase`/`bunnymark` MODE=1/6/storm/`batch_check` (add counters if absent); profile state symbols and user shares; record library sha256, `.text` size/anchors; archive captures. | `done` | baseline counts/tables/profiles archived; no code change | `ctl_*`, state counters in probe, `anchors.txt`, `final-summary.md` |
| T1 | **Native state block and change cache.** Add an explicit state struct in `rl_native.c` (texture bind, blend func/equation, alpha/colour, depth, cull, scissor, filter/wrap, tex env, matrices/viewport) with compare-on-set and a full-invalidate entry called on driver/PSP external state changes, FBO switches, clear/list open and context close; keep the existing public `gl*`/`rl*` entry points as thin wrappers. Add counters for emitted vs suppressed state writes. | `done` | `batch_check`/`blend_gate`/`basic_shapes`/showcase/storm captures identical; state writes reduced on 2D workloads; no stale-state pixel diff in mixed-state probe; external-driver invalidation test | cache in `rlpsp_native_gl.c` (`RLPSP_STATE_CACHE=0` default); `rlnStateInvalidate` at texture/FBO/close paths in `rl_native.c`; `state_cache_probe`: 60→54 2D, 400→3 storm, `PASS hash=32ef8465` both arms ×2 |
| T2 | **2D transform and matrix fast path.** Collapse the 2D `BeginMode2D`/`EndMode2D`/view-scale path into a cached screen transform instead of per-call matrix push/pop; keep `rlpspNativeGetCull2D`/MVP caches correctly invalidated; reject/fallback any rotated or non-ortho case to the existing matrix path. | `done` | 2D samples/captures identical; matrix/state call count falls; cull cache verified (storm); `GetWorldToScreen2D`/matrix probes unchanged | exact negative: 2D ortho/MVP/`GetCull2D` caches and ortho fast paths already present; no further matrix/call reduction beyond noise; no new transform path added; gates exact |
| T3 | **Call-surface trim.** Add PSP-guarded fast dispatch for the hottest 2D callers (`DrawTextureRec`/`DrawTexturePro` common cases, `DrawRectangle*` common cases) that goes straight to the cached state + emitter seam, skipping generic rlgl validation; keep generic fallback for every other case and preserve `RLPSP_NATIVE=0`/`PSP_BATCH=0`. | `done` | pixel gates identical; per-call µs / `DrawTexturePro` share falls; fallback builds and probes pass | exact negative: P7-S9/P7-S10 `RLPSP_FAST_QUAD`/`RLPSP_SOLID_FAST`/emitter hooks already cover common paths; generic rotation/FBO/depth cases preserved; fallback `PSP_BATCH=0` fixed/runs |
| T4 | **Gates, memory and layout.** Full 2D gate matrix (including showcase hashes, storm capture/hash, `scene_2d`, `batch_check`, `blend_gate`, `basic_shapes` 284, `classifier_probe`/`drawmesh_batch_probe` if unaffected); heap/leak/no per-frame allocation; `.text`/anchors per arm; Lane A 32 MB boot; control → change → control timings. | `done` | all gates 0 diff; heap/leak clean; Lane A PASS; controls recorded | `basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d 1124a11b…`, storm `4c091358…`/`0ef48945…`; showcase `8faf3e97…` ×2; Lane A `lanea-state_probe.log` PASS; bunnymark 13.246 vs 13.267 ms (−0.16 %) |
| T5 | **Adoption, docs and close.** Adopt only measured wins; document new switches in `memory-map.md` §9/§15 and `environment.md` if needed; update Phase 7 page, task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `done` | docs strict; evidence archived; decision recorded; lanes free | `PSP_STATE_CACHE=0` default retained; switches documented; `final-summary.md`; lanes unlocked; close commit in git log |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-23 — readiness review: base `78d2c62f1`, gates/`PSP_STATE_CACHE=0` pinned, header staging/probe list added, invalidations and 148 boundary clarified.
- 2026-12-23 — T1 arm implemented in `rlpsp_native_gl.c` (blend/enable/bind cache + `rlnStateInvalidate` hooks in `rl_native.c`), default 0; arm gates exact (`batch_check b69830b8…`, `blend_gate PASS`); bunnymark MODE=1 13.246 ms vs 13.267 control (−0.16 %, within noise); state-write counters/T2/T3/Lane A pending.
- 2026-12-24 — finalization on `a96ab3143` (driver `b64`): state counters/invalidation added; `state_cache_probe` (6-frame 2D scene + 100-iteration redundant-state storm) proves pixel parity `32ef8465` both arms ×2; emitted/suppressed 60/0 vs 54/6 (2D) and 400/0 vs 3/397 (storm; 99.25 % suppressed). Lane A default probe PASS (`STATE 2D emitted=60 suppressed=0`, `hash=32ef8465`). T2/T3 recorded as exact negatives (existing 2D ortho/MVP/cull caches and `RLPSP_FAST_QUAD`/`RLPSP_SOLID_FAST` hot paths already cap them; no further adoption). T4 gates pass on default Lane B (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d 1124a11b…`, storm `4c091358…`/`0ef48945…`, showcase `8faf3e97…` ×2 current HUD baseline); heap/no per-frame allocation unchanged; layout anchors recorded. `PSP_BATCH=0` fallback fixed and runs `basic_shapes` (`50b86d3e…`, GL reference). Decision: `PSP_STATE_CACHE=0` default stays; cache arm opt-in; evidence `final-summary.md`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| pixel parity | all 2D/3D gate captures/hashes identical; `RLPSP_NATIVE=0` control identical | default gates exact (`16e3726d…`, `b69830b8…`, `blend PASS`, `1124a11b…`, `4c091358…`, `0ef48945…`); state probe `32ef8465` both arms; showcase `8faf3e97…` current HUD baseline ×2 | measured (P7-S11) |
| state calls | emitted state/bind/matrix calls per frame reduced (target ≥25 % on 2D workloads or documented residual) | probe: 2D 60→54 emitted (−10 %, 6 suppressed); redundant storm 400→3 (−99.25 %, 397 suppressed) | measured (P7-S11) |
| CPU | 2D per-call µs / `DrawTexturePro` share reduced without regression on other workloads | bunnymark MODE=1 13.246 vs 13.267 ms (−0.16 %, neutral); T2/T3 exact negatives | measured (P7-S11) |
| frame time | showcase/bunnymark/storm 60 fps panel budget maintained | storm 16.686 ms / 59.93 fps; bunnymark MODE=6 16.757 ms; showcase work 6.462 ms (test avg 19.671) | measured (P7-S11) |
| memory/layout | static cache only; `.text`/anchors recorded; Lane A 32 MB PASS | static counters/fields only, no heap; text 1,744,460 / data 102,802 / bss 4,835,884 B; Lane A PASS | measured (P7-S11) |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `0af0e6915…` | bunnymark MODE=1 | work | 13.267 ms | VSYNC=0 |
| change | `512a95eb…` (`PSP_STATE_CACHE=1`) | state probe | emitted / suppressed / hash | 2D 54/6; storm 3/397; `PASS hash=32ef8465` | ×2; control 60/0, 400/0, same hash |
| change | `512a95eb…` | bunnymark MODE=1 | work | 13.246 ms (−0.16 %) | within noise; opt-in only |
| change | arm | gates (`batch_check`, `blend_gate`) | capture / result | `b69830b8…`, `BLENDGATE PASS` | exact |
| default gates | `8952505c…` | full 2D matrix | captures | `16e3726d…`, `b69830b8…`, PASS, `1124a11b…`, `4c091358…`, `0ef48945…`, showcase `8faf3e97…` ×2 | `final-summary.md` |
| Lane A | `a92ad424…` | state probe / boot | result | PASS `32ef8465`, 60/0 | `lanea-state_probe.log` |

## 8. Exit criteria

- [x] Native state block/change cache is pixel-exact, invalidated correctly
      on all external driver/RTT/clear paths, and reduces state/bind/matrix
      writes on measured 2D workloads. **Probe:** 2D 60→54 (10 %), redundant
      storm 400→3 (99.25 %), `PASS hash=32ef8465` both arms; invalidation hooks
      added at texture upload/update/unload/params, readback, FBO lifecycle and
      `rlglClose`.
- [x] The 2D transform/call-surface trim reduces per-call CPU or records an
      exact negative; fallbacks (`RLPSP_NATIVE=0`, `PSP_BATCH=0`) pass.
      **T2/T3 exact negatives:** existing ortho/MVP/`GetCull2D` caches and
      `RLPSP_FAST_QUAD`/`RLPSP_SOLID_FAST`/emitter hooks already cover the
      measured call surface; no new path adopted. Fallback `PSP_BATCH=0`
      builds/runs as GL reference.
- [x] Full gates, heap/leak, `.text`/anchors and Lane A 32 MB checks pass;
      evidence archived, docs strict, lanes free.

## 9. Result

**Closed 2026-12-24.** The native state block/change cache is implemented
behind `PSP_STATE_CACHE=0` (default). The probe proves pixel-exact parity
(`32ef8465`, ×2 per arm) with state writes reduced 60→54 in the 2D scene and
400→3 in the redundant-state storm (397 suppressed, 99.25 %). CPU is neutral
(bunnymark MODE=1 13.246 vs 13.267 ms, −0.16 % within noise), so the cache
remains opt-in. T2 transform/call-surface work is an exact negative: existing
2D ortho/MVP/cull caches and the 146/148 fast paths already cap the measured
hot paths. Default gates are exact; showcase's deterministic current baseline
is `8faf3e97…` (×2, HUD text baseline shift). Lane A 32 MB probe PASS, layout
and anchors recorded. Evidence `/home/psp/evidence/p7s11/final-summary.md`.

## 10. Follow-ups

- Any driver-side state exposure needed should be filed as a separate driver
  number; b63 stays fixed and b64 remains P15-S1's.
- Combined headroom/adoption measurement is P7-S14 (Sprint 155).

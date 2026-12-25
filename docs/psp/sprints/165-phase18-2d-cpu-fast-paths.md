# Sprint 165 (P18-S1) — 2D CPU fast paths and bulk emission

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S1 |
| Branch / base commit | `master` @ `1c1496c88` (Sprint 164 closed); native libraries Lane B `55d1ef03…` (3,706,994 B) / Lane A `db1e557a…` (3,705,978 B), `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…`; all builds native PSPGU |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | one library build per arm; record `libraylib.a` sha256 and gate captures |
| Tasks | 0/6 done |
| Status | **Open** — written, not started |

## 0. Handover

**Situation.** raylib-psp's native 2D path is batched and gate-clean, but the per-primitive API
still dominates CPU on submission-heavy scenes: bunnymark MODE=1 7,000 sprites costs 13.38 ms work
(`DrawTexturePro` 60.3 %, app loop 30.1 %, `rlpspNativeGetCull2D` 5.3 % of user samples); storm
street work 9.15 ms with `DrawRectanglePro` 49.5 % of user; `psp_2d_showcase` work 6.48 ms with libm
trig 62 % of user. The library already has a fast bulk entry (`rlpspDrawTextureQuadsEx`) and an
additive sorted API (`PspBatch`) in `src/platforms/rlpsp_2d.h`, but ordinary raylib calls still pay
per-call wrapper/cull/math overhead and there is no bulk solid-rectangle API.

**Read before acting**, in this order:

1. [Phase 18](../phases/18-cpu-efficiency/index.md) — adoption rule (no FPS gate).
2. [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md), especially Sprint 146
   (solid rect/light), 147 (text/upload), 148 (direct emitter/PspBatch), 149 (state cache), 150
   (text emitter), 151 (light batching) and 155 (combined profile/headroom).
3. `/home/psp/evidence/p7s14/final-summary.md` — profile table, headroom, residuals; fresh
   `/home/psp/evidence/p17s1/bunny-m{1,6}.log` — same-scene per-sprite vs bulk A/B.
4. `src/rtextures.c` (`DrawTexturePro` fast path ~5146), `src/rshapes.c` (`DrawRectangle`,
   `DrawRectanglePro`, circle/arc/ellipse/ring/polygon loops, `DrawCircleGradient` ~1776),
   `src/platforms/rl_native_math.{c,h}` (`rlpspNativeGetCull2D` ~206), `src/platforms/rlpsp_2d.{c,h}`
   (`rlpspDrawTextureQuadsEx` ~207, `PspBatch` ~38), `src/platforms/rlpsp_batch.h`
   (`rlpspDrawQuad`, `RLPSP_BATCH_CAP`, `RLPSP_ALTERNATION_BUDGET`), `src/platforms/rcore_psp.c`
   (`rlPspBatchFlush`).
5. Samples: `psp-tests/samples/psp/psp_2d_bunnymark/main.c` (MODE=1/6, QB_ARM),
   `psp-tests/samples/psp/psp_2d_storm_street/main.c` (`tr`/`vr`/`DrawRectangle*` usage),
   `psp-tests/samples/psp/psp_2d_lights/main.c`, `psp-tests/samples/psp/psp_2d_showcase/main.c`.

**First action.** Run T0: rebuild/record a Lane B baseline with the current default library; run
bunnymark MODE=1 (7,000, VSYNC=0), storm 120, lights 4, 2D showcase 300; save logs/captures and
profile user/work numbers in `/home/psp/evidence/p18s1/`.

**Hard rules.**

- **Native PSPGU only** (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver `b64`).
- **No FPS gate.** Adopt on CPU (`work` ms, user samples/call counts) and load/memory reduction;
  FPS may stay flat or move either way on GE/vsync-bound scenes and is recorded only as context.
- **Correctness gate remains.** Captures/gates must be pixel-identical (`basic_shapes 16e3726d…`,
  `batch_check b69830b8…`, `blend_gate PASS`, `scene_2d`, `psp_2d_showcase` etc.) unless a
  deliberate visual delta is recorded and approved; draw order and state semantics must not change.
- **No per-sprite regression on small scenes.** Fast paths must not add memory/instructions where
  they do not help; batch APIs are additive and preserve current default results.
- **Galaga stays local-only** (`/home/psp/galaga-psp`); no third-party assets in this repo.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check                       # b64 4903f2d0…
make -C src clean && make -C src PLATFORM=PLATFORM_PSP -j8
sha256sum src/libraylib.a
make -C psp-tests/samples/psp/psp_2d_bunnymark clean
make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 MODE=1 COUNT=7000 FRAMES=120 VSYNC=0 -j8
make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 MODE=6 QB_ARM=1 COUNT=7000 FRAMES=120 VSYNC=0 -j8
make -C psp-tests/samples/psp/psp_2d_storm_street NATIVE=1 FRAMES=120 VSYNC=1 -j8
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1 -j8
make -C psp-tests/psp_batch_probe NATIVE=1 -j8
```

**Do not touch.** Driver/GE logic in `tools/pspgu/` (driver stays `b64`), audio (`raudio*`,
libmeaudio), upstream desktop paths, non-native GL builds; load/text/format/timing work belongs to
sprints 166–167.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Ordinary raylib 2D draw calls and the new bulk sprite/solid-rectangle APIs consume measurably less
CPU at the same pixels and scene geometry: `psp_2d_bunnymark` MODE=1 work/user time and
`DrawRectanglePro`/shape-heavy work fall versus the Sprint 164 baseline, with a documented
same-scene bulk-vs-per-call gap and optional sample adoption; **no FPS increase is required.**

## 2. Why now

Phase 7 and Sprint 155 closed the large architectural wins and left these named residuals:
per-sprite `DrawTexturePro` + app loop (91 % of user in bunnymark MODE=1), `DrawRectanglePro`
(49.5 % of storm user), libm trig (62 % of showcase user). They are the largest remaining CPU
costs across ordinary 2D apps; fixing them improves headroom, responsiveness and battery without
needing a higher frame rate.

## 3. Scope

**In:** `src/rtextures.c`, `src/rshapes.c`, `src/platforms/rl_native_math.{c,h}`,
`src/platforms/rlpsp_2d.{c,h}`, `src/platforms/rlpsp_batch.h`, `src/platforms/rcore_psp.c`,
`src/raylib.h` (additive PSP APIs only), `psp-tests/psp_batch_probe`, the 2D performance samples
(`psp_2d_bunnymark`, `psp_2d_storm_street`, `psp_2d_lights`, `psp_2d_showcase`) for A/B and safe
adoption, docs/evidence.

**Out:** driver/GE changes; text formatting/timing/default font (166); load/cooked probe/memory
BSS (167); 3D/compiler/VFPU trig policy rollout (168); upstream API semantics changes; committing
third-party code/assets.

## 4. Preconditions

- [ ] Lane B free; pspgu `b64` (`4903f2d0…`); default library installed and hash recorded; all
      builds native PSPGU.
- [ ] Baseline logs/captures refreshed for bunnymark MODE=1/6, storm 120, lights 4, showcase 300,
      batch probe, gates (`basic_shapes`, `batch_check`, `blend_gate`).
- [ ] Existing rejected arms recorded (`PSP_2D_DIRECT=0`, `PSP_STATE_CACHE=0`) and not silently
      reintroduced.
- [ ] T0 baseline archive written under `/home/psp/evidence/p18s1/` before edits.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, per-call audit and profile.** Record work/user samples/call counts for bunnymark MODE=1/6, storm, lights, showcase; capture gate hashes; measure the per-primitive call cost (`DrawTexturePro`, `DrawRectangle`, `DrawRectanglePro`, cull getter) and shape-loop trig counts. | `todo` | baseline archive complete; `DrawRectanglePro`/cull shares confirmed against current library | `/home/psp/evidence/p18s1/t0-baseline.md` |
| T1 | **Cull and wrapper fast paths.** Move/cache the affine cull getter (`rlpspNativeGetCull2D`) so the common 2D path is inline/fast on `RLPSP_NATIVE`; add an identity-transform fast path (skip four multiplies when `m0=m5=1, m12=m13=0`); add direct PSP fast paths in `DrawRectangle`/`DrawRectangleRec` so they do not chain through `DrawRectangleV`/`DrawRectanglePro`; keep rotated/FBO/3D behaviour and state side effects identical. | `todo` | gates/captures exact; bunnymark/storm/lights per-call CPU or `work` decreases; no regression in `batch_check`/`scene_2d` | diff, profile/logs |
| T2 | **Bulk solid-rectangle and public bulk sprite API.** Add an additive public bulk solid-rect entry (for example `PSP_DrawSolidRects(const Rectangle *dst, const Color *colors, int count, Color tint)` backed by the shapes texture and the pinned 2D run, with a batch fallback) and a documented public wrapper for `rlpspDrawTextureQuadsEx` (or expose it in `raylib.h`/PSP header); preserve draw order/flush rules with ordinary calls and chunk above capacity; add parity probes (mixed order, tints, chunk edges, alpha) and measure 7,000-rect/7,000-sprite CPU vs per-call loops. | `todo` | pixel parity PASS vs per-call calls; bulk sprite/solid-rect CPU `work` lower than per-call; API misuse-safe | `psp_batch_probe`/new probe logs, captures |
| T3 | **Shape trig fast path.** Replace repeated libm `sinf`/`cosf` in `rshapes.c` circle/arc/ellipse/ring/polygon loops and rotated-rectangle paths with a precomputed unit-circle table and/or `PSP_SinCos` (VFPU) incremental rotation; keep exact behaviour behind a switch if any edge pixel moves; measure `psp_2d_showcase` and a shape-heavy synthetic (`DrawCircleGradient`/circle/ring counts). | `todo` | shape-heavy CPU `work`/user decreases; captures exact or documented opt-in delta; no FPS gate | profile, capture hashes |
| T4 | **Adopt in hot samples where order permits.** Use the bulk paths in `psp_2d_bunnymark` (existing MODE=6/`QB_ARM` parity) and, where draw order allows, batch storm's `tr`/`vr` rectangle layers or a dedicated storm arm; do not change scene pixels or app semantics; record the CPU delta. | `todo` | sample captures/gates same; storm/bunnymark CPU decreases; measured with and without bulk | sample logs/captures |
| T5 | **Validation, docs and close.** Run full gates/probes/Lane B; record work/user/draw counts; update Phase 18 page, memory-map §15 switch/API table, sample/API docs; `mkdocs build --strict`; commit/push; lanes unlocked; archive evidence. | `todo` | docs strict; commit pushed; all gates exact; no FPS gate used | commit, `/home/psp/evidence/p18s1/` |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| correctness | captures/gates pixel-identical (or deliberate delta recorded) | — | — |
| bunnymark MODE=1 CPU | `work`/user lower than 13.38 ms baseline (no FPS target) | — | — |
| storm/lights CPU | `DrawRectanglePro` share and/or `work` lower; FPS may stay flat | — | — |
| shape trig CPU | showcase/shape-heavy `work` lower; opt-in `TRIG_VFPU` parity recorded | — | — |
| bulk API | parity exact; CPU per 7k sprites/rects lower than per-call | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | bunnymark 7k MODE=1 | work/avg/gudraws | 13.377 / 13.455 ms / 720 | T0 |
| baseline | Lane B `55d1ef03…`, b64 | bunnymark 7k MODE=6 bulk | work/avg/gudraws | 7.749 / 11.767 ms / 360 | T0 |
| baseline | Lane B `55d1ef03…`, b64 | storm 120 | work/user/DrawRectanglePro | 9.148 ms / 47.6 % / 49.5 % | p7s14 |
| baseline | Lane B `55d1ef03…`, b64 | showcase | work / trig user | 6.478 ms / 62 % | p7s14; TRIG 5.085 ms |
| change | | | | | |

## 8. Exit criteria

- [ ] Cull/wrapper fast paths adopted and gates exact; CPU cost measured lower in
      bunnymark/storm/lights; no FPS requirement.
- [ ] Bulk sprite and bulk solid-rect APIs implemented, documented and parity-clean; CPU per run
      lower than per-call equivalents; chunk/state/order tests pass.
- [ ] Shape trig fast path adopted (or opt-in with recorded delta) and shape/showcase CPU measured
      lower; pixel differences (if any) documented.
- [ ] At least one hot sample adopts a bulk path with measured CPU reduction and identical pixels.
- [ ] Evidence, docs and commit complete; lanes free; `mkdocs build --strict` PASS.

## 9. Result

_Not implemented yet._

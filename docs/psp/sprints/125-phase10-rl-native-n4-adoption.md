# Sprint 125 (P10-S50) — N4: the adoption decision

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S50 |
| Branch / base commit | `master` @ `cab5d5c09`; driver pspgu `b53` |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | library build default **only if adopted**; GL stays reproducible behind one flag |
| Tasks | 0/6 |

## 0. Handover

**Why this sprint.** N1, N2 and N3 are closed: 2D and 3D parity, the six RTT modes, cooked and 5650
parity, the 16/400-cube showcase, 284/613 and zero `gl*` entry points. `RLPSP_NATIVE` is still an opt-in
build. N4 is the design's last step: run the complete gate set and decide whether the native backend
becomes the default.

**The one negative, and why it is not yet a CPU number.** The 400-cube showcase reads:

- GL: `STAT avg=33.618 fps=29.7`, `SPLIT work=28.296 swap=5.323`
- native: `STAT avg=41.896 fps=23.9`, `SPLIT work=41.896 swap=0.000`

The native `SPLIT` is not comparable: `WRAP_GU_ONLY` compiles out the `eglSwapBuffers` wrapper
(`psp-tests/bunnymark/psp_counters.c:95-110` is inside the `#if !WRAP_GU_ONLY` block), so the native frame
counts the vsync wait as work. At 16 cubes both builds are equal (16.78 ms). The first task is to make the
swap instrument identical, then compare **work**, not `avg` — a frame that slips one vblank moves `avg`
by 16.7 ms with no CPU change.

**What "adopt" means mechanically.** It is a build-default change, not an opinion:

- `src/Makefile` currently selects native with `ifdef RLPSP_NATIVE`, which is true even for
  `RLPSP_NATIVE=0`; a default flip needs `RLPSP_NATIVE ?= 1` and `ifeq ($(RLPSP_NATIVE),1)`, with `0`
  building the GL control.
- Sample/probe Makefiles use `ifdef NATIVE`; the default flip needs `NATIVE ?= 1` there too, with an
  explicit exception list for probes that call GL directly (`gu_array_probe`, `normal8_probe`,
  `triangle_probe`, the raw-GU beds, `ge_probe`, `gu_state_probe`, `gu_tex_probe`, `gu_window`, `qb_probe`,
  `clip_probe`, `clear_probe`, `upload_*`, `tex_residency` if it uses GL, and any other direct-GL binary).
- The GL build must stay one flag away: `RLPSP_NATIVE=0` + `NATIVE=0` rebuilds the control and its gates.
- `scripts/ci-local.sh`, the bench scripts and the docs that name link lines must agree with the default.

**Read before acting.** `docs/psp/rl-native-backend.md` (N4 row, D1-D3), `docs/psp/sprints/123-...` §8,
`docs/psp/sprints/124-...` §8, `src/Makefile:990-1000`, `psp-tests/samples/Makefile.inc`,
`psp-tests/bunnymark/psp_counters.c:90-110`, `psp-tests/samples/psp/psp_showcase/Makefile`.

**Hard rules.**

- **Compare work, not `avg`.** A vblank slip is not a CPU cost; the instrument must separate swap first.
- **The GL build stays the control** and remains reproducible from the same commit behind one flag.
- **No partial adoption.** If the full gate set does not pass on the default arm, the default does not
  flip. A named exception in a probe Makefile is fine; a silent mixed default is not.
- **No new feature work.** N4 fixes instrumentation and per-frame overhead; it does not add renderer
  features or change the gate set.
- **Record the lane and driver**; the Street SDK may still be `b51` while the source is `b53`.

## 1. Objective

Make the native/GL frame-time comparison valid, attribute the 400-cube gap to CPU or wait, close it if it
is in scope, then either flip the native backend to the default with the full gate set passing or record
"opt-in, not adopted" with the evidence.

## 2. Scope

**In:** `eglSwapBuffers` timing on the native arm; the 400-cube attribution; per-frame fixes that remove a
measured native overhead; the full dual-build gate set; the default flip mechanics if adopted; the
decision record and docs.

**Out:** new renderer features, texture/format/residency policy, batch API work, Win32/desktop front ends,
and any gate change. No adoption without the complete set.

## 3. Preconditions

- Clean worktree at `cab5d5c09`; both builds compile; N1-N3 gates still pass.
- A lane is free and held; record lane, console and driver content hash. Lane A is the default while the
  Street is busy; rebuild/install `b53` there before measuring on the Street.
- The showcase, `scene_3d`, `rtt_probe`, `cooked_probe` and the 2D pair build on both arms.

## 3b. Realignment (2026-12-14)

- N2's per-DrawMesh probe is 3.2 % in native's favour (100.0 vs 103.35 µs) and the 16-cube showcase is
  equal; the 400-cube number is the only measured negative.
- The native `SPLIT` has never had a swap term. N4 starts by fixing that, because every adoption argument
  rests on it.
- Adoption is a build-default change; the sprint writes the exact conditional changes rather than
  "flipping a flag" in prose.

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T0 | **Instrument parity and baseline.** Move the `eglSwapBuffers` wrapper outside `WRAP_GU_ONLY` (the native driver exports `eglSwapBuffers`), add `--wrap=eglSwapBuffers` to the native showcase/scene counters, verify native `SPLIT swap>0`; record work/swap at 16 and 400 cubes and the per-call probe on both builds | M | — | native and GL `SPLIT` both report a swap term; baseline table archived | §6 row 0-1 |
| T1 | **Attribute the 400-cube gap.** Use `CALLPROBE`, `MERGEX`, STAT/SPLIT and the driver's list/display waits to split the native frame into 2D HUD, per-object ground, merge build/flush, GUM update/MVP, clip and wait; compare against GL | M | T0 | a component table with the 8 ms assigned, or explicitly "intrinsic/unexplained" | §6 row 2 |
| T2 | **Fix the measured overhead if in scope.** For example: skip the GUM update/MVP when the matrices did not change, reduce per-run work, or remove a redundant 2D flush; re-measure work at 400 cubes; gates unchanged | M | T1 | work within the GL spread, or the residual recorded with a cause | §6 row 3 |
| T3 | **Full gate set, both builds.** 284/613; `scene_3d` flat/tex/both, LIGHT, FOG, TEXENV; six `rtt_probe` modes; cooked/5650/pattern; showcase 16/400; zero `gl*`; binary and memory | M | T2 | every gate passes on both builds; hashes and captures archived | §6 row 4 |
| T4 | **Decision and default flip (conditional).** Adopt only if T3 passes and native 400-cube **work** is at or below GL beyond the spread. If adopted: `RLPSP_NATIVE ?= 1` + `ifeq`, `NATIVE ?= 1` with the direct-GL exception list, GL behind one flag, default-arm gates rerun. If not: no build change, record why | L | T3 | default arm builds and passes, or "opt-in, not adopted" recorded | §6 row 5 |
| T5 | **Close.** Update the design N4 row, phase index, phase state and status; state the flag matrix; docs strict; commit and push | S | T4 | decision in §8; docs strict; clean tree | §8 |

### 4.1 What adoption means mechanically

**Library.** `src/Makefile`: replace the `ifdef RLPSP_NATIVE` block with
`RLPSP_NATIVE ?= 1` and `ifeq ($(RLPSP_NATIVE),1)`; `RLPSP_NATIVE=0` selects the GL archive. The release
path, object set and build id must stay distinguishable (`BUILD` line already carries `nac`/`merge`).

**Apps and probes.** `psp-tests/samples/Makefile.inc` and each probe Makefile: `NATIVE ?= 1` and
`ifeq ($(NATIVE),1)`; `NATIVE=0` links `-lGL`. The direct-GL probes keep `NATIVE` out of their defaults
(they compile GL entry points by definition); list them in the docs rather than relying on memory.

**CI and docs.** `scripts/ci-local.sh` builds and runs the default; the bench scripts record which arm
produced a number; `docs/` link lines and the AGENTS/README build commands match.

**The escape hatch.** One documented pair rebuilds the control and its full gate set:
`RLPSP_NATIVE=0` for the archive, `NATIVE=0` for an app. If that pair is not green, adoption is not done.

### 4.2 What the 400-cube number means

- `avg` includes the swap; `work` is the CPU/list build. A frame at 2 vblanks (33.3 ms) and one at 3
  (50.0 ms) can average 41.9 with the same work.
- The GL control at 400 cubes works 28.3 ms and swaps 5.3 ms. The native arm's 41.9 has no swap term yet,
  so its work is unknown. T0 fixes that before any claim.
- The decision uses the work figure, the spread of two runs, and the same-frame comparison. A neutral
  result is acceptable for adoption only if it is **not worse**, and the frame-time ceiling is unchanged.

## 5. Budgets

- **Pixels:** all N1-N3 gates byte-identical, on both builds, including the default arm if flipped.
- **Work:** native 400-cube work within the GL spread, or neutral with the residual explained; 16 cubes
  equal; per-call not worse than N2's -3.2 %.
- **Link:** zero `gl*` entry points; the GL control unchanged.
- **Binary/memory:** record the delta; no new VRAM.
- **Process:** the GL control rebuilds from the same commit behind one flag and passes the same gates.

## 5b. Profiler plan

- **Swap:** the `eglSwapBuffers` wrapper on both builds; verify `swap>0` and `swapcalls` matches frames.
- **Per-call:** `PSP_CALL_PROBE` on the showcase (DrawMesh), plus `MERGEX` build/flush.
- **Per-frame:** the driver's list submits/waits and display waits; STAT/SPLIT per run; two runs each.
- **Components:** 2D HUD draw count, per-object ground draw, merged runs, GUM update/MVP and clip, from the
  existing counters — no new probe if the existing ones can answer it.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| Native swap still untimed | `avg` comparison is invalid and could decide wrongly | T0 first; require `swap>0` before any number | Planned |
| Vblank cadence mistaken for CPU | an adoption decision on a 16.7 ms step | compare work, two runs, same frame count | Planned |
| Default flip touches many Makefiles | a silent mixed default (some apps native, some GL) | one pair of switches, explicit direct-GL exception list, default-arm gate run | Planned |
| Street SDK is `b51`, source `b53` | a measurement on the wrong driver | install/verify before running; record the hash | Planned |
| 400-cube result is intrinsic | no adoption on performance | keep opt-in, record the gap, close the arc | Accepted |
| GL control drifts | the comparison is against a moving target | `RLPSP_NATIVE=0`/`NATIVE=0` gate pair in CI | Planned |

## 6. Measurements

| # | Arm | Work 16 / 400 ms | Swap 16 / 400 ms | Per-call µs | Gates | Binary B |
|---|---|---|---|---|---|---|
| 0 | GL control | to fill | to fill | to fill | 284/613 + N3 set | — |
| 1 | native, timed swap | to fill | to fill (must be >0) | to fill | — | — |
| 2 | attribution | — | — | — | — | — |
| 3 | fixed native | to fill | — | — | — | — |
| 4 | full gate set | — | — | — | both builds | — |
| 5 | decision | — | — | — | default arm if adopted | — |

## 7. Exit criteria

- Native `SPLIT` reports a real swap term; the 400-cube work comparison is valid.
- The 8 ms is assigned to a component and fixed, or recorded as intrinsic with the evidence.
- The full gate set passes on both builds (default arm too, if adopted).
- The decision is recorded: adopted with the flag matrix, or opt-in with the reason.
- Docs strict; commit and push.

## 7b. Verification

- Build both arms; `psp-nm` audit zero `gl*` on native and non-zero on the control.
- Two runs per point; work compared, not `avg`; captures compared with `cmp`.
- If adopted: rebuild with `RLPSP_NATIVE=0`/`NATIVE=0` and rerun the same gate list.
- `mkdocs build --strict`; commit and push.

## 8. Result

Not started. The work/swap table, the attribution, the decision and the flag matrix land here.

## 9. Follow-ups

- If not adopted: the backend stays opt-in and the 400-cube gap is the record; a later sprint reopens it
  only with a new measurement or a changed workload.
- If adopted: the GL control remains a quarterly regression arm, not a second product.
- The texture-format/residency policy and the depth-leak gate stay where they are; N4 changes no driver
  behavior beyond what T2 measures.

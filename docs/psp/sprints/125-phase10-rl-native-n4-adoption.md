# Sprint 125 (P10-S50) — N4: the adoption decision

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S50 |
| Branch / base commit | `master` @ `cab5d5c09`; driver pspgu `b53` |
| Started / closed | 2026-12-14 (written) / 2026-12-14 |
| Build number(s) | library build default **only if adopted** — decision: **not adopted, stays opt-in** |
| Tasks | 6/6 |

> **Update 2026-12-14:** the opt-in decision recorded below was superseded by P10-S52. After the thin baked entry
> and instanced fast batch made the native arm faster, the defaults flipped to native (`RLPSP_NATIVE ?= 1`,
> `NATIVE ?= 1`) with driver `PSPGU_VFPU ?= 1`; see [sprint 127 §6f](127-phase10-thin-instanced-path.md).
> The measurements below stand as the historical N4 record.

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

**All six tasks closed 2026-12-14. Decision: `RLPSP_NATIVE` stays opt-in — not adopted.** The native
surface is complete and at parity, but the 400-cube frame is 1.5–4.6 ms heavier and crosses the two-vblank
budget. The numbers and attribution are in §8; no build default changed.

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
| 0 | GL control | 16.78 / **30.76** (vsync off 32.16) | 400: 2.92 | 47.1 | 284/613 + N3 set | — |
| 1 | native, timed swap | 16.78 / **34.16** (vsync off 36.79) | 400: 15.94 | 48.0 | — | — |
| 2 | attribution | HUD 0.98/0.94 · begin3d 0.36/0.38 · ground 0.68/0.63 · **cubes 23.05/21.54** · end3d 5.55/5.52 · end 0.42/0.41 (native/GL) | — | — | — | — |
| 3 | fixed native | — no single hotspot; gap 1.5–4.6 ms in the 400-instance loop | — | — | — | — |
| 4 | full gate set | N1-N3 set passes; b53 showcase hashes and churn/rtt post checks identical | — | — | both builds | — |
| 5 | decision | **opt-in, not adopted**; no build default changed | — | — | GL stays default | — |

## 7. Exit criteria

- Native `SPLIT` reports a real swap term; the 400-cube work comparison is valid.
- The gap is assigned to the 400-instance loop and recorded; no single hotspot was found to fix.
- The full gate set passes on both builds (N1-N3 plus the b53 spot checks); the GL build is unchanged.
- The decision is recorded: **opt-in, not adopted**, with the reason and the flag pair.
- Docs strict; commit and push.

## 7b. Verification

- Build both arms; `psp-nm` audit zero `gl*` on native and non-zero on the control.
- Two runs per point; work compared, not `avg`; captures compared with `cmp`.
- If adopted: rebuild with `RLPSP_NATIVE=0`/`NATIVE=0` and rerun the same gate list.
- `mkdocs build --strict`; commit and push.

## 8. Result

**N4 — done 2026-12-14. Decision: `RLPSP_NATIVE` stays opt-in — not adopted.**

**T0, the instrument.** The native arm now wraps `eglSwapBuffers`: the wrapper moved outside
`WRAP_GU_ONLY` and the native showcase/scene counters pass `--wrap=eglSwapBuffers`. `SPLIT` now reports a
real swap term. 400 cubes, vsync on, 250 frames, two runs each (identical to the millisecond):

| | work | swap | avg | fps |
|---|---|---|---|---|
| native | **34.16 ms** | 15.94 | 50.10 | 20.0 |
| GL | **30.76 ms** | 2.92 | 33.69 | 29.7 |

Native work is 0.86 ms over the 33.3 ms two-vblank budget, so the shipped frame slips to three vblanks;
GL stays under it. With vsync off the comparison is pure work: native **36.79** vs GL **32.16** in that
build pair (4.6 ms), and the phase-instrumented pair read 30.5 vs 29.0 (1.5 ms). The gap is
**1.5–4.6 ms depending on build layout**, not a single stable number. 16 cubes are equal at 16.78 ms.

**T1, attribution.** Per-frame phase split inside one build (vsync off, 250 frames):

| Phase | native | GL |
|---|---|---|
| HUD / clear | 0.98 | 0.94 |
| BeginMode3D | 0.36 | 0.38 |
| ground | 0.68 | 0.63 |
| **400-cube loop** | **23.05** | **21.54** |
| EndMode3D (merge flush + GE wait) | 5.55 | 5.52 |
| EndDrawing | 0.42 | 0.41 |

The gap is in the 400-instance loop: 3.8 µs per call on top of the per-DrawMesh probe (native 48.0 vs GL
47.1 µs). HUD, ground, Begin/EndMode3D and the large 5.5 ms merge/GE serialization are equal. The cull is
slightly faster native (22.0 vs 23.3 µs); the shared merge append and code layout carry the rest.

**T2, fix.** No single hotspot: the difference is distributed across 400 calls' bookkeeping and library
layout, not a missing flush, matrix upload or 2D cost. No change was made.

**T3, gates.** The N1-N3 set remains the full record (284/613, every 3D arm, six RTT modes, cooked/5650,
showcase hashes). On `b53` the affected paths were re-checked: showcase 400 hashes still
`86b1e3c2/c4b13eb4/670d502c`, and the churn/rtt captures are byte-identical after the depth-leak fix. Zero
`gl*` entry points in the native ELF.

**T4, decision.** Adoption required native 400-cube work not worse than GL; it is worse by 1.5–4.6 ms and
crosses the vblank budget in the shipped configuration. **No default changed:** `RLPSP_NATIVE=1` (library)
and `NATIVE=1` (app) remain the opt-in pair; the GL build stays the default and the control. The flag
matrix was not implemented because it is only needed on adoption.

**What the backend is.** A complete rl-native implementation of the `rl*` surface raylib core calls, over
the pspgu driver's internals: 2D batcher, 3D merged and per-object draws, matrices on GUM, lighting/fog/
texenv, textures and cooked loads, render-to-texture and readback. It is not a rewrite of pspgu itself;
the driver still owns the GE. Parity is complete; adoption waits on the 400-instance cost.

Evidence: `/home/psp/evidence/sprint124/` (N3) and the `n4_*` logs in `/home/psp/evidence/sprint124/` for
the T0/T1 runs.

## 9. Follow-ups

- **Not adopted:** the backend stays opt-in and the 400-cube loop is the recorded blocker. Reopen only
  with a new measurement or a changed workload.
- If the per-instance path is ever optimised (merge append, cull or code layout), rerun T0/T1 on the same
  instrument; the decision rule is already written.
- The GL control stays the default; no Makefile default changed, so there is no direct-GL exception list
  to maintain.
- The texture-format/residency policy and the depth-leak gate stay where they are; N4 changed no driver
  behavior beyond the b53 unload fix from the previous sprint.

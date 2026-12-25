# Release-gate report — four configurations on one console

Sprint [162 (P12-S2)](../../sprints/162-phase12-release-report.md) from the
[Sprint 161 (P12-S1)](../../sprints/161-phase12-release-gate-harness.md) evidence archive,
measured on Lane B (PSP Street E1000, 64 MB, 333/166 MHz, PSPLink port 10000) on 2026-12-25.
Base `master` @ `2356b6037`; `psp-gcc 15.2.0`; `PSP_OPT=-O3`.

**Decision: the project finishes at configuration 4 — the native GU backend.** At the fixed
2D workload the native path costs **3.20 ms** of CPU work per frame against **6.33 ms** for the
upgraded pspGL + batcher (**2.0×**), **35.39 ms** for upgraded pspGL unbatched and **56.95 ms**
for shipped pspGL unbatched. pspGL + batcher is not within a few percent of native, so the
native backend's maintenance cost is justified by the measured gap. No workload requires the
direct-GU path. The GL control configurations remain buildable (`RLPSP_NATIVE=0`) for
reference and fallback.

## 1. Configurations held constant

All four arms use the same console, clocks, hostfs, compiler, linker and raylib config flags;
the variable is only the library renderer/driver combination.

| config | library | renderer/driver | library sha256 | runtime identity |
|---|---|---|---|---|
| C1 | `RLPSP_NATIVE=0 PSP_BATCH=0` | shipped pspGL (pspdev 2022, `de4260ad` build) | `a70a185a…` | `pspGL build Oct 30 2026` |
| C2 | `RLPSP_NATIVE=0 PSP_BATCH=0` | upgraded pspGL `ae9a668` @ 8192 words | `a70a185a…` | `pspGL build Dec 25 2026` |
| C3 | `RLPSP_NATIVE=0 PSP_BATCH=1` | upgraded pspGL `ae9a668` @ 8192 words | `a04a21e4…` | `pspGL build Dec 25 2026` |
| C4 | default (`RLPSP_NATIVE=1 PSP_BATCH=1`) | pspgu `b64` (`4903f2d0…`) | `c85f7c55…` | `1.1 pspgu-native` |

Full hashes, build logs, driver archives and reconstruction notes:
`/home/psp/evidence/p12s1/t0-configs.md`.

Notes recorded rather than hidden:
- The GL control arms were rebuilt from current source (not historical phase 1–4 binaries) so
  driver/batcher are the only variables against C4. At the time of the run `rcore_psp.c`
  referenced five pspgu-only exports and the GL arms linked a documented five-symbol shim;
  the follow-up (`98a32fd50`) guarded those hooks, so `RLPSP_NATIVE=0` now links without the shim.
- Upgraded pspGL rebuilt under the Lane B toolchain prefix has content hash `ae8398e7…`; the
  archived record is `2ab7378e…`. Rebuilding with the Lane A prefix reproduces `2ab7378e…` —
  the difference is the toolchain install prefix in debug info, with the same commit and flags.
- The shipped pspGL has no runtime stats; pspGL GE-wait/list numbers come from a separate
  `PSPGL_PROFILE=1` build and are labelled profile-only (non-A/B cost).

## 2. Workloads and protocol

- **bunnymark**: 1000 sprites, 300 frames, `TARGET_FPS=0`, fixed seed, `HEAP_PROBE=1`,
  vsync 1 (primary, matching the Phase 2 baseline: 16.683 ms panel quantization) and vsync 0
  (attribution arm: CPU work without vblank wait), **two runs each**.
- **batch_check**: fixed 2D scene, 2 frames, counters and capture.
- **five-sample correctness set**: `basic_shapes`, `collision_area`, `logo_raylib_anim`,
  `cubicmap_rendering`, `bunnymark` fixed-seed; 600-frame bounded runs.
- `reset` before every run; two `scrshot` captures after `DONE` required byte-identical;
  reports use **median and p95** from the 300-frame sorted sample; repeatability floor from
  Phase 2 is 0.1 %.
- Counters: link-time `--wrap` harness (`begins/ends/verts/binds/arrays/gudraws/driver_binds`),
  `psp_profile` integer zones (`update`, `draw`, `frame`, residual), driver stats (`[PSPGU]
  lists/VRAM/RAM`, pspGL profile), post-`DONE` heap probe.

Raw evidence: `/home/psp/evidence/p12s1/` (`t0-configs.md`, `t1-protocol.md`,
`t2-matrix.md`, `t3-gates.md`, `logs/`, `captures/`, `prx/`); validation:
`/home/psp/evidence/p12s2/t0-validation.md`.

## 3. Frame-time distribution (bunnymark, N=1000, 300 frames)

`work` is CPU work excluding swap; `swap` is the average `eglSwapBuffers` time.

| arm | vsync | median ms | p95 ms | worst ms | work ms | swap ms |
|---|---:|---:|---:|---:|---:|---:|
| C1 shipped pspGL, unbatched | 1 | 66.734 | 66.735 | 82.032 | 56.953 | 9.831 |
| C1 | 0 | 57.046 | 57.196 | 69.528 | 56.975 | 0.111 |
| C2 upgraded pspGL, unbatched | 1 | 50.050 | 50.056 | 50.077 | 35.387 | 14.658 |
| C2 | 0 | 35.610 | 35.673 | 47.814 | 35.394 | 0.250 |
| C3 upgraded pspGL, batched | 1 | **16.683** | 16.690 | 31.937 | 6.308 | 10.426 |
| C3 | 0 | 8.529 | 8.598 | 21.011 | 6.327 | 2.241 |
| C4 native GU | 1 | **16.683** | 16.690 | 29.591 | **3.120** | 13.606 |
| C4 | 0 | **3.209** | 3.316 | 15.679 | **3.197** | 0.074 |

- **Repeatability:** r1→r2 medians agree within 0.004 ms (≤0.007 %), well inside the 0.1 %
  floor; all p95 values repeat within 0.007 ms.
- **vsync 1:** C3 and C4 both hold 60 fps (16.683 ms) at N=1000; C2 takes 3 periods
  (50.050 ms) and C1 4 periods (66.734 ms).
- **CPU attribution (vsync 0):** native work is **3.20 ms**; C3 **6.33 ms**; C2 **35.39 ms**;
  C1 **56.98 ms**. Native leaves 13.5 ms of the 16.67 ms frame budget at vsync 1, C3 10.4 ms.
- CPU profile medians (vsync 0): update ~0.96–0.98 ms on every arm; draw 56.06 / 34.62 / 7.54 /
  2.20 ms for C1 / C2 / C3 / C4 (frame residual 7–8 µs).

## 4. Submissions, memory and GE waits

| arm | logical prims/frame | actual submissions/frame | texture binds/frame | heap free / maxfree (bytes) | VRAM |
|---|---|---|---|---|---|
| C1 | ~1003 | 1003 `glBegin/glEnd` | 1003 | 782,336 / 524,288 | no counter (gap) |
| C2 | ~1003 | 1003 `glBegin/glEnd` | 1003 | 782,336 / 524,288 | no counter (gap) |
| C3 | ~1003 | **2 `glDrawArrays`** | 2 | 782,336 / 524,288 | no counter (gap) |
| C4 | ~1003 | **3 `sceGuDrawArray`** | 2 | 782,336 / 524,288 | used 1,184,256, free/largest 912,896 after assets; boot 1,114,624 / 982,528 |

- **Same-texture collapse:** both batched configurations turn the 1003 logical primitives into
  state runs (C3: 2 arrays/frame; C4: 3 submissions/frame), two binds per frame; unbatched
  pspGL pays one begin/end/bind per primitive.
- **GE waits / list utilisation:** C4 `[PSPGU] lists:` reports at the 50th submission
  `submits=50 waits=49 avg_wait=13–14 us max_wait=15–17 us | display waits=48 avg=8 us
  max=9–10 us | list_used_max=1688 arena_bytes=524288 arena_overflows=0 clean_skips=0`
  (steady ~13–14 µs list wait per frame, no overflow). C3 profile-only: `subs=300`
  (1/frame), `wait_us=0 max_wait_us=0 finishes=0 flushes=0 rollovers=0`, 2 draws/frame.
  C2 profile-only: `subs=4800` (16/frame), `wait_us=3362` total (~11.2 µs/frame,
  `max_wait_us=14`), `finishes=0`. C1: no runtime export (gap).
- **No hidden full-frame wait:** both pspGL profile arms report `finishes=0`, `flushes=0`;
  pspgu's waits are tens of microseconds, not a `glFinish`-class sync; vsync-0 frame times are
  CPU/work-bound, not pinned to a full display period.
- **Input/audio:** the frame profile has only `update` and `draw` zones (plus frame residual).
  There is no input or audio zone; `PAD stats polls=300` is the platform's one pad poll per
  frame; `raudio` is linked but `InitAudioDevice` is never called — no audio device, stream or
  mixer work is present in the frame profile.

## 5. Correctness gates

Captures are 480×272 BMP (391,734 B); two captures per run byte-identical.

| sample | C1 | C2 | C3 | C4 | recorded native |
|---|---|---|---|---|---|
| `batch_check` | `ed4252e0…` 617 | `ed4252e0…` 617 | `b69830b8…` 613 | `b69830b8…` 613 | `b69830b8…` 613 |
| `bunnymark` fixed seed | `32e3d21e…` 9224 | `32e3d21e…` 9224 | `ae8132dd…` 9227 | `ae8132dd…` 9227 | — |
| `basic_shapes` | `d1bcd445…` 290 | `d1bcd445…` 290 | `16e3726d…` 284 | `16e3726d…` 284 | `16e3726d…` 284 |
| `collision_area` | `9a44904a…` 39 | `9a44904a…` 39 | `42c4f13f…` 26 | `42c4f13f…` 26 | `42c4f13f…` |
| `logo_raylib_anim` | `3cb34175…` 16 | `3cb34175…` 16 | `cf4eb72a…` 8 | `cf4eb72a…` 8 | `cf4eb72a…` |
| `cubicmap_rendering` | `0ff82c7c…` 871 | `0ff82c7c…` 871 | `a1e56064…` 834 | `3901fc49…` 827 | `3901fc49…` 827 |

- **C4 matches every recorded native gate hash exactly.**
- **C1 and C2 are byte-identical to each other** across all six captures: the pspGL upgrade
  does not change pixels.
- **C3 is byte-identical to C4 on all five 2D/composite gates** (`batch_check`, `bunnymark`,
  `basic_shapes`, `collision_area`, `logo_raylib_anim`).
- **C1/C2 differ from C3/C4 only in glyph/quad-edge pixels** of the unbatched pspGL immediate
  path (e.g. `batch_check` 238 px in the text row; `basic_shapes` 2793 px in display y20–39;
  `logo_raylib_anim` 902 px in display y200–219). No missing or corrupt object.
- **`cubicmap_rendering` (3D)** differs between pspGL and native: 40,210 px between C3 and C4,
  of which 35,791 px are in the 3D model region and 2,057 are text pixels blended over the 3D
  background; the 2D map overlay region is **0 diff**. This is the existing pspGL-vs-pspgu 3D
  difference, not a 2D regression. C1/C2 add the unbatched text difference (871 colours).
- Capture files: `/home/psp/evidence/p12s1/captures/` (raw) and `captures/summary.txt` (full
  hashes, colour counts, pairwise diffs).

## 6. Release gates

| gate | result | evidence |
|---|---|---|
| no correctness regression in the five samples | **PASS** for release config C4 (all recorded hashes exact); C3 byte-identical on 2D gates; unbatched C1/C2 text-pixel differences and pspGL-vs-native cubicmap 3D difference recorded | §5, `t3-gates.md` |
| no hidden unconditional `glFinish`-class wait in a steady frame | **PASS** | §4, `t2-matrix.md` |
| same-texture 2D workloads show submissions collapsing to state runs | **PASS**: 1003 → 2 (C3) / 3 (C4) | §4 |
| frame-time variance no worse than the baseline | **PASS**: repeatability ≤0.007 % vs 0.1 % floor; p95 16.690 ms on both 60 fps arms | §3 |
| every new configuration switch documented, including how to turn it off | **PASS**: `RLPSP_NATIVE=0` (GL control; default 1), `PSP_BATCH=0` (unbatched immediate GL; default 1), app `NATIVE=0` (GL link; default 1); driver switch `tools/pspgu-build.sh` / `tools/pspgl-build.sh`; see `environment.md` §Build switches | `t0-configs.md`, environment doc |

## 7. Decision and residual gaps

**Finished at configuration 4 (native GU).** The measured gap is decisive: native CPU work is
3.20 ms/frame versus 6.33 ms for pspGL + batcher (2.0×), 35.39 ms unbatched upgraded and
56.95 ms unbatched shipped. At 60 fps native leaves ~13.5 ms of the 16.67 ms budget versus
~10.4 ms for pspGL + batcher. Both collapse the 1003-primitive scene to 2–3 submissions and
2 binds/frame, and their 2D pixels are identical. Nothing in the matrix requires a direct-GU
path beyond what the native backend already supplies.

Documented gaps/limitations (do not change the decision):
- Shipped pspGL (C1) has no GE-wait/list-utilisation export in the A/B run; pspGL VRAM
  counters are absent on C1–C3. Heap free/largest free block is measured on all four arms.
- C2/C3 GE waits/submissions come from a profiling driver build with higher cost (non-A/B).
- The GL control archive needed the five-symbol pspgu-hook shim at run time; the follow-up
  (`98a32fd50`) guarded those hooks, so `RLPSP_NATIVE=0` now links against pspGL without it.
- `cubicmap_rendering` 3D output differs between pspGL and pspgu (existing driver difference);
  the 2D overlay is exact.
- Per-frame texture upload counts were not part of the original Phase 2 harness; the follow-up
  added them (`uploads=0` per frame, `uploadsAll=2 uploadPixelsAll=17408` startup on all arms).

No follow-up sprint is required for the release gate; the GL control path remains available
for reference, with the notes above recorded in `t0-configs.md` and `t2-matrix.md`.

**Follow-up (2026-12-25, commit `98a32fd50`).** The optional control-path gaps were closed:
the five pspgu hooks are guarded under `RLPSP_NATIVE` (GL control links without the shim;
C1/C2/C3 rebuild/run verified and C3 2D captures unchanged); the Phase 2 harness now counts
texture uploads and reads pspGL's existing `glGetStatisticsuivPSP` + `__pspgl_vidmem_avail`
(`PSPGLSTATS queue_wait_us= cmd_issues= vram_free=`; C1/C2/C3 `vram_free=1,191,936`). The
default native library was rebuilt clean (`bc08fe61…` at `98a32fd50`) and all five native
gate captures plus `batch_check`/`bunnymark` re-verified exact (`16e3726d…`, `42c4f13f…`,
`cf4eb72a…`, `3901fc49…`, `b69830b8…`, `ae8132dd…`; bunnymark 16.683 ms / work 3.127 ms).
The decision is unchanged: native GU is the final configuration. Evidence:
`/home/psp/evidence/p12opt/README.md`.

## 8. Evidence index

- `/home/psp/evidence/p12s1/t0-configs.md` — identity/flags/reconstruction gaps
- `/home/psp/evidence/p12s1/t1-protocol.md` — counters/workloads/protocol
- `/home/psp/evidence/p12s1/t2-matrix.md` — full measurement matrix
- `/home/psp/evidence/p12s1/t3-gates.md` — captures/correctness/gate evidence
- `/home/psp/evidence/p12s1/README.md` — archive index and reproduction
- `/home/psp/evidence/p12s2/t0-validation.md` — matrix validation and gap list

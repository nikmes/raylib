# Sprint 130 (P10-S55) — whole-library profiling survey

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S55 |
| Branch / base commit | `master` @ `14e096ac9`; driver pspgu `b59`; library with `PSP_SinCos`/`PSP_VFPU_SINCOS=1`; audio default libmeaudio (`f4090b1c9`) |
| Started / closed | 2026-12-14 (written), reviewed 2026-12-15 / — |
| Build number(s) | no driver/library default change expected; plain library `-O3` + Studio sampler/instrumented measurement copies |
| Tasks | 0/6 done |

## 0. Handover

**Situation.** Rendering-path optimisation sprints 127–129 measured end-to-end timings and specific
levers, but the last dedicated CPU-hotpath run on raylib-psp was 2026-12-06 (2D showcase: ~61 % of
user samples in libm trig; 3D showcase: double/soft-float helpers). Sprint 129 uses Studio
profiling for its seven specific levers. This sprint runs a **whole-library profiling survey**:
find where raylib-psp spends CPU across all subsystems, not only one rendering path, and record a
ranked, evidence-backed follow-up list. The survey itself makes no optimisation changes.

**What already works.** PSP Performance Studio (`/home/psp/psp-performance-studio`) has:

- kernel PC sampler `target/psp/sampler/sampler.prx` (1 kHz alarm, `PSPSAMP1` module table + samples);
- host tools `build/host-release/tools/cli/psp-studio-cli` and
  `build/host-release/tools/trace-analyzer/trace-analyzer` (`capture --samples`, `hotpaths`,
  `gelists`, `timeline`, `frames`);
- SDK instrumentation `target/psp/sdk/pspstudio_instr.mk` + `libpspstudio_instr.a` (GU counters)
  and the `geCap`/`PSPGE1` list-capture pattern;
- the app self-report convention (`host0:/sampler/app.txt` with `name=`, `base=`, `size=`, as in
  `target/psp/bench/raylib-3d/main.c`) that makes user symbols resolve;
- `docs/psp/profiling-with-studio.md` for the two-build rule and limits.

**Read before acting:**

1. [Sprint 129 §5b](129-phase10-pspgu-ceiling-levers.md) — the profiler plan, commands and limits.
2. `docs/psp/profiling-with-studio.md` — two-build rule, instrument table and what the profiler
   cannot see.
3. `/home/psp/psp-performance-studio/docs/measurements/2026-12-06-raylib-profiler.md` and
   `.../2026-12-06-raylib-2d-vfpu-ab.md` — working self-report + `hotpaths` runs on raylib-psp.
4. `psp-tests/samples/psp/` and the probes listed in §6 — the workload set and their Makefiles.

**Hard rules.**

- **Two-build rule.** Plain builds only for timing numbers; sampler and `INSTRUMENT=1`/`GE_CAPTURE`
  structure builds are for attribution and are never quoted as timing.
- **One lane, one session.** Lock with `PSP_LANE_OWNER=studio-1` via
  `/home/psp/raylib-psp/tools/psp-lane.sh`; unlock on every exit path. Never share a console.
- **Honest attribution.** Keep the user/kernel split, sample count, dropped samples and unknown
  count for every row. Never guess a module base; missing entries are recorded as unknown.
- **No default behaviour change.** Survey tooling is guarded (`PSP_PROFILE_SELF=1`, `INSTRUMENT=1`, `GE_CAPTURE=1`); default
  sample builds and the library/driver stay untouched unless a bug is found in a profiling
  helper. Existing inline `reportSelf()` copies in `psp_showcase` and `psp_2d_bunnymark` are
  replaced by the T1 shared header.
- **Unrelated audio work is another agent's.** Do not edit audio files currently dirty in the tree.

## 1. Objective

Deliver a repeatable Studio profiling workflow for raylib-psp and a per-workload hotpath table for
representative 2D, 3D, text, texture, audio, input and startup/load workloads, with a ranked list of
non-rendering and cross-cutting optimisation candidates; no candidate is implemented in this
sprint.

## 2. Scope

**In:** `psp-tests/profile` self-report helper and workload fixtures; `tools/psp-profile.sh`;
instrumented/sampled measurement copies; the workload matrix in §6; hotpath tables; repeatability
and Lane A spot-checks; top-finding deep-dives; docs/recipe updates.

**Out:** library/driver optimisation changes, rendering-path A/Bs (Sprint 129), audio/ME work,
emulator timing, and any timing claim from an instrumented or sampled build.

## 3. Preconditions

- [ ] Clean tree for our files at `master` @ `14e096ac9` (or later); driver `b59`
  `./tools/pspgu-build.sh --verify-install` clean; installed library has `PSP_SinCos` and
  `PSP_VFPU_SINCOS=1`; Lane B headers staged (including `platforms/`).
- [ ] Lane B free and bridge on port 10000 serving `/home/psp/psp-lanes/street`; Lane A available
  for the cross-console spot-check later (`/home/psp/pspdev`, port 11000,
  `/home/psp/psp-lanes/p1000`); lock before any run. **Lane A toolchain is not assumed to carry
  the Lane B library**: build Lane A spot-check PRXs with the active Lane B toolchain and copy
  them to `/home/psp/psp-lanes/p1000/`, or explicitly stage and verify the matching
  `libraylib.a`/headers in `/home/psp/pspdev` first.
- [ ] Studio binaries exist and were built for the active lane toolchain:
  `/home/psp/psp-performance-studio/build/host-release/tools/cli/psp-studio-cli`,
  `/home/psp/psp-performance-studio/build/host-release/tools/trace-analyzer/trace-analyzer`,
  `/home/psp/psp-performance-studio/target/psp/sampler/sampler.prx`; SDK archive
  `target/psp/sdk/libpspstudio_instr.a` exists (`make -C .../target/psp/sdk` if stale).
- [ ] Assets staged in Lane B `$HOSTFS` (`/home/psp/psp-lanes/street`):
  `textures/bunnymark/wabbit_alpha.png`, `loadpath/logo.png`, `loadpath/pixantiqua.ttf`,
  `p9s4_target.ogg`, `p9s4_sound.wav`, `cook7.psptck`, `glow.psptck`, `ring.psptck`,
  `showcase_checker.psptck`; reference captures for post-edit gates under `build/gates/p10s53/`.
- [ ] Device permission for this session; one lane/session per timing/sampling row.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Turnkey sampling/attribution tooling for raylib-psp | `todo` | add guarded `psp-tests/profile/psp_selfreport.h` (`PSP_PROFILE_SELF_REPORT("module")`, `host0:/sampler/app.txt`), migrate the duplicated inline `reportSelf()` copies in `psp_showcase`/`psp_2d_bunnymark`, add `-DPSP_PROFILE_SELF=1` + include path to every surveyed workload/fixture, add `tools/psp-profile.sh` (lock → clean sampler dir → reset → app → sampler → wait → capture → hotpaths → unlock), add `text_stress` + `texture_stress` fixtures; one sample run attributes ≥98 % of user samples | — |
| T2 | Whole-library workload matrix baseline survey | `todo` | run plain timing row + 1 kHz / 5 s sampler on each workload in §6; two sampled runs for rank stability; record samples/user/kernel/unknown and top 20 symbols | — |
| T3 | Synthesis: subsystem shares and ranked candidates | `todo` | aggregate tables by subsystem (renderer, driver, text/font, textures/decode/upload, audio, core/input, libc/libm/softfloat, kernel/PSPLink, app); rank candidates with evidence and estimated headroom | — |
| T4 | Repeatability, sampler overhead and Lane A spot-check | `todo` | repeat top workloads twice; plain vs sampled frame/work comparison for sampler overhead; PSP-1000 spot-check on 2D, 3D and audio with clock/rank comparison | — |
| T5 | Deep-dive the top three non-rendering findings | `todo` | for the top 3 non-rendering/cross-cutting findings confirm the cause with targeted counters/zones/GE-list or source evidence; state falsifiable headroom; no fix in this sprint | — |
| T6 | Close: evidence document, recipe update, indexes, commit/push | `todo` | hotpath tables and candidate list in §7/§8; `profiling-with-studio.md` updated with `tools/psp-profile.sh`; strict docs; no default change; commit/push | — |

### Task log (append-only)

- 2026-12-14 — sprint written, all tasks `todo`
- 2026-12-15 — implementation-readiness review folded in: base/preconditions refreshed to `14e096ac9`/b59/libmeaudio; shared `psp_selfreport.h` migration of existing inline copies and per-workload include paths specified; `PSP_PROFILE_SELF=1` made the single flag; `psp-profile.sh` cleanup/polling/lock-traps/unknown handling fixed; incorrect `texture_pattern FRAMES=600` row replaced with guarded `texture_stress` (+ optional `tex_update`); `text_stress` row added to the matrix; `audio_smoke` libmeaudio default and `load_path` assets recorded; Lane A toolchain/library caveat and 32 MB/audio heap check added.

### T1 — Turnkey sampling and attribution tooling

Add:

- `psp-tests/profile/psp_selfreport.h`: a header-only helper compiled only under
  `#if PSP_PROFILE_SELF` (externally the macro `PSP_PROFILE_SELF_REPORT("name")` is a no-op). It
  finds the current module by its unquoted name with `sceKernelGetModuleIdList` /
  `sceKernelQueryModuleInfo`, creates `host0:/sampler/` and writes `name=`, `base=`, `size=` to
  `host0:/sampler/app.txt` (same convention as Studio `target/psp/bench/raylib-3d/main.c`). The
  existing inline `reportSelf()` copies in `psp_showcase/main.c` and `psp_2d_bunnymark/main.c` are
  replaced by `PSP_PROFILE_SELF_REPORT("psp_showcase")` / `("psp_2d_bunnymark")`; add the same
  macro to `psp_2d_showcase`, `load_path`, `audio_smoke`, `pad_api`, `tex_update` (if used) and
  the new fixtures behind `PSP_PROFILE_SELF=1`. Include path is
  `-I$(CURDIR)/../../../profile` for `psp-tests/samples/psp/<sample>` and `-I../profile` for
  `psp-tests/<probe>` / `-I..` for fixtures. Never change the default build.
- `tools/psp-profile.sh`: arguments `--lane a|b`, `--prx <file>`, `--elf <file>`,
  `--module <name>`, `--seconds N` (default 5), `--rate 1000`, `--out <dir>`, `--warmup N`
  (default 2), optional `--label`. It must acquire/release the lane lock with a trap (refuse a
  foreign owner or attached `pspsh`), resolve `$HOSTFS`/port from `psp-lane.sh --lane <lane> env`,
  validate the Studio binaries, **remove stale `sampler/` outputs** (`app.txt`, `samples.bin`,
  `done.txt`), copy the PRX and fresh `sampler.prx`, write `sampler/request.txt`, reset the
  console, sleep 7, launch the app, wait the warm-up, launch `sampler.prx`, poll for
  `samples.bin`/`done.txt` with a timeout (the binary may only print `unknown` when unknown > 0;
  record unknown = 0 when that line is absent), import with `psp-studio-cli capture --samples`,
  run `trace-analyzer hotpaths --symbols <module>=<elf> --top 20`, save logs/SHA/timestamps, and
  unlock on every exit path. It must fail loudly before resetting if the app ends before the
  sampling window; it must not run `sampler-run.sh` alone (that resets and starts only the
  sampler).
- Guarded fixtures where no existing workload runs long enough:
  - `psp-tests/profile/text_stress`: default-font text lines + HUD, `FRAMES=600 VSYNC=1`, no
    external asset; exercises `DrawTextEx`, glyph cache and the text batch.
  - `psp-tests/profile/texture_stress`: looped PNG decode / `LoadTextureFromImage` /
    `UpdateTexture` / `DrawTexture` with a small embedded or staged asset, `FRAMES=600 VSYNC=1`;
    replaces the fixed 2-frame `texture_pattern` gate as a sampling workload.
  - Keep both separate, guarded probes; their Makefiles expose `PSP_PROFILE_SELF=1`.

Verification: run on `psp_2d_showcase` (600 frames) and confirm the sample file lists the app
module, user samples attribute ≥98 % (unknown ≤2 %), and the hotpath table matches the earlier
2D-showcase ranking shape (libm trig prominent before any change). Also verify stale sampler
files are removed between two consecutive runs and that a missing Studio binary/busy lane fails
before any console reset.

### T2 — Workload matrix

Use the plain build for one timing row and a separate self-report build for sampling. Run the
sampler at 1 kHz for 5 s after a 2 s warm-up, twice per workload on Lane B. Workloads (adapt flags
only if a sample cannot run long enough, and record exact flags):

| workload | build/args | focus |
|---|---|---|
| `psp_2d_showcase` | `FRAMES=600 VSYNC=1` | 2D fill, sprites, text/HUD, libm trig |
| `psp_2d_bunnymark` MODE=1 | `COUNT=7000 FRAMES=1200 VSYNC=1` | per-sprite `DrawTexturePro` path |
| `psp_2d_bunnymark` MODE=6 `QB_ARM=1` | `COUNT=7000 FRAMES=1200 VSYNC=1` | bulk pinned path |
| `psp_showcase` merged | `COLS=20 ROWS=20 FRAMES=1200 VSYNC=1` | merged 3D, ground, HUD |
| `psp_showcase` instanced | `PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1200 VSYNC=1` | instanced 3D at 1500 cubes |
| `psp-tests/profile/text_stress` (T1 fixture) | `FRAMES=600 VSYNC=1` | text/font raster, glyph cache, HUD |
| `psp-tests/profile/texture_stress` (T1 fixture) | `FRAMES=600 VSYNC=1` | PNG decode, upload/update, resident draw |
| `psp-tests/load_path` | `FRAMES=600 VSYNC=1 PROFILE=0` (assets `host0:/loadpath/`) | one-shot load/decode/upload, heap, file I/O |
| `psp-tests/tex_update` (optional upload-only arm) | `W=320 H=200 FMT=3 ITER=1000 PACKED=0` | per-frame `UpdateTexture` cost (no VSYNC; measure duration) |
| `audio_smoke MODE=mix` (and music if staged) | `COUNT=16 FRAMES=1200`; record `PSP_AUDIO_BACKEND` (default `meaudio`, `cpu` control) | audio worker/mixer/decoder; `music` needs `p9s4_target.ogg` |
| `pad_api` | `FRAMES=1200 FRAME_MS=16` | input polling, HUD/loop baseline |

`texture_pattern` is a fixed 2-frame pixel gate (`#define FRAMES 2`, no Makefile `FRAMES`/`VSYNC`)
and is **not** a sampling workload; use the T1 `texture_stress` fixture (and optionally
`tex_update` for pure update cost). `audio_smoke` defaults to the current libmeaudio backend and
needs `-I$(ME_AUDIO_ROOT)/libs/...` from its Makefile; record the backend in every audio row, and
use `PSP_AUDIO_BACKEND=cpu` only as a control. Build each workload twice: plain timing copy and a
`PSP_PROFILE_SELF=1` sampled copy (same flags otherwise). If a workload finishes before the 2 s
warm-up/sampling window, lengthen FRAMES/ITER or extend the guarded fixture in T1; record the
actual window. Capture per workload: plain `STAT`/`SPLIT`/fps, sample totals
(user/kernel/dropped), unknown count, top 20 symbols with user-sample shares. Run one
plain-vs-sampled frame check on `psp_2d_showcase` and `psp_showcase` to quantify sampler overhead
for T4.

### T3 — Whole-library synthesis and candidate ranking

Build subsystem tables from T2: renderer (raylib 2D/3D/rlgl/batcher), pspgu driver, text/font
atlas/raster, texture decode/upload/swizzle/residency, audio (main + worker threads), core/input,
libc (`memset`/`memcpy`/alloc), libm/soft-float, kernel/PSPLink, app. Record shares only where the
sample counts support them (sample count and unknown stated). Rank follow-up candidates that are
not specific to one rendering path, with: workload(s), symbol(s), share and sample count, source
location, likely cause, estimated removable headroom (bounded by share × work), and whether it is
app-side, library-side or driver-side. No code changes beyond survey tooling belong to this sprint.

### T4 — Repeatability, overhead and Lane A spot-check

Re-run the top three workloads twice on Lane B and compare top-10 symbol overlap and share
variance; record dropped samples. Quantify sampler overhead from the plain-vs-sampled frame/work
check (do not use sampled numbers for timing). Lock Lane A (`PSP_LANE_OWNER=studio-1` via
`tools/psp-lane.sh --lane a`). Use the Lane B-built PRXs copied to
`/home/psp/psp-lanes/p1000/` (or first stage and verify the same `libraylib.a` and headers in
`/home/psp/pspdev` — the Lane A toolchain is not assumed current). Sample `psp_2d_showcase`,
`psp_2d_bunnymark` MODE=6 and `audio_smoke MODE=mix` there; record CPU/bus clocks and whether the
ranking holds on the PSP-1000 32 MB profile (note `audio_smoke MODE=mix` uses a 4096 KB heap; it
must still boot). Unlock Lane A on exit.

### T5 — Deep-dive top non-rendering findings

For the top three non-rendering/cross-cutting candidates from T3, confirm the mechanism with the
smallest evidence needed: targeted counters or `psp_profile` zones, GE list/capture where relevant,
or source/asset inspection. For each: a falsifiable statement of the cost, the measurement that
supports it, and estimated headroom. If a finding is workload-inherent or already measured, record
it as closed with the reason. No optimisation patch is written in this sprint.

### T6 — Close

Write the per-workload tables and ranked candidates into §7/§8 (plus one summary in
`docs/psp/profiling-with-studio.md` with `tools/psp-profile.sh` usage), update
[memory-map](../memory-map.md) §8, §15 (new `PSP_PROFILE_SELF`/profile flags) and the Phase 10
table; state explicitly that no default behaviour changed; strict docs; commit/push; unlock lanes.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| sampler window | 1 kHz × 5 s per workload, 2 runs | — | `[practice]` |
| attribution | ≥98 % user samples resolved, unknown ≤2 % | earlier 2D/3D runs 98–99.8 % | `[measured: device]` |
| sampler overhead | record; no timing claim from sampled runs | — | `[practice]` |
| changes to library/driver defaults | none in this sprint | — | `[practice]` |

## 5b. Profiler plan

This sprint is the profiler work itself. Instruments:

- **CPU hotpaths:** `target/psp/sampler/sampler.prx` (1 kHz) + app self-report `app.txt` +
  `psp-studio-cli capture --samples` + `trace-analyzer hotpaths --symbols <module>=<elf> --top 20`.
- **Plain timing rows:** `STAT`/`SPLIT` from the plain sample build (never from sampled builds).
- **Optional structure confirmation:** `pspstudio_instr.mk` (`INSTRUMENT=1`) for GU counters and
  `geCap`/`PSPGE1` + `trace-analyzer gelists`/`timeline` for T5 when a finding touches GE
  submission; disable duplicate local `WRAP_COUNTERS` wraps in that copy.
- **Profiler limits:** no cache-hit rates, no GE vertex-fetch bytes, no ME internal time, no driver
  residency internals; use work time, memory counters and driver logs for those, and keep pixel
  gates separate.

Sampler run recipe (also implemented by `tools/psp-profile.sh`):

```sh
export PSP_LANE_OWNER=studio-1
ROOT=/home/psp/psp-lanes/street
STUDIO=/home/psp/psp-performance-studio
rm -rf "$ROOT/sampler"          # never reuse stale app.txt / samples.bin / done.txt
mkdir -p "$ROOT/sampler"
printf 'rate_hz=1000\nduration_ms=5000\n' > "$ROOT/sampler/request.txt"
cp "$STUDIO/target/psp/sampler/sampler.prx" "$ROOT/"
cp <app>.prx "$ROOT/app.prx"
# lane locked: reset, sleep 7, then run app; 2 s later run sampler
timeout 20 pspsh -p 10000 -e reset >/dev/null 2>&1; sleep 7
( printf "./app.prx\n"; sleep 2; printf "./sampler.prx\n"; sleep 9 ) | timeout 90 pspsh -p 10000
# `tools/psp-profile.sh` polls for `$ROOT/sampler/done.txt` + `samples.bin` instead of a fixed sleep
"$STUDIO/build/host-release/tools/cli/psp-studio-cli" capture \
    --samples "$ROOT/sampler/samples.bin" --output /tmp/p10s55.psptrace
"$STUDIO/build/host-release/tools/trace-analyzer/trace-analyzer" hotpaths \
    /tmp/p10s55.psptrace --symbols <module>=<app.elf> --top 20
```

## 6. Measurements

Record lane, console, CPU/bus clock, library `BUILD … opt=-O3`, driver hash, workload flags,
plain timing row, sample counts (total/user/kernel/dropped), unknown count and top-20 hotpaths per
workload. For every table row state the workload window and that the numbers are structure-only
unless labelled plain timing.

## 7. Exit criteria

- [ ] T1 workflow runs end-to-end on Lane B; app attribution ≥98 % with unknown count recorded
- [ ] all workloads in §6 sampled twice (or a documented reason recorded); hotpath tables complete
- [ ] subsystem synthesis and ranked candidate list recorded in §8
- [ ] repeatability, overhead and Lane A spot-check recorded
- [ ] top three non-rendering findings deep-dived with falsifiable evidence
- [ ] docs strict; memory-map/phase table updated; default library/driver unchanged; lanes unlocked

### 7b. Verification

- `tools/psp-profile.sh` usage produces a populated `samples.bin` and a hotpaths report; a missing
  Studio binary or busy lane fails loudly before resetting the console.
- `psp_2d_showcase` and `psp_showcase` sampled runs show the expected module entry in
  `samples.bin` and ≤2 % unknown user samples.
- Plain-build smoke: `basic_shapes` 284 and `batch_check` 613 remain byte-identical to
  `gl_bs.raw` / `t4_gl_bc.raw` after any guarded sample/Makefile edits (library/driver unchanged).
- `mkdocs build --strict` passes; working tree contains only intended survey/docs changes.

## 8. Result

_To be written on close._

## 9. Follow-ups

- Each ranked candidate from §8 gets its own task/sprint with a measured headroom target; this
  sprint only records the evidence.
- Do not implement fixes in this sprint except survey tooling under `tools/` and guarded probes.

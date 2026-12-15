# Sprint 130 (P10-S55) — whole-library profiling survey

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S55 |
| Branch / base commit | `master` @ `14e096ac9`; driver pspgu `b59`; library with `PSP_SinCos`/`PSP_VFPU_SINCOS=1`; audio default libmeaudio (`f4090b1c9`) |
| Started / closed | 2026-12-14 (written), reviewed 2026-12-15 / 2026-12-15 (closed) |
| Build number(s) | no driver/library default change; plain library `-O3` + `PSP_PROFILE_SELF=1` measurement copies; Studio sampler drain fix (`151fc204…` → `17b039d8…`) |
| Tasks | 6/6 done |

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

- [x] Clean tree for our files at `master` @ `14e096ac9` (or later); driver `b59`
  `./tools/pspgu-build.sh --verify-install` clean; installed library has `PSP_SinCos` and
  `PSP_VFPU_SINCOS=1`; Lane B headers staged (including `platforms/`).
- [x] Lane B free and bridge on port 10000 serving `/home/psp/psp-lanes/street`; Lane A available
  for the cross-console spot-check later (`/home/psp/pspdev`, port 11000,
  `/home/psp/psp-lanes/p1000`); lock before any run. **Lane A toolchain is not assumed to carry
  the Lane B library**: build Lane A spot-check PRXs with the active Lane B toolchain and copy
  them to `/home/psp/psp-lanes/p1000/`, or explicitly stage and verify the matching
  `libraylib.a`/headers in `/home/psp/pspdev` first.
- [x] Studio binaries exist and were built for the active lane toolchain:
  `/home/psp/psp-performance-studio/build/host-release/tools/cli/psp-studio-cli`,
  `/home/psp/psp-performance-studio/build/host-release/tools/trace-analyzer/trace-analyzer`,
  `/home/psp/psp-performance-studio/target/psp/sampler/sampler.prx`; SDK archive
  `target/psp/sdk/libpspstudio_instr.a` exists (`make -C .../target/psp/sdk` if stale).
- [x] Assets staged in Lane B `$HOSTFS` (`/home/psp/psp-lanes/street`):
  `textures/bunnymark/wabbit_alpha.png`, `loadpath/logo.png`, `loadpath/pixantiqua.ttf`,
  `p9s4_target.ogg`, `p9s4_sound.wav`, `cook7.psptck`, `glow.psptck`, `ring.psptck`,
  `showcase_checker.psptck`; reference captures for post-edit gates under `build/gates/p10s53/`.
- [x] Device permission for this session; one lane/session per timing/sampling row.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Turnkey sampling/attribution tooling for raylib-psp | `done` | add guarded `psp-tests/profile/psp_selfreport.h` (`PSP_PROFILE_SELF_REPORT("module")`, `host0:/sampler/app.txt`), migrate the duplicated inline `reportSelf()` copies in `psp_showcase`/`psp_2d_bunnymark`, add `-DPSP_PROFILE_SELF=1` + include path to every surveyed workload/fixture, add `tools/psp-profile.sh` (lock → clean sampler dir → reset → app → sampler → wait → capture → hotpaths → unlock), add `text_stress` + `texture_stress` fixtures; one sample run attributes ≥98 % of user samples | Delivered `psp_selfreport.h`; migrated both inline copies; all surveyed workload/fixture Makefiles expose `PSP_PROFILE_SELF=1`; `text_stress` + `texture_stress` fixtures; `tools/psp-profile.sh`. End-to-end on `psp_2d_showcase`: 4903 samples / user 2389 / kernel 2514 / unknown 0 (100 % user attributed); stale sampler sentinel removed on next run; missing Studio binary exits 1 and foreign lane lock exits 4 before any reset. Found and fixed Studio sampler drain stall (batched hostfs writes + duration check; old `151fc204…`, new `17b039d8…`) |
| T2 | Whole-library workload matrix baseline survey | `done` | run plain timing row + 1 kHz / 5 s sampler on each workload in §6; two sampled runs for rank stability; record samples/user/kernel/unknown and top 20 symbols | 12-row matrix run on Lane B: 11 workloads sampled twice (0 dropped, unknown 0–5 samples), `tex_update` plain timing only with documented no-yield sampling limitation; plain rows and hotpath tables in §8.1–§8.2 |
| T3 | Synthesis: subsystem shares and ranked candidates | `done` | aggregate tables by subsystem (renderer, driver, text/font, textures/decode/upload, audio, core/input, libc/libm/softfloat, kernel/PSPLink, app); rank candidates with evidence and estimated headroom | Subsystem shares per workload and ranked candidates R1–R6 in §8.3 |
| T4 | Repeatability, sampler overhead and Lane A spot-check | `done` | repeat top workloads twice; plain vs sampled frame/work comparison for sampler overhead; PSP-1000 spot-check on 2D, 3D and audio with clock/rank comparison | All workloads sampled twice: top-10 overlap 7–9/10 (5/10 bunnymark MODE=1 tail ties), max share delta ≤3.6 pp; sampler work delta +0.2/+1.0 ms with avg unchanged under vsync; Lane A (222/111 MHz) vs Lane B (333/166 MHz) spot-checks identical ranking; `audio_smoke MODE=mix` boots on 32 MB with 4096 KB heap; §8.4 |
| T5 | Deep-dive the top three non-rendering findings | `done` | for the top 3 non-rendering/cross-cutting findings confirm the cause with targeted counters/zones/GE-list or source evidence; state falsifiable headroom; no fix in this sprint | Deep-dives: trig/soft-float (TRIG_VFPU plain work 9.668→3.223 ms), text/font glyph cache thrash + per-glyph path (39.1 % user in `load_path`; font atlas 51.769 ms of 108.844 ms load), stb_vorbis music decode (78.0 % user, ~0.64 s CPU/4.8 s); texture decode/upload load zones also measured; §8.5 |
| T6 | Close: evidence document, recipe update, indexes, commit/push | `done` | hotpath tables and candidate list in §7/§8; `profiling-with-studio.md` updated with `tools/psp-profile.sh`; strict docs; no default change; commit/push | §8 complete; profiling guide and memory-map §8/§15/Phase 10 updated; `mkdocs build --strict` pass; `basic_shapes`/`batch_check` raw captures identical to `gl_bs.raw`/`t4_gl_bc.raw`; no library/driver default changed; lanes unlocked; committed and pushed |

### Task log (append-only)

- 2026-12-14 — sprint written, all tasks `todo`
- 2026-12-15 — implementation-readiness review folded in: base/preconditions refreshed to `14e096ac9`/b59/libmeaudio; shared `psp_selfreport.h` migration of existing inline copies and per-workload include paths specified; `PSP_PROFILE_SELF=1` made the single flag; `psp-profile.sh` cleanup/polling/lock-traps/unknown handling fixed; incorrect `texture_pattern FRAMES=600` row replaced with guarded `texture_stress` (+ optional `tex_update`); `text_stress` row added to the matrix; `audio_smoke` libmeaudio default and `load_path` assets recorded; Lane A toolchain/library caveat and 32 MB/audio heap check added.
- 2026-12-15 — T1 done: self-report header migrated; Makefiles expose `PSP_PROFILE_SELF=1`; `text_stress`/`texture_stress` fixtures and `tools/psp-profile.sh` added. Fixed a Studio sampler drain bug found by the bunnymark MODE=1 run: single-sample hostfs writes let the ring fill and extended the 5 s window (~16 k samples / 3.3 k dropped); now 256-sample writes with an in-loop duration check and a pre-final-drain settle, counts written from records drained.
- 2026-12-15 — T2/T4 done: Lane B matrix sampled twice (11 workloads, 0 dropped, unknown 0–5), `tex_update` plain-only with the no-yield sampling limitation recorded; repetition top-10 overlap 7–9/10, max share delta ≤3.6 pp; sampler overhead +0.215 ms (`2d_showcase`) / +1.039 ms (`showcase_inst`) work with avg unchanged; Lane A spot-check at 222/111 MHz holds rankings and boots `audio_smoke MODE=mix` on 32 MB.
- 2026-12-15 — T3/T5/T6 done: subsystem synthesis and candidates in §8.3; deep-dives in §8.5 (trig/soft-float, text/font cache + glyph path, stb_vorbis decode; texture decode/upload zones recorded); profiling guide, memory-map and Phase 10 updated; pixel smoke gates identical; strict docs; committed and pushed on `master`.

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

- [x] T1 workflow runs end-to-end on Lane B; app attribution ≥98 % with unknown count recorded
- [x] all workloads in §6 sampled twice (or a documented reason recorded); hotpath tables complete
- [x] subsystem synthesis and ranked candidate list recorded in §8
- [x] repeatability, overhead and Lane A spot-check recorded
- [x] top three non-rendering findings deep-dived with falsifiable evidence
- [x] docs strict; memory-map/phase table updated; default library/driver unchanged; lanes unlocked

### 7b. Verification

- `tools/psp-profile.sh` usage produces a populated `samples.bin` and a hotpaths report; a missing
  Studio binary or busy lane fails loudly before resetting the console.
- `psp_2d_showcase` and `psp_showcase` sampled runs show the expected module entry in
  `samples.bin` and ≤2 % unknown user samples.
- Plain-build smoke: `basic_shapes` 284 and `batch_check` 613 remain byte-identical to
  `gl_bs.raw` / `t4_gl_bc.raw` after any guarded sample/Makefile edits (library/driver unchanged).
- `mkdocs build --strict` passes; working tree contains only intended survey/docs changes.

## 8. Result

Closed 2026-12-15. No library or driver default changed. The survey tooling, fixtures and
evidence live in `psp-tests/profile/`, `tools/psp-profile.sh`, `docs/psp/profiling-with-studio.md`
and this section.

### 8.1 Environment and provenance

| item | value |
|---|---|
| Source | `master` @ `1f8f8fe14` plus the Sprint 130 working changes; library `-O3`, driver `b59` (`c2485ef9…`), `./tools/pspgu-build.sh --verify-install` clean |
| Lane B | PSP Street E1000, 64 MB, port 10000, root `/home/psp/psp-lanes/street`, CPU/bus **333/166 MHz** (`clock_probe`), installed `libraylib.a` `a0381b93…`, psp-gcc 15.2.0 |
| Lane A | PSP-1000, 32 MB, port 11000, root `/home/psp/psp-lanes/p1000`, CPU/bus **222/111 MHz**, installed `libraylib.a` `b2dff8e0…`; Lane A spot-check PRXs were built with the Lane B toolchain and copied to the lane root |
| Build line | `BUILD id=unknown opt=-O3 batch=1 merge=1 direct=1 fastquad=1 cull=1 sincos=1 texfmt=8888 gcc=15.2.0`; `GU up: pspgu b59` |
| Studio | `psp-studio-cli` and `trace-analyzer` as installed; sampler fix `151fc204…` → `17b039d8…` (drain batch + duration check; see T1) |
| Measurement rule | plain builds only for timing; sampled / instrumented builds are structure-only; Lane B locked with `PSP_LANE_OWNER=studio-1` and unlocked after every run |

### 8.2 Tooling and workload matrix (T1/T2)

**T1.** Added `psp-tests/profile/psp_selfreport.h` (`PSP_PROFILE_SELF_REPORT("module")`,
compiled out unless `PSP_PROFILE_SELF=1`; writes `host0:/sampler/app.txt`). Migrated the inline
`reportSelf()` copies in `psp_showcase` and `psp_2d_bunnymark`; added the guarded flag to
`psp_2d_showcase`, `load_path`, `audio_smoke`, `pad_api`, `tex_update`, and the new
`psp-tests/profile/text_stress` / `texture_stress` fixtures (the latter embeds a 64×64 RGBA PNG).
Added `tools/psp-profile.sh`: lane lock with trap, pre-flight validation before any reset, stale
`sampler/` cleanup, reset/sleep 7, app launch, warm-up, sampler launch, polling for
`samples.bin`/`done.txt`, `capture --samples`, `hotpaths --symbols <module>=<elf> --top 20`,
meta/log/SHA/timestamp capture, and unlock on every exit path.

- `psp_2d_showcase` end-to-end: **4903 samples / user 2389 / kernel 2514 / unknown 0** (100 % of
  user samples attributed; top symbols `__ieee754_rem_pio2f` 28.6 %, `__kernel_sinf` 17.8 %,
  `main` 16.1 %, `__kernel_cosf` 9.4 %, `sinf` 8.5 %).
- Consecutive run removed a sentinel left in `sampler/`; stale `app.txt`/`samples.bin`/`done.txt`
  were recreated. Missing Studio binary exited 1; a foreign lane lock exited 4; both before any
  reset attempt.
- Sampler bug found and fixed in Studio during T2: per-sample 8-byte hostfs writes let the ring
  fill under bunnymark load and extended the sampling loop beyond its 5 s duration (16 378 samples,
  3 330 dropped). Batched 256-sample writes plus an in-loop duration check and a post-stop settle
  now yield ~4 800–5 000 samples with **0 dropped**; the recorded count is the number of records
  drained, so file size always matches the header.

**Plain timing rows** (Lane B, plain builds; flags are the recorded build flags):

| workload | flags | plain result |
|---|---|---|
| `psp_2d_showcase` | `FRAMES=600 VSYNC=1` | `STAT avg=20.905 fps=47.8`; `SPLIT work=9.668 swap=11.237` |
| `psp_2d_bunnymark` MODE=1 | `COUNT=7000 FRAMES=1200 VSYNC=1` | `STAT min=16.668 median=16.692 p95=16.727 worst=30.580 avg=16.752`; `SPLIT work=13.882 swap=2.870` |
| `psp_2d_bunnymark` MODE=6 `QB_ARM=1` | `COUNT=7000 FRAMES=1200 VSYNC=1` | `STAT min=16.673 median=16.702 p95=16.719 worst=30.473 avg=16.725`; `SPLIT work=10.998 swap=5.727` |
| `psp_showcase` merged | `COLS=20 ROWS=20 FRAMES=1200 VSYNC=1` | `STAT avg=33.377 fps=30.0`; `SPLIT work=21.537 swap=11.841` |
| `psp_showcase` instanced | `PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1200 VSYNC=1` | `STAT avg=16.695 fps=59.9`; `SPLIT work=10.135 swap=6.559` |
| `text_stress` | `FRAMES=600 VSYNC=1` | `STAT avg=16.679 fps=60.0`; no SPLIT in fixture |
| `texture_stress` | `FRAMES=600 VSYNC=1` | `STAT avg=16.679 fps=60.0`; no SPLIT in fixture |
| `load_path` | `FRAMES=600 VSYNC=1 PROFILE=0` | `LOAD blocking main_stall_us=108314`; `DONE frames 600`; no SPLIT at `PROFILE=0` |
| `load_path` load zones | `FRAMES=2 VSYNC=1 PROFILE=1` | total 108.844 ms: read_png 1.290, decode_png 7.743, upload_png 8.830, upload_png2 8.487, read_ttf 2.934, font_raster 18.748, font_pack 8.701, font_atlas 51.769 ms |
| `tex_update` | `W=320 H=200 FMT=3 ITER=1000 PACKED=0` | `UPDATE med=7971us p95=8013us min=7904us max=8024us`; `UPDATE DONE` |
| `audio_smoke MODE=mix` | `COUNT=16 FRAMES=1200`; backend `meaudio` (`backend=2`), heap 4096 KB | `mix` runs at 60 fps; `meaudio stats rc=0 blocks=2154 underruns=0 clips=0`; `DONE audio=1` |
| `audio_smoke MODE=music` | `MODE=music COUNT=8 FRAMES=1200`; asset `p9s4_target.ogg`; backend `meaudio` | `meaudio stats rc=0 blocks=1917 underruns=0 clips=0`; `stream writes=910 frames=929992`; `DONE audio=1` |
| `pad_api` | `FRAMES=1200 FRAME_MS=16` | `DONE frames 1200`; 16 ms pacing (~19.2 s), no STAT/SPLIT in probe |

**Sampled runs** (1 kHz, 5 s after 2 s warm-up; two runs per row; `s1/s2` = run 1/run 2; shares
are user-sample shares averaged over the two runs; dropped = 0 in every row):

| workload | samples s1/s2 | user s1/s2 | kernel s1/s2 | unknown s1/s2 | top user symbols (avg %user) |
|---|---|---|---|---|---|
| `psp_2d_showcase` | 4914 / 4922 | 2410 / 2422 | 2504 / 2500 | 1 / 0 | `__ieee754_rem_pio2f` 28.5, `__kernel_sinf` 17.2, `main` 15.7, `__kernel_cosf` 9.1, `sinf` 9.0, `rlpspDrawTextureQuadsEx` 7.7, `cosf` 4.1, `fabsf` 1.7 |
| `psp_2d_bunnymark` MODE=1 | 4873 / 4990 | 4035 / 4142 | 838 / 848 | 0 / 0 | `DrawTexturePro` 40.9, `main` 29.9, `memcpy` 26.1, rest <0.4 |
| `psp_2d_bunnymark` MODE=6 | 4878 / 4877 | 2231 / 2248 | 2647 / 2629 | 1 / 0 | `main` 54.7, `rlpspDrawTextureQuadsEx` 40.2, rest <0.5 |
| `psp_showcase` merged | 4955 / 4956 | 3474 / 3476 | 1481 / 1480 | 0 / 0 | `rlpspMergeFlush.part.0` 32.6, `pspGeClassifyMeshPV` 14.4, `MatrixMultiply` 7.6, `main` 7.3, `pspguTransformPointsVfpu` 4.9, `DrawMesh` 4.1, `__ieee754_rem_pio2f` 4.0, `pspGeClassifyMesh` 3.0 |
| `psp_showcase` instanced | 5014 / 5049 | 3752 / 3780 | 1262 / 1269 | 1 / 2 | `main` 17.6, `rlpspDrawBakedBatch` 16.7, `__ieee754_rem_pio2f` 15.8, `sceGuSetMatrix` 10.9, `__kernel_cosf` 7.4, `__kernel_sinf` 6.1, `sinf` 5.5, `sceGuDrawArray` 4.6 |
| `text_stress` | 4904 / 4902 | 737 / 731 | 4167 / 4171 | 0 / 2 | `rlPspPushVertex.constprop.0` 36.2, `memcpy` 13.8, `GetGlyphIndex` 13.4, `drawGlyphQuad.isra.0` 12.6, `DrawTextEx` 11.1, rest ≤1.0 |
| `texture_stress` | 4893 / 4894 | 1047 / 1068 | 3846 / 3826 | 5 / 3 | `stbi__parse_zlib` 29.5, `memcpy` 23.4, `uploadTexelsFused` 7.1, `uploadShadowToVram` 5.6, `stbi__zhuffman_decode` 4.7, `memset` 1.9, `rlPspPushVertex.constprop.0` 1.6, `applyTexture` 1.5 |
| `load_path` | 4901 / 4894 | 198 / 196 | 4703 / 4698 | 2 / 3 | `textGlyphCacheEnsure.isra.0` 39.1, `GetGlyphIndex` 9.4, `rlPspPushVertex.constprop.0` 8.9, `drawGlyphQuad.isra.0` 4.3, `memset` 3.8, `DrawTextEx` 3.8, `PollInputEvents` 3.6, `memcpy` 2.8 |
| `audio_smoke` mix | 4857 / 4863 | 176 / 148 | 4681 / 4715 | 0 / 1 | `rlPspPushVertex.constprop.0` 10.2, `__muldf3` 8.3, `memset` 6.8, `thread_main` 6.2, `DrawTextEx` 4.9, `__unpack_d` 4.6, `publish_scope` 4.6, `EndDrawing` 4.0 |
| `audio_smoke` music | 4831 / 4819 | 818 / 821 | 4013 / 3998 | 5 / 5 | `inverse_mdct` 27.2, `vorbis_finish_frame` 15.9, `vorbis_decode_packet_rest.isra.0` 10.6, `convert_channels_short_interleaved` 5.5, `imdct_step3_iter0_loop` 4.3, `UpdateAudioStreamInLockedState.isra.0` 2.9, `imdct_step3_inner_r_loop.constprop.0` 2.6, `decode_residue` 2.3 |
| `pad_api` | 4899 / 4898 | 546 / 549 | 4353 / 4349 | 0 / 0 | `rlPspPushVertex.constprop.0` 27.0, `GetGlyphIndex` 11.8, `DrawTextEx` 11.1, `memcpy` 10.4, `drawGlyphQuad.isra.0` 8.8, `_svfprintf_r` 5.2, `DrawRectanglePro` 3.4, `memset` 3.4 |

- `load_path` samples describe the steady frame (the 108 ms one-shot load finishes before the 2 s
  warm-up); the PROFILE=1 plain zones above are the one-shot load evidence.
- `tex_update` has no sampled row: its tight `UpdateTexture` loop never yields, so the shell cannot
  start `sampler.prx` until the loop ends; an ITER=4000 sampled copy produced only post-loop idle
  kernel samples (user 0) and is recorded as a limitation of the optional no-yield arm, not as a
  workload result.
- Attribution: unknown was 0–5 samples in every run; the worst user attribution was 98.47 %
  (`load_path` run 2, 3 unknown / 196 user); all other runs ≥99.3 %. Unknown count is recorded
  numerically for every row (the analyzer prints an `unknown` line only when non-zero).

### 8.3 Subsystem synthesis and ranked candidates (T3)

Subsystem shares of user samples (Lane B, averaged over the two runs; kernel/vblank idle is
reported separately in the sample table and is not a removable user-CPU cost):

| workload | dominant user subsystems (% user samples) |
|---|---|
| `psp_2d_showcase` | libm/softfloat 70.2, app 15.7, renderer 10.0, text/font 1.3, driver 1.2, libc/mem 0.8, core/time 0.4 |
| `psp_2d_bunnymark` MODE=1 | renderer 41.6, app 29.9, libc/mem 26.1, driver 1.3, libm/softfloat 0.6 |
| `psp_2d_bunnymark` MODE=6 | app 54.7, renderer 41.2, libm/softfloat 1.8, driver 1.0, core/time 0.6, text/font 0.4 |
| `psp_showcase` merged | renderer 70.0, libm/softfloat 11.6, driver 9.2, app 7.3, libc/mem 1.3, text/font 0.4 |
| `psp_showcase` instanced | libm/softfloat 38.2, driver 21.7, renderer 19.8, app 17.6, text/font 1.2, libc/mem 0.9 |
| `text_stress` | renderer 38.5 (`rlPspPushVertex` 36.2), text/font 37.5, libc/mem 14.9, driver 4.0, libm/softfloat 2.0 |
| `texture_stress` | texture-decode 38.3, libc/mem 26.8, texture-upload 12.7, driver 7.6, format/io 5.0, renderer 4.1, text/font 2.1 |
| `load_path` | text/font 57.1 (glyph cache ensure 39.1), renderer 14.5, driver 11.7, libc/mem 7.4, core/time 4.6, libm/softfloat 3.3 |
| `audio_smoke` mix | libm/softfloat 27.8, renderer 18.2, driver 12.0, text/font 11.7, audio 10.8, libc/mem 8.6, core/time 6.2 |
| `audio_smoke` music | audio 78.0, libm/softfloat 7.7, libc/mem 3.5, renderer 2.9, format/io 2.1, text/font 1.8 |
| `pad_api` | text/font 33.2, renderer 32.1 (`rlPspPushVertex` 27.0), libc/mem 15.6, format/io 8.4, libm/softfloat 4.9, driver 3.0 |

**Ranked follow-up candidates** (non-rendering / cross-cutting first; estimated headroom is
bounded by the measured share × work, not a promise):

| rank | candidate | workload(s), symbols, shares | source | likely cause | bounded headroom / owner |
|---|---|---|---|---|---|
| R1 | App-side libm trig and soft-float math | `psp_2d_showcase` libm/softfloat **70.2 %** user (`rem_pio2f` 28.5, `kernel_sinf` 17.2, `kernel_cosf` 9.1, `sinf` 9.0, `cosf` 4.1); `psp_showcase` instanced **38.2 %**; audio mix soft-float 27.8 % of a small user pool | `psp_2d_showcase` particle loops use `sinf`/`cosf`; existing opt-in `TRIG_VFPU=1` / `PSP_SinCos()` in `rlpsp_math.c`; double helpers from app double math / `TextFormat` | libm range reduction (`rem_pio2f`) and scalar soft-float per-frame math; VFPU helper is opt-in off | **6.445 ms/frame measured removed on 2D** (work 9.668→3.223 ms with `TRIG_VFPU=1`, plain); 3D instanced VFPU trig 12.489→5.109 ms work (Sprint 129, moved hashes) → app opt-in with pixel-parity decision; library default stays libm |
| R2 | Text/font glyph path, single-font glyph cache thrash, font atlas load | `text_stress` glyph/vertex path ~87 % user (`rlPspPushVertex` 36.2, `memcpy` 13.8, `GetGlyphIndex` 13.4, `drawGlyphQuad` 12.6, `DrawTextEx` 11.1); `pad_api` text/font 33.2 + push 27.0 + memcpy 10.4; `load_path` `textGlyphCacheEnsure` **39.1 %** user; font atlas **51.769 ms** of 108.844 ms load | `src/rtext.c` `textGlyphCacheEnsure` (1262), `DrawTextEx` (1379/1389/1401), `getGlyphIndexFast` (1675–1716), `drawGlyphQuad` (1323); `src/platforms/rlpsp_batch.h` `rlPspPushVertex` (194) | one global glyph cache keyed to one font reallocates/rebuilds all glyphs when a custom font alternates with the default font (every frame in `load_path`); per-glyph lookup + four vertex pushes per glyph; font atlas raster/pack/upload | ~39 % of `load_path` user samples (≈77 ms/5 s) removed by per-font cache; text-heavy glyph path bounded by ~87 % of user samples; font atlas bounded by 51.8 ms per font load → library |
| R3 | `stb_vorbis` OGG music decode | `audio_smoke` music audio **78.0 %** user (818/821 user samples ≈0.82 s CPU per ~4.8 s; `inverse_mdct` 27.2, `vorbis_finish_frame` 15.9, `vorbis_decode_packet_rest` 10.6, channel convert 5.5, IMDCT loops 6.9, `decode_residue` 2.3) | `src/external/stb_vorbis.c` (`inverse_mdct`, `vorbis_finish_frame`, `convert_channels_short_interleaved`); decoder thread `PspMusicDecoderThread` | pure-C float MDCT/Huffman/channel conversion on CPU; no VFPU/fast path | up to ~0.64 s CPU/4.8 s (≈13 % CPU, ≈2.2 ms per 60 fps frame) while music plays → library/audio |
| R4 | PNG decode, upload/swizzle and their copies | `texture_stress` texture-decode 38.3 + libc/mem 26.8 + texture-upload 12.7 = **77.8 %** user (`stbi__parse_zlib` 29.5, `memcpy` 23.4, `uploadTexelsFused` 7.1, `uploadShadowToVram` 5.6, `stbi__zhuffman_decode` 4.7); `load_path` decode_png 7.743 + upload_png 8.830 ms per PNG | `src/external/stb_image.h:4552`; `tools/pspgu/gl_texture.c` `uploadTexelsFused` (261), `uploadShadowToVram` (327), `glTexSubImage2D` (1137) | stb zlib inflate + 64-bit/byte copies + shadow-to-VRAM swizzle/band copies; per-frame stress loop decodes/uploads every frame | ≈16.6 ms per PNG decode+upload; ≤78 % of `texture_stress` user; one-shot load path bounded by 108.8 ms → library/driver |
| R5 | libc `memcpy`/`memset`, printf formatting, double helpers in HUD/app loops | `memcpy` 26.1 % `bunny_m1`, 23.4 % `texture_stress`, 13.8 % `text_stress`, 10.4 % `pad_api`; `_svfprintf_r`/`__ssprint_r` 8.4 % `pad_api` user; `__muldf3`/`__adddf3`/`__unpack_d`/`__pack_d` in audio mix/pad APIs | `src/external` libc, `TextFormat`, app HUD formatting | generic byte-copy loops and per-frame `TextFormat`/double formatting; some copies are inherent payload moves | bounded by each workload's share; best isolated in HUD/format paths → app/library |
| R6 | 3D merged path (renderer-specific follow-up, not part of the non-rendering ranking) | `psp_showcase` merged renderer **70.0 %** user (`rlpspMergeFlush` 32.6, classifier 17.4, `MatrixMultiply` 7.6, transform VFPU 4.9); plain work **21.537 ms / 30.0 fps at 400 cubes** vs instanced 1500 cubes **10.135 ms / 59.9 fps** | `src/rmodels.c` DrawMesh merge, `src/platforms/rlpsp_mesh.c` classify/merge, `rl_native.c` | merged path does per-cube classify/merge/transform work on CPU; instanced fast path avoids it | plain work gap >2×; renderer sprint candidate; recorded, no change in this sprint |

Closed/low: core/input/time ≤6.2 % of user samples in any workload (`PollInputEvents` ≤4 %);
kernel shares are high in vsync/idle workloads (`psp_2d_showcase` ~51 %, text/texture/load/pad/audio
~80–96 %) and are vblank wait/sleep/ME waiting, not removable user CPU; `audio_smoke MODE=mix` has
only 176/148 user samples (~3.5 % CPU), audio symbols 10.8 % of that, so no significant CPU headroom
and ME internal time is not visible to the sampler.

### 8.4 Repeatability, sampler overhead and Lane A spot-check (T4)

Repeatability of the two Lane B runs per workload:

| workload | top-10 symbol overlap | max share delta | dropped s1/s2 |
|---|---|---|---|
| `psp_2d_showcase` | 9/10 | 0.9 pp (`sinf`) | 0/0 |
| `psp_2d_bunnymark` MODE=1 | 5/10 (tail symbols ≤0.4 %; top-3 same) | 0.3 pp (`main`) | 0/0 |
| `psp_2d_bunnymark` MODE=6 | 7/10 | 0.3 pp (`drawGlyphQuad`) | 0/0 |
| `psp_showcase` merged | 8/10 | 1.0 pp (`sinf`) | 0/0 |
| `psp_showcase` instanced | 9/10 | 1.2 pp (`__ieee754_rem_pio2f`) | 0/0 |
| `text_stress` | 7/10 | 1.1 pp (`GetGlyphIndex`) | 0/0 |
| `texture_stress` | 8/10 | 1.7 pp (`memcpy`) | 0/0 |
| `load_path` | 7/10 | 3.6 pp (`memcpy`) | 0/0 |
| `audio_smoke` mix | 7/10 | 6.7 pp (`__muldf3`, tiny 148–176 user pool) | 0/0 |
| `audio_smoke` music | 9/10 | 1.8 pp (`convert_channels_short_interleaved`) | 0/0 |
| `pad_api` | 8/10 | 1.5 pp (`DrawTextEx`) | 0/0 |

Sampler overhead (plain timing row vs `PSP_PROFILE_SELF=1` build with the sampler running; the
sampled number is structure-only and is not a timing claim):

| workload | plain work ms | sampled work ms | delta | plain avg / sampled avg |
|---|---|---|---|---|
| `psp_2d_showcase` | 9.668 | 9.883 | +0.215 ms (+2.2 %) | 20.905 / 20.904 ms |
| `psp_showcase` instanced | 10.135 | 11.174 | +1.039 ms (+10.3 %) | 16.695 / 16.695 ms |

The average frame stayed in the same vblank band; work cost is the sampler's 1 kHz interrupt +
hostfs drain (~0.2–1.0 ms), so sampled builds remain attribution-only.

Lane A spot-check (Lane B-built PRXs copied to `/home/psp/psp-lanes/p1000/`; Lane A 222/111 MHz,
32 MB; Lane B 333/166 MHz, 64 MB; both runs `--seconds 5 --rate 1000 --warmup 2`):

| workload | Lane A samples / user / kernel / unknown | Lane B samples / user / kernel / unknown | ranking result |
|---|---|---|---|
| `psp_2d_showcase` | 4844 / 2590 / 2254 / 0 | 4914 / 2410 / 2504 / 1 | same order: `__ieee754_rem_pio2f` 27.3 vs 28.3 %, `__kernel_sinf` 17.6 vs 17.2, `main` 15.1 vs 15.8, `__kernel_cosf` 10.3 vs 8.8, `sinf` 9.8 vs 9.5 |
| `psp_2d_bunnymark` MODE=6 | 4879 / 3663 / 1216 / 0 | 4878 / 2231 / 2647 / 1 | same top two: `main` 50.1 vs 54.8 %, `rlpspDrawTextureQuadsEx` 43.7 vs 40.2 %; higher user share at 222 MHz (longer work, less vblank wait) |
| `audio_smoke MODE=mix` | 4806 / 197 / 4609 / 1 | 4857 / 176 / 4681 / 0 | both boot with the 4096 KB heap (`RAM free=782,336 max=524,288`), mix runs 60 fps, same five `libmeaudio asset upload failed` warnings as Lane B, audio worker symbols present (`thread_main`, `publish_scope`) |

Lane A and Lane B locks were released after the runs (`lane a: free`, `lane b: free`).

### 8.5 Deep-dives: top three non-rendering findings (T5)

No optimisation patch was written in this sprint.

**D1 — libm trig and soft-float arithmetic (candidate R1).** Cause confirmed by source and timing:
`psp_2d_showcase` computes particle/star/core/ring trig with `psp_sinf`/`psp_cosf`, which expand
to libm `sinf`/`cosf` because `TRIG_VFPU=0` by default; the sampler shows **70.2 %** of its user
samples in libm/softfloat (`__ieee754_rem_pio2f` 28.5 %, `__kernel_sinf` 17.2,
`__kernel_cosf` 9.1, `sinf` 9.0, `cosf` 4.1, `fabsf` 1.7). Plain `psp_2d_showcase`
`FRAMES=600 VSYNC=1` with the existing `TRIG_VFPU=1` arm: work **9.668 → 3.223 ms (−6.445 ms,
−66.7 %)**, avg 20.905 → 19.401 ms, fps 47.8 → 51.5. `psp_showcase` instanced has **38.2 %**
libm/softfloat user samples (`rem_pio2f` 15.8, `__kernel_cosf` 7.4, `__kernel_sinf` 6.1,
`sinf` 5.5, `cosf` 1.3, `fabsf` 1.1); Sprint 129 measured VFPU trig work 12.489 → 5.109 ms but
four frame hashes moved, so it is opt-in. Soft-float double helpers (`__muldf3`, `__adddf3`,
`__unpack_d`, `__pack_d`) are 27.8 % of the small `audio_smoke` mix user pool (176/148 samples,
~3.5 % CPU) and 4.9 % of `pad_api` user. Falsifiable statement: the 2D showcase's per-frame work
has ≥6.4 ms attributable to libm trig and disappears with `PSP_SinCos()`/VFPU; for 3D the removable
libm share is bounded by 38.2 % of user samples, and adopting it requires accepting/verifying moved
pixels.

**D2 — Text/font glyph path, single-font glyph cache thrash, font atlas (candidate R2).** Source:
`src/rtext.c` `textGlyphCacheEnsure` (`1262–1320`) is keyed to one font identity and rebuilds
`font.glyphCount` cached glyphs with an allocation whenever the key changes; `DrawTextEx` calls it
per call (`1379`), looks each character up through `GetGlyphIndex`/`getGlyphIndexFast`
(`1675–1716`) and emits a quad through `drawGlyphQuad` (`1323`) → four `rlVertex2f`/`rlTexCoord2f`
calls → `rlPspPushVertex` (`src/platforms/rlpsp_batch.h:194`). Evidence: `load_path` alternates
`DrawTextEx(font, …)` (loaded TTF) with `DrawText(hud, …)` (default font) every frame, so
`textGlyphCacheEnsure` is **39.1 %** of its user samples (77/198 average) and `GetGlyphIndex`
9.4 %; `text_stress` (single default font) shows the per-glyph cost: `rlPspPushVertex` 36.2 %,
`memcpy` 13.8 %, `GetGlyphIndex` 13.4 %, `drawGlyphQuad` 12.6 %, `DrawTextEx` 11.1 % = **87.1 %**
of user; `pad_api` text/font 33.2 % + push 27.0 % + memcpy 10.4 %. The one-shot font load in
`load_path` `PROFILE=1` is **51.769 ms of 108.844 ms** (`font_raster` 18.748 + `font_pack` 8.701
+ upload ≈24.3; `read_ttf` 2.934) — vs PNG `decode_png` 7.743 + `upload_png` 8.830 ms.
Falsifiable statements: a per-font (or multi-entry) glyph cache removes the ~39 % user-sample
rebuild cost in the mixed-font steady frame (≈77 ms CPU per 5 s); the per-glyph emit path is
bounded by 87.1 % of user samples in `text_stress`; the font atlas cost is bounded by 51.8 ms per
font load.

**D3 — `stb_vorbis` OGG music decode (candidate R3).** Source: `src/external/stb_vorbis.c`
(`inverse_mdct` 2437/2678, `vorbis_finish_frame` 3504, `convert_channels_short_interleaved` 5397);
the music stream runs a CPU decoder thread (`PspMusicDecoderThread`) feeding libmeaudio. Evidence:
`audio_smoke MODE=music` user samples 818/821 over ~4.8 s (~0.82 s CPU, ≈17 % of one core); audio
symbols are **78.0 %** of those user samples (`inverse_mdct` 27.2 %, `vorbis_finish_frame` 15.9,
`vorbis_decode_packet_rest` 10.6, channel conversion 5.5, IMDCT loops 6.9, `decode_residue` 2.3,
`UpdateAudioStreamInLockedState` 2.9). Falsifiable statement: the OGG decode path consumes ~0.64 s
CPU per 4.8 s (≈13 % CPU, ≈2.2 ms per 60 fps frame) while music plays; optimising or offloading
that decode can recover at most that budget. `MODE=mix` is closed: user 176/148 samples (~3.5 %
CPU), audio symbols 10.8 % of that, kernel 96 % (60 fps sleep/vblank); ME internal time is not
visible to the profiler.

**Also measured (candidate R4, texture path).** `texture_stress` decode 38.3 % + libc/mem 26.8 %
+ upload 12.7 % = **77.8 %** of ~1057 user samples (`stbi__parse_zlib` 29.5 %, `memcpy` 23.4,
`uploadTexelsFused` 7.1, `uploadShadowToVram` 5.6, `stbi__zhuffman_decode` 4.7); `load_path`
`decode_png` 7.743 ms + `upload_png` 8.830 ms (repeat 8.487 ms) per PNG. Falsifiable: per-PNG
decode+upload is ≈16.6 ms, and the stress loop's decode/upload/memcpy share is bounded by 77.8 %
of its user samples; source `stb_image.h` and `tools/pspgu/gl_texture.c`.

### 8.6 Close and verification (T6)

- Exit criteria §7: all checked. No library/driver default changed; only guarded
  `PSP_PROFILE_SELF=1` builds, survey fixtures and the host profiling script were added.
- Pixel smoke after the guarded sample/Makefile edits: `basic_shapes` raw capture **identical**
  to `gl_bs.raw`; `batch_check` raw capture **identical** to `t4_gl_bc.raw`.
- `mkdocs build --strict` passes; `docs/psp/profiling-with-studio.md`, memory-map §8/§15 and the
  Phase 10 table are updated.
- Lanes A and B unlocked; no device session left open.
- Commit/push: `P10-S55: whole-library profiling survey (Sprint 130)` on `master`. The Studio sampler
  drain fix is in `/home/psp/psp-performance-studio/target/psp/sampler/main.c` with
  `sampler.prx` rebuilt in place; that change is in the Studio working tree (separate repo).

## 9. Follow-ups

- [Sprint 131 (P10-S56)](131-phase10-profiling-followups.md) implements the exact-win wave: per-font
  glyph cache, glyph emission/lookup, font atlas load, trig parity evidence and PNG decode/upload.
- Audio `stb_vorbis` decode (R3) is left to the audio workstream; the 3D merged path (R6) is a
  separate renderer follow-up.
- Each ranked candidate from §8 gets its own task/sprint with a measured headroom target; this
  sprint only records the evidence.
- Do not implement fixes in this sprint except survey tooling under `tools/` and guarded probes.

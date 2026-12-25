# Sprint 159 (P13-S17) — Others corpus assessment

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S17 |
| Branch / base commit | `master` @ `9d0536fac` (155 closed; 145/153/154 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B) |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); readiness rebuild of `embedded_files_loading`: PRX `f0b5dfcf…` (2,745,666 B), ELF `3ebb50eb…`; log marker `BUILD id=a66fe8dbc-dirty opt=-O3 … gcc=15.2.0` + `GU up: pspgu b64` |
| Tasks | 0/4 done |
| Status | **Ready for implementation** — readiness review 2026-12-25 on `9d0536fac`/b64: existing port re-verified on current default (`877460d7…` ×2, matches 2026-12-17 pair), capability facts for the other three rows code-backed (`gl_scissor_shapes` stencil blocked; `raylib_opengl_interop` drop; `rlgl_standalone` ledger reason stale, PSP rewrite feasible), Lane B harness/capture procedure corrected |

## 0. Handover

**Situation.** The `others` category has four upstream samples:
`embedded_files_loading` is already ported (2026-12-17; re-verified on the
current default in readiness); `gl_scissor_shapes` is pending/blocked
(stencil unsupported — confirmed in driver/GE); `raylib_opengl_interop` is
pending/drop (desktop GL interop — confirmed: GLSL/VAO/VBO/shader API
absent); `rlgl_standalone` is pending/blocked with a **stale** reason
(`rl*` wrappers are exported — 110 symbols; the real desktop-only parts are
GLFW and the GL 3.3 Core context, so a PSP rewrite via `InitWindow` +
`rl*` calls fits). This small sprint audits and finalizes those four
ledger rows, ports/rewrites any that fit current capabilities, and records
exact reasons for the rest.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — category tables/
   porting recipe; the `others` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S1 (024)](024-phase13-harness-and-tier-a.md), [P13-S2 (025)](025-phase13-texture-paths.md),
   [P13-S12 (063)](063-phase13-audio-sound-and-music.md) — harness,
   capture wait and runtime evidence rules.
3. `psp-tests/samples/others/embedded_files_loading/`, the four
   `examples/others/*.c` sources and resources; `tools/pspgu/` capability
   facts (stencil/scissor) read-only; `src/rlgl.h` exports note in Phase 13.

**First action.** Verify the existing `embedded_files_loading` port's
capture pair/evidence and ledger row; then classify the three remaining
samples against current code capabilities before deciding port vs drop.

**Readiness audit (2026-12-25).** Verified on `9d0536fac` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; evidence
`/home/psp/evidence/p13s17/readiness-summary.md`, `readiness-embedded.log`,
`readiness-embedded_{1,2}.raw`, `readiness-compile-audit.log`. Keep these
pinned while implementing:

- **Lanes/driver/library.** Lanes A/B free; driver `b64` verified
  (`pspgu-build.sh --check`, no rebuild); default libraries Lane B
  `d61e1e8a…`, Lane A `cf75fa50…`; no library/header install needed.
  `examples/plants/` untracked — leave.
- **`embedded_files_loading` already PASSes on the current default.**
  `make -C psp-tests/samples/others/embedded_files_loading NATIVE=1` builds
  (PRX `f0b5dfcf…`, ELF `3ebb50eb…`). Lane B run: `BUILD id=a66fe8dbc-dirty
  opt=-O3 batch=1 merge=1 direct=1 fastquad=1 cull=1 sincos=1 texfmt=8888
  gcc=15.2.0`, `GU up: pspgu b64`, 600 frames at 60 fps, `SOUND play
  frame=30/270/510`, audio `blocks=822 underruns=0 clips=0`, `DONE frames
  600`, `sceKernelSleepThread()`. Two captures after `DONE` are 391,734 B
  each with sha256 `877460d7…`, byte-identical to the 2026-12-17 archived
  pair (`/home/psp/evidence/p13-ports/embedded_{1,2}.raw`). T1 only needs
  the refreshed build/log/capture pair in `/home/psp/evidence/p13s17/` and
  a ledger note update.
- **`gl_scissor_shapes` is blocked (evidence-backed).** Source
  `examples/others/gl_scissor_shapes.c:46` includes `<GL/gl.h>`;
  `:53-76` uses `glClear(GL_STENCIL_BUFFER_BIT)`, `glEnable(GL_STENCIL_TEST)`,
  `glStencilMask`, `rlColorMask`, `glStencilFunc`, `glStencilOp`,
  `glDisable(GL_STENCIL_TEST)`. Driver `tools/pspgu/` has **0** stencil
  references; `glEnable`/`glDisable` (`tools/pspgu/gl_state.c:106-141`,
  `:143-172`) supports `GL_SCISSOR_TEST` (`:119`, `:156`) but has no
  `GL_STENCIL_TEST` case; `glClear` (`:34-60`) drops `GL_STENCIL_BUFFER_BIT`
  (returns when bits==0, `:54`); `glColorMask` exists (`:264-270`).
  PSPSDK `GL/gl.h:1258-1262` declares `glStencil*`, but installed
  `libGL.a` defines **0** `glStencil*` symbols and `libpspgu_native.a`
  none; native `libraylib.a` exports **0** `rlColorMask` (only
  `rlgl.h:2106` under `RLGL_IMPLEMENTATION`) and no raw `gl*` (native
  shims are `rlnGl*`). Compile succeeds; link fails on `glClear`,
  `glEnable`, `glDisable`, `glStencilMask/Func/Op`, `rlColorMask`; the GE
  has no stencil buffer. T2 must keep the row non-ported: choose `blocked`
  with trigger "stencil buffer/GL_STENCIL_* absent from GE/driver" or
  `drop` ("no PSP equivalent; would need a new CPU mask rewrite outside
  this sprint") and record the resulting totals in T3.
- **`raylib_opengl_interop` is drop (evidence-backed).** Source
  `examples/others/raylib_opengl_interop.c:33-44` desktop GL/glad;
  `:79-83` `LoadShader` on GLSL-only resources
  (`examples/others/resources/shaders/glsl{100,120,330}/point_particle.{vs,fs}`);
  `:100-111` `GLuint`/VAO/VBO calls; `:115` `GL_PROGRAM_POINT_SIZE`;
  `:136-152` `glUseProgram`/`glUniform*`/`glDrawArrays(GL_POINTS)`.
  Compile fails at `:100` (`unknown type name 'GLuint'`); driver has **0**
  VAO/VBO/shader-program/uniform symbols; `src/platforms/rl_native.c:688-700`
  shader entry points are unimplemented stubs (`rlLoadShaderProgram`
  returns 0, locations -1); Phase 13 `G9` records no programmable shader
  pipeline. No rewrite in this sprint.
- **`rlgl_standalone` ledger reason is stale; rewrite is feasible.**
  `src/libraylib.a` exports **110** `rl*` symbols, including `rlglInit`,
  `rlglClose`, `rlViewport`, `rlClearColor`, `rlClearScreenBuffers`,
  `rlEnableDepthTest`, `rlDrawRenderBatchActive`, `rlMatrixMode`,
  `rlLoadIdentity`, `rlOrtho`, `rlPushMatrix`/`rlPopMatrix`, `rlTranslatef`,
  `rlRotatef`, `rlScalef`, `rlSetMatrixModelview`/`rlSetMatrixProjection`
  (implemented `rl_native.c:671-679` → `rl_native_math.c:191`, used by
  `rmodels.c:1934-1935`). `rlBegin`/`rlEnd`/`rlColor4ub`/`rlColor3f`/
  `rlVertex2f`/`rlVertex3f` are static inline under `PSP_BATCH=1`
  (`src/platforms/rlpsp_batch.h:148,165,180,188,466,467`); existing ported
  `shapes_rlgl_triangle`/`shapes_rlgl_color_wheel` prove the path in a
  raylib window. Desktop-only parts of
  `examples/others/rlgl_standalone.c`: `:71` `GLFW/glfw3.h` (fatal on
  PSP), `:129-167` GLFW/GL3.3 context + `rlLoadExtensions` +
  `rlglInit`, `:194,246-247` GLFW loop/swap/poll; the drawing code
  (`:284-460`) is pure `rl*`. Do **not** call `rlLoadExtensions` (not
  exported by native library; GL11 no-op at `rlgl.h:2694`), do not define
  `RLGL_IMPLEMENTATION` (`:66`), and do not call `rlglInit` twice
  (`InitWindow` already calls it at `src/rcore.c:702`; `InitPlatform` at
  `:681` / `rcore_psp.c:1193+` brings up EGL/pspgu). Rewrite target:
  `psp-tests/samples/others/rlgl_standalone/` at 480×272 with `InitWindow`,
  bounded 600-frame loop, `DONE frames N` + `sceKernelSleepThread()`,
  `psp_input.h` for keys, no assets; expect ledger `ported` or record the
  exact blocker.
- **Harness trap — do not use `psp-tests/samples/run_sample.sh` on Lane B**
  (hardcodes `PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`; sprint 128 note).
  Use the verified Lane B procedure in **Commands**. **Do not pipe
  `psp-lane.sh lock` into `tail`/`head`**: the persistent lock-holder
  subshell inherits the pipe and it never closes (this hung a readiness
  command); call it directly or redirect to a file. Captures after `DONE`
  via `pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"`, `sleep 3`, check
  391,734 B, repeat `_2`, `cmp`.
- **T3 docs to update.** Ledger `others` rows and Totals
  (`docs/psp/phases/13-samples-porting/ledger.md:13,20-28,290-297`),
  Phase 13 index status line 5, category table `others` audit cell
  (`:36`), wave list (`:473`), sprint row/status; `mkdocs build --strict`.
  No switch/default changes; `memory-map.md` §15 unchanged.

**Hard rules.**

- **Never edit `examples/`.** Copy sources/resources into
  `psp-tests/samples/others/<name>/` with provenance notes.
- **No driver/platform/library change.** If a capability is missing, mark
  `blocked`/`drop` with the exact reason/trigger; do not add stencil/driver
  support here.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s17/`.
- **Ledger discipline.** Update rows/totals in
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check if needed; leave `examples/plants/` untouched.
- **Lane B capture procedure.** Use the lane env/PATH, `psp-lane.sh run`
  and `pspsh -p 10000 -e "scrshot …"` as in **Commands**; do not use
  `psp-tests/samples/run_sample.sh` on Lane B (hardcodes Lane A paths).

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild

# build the sample (library d61e1e8a… unchanged; no install needed)
make -C psp-tests/samples/others/embedded_files_loading NATIVE=1
cp psp-tests/samples/others/embedded_files_loading/embedded_files_loading.prx "$HOSTFS/p13_embedded.prx"

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S17 others corpus"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run p13_embedded.prx 25 > /home/psp/evidence/p13s17/embedded.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/p13_embedded_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/p13_embedded_2.raw"; sleep 3
cmp "$HOSTFS/p13_embedded_1.raw" "$HOSTFS/p13_embedded_2.raw" && sha256sum "$HOSTFS"/p13_embedded_*.raw
cp "$HOSTFS"/p13_embedded_*.raw /home/psp/evidence/p13s17/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the
verified Lane B procedure. For a new sample directory, copy the
`embedded_files_loading` Makefile pattern (`TARGET = <name>`; `include
../../Makefile.inc`).

**Do not touch.** `examples/`, `tools/pspgu/*`, library/input/driver core
code, other categories, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve all four `others` samples: verify the existing port's evidence, port
or rewrite any remaining sample that fits current capabilities, and record
explicit `drop`/`blocked` verdicts with reasons for the rest; keep the
ledger and category totals consistent.

## 2. Why now

The category is tiny and blocks the final all-corpus audit (P13-S18). Its
three remaining rows have stale/blanket verdicts; a source/capability check
now turns them into evidence-backed decisions.

## 3. Scope

**In:** `psp-tests/samples/others/**` (copies/resources/rewrites/provenance),
sample-local harness adjustments if needed, `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/`, driver/renderer/library changes, new stencil/GL-interop
support, other categories, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` (`4903f2d0…`) verified; current library
      (`d61e1e8a…`/`cf75fa50…`) and sample harness build.
- [x] `embedded_files_loading` builds and runs on the current default; its
      existing evidence is recorded and the 2026-12-25 rebuild reproduces
      the archived pair (`877460d7…` ×2).
- [x] Current capabilities for stencil/scissor and `rl*` exports verified
      from code/headers (driver has no stencil; 110 `rl*` symbols exported;
      shader/VAO/VBO API absent); ledger `others` rows archived.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit the four `others` rows.** Confirm `embedded_files_loading` port/evidence; source-scan `gl_scissor_shapes`, `raylib_opengl_interop`, `rlgl_standalone` for capabilities, assets and missing features/gates; write the verdict table. | `todo` | all 4 rows with file:line/capability evidence; no code change | `/home/psp/evidence/p13s17/t0-audit.md` |
| T1 | **Verify or re-port `embedded_files_loading`.** Rebuild/run and capture twice (or verify archived capture pair/hash/build marker); correct ledger note if evidence was stale. | `todo` | two identical captures/build marker; ledger `ported` accurate | captures/logs |
| T2 | **Resolve `gl_scissor_shapes` and `rlgl_standalone`.** Test/verify the documented blockers: stencil/scissor support for the former and exported `rl*` wrapper/link options for the latter; port or rewrite only if it fits existing capabilities without core/driver change, otherwise mark `blocked`/`drop` with exact trigger/owner. | `todo` | decision with measured/source evidence; captured port where feasible; remaining rows have explicit verdict | notes/captures |
| T3 | **Finalize `raylib_opengl_interop` and close docs/ledger.** Record `drop` (desktop GL interop) with reason; update all rows/totals, Phase 13 table, `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `9d0536fac` + driver `b64` + libmeaudio `595b84f`: lanes free; default libs `d61e1e8a…`/`cf75fa50…`; `embedded_files_loading` rebuilt with the current toolchain (PRX `f0b5dfcf…`, ELF `3ebb50eb…`) and run on Lane B (`BUILD id=a66fe8dbc-dirty opt=-O3 … gcc=15.2.0`, `GU up: pspgu b64`, 600 frames/60 fps, sound frames 30/270/510, audio 0/0, `DONE frames 600`); two captures 391,734 B identical `877460d7…`, matching the 2026-12-17 pair. Code audit: `gl_scissor_shapes` needs stencil (driver 0 stencil refs, `glEnable`/`glClear` drop it, libGL 0 `glStencil*`, no `rlColorMask` in native lib) → blocked/drop; `raylib_opengl_interop` desktop GLSL/VAO/VBO (compile fails `GLuint`, driver 0 shader symbols, `rl_native.c:688-700` stubs) → drop; `rlgl_standalone` reason stale — 110 `rl*` symbols exported and inline batch vertex funcs work, desktop-only part is GLFW/GL3.3 (`:71,129-167,194,246-247`), rewrite via `InitWindow` + `rl*` fits; corrected the sprint commands to the verified Lane B procedure (`run_sample.sh` hardcodes Lane A paths; do not pipe `lock` into `tail`). Evidence `/home/psp/evidence/p13s17/readiness-summary.md`, `readiness-embedded*`, `readiness-compile-audit.log`. Status → ready for implementation.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 4 `others` rows resolved with evidence | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| docs | ledger totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 4 others samples | rows classified | — | T0 |
| verify | | embedded_files_loading | captures/hash | — | two identical |
| close | | ledger | ported/blocked/drop total | — | 4 rows |

## 8. Exit criteria

- [ ] Every `others` row has an evidence-backed verdict; ported samples
      have build marker + two identical captures.
- [ ] No renderer/driver/library change; ledger and Phase 13 totals
      consistent; docs strict; evidence archived; lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any capability request (stencil/rl* exports) is a named Phase 6/10
  follow-up with an owner/trigger.
- All-corpus audit/close is P13-S18 (160).

# Sprint 138 (P15-S2) — Transparent cooked asset resolution and pipeline integration

| | |
|---|---|
| Roadmap phase | [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Sprint | P15-S2 (follows P15-S1 / Sprint 137) |
| Branch / base commit | `master` @ `2ff109e1b` (137 closed 2026-12-24 at `5d38ed712`); driver pspgu `b64` `4903f2d0…`; Lane B library hashes: `=0` `0ff19aa6…`, `=1` `96ee1140…` (archives embed `__DATE__`, so hashes vary per build) |
| Started / closed | 2026-12-17 (written) / 2026-12-24 (closed) |
| Build number(s) | library rebuilt for `PSP_COOKED_ASSETS=0` (control) and `=1` (candidate); driver `b64` installed on both lanes |
| Tasks | 6/6 done (T0–T5) |

## 0. Handover

**Situation.** Sprint 137 delivers the PSPA1 container, `tools/psp-asset/psp-cook` (single-file texture and
mesh) and the explicit loaders `PSP_LoadTextureCooked` / `PSP_LoadCookedMesh`. A raylib developer targeting
PSP still has to change game code to call those loaders. This sprint makes cooked assets an implementation
detail of the PSP build/deploy: standard `LoadTexture("a/b.png")` and `LoadModel("a/b.obj")` resolve a cooked
sibling `a/b.png.pspa` / `a/b.obj.pspa` when it is deployed, and fall through to today's loader when it is
not. The host CLI gains recursive cooking, an asset rule file and an incremental cache, and a dedicated probe
proves the acceptance test: the same source renders identically with its PNG/OBJ removed from the device and
only the `.pspa` present.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §5 (Phase 15), §9 (traps), §11.3 (psp-forge reference), §15.1/§15.3
   (build switches, sample flags) — constraints and where switches live.
2. [PSPA1 spec](../specs/psp-cooked-assets.md) — the container contract; this sprint adds no new binary kind,
   only the sibling-path convention and loader dispatch.
3. [Phase 15](../phases/15-asset-pipeline/index.md) — extension rings and non-goals.
4. Existing code: `src/rtextures.c:4558` (`LoadTexture`), `src/rmodels.c:1131-1170` (`LoadModel`, common
   `UploadMesh`/default material block), `src/rmodels.c:2162` (`UnloadMesh`), `src/rcore.c:2438` (`FileExists`,
   `ACCESS`), `src/rcore.c:235` (`MAX_FILEPATH_LENGTH`), `src/platforms/rlpsp_asset.c/.h` (Sprint 137),
   `src/platforms/rcore_psp.c:466-495` (`PSP_LoadTextureCooked`), `src/Makefile` PSP block around 1037-1050,
   `psp-tests/samples/Makefile.inc`, `psp-tests/cooked_asset_probe/` (Sprint 137 probe), and one existing
   asset-loading sample (`psp-tests/scene_3d` or `psp-tests/samples/psp/psp_showcase` — pick in T0).
5. Reference behaviour: `/home/psp/ref/psp-forge/cli/psp_forge.py` cook orchestration (concepts only).

**First action.** Run T0: record the 137 close hashes/gates and microbenchmark `FileExists` (hit and miss)
on Lane B `host0:` for 1,000 paths; write the numbers and the chosen sample names into T0 before editing.

**Hard rules.**

- **Depends on Sprint 137 closed**: driver `b64` installed, `cooked_asset_probe` PASS, PSPA1 texture + mesh
  loaders committed, `tools/psp-asset` host tests green.
- **No standard raylib signature changes.** Only PSP-guarded hook calls inside `LoadTexture` and `LoadModel`
  (or a tiny platform helper they call); public API stays upstream-shaped. `PSP_COOKED_ASSETS=0` must be
  behaviourally identical to the Sprint 137 library (`basic_shapes`, `batch_check`, `cooked_probe`,
  `cooked_asset_probe`, `psp_showcase` hashes identical).
- **Convention is `<original path>.pspa`**, appended to the complete filename (`hero.png.pspa`,
  `tree.obj.pspa`), so `tree.png` and `tree.obj` never collide. Resolution builds the candidate on the stack
  bounded by `MAX_FILEPATH_LENGTH`; a path that would truncate is rejected with a warning. No heap allocation
  for path resolution.
- **Resolution outcomes are explicit:** sibling absent → standard loader runs unchanged; sibling present and
  valid kind → cooked loader, no fallback afterwards; sibling present but invalid/kind mismatch/wrong
  extension → fail with one `TRACELOG(LOG_WARNING, ...)` and return zeroed `Texture2D`/`Model` (never silently
  decode the source, which would hide a broken cook). Only calls in load functions perform the file check;
  never per frame.
- **Mesh v1 material limit is documented, not hidden.** A PSPA1 v1 mesh has geometry only; the transparent
  `LoadModel` hook returns a model with `LoadMaterialDefault()` and the caller binds its texture/material in
  code. Do not parse MTL/OBJ at runtime in the hook; material descriptors/glTF are P15-S4. Gates use a mesh
  fixture where the caller assigns the material texture so the comparison is exact.
- **Switch discipline.** `PSP_COOKED_ASSETS ?= 0` starts in `src/Makefile` (PSP block) so control builds are
  reproducible; flip the default to `1` only in T4 if every gate and the overhead budget pass. Record the
  switch in the existing boot `BUILD`/library log line if practical (or a loader log at first use).
- **Lane discipline.** Lane B default; Lane A for the 32 MB check; check → lock → work → unlock on every
  path. Do not touch unrelated working-tree files (`examples/plants/` is untracked); stage only this
  sprint's scope.
- **Host dependencies:** Python 3.11+ and Pillow only; no ffmpeg required for this sprint.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b lock --purpose "P15-S2 transparent cooked assets"
eval "$(./tools/psp-lane.sh --lane b env)"

# host tests
python3 -m unittest discover -s tools/psp-asset/tests -v

# library arms (record hashes of both archives; PSP headers staged after build)
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=0 -j8) && sha256sum src/libraylib.a
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=1 -j8) && sha256sum src/libraylib.a
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

# probe + fixtures
make -C psp-tests/cooked_loader_probe fixtures
make -C psp-tests/cooked_loader_probe clean && make -C psp-tests/cooked_loader_probe NATIVE=1

# docs
mkdocs build --strict
./tools/psp-lane.sh --lane b unlock
```

**Done means** §8, with each task row carrying its evidence (host log, probe output, capture hash, git sha).

## 1. Objective

On PSP, a binary built with `PSP_COOKED_ASSETS=1` renders the cooked-asset probe and the chosen existing
sample pixel-identically whether the deploy directory contains only the source PNG/OBJ (standard path) or only
their `.pspa` siblings (cooked path), with source files absent in the cooked arm; `PSP_COOKED_ASSETS=0`
reproduces the Sprint 137 gate hashes; `psp-cook` recursively cooks a tree with a rules file, skips
unchanged files on a second run, and produces deterministic bytes; cooked load time is no worse than the raw
loaders and the missing-sibling probe cost is measured and bounded. The default switch decision is recorded
with numbers.

## 2. Why now

The Phase 15 goal is a raylib-style extension, not a tool that requires every game to special-case PSP. The
loaders exist after Sprint 137; without the transparent resolver the feature only helps developers willing to
change code, and every sample/demo migration becomes a manual edit. This sprint turns the cooker output into
an overlay of the standard asset paths, giving later sprints (audio/font/tilemap, sample migration, release
gate) a single mechanism to opt into.

## 3. Scope

**In:** `tools/psp-asset/psp_asset/cli.py` recursive `cook` command, JSON rule file, incremental cache,
summary/verify, tests; `src/platforms/rlpsp_asset.c/.h` sibling resolution helpers
(`PSP_TryLoadCookedTexture`, `PSP_TryLoadCookedMesh`); guarded hook calls in `LoadTexture` and `LoadModel`;
`src/Makefile` `PSP_COOKED_ASSETS` switch (PSP block only); `psp-tests/cooked_loader_probe/` (new probe with
source-only, cooked-only, invalid-sibling and load-time/free arms); optional `cook` target in
`psp-tests/samples/Makefile.inc`; one existing sample smoke with cooked-only deployment; measurements and
docs (spec sibling convention, recipe, memory map, environment, phase/nav).

**Out:** new PSPA1 kinds or version bump (audio/font/tilemap are P15-S3/P15-S4); mesh materials/MTL/glTF
(P15-S4); changing PNG/OBJ/runtime load semantics for non-PSP platforms; caching/index manifest for sibling
lookups (follow-up if the measured probe cost justifies it); sample-wide migration (follow-up); driver
changes beyond bug fixes proven by gates; changing `PSP_LoadTextureCooked`/`PSP_LoadCookedMesh`.

## 4. Preconditions

- [x] Sprint 137 closed (2026-12-24, `5d38ed712`): driver `b64`, `cooked_asset_probe` all arms PASS, PSPA1 loaders and host tests complete; 138 had proceeded on the working 137 surface and its outputs are compatible with the closed sprint.
- [x] Lane B free/locked; Lane A free; baseline gates (`basic_shapes`, `batch_check`, `cooked_probe`,
      `cooked_asset_probe`, `psp_showcase`, `scene_3d`) archived with hashes and library sha.
- [x] Existing sample candidates identified: model arm supplied by the probe (`cube.obj`); sample smoke `psp_2d_bunnymark` (`wabbit_alpha.png`, POT, deterministic); `sprite_button` rejected for NPOT `button.png` (224×318).
- [x] Python 3.11+ and Pillow 10.2 verified; `tools/psp-asset` tests pass.
- [x] `PSP_LARGE_MEMORY=0`, default `PSP_RAYMATH_CORE=0`, driver `b64`; unrelated `examples/plants/` untouched.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Baseline and hook audit.** Archive Sprint 137 evidence/hashes and the gate hashes named in §4. Audit `LoadTexture`/`LoadModel` ownership and error paths (including `UploadMesh` loop, `UnloadModel`, `LoadMaterialDefault`), `FileExists`/`ACCESS` cost on PSP `host0:`, `MAX_FILEPATH_LENGTH`, and the sample staging/Makefile pattern. Measure `FileExists` hit and miss for 1,000 candidate paths on Lane B. Identify the existing texture-loading sample and model-loading sample (or record that the probe supplies the model arm) and record choices | `done` | baseline hashes archived; audit notes with file:line; `FileExists` hit/miss µs recorded; sample names recorded | /home/psp/evidence/p15s2/ (baseline gate logs/hashes; `FileExists` G rows in probe logs; hooks at `rtextures.c:4565`, `rmodels.c:1138`; sample choice `psp_2d_bunnymark`) |
| T1 | **Cooker workflow: recursive cook, rules and incremental cache.** Extend `psp-cook` with `cook <src-dir> --out <dir> [--rules psp-asset.json] [--clean] [--verify] [--strict-budget]`: mirror the asset tree, map `a/b.png` → `a/b.png.pspa` and `a/b.obj` → `a/b.obj.pspa`; JSON rules choose per-glob texture format/levels and mesh options with exact `8888` texture default; incremental cache (`.psp-cook-cache.json` in out dir) keyed on source sha256/size + rule + cooker version, skipping unchanged outputs; `--clean`; deterministic output; summary with counts/bytes/warnings; non-zero exit on any error; unsupported files reported not silently dropped. Unit tests: mirror paths, `tree.png` + `tree.obj` collision avoidance, rule precedence/globs, incremental skip/re-cook on source/rule/version change, `--clean`, verify, deterministic sha, error exit | `done` | `python3 -m unittest discover -s tools/psp-asset/tests -v` passes; second run skips all unchanged; changing one source recooks only it; output hashes match single-file cooking; fixture tree size/bytes reported | `python3 -m unittest discover -s tools/psp-asset/tests -v` 9 tests OK; recursive/mirror/cache/determinism/verify/strict-budget tested; `/home/psp/evidence/p15s2/lib-*.sha256` |
| T2 | **Runtime resolver hook and switch.** Implement `PSP_TryLoadCookedTexture` / `PSP_TryLoadCookedMesh` in `src/platforms/rlpsp_asset.c/.h` returning `0` = no sibling (fall through), `1` = loaded, `-1` = sibling found/load failed (no fallback); candidate `<path>.pspa` (and accept a path that already ends in `.pspa`), stack buffer bounded by `MAX_FILEPATH_LENGTH`, kind check against caller type. Hook `LoadTexture` (`src/rtextures.c:4532`) and `LoadModel` (`src/rmodels.c:1131`) behind `#if defined(PLATFORM_PSP) && PSP_COOKED_ASSETS`; for `LoadModel`, build a one-mesh `Model` with `LoadMaterialDefault()` and let the existing upload/material-count path run so `UploadMesh`/`pspGePack` and `UnloadModel` behave normally. Add `PSP_COOKED_ASSETS ?= 0` to the PSP block of `src/Makefile`; `=0` compiles the hooks out. Verify both arms compile on Street toolchain and non-PSP build is unchanged; `=1` logs resolved cooked path once per load at debug/info without per-frame logging | `done` | both library arms build and archive hashes recorded; `PSP_COOKED_ASSETS=0` gate hashes equal Sprint 137 baseline; `LoadTexture`/`LoadModel` source diffs are small PSP-guarded blocks only; `UnloadModel` frees cooked model without leak | both arms build (RC=0); `PSP_COOKED_ASSETS=0` gates equal 137 baseline (`16e3726d…`, `b69830b8…`, showcase `c548ce27/2e7b0b17/ba894810`); probe C clean fail; E heap delta 0 |
| T3 | **Probe and Makefile cook integration.** Create `psp-tests/cooked_loader_probe/` (pattern: `psp-tests/cooked_probe`, `NATIVE=1`, `PSP_LARGE_MEMORY=0`) with tiny deterministic fixtures (checked-in checker PNG + cube/quad OBJ, or a repo generator script) and a `fixtures` target that runs `psp-cook` and stages three directories: source-only, cooked-only (`*.png.pspa` / `*.obj.pspa` with no source files), and invalid sibling (truncated/bad magic). Probe uses only standard `LoadTexture(".../hero.png")` and `LoadModel(".../cube.obj")`, assigns the texture to the model material in code, draws both, captures/readbacks and hashes: A source-only fallback, B cooked-only, C invalid sibling (zero handle + expected warning, no crash), D explicit Sprint 137 loaders still work, E 50× `LoadModel`/`UnloadModel` + `LoadTexture`/`UnloadTexture` cycles with heap/VRAM delta, F per-arm load-time µs (texture 64²/128²/256² and mesh). Add optional `COOK=1` / `cook` target to `psp-tests/samples/Makefile.inc` (does nothing when off) and smoke one existing sample with a cooked-only deploy | `done` | probe builds; arm A and B capture hashes identical; arm B runs with source PNG/OBJ absent from device; arm C returns zero and logs warning; load-time table and memory deltas printed; sample smoke capture equals its raw control | `psp-tests/cooked_loader_probe` arms A–G PASS (A/B hash `2889e5d4`; E heap delta 0; F mesh 5.4→2.0 ms); sample `psp_2d_bunnymark` cooked-only capture equal `e7884cda…`; logs under `/home/psp/evidence/p15s2/probe-*`, `sample-*` |
| T4 | **Device gates, A/B overhead and default decision.** On Lane B run default gate matrix with `PSP_COOKED_ASSETS=0` and `=1`: `cooked_loader_probe` (all arms), `basic_shapes`, `batch_check`, `cooked_probe`, `cooked_asset_probe`, `psp_showcase`, `scene_3d`, plus the T3 sample smoke with cooked-only deploy. Measure per-asset load time and memory for PNG vs cooked texture and OBJ vs cooked mesh; measure missing-sibling overhead (switch=1 on source-only assets vs switch=0) for each load; two runs per arm, control → change → control. Decide whether `PSP_COOKED_ASSETS` default becomes `1`: adopt only if all gates/captures are 0 diff, cooked load is not slower than raw, missing-sibling overhead is within noise/≤ 0.05 ms per asset on `host0:` (record the number; note ms0 memory-stick open cost as a follow-up check), and no memory leak. Lane A 32 MB boot/probe for both arms | `done` | gate hashes recorded and 0 diff; A/B load-time/memory table filled in §7; default decision recorded with measured numbers (or keeps `=0` with reason); lane A PASS; evidence archived | both arms gates equal; Lane A 32 MB PASS both arms (`lanea-probe-switch{0,1}.log`); overhead recorded: host0 `FileExists` miss ~0.26 ms / hit ~0.57 ms per 1,000; decision: keep `PSP_COOKED_ASSETS=0` |
| T5 | **Docs, recipe and close.** Document sibling convention, CLI/rules, `PSP_COOKED_ASSETS` default and fallback/error semantics, mesh material limitation and cook/deploy workflow in a new `docs/psp/recipes/cooked-assets.md`; add the sibling rule to the PSPA1 spec; update `memory-map.md` (Phase 15 state/§5 and switch notes), `environment.md` (`psp-cook`, `PSP_COOKED_ASSETS`), phase page sprint table, task log/Result; nav entry; `mkdocs build --strict`; commit/push scope paths only; unlock lanes; confirm unrelated files unmodified | `done` | recipe/spec/nav links resolve, `mkdocs build --strict` passes; commit/push recorded; lanes free; `git status` clean for scope | recipe `docs/psp/recipes/cooked-assets.md`, spec/memory-map/environment/phase/nav updated; `mkdocs build --strict` passes; committed and pushed |

### Task log (append-only)

- 2026-12-17 — sprint written after Sprint 137 plan; all tasks `todo`.
- 2026-12-23 — readiness review: **blocked on Sprint 137 close** (137 currently `2ff109e1b`: host cooker + driver b64 + PSPA1 texture/mesh loaders + cooked_asset_probe PASS, but six-format/reload/existing-gate/Lane A loaders verification and T6 docs still open). Base recorded, `LoadTexture` line reference updated, PSP build/header staging commands fixed; do not start 138 until 137 T5/T6 close.
- 2026-12-24 — implemented on user instruction while 137 T5/T6 were still open. T0–T5 complete: sibling resolver `PSP_TryLoadCookedTexture`/`PSP_TryLoadCookedMesh` + hooks (`PSP_COOKED_ASSETS ?= 0`), recursive `psp-cook cook` with rules/cache/verify/strict-budget, `cooked_loader_probe` arms A–G, gates both arms, Lane A both arms, bunnymark cooked-only smoke, docs/recipe/spec/memory-map/environment/nav. Default kept `0` (host0 `FileExists` ~0.26 ms/0.57 ms per 1,000 > 0.05 ms budget). NPOT caveat: cooked textures pad to POT and report padded size (`sprite_button` differs; sample choice is bunnymark). 137 closed its T5/T6 gaps separately on 2026-12-24 (`5d38ed712`); no 138 work items remain open.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| captured pixels | arm A (source) vs arm B (cooked-only) identical hashes; existing gates 0 diff | A=B `2889e5d4`; gates + bunnymark 0 diff | PASS |
| cooked load time | texture/mesh load no slower than raw PNG/OBJ loader on the same fixture | mesh 5.4→2.0 ms; textures ±noise (host0-bound) | PASS |
| missing-sibling probe | ≤ 0.05 ms per asset on `host0:` (or within run noise); no per-frame I/O | 0.26 ms miss / 0.57 ms hit | FAIL on host0 → default kept `0`; no per-frame I/O |
| memory | no leak across 50 load/unload cycles; cooked texture VRAM == padded size; mesh RAM == arrays | heap delta 0 (50 cycles); resident 2→2 | PASS |
| control arm | `PSP_COOKED_ASSETS=0` identical gates to Sprint 137 library | all hashes equal | PASS |
| 32 MB | probe/sample boots on Lane A with `PSP_LARGE_MEMORY=0`, both arms | both arms PASS | PASS |

## 7. Measurements

Device only (Lane B Street unless noted), one variable per run, control → change → control; every row carries
build/driver hash. Raw logs/captures under `/home/psp/evidence/p15s2/`.

| run | build/driver | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | `b64`; gate binaries pre-138 | `basic_shapes`, `batch_check`, `cooked_probe`, `cooked_asset_probe`, `scene_3d`, `psp_showcase` | hashes | `16e3726d…`, `b69830b8…`, PASS, PASS, DONE, `c548ce27/2e7b0b17/ba894810` | T0 archive (`/home/psp/evidence/p15s2/`) |
| control | `=0` lib `0ff19aa6…`, `b64` | gate matrix | hashes | identical to baseline | `arm0-*.log` |
| change | `=1` lib `96ee1140…`, `b64` | gate matrix (no siblings) | hashes | identical to baseline | `arm1-*.log`; no siblings present |
| probe A/B | `=1` `96ee1140…` | cooked loader probe | capture hash | A=B=`2889e5d4` | source-only vs cooked-only; B has only `.pspa` on device (`probe-switch1.log`) |
| probe overhead | both | `FileExists` 1,000× | µs | miss ~264,304 / hit ~571,717 (≈0.26/0.57 ms per call) | t1 ~264,000/571,000; exhausts 0.05 ms/asset budget (`PROBE G`) |
| probe load F | `=1` | textures 64/128/256 + mesh | µs (5-load avg) | tex 3,422/9,805/31,869 vs raw 3,563/9,578/31,761; mesh 2,023 vs raw 5,417 | console log silenced during timing; host0 transfer dominates textures |
| lane A | `=0` `f29fda4e…`, `=1` `d51d9a93…` | probe boot/draw | PASS | both PASS | `PSP_LARGE_MEMORY=0`; `lanea-probe-switch{0,1}.log` |
| sample smoke | `=1` | `psp_2d_bunnymark` cooked-only | capture hash | raw = cooked `e7884cda…` | source `wabbit_alpha.png` removed on device |

## 8. Exit criteria

- [x] Objective met with evidence: cooked-only deployment renders identically to source-only, invalid
      sibling fails cleanly, explicit loaders still work, no leaks.
- [x] Existing gates with `PSP_COOKED_ASSETS=0` and `=1` (no siblings) unchanged; chosen sample smoke passes
      with source files removed on device; Lane A 32 MB check passes.
- [x] Load-time/memory/overhead measurements recorded with control/change/control; default switch decision
      recorded (adopt `=1` only with numbers; keep `=0` otherwise).
- [x] Cooker recursive/incremental/rules tests pass and are deterministic; docs/recipe/spec/memory-map/nav
      updated; `mkdocs build --strict`; scope-only commits pushed; lanes free.

## 9. Result

Implemented 2026-12-24. `PSP_COOKED_ASSETS=1` resolves `<path>.pspa` inside `LoadTexture`/`LoadModel`
(absent → standard loader, valid → cooked with no fallback, invalid → one warning + zeroed handle);
`=0` compiles the hooks out.

- **Switch decision: keep default `0`.** Gates are 0-diff either way, but host0 `FileExists` measured
  ~264 µs/miss and ~572 µs/hit per call (`PROBE G`), over the 0.05 ms/asset budget. Adoption is per project
  after measuring the deploy medium; an asset index is the follow-up (P15-S5).
- **Load time**: mesh 5,417 → 2,023 µs; texture 64²/128²/256² within noise of raw (host0 transfer
  dominates; console logging silenced). 50-cycle load/unload heap delta 0, residents 2→2.
- **Probe** arms A–G PASS, A/B capture `2889e5d4`; explicit loaders still PASS; invalid sibling clean.
- **Gates** both arms identical: `basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, `cooked_probe`,
  `cooked_asset_probe` PASS, `scene_3d`, `psp_showcase` `c548ce27/2e7b0b17/ba894810`; sample
  `psp_2d_bunnymark` cooked-only capture `e7884cda…` equals raw. Lane A 32 MB PASS both arms.
- **Notes**: 137 T5/T6 closed 2026-12-24 (`5d38ed712`); cooked textures pad NPOT sources to POT and report
  the padded size (documented in the recipe; `sprite_button` 224×318 differs, so bunnymark is the smoke).
  Evidence: `/home/psp/evidence/p15s2/`.

## 10. Follow-ups

- **P15-S3 (Sprint 139):** audio and font cookers/loaders using the same sibling convention and hooks;
  tilemap and mesh materials/glTF move to P15-S4.
- **Manifest/index lookup** if memory-stick sibling probing is costly: one cooked index per asset root.
- **Mesh materials:** PSPA1 material descriptor/MTL replacement so transparent `LoadModel` covers textured
  OBJ without code changes; glTF cooker after that.
- **Sample migration:** switch demos/samples to `COOK=1` overlays only after per-sample A/B; keep fallback.
- **ms0/EBOOT deploy:** measure sibling existence checks on memory stick and decide whether to stage cooked
  files only (recommended) or add an index.
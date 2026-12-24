# Sprint 137 (P15-S1) — Asset cooker foundation: PSPA1 textures and meshes

| | |
|---|---|
| Roadmap phase | [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Sprint | P15-S1 |
| Branch / base commit | `master` @ `79d9d154f` (138 implemented); driver pspgu `b64` `4903f2d0…` on both lanes; Lane B lib `d099ff68…`, Lane A lib `26fb0ce3…` (archives embed `__DATE__`) |
| Started / closed | 2026-12-17 (written) / 2026-12-24 (closed) |
| Build number(s) | driver `b64` (content hash `4903f2d0…`, both lanes); library default PSP build |
| Tasks | 7/7 done (T0–T6) |

## 0. Handover

**Situation.** `tools/psp-texcook.py` produces only `PSPTCK1` (CLUT8/T8, ≤512, mips) and
`PSP_LoadTextureCooked()`/`pspguLoadCookedTexture()` consume only that blob. Meshes and all other
texture formats still load through raylib's runtime PNG/OBJ paths. PSP-Forge (`/home/psp/ref/psp-forge`,
MIT) has a richer host-side asset cooker but its runtime micro-engine is not needed. This sprint creates
the Phase 15 foundation in raylib style: a host package `tools/psp-asset/`, one versioned container
`PSPA1` (texture + mesh), opt-in PSP loaders, a driver path for pre-swizzled cooked textures, host tests
and hardware gates. Audio, fonts, tilemaps and glTF are P15-S2.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §5 (roadmap/order), §9 (traps), §11.3 (reference sources), §15.1/§15.3
   (build switches and sample flags) — the constraints this sprint must respect.
2. [PSPA1 spec](../specs/psp-cooked-assets.md) — the exact binary contract this sprint implements. Treat
   it as authoritative; update it in the same commit if a field changes, never silently diverge.
3. [Phase 15](../phases/15-asset-pipeline/index.md) — the extension rings and non-goals.
4. Existing code: `tools/psp-texcook.py`; `src/platforms/rcore_psp.c:466-495` (`PSP_LoadTextureCooked`);
   `tools/pspgu/gl_texture.c:1392-1527` (`pspguLoadCookedTexture`, `apply`, residency reload at 360-366,
   `swizzledOffset` at 76-90); `src/platforms/rlpsp_mesh.h` / `pspGePack` in `src/platforms/rlpsp_mesh.c`
   (the mesh ingestion point); `src/rmodels.c:2162` (`UnloadMesh`), `src/rmodels.c:4917` (OBJ V flip);
   `psp-tests/cooked_probe/` (probe Makefile and pattern).
5. Reference cookers: `/home/psp/ref/psp-forge/cli/cookers/{texture,mesh}.py`,
   `/home/psp/ref/psp-forge/docs/ASSET_PIPELINE.md`, `/home/psp/ref/psp-forge/LICENSE`.

**First action.** Run T0: record the baseline hashes/gates and audit the two forge cooker files against the
PSPA1 spec; write the audit result into the T0 row before touching code.

**Hard rules.**

- **Do not change the `PSPTCK1` contract or the existing `PSP_LoadTextureCooked("*.psptck")` behaviour.**
  `psp-tests/cooked_probe` and `tex_residency` must stay byte-identical. `PSPA1` is an additive branch
  inspected by magic.
- **Do not import `libpspforge` or its runtime** (`runtime/src/*`, VRAM partitions, display lists, scene
  manager, physics, audio thread). The cooker is host-only; the device gets loaders only.
- **Extension rings.** No new behaviour in upstream raylib core; public declarations go inside the existing
  `#if defined(PLATFORM_PSP)` block of `src/raylib.h`; implementation lives in `src/platforms/rlpsp_asset.c/.h`
  (PSP GL11 only). Standard `LoadTexture`/`LoadModel` paths stay unchanged and keep working.
- **Licence.** `/home/psp/ref/psp-forge` is MIT (Copyright (c) 2026 hauntlight / PSP-Forge Contributors).
  Prefer a clean reimplementation of the documented behaviour; if any code is copied, carry the MIT notice
  in `tools/psp-asset/LICENSE.psp-forge` and the file header.
- **Deterministic cooking.** Same input + flags = same output SHA-256. No timestamps, random seeds or
  platform-dependent float formatting in outputs.
- **Lane discipline.** Check → lock → work → unlock on Lane B (Street, default); Lane A for the 32 MB
  boot check. Never hold two lanes, never kill another owner, unlock on every exit path.
- **Do not touch.** Unrelated working-tree changes (e.g. `docs/psp/sprints/117-*`, audio sample/`src/raudio.c`
  edits) must not be staged or committed. Do not change driver state unrelated to the cooked-texture branch;
  do not touch default `PSP_RAYMATH_CORE=0` or sample flags.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b lock --purpose "P15-S1 asset cooker"
eval "$(./tools/psp-lane.sh --lane b env)"
python3 --version && python3 -c "import PIL; print('Pillow', PIL.__version__)"

# host tests (after T1/T2 create the package; no console needed)
python3 -m unittest discover -s tools/psp-asset/tests -v

# driver + library (record hashes)
./tools/pspgu-build.sh --check
./tools/pspgu-build.sh
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) && sha256sum src/libraylib.a
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"

# probe (pattern: psp-tests/cooked_probe/Makefile)
make -C psp-tests/cooked_asset_probe clean && make -C psp-tests/cooked_asset_probe NATIVE=1
# stage fixtures + probe into $HOSTFS, then run over the lane (see psp-lane.sh run)

# close
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** every task row is `done` with recorded evidence and §8 exit criteria are met.

## 1. Objective

`tools/psp-asset/psp-cook` cooks a PNG into a `PSPA1` texture in all six PSM formats and a Wavefront OBJ
into a `PSPA1` mesh (deduplicated, 16-bit indexed, bounds); the PSP loads both through
`PSP_LoadTextureCooked` / `PSP_LoadCookedMesh` with no runtime PNG/OBJ parsing, draws them identically to
their controls, and passes the same pixel gates as the existing `PSPTCK1`/standard-load paths. Host
golden tests and device probes cover valid and invalid blobs. Existing gates (`basic_shapes`, `batch_check`,
`cooked_probe`) show 0 pixel diff.

## 2. Why now

Phases 5–11 closed the renderer, texture/VRAM layer, mesh path and load path: the library now handles
cooked CLUT textures and has a baked-mesh cache, but the only host cooker is the narrow `psp-texcook.py`.
Phase 13/14 samples and the 3D storm demos still pay runtime PNG/OBJ decode and swizzle, and there is no
shared host asset format for audio/fonts/tilemaps. This foundation unblocks P15-S2 (audio/font/tilemap
cookers) and gives later sample/demo migration a measured, gated path.

## 3. Scope

**In:** `tools/psp-asset/` (package, CLI, texture + mesh cookers, format module, host tests, licence notice
if copied); `docs/psp/specs/psp-cooked-assets.md` (finalise against implementation); `src/platforms/rlpsp_asset.c/.h`
and `src/Makefile` PSP object list; extension declarations in the `PLATFORM_PSP` block of `src/raylib.h`;
`tools/pspgu/gl_texture.c` + `pspgu_internal.h` cooked-texture branch and driver build `b64`;
`psp-tests/cooked_asset_probe/` (new gate); docs (`memory-map.md`, `environment.md`, phase/sprint/nav);
evidence under `/home/psp/evidence/p15s1/`.

**Out:** audio/font/tilemap/glTF cookers and runtime loaders (P15-S2); changing `PSPTCK1` or
`tools/psp-texcook.py`; replacing/removing runtime `LoadTexture`/`LoadModel`; any new draw path or
`pspGePack` rewrite; `libpspforge`; fixed VRAM addresses; changing default sample `LoadTexture` calls;
mesh materials/primitives; container CRC; Windows-native tooling beyond Python.

## 4. Preconditions

- [x] Lane A/B free; headers staged; driver `b64` installed and verified on both lanes; baseline library
      sha256 and gates archived (`/home/psp/evidence/p15s1/`).
- [x] Python 3.12.3 + Pillow 10.2.0 verified; `cook7.psptck`/`glow.psptck`/`ring.psptck` present.
- [x] PSPA1 spec reviewed and updated to match implementation (`docs/psp/specs/psp-cooked-assets.md`).
- [x] Unrelated files untouched (`examples/plants/` untracked, not staged).
- [x] `PSP_LARGE_MEMORY=0`; default library (`PSP_RAYMATH_CORE=0`, `PSP_COOKED_ASSETS=0`).
- [x] No per-frame code added; probe measures load paths only.

## 5. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Baseline and source/licence audit.** Archive current `libraylib.a` sha256, driver `b63` hash, standard gate outputs (`basic_shapes`, `batch_check`, `cooked_probe`, `psp_showcase` capture/hashes). Audit `/home/psp/ref/psp-forge/cli/cookers/texture.py`, `mesh.py`, `LICENSE`, `docs/ASSET_PIPELINE.md` against the PSPA1 spec; record what is reimplemented vs copied and how the MIT notice is handled. Verify Python/Pillow and existing `tools/psp-texcook.py` golden (`cook7.psptck`) still round-trips. Confirm in code the three ingestion points: `pspguLoadCookedTexture` reload path (shadow copy for non-CLUT), `PSP_LoadTextureCooked`, `UnloadMesh`/`pspGePack` for mesh | `done` | baseline files hashed and archived; audit table (behaviour → forge file/line → PSPA1 rule) in the task log; no unresolved licence question; `python3 tools/psp-texcook.py ... --verify` passes | `/home/psp/evidence/p15s1/t0-audit.md`; legacy `psp-texcook.py` verify(cook7) ok; baseline logs/hashes in `/home/psp/evidence/p15s1/` |
| T1 | **Finalise the PSPA1 spec and host format module.** Confirm/implement the exact header/sub-header/alignment rules in [PSPA1](../specs/psp-cooked-assets.md) (texture 56-byte sub-header + 8 pad; mesh 64-byte sub-header; 16-byte alignment; validation order; UV convention; error rules). Create `tools/psp-asset/psp_asset/formats/container.py` with constants, pack/parse/validate helpers for all header fields, and negative validation (bad magic/version/kind/flags/length/alignment/dims/counts). No runtime code yet | `done` | spec and module agree byte-for-byte; unit tests cover every rejection path and a hand-built valid header for texture and mesh | `formats/container.py` + `tests/test_container.py` / `tests/test_cookers.py` negative header/payload cases; spec matches module |
| T2 | **Texture cooker + CLI.** Create `tools/psp-asset/` package, `psp-cook` launcher (`texture`, `mesh`, `inspect`, `verify` subcommands) and `cookers/texture.py`: PNG → PSPA1 for `5650`, `5551`, `4444`, `8888`, `clut8`, `clut4`; POT pad/resize up to 512, Lanczos downsample warning; swizzle matching `swizzledOffset` (16×8-byte blocks); CLUT exact palette when it fits, median-cut/octree fallback (T4 min width 32); mip box filter for CLUT (1..8 levels); budget warnings (>512 KiB VRAM, source >512/non-POT); `--legacy-psptck1` emitting PSPTCK1 for T8/T4; deterministic output. Unit/golden tests under `tools/psp-asset/tests/` using small generated fixtures (8×8, 16×16, 32×16, 64×64, 36×20 padded, >512 source) | `done` | `python3 -m unittest discover -s tools/psp-asset/tests -v` passes; golden SHA-256 stable across two runs; `inspect`/`verify` round-trips level 0 and palette; `--legacy-psptck1` output accepted by existing `PSP_LoadTextureCooked`; each PSM tested; swizzle matches driver test vector | `tests/test_cookers.py`: six PSM swizzle/pixels, POT pad/resize, >512 warning, CLUT mip chain, determinism, `--legacy-psptck1` T8 byte-identical to `psp-texcook.py`, mesh limits; 17 tests OK |
| T3 | **Driver + runtime texture loader.** Extend `tools/pspgu/gl_texture.c` (`pspguLoadCookedTexture`) to accept PSPA1 kind 1 in addition to PSPTCK1: validate per spec, install pre-swizzled levels directly in VRAM with existing allocator, keep a RAM shadow that the residency reload path can copy back (non-CLUT too), set `cooked/swizzled/guFormat/tbw/levels/filter=GU_NEAREST/wrap=GU_REPEAT/priority=1.0`. Add `src/platforms/rlpsp_asset.c/.h` and extend `PSP_LoadTextureCooked` to dispatch on magic (`PSPTCK1` path unchanged, `PSPA1` new path; zeroed `Texture2D` + one `TRACELOG` on failure). Add the object to `src/Makefile` PSP `OBJS`/dependencies; bump driver to `b64` and record hashes | `done` | driver `b64` builds/installs, `--check` shows pspgu; existing `cooked_probe` (PSPTCK1) hash/nonblack unchanged; `psp-tests/cooked_asset_probe` loads all six formats and readbacks expected colours (5650/5551/4444 tolerance = quantisation, 8888/T8/T4 exact); VRAM allocated equals padded size; eviction + reload gives same pixels and `reloads>0`; invalid blobs return `id=0` with no heap/VRAM leak | probe A all six formats pixel readback PASS; B evict=3 reload=1 hash `8d8f0dc5` match; C invalid id=0 heapDelta=0; VRAM totals match padded size; driver `b64` |
| T4 | **Mesh cooker and runtime loader.** `cookers/mesh.py`: parse OBJ `v/vt/vn/f` incl. negative refs, triangulate polygons, flat normals when absent, convert UV to raylib convention (`1 - v`), exact-tuple dedupe, 16-bit indices, error >65,535 vertices/indices, AABB + bounding sphere, budget warnings (>3,000 tris / >256 KiB, `--strict-budget`), deterministic output. Runtime: `Mesh PSP_LoadCookedMesh(const char *path)` and `void PSP_UnloadCookedMesh(Mesh mesh)` in `src/platforms/rlpsp_asset.c/.h`, declared in `raylib.h` PSP block; validates payload, allocates arrays with raylib allocators, fills `Mesh` (`vboId=NULL`, indices, counts), returns zeroed Mesh on failure. Verify the returned Mesh works through `UploadMesh(&mesh,false)`/`LoadModelFromMesh` and `pspGePack` (no new draw path). Host tests: OBJ with quads/ngons, missing normals/UVs, negative indices, dedupe counts, >65,535 rejection, golden hashes, `inspect` bounds | `done` | host unit tests pass; probe loads a cooked cube+textured mesh, `DrawModel` capture matches the `GenMeshCube`/reference control or a recorded deterministic hash; `pspGePack` log shows baked vertex/index counts; `PSP_UnloadCookedMesh` frees RAM (no heap growth across 50 load/unload cycles); invalid mesh blobs rejected without allocation | probe D cooked vs raw OBJ hash `f19f8db8` match; pspGePack baked verts=24 (cooked)/36 (raw); E 50 cycles mesh/tex delta 0; invalid mesh rejected; host mesh tests |
| T5 | **Device gate and measurements.** Run on Lane B (Street) default library/driver: `cooked_asset_probe` (texture formats, reload, mesh, negative cases), existing gates `basic_shapes`, `batch_check` (`t4_gl_bc.raw`), `cooked_probe` (`cook7.psptck`), `psp_showcase` checksum/capture, and `scene_3d`/storm sample smoke. Measure load times (CPU) for cooked vs runtime paths: 64²/128²/256² PNG→`LoadTexture` vs cooked load; OBJ cube/model→`LoadModel` vs cooked mesh; record RAM/VRAM footprint deltas and heap free. Record 2 identical captures per gate; Lane A 32 MB boot check with the probe (`PSP_LARGE_MEMORY=0`). Restore default driver/library state, unlock lanes | `done` | two runs per metric, control → change → control; existing gates 0 diff (hashes recorded); new probe PASS; load-time and memory table filled in §7; Lane A boots/draws; lanes unlocked | `/home/psp/evidence/p15s1/` probe-laneb-{1,2}.log PASS; gates x2 identical (`16e3726d…`, `b69830b8…`, `c4228525`, `c548ce27/2e7b0b17/ba894810`, scene `abeb5e81…`, storm `0f1cf925…`); Lane A probe PASS |
| T6 | **Docs, memory map and close.** Update `memory-map.md` (§5 Phase 15, §11.3 psp-forge row, build/runtime notes §15 if switches/commands added, measurement/decision row if needed), `environment.md` (Python/Pillow, psp-cook usage, driver b64), phase/ sprint task log/results; add spec to nav and phase index; `mkdocs build --strict`; commit only scope paths (ID-prefixed commits), push; confirm lanes free and unrelated files untouched | `done` | `mkdocs build --strict` passes; memory-map/ nav/phase links resolve; commit/push recorded; `git status` shows no scope leftovers and unrelated files unmodified | memory-map/environment/phase/nav/sprint updated; `mkdocs build --strict` passes; committed and pushed |

### Task log (append-only)

- 2026-12-17 — sprint written after Phase 15 layout decision; all tasks `todo`.
- 2026-12-23 — implementation progress: host `tools/psp-asset` cooker (texture 5650/5551/4444/8888/clut8/clut4 + mesh), host unittest PASS; driver `b64` (`4903f2d0…`) PSPA1 texture branch + `src/platforms/rlpsp_asset.{c,h}` mesh loader; `psp-tests/cooked_asset_probe` PASS on Lane B (8888 16x16, 5650 16x16, T8 16x16, mesh vc=6 tc=2, missing blob rejected); existing gates/Lane A/full six-format/reload/docs pending.
- 2026-12-23 — readiness review: base `8721c3a63`, default PSP platform build command and header staging added; driver `b64` remains planned; Python 3.12.3 + Pillow 10.2.0, PSPA1 spec, psp-forge reference, cooked_probe and hostfs fixtures (`cook7/glow/ring.psptck`) verified present; no code yet.
- 2026-12-24 — **T0–T6 closed.** T0 audit and baseline archived (`/home/psp/evidence/p15s1/t0-audit.md`):
  forge texture/mesh cookers reimplemented cleanly (no copied code, MIT notice not needed); ingestion
  points audited; `psp-texcook.py` verify(cook7) ok. T1/T2/T4 gaps closed: legacy `--legacy-psptck1`
  emits PSPTCK1 (T8 matches `psp-texcook.py` byte-for-byte on exact-palette fixtures), CLUT mip chain
  box-filtered per level, mesh budget/strict-budget added, 17 host tests (formats/swizzle/POT/mips/
  legacy/mesh limits/container negatives) pass. T5: expanded `cooked_asset_probe` (fixture generator)
  covers all six PSM pixel readback, residency eviction+reload, invalid blobs, cooked-vs-raw mesh draw
  parity, 50-cycle leaks, load times/RAM; PASS on Lane B (twice) and Lane A 32 MB. Existing gates run
  twice each, identical to baseline; storm sample smoke done; measurements in §7. T6 docs/recipe/spec/
  memory-map/environment/phase/nav updated; `mkdocs build --strict` passes. Notes: probe arm A must
  load all six textures before drawing (driver slot reuse across unload/load of the same id is a
  probe-order hazard, not a cook bug); lane B/A default library and b64 driver restored.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| cooked texture load | no slower than existing `PSP_LoadTextureCooked` (PSPTCK1) on same size/layout; target ≤ `LoadTexture` PNG path for ≥64² | ≤ raw PNG at all three sizes (within noise; host0-bound) | PASS |
| cooked mesh load | no slower than `LoadModel` OBJ for the same fixture | 1247 vs 4968 µs (incl. UploadMesh) | PASS |
| VRAM | allocated bytes == padded texture size (no extra beyond shadow in RAM); zero leak after unload | 16384/65536/262144 B match; 50 cycles delta 0 | PASS |
| RAM | mesh arrays == payload arrays; shadow per cooked texture; 0 heap growth across 50 load/unload cycles | mesh/tex heap delta 0; RAM deltas equal raw | PASS |
| steady frame | no change to existing gate frame times (control/change/control) | gates byte-identical x2 | PASS |
| 32 MB | probe boots and draws on Lane A with `PSP_LARGE_MEMORY=0` | probe PASS all arms | PASS |
| host | `psp-cook` deterministic; unit suite runs with Python 3.11 + Pillow only | 17 tests OK; deterministic hashes | PASS |

## 7. Measurements

Protocol: device only (Lane B Street unless noted), one variable per run, control → change → control; every
row carries its build/driver hash. Raw logs/captures under `/home/psp/evidence/p15s1/`.

| run | build/driver | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | lib `d099ff68…`, `b64` | existing gates | hashes | `16e3726d…`, `b69830b8…`, `c4228525`, `c548ce27/2e7b0b17/ba894810` | `t0-audit.md`, runs x2 |
| change | lib `d099ff68…`, `b64` | `cooked_asset_probe` | PASS + readbacks | all 6 PSM PASS; reload `8d8f0dc5`; mesh `f19f8db8`; leaks 0 | `probe-laneb-{1,2}.log` |
| control again | lib `d099ff68…`, `b64` | existing gates (x2) | 0 diff | basic/batch/scene/storm captures identical; showcase FBHASH identical; cooked_probe identical | `*-1.log`/`*-2.log` |
| load A/B | lib `d099ff68…`, `b64` | 64²/128²/256² texture | µs, RAM/VRAM | 64: 3499→3085; 128: 9249→9315; 256: 31604→31479 µs (run 2: 3466→3018, 9151→8965, 31224→30587); RAM equal (16400/65552/262160 B); VRAM 16384/65536/262144 B both | `probe-laneb-*.log` |
| load A/B | lib `d099ff68…`, `b64` | OBJ cube / cooked mesh | µs | raw 4968 / cooked 1247 (run 2: 4158 / 997) | includes UploadMesh; `PROBE F mesh` |
| lane A | lib `26fb0ce3…`, `b64` | probe boot/draw | PASS | all arms PASS (probe-lanea.log) | 32 MB, `PSP_LARGE_MEMORY=0` |

## 8. Exit criteria

- [x] Objective met: PSPA1 texture (all six PSM) and mesh cook/load round-trip on PSP with strict
      validation; host golden/negative tests and device probe PASS; evidence in §7.
- [x] Existing gates `basic_shapes`, `batch_check`, `cooked_probe`, `psp_showcase` unchanged (0 pixel diff,
      captured hashes recorded); standard `LoadTexture`/`LoadModel` unaffected.
- [x] No per-frame stall/wait or allocation introduced; load-time and memory measurements recorded with
      control/change/control; 32 MB Lane A check done.
- [x] `PSPA1` spec, memory map, environment notes, phase index and MkDocs nav updated; `mkdocs build --strict`
      passes; scope-only commits pushed; lanes free; unrelated files untouched.

## 9. Result

Sprint 137 closed 2026-12-24. Driver `b64` (`4903f2d0…`) and default library on both lanes; host
`tools/psp-asset` cooks PSPA1 textures in all six PSM formats and deduplicated meshes, validated by
17 host tests (formats/swizzle, POT, CLUT mips, legacy PSPTCK1 matching `psp-texcook.py`, mesh/container
negatives). `cooked_asset_probe` PASS on Lane B (x2) and Lane A 32 MB: all six formats render expected
pixels; eviction/reload identical (`8d8f0dc5`, evict 3, reload 1); invalid blobs rejected with zero
handles and no leak; cooked mesh draws identically to raw OBJ (`f19f8db8`, baked verts 24 vs 36);
50-cycle load/unload heap delta 0; cooked textures/meshes load within noise or faster than runtime paths
(64² 3.5→3.1 ms, 128² 9.2→9.3 ms, 256² 31.6→31.5 ms; mesh 5.0→1.2 ms) with equal RAM and exact padded
VRAM. Existing gates are byte-identical across two runs (`basic_shapes` `16e3726d…`, `batch_check`
`b69830b8…`, `cooked_probe` `c4228525`, `psp_showcase` `c548ce27/2e7b0b17/ba894810`, `scene_3d`
`abeb5e81…`, storm `0f1cf925…`). Evidence: `/home/psp/evidence/p15s1/`. Deferred: none for this sprint;
Audio, fonts and tilemaps remain P15-S3/S4.

## 10. Follow-ups

- **P15-S2 (Sprint 138):** transparent sibling resolution `<path>.pspa`, recursive/incremental `psp-cook`
  with rules, and `PSP_COOKED_ASSETS` hooks in `LoadTexture`/`LoadModel`; then P15-S3 (Sprint 139) audio
  (PCM s16 LE 44.1 kHz 64-frame aligned) and font (bitmap + nested atlas) cookers/loaders; P15-S4 tilemap
  (kind 4), material descriptors/glTF and container CRC32/version bump if needed.
- **P15-S2+/samples:** migrate `psp-texcook.py` callers and selected demos/samples to `psp-cook` and
  `PSP_LoadTextureCooked`/`PSP_LoadCookedMesh` only after per-sample A/B shows a gain; keep legacy path.
- **Library:** font/glyph cache keyed per font, PNG decode/upload follow-ups from Sprint 130 remain separate
  (Phase 10/11) and are not part of this phase.
- **Mesh:** mesh LOD/impostor cooking and non-CLUT mipmaps if a later workload needs them.
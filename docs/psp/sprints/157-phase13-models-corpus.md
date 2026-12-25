# Sprint 157 (P13-S15) — Models corpus audit and ports

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S15 |
| Branch / base commit | `master` @ `6d3adf3d0` (156 closed; 034/033/032/031/158/159 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged |
| Tasks | 6/6 done |
| Status | **Closed 2026-12-25** — all 32 models rows resolved: **27 ported** (4 old ports refreshed, 10 rewrites; two identical 391,734-byte captures each), **1 blocked** (`models_loading_m3d` G8 M3D loader unaligned-load fault), **4 drop** (`animation_blend_custom` G9, `loading_vox` G9 + VOX loader fault, `point_rendering` missing rl point mode, `skybox_rendering` G9 + cubemap/HDR); ledger **176/0/8/43**; CPU skinning uses the sample-local `UpdateMeshBuffer` workaround; `loading`/`yaw_pitch_roll` run on the automatic heap (no `PSP_HEAP_SIZE_KB` override); evidence `/home/psp/evidence/p13s15/final-summary.md` |

## 0. Handover

**Situation.** The 32 `examples/models` samples were blanket-blocked on gate
`G8` (3D/model path) in the ledger. Phase 10 has closed and the model/DrawModel
path, model loaders and VRAM handling exist. The readiness audit (2026-12-25)
replaces the blanket block with per-row evidence and then resolves it:
**27 ported, 1 blocked, 4 drop** (the readiness probe's temporary
`models_loading` block was a probe artefact of declaring a small heap — see the
corrected OBJ note below; the automatic heap parses `castle.obj` on both lanes,
so `models_loading` is a port). No library/driver change was made.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — category table, `G8`
   gate, porting recipe/evidence rules; the `models` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [Phase 10](../phases/10-3d-advanced/index.md) — model/DrawModel path,
   culling/merge/batch switches and gate expectations; [Sprint 127](127-phase10-thin-instanced-path.md)
   for model/mesh facts if needed.
3. [P13-S1 (024)](024-phase13-harness-and-tier-a.md) and
   [P13-S2 (025)](025-phase13-texture-paths.md) — harness, asset staging,
   capture wait/two-identical rule.
4. `examples/models/` and its resources (sizes/formats); `src/config.h`
   `SUPPORT_FILEFORMAT_*` model loaders; `psp-tests/samples/Makefile.inc`,
   `run_sample.sh`, `psp-tests/scene_3d`; `docs/psp/memory-map.md` §5/§9/§13
   and Phase 15 cooked-asset cookers if large model assets need repacking.

**First action.** Refresh the four existing old ports
(`psp-tests/samples/models/{cubicmap_rendering,first_person_maze,mesh_picking,yaw_pitch_roll}`)
to the current harness (host0 paths, fixed/scripted camera, no `DrawFPS`), then
port the T2 wave starting with `models_rotating_cube`/`models_textured_cube`,
then the T3 rewrite wave. See the readiness block for the exact mechanism and
asset budget per row.

**Readiness audit (2026-12-25).** Verified on `6d3adf3d0` + driver `b64`
(`4903f2d0…`) + Lane B `d61e1e8a…` / Lane A `cf75fa50…`; lanes A/B free;
evidence `/home/psp/evidence/p13s15/readiness-summary.md` + `t0-audit.md`. A
temporary Lane B device probe was built/run then deleted (`_probe-main.c` kept).

- **Model loaders enabled** (`src/config.h:293-314`): OBJ/MTL, IQM, GLTF/GLB,
  VOX, M3D, `SUPPORT_MESH_GENERATION=1`, `SUPPORT_GPU_SKINNING=1` (library).
  **Samples compile with `SUPPORT_GPU_SKINNING` undefined**, so the
  `#if SUPPORT_GPU_SKINNING` blocks in `models_animation_gpu_skinning` /
  `models_animation_blending` are compiled out (CPU path); only
  `models_animation_blend_custom` loads a skinning shader unconditionally.
- **Device probe (Lane B, heap 8192 unless noted):** `robot.glb` loads (19
  meshes, 43 bones, 14 anims, 201 keys, 0 images); `greenman.glb` loads (1
  mesh, 12 bones, 4 anims, 512² RGB image); `guy.iqm`+`guyanim.iqm` load (14
  bones, 2 anims, 61 keys); OBJ: `turret` 1888 lines OK (2346 verts),
  `bridge` 1725 OK, `character` 3454 OK (4812), `house` 4564 OK (5487),
  `well` 1030 OK; with the declared probe heaps `market` 7301 fails at 8192 and
  loads at 16384 (8742), `plane` 10858 fails at 8192 and loads at 16384 (7692),
  `castle` 12919 fails at 8192/16384 (Bus error in tinyobj `parseLine`).
  `chr_knight.vox` hard faults in `Vox_LoadFromMemory`; `cesium_man.m3d`,
  `seagull.m3d`, `suzanne.m3d` hard fault in `m3d_load` (unaligned loads on MIPS).
- **OBJ heap cost (corrected during implementation):** tinyobj allocates
  `sizeof(Command)*num_lines` (~1.1 KB per line, `f[64]`+`f_num_verts[64]`)
  without an OOM check; `castle.obj` needs ≈13.8 MB. `PSP_HEAP_SIZE_KB(n)`
  **caps** the heap; without it (the automatic heap) the program owns nearly all
  user RAM (free system memory reads 782,336 B) and `castle.obj` loads on both
  Lane B and Lane A (21,504 verts). Declaring 8192/16384 makes the big OBJ
  parses OOM. `models_loading`, `models_yaw_pitch_roll` and the other OBJ ports
  therefore use the automatic heap — no `PSP_HEAP_SIZE_KB` override.
- **VOX/M3D loaders are broken on MIPS:** `Vox_LoadFromMemory` advances by
  `chunkSize` only over `nTRN/nGRP/nSHP/LAYR` chunks with non-4-multiple sizes
  (e.g. 26 B) then reads an unaligned `unsigned int*`; `m3d_load` casts raw
  file offsets to pointers. `models_loading_vox` drops (G9 voxel-lighting
  shader + loader fault); `models_loading_m3d` is blocked (G8 M3D loader).
- **CPU skinning renders only with the sample-local workaround.**
  `UpdateModelAnimation` computes `mesh.animVertices`/`animNormals` then calls
  `rlUpdateVertexBuffer` (`rmodels.c:2842-2847`), a no-op on native
  (`rl_native.c:806-807`); for textured meshes `pspGePack` baked the bind pose
  at upload and `DrawMesh` draws that stale bake. Probe: greenman `1_idle` and
  IQM `dance` hashes constant across keys without it; after
  `UpdateMeshBuffer(mesh, 0, mesh.animVertices, vertexCount*3*4, 0)` and
  `(mesh, 2, mesh.animNormals, …)` each frame, hashes vary per key
  (greenman `46742c13/465f4ea3/bd8ab33f/2af443d7`; IQM
  `7edde64f/12703103/8f23f29b/bddf6223`). `robot.glb` has no TEXCOORD_0 so it
  does not bake and animates without the workaround. `UpdateMeshBuffer` drops
  the bake (`pspGeRemove`/`pspGeRemoveBounds`); cost = one bake
  invalidation/draw per mesh per frame (measure in T2/T3). **No library
  change** — apply the workaround sample-locally after each
  `UpdateModelAnimation`/`Ex`.
- **par_shapes FPU IUV trap** (unchanged): `GenMeshPlane`, `GenMeshSphere`,
  `GenMeshHemiSphere`, `GenMeshCylinder`, `GenMeshTorus`, `GenMeshKnot` use
  par_shapes (`rmodels.c:3045,3253,3297,3343,3465,3513`), whose welded-normal
  path allocates uninitialised normals → NaN → FPU IUV. Rewrite with local
  analytic meshes (pattern `psp-tests/samples/shaders/mesh_local.h`);
  `GenMeshCube`/`GenMeshPoly` are safe.
- **Native traps (unchanged):** `DrawCube*`/`DrawSphere*` push/translate into
  the 2D batch and do not transform on native (use `GenMeshCube`+`DrawMesh`,
  local sphere mesh, `DrawLine3D`); `rlPushMatrix`/`rlRotatef`/`rlTranslatef`
  do not transform batched vertices (`models_rlgl_solar_system` rewrites to
  CPU matrices / `DrawMeshEx`); `rlEnablePointMode`/`rlDisablePointMode`,
  `rlCheckRenderBatchLimit`, `rlEnableDepthMask`/`rlDisableDepthMask` are not
  exported (`models_point_rendering` would fail to link); `rlLoadTextureCubemap`
  is unimplemented (`rl_native.c:372`). `DrawCubeTexture`/`DrawCubeTextureRec`
  (absolute world vertices), `DrawBillboard`/`DrawBillboardPro`, and
  `UpdateTexture` (`rl_native.c:232-247`) work. `GenMeshDecal` is sample-local
  CPU code.
- **Textures/VRAM:** default 8888; `PSP_SetTextureFormat(PSP_TEXTURE_5650/4444)`
  is the sample lever; free VRAM after the default font **916,992 B**.
  1024² = 4,194,304 (8888) / 2,097,152 (16-bit); 512² = 1,048,576 / **524,288**;
  256² = 262,144 / **131,072**; 128×256 = 131,072 / 65,536; 128² = 65,536 /
  32,768. 1024²→256² via `gen_assets.py` (precedent `mesh_picking`):
  `guytex.png` (`loading_iqm`), `character_diffuse.png` (`decals`).
  `greenman.glb` 512² body needs 5650 (524,288) in `animation_gpu_skinning`;
  `bone_socket` = 512² + 3×256² = 917,504 at 5650 (512 B over free) → repack
  body to 256² (4×131,072 = 524,288 at 5650). 512² generated textures
  (`procedural_decals` checker, `mesh_uv_painting` canvas) use 5650 or 256².
- **Camera/input:** `UpdateCamera(CAMERA_ORBITAL)` uses wall-clock
  `GetFrameTime` → fixed 1/60 orbit; `CAMERA_FIRST_PERSON`/`THIRD_PERSON`/
  `FREE` read non-zero core mouse delta → fixed/scripted cameras; `GetTime`/
  `GetFrameTime` → frame/60; `GetCharPressed`=0, `IsFileDropped`=false,
  `SetMouseCursor` warns per call; no `DrawFPS`. `psp_input.h` maps
  nub→virtual 800×450 pointer and SPACE/ENTER/LEFT/RIGHT/UP/DOWN/W/A/S/D;
  other keys (1–8, P, G, H, T, F, SPACE hold) need explicit frame schedules.
  `raygui.h` is needed by `animation_blending`, `animation_timing`,
  `mesh_uv_painting`, `procedural_decals` — copy
  `psp-tests/samples/shapes/raygui.h` to `psp-tests/samples/models/` or add
  `-I../shapes`.
- **Four old ports already exist** in `psp-tests/samples/models/` from
  `29b4d3fb9` (2026-12-17): `cubicmap_rendering`, `first_person_maze`,
  `mesh_picking`, `yaw_pitch_roll`. Refresh them to the harness (`host0:`
  paths, fixed/scripted camera, no `DrawFPS`; `yaw_pitch_roll` needs heap
  16384 for `plane.obj`; `mesh_picking` already has a 256² turret texture and
  `gen_assets.py`) and re-run before marking ported.

**32-row classification** (details in `/home/psp/evidence/p13s15/t0-audit.md`):

- **port (27):** existing-refresh `cubicmap_rendering`, `first_person_maze`,
  `mesh_picking`, `yaw_pitch_roll`; simple/loadable `rotating_cube`,
  `textured_cube`, `billboard_rendering`, `directional_billboard`,
  `heightmap_rendering`, `loading_gltf`, `loading_iqm`, `loading`,
  `animation_timing`, `animation_blending`, `animation_gpu_skinning`,
  `bone_socket`, `decals`, `basic_voxel`; rewrite `mesh_generation`,
  `procedural_decals`, `mesh_uv_painting`, `geometric_shapes`,
  `box_collisions`, `orthographic_projection`, `waving_cubes`,
  `tesseract_view`, `rlgl_solar_system`.
- **blocked (1):** `loading_m3d` (G8 M3D loader unaligned fault).
- **drop (4):** `animation_blend_custom` (G9 shader), `loading_vox`
  (G9 voxel-lighting shader + VOX loader fault), `point_rendering`
  (rl point mode symbols missing, no GE points), `skybox_rendering`
  (G9 shaders + cubemap/HDR/FBO APIs).

Expected ledger: models **27 ported / 0 possible / 1 blocked / 4 drop**; corpus
totals **176 ported, 0 possible, 8 blocked, 43 drop** (176+0+8+43 = 227).

**Harness corrections.** `run_sample.sh` hardcodes Lane A — use the Lane B
procedure (Commands block). `pspgu-build.sh --check` reports **b64**
`4903f2d0…` (b63 is stale). Stage assets under `$HOSTFS/resources/...`
preserving relative paths (`models/gltf`, `models/obj`, `models/iqm`,
`billboard.png`, `skillbot.png`, `cubicmap*.png`, `heightmap.png`,
`raylib_logo.png`); downscaled assets with provenance in the sample
`resources/` (`git add -f` png; `.gitignore:153`); never stage 1024² originals.
Sample pattern: 480×272, 3D direct (2D HUD with `PspSceneCamera()` 0.6 where
needed), 600 frames, `DONE frames 600` + sleep, fixed 1/60, manual/scripted
camera, scheduled input, seeded RNG, no `GetTime`/`GetFrameTime`/`DrawFPS`,
two identical 391,734-byte captures, build marker `MODEL …`. Open items:
Lane A 32 MB check for `yaw_pitch_roll` at heap 16384; `bone_socket` GLB
texture repack + 5650 total; workaround fidelity/cost; par_shapes local mesh
parity; confirm `GenMeshPlane` par_shapes trap.

**Hard rules.**

- **Never edit `examples/`.** Copy the source and required resources into
  `psp-tests/samples/models/<name>/`; record provenance.
- **No renderer/platform/driver/library change.** Missing capability/gate is
  recorded `blocked` with owner/trigger; do not edit `tools/pspgu/` or core
  model code here.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:`, two identical 391,734-byte captures per ported sample, build
  marker/evidence under `/home/psp/evidence/p13s15/`.
- **Resource/VRAM discipline.** Repack or choose formats only where the
  project's existing capabilities allow (5650/4444/CLUT, 512 windows,
  `PSP_GU_DEPTH=0`/`PSP_GU_TEXFMT=auto` as documented); record any visual
  difference; no silent asset substitution.
- **Ledger discipline.** Update every changed row and the ledger totals in
  the same commit (P13-S19), preserving 227 total rows.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check for heavy assets; evidence `/home/psp/evidence/p13s15/`; leave
  `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s15

# stage the models corpus assets (downscales + GLB repacks) into "$HOSTFS/resources":
python3 psp-tests/samples/models/gen_assets.py "$HOSTFS/resources"

# after copying a sample + resources into psp-tests/samples/models/<name>/:
make -C psp-tests/samples/models/<name> clean
make -C psp-tests/samples/models/<name> NATIVE=1
cp psp-tests/samples/models/<name>/<name>.prx "$HOSTFS/<name>.prx"
# staged assets go under "$HOSTFS/resources/" with relative paths
# (models/gltf, models/obj, models/iqm, billboard.png, skillbot.png, ...)
# and downscaled copies in the sample resources/ dir (`git add -f` png; .gitignore:153)

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S15 models corpus" > /home/psp/evidence/p13s15/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s15/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s15/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the verified
Lane B procedure. Sample pattern: `TARGET = <name>`; `include ../../Makefile.inc`.

**Do not touch.** `examples/` (upstream corpus), driver `tools/pspgu/*`,
renderer/model core code (Phase 10 / P10-S61 own them), other categories,
`examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Re-audit all 32 model samples under the closed Phase 10 capabilities; port
every sample that fits with two identical captures and a build marker, and
record exact `blocked`/`drop` verdicts with gate/trigger for the rest, keeping
the sample ledger and category totals consistent.

## 2. Why now

`models` is the largest unaudited category (32 samples) and the old `G8`
block is stale: Phase 10 closed the 3D/model path. An audit tells us whether
the path is actually covered by the upstream corpus and separates remaining
gaps (shaders/animation/large assets) from fixable harness work. It is also
required before the all-corpus close (P13-S18).

## 3. Scope

**In:** `psp-tests/samples/models/**` (copied samples/resources/provenance
notes), sample-local remap/asset staging, `psp-tests/samples/Makefile.inc`/
`run_sample.sh` only for generic harness fixes, `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/` edits, renderer/library/driver/platform changes, new
shader/animation/skinning features, cooked-asset cooker changes (P15),
other categories, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` (`4903f2d0…`) verified; current library
      (`d61e1e8a…` Lane B / `cf75fa50…` Lane A) and sample harness build.
- [x] `examples/models` and resources available; `src/config.h` model formats
      and current model capabilities recorded (`SUPPORT_FILEFORMAT_*`,
      `SUPPORT_MESH_GENERATION`, `SUPPORT_GPU_SKINNING`; loader probe results
      in `/home/psp/evidence/p13s15/readiness-summary.md` §1–§2).
- [x] Ledger `models` rows archived (0/0/32/0; totals 149/0/39/39) at
      `6d3adf3d0`.
- [x] Asset size/VRAM budget baseline recorded (916,992 B free after the
      default font; 1024²/512²/256² padded sizes; PSP-1000 32 MB).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 32 model samples and close/assign G8 per row.** Source-scan required APIs (`LoadModel*`, `DrawModel*`, animations, shaders, RTT, input), asset formats/sizes/padded VRAM, expected gates; classify port wave A/B/blocked/drop | `done` | audit table for all 32 rows with file:line/resource evidence; gate G8 verdict recorded | `/home/psp/evidence/p13s15/t0-audit.md`, `final-summary.md` |
| T1 | **Asset staging and budget preparation.** Copy only required resources; measure/pad-sized textures/models against VRAM; prepare allowed format/scale/depth-off rewrites; check two-sample staging isolation and host0 paths. | `done` | asset table with padded bytes/VRAM fit; staged assets build/load; no silent asset edits | `psp-tests/samples/models/gen_assets.py`, `final-summary.md` |
| T2 | **Port wave A — simple/static/loadable models (14).** `rotating_cube`, `textured_cube`, `billboard_rendering`, `directional_billboard`, `heightmap_rendering`, `loading_gltf`, `loading_iqm`, `loading`, `animation_timing`, `animation_blending`, `animation_gpu_skinning`, `geometric_shapes`, `box_collisions`, `orthographic_projection`; apply the sample-local `UpdateMeshBuffer` animation workaround where needed; build/run/capture twice, add build markers. | `done` | each ported sample logs `DONE`, two identical captures, ledger `ported` | `/home/psp/evidence/p13s15/<name>.log`, `<name>_{1,2}.raw` |
| T3 | **Port wave B — interactive/rewrite samples (13).** `cubicmap_rendering`, `first_person_maze`, `mesh_picking`, `yaw_pitch_roll` (refresh existing), `bone_socket`, `decals`, `procedural_decals`, `mesh_uv_painting`, `basic_voxel`, `mesh_generation`, `tesseract_view`, `waving_cubes`, `rlgl_solar_system`; rewrite batched 3D shapes and par_shapes generators with local analytic meshes; fixed/scripted cameras; scheduled input. | `done` | each ported sample interactive/rendering with two captures; blockers recorded with gate/trigger | `/home/psp/evidence/p13s15/<name>.log`, `<name>_{1,2}.raw` |
| T4 | **Resolve blocked/drop rows.** Record exact gate/trigger: `loading_m3d` (G8 M3D loader unaligned fault), drops `animation_blend_custom` (G9), `loading_vox` (G9+VOX fault), `point_rendering` (rl point mode missing), `skybox_rendering` (G9+cubemap/HDR); update ledger rows (`loading` resolved as a port on the automatic heap). | `done` | every row `ported`/`blocked`/`drop` with reason; no stale `G8` without current evidence | `ledger.md` |
| T5 | **Gates, ledger and docs close.** Verify ledger totals/category tables; representative capture checks; confirm no core/driver diff; update Phase 13 page/summary as required; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | ledger totals consistent; docs strict; evidence archived; lanes free | commit log, `final-summary.md` |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `6d3adf3d0` + driver `b64` (`4903f2d0…`) +
  Lane B `d61e1e8a…` / Lane A `cf75fa50…`; lanes A/B free; all 32 models rows
  audited from source/resources plus a Lane B device probe (temporary `_probe`
  deleted; source kept at `/home/psp/evidence/p13s15/_probe-main.c`):
  26 port (4 existing old ports from `29b4d3fb9` refreshed + 22 new; 10
  rewrites), 2 blocked (`loading` — castle.obj 12,919 lines ≈13.8 MB tinyobj
  `Command` array, fails at heap 8192/16384; `loading_m3d` — M3D loader
  unaligned-load hard fault on all 3 files), 4 drop (`animation_blend_custom`
  G9 shader; `loading_vox` G9 voxel-lighting shader + VOX loader unaligned
  chunk fault; `point_rendering` rl point-mode symbols missing/no GE points;
  `skybox_rendering` G9 shaders + cubemap unimplemented + HDR 2048×1536).
  Probe facts: GLTF/IQM/OBJ loaders verified (robot 19 meshes/43 bones/14
  anims; greenman 12 bones/4 anims; IQM 61 keys; OBJ up to house 4564 lines at
  heap 8192; plane 10858/market 7301 at 16384; character 3454 OK); CPU skinning
  needs the sample-local `UpdateMeshBuffer(animVertices/normals)` workaround
  (hashes constant without, vary per key with; robot untextured animates
  without); `SUPPORT_GPU_SKINNING` undefined in sample builds (blending/gpu
  samples take CPU path); par_shapes FPU trap, batched 3D shape bug, missing
  rl* symbols, 8888 default/916,992 B VRAM, 512² @5650 524,288 B, 1024²→256²
  G3 staging documented; expected ledger models 26/0/2/4, corpus 175/0/9/43;
  Lane B harness corrections and asset staging; preconditions checked;
  Status → ready for implementation; no code change.
- 2026-12-25 — implementation on `6d3adf3d0`/`e33cfd82d` + driver `b64`
  (`4903f2d0…`); all 27 port rows built and run on Lane B with two identical
  391,734-byte captures each (see `final-summary.md` for the hash table):
  T2 14 ports (`rotating_cube`, `textured_cube`, `billboard_rendering`,
  `directional_billboard`, `heightmap_rendering`, `loading_gltf`, `loading_iqm`,
  `loading`, `animation_timing`, `animation_blending`, `animation_gpu_skinning`,
  `geometric_shapes`, `box_collisions`, `orthographic_projection`) + T3 13
  (4 refreshed old ports `cubicmap_rendering`, `first_person_maze`,
  `mesh_picking`, `yaw_pitch_roll` + `bone_socket`, `decals`,
  `procedural_decals`, `mesh_uv_painting`, `basic_voxel`, `mesh_generation`,
  `tesseract_view`, `waving_cubes`, `rlgl_solar_system`). Shared
  `model_helpers.h` (local analytic plane/sphere/hemisphere/cylinder/torus/knot,
  world-space cube/sphere/wire helpers, CPU-animation `UpdateMeshBuffer`
  workaround, fixed 1/60 orbit) and `gen_assets.py` (1024²→256² textures, GLB
  image repack: greenman body 256² / gear 128²). `raygui.h` copied for the four
  raygui samples. Corrections found during implementation: `PSP_HEAP_SIZE_KB(n)`
  caps the heap and the automatic heap is nearly all user RAM — `castle.obj`
  loads on both lanes (21,504 verts), so `models_loading` is a port, not blocked;
  `models_procedural_decals` needs an off-axis camera x (0.01) because
  `GetRayCollisionBox` divides by a zero ray component and traps the PSP FPU;
  `models_waving_cubes` grid is 8³ (512 cubes) for the 20 fps budget (15³ = 5
  fps). Blocked: `loading_m3d`; drop: `animation_blend_custom`, `loading_vox`,
  `point_rendering`, `skybox_rendering`. Ledger updated to models 27/0/1/4,
  totals 176/0/8/43; Phase 13 page updated; no library/driver change; lanes
  unlocked; evidence `/home/psp/evidence/p13s15/`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 32 models rows resolved; every ported row has 2 identical captures | 27 ported / 1 blocked / 4 drop; 27 × 2 identical 391,734 B | measured |
| parity | no renderer/library/driver change; other gates unaffected | no core/driver diff; sample builds only | measured |
| memory | staged assets fit VRAM/heap (Lane A 32 MB where heavy); no silent asset substitution | max staged 512² @5650 524,288 B; 4 GLB repack 327,680 B; castle.obj parses on auto heap (Lane A + B) | measured |
| docs | ledger totals/category tables consistent; `mkdocs --strict` | PASS; totals 176/0/8/43 | measured |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 32 models samples | rows classified | 27 port / 1 blocked / 4 drop | T0 + implementation |
| port | b64 | 27 model samples | frames/captures/hash/VRAM | 27 × `DONE frames 600`, two identical 391,734 B captures | hashes in `final-summary.md` |
| close | — | ledger | ported/blocked/drop total | 176 ported, 0 possible, 8 blocked, 43 drop | 227 rows |

## 8. Exit criteria

- [x] All 32 `models` samples are audited; every row is `ported` with build
      marker + two identical captures or `blocked`/`drop` with gate/reason.
- [x] The stale `G8` blanket verdict is replaced by current per-sample
      evidence; ledger and Phase 13 totals are updated.
- [x] No renderer/driver/library change; evidence archived, docs strict,
      lanes free.

## 9. Result

Closed 2026-12-25. 32 rows: **27 ported, 1 blocked, 4 drop**; ledger totals
**176 ported, 0 possible, 8 blocked, 43 drop**. Every port builds on b64,
runs 600 bounded frames on Lane B (`DONE frames 600` + sleep), logs a `MODEL`
marker and produced two identical 391,734-byte captures. Per-sample captures
and notes are in `/home/psp/evidence/p13s15/final-summary.md`.

Highlights:

- CPU-skinned animation (glTF/IQM) renders through a sample-local
  `UpdateMeshBuffer` call after `UpdateModelAnimation`/`Ex`; no library change.
- Local analytic generators replace par_shapes (FPU IUV trap); world-space
  mesh/line helpers replace batched `DrawCube*`/`DrawSphere*`/`DrawLine`-free
  matrix primitives; `rlgl_solar_system` uses CPU matrix composition.
- `models_loading` (castle.obj 12,919 lines) and `yaw_pitch_roll` (plane.obj
  10,858 lines) load on the automatic heap on both lanes; a declared
  `PSP_HEAP_SIZE_KB(8192/16384)` caps the heap and OOMs them.
- `models_procedural_decals` nudges camera x to 0.01 because
  `GetRayCollisionBox` divides by an exactly zero ray component (PSP FPU trap).
- `models_waving_cubes` uses an 8³ grid (512 cubes) instead of 15³ for the
  20 fps PSP frame budget; `models_bone_socket`/`animation_gpu_skinning` use
  repacked GLB images to fit VRAM; 512² generated textures use 5650.
- Blocked: `models_loading_m3d` (M3D loader unaligned fault). Drop:
  `models_animation_blend_custom` (G9), `models_loading_vox` (G9 + VOX loader
  fault), `models_point_rendering` (rl point mode missing), `models_skybox_rendering`
  (G9 + cubemap/HDR).

## 10. Follow-ups

- Remaining shader-dependent models samples are decided by P13-S16 (158).
- Asset size/cooking improvements belong to Phase 15 (P15-S1..S5).
- All-corpus audit/close is P13-S18 (160).

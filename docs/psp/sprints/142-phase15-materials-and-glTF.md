# Sprint 142 (P15-S4) — Cooked tilemaps, model materials and glTF

| | |
|---|---|
| Roadmap phase | [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Sprint | P15-S4 |
| Branch / base commit | `master` @ `3935e79a6`; driver pspgu **b64** `4903f2d0…` on both lanes; Lane B lib `=0` `f7e28754…` / `=1` `8d8273e5…`; Lane A lib `=0` `d11b51d9…` / `=1` `6a72302e…` |
| Started / closed | 2026-12-20 (written) / 2026-12-24 (closed) |
| Build number(s) | library rebuilt for `PSP_COOKED_ASSETS=0`/`=1` on both lanes; driver `b64` unchanged |
| Tasks | 8/8 done (T0–T7) |
| Status | **Closed** — implemented and verified 2026-12-24 |

## 0. Handover

**Situation.** Sprints 137–139 (P15-S1..S3) define and implement the PSPA1 cooker
for textures (`kind=1`), single-material meshes (`kind=2`), audio (`kind=3`) and
fonts (`kind=5`), plus transparent sibling resolution and cooked loaders.
P15-S4 is the remaining Phase 15 slice: `kind=4` tilemaps (reserved in the v1
spec), multiple mesh materials/material descriptors, glTF/GLB input, and the
remaining load-time path for tilemaps and models. Runtime loaders must keep the
existing rendering pipeline: `DrawModel`/`DrawMesh`, `UploadMesh`, `pspGePack`
and the existing baked cache; no new draw path, no runtime glTF/PNG parsing on
device.

**Read before acting**, in this order:

1. [Phase 15](../phases/15-asset-pipeline/index.md) — extension rings and non-goals.
2. [PSPA1 spec](../specs/psp-cooked-assets.md) — current v1 container, kind rules
   and the explicit note that tilemap (`kind=4`) and material/glTF work need a
   version or flags decision.
3. [P15-S1 (137)](137-phase15-asset-cooker-foundation.md),
   [P15-S2 (138)](138-phase15-transparent-asset-resolution.md),
   [P15-S3 (139)](139-phase15-audio-font-cookers.md) — implementation and
   measured load-time/RAM/VRAM baselines this sprint extends.
4. Existing code: `src/platforms/rlpsp_asset.{c,h}`, `src/raylib.h` PSP block,
   `src/rtextures.c` (`DrawTextureRec`), `src/rmodels.c` (`LoadModel` /
   `LoadModelFromMesh` / `UnloadModel` / material handling),
   `src/platforms/rlpsp_2d.h` (`rlpspDrawTextureQuadsEx`), `tools/pspgu/gl_texture.c`
   cooked texture path, `psp-tests/samples/textures/tiled_drawing/`.
5. Reference cookers (read-only, MIT):
   `/home/psp/ref/psp-forge/cli/cookers/{tilemap.py,gltf.py,mesh.py,texture.py}`
   and `/home/psp/ref/psp-forge/docs/ASSET_PIPELINE.md`.

**First action.** Run T0 after 137–139 are closed: archive their evidence and
baseline load-time/RAM/VRAM numbers; audit `tiled_drawing` and a multi-material
GLTF/OBJ source on the current tree, and confirm which raylib APIs the probe
must mirror (`DrawTextureRec`/`DrawModel`/`UnloadModel`/`LoadModelFromMesh`).

**Hard rules.**

- **No runtime parsing on device.** PNG/JSON/GLTF/GLB parsing happens only in
  `psp-cook`; the PSP validates the binary PSPA1 container and installs it via
  existing cooked-texture/mesh paths. Unknown magic/version/kind/flags/offsets
  reject with a zero result and one warning, allocating nothing.
- **Container compatibility.** Existing PSPA1 v1 files (`kind=1,2,3,5`) keep
  loading byte-identically. Tilemap uses `kind=4` under v1 (it was reserved for
  P15-S4). Model/material payload uses **version 2** and `kind=6` (see binding
  decisions); loaders accept version 1 and 2 and reject other versions.
- **Single draw path.** `PSP_LoadCookedModel` returns a standard raylib `Model`
  whose meshes/materials draw through the existing `DrawModel`/thin/merged path
  and `pspGePack` cache; no custom renderer. `PSP_LoadCookedTileMap` returns
  packed tile IDs and an optional batched draw helper that uses the existing
  `rlpspDrawTextureQuadsEx`/sprite batch; no new driver path.
- **Geometry limits and determinism.** 16-bit indices, ≤65,535 vertices per
  mesh, ≤32 meshes / ≤16 materials / ≤16 embedded textures; output deterministic
  (same input + flags → same SHA-256); reject overflow/unsupported
  features (Draco, KTX2/Basis, skins/animations in this sprint) with a clear
  error; budget warnings >3,000 tris / >256 KiB.
- **Licence.** `psp-forge` is MIT; reimplement documented behaviour; if code is
  copied, retain the MIT notice in `tools/psp-asset/LICENSE.psp-forge`.
- **Lane discipline.** Check → lock → work → unlock; Lane B default, Lane A for
  32 MB boot; no simultaneous lanes; evidence under
  `/home/psp/evidence/p15s4/`. Do not commit fixtures/binaries.
- **Do not touch:** upstream raylib core outside tiny PSP-guarded blocks in
  `LoadModel`/`LoadTexture` hooks from P15-S2; `PSPTCK1` behaviour; driver
  state outside any needed `b64` integration; unrelated working-tree files;
  default sample behavior until T6 adoption decision.

**Commands.**

```sh
cd /home/psp/raylib-psp
python3 -m unittest discover -s tools/psp-asset/tests -v
make -C src clean && make -C src -j4 && sha256sum src/libraylib.a
# probes follow psp-tests/cooked_probe pattern with NATIVE=1 PSP_LARGE_MEMORY=0
make -C psp-tests/cooked_model_probe clean && make -C psp-tests/cooked_model_probe NATIVE=1
make -C psp-tests/cooked_tilemap_probe clean && make -C psp-tests/cooked_tilemap_probe NATIVE=1
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane b lock --purpose "P15-S4 cooked tilemaps/models"
./tools/psp-lane.sh --lane b status
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

**Done means** §8, with evidence in every task row.

## 1. Objective

`psp-cook` converts orthogonal Tiled JSON maps to PSPA1 `kind=4` tilemaps and
static multi-material glTF/GLB models to PSPA1 v2 `kind=6` models; the PSP loads
them through `PSP_LoadCookedTileMap` and `PSP_LoadCookedModel` (and transparent
siblings when `PSP_COOKED_ASSETS=1`) with no runtime JSON/glTF/PNG decoding,
draws them pixel-identically to the standard controls, reuses the existing
mesh/material/texture pipeline, frees cleanly, and records measured load-time,
RAM and VRAM improvements over the runtime loaders.

## 2. Why now

P15-S1..S3 deliver cooked textures, meshes, audio and fonts, but tilemaps and
multi-material models are still loaded by runtime code paths, and the Phase 15
page marks P15-S4 as the remaining unwritten slice. The 3D storm/3D demos and
real ports use multi-material meshes; glTF is the modern interchange format.
Finishing P15-S4 closes the Phase 15 exit criteria and gives later games a
complete cooked-asset route.

## 3. Scope

**In:** `tools/psp-asset/` tilemap + model/glTF cookers, container v2 format
module, CLI (`tilemap`, `model`, recursive `cook`, `inspect`, `verify`), host
tests/fixtures; `docs/psp/specs/psp-cooked-assets.md`; `src/platforms/rlpsp_asset.{c,h}`,
PSP extension declarations in `raylib.h`, minimal P15-S2 hook extension for
`.gltf`/`.glb`; `psp-tests/cooked_tilemap_probe/`, `psp-tests/cooked_model_probe/`;
samples `textures/tiled_drawing` and one model sample smoke; docs/evidence.

**Out:** skeletal animation/vertex skinning (follow-up; glTF animation data is
not consumed this sprint), runtime glTF/OBJ/JSON/PNG parsing, compressed/Draco
meshes, KTX2 textures, PBR shader parity (GE fixed-function: diffuse colour +
diffuse texture + alpha flag only), tilemap object/image layers, isometric
maps, container CRC, tilemap streaming, changing default `LoadModel`/`LoadTexture`
behavior, `libpspforge`.

## 4. Preconditions

- [x] Sprints 137–139 closed (`5d38ed712`, `79d9d154f`, `63bc5bc6e`); spec/tooling/loaders and evidence in `/home/psp/evidence/p15s{1,2,3}/`.
- [x] Lanes B and A free (checked 2026-12-24); baseline gate hashes archived
      (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `sound_loading dd8c0acc…`,
      `psp_showcase c548ce27/2e7b0b17/ba894810`, probes PASS).
- [x] `tools/psp-texcook.py` golden verify(cook7) ok; 25 host tests pass.
- [x] Python 3.12.3 + Pillow 10.2.0 (FreeType) available; fixtures generated by probe/test scripts.
- [x] `PSP_COOKED_ASSETS ?= 0` (P15-S2/S3 measured decision); `PSP_LARGE_MEMORY=0`; driver `b64`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and contract audit.** Archive P15-S1..S3 evidence, gate hashes, current load-time/RAM/VRAM tables. Audit `PSP_LoadCookedMesh`/`LoadModelFromMesh`/`UnloadModel`, material maps, `tiled_drawing`, and a multi-material glTF/OBJ fixture; record the exact Model/Mesh/Texture ownership contract and what `UnloadModel` frees (textures are app-owned in raylib, so define cooked model ownership). | `done` | audit notes with file:line; baseline tables archived; no unresolved ownership question | audit + ownership decisions in task log; baseline gates archived; `/home/psp/evidence/p15s4/` |
| T1 | **Spec v1 kind 4 and v2 kind 6 + format module.** Add tilemap `kind=4` (v1) and model `kind=6` (v2) to `psp-cooked-assets.md`: exact headers, tables, alignment, validation order and rejection rules; update header status/future kinds. Extend `psp_asset/formats/container.py`: v1/v2 version validation, tilemap/model pack/parse/validate, embedded texture entries, negative tests (bad counts/flags/offsets/alignment/indices/material index/version). No runtime code. | `done` | spec and module agree byte-for-byte; unit tests cover every rejection path and valid hand-built headers; v1 fixtures still validate | `container.py` v1/v2 matrix, `TILE_SUB`/`MODEL_*` pack/parse/validate; `tests/test_p15s4.py` negatives; spec §4/§7 |
| T2 | **Tilemap cooker + host tests.** `psp-cook tilemap <map.json|tmj> <out.pspa>`: orthogonal Tiled JSON, flat `tilelayer` data, up to 8 layers, `map_w/map_h` 1..256, tile size 8..64, tileset columns 1..256; row-major little-endian `u16` tile IDs (0 empty); reject chunked/infinite/object-only maps, non-tile layers ignored with warning, overflow/budget warnings (>256 KiB or >4 layers); deterministic output. Recursive `cook` rules for tilemap; `inspect`/`verify`; host tests (multi-layer, empty tiles, limits, malformed JSON/overflow, determinism). | `done` | host tests pass; golden SHA-256 stable; verify round-trips; out-of-range inputs rejected | `cookers/tilemap.py`; tests multi-layer/empty/firstgid/warnings/limits/errors/determinism; `tilemap` CLI/rules |
| T3 | **Tilemap runtime loader, helper and probe.** Add `PspTileMap` and `PSP_LoadCookedTileMap`/`PSP_UnloadCookedTileMap` in `rlpsp_asset.{c,h}` + PSP block of `raylib.h`; optional `PSP_DrawCookedTileMap` using existing `rlpspDrawTextureQuadsEx` batch (layer order, visible-tile culling, tileset columns/rect math); zero on error + one warning; allocation with `RL_CALLOC`/free. Add `psp-tests/cooked_tilemap_probe` (pattern `cooked_probe`): source-only control vs cooked-only (source absent), invalid sibling, draw/capture hash equal to control, leak loop 50×, load-time/RAM table; smoke `tiled_drawing` or equivalent. | `done` | probe builds; cooked vs control captures byte-identical; invalid returns zero + warning; 50 cycles leak 0; load-time/RAM recorded | `PspTileMap` + `PSP_LoadCookedTileMap`/`Unload`/`Draw` batch helper; probe PASS ref/cooked `571d11c5`, invalid zero, 50-cycle delta 0, load 853 µs |
| T4 | **Model/glTF cooker + material descriptors + host tests.** `psp-cook model <in.gltf|glb> <out.pspa>`: parse glTF 2.0/GLB, bufferViews/accessors, TRIANGLES/STRIP/FAN, node transforms baked into world-space vertices, normals (computed flat if absent), UVs (0,0 if absent), exact vertex dedupe + 16-bit indices, multiple primitives → meshes, materials → diffuse RGBA, diffuse texture (embedded as nested kind-1 PSPA1 payloads, default 8888/rules override), alpha mode/flags; reject skins/animations (or explicit warning/drop), Draco/KTX2/compressed, >32 meshes/16 materials/16 textures/65,535 vertices; deterministic. Recursive `cook` rules and inspect/verify; host tests with generated minimal glTF/GLB fixtures (single/multi-material, transforms, strip/fan, dedupe, errors, determinism). | `done` | host tests pass; golden SHA stable; fixtures round-trip; rejection paths covered | `cookers/model.py` glTF/GLB/embedded/external textures, strip/fan, transforms, dedupe, rejects; tests; `model` CLI/rules |
| T5 | **Cooked model runtime loader + transparent hook + probe.** Add PSPA1 v2 `kind=6` reader and `PSP_LoadCookedModel`/`PSP_UnloadCookedModel` (or documented ownership with `UnloadModel`) in `rlpsp_asset.{c,h}`/`raylib.h`; construct raylib `Model` with meshes (`UploadMesh`/`LoadModelFromMesh` path so `pspGePack` works), `Material` array with diffuse texture/color/`TextureFilter` as cooked; embed texture loading through the existing cooked-texture memory/path; free partials on failure; zero on error. Extend P15-S2 `LoadModel` sibling hook for `.gltf`/`.glb` when `PSP_COOKED_ASSETS=1`. Add `psp-tests/cooked_model_probe` (source-only control, cooked-only with source absent, invalid sibling, `DrawModel` capture hash vs control, 50-cycle load/unload leak, load-time/RAM/VRAM, one-sample smoke). | `done` | probe builds; cooked vs runtime control capture identical on multi-material textured mesh; source absent works; invalid rejected; leaks 0; tables recorded | `PSP_LoadCookedModel`/`PSP_UnloadCookedModel` + LoadModel `.gltf/.glb` hook; probe control=cooked `46d39a33`, explicit, invalid zero, 50-cycle delta 0, raw 3.36→cooked 2.13 ms |
| T6 | **Device gates, measurements and default decision.** Lane B: run both probes and existing gates (`basic_shapes`, `batch_check`, `cooked_probe`, `cooked_asset_probe`, `cooked_loader_probe`, `cooked_media_probe`, `psp_showcase`, `scene_3d`, `tiled_drawing`/model sample smoke) with `PSP_COOKED_ASSETS=0/1`; captures/hashes 0 diff; measure cooked vs runtime load time/RAM/VRAM for tilemap/model arms; missing-sibling overhead; two runs control→change→control. Decide P15 hooks default per measured rule (only adopt `=1` if 0 diff, not slower, overhead ≤0.05 ms/asset on host0; note ms0 separately). Lane A 32 MB boot/probe with `PSP_LARGE_MEMORY=0`. | `done` | gate hashes recorded and 0 diff; load/memory tables filled; default decision recorded; Lane A PASS; evidence archived | gates both switch arms identical (`16e3726d…`, `b69830b8…`, `dd8c0acc…`, showcase `c548ce27/2e7b0b17/ba894810`, scene `abeb5e81…`, tiled `00f10a87…`); probes PASS both arms; Lane A both arms PASS; default kept `0` |
| T7 | **Docs, recipes, phase/nav and close.** Update PSPA1 spec (v2/kind 4/6, material/tilemap rules), `docs/psp/recipes/cooked-assets.md` (tilemap/model CLI, rules, ownership, limitations), `memory-map.md`/`environment.md` as needed, phase 15 table, nav; task log/Result; `mkdocs build --strict`; archive evidence; confirm unrelated files untouched and lanes free. | `done` | docs strict; links resolve; evidence archived; lanes free | spec/recipe/memory-map/environment/phase/plan updated; `mkdocs build --strict` passes; committed and pushed |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.
- 2026-12-24 — readiness review (base `9f5ee4509`): **ready to implement after settling the binding decisions
  below inside T0/T1**; no code/runtime blocker found. Findings:
  - **Version/kind matrix (T1):** `container.py:parse_header` currently hardcodes `version == 1` and kinds
    `1,2,3,5`; v1 `kind=4` and v2 `kind=6` need explicit version/kind validation (v1: 1,2,3,4,5; v2: 6 only;
    loaders accept 1 and 2, reject others). Existing v1 fixtures must still parse unchanged. The v2 kind 6
    payload layout is not written anywhere yet (the sprint says "see binding decisions"); T1 must define the
    sub-header/material/mesh/texture tables before T4/T5.
  - **Model ownership (T0/T5):** `UnloadModel` (`src/rmodels.c:1245`) frees meshes, material map arrays and
    model arrays but **not textures** (raylib convention: caller owns material textures; see comment at
    `rmodels.c:1250`). Embedded model textures loaded by kind 6 therefore leak if the caller only calls
    `UnloadModel`. Decision: expose `PSP_UnloadCookedModel` that unloads each unique cooked-owned texture
    then calls `UnloadModel`, and document that transparent `LoadModel("*.gltf")` cooked models must be
    released with it (or with textures unloaded first). Adding texture ownership to `UnloadModel` would
    touch upstream core outside the allowed LoadModel/LoadTexture hooks.
  - **glTF control path:** `SUPPORT_FILEFORMAT_GLTF` is 1 (`src/config.h:303`), cgltf is compiled into
    `rmodels.c:91/5757`, `MATERIAL_MAP_ALBEDO == MATERIAL_MAP_DIFFUSE` (`raylib.h:771/784`), and
    `LoadImageFromCgltfImage` handles data URIs, external files and bufferView PNG/JPEG (`rmodels.c:5646`).
    No PSP sample currently loads `.gltf/.glb`; T0 must verify one generated minimal GLB/glTF fixture on
    the device before using `LoadGLTF` as the model pixel control, and T4 must mirror raylib's glTF
    winding/UV/material-map conventions.
  - **Tilemap control and tileset binding:** raylib has no runtime Tiled JSON loader; `tiled_drawing`
    (`psp-tests/samples/textures/tiled_drawing/main.c`) only tiles an image with `DrawTextureTiled` and its
    `resources/patterns.png` is not currently staged in hostfs. So the tilemap probe needs a generated
    reference control (e.g. generator writes reference tile IDs/rects into a probe header or a reference
    draw path using `DrawTextureRec`), not a "source loader". `rlpspDrawTextureQuadsEx`
    (`src/platforms/rlpsp_2d.h:31`) is the batch entry: one texture, array src/dst, count chunked, texture
    <=512. The map-only cooker (`psp-cook tilemap map.json`) has no tileset image: decide that `PspTileMap`
    stores map/layer/tile geometry + tileset columns and `PSP_DrawCookedTileMap` takes a caller-supplied
    `Texture2D` tileset (mirroring forge `forge_tilemap_load(ptm_path, tex_path)`), or embed a texture index
    in kind 4 — pick one in T1/T3 and document.
  - **Tiled edge cases (T2):** decide handling for base64/zlib-compressed layer data (support or clear
    reject; "flat tilelayer data" implies JSON array), gid flip bits (mask vs reject; u16 IDs cannot carry
    them), multiple tilesets, non-tile layers (warn/ignore), and out-of-range gids; record in spec/tests.
  - **`.gltf/.glb` hook routing (T5):** `LoadModel` hook (`rmodels.c:1138`) currently always calls
    `PSP_TryLoadCookedMesh` (kind 2); `.gltf/.glb` siblings must dispatch to kind 6 while `.obj` keeps
    kind 2, and a wrong-kind sibling must fail per the P15-S2 contract.
  - Existing runtime APIs/samples verified: `PSP_LoadTextureCooked`/`PSP_LoadCookedMesh` + `pspGePack` path,
    `LoadModelFromMesh`, `UnloadModel`, `DrawModel`, `LoadGLTF`; Python stdlib json/struct is sufficient for
    glTF/GLB and Tiled JSON; Pillow for embedded PNG/JPEG textures. Licences: forge `gltf.py`/`tilemap.py`
    are MIT references; our layout is new PSPA1 v2/kind4, clean reimplementation.
- 2026-12-24 — **T0–T7 implemented.** Decisions taken: tilemap calls `PSP_DrawCookedTileMap(map, tileset,
  originX, originY)` with caller-owned tileset texture, flat JSON only, flipped gids/compressed layers/
  multiple tilesets rejected; model v2 kind 6 tables defined; `PSP_UnloadCookedModel` owns embedded textures;
  `LoadModel` routes `.gltf/.glb` to kind 6 and `.obj` to kind 2. `container.py` version matrix v1 kinds
  1..5 / v2 kind 6; 33 host tests pass. Runtime: `PSP_LoadCookedTileMap`/`PSP_DrawCookedTileMap`,
  `PSP_LoadCookedModel`/`PSP_UnloadCookedModel`, nested textures uploaded via synthesized kind-1 header.
  Probes: tilemap reference/cooked `571d11c5` identical, 853 µs load, 96 B, invalid zero, 50-cycle delta 0;
  model runtime glTF control vs cooked `46d39a33` identical, 2 meshes/2 materials, 3.36 ms raw -> 2.13 ms
  cooked, invalid zero, 50-cycle heap delta 0/resident 2→2. Gates both switch arms identical incl
  tiled_drawing `00f10a87…`; cubicmap sample smoke DONE; Lane A 32 MB both switch arms PASS
  (model raw 4849 -> cooked 2976 µs). Default stays `PSP_COOKED_ASSETS=0`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| host tests | all `tools/psp-asset` unit tests pass; deterministic outputs | 33 tests OK; tilemap/model hashes stable | PASS |
| gates | `basic_shapes` 284, `batch_check`, cooked probes, showcase/scene_3d captures/hashes unchanged | all identical both arms x2/1: `16e3726d…`, `b69830b8…`, `c548ce27/2e7b0b17/ba894810`, `abeb5e81…`, tiled `00f10a87…` | PASS |
| pixel parity | cooked tilemap/model captures identical to runtime controls (multi-material/textured model included) | tilemap `571d11c5`; model multi-material `46d39a33` | PASS |
| load-time / memory | record PNG/tilemap/glTF→cooked load time and RAM/VRAM deltas; no leak across 50 cycles; no regression on source-only | model 3.36→2.13 ms; tilemap 853 µs; 50-cycle deltas 0; VRAM 256 B | PASS |
| 32 MB | Lane A boots/probe passes with `PSP_LARGE_MEMORY=0` | tilemap + model probes PASS both arms | PASS |
| docs | `mkdocs build --strict` passes | PASS |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | lib `=1` `8d8273e5…`, `b64` | tilemap reference draw | capture | `571d11c5` | generated reference IDs via `DrawTextureRec` (no runtime Tiled loader) |
| change | lib `=1` `8d8273e5…`, `b64` | `PSP_LoadCookedTileMap` + `PSP_DrawCookedTileMap` | capture / µs / RAM | capture `571d11c5` identical; load 853 µs; tiles 96 B (2×6×4×2) | `probe-tilemap-{1,2}.log` |
| control | lib `=1` `8d8273e5…`, `b64` | runtime `LoadGLTF` (`src/model.glb`, 2 mats, embedded PNG) | µs / capture | 3359 / 3339 µs (runs 1/2); capture `46d39a33` | control textures released manually before unload |
| change | lib `=1` `8d8273e5…`, `b64` | `LoadModel` sibling v2 kind 6 / explicit | µs / VRAM / capture / leak | 2128 / 2219 µs; capture `46d39a33`; texture 8×8 8888 = 256 B VRAM; 50-cycle heap delta 0, resident 2→2; file 848 B | `probe-model-{1,2}.log` |
| source-only | both switches | sibling probe | µs overhead | inherited host0 `FileExists` ~0.26 ms miss (138 `PROBE G`); source-only arms PASS both switches | no new lookup path |

## 8. Exit criteria

- [x] PSPA1 spec + format module cover tilemap (`kind=4`) and model v2 (`kind=6`)
      with negative validation; v1 assets remain compatible.
- [x] `psp-cook tilemap` and `psp-cook model` work on deterministic fixtures;
      host tests pass with stable SHA-256.
- [x] Device probes pass cooked-only (source absent), invalid sibling, pixel
      parity and leak checks; existing gates 0 diff.
- [x] Load-time/RAM/VRAM table and default hook decision recorded; Lane A
      32 MB check passes; `mkdocs build --strict` passes; evidence archived.

## 9. Result

Closed 2026-12-24. PSPA1 v1 `kind=4` tilemaps and v2 `kind=6` multi-material models are specified, cooked on
the host and loaded on device through existing draw paths.

- **Tilemaps:** flat orthogonal Tiled JSON (up to 8 layers, single tileset, u16 gids) -> 32-byte sub-header +
  layered tile IDs; `PSP_LoadCookedTileMap` copies into RAM, `PSP_DrawCookedTileMap` uses
  `rlpspDrawTextureQuadsEx` with caller-owned tileset texture, layer order and screen culling. Probe reference
  vs cooked capture `571d11c5` identical; invalid blobs zero+warning; 50-cycle heap delta 0; load 853 µs, 96 B.
- **Probes final frame:** probes keep final-frame assets resident and draw two settle frames; the tilemap final frame shows the 6×4 tile grid at (16,16) and the model final frame shows the two side-by-side quads (textured checker left, red material right). The model probe disables the GE cull/merge classifier (`rlpspEnableCulling(0)`) for its tiny 4-vertex fixture; both runtime control and cooked model render the same pixels (`46d39a33`).
- **Models:** glTF 2.0/GLB static multi-material -> v2 tables (32 meshes/16 materials/16 embedded textures);
  node transforms baked, strip/fan converted, dedupe/16-bit indices; embedded textures cooked to §2 payloads.
  `PSP_LoadCookedModel` uploads meshes via `UploadMesh`/`pspGePack`, materials via `LoadMaterialDefault`;
  `PSP_UnloadCookedModel` unloads unique embedded textures then `UnloadModel` (explicit ownership documented).
  Transparent `LoadModel` routes `.gltf/.glb` siblings to kind 6, `.obj` to kind 2. Runtime glTF control vs
  cooked capture `46d39a33` identical; 3.36 -> 2.13 ms; 50-cycle heap delta 0, resident 2→2; invalid zero.
- **Gates:** both switch arms identical (`basic_shapes`, `batch_check`, `cooked_probe`, `cooked_asset_probe`,
  `cooked_loader_probe`, `cooked_media_probe`, `psp_showcase`, `scene_3d`, `tiled_drawing` capture
  `00f10a87…`); `cubicmap_rendering` smoke DONE. Lane A 32 MB probes PASS both arms (model raw 4849 ->
  cooked 2976 µs). Default `PSP_COOKED_ASSETS=0` kept. Evidence: `/home/psp/evidence/p15s4/`.

## 10. Follow-ups

- Skeletal animation/skinning and glTF animation tracks (hardware GE skinning
  path) — separate Phase 10/15 sprint after static models.
- Tilemap streaming/large worlds, isometric maps, object/image layers.
- Container CRC32/versioned checksums if asset corruption becomes a concern.
- Sample/demo migration to cooked-only deployment after per-sample A/B measurement.
# Recipe: transparent cooked assets (P15-S2)

How to cook a game's assets offline to PSPA1 and deploy them so the standard
`LoadTexture` / `LoadModel` calls resolve the cooked files on a PSP build.

## Sibling convention

A cooked file is the original path plus `.pspa`:

| source call | cooked candidate |
|---|---|
| `LoadTexture("a/b/hero.png")` | `a/b/hero.png.pspa` |
| `LoadModel("a/b/cube.obj")` | `a/b/cube.obj.pspa` |
| `LoadWave("sfx/blip.wav")` / `LoadSound(...)` | `sfx/blip.wav.pspa` |
| `LoadFontEx("ui/font.ttf", 32, ...)` | `ui/font.ttf.pspa` |
| `LoadModel("models/hero.glb")` | `models/hero.glb.pspa` (v2 kind 6) |
| `LoadTexture("host0:/x.png")` | `host0:/x.png.pspa` |

The suffix makes `tree.png` and `tree.obj` distinct, and a path that already
ends in `.pspa` is accepted as-is. The candidate is built on the stack bounded
by `MAX_FILEPATH_LENGTH` (1024 on PSP); a path that would truncate logs one
warning and returns a zeroed object.

Resolution runs only inside the load functions (never per frame):

- sibling absent → the standard raylib loader runs unchanged;
- sibling present and valid for the caller's kind → the cooked loader, no fallback;
- sibling present but invalid/wrong kind → one `TRACELOG(LOG_WARNING, ...)` and
  a zeroed `Texture2D`/`Model` (the source is not decoded; a broken cook stays visible).

Mesh v1 carries geometry only. A transparent `LoadModel` returns a one-mesh
model with `LoadMaterialDefault()`; bind the texture in code:

```c
Model m = LoadModel("models/cube.obj");     // cube.obj.pspa if deployed
m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = tex;
```

## Cooker CLI

```sh
tools/psp-asset/psp-cook cook assets --out assets-cooked \
    --rules psp-asset.json --verify
```

- Mirrors the tree: `a/b.png` → `<out>/a/b.png.pspa`, `a/b.obj` → `<out>/a/b.obj.pspa`.
- Defaults: PNG cooked as exact `8888` (single level, POT pad); OBJ as deduplicated
  indexed mesh. Unsupported files are reported and force a non-zero exit.
- `.psp-cook-cache.json` in the output directory stores source sha256/size, rule
  and cooker version. A second run skips unchanged files; changing a source, its
  rule or the cooker version re-cooks only what moved. Output bytes are deterministic.
- `--clean` clears the output directory first.
- `--verify` parses every output with the PSPA1 container validators.
- `--strict-budget` turns size warnings into errors and removes the offending output.
  Advisory limits: texture > 512 KiB; mesh > 256 KiB; source not POT or > 512.
- Single-file commands remain available: `psp-cook texture in.png out.pspa
  --format 5650|5551|4444|8888|clut8|clut4`, `psp-cook mesh in.obj out.pspa`,
  `psp-cook inspect|verify out.pspa`.

### Rules file

```json
{
  "rules": [
    { "glob": "ui/*.png",  "kind": "texture", "format": "5650" },
    { "glob": "**/*.png",  "kind": "texture", "format": "8888", "budgetBytes": 65536 },
    { "glob": "models/*.obj", "kind": "mesh" }
  ]
}
```

First matching rule wins. A pattern without `/` also matches basenames; `**`
spans directories. `kind` must match the extension (PNG texture, OBJ mesh).

### Tilemaps and models

```sh
psp-cook tilemap map.tmj map.tmj.pspa           # Tiled orthogonal JSON -> v1 kind 4
psp-cook model hero.glb hero.glb.pspa           # static glTF/GLB -> v2 kind 6
```

- Tilemap: flat orthogonal Tiled JSON arrays only (base64/compressed layers, flipped gids, infinite/chunked
  maps and multiple tilesets are rejected); 1..8 layers, map 1..256, tile 8..64 px, tileset columns 1..256.
  The tileset image is not embedded: load it as a texture and call
  `PSP_DrawCookedTileMap(map, tileset, originX, originY)` (layer order, visible-tile culling via the existing
  `rlpspDrawTextureQuadsEx` sprite batch); `PSP_UnloadCookedTileMap(map)` frees tile IDs. Recursive rules:
  `kind: "tilemap"` for `.tmj`/`.json`.
- Model: static glTF 2.0/GLB with TRIANGLES/STRIP/FAN, node transforms baked, multiple primitives/materials,
  embedded/external PNG/JPEG textures (default 8888; `--texture-format` or `textureFormat` rule). Rejects
  skins/animations, Draco/KTX2/Basis, >32 meshes/16 materials/16 textures/65,535 vertices. `LoadModel`
  resolves `.gltf/.glb` siblings to kind 6 and `.obj` siblings to kind 2 when `PSP_COOKED_ASSETS=1`.
  **Unload cooked models with `PSP_UnloadCookedModel(model)`**: it unloads the unique embedded textures then
  calls `UnloadModel`; `UnloadModel` alone does not release material textures (raylib convention) and would
  leak them. Recursive rules: `kind: "model"`, optional `textureFormat`.
- Measured (`cooked_tilemap_probe`, `cooked_model_probe`): tilemap load 853 µs / 96 B, reference vs cooked
  capture `571d11c5`; model runtime glTF 3.36 ms vs cooked 2.13 ms, capture `46d39a33`, 50-cycle heap delta 0;
  Lane A 32 MB both probes PASS both switch arms.

### Audio and fonts

```sh
psp-cook audio sound.wav sound.wav.pspa            # WAV -> s16 44.1 kHz, 64-frame aligned
psp-cook font KAISG.ttf KAISG.ttf.pspa --size 32 --padding 4 --charset ascii
```

- Audio: 8/16/24/32-bit PCM WAV, mono/stereo/multi; wider samples downshift to s16, >2 channels downmix to
  stereo, mono stays mono unless `--stereo`, non-44.1 kHz is resampled, frames are padded to a multiple of 64.
  Compressed inputs (`.mp3/.ogg/.flac/.m4a`) need `ffmpeg` on the host; without it the cooker returns a clear
  error. `LoadWave`/`LoadSound` use the sibling when `PSP_COOKED_ASSETS=1`; `LoadMusicStream` is unchanged.
- Font: `LoadFontEx` uses the sibling only when the requested size equals the baked `baseSize` and the cooked
  glyph table covers all requested codepoints (NULL/0 = ASCII 32..126; NULL with count N = ASCII 32..32+N-1).
  A size or charset mismatch falls through to the TTF/OTF loader; a malformed sibling fails with a warning
  and a zeroed `Font`. Baked text uses Pillow/FreeType, so keep baked-size text on the cooked path (FreeType
  and stb_truetype metrics differ), and verify captures rather than assuming TTF pixel parity. Atlas size
  is a POT rectangle (ASCII 32/padding 4 -> 512x256, 512 KiB at 8888; a `format: "clut8"` rule shrinks it
  but changes palette precision). `LoadFont` (default 32/ASCII) uses the same hook.
- Measured on Lane B (`cooked_media_probe`, `PSP_COOKED_ASSETS=1`): `LoadSound` 22.4 -> 11.5 ms,
  `LoadWave` 12.4 -> 5.9 ms, `LoadFontEx(32)` 88.3 -> 87.4 ms (host0 read of the 512 KiB atlas dominates);
  50-cycle load/unload heap deltas 0; cooked-font capture `d0969a7d` stable across runs; audio gate
  `sound_loading` meaudio `underruns=0`.

### NPOT sources

PSPA1 textures are powers of two (8..512). The cooker pads non-POT sources to
the next POT with transparent pixels and warns, and the loaded `Texture2D`
reports the padded size. Samples that lay out by `tex.width`/`tex.height` can
therefore render differently from a raw NPOT upload; keep cooked textures POT
(<= 512) or adapt the sample.

## Build switch and deploy

`src/Makefile` defines `PSP_COOKED_ASSETS ?= 1` in the PSP block since P17-S1
(Sprint 164; the standard build resolves siblings, raw fallback when absent):

```sh
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8)                  # standard, cooked default
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=0 -j8)  # opt-out control
```

`=1` logs each resolved sibling at `LOG_INFO` (`ASSET: cooked texture [...]`,
`ASSET: cooked mesh [...]`); `=0` compiles the hooks out (control build).
Samples get an optional no-op-by-default target:

```sh
make -C psp-tests/samples/textures/sprite_button cook COOK=1 COOK_SRC=../../resources
```

### Default decision (updated P17-S1, 2026-12-25)

The standard default is now **`PSP_COOKED_ASSETS=1`** (opt-out `=0`). Since
P18-S3 (Sprint 167) sibling resolution is a single open (`pspReadFileStatus`):
open failure falls back to the raw loader, an opened invalid sibling warns and
returns the zeroed handle, and the old per-asset `FileExists` probe (~0.26 ms
miss / ~0.57 ms hit on host0, kept only as the probe G API benchmark) is gone.
P16-S1 validated the cooked corpus 183/183 with a cooked library; P17-S1 flipped
the standard default and verified all raylib gates exact (`basic_shapes
16e3726d…`, `batch_check b69830b8…`, `blend_gate PASS`), 6/6 cooked probes PASS,
and the launcher sweep 183/183 in both default and `=0` arms. Galaga boots from
ms0 in **1,566 ms cooked** with single-open resolution (25 cooked loads, 0 raw
decodes, 6 music), down from 1,919 ms before P18-S3; the p17s1 raw reference was
1,740.6 ms.
`LoadImage`, `LoadMusicStream` and raw CPU image paths remain uncooked; keep
`PSP_COOKED_ONLY` an explicit profile.


## Cooked-only profile (P15-S5, Sprint 152)

For a production build that carries no runtime decoders and uses only PSPA1 assets:

```sh
# full profile: textures/meshes/audio/fonts/tilemaps/models, decoders compiled out
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1 -j8)

# 2D profile: no rmodels/raudio/meaudio, models/audio asset code excluded
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1 \
    RAYLIB_MODULE_MODELS=FALSE RAYLIB_MODULE_AUDIO=FALSE -j8)
```

`PSP_COOKED_ONLY=1` sets `PSP_COOKED_ASSETS=1` by default and disables the runtime PNG/BMP/TGA/JPG/GIF/
QOI/PEP/PSD/DDS/HDR/PIC/PNM/KTX/ASTC/PKM/PVR, TTF/FNT/BDF, OBJ/MTL/IQM/GLTF/VOX/M3D, WAV/OGG/MP3/QOA/FLAC/
XM/MOD decoders plus image export/generation, mesh generation, GPU skinning, screen capture, compression
API and automation events; `ImageResize` uses `ImageResizeNN`. Transparent loads require a `.pspa` sibling
(and explicit tilemap/model APIs work as usual); missing/invalid returns zero + one warning with no raw
fallback. The default font is lazy: `InitWindow` skips its upload, `GetFontDefault()` loads it on demand
and restores the standard font white rectangle for shapes.

Measured 2026-12-24 on Lane B/Lane A: full profile text 790,052 B vs standard 1,744,460 B (−54.7 %),
2D profile 331,901 B (−81.0 %); `basic_shapes` PRX 1,726,738 → 939,058 / 812,178 B; standard/profile
gates (`basic_shapes 16e3726d…`, `batch_check b69830b8…`, `psp_2d_showcase 674d6721…`) exact; profile
boot zone font 5,723→0 µs and init heap −98,144 B; `cooked_profile_probe` PASS both lanes/arms.
Profile caveats: `LoadMusicStream` stays standard (no cooked music streaming yet); audio-enabled profile
retains libmeaudio stream objects (`qoa_decode`), while the 2D trim removes audio entirely; cooked font
siblings require matching `baseSize`/codepoint coverage.

## Verification

- Host tests: `python3 -m unittest discover -s tools/psp-asset/tests -v`
  (mirror paths, rules, cache/skip/recook, clean, verify, determinism, errors).
- Probe: `psp-tests/cooked_loader_probe` (`make fixtures` then `make NATIVE=1
  PSP_COOKED_ASSETS=1`): arms A source-only, B cooked-only (identical capture
  `2889e5d4`), C invalid sibling, D explicit loaders, E 50-cycle leak check,
  F load-time table, G `FileExists` API cost (P18-S3 removed it from the cooked hooks;
  missing/invalid/raw-fallback cases are covered by A/B/C).
- Media probe: `psp-tests/cooked_media_probe` (`make fixtures` then `make NATIVE=1
  PSP_COOKED_ASSETS=1`): audio/font source fallback, cooked-only, invalid siblings,
  explicit loaders, size/coverage fallback, 50-cycle leaks, load times; capture
  `4adc3220…` stable across two runs (`PSP_COOKED_ASSETS=0` skips cooked arms).
- Tilemap probe: `psp-tests/cooked_tilemap_probe` (`make fixtures` then `make NATIVE=1`);
  reference vs cooked capture `571d11c5`, invalid blobs, 50-cycle leak, load time.
- Model probe: `psp-tests/cooked_model_probe` (`make fixtures` then `make NATIVE=1
  PSP_COOKED_ASSETS=1`); runtime glTF vs cooked capture `46d39a33`, explicit loader,
  invalid sibling, 50-cycle leak, load time (`PSP_COOKED_ASSETS=0` skips hooked arms).
- Gates with both switch arms: `basic_shapes` `16e3726d…`, `batch_check`
  `b69830b8…`, `cooked_probe`, `cooked_asset_probe` PASS, `scene_3d`,
  `psp_showcase` `c548ce27/2e7b0b17/ba894810`; Lane A 32 MB probe PASS both arms.
- Sample smoke: `psp_2d_bunnymark` (`wabbit_alpha.png` cooked-only, source
  removed) capture identical `e7884cda…`.

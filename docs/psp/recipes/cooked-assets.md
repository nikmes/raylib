# Recipe: transparent cooked assets (P15-S2)

How to cook a game's assets offline to PSPA1 and deploy them so the standard
`LoadTexture` / `LoadModel` calls resolve the cooked files on a PSP build.

## Sibling convention

A cooked file is the original path plus `.pspa`:

| source call | cooked candidate |
|---|---|
| `LoadTexture("a/b/hero.png")` | `a/b/hero.png.pspa` |
| `LoadModel("a/b/cube.obj")` | `a/b/cube.obj.pspa` |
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

### NPOT sources

PSPA1 textures are powers of two (8..512). The cooker pads non-POT sources to
the next POT with transparent pixels and warns, and the loaded `Texture2D`
reports the padded size. Samples that lay out by `tex.width`/`tex.height` can
therefore render differently from a raw NPOT upload; keep cooked textures POT
(<= 512) or adapt the sample.

## Build switch and deploy

`src/Makefile` defines `PSP_COOKED_ASSETS ?= 0` in the PSP block:

```sh
(cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ASSETS=1 -j8)
```

`=0` compiles the hooks out (control build). `=1` logs each resolved sibling at
`LOG_INFO` (`ASSET: cooked texture [...]`, `ASSET: cooked mesh [...]`).
Samples get an optional no-op-by-default target:

```sh
make -C psp-tests/samples/textures/sprite_button cook COOK=1 COOK_SRC=../../resources
```

### Default decision (2026-12-24)

The default stays **`PSP_COOKED_ASSETS=0`**. Measured on Lane B `host0:`:
`FileExists` costs ~0.26 ms per miss and ~0.57 ms per hit (per 1,000 calls), so
probing a sibling on every load exceeds the 0.05 ms/asset budget. Cooked load
times matched or beat raw for meshes (cube 5.4 → 2.0 ms) and were within noise
for textures (64²/128²/256²); all existing gates were pixel-identical with the
switch on (no siblings present). Adopt `=1` per project after measuring the
target deploy medium, or use a cook index (follow-up P15-S5).

## Verification

- Host tests: `python3 -m unittest discover -s tools/psp-asset/tests -v`
  (mirror paths, rules, cache/skip/recook, clean, verify, determinism, errors).
- Probe: `psp-tests/cooked_loader_probe` (`make fixtures` then `make NATIVE=1
  PSP_COOKED_ASSETS=1`): arms A source-only, B cooked-only (identical capture
  `2889e5d4`), C invalid sibling, D explicit loaders, E 50-cycle leak check,
  F load-time table, G `FileExists` cost.
- Gates with both switch arms: `basic_shapes` `16e3726d…`, `batch_check`
  `b69830b8…`, `cooked_probe`, `cooked_asset_probe` PASS, `scene_3d`,
  `psp_showcase` `c548ce27/2e7b0b17/ba894810`; Lane A 32 MB probe PASS both arms.
- Sample smoke: `psp_2d_bunnymark` (`wabbit_alpha.png` cooked-only, source
  removed) capture identical `e7884cda…`.

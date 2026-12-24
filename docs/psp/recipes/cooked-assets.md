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
- Media probe: `psp-tests/cooked_media_probe` (`make fixtures` then `make NATIVE=1
  PSP_COOKED_ASSETS=1`): audio/font source fallback, cooked-only, invalid siblings,
  explicit loaders, size/coverage fallback, 50-cycle leaks, load times; capture
  `4adc3220…` stable across two runs (`PSP_COOKED_ASSETS=0` skips cooked arms).
- Gates with both switch arms: `basic_shapes` `16e3726d…`, `batch_check`
  `b69830b8…`, `cooked_probe`, `cooked_asset_probe` PASS, `scene_3d`,
  `psp_showcase` `c548ce27/2e7b0b17/ba894810`; Lane A 32 MB probe PASS both arms.
- Sample smoke: `psp_2d_bunnymark` (`wabbit_alpha.png` cooked-only, source
  removed) capture identical `e7884cda…`.

# PSPA1 — cooked asset container (v1)

| | |
|---|---|
| Status | **implemented** for texture (1), mesh (2), audio (3) and font (5) kinds — P15-S1/137, P15-S2/138 sibling resolution + recursive cooking, P15-S3/139 audio + font; kind 4 tilemap and v2 model/material are P15-S4/142 |
| Owner | Phase 15 — [Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Producer | `tools/psp-asset/psp-cook` (host, Python 3.11+ and Pillow) |
| Consumer | `PSP_LoadTextureCooked` (texture), `PSP_LoadCookedMesh` (mesh), `PSP_LoadCookedWave` (audio), `PSP_LoadCookedFont` (font) plus the transparent `LoadTexture`/`LoadModel`/`LoadWave`/`LoadFontEx` hooks in `src/platforms/rlpsp_asset.c` |
| Replaces | nothing: the existing `PSPTCK1` CLUT texture blob and `PSP_LoadTextureCooked` stay supported; `psp-cook --legacy-psptck1` still emits it |

This is the binary contract between the host-side asset cooker and the PSP runtime loaders. No PNG, JPEG,
OBJ, WAV/MP3/OGG, TTF/OTF or glTF parsing happens on the device for cooked assets. Every byte is little-endian and every payload is 16-byte aligned,
because the GE reads vertex and texture memory through DMA.

## 1. Container header

32 bytes at offset 0. `file_size` must equal `32 + payloadBytes`; trailing bytes are rejected.

| offset | size | field | v1 rule |
|---|---|---|---|
| 0 | 8 | `magic` | `"PSPA1\0\0\0"` (`50 53 50 41 31 00 00 00`) |
| 8 | 2 | `version` | `1` |
| 10 | 1 | `kind` | `1` texture, `2` mesh; `3` audio and `5` font specified by P15-S3 (Sprint 139); `4` tilemap reserved for P15-S4 |
| 11 | 1 | `flags` | `0` in v1; unknown bits rejected |
| 12 | 4 | `payloadBytes` | bytes after the 32-byte header; multiple of 16; must match the file length |
| 16 | 16 | `reserved` | all zero; a non-zero reserved byte is rejected |

Validation order in both loaders: magic → version → kind → flags → file length / `payloadBytes` → kind payload.
Any failure returns a zero-initialised `Texture2D`/`Mesh`, logs one `TRACELOG(LOG_WARNING, ...)` line and
allocates nothing.

## 2. Texture payload (`kind = 1`)

Sub-header, 56 bytes at payload offset 0:

| offset | size | field | rule |
|---|---|---|---|
| 0 | 2 | `width` | power of two, 8..512; swizzle minimum: T4 ≥ 32, T8 ≥ 16, 16-bit ≥ 8, 32-bit ≥ 4 |
| 2 | 2 | `height` | power of two, 8..512 |
| 4 | 2 | `tbw` | texture buffer width in texels; must equal `width` in v1 |
| 6 | 1 | `format` | `GU_PSM_*`: 0 `5650`, 1 `5551`, 2 `4444`, 3 `8888`, 4 `T4`, 5 `T8` |
| 7 | 1 | `levels` | 1..8 for T4/T8; exactly 1 for 5650/5551/4444/8888 in v1 |
| 8 | 2 | `entries` | CLUT entries: 16 for T4, 256 for T8, 0 otherwise |
| 10 | 2 | `reserved` | zero |
| 12 | 32 | `levelBytes[8]` | swizzled byte count per level, each a multiple of 16; unused slots zero |
| 44 | 12 | `reserved2` | zero |

Payload layout after the sub-header (each section starts on a 16-byte boundary relative to the start of the
payload; the sub-header ends at 56, so 8 bytes of zero padding follow it):

1. **Palette** (only when `entries > 0`): `entries` × 4 bytes `RGBA8888` (R, G, B, A byte order).
   T4 palette = 64 B, T8 = 1024 B; both already multiples of 16.
2. **Levels** in order `0 .. levels-1`: each exactly `levelBytes[i]` bytes, pre-swizzled with the driver's
   16-byte × 8-row block layout (`swizzledOffset` in `tools/pspgu/gl_texture.c`). Padding at the end of a
   level is zero. The sum of `levelBytes[0..levels-1]` plus palette and alignment padding must equal
   `payloadBytes`.

Pixel packing within the pre-swizzled levels: `5650`/`5551`/`4444` are `u16` little-endian packed in the
driver's `packRGBA` order (red low bits); `8888` is four bytes R,G,B,A; `T8` is one index byte; `T4` is two
indices per byte, low nibble first. Mip levels for CLUT formats are box-filtered from level 0 and requantised
against the level-0 palette; the level-0 palette is the only palette in the file.

### Recursive cook (`psp-cook cook <src-dir> --out <dir>`)

- Mirrors the source tree with `.pspa` appended to each file name; supports PNG (texture) and OBJ
  (mesh). Unsupported files are reported and make the command exit non-zero.
- Optional JSON rules: `{"rules": [{"glob": ..., "kind": "texture"|"mesh", "format": ..., "levels": ...,
  "pot": ..., "budgetBytes": ...}]}`; first matching glob wins; PNG default is exact `8888`.
- Incremental cache `.psp-cook-cache.json` in the output directory keyed by source sha256/size, the
  normalised rule and the cooker version; unchanged files are skipped and only changed outputs re-cook.
  `--clean` clears output first, `--verify` parses every output, `--strict-budget` turns budget
  warnings into errors. Output is deterministic.

### Cooker rules (`psp-cook texture <in.png> <out.pspa>`)

- Input: PNG/RGBA. Dimensions that are not powers of two are padded to the next power of two with transparent
  black `(0,0,0,0)` (`--pot pad`, default). Sources larger than 512 in either dimension are Lanczos-downsampled
  to fit 512×512 with a warning. `--pot resize` is the optional alternative.
- Formats:
  - `8888`: exact RGBA.
  - `4444`: RGBA4444, matching the driver's quantisation.
  - `5551`: RGB555 with 1-bit alpha at threshold 128.
  - `5650`: RGB565, alpha dropped.
  - `clut8`: exact RGBA palette when the image has ≤ 256 unique colours (alpha preserved); otherwise
    median-cut to 256 entries.
  - `clut4`: exact palette when ≤ 16 unique colours; otherwise octree/median-cut to 16 entries (minimum
    width 32).
- Mip levels (`--levels N`, default 1 for fixed formats, 1..8 for CLUT) use the same box filter as the legacy
  `tools/psp-texcook.py`; CLUT mip levels are quantised against the level-0 palette.
- Budget warnings (non-fatal unless `--strict-budget`): padded VRAM footprint > 512 KiB; source > 512×512;
  source not power of two.
- `--legacy-psptck1` emits the existing `PSPTCK1` blob for T8/T4 only, byte-for-byte compatible with
  `tools/psp-texcook.py`'s loader format.
- Output must be deterministic: the same input, format and flags produce the same SHA-256.

## 3. Mesh payload (`kind = 2`)

Sub-header, 64 bytes at payload offset 0:

| offset | size | field | rule |
|---|---|---|---|
| 0 | 4 | `vertexCount` | 1..65535 |
| 4 | 4 | `indexCount` | > 0, multiple of 3, ≤ 196605; every index < `vertexCount` |
| 8 | 2 | `flags` | bit 0 indexed, bit 1 has normals, bit 2 has UVs; all three must be set in v1 |
| 10 | 2 | `reserved` | zero |
| 12 | 4 | `triangleCount` | `indexCount / 3` |
| 16 | 12 | `aabbMin[3]` | float32 |
| 28 | 12 | `aabbMax[3]` | float32 |
| 40 | 12 | `center[3]` | bounding-sphere centre, float32 |
| 52 | 4 | `radius` | bounding-sphere radius, float32 |
| 56 | 8 | `reserved2` | zero |

Payload layout after the sub-header, each array starting on a 16-byte boundary relative to the start of the
payload. The sub-header ends at 64, which is already aligned.

1. `positions`: `vertexCount * 3` float32 (`x, y, z`)
2. `normals`: `vertexCount * 3` float32 (`nx, ny, nz`), unit length
3. `texcoords`: `vertexCount * 2` float32 (`u, v`) in raylib/OpenGL convention — the same convention as
   `LoadOBJ` (`src/rmodels.c` flips OBJ's `vt.v` with `1.0f - v`)
4. `indices`: `indexCount` × `uint16`

Each array is zero-padded to the next 16-byte boundary (including the final array). `payloadBytes` equals
the padded end offset. The loader derives array offsets from the counts; there are no stored offsets.

### Cooker rules (`psp-cook mesh <in.obj> <out.pspa>`)

- Input: Wavefront OBJ (`v`, `vt`, `vn`, `f`; negative references resolved per the OBJ format). Faces of
  any size are triangulated as a fan. Missing normals are generated as flat face normals; missing UVs are
  `(0, 0)`.
- UVs are converted to raylib convention (`v_out = 1 - vt.v`).
- Vertices are deduplicated by exact `(position, normal, uv)` tuple into a compact 16-bit index buffer.
  More than 65,535 unique vertices or indices is an error (no silent truncation).
- AABB and bounding sphere are computed from positions after deduplication.
- Budget warnings (non-fatal unless `--strict-budget`): > 3,000 triangles or > 256 KiB payload (PSP-Forge
  defaults; the runtime can draw more, the warning is advisory).
- Deterministic output: same input and flags produce the same SHA-256.

## 4. Audio payload (`kind = 3`)

Sub-header, 16 bytes at payload offset 0:

| offset | size | field | rule |
|---|---|---|---|
| 0 | 1 | `channels` | 1 or 2 |
| 1 | 1 | `bitsPerSample` | 16 |
| 2 | 2 | `reserved` | 0 |
| 4 | 4 | `sampleRate` | 44100 (v1 fixed; other rates rejected) |
| 8 | 4 | `frameCount` | > 0, multiple of 64 frames |
| 12 | 4 | `dataBytes` | `frameCount * channels * 2` |
| 16 | `dataBytes` | PCM | interleaved signed 16-bit little-endian |

`payloadBytes == 16 + dataBytes`; `dataBytes` is already a multiple of 128 (mono 64 frames = 128 B), so no
trailing pad is needed. The loader rejects any mismatch, channel/bits/rate error, non-64-aligned frame count,
or kind/header error, returning a zeroed `Wave`.

### Cooker rules (`psp-cook audio <in.wav> <out.pspa>`)

- Input: WAV 8/16/24/32-bit PCM, mono/stereo/multi-channel. Wider samples are downshifted to s16; >2 channels
  are downmixed to stereo (even channels -> left mean, odd -> right mean); mono is preserved unless
  `--stereo` duplicates it. Non-44.1 kHz input is resampled to 44100 Hz with deterministic integer linear
  interpolation. Frame count is padded with silence to a multiple of 64.
- Optional compressed input (`.mp3/.ogg/.flac/.m4a`, or a WAV the stdlib cannot read) is converted through
  `ffmpeg` when present; if absent the command returns a clear error and host tests do not require ffmpeg.
- Budget warnings: duration > 10 s or PCM payload > 2 MiB (consider streaming); `--strict-budget` makes them
  errors.
- Deterministic output: same input and flags produce the same SHA-256.
- Recursive `cook` treats `.wav`/compressed extensions as audio; rules accept `kind: "audio"` and `stereo`.

## 5. Font payload (`kind = 5`)

Sub-header, 32 bytes at payload offset 0:

| offset | size | field | rule |
|---|---|---|---|
| 0 | 2 | `baseSize` | 1..128; baked pixel height |
| 2 | 2 | `glyphCount` | 1..512 |
| 4 | 2 | `glyphPadding` | 0..16; matches the baked padding |
| 6 | 2 | `reserved` | 0 |
| 8 | 4 | `atlasOffset` | 32 in v1 |
| 12 | 4 | `atlasBytes` | size of a complete §2 texture payload (multiple of 16) |
| 16 | 4 | `glyphsOffset` | 16-aligned; equals `atlasOffset + atlasBytes` |
| 20 | 4 | `reserved` | 0 |
| 24 | 8 | `reserved` | 0 |

At `atlasOffset` sits a complete §2 texture payload (56-byte sub-header + 8 pad + palette + pre-swizzled
levels, POT <= 512). At `glyphsOffset` sit `glyphCount` entries of 32 bytes, strictly sorted ascending by
`value`:

| offset | size | field |
|---|---|---|
| 0 | 4 | `value` (Unicode codepoint, i32) |
| 4 | 4 | `offsetX` (i32, from glyph origin) |
| 8 | 4 | `offsetY` (i32, from line top = ascent + bearing) |
| 12 | 4 | `advanceX` (i32) |
| 16 | 16 | `recX, recY, recW, recH` (f32 pixel rectangle inside the atlas) |

`payloadBytes == align16(glyphsOffset + glyphCount * 32)`. Validation rejects bad sizes/counts/padding,
non-zero reserved bytes, bad offsets/alignment/gap between atlas and glyph table, malformed nested atlas,
unsorted or duplicate glyph values, negative rectangles, and rectangles outside the atlas. Nested atlas
defaults to `8888` (rules/config override); atlas pixels are white RGB with glyph coverage in alpha.

### Cooker rules (`psp-cook font <in.ttf|otf> <out.pspa>`)

- Rasterises with Pillow/FreeType at `--size` (default 32), charset `ascii` 32..126 by default or an explicit
  list/range (`--charset 65-90,97`, max 512 codepoints), `--padding` default 4. Metrics: `offsetY = ascent +
  bearing`, `advanceX = round(getlength)`, glyph rectangles point at glyph pixels inside padded cells.
- Packs glyphs into a single POT atlas (rectangular POT allowed, <= 512x512) with a deterministic shelf
  packer; overflow is an error with guidance. The atlas is cooked through the §2 texture payload path
  (default `8888`, `--format`/rules override).
- Deterministic output for the same input/options/Pillow version; FreeType rasterisation is not
  bit-identical to raylib's stb_truetype, so cooked-font captures are recorded rather than compared
  pixel-for-pixel with the TTF path.
- Recursive `cook` treats `.ttf/.otf` as font; rules accept `kind: "font"` with size/padding/charset/format.

## 6. Runtime ingestion

- **Texture:** `Texture2D PSP_LoadTextureCooked(const char *path)` accepts both `PSPTCK1` (unchanged path) and
  `PSPA1` kind 1. `PSPA1` textures are uploaded by a new driver entry in `tools/pspgu/gl_texture.c` that
  installs the pre-swizzled bytes directly into VRAM, keeps a RAM shadow for residency reloads, and sets
  `GU_NEAREST`/`GU_REPEAT` to match the existing cooked default (apps still override with
  `rlTextureParameters`/`SetTextureFilter`). VRAM allocation uses the existing 512-byte block allocator; no
  fixed VRAM addresses.
- **Mesh:** `Mesh PSP_LoadCookedMesh(const char *path)` returns a raylib `Mesh` with `vertices`, `normals`,
  `texcoords`, `indices`, `vertexCount`, `triangleCount` populated and `vboId = NULL`. The caller passes it to
  `UploadMesh(&mesh, false)` / `LoadModelFromMesh(mesh)` as usual, so the existing `pspGePack` baked-mesh
  cache and thin draw path are used with no new draw path. `RL_FREE`-style ownership:
  `PSP_UnloadCookedMesh(Mesh mesh)` delegates to `UnloadMesh(mesh)`.
- **Audio (P15-S3):** `Wave PSP_LoadCookedWave(const char *path)` validates a kind 3 blob and returns a
  normal raylib `Wave` (`sampleRate=44100`, `sampleSize=16`, `channels`, `frameCount`, `data` allocated with
  `RL_MALLOC`). With `PSP_COOKED_ASSETS=1`, `LoadWave` resolves a `<path>.pspa` sibling through
  `PSP_TryLoadCookedWave` (same absent/valid/invalid contract as textures); `LoadSound` and the existing
  meaudio/miniaudio path are unchanged. `LoadMusicStream` and streaming stay on the standard path.
- **Font (P15-S3):** `Font PSP_LoadCookedFont(const char *path)` validates a kind 5 blob, uploads the nested
  atlas through the existing pre-swizzled texture path (a temporary 32-byte kind-1 header is synthesised in
  RAM around the §2 payload; no driver change), and builds a normal raylib `Font` (`recs`, `glyphs` with
  zeroed `image`, `glyphPadding`, `baseSize`, `texture`). `UnloadFont` frees it unchanged. With
  `PSP_COOKED_ASSETS=1`, `LoadFontEx` uses a kind 5 sibling only when `fontSize == baseSize` and the glyph
  table covers the requested codepoints (NULL codepoints mean ASCII 32.. for `max(count,95)` entries; NULL/0
  means ASCII 32..126); size/coverage mismatch falls through to the standard TTF/OTF loader, while a
  malformed or wrong-kind sibling fails with a warning and a zeroed `Font`.
- **Naming:** public declarations live in `src/raylib.h` inside the existing `#if defined(PLATFORM_PSP)`
  extension block. Implementation lives in `src/platforms/rlpsp_asset.c`/`.h`, compiled only for PSP GL11.
- **Sibling resolution (P15-S2):** a cooked file is deployed beside the original path with `.pspa`
  appended (`a/b.png` → `a/b.png.pspa`, `a/b.obj` → `a/b.obj.pspa`; a path already ending in `.pspa`
  is accepted). With `PSP_COOKED_ASSETS=1` the standard `LoadTexture`/`LoadModel` call
  `PSP_TryLoadCookedTexture`/`PSP_TryLoadCookedMesh` in `src/platforms/rlpsp_asset.c`. Candidate paths
  are built on the stack bounded by `MAX_FILEPATH_LENGTH` (1024 fallback), with no heap allocation and
  no per-frame I/O. Outcomes: sibling absent → the standard loader runs unchanged; sibling valid for
  the caller's kind → the cooked loader runs with no fallback; sibling present but invalid/wrong kind
  → one `TRACELOG(LOG_WARNING, ...)` and a zeroed `Texture2D`/`Model`. `PSP_COOKED_ASSETS ?= 0`
  compiles the hooks out; `=1` logs each resolved sibling at `LOG_INFO`. A v1 mesh has geometry only;
  the transparent `LoadModel` returns `LoadMaterialDefault()` and the caller binds the texture.
  See the [cooked-assets recipe](../recipes/cooked-assets.md).

## 7. Later kinds and future work

- `kind = 4` tilemap and v2 model/material descriptors: P15-S4 (Sprint 142).
- Non-CLUT mipmaps, compressed textures, multiple mesh materials/primitives, material descriptors, glTF
  sources and a container CRC32 are follow-ups; they require a `version` or `flags` bump and a loader update.

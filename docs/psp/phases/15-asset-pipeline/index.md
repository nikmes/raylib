# Phase 15 — Asset pipeline

| | |
|---|---|
| State | **done** — P15-S1..S5 closed 2026-12-24; standard + cooked-only profile gates exact, Lane A 32 MB PASS |
| Depends on | Phases 5–7 (native GU, textures/VRAM, 2D), Phase 10 (3D mesh path, baked-mesh cache), Phase 11 (load path and I/O) |
| Exit criterion | the host-side cooker produces validated PSPA1 textures and meshes, the PSP loads them through opt-in raylib-style APIs with no runtime PNG/OBJ parsing, all existing gates stay byte-identical, and load time / VRAM / RAM are measured against the standard loaders on hardware; audio, fonts and tilemaps are covered by follow-up sprints or explicitly deferred |

## What this phase is about

raylib-psp currently loads art the desktop way: `LoadTexture` decodes PNG with stb_image and swizzles at
runtime, and `LoadModel` parses OBJ on the console. PSP-Forge's asset cooker shows the alternative — convert
PNG/OBJ/WAV offline into hardware formats (swizzled texels, POT padding, CLUT palettes, deduplicated 16-bit
indexed meshes, 44.1 kHz s16 PCM) with budget warnings. This phase brings the **cooker** into raylib-psp's
own style as a host tool plus opt-in loaders. The PSP-Forge micro-engine (`libpspforge`, fixed VRAM layout,
display lists, scene manager, audio thread) is not imported; raylib already owns rendering, residency and
audio.

## Extension rules (raylib style)

The port extends raylib without forking its public API. Every new capability picks a ring:

- **Ring 0 — upstream-shaped core:** portable behaviour that belongs in raylib (public `RLAPI`, `config.h`
  `SUPPORT_*`, small guarded diffs). This phase adds no Ring 0 behaviour.
- **Ring 1 — PSP platform extension:** PSP-only code under `src/platforms/rlpsp_*.c/.h`, opt-in public
  declarations in the existing `#if defined(PLATFORM_PSP)` block of `src/raylib.h`, or opt-in headers
  installed into the toolchain include directory. New API uses the existing `PSP_*` / `rlpsp*` names.
- **Ring 2 — host tool:** cookers and CLIs under `tools/`; never linked into `libraylib.a`. The device gets
  only a small loader that validates and installs cooked bytes.
- **Ring 3 — probes/samples:** `psp-tests/` gates and examples.

A Ring 1 feature must leave standard raylib loaders (`LoadTexture`, `LoadModel`, `LoadSound`, `LoadFontEx`)
working unchanged; an app can opt into cooked assets explicitly with the `PSP_*` loaders or, for P15-S2
and later, through the `PSP_COOKED_ASSETS` sibling convention (`<path>.pspa`, default off).

## Cooker layout

```text
tools/psp-asset/
  psp-cook                 # executable launcher
  psp_asset/
    cli.py                 # cook <dir> | texture | mesh | audio | font | inspect | verify
    formats/container.py   # PSPA1 header/payload constants and validation
    cookers/texture.py     # PNG -> swizzled/CLUT cooked texture
    cookers/mesh.py        # OBJ -> deduplicated indexed cooked mesh
    cookers/audio.py       # P15-S3: PCM s16 LE 44.1 kHz, 64-frame aligned
    cookers/font.py        # P15-S3: TTF/OTF -> glyph table + nested atlas
    cookers/tilemap.py     # P15-S4
  tests/                   # golden hashes, negative cases, round-trip decode
docs/psp/specs/psp-cooked-assets.md
src/platforms/rlpsp_asset.h/.c
psp-tests/cooked_asset_probe/
```

Formats and behaviour are in the [PSPA1 spec](../../specs/psp-cooked-assets.md). The legacy
`tools/psp-texcook.py` and `PSPTCK1` blob remain supported and byte-identical.

## Sprints

| sprint | scope | state |
|---|---|---|
| [P15-S1 — Cooker foundation, textures and meshes](../../sprints/137-phase15-asset-cooker-foundation.md) | extension layout, PSPA1 v1 spec, texture + mesh cookers, runtime loaders, driver cooked-texture path, host golden tests, device gates | implemented (closed 2026-12-24) |
| [P15-S2 — Transparent cooked asset resolution](../../sprints/138-phase15-transparent-asset-resolution.md) | sibling convention `<path>.pspa`, recursive/incremental `psp-cook` with rules, PSP hooks in `LoadTexture`/`LoadModel`, `PSP_COOKED_ASSETS`, probe and gates | implemented (default `PSP_COOKED_ASSETS=0`) |
| [P15-S3 — Audio and font cookers](../../sprints/139-phase15-audio-font-cookers.md) | PSPA1 kinds 3 (PCM s16 LE 44.1 kHz) and 5 (bitmap font + nested atlas), `LoadWave`/`LoadSound` and `LoadFontEx` hooks, probes and gates | implemented (closed 2026-12-24) |
| [P15-S4 — Cooked tilemaps, model materials and glTF](../../sprints/142-phase15-materials-and-glTF.md) | PSPA1 `kind=4` tilemap payload, v2 `kind=6` multi-material model + glTF/GLB static cooker, material descriptors/embedded textures, runtime loaders/probes/gates | implemented (closed 2026-12-24) |
| [P15-S5 — 152 — PSP cooked-only build profile and load budget](../../sprints/152-phase15-cooked-only-profile.md) | **closed 2026-12-24** — `PSP_COOKED_ONLY` full + 2D trim (text −54.7 %/−81.0 %, `basic_shapes` PRX −45.6 %/−53.0 %), lazy default font (font zone 5,723→0 µs, heap −98 KB), single-open cooked read, profile probe PASS both lanes, exact gates; Lane A 32 MB PASS | closed |

## Non-goals

- Importing `libpspforge` or its runtime engine (VRAM partitions, display lists, scenes, physics, audio thread).
- Making `.pspa` assets mandatory or changing the default `LoadTexture`/`LoadModel` path.
- Moving PNG/OBJ/glTF decoding onto the PSP.
- Fixed VRAM addresses: cooked textures use the existing pspgu block allocator and residency.

## Source reference (read-only, outside this repo)

`/home/psp/ref/psp-forge` — MIT, Copyright (c) 2026 hauntlight / PSP-Forge Contributors. The cookers
(`cli/cookers/{texture,mesh,audio,font,tilemap,gltf}.py`) and `docs/ASSET_PIPELINE.md` are the behavioural
reference. If code is copied rather than reimplemented, the MIT notice is retained in `tools/psp-asset/`.
The micro-engine under `runtime/` is not used.

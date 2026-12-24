# Sprint 152 (P15-S5) — PSP cooked-only build profile and load budget

| | |
|---|---|
| Roadmap phase | [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) |
| Sprint | P15-S5 |
| Branch / base commit | `master` @ `2c7bb7a43` (after 148/149 close; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; defaults `RLPSP_NATIVE=1`, `PSP_BATCH=1`, `PSP_BATCH_SOLID_RECT=1`, `PSP_CULL=1`, `PSP_LIGHT2D_PINNED_COMPOSITE=1`, `PSP_2D_DIRECT=0`, `PSP_STATE_CACHE=0`, `PSP_AUDIO_BACKEND=meaudio`, `PSP_LOAD_IO=1`, `PSP_COOKED_ASSETS=0` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | library rebuild per profile; record `libraylib.a` sha256 per lane (`src/libraylib.a` current Lane B default `8952505c…`, Lane A `a92ad424…`) |
| Tasks | 0/6 done |
| Status | **Ready for implementation** — readiness review 2026-12-24; P15-S1..S4 closed; driver `b64`, probes/fixtures/config matrix pinned |

## 0. Handover

**Situation.** P15-S1..S4 (Sprints 137–139, 142) are implemented and closed:
the host PSPA1 cooker and runtime cooked loaders exist for textures, meshes,
audio, fonts, tilemaps and models, and the transparent sibling hooks are
behind `PSP_COOKED_ASSETS=0` by default. The default PSP library still
compiles and links the full desktop-style decode surface (`stb_image`
PNG/GIF/QOI/DDS, TTF/FNT, OBJ/IQM/GLTF/VOX/M3D, image/mesh generation) and
all modules. Loads decode PNG and swizzle at runtime; `load_path`/
`texture_stress` show ~16 ms per PNG load path and large PRX/BSS. This sprint
adds a documented PSP **cooked-only** build profile (`PSP_COOKED_ONLY`) that
trims modules/decoders, makes the PSPA1 loaders the productive path, and
measures PRX/BSS/boot/load/memory budgets on both lanes.

**Read before acting**, in this order:

1. [Phase 15](../phases/15-asset-pipeline/index.md) and
   [PSPA1 spec](../specs/psp-cooked-assets.md) — extension rings, cooker
   layout, container kinds/rules, non-goals.
2. P15-S1..S4 ([137](137-phase15-asset-cooker-foundation.md),
   [138](138-phase15-transparent-asset-resolution.md),
   [139](139-phase15-audio-font-cookers.md),
   [142](142-phase15-materials-and-glTF.md)) — all closed 2026-12-24:
   runtime loader names, ownership, sibling hooks and `PSP_COOKED_ASSETS`
   rules are implemented; use their recorded probe baselines.
3. [Sprint 130 §8](130-phase10-whole-library-hotpaths.md) and
   [Sprint 131](131-phase10-profiling-followups.md) — text/texture/load
   profiles, exact copy findings, `load_path`/`texture_stress` baselines
   (`font_atlas` probe does not exist; use `cooked_media_probe` for cooked
   font/audio and `load_path` for raw font/PNG load).
4. `src/config.h` (`SUPPORT_MODULE_*`, `SUPPORT_FILEFORMAT_*`,
   `SUPPORT_IMAGE_GENERATION`, `SUPPORT_MESH_GENERATION`,
   `SUPPORT_GPU_SKINNING`), `src/Makefile` (`PSP_CONFIG_FLAGS`,
   `RAYLIB_MODULE_MODELS`/`RAYLIB_MODULE_AUDIO`, `PSP_COOKED_ASSETS`),
   `src/rcore.c` (`LoadFileData`/`PSP_LOAD_IO`/`pspLoadFileDataIo`),
   `src/rtextures.c` (`LoadTexture*`/`LoadImage*`), `src/rmodels.c`,
   `src/rtext.c` (font loading), `src/raudio.c` (`LoadWave`/`LoadSound`),
   `src/platforms/rlpsp_asset.{c,h}` (P15 runtime),
   `docs/psp/specs/psp-cooked-assets.md`, `docs/psp/recipes/cooked-assets.md`,
   `docs/psp/memory-map.md` §7/§8/§11/§15, `docs/psp/environment.md`.

**Readiness audit (2026-12-24).** Keep these facts pinned while editing:

- **Prerequisites closed.** 137/138/139/142 closed; host tests `33 OK`
  (`python3 -m unittest discover -s tools/psp-asset/tests`), driver `b64`
  (`4903f2d0…`) on both lanes, lanes free. Recorded gates include
  `basic_shapes 16e3726d…`, `batch_check b69830b8…`, `cooked_probe c4228525`,
  `psp_showcase c548ce27/2e7b0b17/ba894810`, `scene_3d abeb5e81…`, storm
  `0f1cf925…`, tilemap `571d11c5`, model `46d39a33`, media `4adc3220…`.
- **No profile switch yet.** `PSP_COOKED_ONLY` appears only in docs (152/155);
  add it default-off in `src/Makefile`. `PSP_CONFIG_FLAGS` already appends
  arbitrary `-D` flags to `CUSTOM_CFLAGS`; all `config.h` flags are
  `#ifndef`-guarded, so individual `-DSUPPORT_FILEFORMAT_*=0` overrides work
  without `EXTERNAL_CONFIG_FLAGS` (avoid the latter unless defining every
  required flag, including `SUPPORT_TRACELOG`).
- **Current default format matrix** (`src/config.h`, PSP defaults):
  enabled = PNG, BMP, GIF, QOI, DDS; TTF, FNT; OBJ, MTL, IQM, GLTF, VOX, M3D;
  WAV, OGG, MP3, QOA, XM, MOD; `SUPPORT_IMAGE_EXPORT/GENERATION`,
  `SUPPORT_MESH_GENERATION`, `SUPPORT_GPU_SKINNING` = 1. Disabled by default =
  TGA, JPG, PEP, PSD, HDR, PIC, PNM, KTX, PMK, ASTC, PVR, BDF, FLAC.
- **Module dependencies.** `SUPPORT_MODULE_RTEXT` requires
  `SUPPORT_MODULE_RTEXTURES`; `rcore.c` has conditional references to
  rshapes/rtextures/rtext/rmodels/raudio; `rtext` keeps `LoadFontDefault` and
  depends on the default font path. `SUPPORT_MODULE_*` controls module bodies
  and rcore references, while Makefile `RAYLIB_MODULE_MODELS`/`AUDIO` remove
  whole objects (and audio removes meaudio link); keep both flags aligned.
  `RAYLIB_MODULE_AUDIO=FALSE` / `SUPPORT_MODULE_RAUDIO=0` is incompatible with
  the audio tasks in T2 unless the profile explicitly excludes them.
- **Loader contract.** Transparent hooks exist only in `LoadTexture`,
  `LoadModel` (`.obj`→kind 2, `.gltf/.glb`→kind 6), `LoadWave`/`LoadSound`
  and `LoadFontEx` under `PSP_COOKED_ASSETS=1`; `LoadMusicStream` is unchanged.
  Tilemap (`PSP_LoadCookedTileMap`/`PSP_DrawCookedTileMap`/`PSP_UnloadCookedTileMap`)
  and model (`PSP_LoadCookedModel`/`PSP_UnloadCookedModel`) are explicit APIs
  in `raylib.h`. Cooked font siblings are used only when requested size equals
  baked `baseSize` and requested codepoints are covered; otherwise the
  standard TTF path runs (in a TTF-disabled profile a mismatch returns zero,
  so profile probes must use matching size/charset). Cooked textures are
  POT-padded (NPOT sources can differ from raw uploads; using matching POT
  fixtures avoids false parities). Cooked model ownership is explicit:
  unload with `PSP_UnloadCookedModel`; mesh v1 `PSP_LoadCookedMesh` returns a
  `Mesh` and is unloaded with `PSP_UnloadCookedMesh`.
- **Probe/fixture paths.** `load_path` needs `$HOSTFS/loadpath/logo.png` and
  `pixantiqua.ttf`; `cooked_probe` needs legacy `cook7.psptck`; the five
  `cooked_*` probes have a `fixtures` target with `STAGE=$(HOSTFS)` and
  `PSP_COOK=../../tools/psp-asset/psp-cook` (defaults are relative to each
  probe directory, so `make -C psp-tests/<probe> fixtures` works). Do not use
  `modinfo` for PSP binary sizes; use `$PSPDEV/bin/psp-size`/`psp-nm` and the
  probe/partition-free logs.

**First action.** Run T0 on Lane B at `2c7bb7a43` with driver `b64`: build the
current default library, record sha256, `.text/.data/.bss`, per-object sizes
and decoder contributions; stage probe fixtures; run `load_path`,
`texture_stress`, `basic_shapes`, `batch_check`, `psp_2d_showcase`, and the
cooked probes (`cooked_probe`, `cooked_asset_probe`, `cooked_loader_probe`,
`cooked_media_probe`, `cooked_tilemap_probe`, `cooked_model_probe`), plus
boot/probe measurements; record PRX size via `psp-size`/module segments and
partition/RAM-free logs and Lane A 32 MB free; archive the baseline before
editing config/Makefile.

**Hard rules.**

- **Standard profile unchanged.** Existing default builds, public raylib
  loaders and every current gate stay byte-identical and available. The
  cooked-only profile is explicit/default-off (`PSP_COOKED_ONLY=1`); switching
  it on must be an adoption decision with measured evidence. Keep
  `PSP_COOKED_ASSETS=0` in the standard build; the profile may set its own
  loader defaults once measured.
- **No runtime decoders in the profile.** Cooked-only must load `.pspa`
  through the validated PSPA1 loaders with pre-swizzled/CLUT texels installed
  directly; invalid/missing files return zero + one warning, no partial
  allocation, no fallback to stb_image/TTF/OBJ parsing.
- **Validation/ownership.** Use the PSPA1 validation order and ownership
  rules from the spec/P15 sprints (app-owned textures, model mesh ownership,
  free partials on failure); preserve block allocator/VRAM accounting;
  `PSP_COOKED_ASSETS` auto-resolution stays opt-in or documented per P15-S2.
- **Memory discipline.** Do not grow BSS or heap; measure every profile on
  Lane A 32 MB (`RAM free 782,336` baseline or better) and Lane B; no
  per-frame allocation; font/heap defaults stay compatible.
- **Driver b64 fixed.** Use existing driver entries (`b64` `4903f2d0…`); no
  `tools/pspgu/` edits.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A 32 MB
  check; evidence `/home/psp/evidence/p15s5/`; leave `examples/plants/`
  untouched.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 content 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p15s5_build.log 2>&1
sha256sum src/libraylib.a
"$PSPDEV/bin/psp-size" src/libraylib.a 2>/dev/null | tail -20   # or per-object psp-nm
python3 -m unittest discover -s tools/psp-asset/tests
# stage cooked probe fixtures (STAGE defaults to HOSTFS in each probe Makefile):
for p in cooked_asset_probe cooked_loader_probe cooked_media_probe cooked_tilemap_probe cooked_model_probe; do
    make -C "psp-tests/$p" fixtures STAGE="$HOSTFS"
done
# current load/boot and cooked probes:
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1
make -C psp-tests/profile/texture_stress clean && make -C psp-tests/profile/texture_stress NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1
make -C psp-tests/samples/psp/psp_2d_showcase clean
make -C psp-tests/samples/psp/psp_2d_showcase NATIVE=1 FRAMES=300 VSYNC=1
make -C psp-tests/cooked_probe clean && make -C psp-tests/cooked_probe NATIVE=1
make -C psp-tests/cooked_asset_probe clean && make -C psp-tests/cooked_asset_probe NATIVE=1
make -C psp-tests/cooked_loader_probe clean && make -C psp-tests/cooked_loader_probe NATIVE=1 PSP_COOKED_ASSETS=1
make -C psp-tests/cooked_media_probe clean && make -C psp-tests/cooked_media_probe NATIVE=1 PSP_COOKED_ASSETS=1
make -C psp-tests/cooked_tilemap_probe clean && make -C psp-tests/cooked_tilemap_probe NATIVE=1
make -C psp-tests/cooked_model_probe clean && make -C psp-tests/cooked_model_probe NATIVE=1 PSP_COOKED_ASSETS=1
# profile build once implemented (define PSP_COOKED_ONLY and any probe-side defines):
#   (cd src && make clean && make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1 -j8)
#   make -C psp-tests/cooked_asset_probe NATIVE=1 PSP_COOKED_ONLY=1
./tools/psp-lane.sh --lane b lock --purpose "P15-S5 cooked-only profile"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b64 `4903f2d0…`), P15-S1..S4's
cookers/loaders beyond the agreed profile hooks, `src/rtext.c` text-path
internals (P7-S12 / 150), lighting (P7-S13 / 151), audio adapter internals
(P9-S11 / 154), 3D culling, public API behaviour, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Add a documented `PSP_COOKED_ONLY` build profile that compiles out unused
modules/decoders, routes texture/mesh/audio/font/tilemap/model loads through
the PSPA1 cooked loaders with direct pre-swizzled VRAM install, and reduces
PRX/`.text`/BSS, boot time and load time on the PSP. Standard builds and
gates remain unchanged; the profile must be measured on both lanes and
adopted only on evidence.

## 2. Why now

All four Phase 15 sprints are already written and the PSPA1 format is
specified; without a trimmed build profile the loaders reduce decode work
but the binary still carries the full desktop decode surface and startup
path. This sprint turns the asset pipeline into a shippable PSP profile and
sets the memory/load budget that the allocator (P11-S16) and audio (P9-S11)
work will build on.

## 3. Scope

**In:** `src/config.h` (PSP-guarded profile defaults or overrides),
`src/Makefile` (`PSP_COOKED_ONLY` and any profile switches/defines),
`src/platforms/rlpsp_asset.*` integration (P15 runtime, P15-S1..S4),
minimal PSP-guarded hooks in `src/rtextures.c`/`src/rcore.c`/`src/rmodels.c`/
`src/rtext.c`/`src/raudio.c`, `src/raylib.h` PSP extension block if needed,
`tools/psp-asset` only if the profile needs bundle/manifest support already
in P15 scope (host tool), probes/tests (`load_path`, `cooked_*`, new
profile probe), docs/results.

**Out:** changing the PSPA1 format/spec or implementing P15-S1..S4 cookers
from scratch (use those sprints), desktop/build-system profiles, driver
changes, audio adapter internals (154), allocator/arena internals (153),
text/lighting internals, 3D culling, public API changes, `examples/plants/`.

## 4. Preconditions

- [x] P15-S1..S4 implemented and their probes/gates recorded (137/138/139/142
      closed 2026-12-24; host tests 33 OK, driver `b64`).
- [ ] Lane A/B free; driver `b64` (`4903f2d0…`) verified; baseline
      `libraylib.a` sha256, PRX/segment/BSS sizes, boot/load tables and gate
      captures archived (T0).
- [x] Current config/module/format matrix and dependency order documented
      (see Readiness audit above; rtext→rtextures, module guards, audio/media
      formats).
- [ ] `load_path`, `texture_stress`, `basic_shapes`, `batch_check` build/run
      on Lane B; Lane A 32 MB partition free recorded (T0; Lane B fixture
      roots and `cook7.psptck` are present).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline sizes, load and boot.** Build current default library; record sha256, `.text/.data/.bss`, per-object/decoder size contributions; stage fixtures and run `load_path`, `texture_stress`, `basic_shapes`, `batch_check`, `psp_2d_showcase`, and the cooked probes (`cooked_probe`, `cooked_asset_probe`, `cooked_loader_probe`, `cooked_media_probe`, `cooked_tilemap_probe`, `cooked_model_probe`); record PRX size via `psp-size`/module segments, partition/RAM-free logs, boot zones, load times and gate captures. | `todo` | baseline tables/captures archived; attribution of biggest decoder/object sizes | `/home/psp/evidence/p15s5/t0-*` |
| T1 | **`PSP_COOKED_ONLY` build profile.** Add a documented default-off Makefile/config profile (using `PSP_CONFIG_FLAGS` and Makefile module flags) that disables unused format decoders (PNG/BMP/GIF/QOI/DDS/TTF/FNT/OBJ/IQM/GLTF/VOX/M3D as applicable), procedural image/mesh generation and unused modules for a 2D/PSP profile; keep `SUPPORT_MODULE_*` and `RAYLIB_MODULE_MODELS/AUDIO` consistent; respect module dependencies and keep the standard build byte-identical. Record the profile option matrix and compile it. | `todo` | standard default gates unchanged; profile builds clean; PRX/`.text`/BSS reduction recorded; controls build with same source | build logs, `psp-size` |
| T2 | **Cooked loader integration in the profile.** Under the profile make PSPA1 loaders the path for textures/meshes/audio/fonts/tilemaps/models (P15-S1..S4 APIs and sibling hooks), with direct pre-swizzled/CLUT VRAM install and no runtime PNG/TTF/OBJ parse; invalid/missing assets return zero + one warning with no partial alloc; keep standard loaders in the standard build; respect the explicit tilemap/model APIs and cooked-font size/charset rule; measure cooked vs runtime load/RAM/VRAM. | `todo` | cooked asset probes pass; source-absent cooked load works; invalid rejected; load time/RAM/VRAM tables; no decoder code pulled in profile | probe logs |
| T3 | **Startup and file-load path.** Remove/skip unused default-font/loader initialization and desktop-only startup work under the profile; load cooked assets from a bundle/manifest or minimal open sequence using `PSP_LOAD_IO`; measure boot/first-frame and level load; ensure `SaveFileData`/file callbacks still work if the app uses them. | `todo` | boot/first-frame/level-load times reduced vs T0 with hashes/pixels same; file-open count down (if bundle) or measured; no new stall | timings/logs |
| T4 | **Memory, Lane A and 32 MB budget.** Measure PRX segments, BSS, heap peak, VRAM and partition free for standard vs profile on Lane A and Lane B; record `RLPSP2D_MAX_SPRITES`/audio-heap effects and per-app override guidance; ensure Lane A 32 MB boot/load free ≥ baseline and no leaks. | `todo` | size/memory tables filled; Lane A PASS; no leak/regression; overrides documented | evidence |
| T5 | **Gates, docs and close.** Run standard-build full gates (must stay 0 diff) and profile-build probes/gates (load/cooked/showcase pixel parity, `basic_shapes`/`batch_check` if profile supports them), archive evidence, update Phase 15 page, `memory-map.md` §7/§8/§11/§15, `environment.md`, specs/recipes if profile rules change; `mkdocs build --strict`; unlock lanes; leave unrelated files untouched. | `todo` | standard gates 0 diff; profile gates pass; docs strict; defaults/adoption recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-24 — readiness review: base `2c7bb7a43`, driver `b64` (`4903f2d0…`), P15-S1..S4 closed (137/138/139/142), host asset tests 33 OK; `PSP_COOKED_ONLY` still absent (add default-off), `PSP_CONFIG_FLAGS` individually overrides `config.h` `#ifndef` flags; default format/module matrix and module-flag alignment pinned; transparent hook set (`LoadTexture`/`LoadModel`/`LoadWave` and `LoadSound`, and `LoadFontEx`) and explicit tilemap/model APIs, cooked-font size/coverage fallback, POT texture caveat and model/mesh ownership noted; `font_atlas` probe absent (use `cooked_media_probe`/`load_path`), fixture targets and `cook7.psptck`/`loadpath` prerequisites documented, `modinfo` replaced by `psp-size`/probe RAM-free; commands refreshed (fixture staging, all cooked probes, header/build checks).

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| standard gates | all existing default captures/hashes identical | — | — |
| profile parity | cooked/profiled samples pixel-identical to standard for the same assets | — | — |
| binary/memory | PRX/`.text`/BSS reduced vs T0; Lane A 32 MB free baseline or better; no heap growth | — | — |
| load/boot | boot/first-frame/level load reduced or documented; no runtime PNG/TTF/OBJ decode | — | — |
| layout | `.text`/anchor record for standard and profile; switches documented | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | load_path, texture_stress, showcase | load ms, PRX/BSS, captures | | standard |
| change | | profile build | load ms, PRX/BSS, captures | | cooked-only |
| control again | | load_path, texture_stress, showcase | load ms, PRX/BSS, captures | | standard |

## 8. Exit criteria

- [ ] `PSP_COOKED_ONLY` profile builds, trims modules/decoders, loads
      PSPA1 assets without runtime decode, and is documented with its option
      matrix.
- [ ] PRX/`.text`/BSS/boot/load/memory improvements are measured on both
      lanes; standard build and gates remain byte-identical.
- [ ] Invalid/missing/ownership cases are handled per the PSPA1 contract;
      cooked probes pass; Lane A 32 MB boots with baseline-or-better free
      memory.
- [ ] Docs strict, evidence archived, lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Allocator/arena and direct I/O work is P11-S16 (Sprint 153).
- Audio voice/cooked audio integration is P9-S11 (Sprint 154).
- Cooker/fixture gaps go to P15-S1..S4; any new format kind needs a spec
  update before code.

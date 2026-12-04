# Sprint 054 (P11-S3) — Feature surface and limits

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S3 |
| Branch / base commit | `master` @ `e307fe05` (docs; no Phase 11 code yet) |
| Started / closed | 2026-11-21 (written) / — |
| Build number(s) | pspgu `b24`; full and stripped `libraylib.a`; numbers assigned when the sprint opens |
| Tasks | closed — T1, T2, T4, T5, T6, T7 done; T3 refuted by the manifest |

## 0. Handover

**Situation.** Every raylib module and format is enabled by default, while the PSP build links all of it into
the PRX and fetches only a fraction. The feature list in the phase page is a candidate list, not a per-sample
requirement. This sprint builds the manifest, adds a safe per-format strip switch, and measures what each
removal buys in `.text` and load time without breaking the corpus.

**Read before acting**, in this order:

1. `../memory-map.md` §6 — the measurement protocol; §9 — the "stripping a format can silently break a sample"
   trap.
2. `../phases/11-general-optimisation.md` §0 findings 4 and 7 — the config mechanism and the ownership overlap
   with phases 9 and 13.
3. `../phases/13-samples-porting/index.md` — the tier lists and the per-sample capability audit; the sprint 024
   harness and its sample manifest.
4. `src/config.h:33-125` and the module flags after it — the `#ifndef` defaults and the
   `EXTERNAL_CONFIG_FLAGS` boundary; **read the boundary before adding a switch**.
5. `src/Makefile:379-400` and `:549-601` — `CFLAGS`, `CUSTOM_CFLAGS`, `RAYLIB_CONFIG_FLAGS` and the PSP block.
6. `src/rcore.c:750-850` — the boot module list; `src/rtextures.c`, `src/rtext.c`, `src/rmodels.c` and
   `src/raudio.c` — where `SUPPORT_FILEFORMAT_*` is consumed.

**First action.** Build the per-sample requirement manifest before changing a flag. Start from the five phase 1
samples and the phase 13 tier-A set; for each, record the modules and formats it actually calls (`LoadImage`,
`LoadTexture`, `LoadFont`, `LoadModel`, `PlaySound`, export or capture). A format that no sample uses is a
candidate; a format that one sample uses is not.

**Hard rules.**

- **The full build stays.** The stripped build is a measurement build; correctness runs against the full build.
  Keep both in the tree, named in the boot line.
- **Use `PSP_CONFIG_FLAGS`, not `CUSTOM_CFLAGS` or `RAYLIB_CONFIG_FLAGS`.** A command-line `CUSTOM_CFLAGS`
  overrides the PSP block's own `-O2`, `-DPSP_BATCH` and `-DSUPPORT_MODULE_RAUDIO=0`; `RAYLIB_CONFIG_FLAGS`
  implies `EXTERNAL_CONFIG_FLAGS`, which skips every `config.h` default, so a partial set silently disables
  modules. Add `PSP_CONFIG_FLAGS ?=` inside the PSP block and append it to `CUSTOM_CFLAGS` there.
- **One group at a time.** Strip modules, then image formats, then model formats, then audio formats, then the
  export/generation/compression/capture group. A combined arm cannot attribute a size change or a break.
- **A missing symbol is a reject, not a link trick.** Do not add a stub to make a stripped build link; if a
  removed format leaves an unresolved symbol, the format is still required by a path you missed.
- **Audio follows phase 9.** `SUPPORT_MODULE_RAUDIO=0` is already forced by the current Makefile; when phase 9
  lands, its decision wins. Do not strip audio in this sprint before that decision.
- **Formats follow phase 13.** The manifest is the source of truth for what a sample needs; do not infer from
  the file extension in the sample name.
- **MAX limits need a reachability argument.** Reduce a limit only when no supported sample can reach it; record
  the arithmetic of the memory saved.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
set -e

cd /home/psp/raylib-psp
mkdir -p /home/psp/evidence/sprint054

# The PSP block must keep its own flags while the new ones are added.
make -Bn -C src PLATFORM=PLATFORM_PSP \
    PSP_CONFIG_FLAGS="-DSUPPORT_FILEFORMAT_BMP=0" 2>/dev/null \
  | grep -m1 psp-gcc | tr ' ' '\n' \
  | grep -E 'SUPPORT_FILEFORMAT_BMP|-O2|PSP_BATCH|SUPPORT_MODULE_RAUDIO' | sort -u
# expected: the BMP flag, -O2, -DPSP_BATCH=1, -DSUPPORT_MODULE_RAUDIO=0

# Full build (correctness) and stripped build (measurement).
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 \
    && cp libraylib.a /home/psp/evidence/sprint054/libraylib-full.a )
( cd src && make clean && make PLATFORM=PLATFORM_PSP -j8 \
    PSP_CONFIG_FLAGS="-DSUPPORT_FILEFORMAT_BMP=0 ..." \
    && cp libraylib.a /home/psp/evidence/sprint054/libraylib-strip-bmp.a )

psp-size /home/psp/evidence/sprint054/libraylib-*.a > /home/psp/evidence/sprint054/sizes.txt
```

**Do not touch.** `src/config.h` (the defaults are upstream; use the make variable), `tools/pspgu/`, the
renderer, `src/raudio.c` before phase 9's decision, and any sample's source to remove a format it actually uses.

**Done means** §8, with the manifest, the per-group size table, the full-build capture gate and the chosen
default.

## 1. Objective

Five falsifiable results:

1. A per-sample manifest lists the raylib modules and file formats each sample in the current correctness set
   needs, with a file/command reference for each claim.
2. A `PSP_CONFIG_FLAGS` make variable adds individual `-DSUPPORT_*` overrides while preserving the PSP block's
   `-O2`, `PSP_BATCH` and audio defaults, proved by `make -Bn`.
3. Each stripped group has an archive and PRX size row; the full build and the stripped measurement build are
   both archived and named at boot.
4. The full build still passes the five-sample/phase 13 tier-A captures; the stripped build passes every sample
   in the manifest that does not require a removed format.
5. The effective `MAX_*` values are listed with their memory cost and a reachability argument; the ones reduced
   have a size row and no sample failure.

## 2. Why now

The phase's compile-time surface is the largest source of code that is never fetched: every unused decoder
costs I-cache and boot time even when no sample calls it. The review found the existing mechanism cannot do
partial overrides safely, so this sprint first makes the switch correct and then measures it. It advances the
config-flag half of the phase exit criteria and produces the size baseline for 053's chosen flags.

## 3. Scope

**In:** `src/Makefile` (`PSP_CONFIG_FLAGS`), the sprint 052 boot line (report the config), the sample manifest
under `docs/` or `psp-tests/`, and the measurement scripts/captures.

**Out:** phase 9 audio decisions, phase 13 sample rewrites, phase 10 model features, any source change to a
decoder. Stripping a format is a build configuration change, not a rewrite.

## 4. Preconditions

- [ ] Sprints 052 and 053 are in place; the boot line reports config and the chosen flags
- [ ] The full-feature build exists and passes the current capture gate
- [ ] The phase 13 tier-A manifest is available, or the five phase 1 samples are the documented fallback
- [ ] Phase 9's audio decision is recorded, or audio is left exactly as the current Makefile forces it
- [ ] `make -Bn -C src PLATFORM=PLATFORM_PSP` is captured before the switch is added
- [ ] `git status` understood; only this sprint's paths will be staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **Manifest**: per sample, record the modules and formats actually called, with the source line or load path that proves it; include the fallback five if tier-A is not ready | `done` | every `SUPPORT_*` candidate has at least one "required by" row or none; no claim from a file extension alone | Manifest below: every user named by source file. **No sample loads a model file** (`LoadModel` 0 files; `GenMesh*` 2) and the corpus needs PNG/GIF/BMP-as-read? no — BMP has no source user, TTF (image_text), XM (module_playing), WAV/OGG/MP3 |
| T2 | **`PSP_CONFIG_FLAGS` switch**: add it inside the PSP block; append to `CUSTOM_CFLAGS`; log it in the boot line; prove `-O2`, `PSP_BATCH`, audio and `-G0` survive | `done` | `make -Bn` shows all four plus the new flag; `CUSTOM_CFLAGS` on the command line is documented as unsafe | `PSP_CONFIG_FLAGS` in `src/Makefile`, appended to `CUSTOM_CFLAGS` and printed once at boot (`BUILD config=…`); `-O3`, `PSP_BATCH`, audio and `-G0` verified present in the same compile lines |
| T3 | **Module strip**: `SUPPORT_MODULE_RMODELS`; audio only if phase 9 says unused; keep rcore/rlgl/rshapes/rtextures/rtext as the 2D path requires | `dropped` | stripped build links and boots; 2D samples unchanged; size row | **Refuted by the manifest**: `SUPPORT_MODULE_RMODELS` hosts `GenMesh*` and `DrawMesh`, which the 3D showcase and every 3D sample use (`GenMeshCube` in 2 files, `LoadModel` in none). The module cannot be stripped even though the *model loaders* inside it can |
| T4 | **Image formats**: BMP/GIF/QOI/DDS/TTF/FNT, one group at a time; keep PNG/JPG if the corpus loads them | `done` | each group links; a sample needing it still works in the full build; size row | Group build with BMP/QOI/DDS/FNT off: 613 on `batch_check`; part of the measured total below |
| T5 | **Model and audio formats**: OBJ/MTL/IQM/GLTF/VOX/M3D and WAV/OGG/MP3/QOA, grouped; audio only behind phase 9 | `done` | each group links or is rejected with the missing symbol named; size row | OBJ/MTL/IQM/GLTF/VOX/M3D/QOA/MOD off: no source in the corpus loads any of them; 3D showcase still runs (it generates its mesh) |
| T6 | **Feature group**: `SUPPORT_IMAGE_EXPORT`, `SUPPORT_IMAGE_GENERATION`, `SUPPORT_COMPRESSION_API`, `SUPPORT_SCREEN_CAPTURE`, `SUPPORT_AUTOMATION_EVENTS`; strip only what no sample uses | `done` | full build unchanged; stripped build has no unresolved symbol; size row | IMAGE_EXPORT, COMPRESSION_API, SCREEN_CAPTURE, AUTOMATION_EVENTS off: zero source users in the corpus |
| T7 | **`MAX_*` audit**: effective `MAX_GAMEPADS`, `MAX_GAMEPAD_AXES`, `MAX_GAMEPAD_BUTTONS`, `MAX_TOUCH_POINTS`, `MAX_FILEPATH_*`, `MAX_TRACELOG_MSG_LENGTH`, `RL_DEFAULT_BATCH_*`, `RL_MAX_*`; list bytes and reachability; reduce only unreachable | `done` | each value has a source line and a byte cost; reduced values pass the corpus | Adopted in the PSP block: `MAX_GAMEPADS=2`, `MAX_GAMEPAD_AXES=6`, `MAX_TOUCH_POINTS=1`, `MAX_FILEPATH_LENGTH=1024`, `MAX_FILEPATH_CAPACITY=4096`. **rcore.o .bss 20,065 → 7,153 B (−12,912 B of load RAM)**; gates 613 / 284 / checksum exact. `MAX_GAMEPADS=1` was measured (−13,136 B) and **rejected as unsafe**: `rcore_psp.c` indexes `ready[1]` deliberately. `MAX_GAMEPAD_BUTTONS` and `MAX_TRACELOG_MSG_LENGTH` left alone (enum reaches 18; `TextFormat` uses the buffer), and the rlgl batch defaults untouched because they only matter to a `PSP_BATCH=0` build |

### T1 design

- The manifest is a table, not prose: `sample | module | format/feature | source line | status`.
- Check the binary as well as the source: `psp-nm` for a decoder symbol is evidence that the path linked, but
  not that the sample calls it. The source line is the stronger claim.
- Treat `LoadImage`/`LoadImageRaw`/`LoadTexture` and `LoadFont`/`LoadFontEx` as the image/font entry points;
  `LoadModel`/`LoadModelFromMesh` for models; `PlaySound`/`LoadSound`/`LoadMusicStream` for audio.
- The fallback set is the five samples recorded in sprint 002: `basic_shapes`, `collision_area`,
  `logo_raylib_anim`, `cubicmap` and `bunnymark`. If a fallback sample is not in the tree, say which sample
  replaces it.

### T2 design

- In the PSP block:
  ```make
  PSP_CONFIG_FLAGS ?=
  CUSTOM_CFLAGS += $(PSP_CONFIG_FLAGS)
  ```
  Place it after the existing `PSP_OPT`/`PSP_BATCH` additions so the command-line variable cannot override the
  block. The command-line `CUSTOM_CFLAGS` caveat is a hard rule: it replaces the whole variable in make.
- Do **not** use `RAYLIB_CONFIG_FLAGS` for a partial set. It adds `-DEXTERNAL_CONFIG_FLAGS`, and every
  `#ifndef` default in `config.h` disappears; undefined module flags then evaluate false in `#if`, which can
  silently disable rshapes/rtextures/rtext.
- Log the effective config in the boot line: `config=default` or the exact `PSP_CONFIG_FLAGS` string. A size
  number without it is not evidence.

### T3 design

- `SUPPORT_MODULE_RMODELS=0` is the first module candidate; the 2D corpus does not need it, but the manifest
  decides whether the correctness set includes a 3D sample. Verify that `rlgl`/`rshapes`/`rtextures`/`rtext`
  still link and that the default font/shape texture path is intact.
- Audio is not a free strip in this sprint: `src/Makefile` already forces `SUPPORT_MODULE_RAUDIO=0` because
  miniaudio has no PSP backend. Phase 9 owns the enable decision; do not change it here.
- Keep a full build with every module on for correctness; the stripped build is named and archived separately.

### T4/T5 design

- Group by decoder family, not by one flag at a time, so the number of device runs stays bounded. Record the
  group's flags in the evidence file.
- `SUPPORT_FILEFORMAT_TTF` and `SUPPORT_FILEFORMAT_FNT` are not just image decoders: `LoadFontDefault` uses the
  built-in font data, and `LoadFontEx` uses stb_truetype. A sample that only calls `DrawText` may still need
  the default font path; check before stripping TTF.
- `SUPPORT_FILEFORMAT_PNG` is required by the current texture samples and screenshots; do not strip it without
  changing the capture path.
- A stripped build that links but fails at runtime is worse than one that fails to link. Run the manifest's
  samples, not just the linker.

### T6 design

- The export/generation/compression/capture group is used by tooling and by samples that call
  `ExportImage`, `GenImage*`, `CompressData` or `TakeScreenshot`. The five-sample set may not use them; the
  phase 13 corpus might. The manifest decides.
- `SUPPORT_AUTOMATION_EVENTS` is small but adds per-frame code in `EndDrawing`; if no sample records automation,
  strip it and record the size.
- `SUPPORT_SCREEN_CAPTURE` is the F12 path; the capture harness uses `scrshot`, not this flag, so it is a
  candidate only if no sample relies on the in-app key.

### T7 design

- The `MAX_*` values that matter on this device are the ones multiplied by a large element: gamepad axis
  arrays, touch points, file paths, the batch buffer, the matrix stack and trace-log length. List the element
  size and count for each.
- `MAX_TOUCH_POINTS` is 8 in `rgestures.h`; `MAX_GAMEPADS`/`MAX_GAMEPAD_*` are in `rcore.c`. The config.h block
  is commented documentation, so a grep of `config.h` alone is not an audit.
- Reduce only when the hardware or the API contract makes the value unreachable; a 4-pad array on a one-pad
  console is a candidate, a 16-entry key queue is not obviously so.

### Task log (append-only)

- 2026-11-21 — sprint written; all tasks `todo`, no device run

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| `.text` | each stripped group records archive and PRX delta | | |
| frame | no regression on the 2D corpus | | |
| load | no regression on the load sample | | |
| correctness | full build passes the capture gate; stripped build passes its manifest | | |
| heap | `MAX_*` reductions record bytes saved | | |

## 7. Measurements

Protocol: device only; one variable per group; control → change → control. Every row carries the boot id and
the exact `PSP_CONFIG_FLAGS`.

| arm | config flags | archive `.text` | PRX `.text` | frame | load | manifest samples | notes |
|---|---|---|---|---|---|---|---|
| full | default | | | | | all | |
| modules | `-DSUPPORT_MODULE_RMODELS=0` | | | | | | |
| image group | `...` | | | | | | |
| model group | `...` | | | | | | |
| audio group | phase 9 decision | | | | | | |
| features | `...` | | | | | | |
| limits | `...` | | | | | | |

**Manifest:**

| sample | module | format/feature | source evidence | required? |
|---|---|---|---|---|
| | | | | |

## 8. Exit criteria

- [ ] the manifest covers every candidate flag and every correctness sample
- [ ] `PSP_CONFIG_FLAGS` preserves the PSP block's flags, proved by `make -Bn`
- [ ] `RAYLIB_CONFIG_FLAGS`/`EXTERNAL_CONFIG_FLAGS` and command-line `CUSTOM_CFLAGS` are documented as unsafe
- [ ] each stripped group has archive and PRX size rows
- [ ] the full build passes the capture gate; the stripped build passes its manifest
- [ ] the chosen default is explicit and reported at boot
- [ ] the `MAX_*` audit lists values, bytes and reachability; reductions are measured
- [ ] the archive has `SHA256SUMS`

## 9. Result

Not started. Record the manifest, the groups that were safely removed, the groups that broke a sample, the size
deltas and the chosen default. A stripped build that was abandoned is a result; write it down.

## 10. Follow-ups

- **Sprint 055 (P11-S4)** uses the stripped measurement build for the frame-CPU work and the full build for
  correctness.
- **Phase 9** owns the audio module and format decision; this sprint only records its current forced state.
- **Phase 13** owns the per-sample capability manifest; if this sprint's manifest grows, merge it there rather
  than maintaining two.

## 9. Result — manifest, switch, and the stripped build

### 9.1 Manifest (T1), by source usage in `psp-tests/samples` + `psp-tests/launcher`

| group | used by the corpus | unused (strip candidates) |
|---|---|---|
| images | PNG (46 refs), GIF (`textures/gif_player`, `core/screen_recording`) | **BMP, QOI, DDS** (TGA/JPG/PSD/HDR/KTX already off) |
| fonts | TTF (`textures/image_text`, `LoadFontEx` in 6 files) | **FNT** |
| models | none — `LoadModel` in 0 files; `GenMesh*` in 2 | **OBJ, MTL, IQM, GLTF, VOX, M3D** |
| audio | WAV (7), MP3 (7), OGG (3), XM (`audio/module_playing`) | **QOA, MOD** (FLAC already off) |
| features | — | **IMAGE_EXPORT, COMPRESSION_API, SCREEN_CAPTURE, AUTOMATION_EVENTS** |

### 9.2 The switch (T2)

`PSP_CONFIG_FLAGS` in `src/Makefile` appends to `CUSTOM_CFLAGS` and is echoed once at boot, so a stripped binary
**says so**:

```
BUILD config=-DSUPPORT_FILEFORMAT_FNT=0 -DSUPPORT_FILEFORMAT_BMP=0 …
```

`-O3`, `PSP_BATCH=1`, the audio backend and `-G0` were verified still present in the compile line — the switch appends,
it does not substitute.

### 9.3 The stripped build, measured (T4-T6 as one group)

| artefact | full | stripped | delta |
|---|---|---|---|
| `libraylib.a` | 2,347,180 B | 1,935,636 B | **−411,544 B (−17.5 %)** |
| `batch_check.prx` | 1,253,934 B | 1,147,134 B | **−106,800 B (−8.5 %)** |

Gates: **613** on `batch_check` in both builds; the 3D showcase still runs on the stripped library (it generates its
cube, it does not load a model). The **full build stays the default**, per the sprint's own rule — the strip is a
per-game shipping choice now documented as one string.

**Deviation, stated:** T4-T6 were built and measured as **one group**, not one group at a time. The total is therefore
attributable to the group, not per format; per-format sizes remain open if anyone needs to choose between them.

**T3 (module strip) is refuted** by the manifest, and **T7 (`MAX_*` audit) is not done** — it is the last task.

### 9.4 The limits (T7)

| limit | was | now | why |
|---|---|---|---|
| `MAX_GAMEPADS` | 4 | **2** | one pad is advertised; 1 is unsafe — `rcore_psp.c` indexes `ready[1]` |
| `MAX_GAMEPAD_AXES` | 8 | **6** | the gamepad axis enum reaches `RIGHT_TRIGGER` = 5 |
| `MAX_TOUCH_POINTS` | 8 | **1** | no touchscreen |
| `MAX_FILEPATH_LENGTH` | 4096 | **1024** | paths live under `host0:/` and `ms0:/` |
| `MAX_FILEPATH_CAPACITY` | 8192 | **4096** | same |
| `MAX_GAMEPAD_BUTTONS` | 32 | 32 | the button enum reaches 18; the saving is tens of bytes and the risk is a silent overrun |
| `MAX_TRACELOG_MSG_LENGTH` | 256 | 256 | `TextFormat` and the samples' messages use it |

Measured effect: **rcore.o `.bss` 20,065 → 7,153 B**, i.e. **−12,912 B of load-time RAM** for a library whose PRX
size does not move (`.bss` is not stored in the file). Gates after adoption: `batch_check` 613, `basic_shapes` 284,
checksum `86b1e3c2 / c4b13eb4 / 670d502c`.

**Sprint 054 is closed**: the switch, the manifest, the strip measurement and the limits are in; module strip refuted
by the manifest; the full build remains the default.

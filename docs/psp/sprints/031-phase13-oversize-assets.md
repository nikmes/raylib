# Sprint 031 (P13-S8) — Oversize assets and G3 resolution

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S8 |
| Branch / base commit | `master` @ `5c14afc51` (031 readiness on 159-close `08faf048c`; 159/155/145/153/154 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` (text 1,792,088 / data 103,522 / bss 4,909,444 B) |
| Started / closed | 2026-12-23 (written) / 2026-12-25 (closed) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); `image_channel` PRX `4eaf906e…`/ELF `1c3ee25b…`; `image_drawing` PRX `f37e88a4…`/ELF `2b3e2eba…`; `sprite_stacking` PRX `11deef36…`/ELF `08db53dd…`; `image_generation` PRX `8b4da5c7…`/ELF `4c18837a…`; log marker `BUILD id=a66fe8dbc-dirty opt=-O3 … gcc=15.2.0` + `GU up: pspgu b64`; harness probe `textures/sprite_button` build PASS |
| Tasks | 5/5 done |
| Status | **Closed** — all four `G3` texture rows ported with two identical captures (`image_channel`, `image_drawing`, `sprite_stacking`, `image_generation`), `explosion.png` prepared for 034; ledger 101/227 ported, 10 possible, 102 blocked, 14 drop (textures 25 ported / 8 blocked); four `text_*` G3 rows remain with P13-S14; no library/driver change; docs strict; lanes free |

## 0. Handover

**Situation.** Gate `G3` covers samples whose assets exceed the 1024 texture
buffer or the VRAM budget after padding. The 512-window split already exists
(P13-S7 / sprint 020); the remaining texture samples need a documented asset
downscale/repack, a sample rewrite or an explicit `drop`. Target rows from
the ledger: `textures_image_channel`, `textures_sprite_stacking`,
`textures_image_drawing`, `textures_image_generation`, plus the
`explosion.png` (1024×1024) asset needed by `textures_sprite_explosion`
(P13-S11). This sprint resolves those assets/rows without driver or library
changes.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — gate `G3`, wave W2,
   category textures table; `textures_*` rows in the
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S7 (030)](030-phase13-texture-budget.md) — padded size/PSM/build-flag
   records, depth-off/`PSP_GU_TEXFMT=auto` findings, which samples were
   already ported/dropped.
3. [Phase 7 — 2D specialisation](../phases/07-2d-specialisation/index.md) and
   [Phase 15 — Asset pipeline](../phases/15-asset-pipeline/index.md) —
   512-window/1024-buffer limits, VRAM budget, PSPA1 texture cooking/format
   options.
4. `examples/textures/` resources (`booth.png`, `parrots.png`,
   `custom_jupiter_crash.png`, `explosion.png`, fudesumi channel images),
   `psp-tests/samples/textures/*` harness, `docs/psp/memory-map.md`
   §3/§7/§8/§13.

**First action.** Measure each blocked asset: real dimensions, padded
dimensions under 8888/5650/CLUT, bytes vs the depth-off/free VRAM budget, and
which of the listed samples are still pending in the ledger. Record the
transformation options (downscale factor, slice, format, rewrite, drop)
before copying anything.

**Readiness audit (2026-12-25).** Verified on `08faf048c` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; evidence
`/home/psp/evidence/p13s8/readiness-summary.md`. Keep these pinned while
implementing:

- **Lanes/driver/library.** Lanes A/B free; driver `b64` verified
  (`pspgu-build.sh --check`, 0 pspGL objects); default libraries Lane B
  `d61e1e8a…`, Lane A `cf75fa50…`; installed `raylib.h` matches
  `src/raylib.h`; harness probe `make -C psp-tests/samples/textures/sprite_button
  NATIVE=1` builds clean. No library/header install needed.
- **Current budget is the default build (no driver variants).** `b64` boots
  `texfmt 8888 … depth yes (272 KiB), fb 272 KiB x3`, `VRAM [boot] …
  reserved=1114112 used=1114624 free=982528`; default font `128x128 8888
  65536 B` leaves **916,992 B free**. P13-S7's depth-off/auto figures
  (1,228,288 / 949,760 B) were temporary driver arms and are not committed
  defaults. Texture limit: 1024 buffer / 512 sampling window, POT padding;
  >1024 rejected. 8888 = 4 B/texel, 5650/5551/4444 = 2 B/texel.
- **Runtime format lever (app-level, no driver change):**
  `PSP_SetTextureFormat(PSP_TEXTURE_5650|5551|4444|8888|AUTO)` selects
  subsequent uploads, survives `InitWindow()` and affects later uploads only
  (`raylib.h:1125-1132,1166`). `_AUTO` heuristic
  (`tools/pspgu/gl_texture.c:chooseFormat`): `GL_RGB`→5650; `GL_RGBA`→4444
  only when alpha is binary and colour error ≤8, else 8888; **GRAY_ALPHA /
  GRAYSCALE sources are forced to 8888** (luminance-alpha guard). Explicit
  requests win except for luminance-alpha sources.
- **Measured assets** (logical → padded POT; 8888 / 16-bit bytes):
  `fudesumi.png` 384×512 → 512×512, 1,048,576 / 524,288 (RGBA, 256 alpha
  values); `parrots.png` 512×384 → 512×512, 1,048,576 / 524,288 (RGB);
  `custom_jupiter_crash.png` 426×284 → 512×512, 1,048,576 / 524,288 (RGBA,
  139 alpha values, PNG sprite font); `cat.png` 384×512 → 512×512 but
  CPU-only in `image_drawing` (cropped/resized to 150×200, never uploaded);
  `booth.png` 112×11468 → 128×16384, **REJECTED (height >1024)**, RGBA
  binary alpha (0/255), 122 frames of 112×94; `explosion.png` 1024×1024 →
  1024×1024, 4,194,304 / 2,097,152 (RGBA, 256 alpha values, 5×5 frames of
  204.8 px); generated background 480×272 → 512×512, 1,048,576 / 524,288.
- **`textures_image_channel` (6 textures; hard case).** As-is 6×512×512 =
  6,291,456 B (8888) / 3,145,728 B (16-bit) — over. **Trap:**
  `ImageFromChannel` returns GRAYSCALE; `ImageAlphaMask` turns it into
  **GRAY_ALPHA**, which the driver forces to **8888** (4 B/px) regardless of
  `PSP_SetTextureFormat`; only the RGBA main fudesumi and background respond.
  Feasible documented rewrite + transform: fudesumi downscaled to 192×256
  (pad 256×256), background to 240×136 (pad 256×256), the 4 channel images
  converted with `ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8)` so
  4444 applies; main+channels at 4444 (5×131,072) + background 5650
  (131,072) = **786,432 B** fits (130,560 free). Without the RGBA conversion
  the four GRAY_ALPHA channels are 8888 and need ≤128×128 downscale
  (4×65,536 = 262,144) plus smaller main/bg. Alpha is non-binary (5650 drops
  it, 5551 binary, 4444 4-bit); record quantisation/fidelity. CPU: as-is
  ~4.4 MB → `ImageResize` immediately after load + `PSP_HEAP_SIZE_KB(4096)`.
- **`textures_image_drawing`.** Font atlas (RGBA, non-binary alpha) 512×512
  and parrots (RGB) 512×512; font is unloaded before parrots upload
  (`main.c:54-62`), so peak is one texture. Default 8888 1,048,576 B is over
  by 131,584 B. `_AUTO` keeps the non-binary-alpha font at 8888 (over) —
  call `PSP_SetTextureFormat(PSP_TEXTURE_4444)` before `LoadFont` (524,288 B,
  4-bit alpha; record pixel delta) then `PSP_SetTextureFormat(PSP_TEXTURE_5650)`
  before `LoadTextureFromImage(parrots)` (524,288 B): peak 524,288 B fits
  (392,704 free). Downscaling the font image to fit 8888 512×256 is risky
  (exact MAGENTA key parsing); avoid or use key-preserving nearest/repack.
  Declare heap 4096 (~2 MB CPU peak: cat/parrots/font colors).
- **`textures_sprite_stacking`.** `booth.png` rejected (128×16384); original
  pixel data 1,284,416 px = 2,568,832 B at 16-bit (5,137,664 B CPU decode).
  Feasible transform: 0.5 scale to 56×47 frames, pack into **3 atlases
  512×256** (9×5 = 45 frames each ≥ 122) at 4444 or 5551 (binary alpha kept)
  = **786,432 B** fits (130,560 free); or 0.4 scale in 2 atlases. Do the
  slicing/repack **offline** and stage the atlas PNGs beside the sample (do
  not decode the 11468-tall PNG on device — 5+ MB CPU). Rotation uses
  `GetFrameTime()` → fixed step/deterministic frame for identical captures;
  use `psp_input.h` (`PspMouseWheel`, `PspKeyDown`) and `PspSceneCamera()`.
- **`textures_image_generation`.** 9 × 480×272 at 512×512 = 9,437,184 B
  (8888) / 4,718,592 B (16-bit); even one at 8888 (1,048,576) is over.
  One-at-a-time rewrite is feasible: generate on demand / keep one image and
  upload one 480×272 texture at 5650/4444/5551 = **524,288 B** fits (392,704
  free; 8888 does not fit), or generate at 240×136 → 256×256 (8888 262,144 /
  16-bit 131,072). `_AUTO` on opaque RGBA gradients may pick 8888 → use
  explicit 5650 (opaque, no alpha loss). Needs deterministic cycle schedule
  (`psp_input.h` schedules mouse-left/RIGHT) and `PSP_HEAP_SIZE_KB(4096)` in
  source (one 480×272 image = 522,240 B CPU). T3 decides port-vs-drop with
  these numbers (Phase 13 notes it may be better dropped than adapted).
- **`explosion.png` prep for 034.** 1024×1024 is 4,194,304 B (8888) /
  2,097,152 B (16-bit) — over. Prepare e.g. **256×256 8888** (5×5 frames
  51.2 px) = 262,144 B fits (654,848 free, soft alpha preserved) or **512×512
  4444** (frames 102.4 px) = 524,288 B (4-bit alpha; 8888 512² over). Keep the
  5×5 grid; record filter/dimensions/pixel delta; stage beside the 034 sample
  (e.g. `psp-tests/samples/textures/sprite_explosion/resources/explosion.png`);
  `boom.wav` is also in `examples/textures/resources/`. Do not port
  `textures_sprite_explosion` here (G1 pointer + 034 T1).
- **`PSP_HEAP_SIZE_KB` Makefile variable is inert.** Existing
  `psp-tests/samples/textures/{image_text,image_processing,raw_data}/Makefile`
  set `PSP_HEAP_SIZE_KB = 4096`, but `build.mak` does not consume it and
  `psp-nm` shows `sce_newlib_heap_kb_size` weak-undef in those ELFs. Declare
  in **source** with the C macro from `<pspkernel.h>`:
  `PSP_HEAP_SIZE_KB(4096);` at file scope (as `psp-tests/heap_probe/main.c:31`
  does). `0` crashes before `main`; 1 MB crashes in `InitWindow`; 2048/3072/
  4096 KB clean; negative = auto; the declared heap must cover GU arenas.
- **Harness trap.** `psp-tests/samples/run_sample.sh` hardcodes Lane A
  (`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`) — do not use it on Lane B.
  Do not pipe `psp-lane.sh lock` into `tail`/`head` (the holder subshell
  inherits the pipe). Use the verified Lane B procedure in **Commands**:
  stage transformed assets into `$HOSTFS/resources/` from the sample dir.
- **Determinism/capture.** 480×272, bounded 600 frames, `DONE frames N` +
  `sceKernelSleepThread()`, two identical 391,734 B captures after `DONE`;
  `psp_input.h` gives virtual 800×450 (`GetScreenWidth/Height`),
  `PspSceneCamera()` 0.6 and deterministic key/mouse/wheel schedules; frozen
  or fixed-step animation. `T4 docs`: ledger `textures` rows + totals
  (`textures` 21 ported / 12 blocked; four target rows resolved, recompute),
  Phase 13 state/category table/texture-size section/asset table/G3 row
  (keep the four `text_*` G3 rows with 156)/W2/wave list, `memory-map.md`
  Phase 13 totals, `phases/index.md` row, sprint 031, execution-plan step 18
  (10→9 open, next step 19 = 158 P13-S16), 160 pre-audit totals;
  `mkdocs build --strict`.

**Hard rules.**

- **Never edit `examples/` resources in place.** Stage transformed assets
  beside the ported sample under `psp-tests/samples/textures/<name>/` and
  record the original, transform and new dimensions/bytes.
- **No driver/library/platform change.** If an asset cannot fit under current
  limits, mark the row `blocked`/`drop` with the measured reason; do not add
  format/VRAM features here (Phase 15/P15-S5 owns cooked/profile changes).
  Sample-local code adaptations are allowed and must be documented: downscale
  or repack, `ImageFormat(..., R8G8B8A8)` conversion, `PSP_SetTextureFormat`
  calls, and `PSP_HEAP_SIZE_KB(n)` in source (the Makefile variable is inert).
- **Document every visual delta.** Downscale/slice rewrites record before/
  after differing-pixel counts or an explicit fidelity note, and the padded
  byte count/format.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:/resources/`, two identical
  391,734-byte captures per ported sample, evidence `/home/psp/evidence/p13s8/`.
- **Ledger discipline.** Update row/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; leave `examples/plants/` untouched. Do not use
  `psp-tests/samples/run_sample.sh` on Lane B (hardcodes Lane A paths); use
  the verified lane procedure in **Commands**.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s8

# build the sample (library d61e1e8a… unchanged; no install needed)
make -C psp-tests/samples/textures/<name> clean
make -C psp-tests/samples/textures/<name> NATIVE=1
cp psp-tests/samples/textures/<name>/<name>.prx "$HOSTFS/<name>.prx"

# stage resources under host0:/resources/ (transformed assets from the sample
# dir; unmodified ones from examples/textures/resources if needed)
mkdir -p "$HOSTFS/resources"
cp psp-tests/samples/textures/<name>/resources/* "$HOSTFS/resources/" 2>/dev/null || true
cp examples/textures/resources/<needed>.png "$HOSTFS/resources/" 2>/dev/null || true

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S8 oversize assets" > /home/psp/evidence/p13s8/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s8/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s8/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the
verified Lane B procedure. For a new sample directory use the
`psp-tests/samples/textures/sprite_button` pattern (`TARGET = <name>`; `include
../../Makefile.inc`).

**Do not touch.** `examples/` (upstream corpus/resources), driver
`tools/pspgu/*`, library/VRAM allocator internals, other categories,
`examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve every `G3` oversize-asset texture row: port it with a documented,
measured asset transform (dimensions/format/padded bytes/pixel delta) or mark
it `drop`/`blocked` with reason, and prepare the `explosion.png` asset or
re-plan its dependent sample consistently.

## 2. Why now

`G3` is the only asset-size gate with pending texture rows; the texture
budget, windowing and cooking options are now known and `examples/plants/`
aside, these assets are the remaining W2 blockers. Resolving them removes
vague pending entries before the all-corpus audit (P13-S18).

## 3. Scope

**In:** `psp-tests/samples/textures/**` (sample resources/transforms/notes),
`psp-tests/samples/others`/`core` asset prep if required for the referenced
samples, ledger/Phase 13 table updates, docs/evidence.

**Out:** `examples/` edits, driver/renderer/library/VRAM changes, PSPA1
cooker implementation (Phase 15), other categories, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` (`4903f2d0…`) verified; libraries
      `d61e1e8a…`/`cf75fa50…`; sample harness builds (probe
      `textures/sprite_button` clean).
- [x] Current ledger/texture budget baseline and P13-S7 findings recorded;
      `examples/textures` resources available and dimensions/alpha measured.
- [x] VRAM budget facts current: default b64 depth yes / 8888, 982,528 B boot
      free, 916,992 B after default font; runtime `PSP_SetTextureFormat`
      available; `examples/textures` measured (readiness-summary.md). If a
      new capability is needed, record the block instead of changing code.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Measure all `G3` assets and confirm rows.** For `textures_image_channel`, `textures_sprite_stacking`, `textures_image_drawing`, `textures_image_generation` and `explosion.png`, record original/padded dimensions under formats, bytes vs VRAM/depth-off budget and ledger status; list feasible transforms/drop verdicts. | `done` | measured asset/verdict table: all 4 rows ported; default budget 916,992 B; per-sample fit and transforms recorded | `/home/psp/evidence/p13s8/t0-assets.md` |
| T1 | **Asset transform/prep.** Apply documented downscale/slice/format/repack transforms (at minimum `booth.png` for sprite_stacking, `explosion.png` for P13-S11, and the fudesumi/parrots + jupiter font assets as needed); record new dimensions/padded bytes and before/after pixel delta/fidelity note. | `done` | `fudesumi_192x256.png` (0.5×), `booth_atlas_{0,1,2}.png` (0.5× nearest, 3×512×256), `explosion.png` (0.25× → 256×256 for 034); image_drawing uses runtime 4444/5650 (files unchanged); stats/provenance recorded | `t1-transforms.md`, `t1-transform-stats.txt`, sample `resources/` |
| T2 | **Port feasible texture samples.** Copy source/resources, build/run/capture twice for the samples that fit after transform/options (`textures_sprite_stacking`, `textures_image_channel`, `textures_image_drawing` as feasible); add build markers and ledger rows. | `done` | `image_channel` (`3036cadf…` ×2), `image_drawing` (`62a5c1ec…` ×2), `sprite_stacking` (`37771a0a…` ×2): `DONE frames 600`, 60 fps, identical captures, VRAM fit logged; ledger rows `ported` | sample logs/raws, build logs |
| T3 | **Resolve `textures_image_generation`.** Test the one-at-a-time/explicit-heap approach within current limits; port with a documented rewrite if it preserves the sample's intent, else mark `drop` with the measured heap/VRAM reason. | `done` | ported as a documented one-at-a-time rewrite: one 480×272 image at 5650 = 524,288 B, heap 4096 in source; all 9 textures cycled/logged (`TEX load 0` + switches 1..8); two identical captures `6a56cd6a…`; SLIP 45 | `image_generation` log/raws, ledger |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables; confirm no library/driver diff; record asset prep for P13-S11; update Phase 13 page/related rows; `mkdocs build --strict`; archive evidence; unlock lanes. | `done` | ledger 101/10/102/14 (textures 25/0/8/0); no `src/`/`tools/pspgu/`/`examples/` diff; `explosion.png` prepped for 034; Phase 13 index/memory-map/phases-index/execution-plan/160 updated; `mkdocs build --strict` PASS; lane B locked/used/unlocked (A/B free) | docs log, commit sha, `final-summary.md` |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.
- 2026-12-25 — readiness review on `08faf048c` + driver `b64` + libmeaudio `595b84f`: lanes free; libs `d61e1e8a…`/`cf75fa50…`; harness probe builds; default b64 budget pinned (`texfmt 8888`, `depth yes`, boot free 982,528 B, after default font 916,992 B); P13-S7 depth-off/auto arms are not defaults. Assets measured: fudesumi 384×512→512² (1,048,576 8888 / 524,288 16-bit; 256 alphas), parrots 512×384 RGB→512², custom_jupiter_crash 426×284→512² (139 alphas), cat CPU-only, booth 112×11468→128×16384 **rejected >1024** (binary alpha, 122×112×94), explosion 1024²→1024² (4,194,304 / 2,097,152; 256 alphas, 5×5), generated 480×272→512². Key traps pinned: runtime `PSP_SetTextureFormat` (app-level, survives InitWindow, subsequent uploads; `_AUTO` heuristic; GRAY_ALPHA forced 8888 so `image_channel`'s `ImageFromChannel`+`ImageAlphaMask` channel textures need RGBA conversion + downscale); `PSP_HEAP_SIZE_KB` Makefile variable inert (`sce_newlib_heap_kb_size` weak in existing ELFs; declare `PSP_HEAP_SIZE_KB(4096);` in source); `run_sample.sh` hardcodes Lane A; lock must not be piped. Feasibility: `image_channel` 0.5× + RGBA conversion + 4444/5650 = 786,432 B fits; `image_drawing` sequential font(4444)/parrots(5650) peak 524,288 B fits; `sprite_stacking` 0.5× 3×512×256 atlases = 786,432 B fits (offline repack); `image_generation` one 480×272 16-bit = 524,288 B via one-at-a-time rewrite (T3 port/drop); `explosion` prep 256² 8888 262,144 or 512² 4444 524,288 for 034. Commands corrected to Lane B procedure; evidence `/home/psp/evidence/p13s8/readiness-summary.md`. Status → ready for implementation.
- 2026-12-25 — T0: `t0-assets.md` written — all 4 rows ported with per-asset dimensions/padded bytes/alpha and transform paths; `explosion.png` prepped.
- 2026-12-25 — T1: transforms applied offline — `image_channel/resources/fudesumi_192x256.png` (384×512→192×256 0.5× premultiplied LANCZOS, `22011f24…`), `sprite_stacking/resources/booth_atlas_{0,1,2}.png` (122 frames 112×94→56×47 NEAREST, 3×512×256, `bc47e8df…`/`75f1bf73…`/`795b637c…`), `sprite_explosion/resources/explosion.png` (1024²→256² 0.25× premultiplied LANCZOS, `7803c9c7…`); `image_drawing` files unchanged (runtime 4444/5650); stats in `t1-transform-stats.txt`, provenance in `t1-transforms.md`.
- 2026-12-25 — T2: ported `textures_image_channel` (`ImageFromChannel`/`ImageAlphaMask` channels converted GRAY_ALPHA→RGBA, 4444 main+channels + 5650 background, 786,432 B, heap 4096; capture `3036cadf…` ×2), `textures_image_drawing` (font 4444 then unloaded, parrots 5650, peak 524,288 B, heap 4096; capture `62a5c1ec…` ×2), `textures_sprite_stacking` (3 atlases 4444 786,432 B, 0.6 virtual camera, fixed-step rotation, heap 4096; capture `37771a0a…` ×2); all `DONE frames 600`, 60 fps, VRAM failures=0.
- 2026-12-25 — T3: `textures_image_generation` ported as a documented one-at-a-time rewrite (one 480×272 image at 5650 524,288 B, heap 4096 in source, seeded RNG, auto-cycle frames 60..480 + psp_input mouse/RIGHT); all nine textures logged (`TEX load 0` + switches 1..8 `CELLULAR`), `DONE frames 600`, capture `6a56cd6a…` ×2; SLIP 45 needed (25 s too short for on-demand generation).
- 2026-12-25 — T4: ledger `textures` rows + totals updated (101 ported, 10 possible, 102 blocked, 14 drop; textures 25/0/8/0); Phase 13 index state/progress/texture-limits/asset note/size section/G3/W2/wave list, `memory-map.md`, `phases/index.md`, execution plan (step 18 checked, 9 open, next step 19 = 158) and 160 pre-audit totals updated; `mkdocs build --strict` PASS; lanes free; evidence `/home/psp/evidence/p13s8/`. Sprint closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| asset rows | all `G3` rows resolved with measured reasons/transforms | 4/4 texture rows ported; `explosion.png` prepped; 4 `text_*` G3 rows remain with P13-S14 | `[measured: Lane B, P13-S8]` |
| parity | no renderer/driver/library change; other gates unaffected | no `src/`/`tools/pspgu/`/`examples/` diff; library `d61e1e8a…` unchanged; driver b64 unchanged | `[measured: P13-S8]` |
| memory | transformed assets fit the documented VRAM/heap budget; deltas recorded | all fit 916,992 B: `image_channel` 786,432 (free 130,560), `image_drawing` peak 524,288 (free 392,704), `sprite_stacking` 786,432 (free 130,560), `image_generation` 524,288 (free 392,704); heap 4096 declared in source; transforms recorded (0.5×/0.5× nearest/0.25×) | `[measured: Lane B, P13-S8]` |
| docs | ledger/totals consistent; `mkdocs --strict` | 101+10+102+14 = 227; `mkdocs build --strict` PASS | `[measured: P13-S8]` |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| measure | — | G3 assets | padded bytes/VRAM fit | as-is over budget; transforms fit 916,992 B (see T0) | T0 `t0-assets.md` |
| transform | — | `fudesumi_192x256`, `booth_atlas_0..2`, `explosion` | dimensions/bytes/pixel delta | 192×256 68,045 B; 3×512×256 2,245/5,714/5,688 B; 256×256 88,762 B | T1 `t1-transforms.md`, `t1-transform-stats.txt` |
| port | `d61e1e8a…`/b64 | `image_channel` | captures/hash | 391,734 B ×2, `3036cadf…`; 5×4444 131,072 + 5650 131,072 = 786,432 B; free 130,560 | 600 frames/60 fps, `DONE frames 600`; PRX `4eaf906e…` |
| port | `d61e1e8a…`/b64 | `image_drawing` | captures/hash | 391,734 B ×2, `62a5c1ec…`; font 4444 524,288 then unloaded; parrots 5650 524,288; free 392,704 | 600 frames/60 fps, `DONE frames 600`; PRX `f37e88a4…` |
| port | `d61e1e8a…`/b64 | `sprite_stacking` | captures/hash | 391,734 B ×2, `37771a0a…`; 3×4444 262,144 = 786,432 B; free 130,560 | 600 frames/60 fps, `DONE frames 600`; PRX `11deef36…` |
| port | `d61e1e8a…`/b64 | `image_generation` | captures/hash | 391,734 B ×2, `6a56cd6a…`; 5650 524,288 B; free 392,704 | 600 frames/60 fps, `DONE frames 600`; all 9 textures logged; PRX `8b4da5c7…`; SLIP 45 |
| close | — | ledger | ported/possible/blocked/drop total | `textures` 25/0/8/0; total 101/10/102/14 | 4 texture rows resolved; 5 of 8 categories audited |

## 8. Exit criteria

- [x] Every `G3` sample row and `explosion.png` dependency has an explicit
      ported/transform or drop/blocked verdict with measured dimensions,
      padded bytes and pixel delta/fidelity note.
- [x] Ported samples have build markers and two identical captures; ledger
      and Phase 13 totals are consistent.
- [x] No `examples/` or renderer/driver/library changes; evidence archived,
      docs strict, lanes free.

## 9. Result

**Closed — all four `G3` texture rows ported within the default budget
(916,992 B after the default font), with `explosion.png` prepared for 034;
ledger 101/227 ported, 10 possible, 102 blocked, 14 drop.**

- **T0:** `t0-assets.md` measures every asset and records the transform for
  each row. Default `b64` is 8888/depth-yes with 916,992 B free after the
  default font; `PSP_SetTextureFormat` is the app-level format lever; GRAY_ALPHA
  is forced to 8888.
- **T1:** offline transforms — `fudesumi_192x256.png` (0.5× premultiplied
  LANCZOS, 68,045 B), `booth_atlas_{0,1,2}.png` (122 frames 112×94 → 56×47
  NEAREST, 3×512×256, cells byte-identical to per-frame 0.5×), `explosion.png`
  (0.25× → 256×256, 262,144 B at 8888, 5×5 grid preserved) staged in
  `sprite_explosion/resources/` for 034. `image_drawing` assets are unchanged
  and use runtime 4444/5650.
- **T2:** three ports with two identical captures each — `image_channel`
  (channels converted GRAY_ALPHA→RGBA, 4444/5650, 786,432 B, free 130,560;
  `3036cadf…`), `image_drawing` (font 4444 then unloaded, parrots 5650, peak
  524,288 B, free 392,704; `62a5c1ec…`), `sprite_stacking` (3 atlases 4444,
  786,432 B, free 130,560; fixed-step rotation; `37771a0a…`). All 600 frames
  at 60 fps, `DONE frames 600`, no VRAM failure.
- **T3:** `image_generation` ported as a documented one-at-a-time rewrite
  (one 480×272 image at 5650 = 524,288 B, heap 4096 in source, seeded RNG,
  deterministic cycle frames 60..480 + psp_input mouse/RIGHT); all nine
  textures generated/uploaded and logged; `6a56cd6a…` ×2; SLIP 45 (the
  on-demand generation run exceeds a 25 s window).
- **T4:** ledger, Phase 13 index (state/progress/texture-limits/asset note/
  size section/G3/W2/wave list), `memory-map.md` Phase 13 totals,
  `phases/index.md`, execution plan step 18 (9 open; next step 19 = 158) and
  160 pre-audit totals updated; `mkdocs build --strict` PASS; Lane B
  locked/used/unlocked, both lanes free; evidence `/home/psp/evidence/p13s8/`
  (`t0-assets.md`, `t1-transforms.md`, `t1-transform-stats.txt`,
  `final-summary.md`, logs, capture pairs).

## 10. Follow-ups

- `textures_sprite_explosion` (P13-S11 / 034) uses the prepared 256×256
  `explosion.png` (`psp-tests/samples/textures/sprite_explosion/resources/`);
  G1 pointer remains its blocker.
- Four `text_*` rows still name `G3` (`text_font_loading`,
  `text_font_spritefont`, `text_unicode_emojis`, `text_unicode_ranges`) and
  are resolved by P13-S14 (156); the phase page's G3 row records that split.
- Existing `psp-tests/samples/textures/{image_text,image_processing,raw_data}`
  Makefiles carry the inert `PSP_HEAP_SIZE_KB = 4096` variable; a future
  cleanup can move them to a source declaration if they ever need heap.
- Cooked-texture profile improvements belong to Phase 15 (P15-S1..S5);
  all-corpus audit/close is P13-S18 (160).

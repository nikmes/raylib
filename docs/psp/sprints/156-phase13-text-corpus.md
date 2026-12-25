# Sprint 156 (P13-S14) — Text corpus audit and ports

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S14 |
| Branch / base commit | `master` @ `5e7cd0afe` (034 closed; 033/032/031/158/159 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0a1c14edf…`, unchanged; libmeaudio `main` @ `595b84f` leave; default libraries Lane B `d61e1e8a…`, Lane A `cf75fa50…` |
| Started / closed | 2026-12-23 (written) / — (readiness 2026-12-25) |
| Build number(s) | sample builds only; library unchanged (`d61e1e8a…` Lane B / `cf75fa50…` Lane A); driver `b64` `4903f2d0…` unchanged |
| Tasks | 0/5 done |
| Status | **Ready for implementation** — readiness review 2026-12-25: all 17 text rows audited from source/resources (12 port, 1 blocked, 4 drop); font facts pinned (TTF/FNT enabled; `LoadFontFromMemory` rejects atlases >512×512 and falls back to the default font; atlases upload 8888 by default, `PSP_TEXTURE_4444` halves; free VRAM 916,992 B; no mipmaps, TRILINEAR→GU_LINEAR; `GetCharPressed`/`IsFileDropped` empty on PSP); `text_font_filters` = G3 atlas rewrite (32px atlas drawn 3×), `text_3d_drawing` = G9 rewrite (world-space quads + blend, no shader), `text_codepoints_loading` ported; Lane B harness corrections; evidence `/home/psp/evidence/p13s14/readiness-summary.md` |

## 0. Handover

**Situation.** The 17 `examples/text` samples were added to Phase 13 scope
and have never been audited (`text` ledger: 0 ported, 10 `possible`, 7
`blocked`). The renderer/text path and the port harness already exist
(`psp-tests/samples/Makefile.inc`, the sample-local pad/nub remap layer from
P13-S3/S4). This sprint audits the category, ports the samples that fit
current capabilities, records exact reasons for the rest, and updates the
ledgers; it changes no renderer, driver or platform code. The readiness audit
(2026-12-25) classifies the 17 rows as **12 port, 1 blocked, 4 drop** —
including two rewrites (`text_font_filters` G3 atlas at 32 px drawn 3×;
`text_3d_drawing` G9 world-space quads without the alpha-discard shader). No
`psp-tests/samples/text/` directory exists yet; this sprint creates it.

**Read before acting**, in this order:

1. [Phase 13](../phases/13-samples-porting/index.md) — corpus tables, `G1`,
   porting recipe, evidence rules; then the `text` rows in
   [sample ledger](../phases/13-samples-porting/ledger.md).
2. [P13-S3 (026)](026-phase13-input-remap-and-core-slice.md) and
   [P13-S4 (027)](027-phase13-core-cameras-and-ui.md) — sample-local
   pad/nub pointer remap pattern for input-dependent samples.
3. [P13-S12 (063)](063-phase13-audio-sound-and-music.md) and
   [P13-S13 (064)](064-phase13-audio-stream.md) — current harness/capture
   conventions.
4. `examples/text/` sources and resources; `psp-tests/samples/Makefile.inc`;
   `psp-tests/samples/textures/image_text/` (existing font/text sample);
   `docs/psp/memory-map.md` §6 (capture protocol), §7 (text/atlas limits),
   §13 (traps), `environment.md` (PSPLink workflow).
5. If [P7-S12 (150)](150-phase7-text-run-and-cooked-font.md) has landed, its
   text fast path/cooked font notes — verify text samples exercise it.

**First action.** Create `psp-tests/samples/text/` (shared `reasings.h`), port
`text_format_text` first, then the rest of the 12 port rows; measure the
`text_font_loading` TTF atlas in T3 (if it is 512×256 the 4444 pair fits at
786,432 B and the row becomes a port), and record the four drop reasons.

**Readiness audit (2026-12-25).** Verified on `5e7cd0afe` + driver `b64`
(`4903f2d0…`) + libmeaudio `595b84f`; default libraries unchanged; lanes A/B
free; evidence `/home/psp/evidence/p13s14/readiness-summary.md`. No device run
in the review.

- **TTF/FNT enabled** (`SUPPORT_FILEFORMAT_TTF/FNT=1`, `src/config.h:279-283`);
  sprite fonts load via `LoadFont` → `LoadFontFromImage(image, MAGENTA, 32)`.
- **512×512 atlas guard** (`src/rtext.c` `LoadFontFromMemory`): atlases wider
  or taller than 512 are rejected ("FONT: atlas %ix%i exceeds the PSP 512x512
  limit; use fewer glyphs or a smaller size") and the loader returns the
  default font. The affected rows must avoid or rewrite around it.
- **Atlas upload is 8888 by default** (`PSP_TEXTURE_AUTO`): measured
  `KAISG.ttf` @32/95 → 512×256, `PSM 0x3` = **524,288 B**; `pixantiqua.ttf`
  @32/95 the same (`p7s14/gate-scene2d_font.log`, `sprint058/lp-host.log`).
  `PSP_SetTextureFormat(PSP_TEXTURE_4444)` before the load halves it
  (512×512 = 524,288 B at 4444, 1,048,576 B at 8888). **Free VRAM after the
  default font = 916,992 B** (the phase page's 913,344 B is the older corpus
  figure).
- **Atlas size formula** (`GenImageFontAtlas`, `src/rtext.c:874+`): measured
  512×256 @32/95 projects @96/95 → **1024×1024** (guard rejects), @32/250 →
  **512×512**, @36/49 full-width glyphs → **512×256**.
- **Filters/mipmaps:** POINT→`GU_NEAREST`, BILINEAR→`GU_LINEAR`, TRILINEAR
  (0x2703)→`GU_LINEAR_MIPMAP_LINEAR` collapsed to `GU_LINEAR` when
  `levels <= 1` (`tools/pspgu/gl_texture.c:1310-1320`); `glTexImage2D` ignores
  levels != 0 and `rlGenTextureMipmaps` sets `mipmaps=1` — TRILINEAR behaves as
  BILINEAR (upstream notes the same for 2D).
- **Input:** `GetCharPressed`/`GetKeyPressed` read the core queues
  (`src/rcore.c:4066,4088`) that the PSP platform never fills → 0;
  `IsFileDropped()` false (`rcore.c:3085`); `SetMouseCursor` warns per call.
  `psp_input.h` maps the nub→virtual 800×450 pointer (rest (400,225)) and
  SPACE/ENTER/LEFT/RIGHT/UP/DOWN/W/A/S/D; keys 1–6, Z/X/Q/E, TAB, BACKSPACE,
  HOME/END/INSERT/DELETE, F1–F3 and typing need explicit frame schedules
  (holding SPACE needs a frame window; `PspKeyDown(SPACE)` is pad-only).
- **Native traps:** `rlPushMatrix`/`rlTranslatef`/`rlRotatef` do not transform
  batched vertices (bake transforms into world-space vertices); `DrawCube*`/
  `DrawSphere*` are the batched 3D shapes (use `GenMeshCube`+`DrawMesh` /
  `DrawLine3D`); `rlEnableDepthMask`/`rlDisableDepthMask` and
  `rlCheckRenderBatchLimit` are not exported by `libraylib.a` (only
  `rlEnable/DisableDepthTest`); `CAMERA_FREE` is not static and
  `CAMERA_ORBITAL` uses wall-clock `GetFrameTime`.
- **Assets:** `examples/text/resources/` (fonts, `sprite_fonts/`, shaders);
  `text_animations` needs `reasings.h` copied to `psp-tests/samples/text/`.

**17-row classification** (details, projections and reasons in the evidence):

| row | verdict | mechanism / budget |
|---|---|---|
| `text_animations` | **port** | default font; keys schedule (W/A/S/D mapped, Z/X/Q/E explicit); `reasings.h` copy; seeded RNG |
| `text_codepoints_loading` | **port** | DotGothic16 2 MB TTF → heap 4096 KB; 49 unique codepoints @36 → derived atlas 512×256 8888 524,288 B (4444 fallback 524,288 if 512²); SPACE/LEFT/RIGHT schedule |
| `text_font_filters` | **port (G3 rewrite)** | load KAISG @32 (measured 512×256 = 524,288 B), start fontSize 96 (3× draw); 1/2/3 filter + LEFT/RIGHT + wheel; atlas 96→32 note; TRILINEAR≡BILINEAR |
| `text_font_loading` | **blocked** (G3) | BMFont 512×512 4444 524,288 + TTF 250-glyph derived 512×512 4444 524,288 = 1,048,576 B > 916,992 (2,097,152 at 8888); T3 measures the TTF atlas — if 512×256 (786,432 B total at 4444) it becomes a port |
| `text_font_sdf` | **drop** (G9) | SDF glyph rendering requires the `sdf.fs` fragment shader; a bitmap fallback removes the SDF effect |
| `text_font_spritefont` | **drop** (G3) | three 512×512-padded sprite atlases: 4444 1,572,864 B, 8888 3,145,728 B > 916,992; all three drawn at once |
| `text_format_text` | **port** | default font; `GetFrameTime` → 1/60; no input |
| `text_inline_styling` | **port** | default font; no input; seeded RNG |
| `text_input_box` | **port** | default font; nub pointer over box + scheduled char queue + BACKSPACE frame; no PSP keyboard (note) |
| `text_rectangle_bounds` | **port** | default font; pointer hover/drag schedule + SPACE word-wrap |
| `text_sprite_fonts` | **port** | 8 × 128×128 sprite PNGs = 8 × 65,536 = 524,288 B at 8888 (fits); no input |
| `text_strings_management` | **port** | default font; mouse grab/slice/shatter + keys 1–6 schedule; fixed 1/60; seeded RNG |
| `text_unicode_emojis` | **drop** (G3) | dejavu 512² 524,288 + noto_cjk 512² 524,288 + symbola 1024² 2,097,152 (4444) = 3,145,728 B; symbola alone over budget and >512 sampling (window split) |
| `text_unicode_ranges` | **drop** (G3) | 7,110,796 B NotoSansTC; `AddCodepointRange` reloads 95+N glyphs (range 1 +400, range 4 ~40k CJK) → atlas >512×512 guard; no faithful downscale |
| `text_words_alignment` | **port** | default font; arrows schedule (psp_input frames 60/120/180/210); `GetTime` → frame/60 |
| `text_writing_anim` | **port** | default font; SPACE hold window + ENTER restart frame |
| `text_3d_drawing` | **port (G9 rewrite)** | default font; bake the `rlRotatef` text-plane transforms into world-space quads, alpha blend + `rlDisableDepthTest` for text (no depth-mask API), `GenMeshCube`+`DrawMesh` cube, `DrawLine3D` boundaries, manual fixed orbit, `frame/60`, seeded RNG, typed chars schedule, no `DrawFPS`, no shader / `rlCheckRenderBatchLimit` |

Expected ledger: text **12 ported / 0 possible / 1 blocked / 4 drop**;
totals **149 ported, 0 possible, 39 blocked, 39 drop** (149+0+39+39 = 227).

**Harness corrections.** `run_sample.sh` hardcodes Lane A — use the Lane B
procedure (same as 032–034, Commands block). `pspgu-build.sh --check` reports
`b64`. Create `psp-tests/samples/text/` with a copy of `reasings.h`. Stage the
sample assets (`KAISG.ttf`, `DotGothic16-Regular.ttf`, `sprite_fonts/*.png`
with `git add -f`, `.gitignore:153`) into the sample `resources/` and flat into
`$HOSTFS/resources/` (`sprite_fonts/` keeps its subdirectory). 480×272 +
800×450 virtual (`PspSceneCamera()` 0.6) + `psp_input.h`; 600 frames;
`DONE frames 600` + sleep; fixed 1/60; schedules; seeded RNG; no
`GetTime`/`GetFrameTime`/`DrawFPS`; `SetMouseCursor` only on hover-state
changes.

**Hard rules.**

- **Never edit `examples/`.** Copy the source and the resources the sample
  loads into `psp-tests/samples/text/<name>/`; keep provenance/build notes.
- **No renderer/platform/driver change.** If a sample fails because a
  capability is missing, record it `blocked` with the gate/owner; do not add
  features or edit `tools/pspgu/` here.
- **Harness contract.** 480×272, bounded loop ending `DONE frames N` +
  `sceKernelSleepThread()` (never `sceKernelExitGame`), assets under
  `host0:`, two identical 391,734-byte captures per ported sample, build
  marker and evidence under `/home/psp/evidence/p13s14/`.
- **Ledger discipline.** Every row changed here is updated in
  [sample ledger](../phases/13-samples-porting/ledger.md) (P13-S19) in the
  same commit; totals/category tables must stay consistent (227 total).
- **Input remap stays sample-local** (pad/nub layer), matching P13-S3/S4;
  no library input changes.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB boot spot-check where assets are heavy; evidence
  `/home/psp/evidence/p13s14/`; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b64 content 4903f2d0…, no rebuild
mkdir -p /home/psp/evidence/p13s14

# after copying a sample + resources into psp-tests/samples/text/<name>/:
make -C psp-tests/samples/text/<name> clean
make -C psp-tests/samples/text/<name> NATIVE=1
cp psp-tests/samples/text/<name>/<name>.prx "$HOSTFS/<name>.prx"
# staged assets go flat in "$HOSTFS/resources/" (sprite_fonts/ stays a subdir)
# and in the sample resources/ dir (png assets need `git add -f`; .gitignore:153)

# do NOT pipe `lock` into tail/head (the lock-holder subshell inherits the pipe)
./tools/psp-lane.sh --lane b lock --purpose "P13-S14 text corpus" > /home/psp/evidence/p13s14/lane-lock.log 2>&1
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <name>.prx 25 > /home/psp/evidence/p13s14/<name>.log 2>&1
# capture after DONE (app sleeps): wait 3 s, require 391,734 B, repeat and cmp
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_1.raw"; sleep 3
timeout 15 pspsh -p 10000 -e "scrshot host0:/<name>_2.raw"; sleep 3
cmp "$HOSTFS/<name>_1.raw" "$HOSTFS/<name>_2.raw" && sha256sum "$HOSTFS"/<name>_*.raw
cp "$HOSTFS"/<name>_*.raw /home/psp/evidence/p13s14/
./tools/psp-lane.sh --lane b unlock
mkdocs build --strict
```

`psp-tests/samples/run_sample.sh` is **not** used on Lane B (hardcodes
`PSPDEV=/home/psp/pspdev`, `HOSTFS=/tmp/s3`); the block above is the verified
Lane B procedure. Sample pattern: `TARGET = <name>`; `include ../../Makefile.inc`.

**Do not touch.** `examples/` (upstream corpus), driver `tools/pspgu/*`,
`src/rtext.c`/`rtextures.c` renderer internals (P7-S12 / P10-S61 own them),
other category samples, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Resolve all 17 `text` ledger rows: port every sample that fits current
capabilities with two identical captures and a build marker, or record an
exact `blocked`/`drop` verdict with gate/trigger; update the ledger and
category totals with no unexplained rows.

## 2. Why now

`text` is the only audited category with a `possible` backlog (10 samples)
and the phase exit audit (P13-S18) cannot close while rows are unattributed.
Phase 7's text/font path and the input harness are mature, so this corpus
wave can validate them on real upstream samples cheaply.

## 3. Scope

**In:** `psp-tests/samples/text/**` (new sample copies/resources/provenance
notes), `psp-tests/samples/Makefile.inc`/`run_sample.sh` only if a generic
harness fix is needed (record), `docs/psp/phases/13-samples-porting/ledger.md`
and Phase 13 tables, docs/evidence.

**Out:** `examples/` edits, renderer/library/driver/platform changes, new
font formats or shader support, non-text categories, `examples/plants/`.

## 4. Preconditions

- [x] Lane A/B free; driver `b64` verified; current library and sample
      harness build.
- [x] `examples/text` and its resources available; `text_format_text`
      classified as the first port candidate.
- [x] Current ledger `text` rows and totals archived (0/10/7/0; totals
      137/10/45/35).
- [x] Capability gaps recorded from code/measured logs (512×512 TTF guard,
      8888 default atlas upload, 916,992 B free VRAM, no mipmaps, G9 policy,
      input queues empty) in `/home/psp/evidence/p13s14/readiness-summary.md`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Audit all 17 text samples.** Source-scan APIs/resources/input; record font format, atlas dimensions/VRAM estimate, expected output/gate, and a port/block/drop candidate verdict per sample into a table. Include `text_3d_drawing`, `text_codepoints_loading`, `text_font_filters`, `text_font_loading`, `text_font_sdf`, `text_font_spritefont`, `text_unicode_*` gate checks. | `todo` | audit table with all 17 rows and file:line/capability evidence; no code change | `/home/psp/evidence/p13s14/t0-audit.md` |
| T1 | **Port non-input `possible` samples.** Port the samples that need no pointer input under the standard harness (e.g. `text_format_text`, `text_inline_styling`, `text_sprite_fonts`, `text_words_alignment`, `text_writing_anim` as classified by T0); stage assets, build, run to `DONE`, capture twice, add build/provenance notes. | `todo` | two identical captures per ported sample; build marker/logs; ledger rows set `ported` | captures, logs |
| T2 | **Port input-dependent `possible` samples.** Port the remaining `possible` samples using the sample-local pad/nub remap layer (e.g. `text_animations`, `text_font_filters`, `text_input_box`, `text_rectangle_bounds`, `text_strings_management`); if a sample cannot be made interactive within current support, mark `blocked` with gate `G1` and exact needed input. | `todo` | interactive samples run/capture with input path; two identical captures; unresolved rows have gate + trigger | captures, notes |
| T3 | **Resolve blocked/drop rows.** For `G3` font/atlas/VRAM samples record exact dimensions/VRAM budget against the 913,344 B post-corpus free figure; for `G9` shader samples (`text_3d_drawing`, `text_font_sdf`) record policy dependency; mark `blocked` or `drop` (with reason/trigger) and update ledger. | `todo` | every remaining row has one of `ported`/`blocked`/`drop` with reason; no `possible` left unaccounted | ledger |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables and Phase 13 page consistency; spot-check representative captures/samples; confirm no renderer/driver diff; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals match; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.
- 2026-12-25 — readiness review on `5e7cd0afe` + driver `b64` (`4903f2d0…`)
  + libmeaudio `595b84f`; default libraries unchanged; lanes A/B free; all 17
  text rows audited from source/resources: 12 port (including the
  `text_font_filters` G3 atlas rewrite at 32 px drawn 3× and the
  `text_3d_drawing` G9 rewrite with world-space quads), 1 blocked
  (`text_font_loading`, two 512×512 atlases = 1,048,576 B at 4444 > 916,992;
  measure in T3), 4 drop (`text_font_sdf` G9 shader; `text_font_spritefont`,
  `text_unicode_emojis`, `text_unicode_ranges` G3); font facts pinned (512×512
  TTF guard, 8888 default atlas upload / 4444 lever, 512×256 @32/95 measured
  524,288 B, free VRAM 916,992 B, no mipmaps, TRILINEAR≡BILINEAR,
  `GetCharPressed`/`IsFileDropped` empty); expected ledger 149/0/39/39; Lane B
  harness corrections and asset staging; evidence
  `/home/psp/evidence/p13s14/readiness-summary.md`; preconditions checked;
  Status → ready for implementation; no code change.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| corpus rows | all 17 text rows resolved; every ported row has 2 identical captures | — | — |
| parity | no renderer/library/driver change; other gates unaffected | — | — |
| memory | assets fit VRAM/PAL budgets; no new runtime heap beyond harness baseline | — | — |
| docs | ledger totals/category tables consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| audit | — | 17 text samples | rows classified | — | T0 |
| port | | each ported text sample | frames/captures/hash | — | two identical |
| close | | ledger | ported/blocked/drop total | — | 17 rows |

## 8. Exit criteria

- [ ] All 17 `text` samples are audited; every row is `ported` with build
      marker + two identical captures or `blocked`/`drop` with gate/reason.
- [ ] No `possible` rows remain unattributed; ledger and Phase 13 totals
      updated.
- [ ] No renderer/driver/library change; evidence archived, docs strict,
      lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Any capability gap becomes a sprint in its owning phase (text/font: Phase 7;
  shaders: P13-S16 policy; assets/VRAM: Phase 15).
- All-corpus audit/close is P13-S18 (Sprint 160).

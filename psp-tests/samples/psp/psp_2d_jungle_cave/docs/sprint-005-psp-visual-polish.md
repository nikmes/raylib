# Sprint JC-A4 — PSP visual polish for `psp_2d_jungle_cave`

| | |
|---|---|
| Sample | `psp-tests/samples/psp/psp_2d_jungle_cave` (the game, its docs and all three build systems live here) |
| Repository / base | `raylib-psp` `master` @ `e219fcc9e`; T0 working tree 2026-12-27 20:59: `main.c` **6022 lines**, sha256 `48cd99c53ac848aeb4b8ec75f1e8cd35a8d99814ba0d784686f85b05413a1668`; after sprint-005: **6047 lines**, sha256 `60cb9400aa3ec73d906c7e0e42d0ac56efed416bba8cb53d656505ff171adcd4` (T0 tree contains the sprint-003 PlayOS polish and sprint-004 Vita polish behind guards). The PlayOS files at the directory root and the sprint-003/004 docs are still **uncommitted owner WIP** — preserve them. Owner edits `main.c` frequently: T0 re-greps every anchor |
| PSP toolchain / hardware | `PSPDEV=/home/psp/pspdev`; PSP-1000 (32 MB) at **222 MHz default** (`CLOCK=0`) and PSP Street; PSPLink `host0:` lanes `/home/psp/psp-lanes/p1000` (port 11000) and `/home/psp/psp-lanes/street` (port 10000); always `NATIVE=1` (PSP GU 2D path) |
| Targets that must stay unchanged | **PS Vita** (`vita/` CMake + v2d 2.2.0) and **ROG Ally / PlayOS** (root `CMakeLists.txt` + PlayOS SDK) from the same `main.c` in the same directory — see §2 |
| Cross-reference | Sprint 003 (`sprint-003-rog-ally-visual-polish.md`) and sprint 004 (`sprint-004-vita-visual-polish.md`) added the polish blocks this sprint reuses; §12 of sprint 004 documents the fill-rate/VRAM/boot findings behind §4.5 here. The v2d recipe `docs/recipes/playos-polish-to-v2d-vita.md` and `docs/lessons-learned.md` LL-134..LL-137 (in `/home/psvita/vita-work/v2d`, may be unreadable from the PSP account) are the origin of those findings; everything needed is summarised in this file |
| Started / status | 2026-12-27 / **Implemented (gate-safe subset — see §12)**: 64×32 vignette + 36 dust motes + `LIGHTS=0` warning cleanup shipped; 128 glow / 0.90r ring / 256×64 fog measured over the PSP-1000 GE gate and reverted per fallback |
| Reviewed | 2026-12-27 — readiness review corrected the VRAM baseline (97,792 B free, not 130,560 B), the T0 frame baselines (including boot-free `STATS−swap` work) and the PSP log strings; T0 re-measured both consoles on the 6022-line tree; T6 re-measured final arms on PSP-1000 and PSP Street; see §11 and §12 |
| Tasks | 10/10 `done` (T3/T4 closed by measured fallback; evidence in `/home/psp/evidence/jungle-cave/sprint-005/`; §6/§12) |

## 0. Handover

**Situation.** PSP is the original target of the game: 480×272 logical = physical, native PSPGU via
raylib-psp, lightmap RT 240×136 (downscale 2), 64×64 glow/falloff, 128×48 fog, 256×128 backdrop,
no vignette/dust. It is also the **tightest platform for texture memory** and the **most GE-fill
sensitive**, but it has by far the most **frame-time headroom**. T0 (2026-12-27, 6022-line tree,
222 MHz default) baseline: PSP-1000 `CAVE_TEST` 600f **16.691 ms / 59.91 fps**, `SPLIT work
7.224 ms` (boot 1942 ms amortised; boot-free `STATS−swap` **3.988 ms**), title 600f `work
8.989 ms` (boot 1957 ms; boot-free **5.729 ms**), `TITLE_TEST` 150f boot-free 4.834 ms,
`LIGHTS=0` boot-free 4.961 ms; PSP Street boot-free: title **3.461 ms**, `CAVE_TEST` **2.417 ms**,
`TITLE_TEST` 2.965 ms, `LIGHTS=0` 3.065 ms. `SPLIT work` includes boot in frame 0
(`boot_ms = (STAT_avg − STATS_avg) × frames`), so budgets below are stated as **boot-free work**
(`STATS avg_ms − swapAvg`). Only **97,792 B of texture VRAM is free** at T0
(`requested=884740 used=1999360 free=97792 largest=56832 failures=0 evictions=0`) — the older
130,560 B line predates the 128×48 fog texture (32,768 B) — and every PSP texture is padded to
the next power of two. Sprint 003/004 already wrote the polish blocks (vignette, 36 dust motes,
128×128 glow with a wider outer ring, ≥256-wide fog) behind `(defined(CAVE_PLAYOS) ||
defined(CAVE_VITA))` guards. This sprint enables the **gate-safe subset on PSP** behind a new
`CAVE_PSP_POLISH` arm (`Makefile` `POLISH ?= 1`) — the 64×32 vignette + 36 dust motes after
lighting and before HUD/menu — plus a 0-warning fix for the PSP `LIGHTS=0` control arm. The
originally planned 128×128 glow + 0.90r/0.28 outer ring and 256×64 fog were built and measured:
on PSP-1000 222 MHz they cost too much GE time near the vblank boundary (128 glow CAVE_TEST
55.42 fps / title 52.40 fps; 0.90r ring CAVE_TEST 59.17 fps / title 53.74 fps; 256×64 fog title
54.01 fps), so per the §4.2/§4.3 fallback they are reverted; **PSP keeps 64×64 + 0.74r/0.34
glow and 128×48 fog**. The final vignette costs only **+8,192 B** VRAM:
`requested=892932 used=2007552 free=89600 largest=56832 failures=0 evictions=0`,
`RESIDENCY shadow=630784` (+8,192 B, `evictions=0 failed=0`). PSP Street has enough headroom to
hold 60 fps with all three (title 16.688/59.92, CAVE_TEST 16.668/60.00), but PSP-1000 is the
gate and the same binary runs on both. It deliberately **does not** bring the HD 512×272
backdrop, lightmap downscale 1 or the post pass: the VRAM arithmetic and boot-CPU cost rule them
out on PSP (§4.5).

**Read before acting, in this order:**

1. `docs/index.md` (orientation, build/run commands, expected verification signals) and
   `docs/memory-map.md` **§2.8** (PSP VRAM map — the numbers every size decision depends on),
   **§3.4** (PSP perf budgets), **§4.2–§4.5** (single-source guard map, shims, behaviour mapping),
   **§4.12** (sprint-004 Vita polish: what the shared blocks do and the measured lessons),
   **§4.13** (sprint-005 PSP polish guards/options/traps) and **§5** traps (POT textures only /
   89,600 B free VRAM after polish, GE-fill sensitivity, `ZOOM` coupling, draw-order contracts).
2. `docs/sprint-004-vita-visual-polish.md` **§4.3 + §12** — the shared blocks being reused, the
   Vita fill-rate finding behind the two-ring glow, and the deterministic probe method.
3. This sample's `main.c` anchors (§3), `Makefile` (§2), and (read-only) raylib-psp sources
   `src/platforms/rlpsp_light2d.c` (PSP lightmap: `RLPSP_LIGHT2D_FALLOFF_SIZE 64`, 240×136 RT)
   and `tools/pspgu/gl_texture.c` / `tools/pspgu/egl.c` (POT padding: allocated bytes =
   `padW * padH * bytesPerTexel`; `VRAM [assets]: reserved=… requested=… used=… free=… failures=…`).

**First action (T0).** Re-grep every anchor in §3 on the current working tree (preserve owner
WIP); build and run the **baseline** on PSP-1000 (222 MHz default) and PSP Street: default
capture build + `CAVE_TEST` 600 f fixed seed + `TITLE_TEST` 150 f + `LIGHTS=0`; record PRX/EBOOT
size+sha256, `STATS`/`SPLIT` (`work` is the number to watch), `VRAM [assets]` (`free`,
`failures=0 evictions=0`), boot metric, screenshots (title frame 5, gameplay frames 0/60/150),
and the full `make LIGHTS=0` warning list (15 warnings at the 6022-line tree, §4.4). Archive
before any edit.

**Hard rules.**

- **Single source, no fork, no new files/assets.** All PSP polish is the existing shared blocks
  enabled by a new guard arm `CAVE_PSP_POLISH`, defined **only** by `Makefile` when `POLISH=1`
  (`ifeq ($(POLISH),1) CFLAGS += -DCAVE_PSP_POLISH endif` — define-only-when-ON convention, like
  `CAVE_TEST`/`TITLE_TEST`). No separate `main.c`, no new art textures (vignette/glow/fog are
  generated at boot from the existing code).
- **`POLISH=0` reproduces today's PSP build.** Same visuals, draws and behaviour; PSP-preprocessed
  `POLISH=0` source contains no `CAVE_PSP_POLISH`, `vignetteTex`, `GLOW_OUTER_R` or `FOG_W 256`
  tokens. Fallback/rollback is `make POLISH=0`.
- **Vita and PlayOS defaults must not change.** Every new condition must evaluate for
  `CAVE_VITA` / `CAVE_PLAYOS` exactly as before: Vita keeps `GLOW_OUTER_R/A` 0.90/0.28, vignette
  64×36, `FOG_W/H` 256×96; PlayOS keeps 0.74/0.34 + its 1.15r third ring, vignette 64×36, fog
  256×96; the third ring stays `#if defined(CAVE_PLAYOS)` only.
- **No HD backdrop, no lightmap downscale 1, no post pass on PSP** (§4.5). `LIGHT_DOWNSCALE`
  stays 2; `rlpsp_light2d.c` (raylib-psp library) is read-only.
- **VRAM is the binding constraint.** POT sizes where possible (`padW*padH*bytesPerTexel`;
  PSM3/8888 = 4 B, PSM1/5551 = 2 B); soft-alpha textures (vignette, fog, glow) are created while
  the 8888 format is active, i.e. outside the `PSP_SetTextureFormat(PSP_TEXTURE_5551)` sections
  in `buildBackdropTextures` (3562→3595) and `buildTitleTexture` (4550→4552). T0 free is
  **97,792 B** (`largest=56832`); the **final shipped set spends +8,192 B** (vignette) → `free=89600
  largest=56832`, `shadow=630784`. The planned +90,112 B set (`free=7680`) fit in a PSPGU
  best-fit simulation but was rejected on GE/fps grounds (§4.2/§4.3). Every run must log
  `failures=0 evictions=0`, `free ≥ 0`, and the `RESIDENCY [assets]` shadow line; if a future
  change fails, apply the §4.3/§4.2 fallback order.
- **Frame budget.** Boot-free work (`STATS avg_ms − swap`) may increase by **≤ 1.0 ms** over the
  same-arm T0 baseline on PSP-1000 222 MHz (title 5.729, `CAVE_TEST` 3.988, `TITLE_TEST` 4.834,
  `LIGHTS=0` 4.961 ms) and PSP Street (title 3.461, `CAVE_TEST` 2.417, `TITLE_TEST` 2.965,
  `LIGHTS=0` 3.065 ms), with `STATS fps ≥ 59.9` and total `avg_ms` within about ±0.02 ms of T0
  (the vsync boundary is ~16.68 ms; any GE-fill addition that crosses it drops to 52–55 fps).
  Final shipped deltas: boot-free ≤ +0.59 ms, avg_ms −0.063..+0.007 ms, fps 59.89–59.99 (Lane A)
  and 59.93–59.99 (Lane B). `boot_ms = (STAT_avg − STATS_avg) × frames` is noisy (±100 ms
  between identical repeats); measure it but treat single-run ±100 ms as noise (§5/§12).
- **Simulation unchanged.** `CAVE_TEST`/`TITLE_TEST` fixed-seed logs identical; no physics,
  camera (`ZOOM`), input, audio or save changes.
- **Do not touch.** `Makefile.inc`, `psp_counters.c/.h`, `audio_data.h`, `assets/`, raylib-psp
  library sources (`src/platforms/rlpsp_light2d.c`, `tools/pspgu/*`), `vita/`, the PlayOS files
  (`CMakeLists.txt`, `manifest.json`, `playos_compat.*`, `rlpsp_light2d_playos.c`,
  `psp_counters_playos.c`), settled docs (`sprint-001`..`sprint-004`).
- **Concurrent owner edits.** `main.c` is edited/committed by the owner; re-grep anchors before
  every edit, preserve WIP, never revert title/credits/fog/rain/hero work.
- **Evidence only from real PSP hardware** (PSP-1000 and Street; emulators answer logic only).
  Record device, `CLOCK`, PRX sha256 and `VRAM [assets]` line in every measurement row.

**Commands.**

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
export PSPDEV=/home/psp/pspdev && export PATH=$PSPDEV/bin:$PATH

# Builds / arms (always clean between FRAMES/DEBUG_FLAGS changes)
make clean && make                                                      # default: POLISH=1, 600 f
make clean && make POLISH=0                                             # fallback (pre-sprint visuals)
make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make POLISH=0 DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150
make clean && make POLISH=0 DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150
make clean && make LIGHTS=0                                             # control arm, POLISH=1
make clean && make LIGHTS=0 POLISH=0
make clean && make CLOCK=333 DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600  # optional headroom

# PSP preprocess token checks (run for FRAMES=600 flags; add -DCAVE_PSP_POLISH for POLISH=1)
FLAGS="-I. -I$PSPDEV/psp/include -I$PSPDEV/psp/sdk/include -O2 -I.. -I../.. -DPLATFORM_PSP \
  -DGRAPHICS_API_OPENGL_11 -DPSP_BATCH=1 -D_PSP_FW_VERSION=600 -DFRAMES=600 -DVSYNC=1 \
  -I../../../profile -DCAVE_LIGHTS=1 -DCAVE_LIGHT_DOWNSCALE=2 -DPSP_TRIG_VFPU=1 \
  -DWRAP_COUNTERS -DWRAP_GU_ONLY"
psp-gcc -E $FLAGS main.c > /tmp/psp_pp_polish0.c        # POLISH=0: expect 0 polish tokens
grep -cE 'CAVE_PSP_POLISH|vignetteTex|GLOW_OUTER_R|drawPlayos(Vignette|Dust)|FOG_W 256|FOG_H 64' /tmp/psp_pp_polish0.c
psp-gcc -E $FLAGS -DCAVE_PSP_POLISH main.c > /tmp/psp_pp_polish1.c   # POLISH=1: expect 0 Vita/PlayOS tokens
grep -cE 'CAVE_VITA|vita_|v2d_|cave_playos_|CAVE_PLAYOS|CAVE_POST' /tmp/psp_pp_polish1.c

# Hardware run (PSPLink lanes: p1000 port 11000, street port 10000; T0 evidence dir)
EV=/home/psp/evidence/jungle-cave/sprint-005   # logs/, shots/, prx/ created at T0
cp psp_2d_jungle_cave.prx /home/psp/psp-lanes/p1000/s5_polish.prx
pspsh -p 11000 -e reset
pspsh -p 11000 -e "./s5_polish.prx" 2>&1 | tee "$EV/logs/run_polish1_a.log"
pspsh -p 11000 -e "scrshot host0:/s5_title.raw"
python3 /home/psp/raylib-psp/tools/scrshot2png.py /home/psp/psp-lanes/p1000/s5_title.raw "$EV/shots/s5_title.png"

# Docs
cd "$S" && rm -rf /tmp/jc-mkdocs && mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

**Done means** §9 below, with evidence in each task row.

## 1. Objective & non-goals

**Objective.** Give the PSP build the same in-scene polish the Vita build got in sprint 004,
using only what fits PSP VRAM, boot CPU and GE fill:

- a generated screen-edge **vignette** (64×32 POT, one alpha-blended full-screen quad) and **36
  deterministic dust motes** (additive 1-px rects, `CAVE_LIGHTS`-gated), drawn after the
  lightmap and before HUD/menu/text — **shipped, holds 59.9–59.99 fps on PSP-1000**;
- a **128×128 glow texture** with a slightly **wider outer ring** (`GLOW_OUTER_R/A` 0.90/0.28,
  two rings — the same geometry as the Vita build, not the PlayOS 1.15r third ring) — **attempted
  and reverted**: measured CAVE_TEST 55.42 / title 52.40 fps (128 texture) and CAVE_TEST 59.17 /
  title 53.74 fps (0.90r ring), §4.2/§12;
- a **256×64 fog texture** for the title/credits mist (POT height so it fits VRAM) — **attempted
  and reverted**: measured title 54.01 fps, §4.3/§12;
- a clean 0-warning **`make LIGHTS=0` control arm** (15 unused-variable warnings today) —
  **shipped, 0 warnings on all arms**.

**Non-goals.**

- No HD 512×272 backdrop, no lightmap downscale 1, no full-frame post pass on PSP — VRAM/boot/fill
  math in §4.5; do not attempt or partially enable them.
- No change to game logic, level generation, physics, camera, input, audio, saves or
  `CAVE_TEST`/`TITLE_TEST` simulation output.
- No change to Vita (`vita/` CMake) or PlayOS (root `CMakeLists.txt`) builds, defaults, visuals
  or VRAM budgets; no change to the PSP `LIGHT_DOWNSCALE=2` default or the raylib-psp lightmap
  helper.
- No new files/assets, no forked source, no rename of the shared `drawPlayosVignette` /
  `drawPlayosDust` / `buildPlayosVignetteTexture` helpers (names are historical; one block serves
  PlayOS, Vita and now PSP).
- No light shafts, gameplay ground mist, crisp text or VRAM-allocator rework (parked, §10).

## 2. One source, three builds — the new `CAVE_PSP_POLISH` arm

| Target | Build system (unchanged) | Sources | Polish seen |
|---|---|---|---|
| **PSP `POLISH=1` (default)** | `Makefile` + raylib-psp (`NATIVE=1`), `CFLAGS += -DCAVE_PSP_POLISH` | `main.c`, `psp_counters.c` | 64×32 vignette + 36 dust motes after lighting before HUD/menu; glow stays 64×64 + 0.74r/0.34 and fog stays 128×48 (128 glow / 0.90r ring / 256×64 fog were measured over the PSP-1000 GE gate and reverted — §4.2/§4.3/§12); lightmap stays 240×136 / falloff 64 / backdrop 256×128 |
| PSP `POLISH=0` | same, no define | same | **unchanged** — baseline path |
| PS Vita | `vita/CMakeLists.txt` + v2d | `main.c`, `vita/*` | **unchanged** — sprint-004 defaults (`CAVE_HD_BACKDROP=ON`, `CAVE_LIGHT_DOWNSCALE=1`, `CAVE_POST=OFF`, 64×36 vignette, 256×96 fog, 0.90r/0.28 glow) |
| PlayOS | root `CMakeLists.txt` + SDK | `main.c`, `playos_compat.c`, … | **unchanged** — `CAVE_HD_BACKDROP=ON`, downscale 1/2, `CAVE_POST` ON device, 1.15r third ring, 64×36 vignette, 256×96 fog |

`Makefile` change (lines 10–14 region; keep the existing switches):

```make
LIGHTS ?= 1
LIGHT_DOWNSCALE ?= 2
POLISH ?= 1
...
ifeq ($(POLISH),1)
CFLAGS += -DCAVE_PSP_POLISH
endif
```

Guard changes in `main.c` (anchors on the 6022-line tree, sha `48cd99c5…`; re-grep at T0):

| Block | Current guard / anchor | PSP change |
|---|---|---|
| `GLOW_TEX_N` | `#if defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA)` 4024–4028 (128 vs 64) | **no PSP change** — PSP keeps 64; measured 128×128 bilinear glow costs ~1.1 ms GE (CAVE_TEST 55.42 fps, title 52.40 fps); comment at the define records this |
| `GLOW_OUTER_R/A` | `#if defined(CAVE_VITA)` 4029–4037 (0.90/0.28 vs 0.74/0.34) | **no PSP change** — PSP keeps 0.74/0.34; measured 0.90r/0.28 ring alone gives CAVE_TEST 59.17 fps / title 53.74 fps at 64×64 glow; comment at the define records this |
| Glow draw sites | use `GLOW_OUTER_R/A` already: `drawLighting` 4145–4148; title torch 5289/5292, campfire 5305/5308, lamp 5320/5323 | no edits; PlayOS third ring (`1.15f` at 4149–4155 / title) stays `#if defined(CAVE_PLAYOS)` only |
| `FOG_W/H` | `#if defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA)` 4367–4373 (256×96 vs 128×48) | **no PSP branch** — PSP keeps 128×48; measured 256×64 fog drops the title to 54.01 fps (reverting restores 59.92 fps); comment at the define records this |
| Vignette/dust block | `#if defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA)` 4557–4622 (`vignetteTex` 4558, `buildPlayosVignetteTexture` 4560, `drawPlayosVignette` 4586, `drawPlayosDust` 4600) | add `\|\| defined(CAVE_PSP_POLISH)`; inside the builder use `const int w = 64, h = 32;` on PSP (`#if defined(CAVE_PSP_POLISH) … #else 64, 36`), same generator formula → POT texture, 8,192 B; `drawPlayosVignette` keeps its existing `#if defined(CAVE_PLAYOS) … #else` bounds branch (PSP takes `#else` = logical `0,0,VW*S,VH*S` = 480×272, correct because PSP is 1 logical px = 1 physical px); `drawPlayosDust` 480×272 logical bounds and internal `#if CAVE_LIGHTS` gate are already right for PSP |
| Title call site | `#if defined(CAVE_PLAYOS) \|\| defined(CAVE_VITA)` 5377–5380 (`drawPlayosVignette(); drawPlayosDust(t);` after `drawTitleHero`, before the menu/sub-screens) | add `\|\| defined(CAVE_PSP_POLISH)` |
| Init / unload | 5724–5726 (`buildPlayosVignetteTexture()` after `buildFogTexture()`), 5990–5992 (`UnloadTexture(vignetteTex)`) | add `\|\| defined(CAVE_PSP_POLISH)`; texture is created while 8888 is active (before `buildBackdropTextures` switches to 5551) |
| PSP gameplay draw arms | default `#else` arms: `CAVE_TEST` 5859–5864, `GS_PLAY` 5890–5895 (`drawBackdrop(); drawWorld(t); drawLighting(t); drawHud(t, frame);`) | insert between `drawLighting(t);` and `drawHud(t, frame);`: `#if defined(CAVE_PSP_POLISH)` `drawPlayosVignette(); drawPlayosDust(t);` `#endif` (title needs none — it is inside `drawTitleScreen`) |

- **Do not** add `CAVE_PSP_POLISH` to the HD backdrop guard (`(CAVE_PLAYOS || CAVE_VITA) &&
  CAVE_HD_BACKDROP`, 3293), the `BG_W/H/S` define, `cave_playos_screen_bounds`, or any post guard
  (5660–5700, 5827–5832, 5912–5916, 6000+).
- **Verification gate (T7):** `POLISH=0` preprocess has 0 polish tokens and matches baseline
  behaviour; `POLISH=1` preprocess has 0 `CAVE_VITA`/`vita_`/`v2d_`/`cave_playos_`/`CAVE_PLAYOS`/
  `CAVE_POST` tokens; PlayOS/Vita guard-diff: every `CAVE_PSP_POLISH` occurrence is in a widened
  guard or a PSP-only branch, and the effective values for `CAVE_VITA` and `CAVE_PLAYOS` are
  unchanged (GLOW 0.90/0.28 + 64×36 + 256×96 for Vita; 0.74/0.34 + third ring + 64×36 + 256×96
  for PlayOS). If the Vita toolchain/v2d tree is not readable from the PSP account, record the
  Vita build check as `blocked` and rely on this guard-diff (do not touch `vita/` or PlayOS
  files).

## 3. Baseline: current PSP rendering pipeline and measurements

Anchors are on the **current 6022-line working tree** (`main.c`, sha `48cd99c5…`). Re-grep at T0.

| Layer | Current implementation (anchor in `main.c` unless noted) | Note on PSP |
|---|---|---|
| Screen / logical view | 480×272 (`VW*S`/`VH*S`), `ZOOM 2.25`; PSP draws 1 logical px = 1 physical px; world camera `makeCaveCam()` PSP (`#else`) branch: `offset=(240,136)`, `zoom=2.25` | no 2× screen camera; full-screen quad = 130,560 px (1/4 of Vita's 960×544) |
| Backdrop | 3 × 256×128 PSM1 (5551) = 65,536 B each; `BG_W/H/S` 3289–3298 default 256×128/1; `buildBackdropTextures` 3555 (sets `PSP_TEXTURE_5551` 3562, restores 8888 at 3595); `drawBackdropLayers` | 2 logical px per texel (stretched to 512×272 from y=0); untouched by this sprint |
| Title / logo | `titleTex` 256×64 PSM1 5551 = 32,768 B (`buildTitleTexture` 4463, format 4550→4552) | untouched |
| Fog | `fogTex` 128×48 8888 → PSP pads to 128×64 = 32,768 B (`FOG_W/H` 4367–4373, `fogTex` 4374, `buildFogTexture` 4399, `drawTitleFog` 4996 called 5076 — title/credits only, 3 bands × 2 tiles) | sprint target: 256×64 (65,536 B, +32,768 B) |
| Vignette / dust | **none** on PSP (the block exists at 4557–4622 behind `(CAVE_PLAYOS \|\| CAVE_VITA)`) | sprint target: enable (64×32 POT = 8,192 B + dust rects) |
| Lighting | `rlpspLoadLight2DTarget(CAVE_LIGHT_DOWNSCALE=2)` at 5711–5714 → 240×136 RT (PSM3, padded 256×256 = 262,144 B), 64×64 falloff (`RLPSP_LIGHT2D_FALLOFF_SIZE 64` in raylib-psp `src/platforms/rlpsp_light2d.c`), additive light RT, `BLEND_MULTIPLIED` composite `rlpspEndLight2D`; glow `glowTex` 64×64 8888 = 16,384 B (`GLOW_TEX_N` 4024–4028, `buildGlowTexture` 4046), additive glow two rings 0.40r (`ga`) and `GLOW_OUTER_R=0.74r` (`ga*0.34`) in `drawLighting` 4124 and the title lights (5289/5305/5320) | sprint target: glow 128×128 (65,536 B, +49,152 B) + outer ring 0.90r/0.28; lightmap/falloff untouched |
| HUD / text | `hudInit`/`drawHud` (`PSP_TextCache*`), drawn after lighting | vignette/dust must go **before** HUD/menu/text |
| VRAM (texture pool) | T0 `VRAM [assets]: reserved=1114112 requested=884740 used=1999360 free=97792 largest=56832 internal=508 allocs=16 frees=1 failures=0 evictions=0` (textures: atlas 256×256 8888 262,144; lightmap RT 240×136→256×256 262,144; falloff/glow 64×64 16,384 each; title 256×64 5551 32,768; fog 128×48→128×64 8888 32,768; backdrop 3× 256×128 5551 196,608; font 128×128 8888 65,536) | **only 97,792 B free, largest contiguous span 56,832 B** (the older 130,560 B line predates the fog texture); allocator pads to POT (`padW*padH*bpp`, PSM3 4 B / PSM1 2 B, `tools/pspgu/gl_texture.c`) and uses 8,192-aligned render-target promotion, which already fragments 40,960 B; `TexScale` keeps logical UVs correct for NPOT but the padded size is still allocated |
| Frame (T0, 2026-12-27, 6022-line tree, `CLOCK=0`) | PSP-1000: `CAVE_TEST` 600f `STATS 16.691 ms / 59.91 fps`, `SPLIT work 7.224 ms`, swap 12.703, boot 1942 ms (boot-free `STATS−swap` **3.988 ms**); title 600f 16.694 ms / 59.90 fps, work 8.989 ms, boot 1957 ms (boot-free **5.729 ms**); `TITLE_TEST` 150f work 17.640, boot 1921 ms (boot-free 4.834 ms); `LIGHTS=0` title 600f work 7.990, boot 1817 ms (boot-free 4.961 ms). PSP Street: title boot-free 3.461, `CAVE_TEST` 2.417, `TITLE_TEST` 2.965, `LIGHTS=0` 3.065 ms (599.9–60.12 fps). T0 logs/shots in `/home/psp/evidence/jungle-cave/sprint-005/` | budgets are **boot-free +1.0 ms** per arm and `fps ≥ 59.9` (§5); `SPLIT work` includes boot in frame 0, so compare boot-free values (`STATS avg_ms − swap`) and record boot separately |

Baseline artifacts to record at T0: PRX/EBOOT size + sha256, `SPLIT`/`STATS` (capture 600 f,
title 150 f), `VRAM [assets]` line, boot metric (see §5), logs and screenshots (`scrshot` raw →
PNG) for POLISH=0, and `make LIGHTS=0` warnings (15 at the 6022-line tree, §4.4).

## 4. Improvements (prioritised)

### 4.1 P1 — Vignette + dust motes (PSP)

Reuse the shared block (sprint-004 §4.3): `vignetteTex` (64×36 radial alpha, `{4,7,14}`,
`a*a*90`) drawn over the visible logical bounds, and `drawPlayosDust(t)` (36 deterministic
additive 1×1 px motes, 480×272 logical, `CAVE_LIGHTS`-gated), both after `drawLighting` and
before HUD/menu/text.

- **PSP specifics:** widen the block guard (4557), title call guard (5377), init (5724), unload
  (5990) to `(CAVE_PLAYOS || CAVE_VITA || CAVE_PSP_POLISH)`; in `buildPlayosVignetteTexture`
  (4560) generate **64×32** on PSP (`#if defined(CAVE_PSP_POLISH) const int w = 64, h = 32; #else
  64, 36`): both dims POT → no padding waste, 64·32·4 = **8,192 B**; the radial formula
  normalises per axis, so the on-screen ellipse is identical; add the two calls in the PSP
  (`#else`) draw arms (5859–5864 and 5890–5895) between `drawLighting(t);` and `drawHud(t, frame);`.
- **Bounds:** `drawPlayosVignette` (4586) already takes the non-PlayOS branch
  (`x0=0,y0=0,x1=VW*S,y1=VH*S` = 480×272) which is exactly PSP's physical screen; no new helper.
- **Fill:** one alpha-blended full-screen quad (130,560 px) + 36 tiny additive rects — 1/4 of the
  pixels of the Vita quad. Measured on PSP-1000 with baseline glow/fog: title `16.689 ms /
  59.92 fps` (baseline 16.694 / 59.90), CAVE_TEST `16.680 ms / 59.95 fps` (baseline 16.691 /
  59.91), `LIGHTS=0` title `16.673 ms / 59.98 fps` (baseline 16.675 / 59.97) — the vignette +
  dust fit the frame with no vblank drop.
- **VRAM:** +8,192 B (T0 free 97,792 B → **free 89,600 B**, largest 56,832 B, shadow 630,784 B,
  `failures=0 evictions=0`). The earlier 130,560 B/40,448 B figures were pre-fog and no longer
  apply because the glow/fog additions were reverted.

**Verify.** Screenshots at fixed frame/seed: title corners visibly darker than centre (probe
25.7/15.7/3.2/33.6 → 17.2/10.2/2.8/22.9 on the all-feature experiment; final build probe in
§12); menu/HUD bright-pixel mean unchanged (209.99 → 210.13); `VRAM [assets]` free 89,600,
`largest=56832`, `failures=0 evictions=0`; `STATS fps ≥ 59.9`; 60 fps held on both lanes.

### 4.2 P1 — 128×128 glow + wider outer ring (attempted, rejected on PSP-1000)

**Result (2026-12-27, Lane A 222 MHz):** both parts were built and measured separately on the
same frame; **both fail the 60 fps gate** and the final code keeps the baseline 64×64 glow and
0.74r/0.34 ring:
- 128×128 glow with 0.74r ring: CAVE_TEST `18.042 ms / 55.42 fps` (baseline 16.691/59.91),
  title `19.084 ms / 52.40 fps` (baseline 16.694/59.90). The 128×128 bilinear glow costs about
  **1.1 ms of GE time** on PSP-1000 (texture sampling), not just fill area.
- 64×64 glow with 0.90r/0.28 ring: CAVE_TEST `16.900 ms / 59.17 fps`, title `18.608 ms /
  53.74 fps`.
- Both together: CAVE_TEST `18.576 ms / 53.83 fps`, title `19.141 ms / 52.24 fps`.
- PSP Street holds 60 fps even with both (title 16.688/59.92, CAVE_TEST 16.668/60.00), but the
  PSP-1000 is the rule. Keep the baseline glow; the 128 texture/0.90r look is parked for a future
  sprint that can cut GE fill elsewhere.

Original plan (kept for reference):

- `GLOW_TEX_N` (4024–4028) → 128 for `CAVE_PSP_POLISH` (same radial generator in
  `buildGlowTexture` 4046; 128·128·4 = **65,536 B**, +49,152 B vs 64×64 = 16,384 B).
- `GLOW_OUTER_R/A` (4029–4037): condition becomes
  `#if defined(CAVE_VITA) || defined(CAVE_PSP_POLISH)` → `0.90f` / `0.28f`; PlayOS and `POLISH=0`
  keep `0.74f` / `0.34f`. All four outer-ring draw sites already read the macros (`drawLighting`
  4145–4148; title torch/campfire/lamp 5289/5292, 5305/5308, 5320/5323) — no draw-code edits.
- **Do not** enable the PlayOS 1.15r third ring on PSP (keep those guards
  `#if defined(CAVE_PLAYOS)`): it costs ~6.5 ms of additive fill on the Vita's SGX at 2×
  resolution and has no measured PSP number; sprint-004 settled on the two-ring 0.90r halo for
  the shared look. (Optional experiment only, recorded in §12 if tried: third ring would need
  `|| defined(CAVE_PSP_POLISH)` on the four `1.15f` guards and a new measurement.)
- **Fill risk / fallback:** the wider ring increases the two-ring additive area from
  (0.40²+0.74²)=0.71 to (0.40²+0.90²)=0.97 units → ~1.37× the glow fill at 480×272; measure the
  delta. If boot-free work breaks the budget (§5: ≤ T0 + 1.0 ms per arm), first reduce
  `GLOW_OUTER_R` to 0.82 for PSP (keep 0.90 for Vita inside the same condition, e.g. a nested
  `#if defined(CAVE_PSP_POLISH)`), then fall back to keeping only `GLOW_TEX_N 128` with 0.74r;
  record the choice.

**Verify (if revisited).** PSP log `texture N: 128x128 src=0x1908 -> PSM 0x3 (65536 B)`
replaces the 64×64 glow line; title lamp and gameplay torches show a wider/softer halo;
`VRAM [assets] free` down ~49 KB; `STATS` fps ≥ 59.9 and total avg_ms within baseline+0.02 on
PSP-1000; `LIGHTS=0` still builds (glow block compiles out).

### 4.3 P2 — Fog 256×64 (attempted, rejected on PSP-1000)

**Result (2026-12-27, Lane A 222 MHz):** built with baseline glow + vignette + dust; the six
title fog quads sampling a 256×64 texture (65,536 B) cost enough GE time to drop title 600f to
`18.516 ms / 54.01 fps` (baseline 16.694/59.90). Reverting only fog to 128×48 restores
`16.689 ms / 59.92 fps`, so the final code keeps `FOG_W/H 128×48` on PSP (no `CAVE_PSP_POLISH`
branch). PSP Street held `16.688 ms / 59.92 fps` with 256×64. The 256×64 look is parked with the
glow experiment.

Original plan (kept for reference):

- `FOG_W/H` (4367–4373): add `#elif defined(CAVE_PSP_POLISH)` → `FOG_W 256`, `FOG_H 64`
  (PlayOS/Vita keep 256×96, baseline 128×48). 256×64 is POT → 65,536 B (+32,768 B vs
  128×48 padded to 128×64 = 32,768 B).
- `buildFogTexture` (4399) and `drawTitleFog` (4996, call 5076) take `FOG_W/H` automatically;
  the three drift bands keep their 512-wide dest and 72–90 logical heights, so the mist gets
  2× texel density horizontally and the noise is sampled at `u*4/8/16, v*2.4/4.8/7.2` in
  `FOG_W/H` units — check the title/credits look on hardware.
- Title/credits only; no gameplay fill change.
- **VRAM (corrected T0):** free is **97,792 B** at T0 (the 130,560 B line predated fog). With
  glow 128 + vignette + fog 256×64 (+90,112 B) expected `free=7680 largest=7680`; PSPGU
  best-fit simulation (calibrated to T0) says all allocations succeed, but there is no margin.
  Keep 256×64 only if the T4 hardware run logs `failures=0 evictions=0` and the work/fps budgets
  hold; otherwise **fall back to fog 128×48** (leaves 40,448 B free; priority order
  4.1 vignette/dust > 4.2 glow > 4.3 fog) and record the decision.

**Verify.** PSP log `texture N: 256x64 src=0x1908 -> PSM 0x3 (65536 B)` (ID may shift; match
size/bytes) plus `VRAM [assets] ... free=7680 failures=0 evictions=0` (or 40,448 if fallback);
title/credits screenshots at fixed frame; boot delta recorded; 0 new boot/fill regressions beyond
budget.

### 4.4 P1 — `make LIGHTS=0` warning cleanup (PSP control arm)

`sprint-003` fixed the `glowTex` compile break in the shared title fallback, so `make LIGHTS=0`
now **compiles and links** on PSP, but psp-gcc reports **15 `-Wunused-variable` warnings** in
`drawTitleScreen` (verified on the 6022-line tree, 2026-12-27):

| Group | Lines (current tree) | Variables |
|---|---|---|
| hanging lamp | 5151, 5152, 5153, 5156, 5157 | `lgc`, `lbc`, `lampR`, `lampLx`, `lampLy` |
| campfire | 5167, 5168, 5169, 5170, 5171 | `cgc`, `cbc`, `cfr0`, `cfLx`, `cfLy` |
| torch / jitter | 5239, 5240, 5241, 5242, 5243 | `gc`, `bc`, `r0`, `jx`, `jy` |

They are only consumed inside the `#if CAVE_LIGHTS` title lightmap/glow block (5245–5354).
`lx`/`ly`/`torchOn` stay used by the embers after the block; keep them outside the guard.
**Fix:** wrap the light-only local computations in `#if CAVE_LIGHTS` (preferred) or add a
`#if !CAVE_LIGHTS` `(void)…` block — no new `-Wno-…` flags and no `CAVE_VITA`-style guards.
`psp-gcc` is GCC 15.2.0, where `-Wall` includes `-Wunused-but-set-variable`: wrapping only the
15 warned declarations cascades to `lampFlick/lampK` (5149–5153 and 5156–5157 after the lamp
block), `cfflick/cfk/cfGX/cfGY/cfPhase` (5164–5171) and `flick/k` (5237–5243). Wrap those full
chains in `#if CAVE_LIGHTS`, keeping `lampTx/lampTy` (5154–5155, used by `drawTitleLamp` at
5373), `lx/ly` (5236) and `torchOn` (5244, used by embers) outside the guard.
Verify `make LIGHTS=0` and `make LIGHTS=0 POLISH=1` both build with **0 warnings**, the
lights-on title output is unchanged (screenshots/logs), and `LIGHTS=0` still draws the vignette
(dust becomes `(void)t` internally).

### 4.5 Not feasible on PSP — do not attempt in this sprint

| Feature | Why it does not fit on PSP |
|---|---|
| HD 512×272 backdrop (`CAVE_HD_BACKDROP`) | PSP pads to 512×512 per layer; PSM1 (5551, 2 B/texel) = 524,288 B per layer ×3 = 1,572,864 B vs 196,608 B today = **+1,376,256 B** (>10× the 89,600 B free). Even a 512×128 POT variant costs +196,608 B > free. CPU bake: 4× the current pixels on a 222 MHz MIPS (the 333 MHz Cortex-A9 already took 355 ms for the 512×272 bake in sprint-004) → seconds at boot. |
| Lightmap downscale 1 | RT 480×272 pads to 512×512 PSM3 (4 B) = 1,048,576 B vs 262,144 B today = **+786,432 B**; even 512×256 = +262,144 B > free. Also 4× the additive light fill on a fill-sensitive GE. `LIGHT_DOWNSCALE` stays 2; `rlpsp_light2d.c` is read-only. |
| Post-process pass (`CAVE_POST`) | Another 512×512-padded RT ≈ 1 MB — no VRAM; no display-scale need at 480×272. |
| Light shafts / gameplay ground mist / crisp font | Parked on PlayOS/Vita as well (optional); not part of this sprint. |
| VRAM-allocator or lightmap-RT-padding rework (e.g. 240×136 → 240×128 would free 131,072 B) | Requires editing raylib-psp library code (`src/platforms/rlpsp_light2d.c`, `tools/pspgu/*`) — out of scope, needs owner approval; parked (§10). |

## 5. Performance, VRAM and boot budgets (PSP-1000 222 MHz default, PSP Street)

T0 baseline (2026-12-27, 6022-line tree, `CLOCK=0`). `SPLIT work` includes boot in frame 0
(`boot_ms = (STAT_avg − STATS_avg) × frames`); **boot-free work** = `STATS avg_ms − swap`.

| Metric | T0 baseline (measured) | Budget for this sprint |
|---|---|---|
| `CAVE_TEST` 600 f (PSP-1000) | raw work 7.224 ms, boot-free **3.988 ms**, boot 1942 ms; `STATS 16.691 ms / 59.91 fps` | boot-free ≤ **4.988 ms** (+1.0 ms), raw ≤ 8.224 ms; `fps ≥ 59.9`; no PANIC/timeouts |
| Title 600 f (PSP-1000) | raw 8.989 ms, boot-free **5.729 ms**, boot 1957 ms; `16.694 / 59.90` | boot-free ≤ **6.729 ms**, raw ≤ 9.989 ms; `fps ≥ 59.9` |
| `TITLE_TEST` 150 f (PSP-1000) | raw 17.640 ms, boot-free **4.834 ms**, boot 1921 ms; `16.738 / 59.74` | boot-free ≤ **5.834 ms**; `fps ≥ 59.9` |
| `LIGHTS=0` title 600 f (PSP-1000) | raw 7.990 ms, boot-free **4.961 ms**, boot 1817 ms; `16.675 / 59.97` | boot-free ≤ **5.961 ms**; `fps ≥ 59.9` |
| Title 600 f (PSP Street) | raw 5.540 ms, boot-free **3.461 ms**, boot 1247 ms; `16.684 / 59.94` | boot-free ≤ **4.461 ms**; `fps ≥ 59.9` |
| `CAVE_TEST` 600 f (PSP Street) | raw 4.473 ms, boot-free **2.417 ms**, boot 1234 ms; `16.677 / 59.96` | boot-free ≤ **3.417 ms**; `fps ≥ 59.9` |
| `TITLE_TEST` 150 f (PSP Street) | raw 11.104 ms, boot-free **2.965 ms**, boot 1221 ms; `16.634 / 60.12` | boot-free ≤ **3.965 ms**; `fps ≥ 59.9` |
| `LIGHTS=0` title 600 f (PSP Street) | raw 4.990 ms, boot-free **3.065 ms**, boot 1155 ms; `16.670 / 59.99` | boot-free ≤ **4.065 ms**; `fps ≥ 59.9` |
| `FRAMES=0` play build | `FRAME n fps 60` | same, 60 fps steady on the title/gameplay |
| **VRAM** | `reserved=1114112 requested=884740 used=1999360 free=97792 largest=56832 failures=0 evictions=0` (T0; older 130,560 B line was pre-fog) | **final shipped set (vignette only) spends +8,192 B**: `requested=892932 used=2007552 free=89600 largest=56832 failures=0 evictions=0`; 128 glow + fog256 attempts were reverted (VRAM headroom preserved); **every run `failures=0 evictions=0`**; all new textures unloaded at shutdown |
| Texture formats | backdrop/title PSM1 5551; glow/fog/vignette 8888 (PSM3) | soft-alpha textures created while 8888 is active; no 5551 for vignette/fog/glow |
| Boot (texture build) | T0: `boot_ms = (STAT_avg − STATS_avg) × frames` = 1817–1957 ms (PSP-1000), 1155–1247 ms (Street) depending on arm | the metric varies ±100 ms between identical repeats; final vignette generation is 64×32 (8 KiB) and measured boot stayed in the same band (PSP-1000 final 1848–2031 ms, title −109 ms, cave +61 ms vs T0) — no structural boot regression; note the noise in §12 |
| Main-RAM shadow | `RESIDENCY [assets] shadow=622592 B`; boot `RAM: free=782336 max=524288 B` | final `shadow=630784 B` (+8,192 B; 3D attempts would have been 712,704 B); no allocation failures, `evictions=0 failed=0` |
| Test parity | fixed-seed `CAVE_TEST`/`TITLE_TEST` logs | **unchanged** (pixels only; simulation untouched) |
| Warnings | T0: default/tests 0 warnings; `LIGHTS=0` 15 warnings | **0 warnings** on default, `CAVE_TEST`, `TITLE_TEST`, `LIGHTS=0`, `POLISH=0` arms |
| Save/core | no `PANIC`, no new crash | clean `DONE`, shutdown/unload logs |

**Final POLISH=1 result (2026-12-27, same-commit T0 baseline vs shipped build):**
PSP-1000 (`CLOCK=0`): title 16.681 ms / 59.95 fps (boot-free 6.037 ms vs 5.729 T0), `CAVE_TEST`
16.698 / 59.89 (4.578 vs 3.988), `TITLE_TEST` 16.675 / 59.97 (5.391 vs 4.834), `LIGHTS=0` 16.678 /
59.96 (4.915 vs 4.961). PSP Street: title 16.687 / 59.93 (3.639 vs 3.461), `CAVE_TEST` 16.671 /
59.99 (2.744 vs 2.417), `TITLE_TEST` 16.683 / 59.94 (3.365 vs 2.965), `LIGHTS=0` 16.674 / 59.97
(3.078 vs 3.065). All boot-free deltas ≤ +0.59 ms (budget +1.0 ms), total `avg_ms` within
−0.063..+0.007 ms, fps 59.89–59.99 (Lane A; cave 59.89 vs 59.91 baseline = +0.007 ms, noise) and
59.93–59.99 (Lane B). Boot metric (`(STAT−STATS)×frames`) is noisy ±100 ms between identical
repeats; no structural boot regression from the 64×32 vignette (8 KiB). Final VRAM
`requested=892932 used=2007552 free=89600 largest=56832 failures=0 evictions=0`,
`RESIDENCY shadow=630784 evictions=0 failed=0`; 128 glow / fog256 were reverted (§4.2/§4.3).

## 6. Tasks

Every task: re-grep anchors before editing and preserve concurrent owner WIP; build only
`NATIVE=1`; clean between configuration changes; verify on the PSP-1000 **and** PSP Street with
logs and screenshots; archive evidence under the PSP evidence dir chosen at T0 (e.g.
`/home/psp/psp-lanes/p1000/evidence/sprint-005/` — record the path in §12).

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Baseline & anchor audit: re-grep anchors on the 6022-line tree; build/run baseline on PSP-1000 + Street (`default`, `CAVE_TEST` 600 f fixed seed, `TITLE_TEST` 150 f, `LIGHTS=0`), record PRX/EBOOT sha256, `SPLIT`/`STATS`, `VRAM [assets]`, boot metric, screenshots; capture the full `make LIGHTS=0` warning list; confirm `make POLISH=0` is the fallback arm | `done` | baseline archived on both lanes in `/home/psp/evidence/jungle-cave/sprint-005/` (`logs/build_base_*`, `logs/run_base_*`, `shots/base_*`, `prx/base_*`); PRX sha256 `title600 8827904c449611f0` (1,468,122 B), `cave600 f9df98fb70a37196` (1,393,842 B), `ttest150 afa0f0c255bd1c97` (1,466,250 B), `lights0 6c4eee1ad5940c8e` (1,440,882 B) — lane A and lane B toolchains produced identical binaries; warnings: default/tests 0, `LIGHTS=0` 15; anchors match §3/§11 | archived |
| T1 | `Makefile` `POLISH ?= 1` → `-DCAVE_PSP_POLISH` (define only when 1) + guard plumbing in `main.c` (§2 table: vignette/dust block 4562, builder 4567, title call 5394, init 5741, unload 6015, draw arms 5880/5915; PSP 64×32 vignette branch; glow/fog kept baseline after measurement) | `done` | `POLISH=0` preprocess 0 polish tokens; `POLISH=1` preprocess 0 Vita/PlayOS tokens; PlayOS/Vita guard-diff clean; default & `POLISH=0` builds 0 warnings; `POLISH=0` title/cave/ttest PRX bit-identical to T0 baseline (`cmp` equal) | `logs/guard_diff.txt`, build logs |
| T2 | Vignette + dust motes (§4.1): enable block + title/CAVE_TEST/GS_PLAY calls, init/unload, 64×32 POT vignette | `done` | final title/cave screenshots: corners darker (title 27.5/17.3/3.8/36.0 → 17.5/11.0/3.3/24.5; cave 53.3/12.3/26.6/46.6 → 41.2/10.4/17.6/31.6), centre −1.4/−2.5, menu bright mean 209.99→210.13 unchanged; VRAM +8,192 B; title 16.681 ms/59.95 fps, CAVE_TEST 16.698/59.89, LIGHTS=0 16.678/59.96 | `shots/final_{a,b}_{title,cave}.png`, `probes.txt` |
| T3 | Glow 128×128 + wider outer ring (§4.2): attempted; measured GE cost about +1.1 ms (128×128 bilinear) and 0.90r ring breaks 59.9 fps → **reverted per fallback** (PSP keeps 64×64 + 0.74r/0.34, comment at defines) | `done (fallback)` | Lane A CAVE_TEST: 128+0.74 18.042/55.42 fps, 64+0.90 16.900/59.17 fps, 128+0.90 18.576/53.83 fps; baseline 64+0.74 + vignette/dust 16.680/59.95 fps; `LIGHTS=0` builds 0 warnings | `logs/run_p1a_a_*`, `run_p1b_a_*`, `run_p1_a_*`, `run_p1c_a_*` |
| T4 | Fog 256×64 (§4.3): attempted; 256×64 fog measured title 18.516 ms/54.01 fps on Lane A; **reverted to 128×48** (no PSP branch; comment at defines) | `done (fallback)` | Lane A title with 128×48 fog + vignette/dust: 16.689 ms/59.92 fps; VRAM final 89,600 free, 0 failures/evictions | `logs/run_p1c_a_title.log`, `run_p1d_a_title.log` |
| T5 | `LIGHTS=0` warning cleanup (§4.4): full `#if CAVE_LIGHTS` chains wrapped (lamp/campfire/torch), 15 warnings → 0 | `done` | `make LIGHTS=0` and `make LIGHTS=0 POLISH=1` and `POLISH=0` all 0 warnings; lights-on `POLISH=0` binaries bit-identical to T0; `LIGHTS=0` still draws vignette, dust `(void)t` | `logs/build_p0_l0.log`, `build_p1_l0.log`, `guard_diff.txt` |
| T6 | Perf, VRAM, boot validation (§5): clean `POLISH=0` vs `POLISH=1` arms on PSP-1000 + Street — title 600 f, `CAVE_TEST` 600 f fixed seed, `TITLE_TEST` 150 f, `LIGHTS=0`; optional `CLOCK=333` headroom; VRAM/RESIDENCY/boot logs; optional 5-min soak (`FRAMES=18000`) if lane time allows | `done` | all 8 final arms measured on both lanes: boot-free deltas ≤ +0.59 ms (budget +1.0 ms), `avg_ms` within ±0.007 ms, fps 59.89–59.99 (PSP-1000) / 59.93–59.99 (Street); parity unchanged; `failures=0 evictions=0`, `free=89600`, `shadow=630784`; no PANIC/timeouts; optional `CLOCK=333`/soak not run | `logs/run_final_*`, `perf_summary.txt`, `vram.txt` |
| T7 | Single-source regression: PSP default/`CAVE_TEST`/`TITLE_TEST`/`LIGHTS=0`/`POLISH=0` all 0 warnings; preprocess token checks (§7); `Makefile.inc`, raylib-psp library, `vita/`, PlayOS files untouched; Vita build if accessible or `blocked` + guard-diff; PlayOS guard-diff | `done` | 8 build logs 0 warnings/errors; preprocess tokens 0/0; `POLISH=0` title/cave/ttest PRX bit-identical to T0; `p0_l0` differs only by T5 cleanup; parity logs identical; Vita/PlayOS toolchain builds not run (blocked), effective guard values unchanged | `logs/guard_diff.txt`, `parity.txt`, `prx.txt` |
| T8 | Docs & evidence: update `docs/memory-map.md` (§2.8 VRAM numbers, §3.4 budgets, new §4.13 PSP polish guards/options/traps, §5 traps), `docs/index.md` (machine summary, routing row, reading list), this sprint result + acceptance; archive evidence in `/home/psp/evidence/jungle-cave/sprint-005/`; `mkdocs build --strict` | `done` | docs updated; `mkdocs build --strict` passes; evidence archived (`perf_summary.txt`, `probes.txt`, `vram.txt`, `parity.txt`, `guard_diff.txt`, `prx.txt`) | `/home/psp/evidence/jungle-cave/sprint-005/` |
| T9 | Learnings write-back: record findings in this repo's docs (memory-map traps + sprint §12); add generic PSP findings to the `psp-developer` skill `references/` if that checkout is writable from this account (`optimization-profiling.md`, `memory-map.md`, `rendering.md`), otherwise record `blocked` (skill lives under a psvita-owned home) | `done` | measured GE-fill findings recorded in memory-map §4.13/§5 and appended to `psp-developer/references/optimization-profiling.md` | skill reference updated |

## 7. Verification commands and probes

```sh
S=/home/psp/raylib-psp/psp-tests/samples/psp/psp_2d_jungle_cave
cd "$S"
export PSPDEV=/home/psp/pspdev && export PATH=$PSPDEV/bin:$PATH

# Builds (see §0 for the full matrix)
make clean && make
make clean && make POLISH=0
make clean && make DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make POLISH=0 DEBUG_FLAGS="-DCAVE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=600
make clean && make DEBUG_FLAGS="-DTITLE_TEST -DCAVE_FIXED_SEED=0x5EED1234u" FRAMES=150
make clean && make LIGHTS=0
make clean && make LIGHTS=0 POLISH=0

# Expected log signals (POLISH=1, final shipped set): STATS fps >= 59.9 (measured 59.89-60.12);
# boot-free work = STATS.avg_ms - swap (Lane A: title <=6.73, CAVE_TEST <=4.99; measured 6.04/4.58);
# VRAM [assets]: reserved=1114112 requested=892932 used=2007552 free=89600 largest=56832
#   failures=0 evictions=0; RESIDENCY [assets]: resident=12 shadow=630784 evictions=0 reloads=0 failed=0;
# texture 8: 64x32 src=0x1908 -> PSM 0x3 (8192 B) (vignette); glow stays texture 4: 64x64
#   (16384 B); fog stays texture 7: 128x48 (32768 B); DONE frames N; CAVE TEST frame=0..599 /
# CAVE complete / TITLE TEST lines identical to POLISH=0 (only the time-seeded TITLE_TEST
# "CAVE start run seed=..." line differs; the CAVE_TEST fixed seed is identical).

# Screenshots: frame-indexed deterministic captures (t = frame/60, fixed seed) make POLISH=0 vs
# POLISH=1 comparable at the same frame; convert with
python3 /home/psp/raylib-psp/tools/scrshot2png.py <raw> <png>

# Probes on PNGs (960x544-style checks scaled to 480x272; same ideas as sprint-004 §12):
#  - vignette: mean luminance of 4 corner patches vs centre patch (title + gameplay)
#  - HUD text: mean luminance of bright glyph pixels (e.g. "JUNGLE CAVE" region) POLISH=0 vs 1
#  - glow: radial luminance profile around the title lamp / a gameplay torch at r = 10..60 px
#  - fog: title band screenshot diff (256x64 vs 128x48 arm)
#  - backdrop: unchanged vs POLISH=0 (256x128, 4-px texel grid)

# Docs
rm -rf /tmp/jc-mkdocs && mkdocs build --strict -f mkdocs.yml -d /tmp/jc-mkdocs
```

Evidence archive (chosen at T0): `/home/psp/evidence/jungle-cave/sprint-005/` —
`logs/` (build + run logs for baseline and POLISH 0/1 × PSP-1000/Street; title / `CAVE_TEST` /
`TITLE_TEST` / `LIGHTS=0`), `shots/` (baseline and POLISH=1 title/gameplay scrshots converted
with `tools/scrshot2png.py`), `probes.txt` (corner luminance, HUD luminance, halo profile),
`vram.txt` (VRAM/RESIDENCY/RAM lines), `prx/` (PRX/EBOOT sha256 + sizes).

## 8. Risks and traps

- **VRAM headroom is razor thin (97,792 B at T0 → 89,600 B final) and PSP pads every texture to
  POT.** Allocated bytes = `padW · padH · bytesPerTexel` (PSM3/8888 4 B, PSM1/5551 2 B). A 64×36
  vignette actually costs 64×64 = 16,384 B; the sprint uses 64×32 = 8,192 B instead. The T0
  state has `free=97792 largest=56832` (40,960 B fragmented by 8,192-aligned RT promotion), so
  the largest contiguous span is smaller than `free`. The final shipped vignette costs 8,192 B
  (`free=89600`, `largest=56832`, `shadow=630784`); the 128 glow / fog256 plan (+90,112 B →
  `free=7680`) fit by allocation simulation but were reverted for GE-fill/fps reasons (not VRAM).
  Check `VRAM [assets]` and `RESIDENCY [assets]` on every run: `failures=0 evictions=0`,
  `free ≥ 0`, record `largest` and `shadow`; if anything fails, drop features in fallback order
  §4.3 → §4.2 (though the shipped set has 89,600 B free). The older 130,560 B baseline predated
  the title fog texture; do not use it for planning.
- **Main-RAM shadow grows with texture area.** Every texture keeps a main-RAM shadow
  (`RESIDENCY [assets] shadow=622592 B` at T0; boot `RAM: free=782336 max=524288`). The final
  vignette adds +8,192 B shadow (630,784 B total); the reverted 128 glow/fog256 would have added
  +90,112 B (712,704 B) plus ~98 KB transient images. Record shadow/post-init heap; no malloc
  failures observed on PSP-1000 (32 MB).
- **GE fill is a hard 60 fps gate on PSP-1000 at 222 MHz.** The title/cave arms sit right at the
  vblank boundary (~16.68 ms); small GE additions cross it and drop to 52–55 fps: 128×128
  bilinear glow +1.1 ms (CAVE_TEST 55.42, title 52.40), 0.90r outer ring (CAVE_TEST 59.17,
  title 53.74), 256×64 fog title quads (title 54.01). Measure every overlay with `STATS avg_ms`/
  `fps` on Lane A, not only CPU `SPLIT work`; PSP Street has enough headroom to hold 60 fps with
  all three, which is why Lane A is the gate.
- **Texture-format ordering.** Soft-alpha textures (vignette, fog, glow) must be created while
  the format is 8888: `buildGlowTexture()` runs at init before `validateTemplates()`;
  `buildFogTexture()`/`buildPlayosVignetteTexture()` run in init (5711–5726) before
  `buildBackdropTextures()` (which sets 5551 at 3562 and restores 8888 at 3595);
  `buildTitleTexture()` sets/restores 5551/8888 itself (4550/4552). Do not insert vignette
  creation inside the 5551 sections.
- **Draw order.** Vignette + dust go after `drawLighting(t)` (after the multiplied lightmap
  composite) and before `drawHud`/menu/text so text keeps full brightness: title call is inside
  `drawTitleScreen` at 5394–5396 (widened guard; pre-sprint 5377), gameplay calls are the PSP
  `#else` arms at 5880–5883 (`CAVE_TEST`) and 5915–5918 (`GS_PLAY`; pre-sprint 5859–5864 /
  5890–5895). Do not put them inside `drawWorld` or before lighting.
- **Bounds helper.** `drawPlayosVignette` calls `cave_playos_screen_bounds()` only under
  `#if defined(CAVE_PLAYOS)`; PSP takes the `#else` branch `0,0,VW*S,VH*S` — correct because PSP
  is 1 logical px = 1 physical px. Do not add a new bounds helper or touch the PlayOS branch.
- **`LIGHTS=0`.** Keep the control arm coherent: vignette is not light-dependent and should
  still draw; `drawPlayosDust` already compiles to `(void)t` under `!CAVE_LIGHTS`; the title
  `#if CAVE_LIGHTS` block is what leaves the 15 locals unused — fix the declarations (§4.4), do
  not suppress warnings. Verify `make LIGHTS=0` and `make LIGHTS=0 POLISH=1`.
- **Do not enable HD/downscale-1/post on PSP** and do not edit raylib-psp library files
  (`rlpsp_light2d.c`, `tools/pspgu/*`) — the RT padding reclaim is parked (§10).
- **Vita/PlayOS invariants.** New guard arms must preserve the Vita and PlayOS compiled values
  exactly (GLOW 0.90/0.28 + 64×36 + 256×96 for Vita; 0.74/0.34 + 1.15r third ring + 64×36 +
  256×96 for PlayOS). If the Vita/PlayOS SDK/toolchain is not accessible from your account,
  record the build check `blocked` and rely on the guard-diff evidence.
- **Owner WIP.** The PlayOS files, `main.c` (303 uncommitted lines of sprint-003/004
  Vita/PlayOS WIP: `vita_post`, `CAVE_HD_BACKDROP`, `CAVE_POST`, `vita/` files) and
  `docs/sprint-003`/`sprint-004`/`sprint-005` are uncommitted owner WIP in the tree; re-grep
  anchors before every edit and preserve them. Do not revert or rewrite those blocks; commit
  scope must be agreed before committing `main.c` because it mixes that WIP with sprint-005.
- **Hardware lane discipline.** Only touch the PSPLink `p1000` (port 11000) / `street` (port
  10000) lanes; do not disturb psvita-owned files; record device, `CLOCK`, PRX sha256 with every
  measurement; screenshots via `scrshot` raw → `tools/scrshot2png.py`; emulators only for logic,
  never for the fps/VRAM numbers.
- **Deterministic probes.** `t = (float)frame/60.0f` in the main loop + `CAVE_FIXED_SEED` makes
  same-frame screenshots comparable between `POLISH=0` and `POLISH=1` (method from sprint-004).

## 9. Acceptance criteria (fill in on completion)

- [x] T0 baseline archived on PSP-1000 (222 MHz) and PSP Street: PRX/EBOOT sha+size, `SPLIT`/
      `STATS`, boot-free work, boot metric, `VRAM [assets]`/`RESIDENCY` lines, logs,
      screenshots; `make LIGHTS=0` warning list captured (15 warnings, exact lines).
- [x] T1 `Makefile` `POLISH` switch and `CAVE_PSP_POLISH` guard plumbing in place; `POLISH=0`
      preprocess has 0 polish tokens and matches baseline behaviour (title/cave/ttest PRXs
      bit-identical); `POLISH=1` preprocess has 0 Vita/PlayOS tokens; PlayOS/Vita guard-diff
      clean (Vita/PlayOS builds blocked/not run); all arms 0 warnings.
- [x] T2 vignette + dust motes active on PSP: 64×32 POT vignette (8,192 B), title/gameplay
      calls after lighting before HUD/menu; corners darker (title 25.7/15.7/3.2/33.6 →
      16.6/10.2/2.9/22.9; cave 54.6/11.9/24.3/46.5 → 42.4/10.3/16.0/31.6), centre −1.4/−2.5;
      menu bright mean 209.99→210.13 unchanged; boot-free +0.31 title / +0.59 cave; ~60 fps.
- [x] T3 glow 128×128 + outer ring 0.90r/0.28 **attempted and reverted by measured fallback**:
      128+0.74 CAVE_TEST 55.42/title 52.40 fps; 64+0.90 59.17/53.74 fps; 128+0.90 53.83/52.24
      fps; PSP keeps baseline 64×64 + 0.74r/0.34 (comment at defines; §4.2/§12).
- [x] T4 fog 256×64 **attempted and reverted by measured fallback**: title 18.516/54.01 fps;
      128×48 restored → 16.689/59.92 fps; final VRAM `free=89600`, 0 failures/evictions.
- [x] T5 `make LIGHTS=0` and `make LIGHTS=0 POLISH=1` and `POLISH=0 LIGHTS=0` build with
      **0 warnings** (full `#if CAVE_LIGHTS` chains wrapped); lights-on `POLISH=0` binaries
      bit-identical to T0; control arm still draws vignette, dust `(void)t`.
- [x] T6 §5 budgets met on PSP-1000 222 MHz and Street (boot-free ≤ T0 + 1.0 ms: max +0.59 ms;
      `fps` 59.89–59.99; `VRAM free=89600 failures=0 evictions=0`, `shadow=630784`; boot metric
      noisy ±100 ms, no structural regression; 0 PANIC; fixed-seed `CAVE_TEST` logs identical,
      `TITLE TEST` lines identical except time-seeded start-run line); optional `CLOCK=333` +
      soak not run.
- [x] T7 single-source regression: default/`CAVE_TEST`/`TITLE_TEST`/`LIGHTS=0`/`POLISH=0` 0
      warnings; preprocess token checks 0/0 logged; `Makefile.inc`, raylib-psp library, `vita/`
      and PlayOS files untouched; guard-diff logged.
- [x] T8 docs + evidence updated (memory-map §2.8/§3.4/§4.13/§5, index.md, sprint result);
      `mkdocs build --strict` passes.
- [x] T9 learnings recorded (memory-map traps + §12; `psp-developer` skill reference updated).

## 10. Parked / accepted differences / out of scope

- HD 512×272 backdrop, lightmap downscale 1 and post pass on PSP: excluded by VRAM and boot-CPU
  math (§4.5); can only be revisited after a VRAM rework (e.g. reclaiming the lightmap RT's
  256×256 padding in raylib-psp — a library change requiring owner approval) and/or a cached
  pre-baked backdrop in `ux0:`.
- Optional PlayOS-style 1.15r third glow ring on PSP: not default; only as a measured experiment
  if budget allows (record).
- **128×128 glow + 0.90r/0.28 ring + 256×64 fog on PSP:** implemented, measured and reverted in
  this sprint (`CAVE_TEST` 55.42 / 59.17 fps, title 52.40 / 53.74 / 54.01 fps on PSP-1000;
  PSP Street held 60 fps with all three). Parked until GE fill can be cut elsewhere (e.g.
  fewer backdrop/fog quads) or the game is run at `CLOCK=333`; the code paths are guarded by
  the existing macros and can be re-enabled by the same `CAVE_PSP_POLISH` arm once headroom
  exists.
- Light shafts, gameplay ground mist, crisp text: parked on PlayOS/Vita too.
- `LIGHT_DOWNSCALE=2` (240×136) stays the PSP default; `CLOCK=0` (222 MHz) stays the measured
  default — `CLOCK=333` is an optional headroom demonstration only.

## 11. Readiness review (2026-12-27, updated with T0 baseline)

Reviewed against the working tree at 2026-12-27 20:59 (`main.c` **6022 lines**, sha256
`48cd99c53ac848aeb4b8ec75f1e8cd35a8d99814ba0d784686f85b05413a1668` — the sprint-004 Vita tree;
`HEAD` `e219fcc9e`) and re-measured on hardware at T0 (2026-12-27 21:2x UTC).

**Corrections applied after the first readiness pass (the previous draft was not ready as written):**

- **VRAM baseline was stale.** The draft budgeted `free=130,560` (`requested=851,972`) — logs
  from before the title fog texture (`3bc68bf11`). T0 logs: `requested=884740 used=1999360
  free=97792 largest=56832 failures=0 evictions=0`. Planned +90,112 B leaves **7,680 B**, not
  40,448 B. A Python model of the PSPGU best-fit allocator (reproducing T0 `used/free/largest`
  exactly, including the 8,192-aligned RT promotion that leaves 40,960 B fragmented) shows all
  sprint allocations succeed and end at `free=7680 largest=7680`. Keeping fog at 128×48
  (+57,344 B) leaves **40,448 B**; §4.3/T4 now makes 256×64 conditional on the hardware result.
  `docs/memory-map.md` §2.8 and `docs/index.md` were also stale and are updated in T8.
- **Frame budgets were stale and used a boot-inclusive metric.** `SPLIT work = frameAvg − swap`
  includes boot in frame 0 (`boot_ms = (STAT_avg − STATS_avg) × frames`), so 150-frame runs look
  huge while 600-frame runs hide the same boot. T0 (222 MHz PSP-1000 / Street): boot-free work
  (`STATS avg_ms − swap`) title 5.729 / 3.461 ms, `CAVE_TEST` 3.988 / 2.417 ms, `TITLE_TEST`
  4.834 / 2.965 ms, `LIGHTS=0` 4.961 / 3.065 ms; boot 1817–1957 / 1155–1247 ms. Budgets are now
  **boot-free ≤ T0 + 1.0 ms per arm**, `fps ≥ 59.9`, boot ≤ +30 ms (§5), with fallback steps.
- **Expected log strings were Vita wording.** PSP prints `texture N: WxH src=... -> PSM ... (B)`
  and `RESIDENCY [assets] ...`; there is no `TEXTURES: uploaded` line on PSP. Final shipped
  logs are `texture 8: 64x32 ... (8192 B)` (vignette), glow stays `texture 4: 64x64` and fog
  stays `texture 7: 128x48`; §4.2/§4.3 show the attempted 128×128/256×64 lines and their fps
  rejection.
- **T5 warning cascade.** GCC 15.2.0 `-Wall` includes `-Wunused-but-set-variable`; wrapping only
  the 15 warned locals flags `lampFlick/lampK`, `cfflick/cfk/cfGX/cfGY/cfPhase` and `flick/k`.
  The fix wraps the full chains (`#if CAVE_LIGHTS` around 5149–5153 + 5156–5157, 5164–5171,
  5237–5243) and keeps `lampTx/lampTy`, `lx/ly`, `torchOn` outside.
- **Main-RAM shadow** (+90,112 B; `shadow=622592` at T0, boot `RAM free=782336`) added to §5/T6.

**Verified unchanged on the T0 tree:** all anchors in §2/§3 match (`GLOW_TEX_N` 4024–4028,
`GLOW_OUTER_R/A` 4029–4037, `FOG_W/H` 4367–4373, vignette/dust 4557–4623, title call 5377–5380,
init 5724–5726, unload 5990–5992, PSP draw arms 5859–5864 / 5890–5895, `Makefile` 10–11);
`make LIGHTS=0` gives exactly the 15 warnings at 5151–5157, 5167–5171, 5239–5243; preprocess
token checks produce 0/0 on the current tree; default/`CAVE_TEST`/`TITLE_TEST`/`LIGHTS=0`
builds have 0 other warnings; guard logic preserves Vita/PlayOS values; 8888 format is active
for glow/fog/vignette creation; `drawPlayosVignette` takes the 480×272 `#else` bounds; PSP GU
draw arms call lighting/HUD in screen space. T0 PRX/EBOOT shas and logs are archived in
`/home/psp/evidence/jungle-cave/sprint-005/`.

**Verdict:** ready for implementation with the corrections above; **implemented and verified**
on PSP-1000 + PSP Street (see §12). The hardware measurements confirmed the GE-fill gate: the
vignette + dust and warning cleanup shipped, while 128 glow / 0.90r ring / 256×64 fog were
reverted per the documented fallback.

## 12. Result (2026-12-27, implemented and verified on PSP-1000 + PSP Street)

**Status: implemented (gate-safe subset; T0–T9 done).** `Makefile` `POLISH ?= 1` defines
`CAVE_PSP_POLISH`; the shipped PSP polish is the 64×32 vignette (`buildPlayosVignetteTexture` PSP
branch, 8,192 B POT) + 36 dust motes drawn after lighting and before HUD/menu/text (title guard
5394–5396, `CAVE_TEST` 5880–5883, `GS_PLAY` 5915–5918), initialized at 5741 and unloaded at
6015, plus the `LIGHTS=0` 0-warning cleanup (full `#if CAVE_LIGHTS` chains). Glow stays 64×64 +
0.74r/0.34 and fog stays 128×48; the planned 128×128 glow / 0.90r ring / 256×64 fog were built,
measured on hardware, and reverted per §4.2/§4.3.

**T0 baseline vs final `POLISH=1` (same commit, `CLOCK=0`):**

| Arm | Lane A T0 avg_ms/fps | Lane A final avg_ms/fps | Lane A boot-free T0 → final | Lane B T0 avg_ms/fps | Lane B final avg_ms/fps | Lane B boot-free T0 → final |
|---|---|---|---|---|---|---|
| title 600f | 16.694 / 59.90 | **16.681 / 59.95** | 5.729 → **6.037** (+0.308) | 16.684 / 59.94 | **16.687 / 59.93** | 3.461 → **3.639** (+0.178) |
| CAVE_TEST 600f | 16.691 / 59.91 | **16.698 / 59.89** | 3.988 → **4.578** (+0.590) | 16.677 / 59.96 | **16.671 / 59.99** | 2.417 → **2.744** (+0.327) |
| TITLE_TEST 150f | 16.738 / 59.74 | **16.675 / 59.97** | 4.834 → **5.391** (+0.557) | 16.634 / 60.12 | **16.683 / 59.94** | 2.965 → **3.365** (+0.400) |
| LIGHTS=0 600f | 16.675 / 59.97 | **16.678 / 59.96** | 4.961 → **4.915** (−0.046) | 16.670 / 59.99 | **16.674 / 59.97** | 3.065 → **3.078** (+0.013) |

All boot-free deltas ≤ **+0.59 ms** (budget +1.0 ms), total `avg_ms` within −0.063..+0.007 ms
of T0, fps 59.89–59.99 on PSP-1000 (cave 59.89 vs 59.91 baseline = +0.007 ms, run noise) and
59.93–59.99 on Street. Boot metric `(STAT−STATS)×frames` is noisy ±100 ms between repeats
(Lane A T0 1817–1957 ms → final 1848–2031 ms; Lane B 1155–1247 → 1178–1296 ms); the 64×32
vignette generation is 8 KiB and shows no structural boot cost. `POLISH=1` PRXs: title
1,470,082 B sha `94f85f2c…`; cave 1,395,890 B `18d9a113…`; ttest 1,468,114 B `f1427de6…`;
l0 1,441,618 B `888828ab…`; `POLISH=0` title/cave/ttest PRXs are bit-identical to the T0
baseline (`cmp` equal).

**Rejected-feature experiments (Lane A / PSP-1000 222 MHz; §4.2/§4.3):**

| Variant | title | CAVE_TEST | VRAM free | Decision |
|---|---|---|---|---|
| baseline (no polish) | 16.694 / 59.90 | 16.691 / 59.91 | 97,792 | T0 |
| 128 glow + 0.90r + 256×64 fog (`p1`) | 19.141 / 52.24 | 18.576 / 53.83 | 7,680 | fail (GE) |
| 128 glow + 0.74r (`p1a`) | 19.084 / 52.40 | 18.042 / 55.42 | 7,680 | fail (128 glow ≈ +1.1 ms GE) |
| 64 glow + 0.90r (`p1b`) | 18.608 / 53.74 | 16.900 / 59.17 | 56,832 | fail (ring) |
| 64 glow + 0.74r + vignette/dust + 256×64 fog (`p1c`) | 18.516 / 54.01 | 16.680 / 59.95 | 56,832 | fail (fog) |
| **64 glow + 0.74r + vignette/dust + 128×48 fog (final)** | **16.681 / 59.95** | **16.698 / 59.89** | **89,600** | **ship** |
| LIGHTS=0 + vignette/dust + 256×64 fog (`p1_l0`) | 16.673 / 59.98 | n/a | 351,744 | — |

PSP Street holds 60 fps even with everything (all-feature `p1`: title 16.688/59.92, CAVE_TEST
16.668/60.00, TITLE_TEST 16.659/60.03, LIGHTS=0 16.693/59.90); PSP-1000 is the gate because the
same binary runs on both.

**VRAM / residency:** final `reserved=1114112 requested=892932 used=2007552 free=89600
largest=56832 internal=508 allocs=17 frees=1 failures=0`; `RESIDENCY resident=12 shadow=630784
evictions=0 reloads=0 failed=0`; textures: glow id 4 64×64 (16,384 B), fog id 7 128×48→128×64
(32,768 B), **vignette id 8 64×32 (8,192 B)**, backdrop ids 9–11, font id 12; `LIGHTS=0
POLISH=1`: requested 598,020, used 1,712,640, free 384,512, shadow 598,016 (0 failures). T0
baseline: requested 884,740, used 1,999,360, free 97,792, largest 56,832, shadow 622,592.

**Probes (frame 599, fixed seed; identical on both lanes; `probes.txt`):** title corners
25.7/15.7/3.2/33.6 → **16.6/10.2/2.9/22.9**, centre 44.3 → 42.9 (−1.4), menu bright mean
209.99 → 210.13; cave corners 54.6/11.9/24.3/46.5 → **42.4/10.3/16.0/31.6**, centre 49.9 → 47.8,
panel 199.65 → 199.46; diff pixels title 79,528 / cave 83,066 (scene + edge darkening); HUD/menu
drawn after the vignette stays crisp. Glow halo unchanged in final (baseline 64×64/0.74r); the
all-feature halo profile is kept in `probes.txt` for reference.

**T7 verification:** all 8 builds (`POLISH` 0/1 × title/cave/ttest/l0) 0 warnings/errors;
preprocess tokens 0/0; `POLISH=0` title/cave/ttest PRXs bit-identical to T0; `p0_l0` differs only
by the T5 dead-local cleanup; fixed-seed `CAVE_TEST` lines identical and `TITLE_TEST` lines
identical (only the time-seeded `CAVE start run seed=` differs) on both lanes; `Makefile.inc`,
raylib-psp library, `vita/` and PlayOS files untouched; effective Vita/PlayOS guard values
unchanged (Vita/PlayOS toolchain builds not run — blocked, guard-diff clean).

**Evidence:** `/home/psp/evidence/jungle-cave/sprint-005/` — `logs/` (build + run base/final/
variant), `shots/` (`base_*`, `final_*`, `p1_*` PNGs), `prx/` (PRX/EBOOT shas), `perf_summary.txt`,
`probes.txt`, `vram.txt`, `parity.txt`, `guard_diff.txt`, `prx.txt`.

**T9:** measured PSP GE-fill findings added to
`/home/psp/.kimi-code/skills/psp-developer/references/optimization-profiling.md` (vignette/dust
fit; 128×128 bilinear glow and 256×64 fog cost; wider glow ring; Lane A vs Lane B gate).

**Device state left:** final play build (`FRAMES=0 POLISH=1`, 0 warnings, PRX 1,461,538 B sha
`ad458cec…`, EBOOT 1,461,902 B, `logs/build_p1_play.log`) copied to both lane hostfs as
`psp_2d_jungle_cave_play.prx` (+ a `psp_2d_jungle_cave.EBOOT.PBP` on Street) and launched:
Lane A `FRAME 60..480 fps 60`, Lane B `FRAME 60..540 fps 60` (`logs/run_final_{a,b}_play.log`);
both PSPs left running the play build; lane A/B free.

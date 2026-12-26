# Open sprint execution plan

| | |
|---|---|
| Snapshot | 2026-12-26 (Phase 18 closed: Sprints 165–168 closed; all planned sprints done) |
| Baseline | `master` @ `37e1e0999` + Sprint 168 (committed with this close); driver pspgu `b64` content hash `4903f2d0…`; final libraries native cooked-default Lane B `d56986c3…` / Lane A `da740906…` (`PSP_COOKED_ASSETS=1`, `PSP_CULL_FAST=3`, `PSP_GC_SECTIONS=1`) |
| Open sprints | **0** — 165–168 all closed 2026-12-26; no FPS-increase gate |
| Source of truth | Each sprint doc under `docs/psp/sprints/` and its phase page; this page records the agreed **order** and progress checklist |

This page is the working order of the remaining work. It complements the sprint docs, the
[phase index](../phases/index.md) and the [memory map](../memory-map.md) roadmap. Mark an
item done here only when its sprint doc's §8 exit criteria are met and the phase page reflects it;
if the order changes, record the reason in the update log at the bottom.

## Open sprints by phase

| Phase | Open sprints | Count |
|---|---|---:|
| [7 — 2D specialisation](../phases/07-2d-specialisation/index.md) | — | 0 |
| [9 — Audio](../phases/09-audio/index.md) | — | 0 |
| [10 — 3D and advanced](../phases/10-3d-advanced/index.md) | — | 0 |
| [11 — General optimisation](../phases/11-general-optimisation.md) | — | 0 |
| [13 — Samples porting](../phases/13-samples-porting/index.md) | — | 0 |
| [15 — Asset pipeline](../phases/15-asset-pipeline/index.md) | — | 0 |
| [12 — Release gate](../phases/12-release-gate/index.md) | — | 0 |
| [16 — Cooked corpus and 480×272 launcher](../phases/16-corpus-cooked-480p/index.md) | — | 0 |
| [17 — Cooked assets by default](../phases/17-cooked-default/index.md) | — | 0 |
| [18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) | — | 0 |
| **Total** | | **0** |

## Ordered execution plan

Numbering is the agreed serial order. **Parallelisable** notes mark groups that may run beside
another lane when a second console/toolchain is free; the lane lock still serialises real device
runs. Dependencies are listed for each sprint; this order follows the longest dependency chain
(P15 cookers → cooked profile → allocator) early while the 2D path builds on 146/147/148/149.

### Stage 0 — Finish the in-progress 2D work

- [x] **01 — 146 (P7-S9)** — 2D solid-rect fast path and light composite — [sprint](../sprints/146-phase7-2d-solid-rect-and-light-composite.md)
  - **Closed 2026-12-23**: solid-rect + pinned composite adopted defaults; 5650/downscale-3 opt-in;
    storm work 8.539→7.723 ms (−9.6 %), L8 light cost 4.126→3.009 ms (opt-in d3), all gates exact,
    Lane A 32 MB PASS; T2 residual ~0.96 ms over 1.5 ms target carried to 151.

### Stage 1 — 2D core paths

- [x] **02 — 147 (P10-S61)** — Text residual and runtime texture upload — [sprint](../sprints/147-phase10-text-and-runtime-texture.md)
  - **Closed 2026-12-23**: text_stress 1.147→1.036 ms; texture_stress 5.844→5.054 ms; decode_png 22.811→12.953 ms; fixed captures/gates/Lane A exact; tex_update driver-bound follow-up.
- [x] **03 — 148 (P7-S10)** — 2D direct quad emitter and `PspBatch` API — [sprint](../sprints/148-phase7-2d-direct-emitter-and-batch.md)
  - **Closed 2026-12-24**: direct emitter arm rejected (default 0); additive `PspBatch` parity PASS
    (second-round residual +0.18 %); gates exact; Lane A PASS; `PSP_BATCH=0` fallback fixed/runs.
- [x] **04 — 149 (P7-S11)** — Native 2D state block and call-surface trim — [sprint](../sprints/149-phase7-native-2d-state-block.md)
  - **Closed 2026-12-24**: state cache `PSP_STATE_CACHE=0` opt-in, 60→54 (2D) and 400→3 (storm)
    writes with pixel parity; CPU neutral; T2/T3 exact negatives; gates exact; Lane A PASS.

### Stage 2 — Asset pipeline chain through the cooked profile (parallelisable with Stages 1/3)

- [x] **05 — 137 (P15-S1)** — Cooker foundation, textures and meshes — [sprint](../sprints/137-phase15-asset-cooker-foundation.md)
  - Closed 2026-12-24: six PSM formats + mesh cookers/loaders, driver b64, host tests, probe PASS both lanes, gates 0 diff.
- [x] **06 — 138 (P15-S2)** — Transparent cooked asset resolution — [sprint](../sprints/138-phase15-transparent-asset-resolution.md)
  - Implemented 2026-12-24 (sibling resolution, recursive cooker, probe, gates, Lane A, docs); default `PSP_COOKED_ASSETS=0`.
- [x] **07 — 139 (P15-S3)** — Audio and font cookers — [sprint](../sprints/139-phase15-audio-font-cookers.md)
  - Closed 2026-12-24: PSPA1 kinds 3/5, audio/font cookers + loaders, probe PASS both lanes, gates 0 diff; unblocks 150 T3 and 154 T3.
- [x] **08 — 142 (P15-S4)** — Cooked tilemaps, model materials and glTF — [sprint](../sprints/142-phase15-materials-and-glTF.md)
  - Closed 2026-12-24: v1 kind 4 tilemaps + v2 kind 6 glTF models, cookers/loaders, probes PASS both lanes/arms, gates identical, Lane A 32 MB.
- [x] **09 — 152 (P15-S5)** — PSP cooked-only build profile and load budget — [sprint](../sprints/152-phase15-cooked-only-profile.md)
  - **Closed 2026-12-24**: `PSP_COOKED_ONLY` full + 2D module trim (text −54.7 %/−81.0 %, basic PRX
    −45.6 %/−53.0 %), profile probe PASS both lanes, exact gates, Lane A 32 MB PASS; **Phase 15 closed**.

### Stage 3 — 2D text/lighting, audio, allocator and math policy

- [x] **10 — 150 (P7-S12)** — Text glyph-run emitter and cooked bitmap font — [sprint](../sprints/150-phase7-text-run-and-cooked-font.md)
  - **Closed 2026-12-24**: glyph-run ASCII write + flat direct/scaled tables (`text_stress` 1.041→0.948 ms,
    −8.9 %, residual vertex-write attributed), all captures exact; cooked font/profile validated (`d0969a7d`,
    scene `5dc6e80c`); opt-in retained UI cache (179.4→170.0 µs, hash exact, 29.6 KB static); final library
    `02318700…` text 1,757,356/bss 4,870,032; Lane A 32 MB PASS; next is step 11 (151 P7-S13).
- [x] **11 — 151 (P7-S13)** — 2D light batching and static lightmap bake — [sprint](../sprints/151-phase7-light-batching-and-bake.md)
  - **Closed 2026-12-24**: BATCH=1 + SKIP=1 adopted defaults (exact gates; draw stage 39.3→36.4 µs,
    z0w 3.769→0.549 ms); scissor opt-in/rejected; additive `PspLight2DBake` exact/lifecycle-clean
    but slower (+0.891..+1.412 ms, negative); gates/Lane A PASS; final lib `94b79eaf…`; next is step 12 (143 P9-S10).
- [x] **12 — 143 (P9-S10)** — Audio adapter hot paths — [sprint](../sprints/143-phase9-audio-adapter-hotpaths.md)
  - **Closed 2026-12-24**: exact integer float→S16 converter (NaN→0, host/device 0 mismatches, 19 % faster
    than `lrintf`; stream_cb user −6.1 %, stream_proc −1.8 %); 16-bit Wave direct upload + bounded UpdateSound
    scratch (load_s16 −60.6 %, update −18.2 %, 50-cycle delta 0); event wakeups negative (default
    `PSP_AUDIO_EVENT_WAKE=0`); Lane A+B matrix 0 underruns/clips, gates exact; libs `39a659dc…`/`f6dc44f4…`;
    next is step 13 (154 P9-S11).
- [x] **13 — 154 (P9-S11)** — Fixed voice layer and ME-only music/streams — [sprint](../sprints/154-phase9-fixed-voice-and-me-streams.md)
  - **Closed 2026-12-25**: 96-slot AudioBuffer pool + alias ownership transfer (stream_load heap 416→0;
    50× loadcycle delta 0); ME-only primary Music verified + route counters + direct 16-bit stereo stream
    write (stream_update −7.2 % user); single-alloc cooked-wave loader (−41.8 %/−36.6 %, probe A–G PASS);
    Lane A+B matrix/300 s soak/gates exact; libs `1eb89936…`/`7bf17d24…`; next is step 14 (153 P11-S16).
- [x] **14 — 153 (P11-S16)** — PSP allocator, scoped arenas and direct asset I/O — [sprint](../sprints/153-phase11-allocator-and-direct-io.md)
  - **Closed 2026-12-25**: PSP `RL_*` wrappers + default-off `PSP_ALLOC` slab (intr-locked; 10k alloc/free
    13.5k→7.5k µs opt-in), arena API + load arena (39,120 B, 0 overflow), open+lseek aligned
    `LoadFileData`/cooked wave, mixed-free fix; mem_probe host/device PASS, Lane A+B audio 0/0, gates
    exact, Lane A 32 MB clean; libs `9f955484…`/`77e1a643…`; next is step 15 (145 P11-S15).
- [x] **15 — 145 (P11-S15)** — VFPU trig policy, accuracy and app math — [sprint](../sprints/145-phase11-vfpu-trig-and-math.md)
  - **Closed 2026-12-25**: 3-term Cody-Waite reduction + libm/NaN/zero guards (max err ≤5.36e-7 to
    ±1000π, ≤1.26e-6 to ±1e7; `PSP_SinCos` split to keep default layout); worker VFPU math probe PASS;
    2D opt 6.478→5.085 ms (scene 0 px, 10 HUD fps px), 3D inst 3.444→2.905 ms exact hash/capture,
    storm neutral 0 px; `PSP_RAYMATH_CORE=1` adopted default (3D showcase 14.52→9.33 ms exact);
    Lane A 32 MB PASS; libs `cf75fa50…`/`d61e1e8a…`; next is step 16 (155 P7-S14).

### Stage 4 — Combined hotpath integration

- [x] **16 — 155 (P7-S14)** — 2D hotpath integration, CPU headroom and combined adoption — [sprint](../sprints/155-phase7-hotpath-integration-and-headroom.md)
  - **Closed 2026-12-25**: combined defaults verified byte-identical on the full
    gate/fallback matrix (showcase 400/700/800, scene_3d 9/9, clip 4/4, scene_2d,
    classifier `a4b76078`, drawbatch 17/17, audio matrix + 18000-frame soak 0/0,
    cooked probes `5dc6e80c`); headroom 16.667−work: show2d 10.19, bunnymark M1
    3.29, storm 7.52, text 15.74, 3D merged 7.32 ms; Lane B heap 782,336/524,288,
    VRAM used 1,180,160 free 916,992, Lane A 32 MB PASS; upstream diff 36 files
    19,168+/231− PSP-guarded; libs `cf75fa50…`/`d61e1e8a…`; docs strict;
    next is step 17 (159 P13-S17).

### Stage 5 — Phase 13 corpus waves (mostly independent; can interleave earlier)

- [x] **17 — 159 (P13-S17)** — Others corpus assessment — [sprint](../sprints/159-phase13-others.md)
  - **Closed 2026-12-25**: all 4 `others` rows resolved — `embedded_files_loading`
    re-verified (`877460d7…` ×2), `rlgl_standalone` PSP rewrite ported
    (`5bcb283a…` ×2), `gl_scissor_shapes` drop (stencil absent from GE/driver),
    `raylib_opengl_interop` drop (desktop GL interop); ledger 97/227 ported,
    10 possible, 106 blocked, 14 drop (5 of 8 categories audited); no
    library/driver change; `mkdocs build --strict` PASS; next is step 18
    (031 P13-S8).
- [x] **18 — 031 (P13-S8)** — Oversize assets and G3 resolution — [sprint](../sprints/031-phase13-oversize-assets.md)
  - **Closed 2026-12-25**: all four `G3` texture rows ported (two identical captures each) —
    `textures_image_channel` (`3036cadf…`), `textures_image_drawing` (`62a5c1ec…`),
    `textures_image_generation` (`6a56cd6a…`, one-at-a-time rewrite), `textures_sprite_stacking`
    (`37771a0a…`); `explosion.png` (256×256, 262,144 B) prepared for 034; ledger 101/227 ported,
    10 possible, 102 blocked, 14 drop; no library/driver change; docs strict; next is step 19
    (158 P13-S16).
- [x] **19 — 158 (P13-S16)** — Shader policy, rewrites and drops — [sprint](../sprints/158-phase13-shader-policy.md)
  - **Closed 2026-12-25**: G9 policy published in Phase 13; 36 `shaders` rows resolved — 19 rewrites with
    two identical 391,734 B captures each (hash list in Phase 13/ledger), 17 drops with reasons;
    `audio_spectrum_visualizer` marked possible for P13-S11 (034); device traps recorded (16-bit
    `UpdateTexture` R/B swap, 4 MB newlib heap, par_shapes FPU IUV → `mesh_local.h`, 2D quad winding);
    ledger 120/227 ported, 11 possible, 65 blocked, 31 drop (shaders 19/0/0/17); no library/driver change;
    evidence `/home/psp/evidence/p13s16/`; docs strict; next is step 20 (032 P13-S9).
- [x] **20 — 032 (P13-S9)** — Render targets: core and shapes — [sprint](../sprints/032-phase13-render-targets-core-shapes.md)
  - **Closed 2026-12-25**: RTT re-verified on b64; 11 core/shapes rows — 9 ports with two identical 391,734 B
    captures each (`render_texture` `5c003843…`, `2d_camera_split_screen` `89c60229…`, `3d_camera_split_screen`
    `59671a59…`, `smooth_pixelperfect` `85e8a863…`, `viewport_scaling` `681eaeab…`, `window_letterbox`
    `e7a1ca93…`, `bullet_hell` `9f5ea4a8…`, `double_pendulum` `56baf7db…`, `lines_drawing` `82409969…`),
    2 drops (`core_vr_simulator` G9 shader + over-size target, `shapes_top_down_lights` blend/alpha/RT count);
    ledger 129/227 ported, 11 possible, 54 blocked, 33 drop (core 30/0/6/13, shapes 44/0/0/1); no
    library/driver change; evidence `/home/psp/evidence/p13s9/`; docs strict; next is step 21 (033 P13-S10).
- [x] **21 — 033 (P13-S10)** — Render targets: textures — [sprint](../sprints/033-phase13-render-targets-textures.md)
  - **Closed 2026-12-25**: the 5 texture render-target rows ported with two identical captures each
    (`fog_of_war`, `framebuffer_rendering`, `magnifying_glass`, `mouse_painting`, `portal_window`);
    `mouse_painting` save via sample-local `glReadPixels` + `ExportImage`; `G4` fully closed; docs
    strict; evidence `/home/psp/evidence/p13s10/`; next is step 22 (034).
- [x] **22 — 034 (P13-S11)** — Remaining features and drop list — [sprint](../sprints/034-phase13-remaining-features.md)
  - **Closed 2026-12-25**: 6 feature rows + 12 drops resolved — `textures_sprite_button` re-verified,
    `textures_sprite_explosion` ported (`2bf3067f…`), `textures_to_image` ported via sample-local
    readback (`0544df11…`), `audio_spectrum_visualizer` G9 rewrite ported (`e3dd977b…`), both clipboard
    rows dropped (`G6` closed by verdict), 12 drop reasons recorded; `G7` resolved for its sample; docs
    strict; evidence `/home/psp/evidence/p13s11/`; next is step 23 (156).
- [x] **23 — 156 (P13-S14)** — Text corpus — [sprint](../sprints/156-phase13-text-corpus.md)
  - **Closed 2026-12-25**: all 17 text rows resolved — 12 ported with two identical captures each
    (`text_font_filters` G3 atlas rewrite, `text_3d_drawing` G9 rewrite), 1 blocked
    (`text_font_loading` G3, two 512×512 atlases = 1,048,576 B at 4444), 4 drop (`text_font_sdf` G9;
    three G3 atlas rows); ledger 149/0/39/39; evidence `/home/psp/evidence/p13s14/`; next is step 24 (157).
- [x] **24 — 157 (P13-S15)** — Models corpus — [sprint](../sprints/157-phase13-models-corpus.md)
  - **Closed 2026-12-25**: all 32 models rows resolved — 27 ported with two identical captures each
    (4 old ports refreshed, 10 rewrites: CPU-skinning `UpdateMeshBuffer` workaround, local analytic
    meshes, world-space draw helpers; `loading`/`yaw_pitch_roll` on the automatic heap), 1 blocked
    (`loading_m3d` G8 M3D loader unaligned fault), 4 drop (`animation_blend_custom` G9; `loading_vox`
    G9+VOX fault; `point_rendering` rl point mode missing; `skybox_rendering` G9+cubemap/HDR); ledger
    176/0/8/43; evidence `/home/psp/evidence/p13s15/`; next is step 25 (160).
- [x] **25 — 160 (P13-S18)** — All-corpus exit audit and Phase 13 close — [sprint](../sprints/160-phase13-all-corpus-close.md)
  - **Closed 2026-12-25 / Phase 13 done**: 227-row audit verified 176/176 ported rows (dir + identical
    capture pair + `DONE`/`PASS` log); re-homed `shapes_collision_area` (`42c4f13f…`) and
    `shapes_logo_raylib_anim` (`cf4eb72a…`), re-captured `core_input_gamepad` (`8851bcc4…`); 8 blocked
    notes carry owner/trigger (`audio_sound_positioning` reclassified from stale `G8 3D (Phase 10)` to
    accepted deferral); gates exact (`basic_shapes` `16e3726d…`, `batch_check` `b69830b8…`, `blend_gate
    PASS`, `scene_3d` `DONE frames 120 scene=both`), reps per category exact, Lane A 32 MB
    `16e3726d…`; docs reconciled; evidence `/home/psp/evidence/p13s18/`; post-close follow-up resolved
  all 8 blocked rows — 5 core input testbeds, `text_font_loading` G3 rewrite, `models_loading_m3d`
  (`m3d.h` unaligned-read fix; libraries rebuilt Lane B `e09fa584…` / Lane A `1d3e63ca…`),
  `audio_sound_positioning` 3D rewrite; ledger **184/0/0/43**, gates re-verified exact + Lane A 32 MB;
  next is step 26 (161).

### Stage 6 — Release gate

- [x] **26 — 161 (P12-S1)** — Four-configuration release gate harness and measurements — [sprint](../sprints/161-phase12-release-gate-harness.md)
  - **Closed 2026-12-25**: four configurations built/measured on Lane B (PSP Street 333/166, `psp-gcc 15.2.0`,
    `-O3`, base `2356b6037`); libraries GL unbatched `a70a185a…`, GL batched `a04a21e4…`, native `c85f7c55…`;
    drivers shipped pspGL `37cccafc…`, upgraded pspGL `ae9a668` @ 8192 (`ae8398e7…` Lane B prefix, Lane A prefix
    reproduces `2ab7378e…`), pspgu `b64` `4903f2d0…`. bunnymark N=1000 300f vsync 0 work 56.98/35.39/6.33/3.20 ms
    and median 57.05/35.61/8.53/3.21 ms for C1/C2/C3/C4; vsync 1 median 66.734/50.050/16.683/16.683 ms; r1/r2
    ≤0.007 %; 1003 prims/frame → 2 arrays (C3) / 3 gudraws (C4), 2 binds/frame; captures: C4 exact all recorded
    native hashes, C3 byte-identical on 2D gates, C1≡C2; gaps recorded (five-symbol pspgu-hook shim for GL
    control, C1 GE waits, pspGL VRAM, profile-only C2/C3 waits, cubicmap 3D driver diff); evidence
    `/home/psp/evidence/p12s1/`.
- [x] **27 — 162 (P12-S2)** — Release report, gate evaluation and decision — [sprint](../sprints/162-phase12-release-report.md)
  - **Closed 2026-12-25 / Phase 12 done**: matrix validated (`p12s2/t0-validation.md`), site report
    `docs/psp/phases/12-release-gate/report.md`, all gates PASS, decision: finish at configuration 4 (native
    GU; 3.20 vs 6.33 ms work vs pspGL+batcher; 35.39 ms unbatched upgraded; 56.95 ms shipped); no follow-up sprint needed; open sprints 0; evidence `/home/psp/evidence/p12s2/`.

### Stage 7 — Cooked corpus and 480×272 launcher

- [x] **28 — 163 (P16-S1)** — Revisit all 181 ported samples: cooked assets and 480×272 launcher — [sprint](../sprints/163-phase16-corpus-cooked-480p.md)
  - **Closed 2026-12-25**: 109 wrappers generated merging every ported row into the single launcher
    (183 entries incl. 2 benchmarks, 9-tab 480×272 menu; PRX 3,446,818 B / EBOOT 3,447,182 B);
    183/183 entries launch/return in raw and cooked (`PSP_COOKED_ASSETS=1`) range sweeps (41 cooked
    asset load lines); 72 PSPA1 outputs verified / 69 deployed, 14 non-cookable classes, 2 skinned glTF;
    layout 105 native / 56 virtual800 via 0.6 camera / 20 dynamic; leak, CWD and embedded cleanup fixes;
    gaps: Lane A 32 MB launcher boot and cooked-vs-raw load-time table not measured, per-row captures
    reuse Phase 13 pairs, 3 cooked static GLBs withheld (Phase 15 material-count follow-up); evidence
    `/home/psp/evidence/p16s1/`.

### Stage 8 — Cooked assets as the default path

- [x] **29 — 164 (P17-S1)** — Cooked assets by default: library default and Galaga cooked adoption — [sprint](../sprints/164-phase17-cooked-default.md)
  - **Closed 2026-12-25**: `PSP_COOKED_ASSETS ?= 1` standard native default (Lane B `55d1ef03…` /
    Lane A `db1e557a…`, `=0` opt-out), gates exact, 6/6 probes PASS, launcher 183/183 both arms;
    Galaga pre-baked 512×256 atlas + `atlas_table.h`, split `title_shine`, 25 cooked outputs (7
    textures + font + 17 sounds) verified and deployed to hostfs/ms0/Lane A hostfs, 25 `ASSET: cooked`
    loads / 0 raw decodes / 6 raw music, fixed-dt stage+glow 0 diff, 30 s autoplay 60 fps 0/0
    underruns; glow follow-up fixed (additive falloff texture); Lane A 32 MB boot gap (device
    unreachable); cooked boot +183.8 ms on ms0; evidence `/home/psp/evidence/p17s1/`.

### Stage 9 — CPU efficiency and headroom (no FPS-increase gate)

- [x] **30 — 165 (P18-S1)** — 2D CPU fast paths and bulk emission — [sprint](../sprints/165-phase18-2d-cpu-fast-paths.md)
  - **Closed 2026-12-26**: cull cache/identity + direct rectangle wrappers; `PSP_DrawTextureBatch`/
    `PSP_DrawSolidRects` parity-clean; shape loops use combined `PSP_SinCos` (236 sites,
    `PSP_VFPU_SINCOS=0` libm fallback); gate `16e3726d…`/`b69830b8…`/blend PASS/lights `4fcf7049…`/
    storm `4c091358…`/scene_2d `1124a11b…` exact; bunnymark M1 work 13.377→11.694 ms, storm
    9.148→7.588 ms, shape-heavy 9.598→7.870 ms/f, 7k bulk sprites 8.894→4.354 ms; Lane B
    `3f1baa32…`, Lane A `ceb7a914…` (device unreachable); evidence `/home/psp/evidence/p18s1/`.
- [x] **31 — 166 (P18-S2)** — Text formatting, UI cache and timing overhead — [sprint](../sprints/166-phase18-text-format-and-timing.md)
  - **Closed 2026-12-26**: fast TextFormat subset + manual DrawFPS (55-case parity PASS, 36.18→5.22 µs,
    DrawFPS 39.15→10.23 µs); last-used cache fast paths + `psp_2d_lights` static label via
    `PSP_TextCacheReplay` (hash `c0fc3866`, capture `4fcf7049…` exact); GetFPS per-frame sampling
    (13.33→0.564 µs) and GetTime direct kernel counter (9.48→3.209 µs); lazy default font + lazy
    glyph images (boot zone 5491→0 µs, unused VRAM −65,536 B / heap −98,144 B, loaded heap −20,912 B,
    ImageDrawText `1975e0ec` exact); `text_stress` 0.952→0.801 ms, bunnymark M1 work 11.694→11.538 ms;
    gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d `1124a11b…`/`4298c836…` exact; Lane B
    `36009afd…`, Lane A `0e26a13a…` (device unreachable); evidence `/home/psp/evidence/p18s2/`.
- [x] **32 — 167 (P18-S3)** — Asset load I/O, cooked probe and memory footprint — [sprint](../sprints/167-phase18-load-and-memory-efficiency.md)
  - **Closed 2026-12-26**: single-open `pspReadFileStatus` + shared blob parsers remove
    `FileExists`+reopen from texture/mesh/wave/font/model hooks; Galaga 25-asset cooked boot
    1,919→**1,566 ms** (−18.4 %); cooked loader/media/profile load times lower, probes PASS
    (standard + cooked-only), Sprint 166 lazy-font identity regression fixed; `PSP_ALLOC=0`
    default kept (slab bench 13,489→7,468 µs, real load paths neutral; arena 39,120 B 0
    overflows neutral); `RLPSP2D_MAX_SPRITES` default 12,288→**8,192** (slots 1,179,648→786,432 B;
    BSS 4,909,448→**4,516,232**, −384 KiB), 12,288 opt-in, 4,096 trial rejected (7000 timing ~2×);
    index/pack negative (per-file siblings kept); gates exact; Lane B `a869c13a…`, Lane A
    `7262ff31…` (device unreachable); evidence `/home/psp/evidence/p18s3/`.
- [x] **33 — 168 (P18-S4)** — VFPU trig adoption, 3D CPU and codegen/I-cache — [sprint](../sprints/168-phase18-vfpu-trig-3d-and-codegen.md)
  - **Closed 2026-12-26**: `TRIG_VFPU ?= 1` default in 2D showcase/storm (`=0` libm control) —
    showcase work 6.261→**4.896 ms** (0 px vs T0 trig), storm 7.456/7.279→**7.256 ms** (capture
    `4c091358…` exact), `psp_raymath_probe` PARITY PASS fails=0 / COVERAGE 146/146 / TRIG_RANGE
    within contract; `PSP_CULL_FAST ?= 3` default + direct `transform`/`xf` reads in `rlpsp_mesh.c`
    — 3D 10.696/15.174/16.715→**8.005/13.677/14.961 ms**, hashes exact, `scene_3d` 9/9,
    `clip_probe` 4/4, classifier `a4b76078`, drawbatch 17/0; `PSP_GC_SECTIONS=1` + sample
    `PSP_GC_LINK=1` — library text 1,811,057→1,810,410 B, PRX 2D 1,785,554→**497,734 B**, 3D
    1,817,486→**512,822 B**; fixed `--gc-sections` dropping `kcall.S.obj` `.lib.stub` (ME silent)
    via `tools/psp-elf-retain.py` + merge hook; rejected `-fno-math-errno`, LTO,
    `-falign-functions=16`; gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d
    `1124a11b…`+`4298c836…`/lights `4fcf7049…` exact; Lane B `d56986c3…`, Lane A `da740906…`
    (device unreachable, build/install only); evidence `/home/psp/evidence/p18s4/`.

## Parallel tracks

- **P15 chain 137 → 138 → 139 → 142 → 152** can run beside **148/149/150/151** on a second
  lane/toolchain; 150 T3 and 154 T3 only need 139, and 153 needs 152.
- **143 → 154** (audio) is independent of the 2D chain except for the optional cooked-audio
  dependency on 139; **153** runs after 154 so its allocator/thread audit covers the audio slots.
- **P13 waves 032/033/034/158** are largely independent of the hotpath sprints; keep
  158 before 032, 156 after 150/155, 157 after 155, and 160 last among P13.
- **155** should close before the final P13 waves and before **161/162** so those measure the
  combined default switch configuration.

## Residuals that are not separate sprints

- **P7-S7 T5** (133) — light-pass cost residual, `blocked`; superseded by **146 (P7-S9)** and
  **151 (P7-S13)**. Close/record when those land.
- **P13-S6** (029) — shapes done; the **5 input testbeds** were ported in the **P13-S18 follow-up**
  (sample-local remap + scheduled input; 0 blocked rows remain).
- **P11-S9** (071) — image/texture conversion, deferred (load-time); reopen only if the load
  budget demands it.
- **P9-S4a** — absorbed sub-task of Sprint 048, not a separate sprint.
- Dropped sprints (`050/051`, `072/073`, `106`) and historical closed records need no schedule.

## Update log (append-only)

- 2026-12-23 — plan created from the post-2026-12-23 audit: 27 open sprints, ordered 1–27;
  P13-S8..S11 placeholders filled; P13-S14..S18 and P12-S1/S2 written.
- 2026-12-23 — order review: moved **152 (P15-S5)** up directly after **142 (P15-S4)** (it is
  independent of 143/154 and on the path to 153); moved **158 (P13-S16 shader policy)** before
  **032 (P13-S9)** so the G9 `core_vr_simulator` verdict uses the published policy; kept **153**
  after **154** so the allocator/thread audit covers the fixed audio voice slots. Order remains
  27 sprints; dependency edges unchanged except those clarified notes.
- 2026-12-23 — **146 (P7-S9) closed**: step 01 checked; solid-rect + pinned composite defaults, 5650/downscale-3 opt-in, T2 residual ~0.96 ms over 1.5 ms budget; next is step 02 (147 P10-S61).
- 2026-12-23 — **147 (P10-S61) closed**: step 02 checked; text/stb changes + T4 gates; next is step 03 (148 P7-S10).
- 2026-12-23 — 148 (P7-S10) partial: T1 arm rejected (14.108 vs 13.267 ms), T2 PspBatch parity PASS (7000: 4.352 vs 4.280 ms residual), default gates exact; Lane A/final adoption pending.
- 2026-12-24 — **148 (P7-S10) closed**: step 03 checked; direct arm stays off, `PspBatch` additive opt-in (bulk2 4.355 vs batch2 4.363 ms), gates exact, fallback `PSP_BATCH=0` fixed/runs; next is step 04 (149 P7-S11).
- 2026-12-24 — **149 (P7-S11) closed**: step 04 checked; state cache opt-in (`PSP_STATE_CACHE=0`), 2D 60→54 / storm 400→3 emitted, pixel hash `32ef8465` exact, CPU neutral; next is step 05 (137 already closed) → step 09 (152 P15-S5).
- 2026-12-24 — **152 (P15-S5) closed / Phase 15 done**: step 09 checked; `PSP_COOKED_ONLY` full (text 790,052, −54.7 %) + 2D trim (331,901, −81.0 %), lazy font/heap −98 KB, profile probe PASS both lanes, exact `16e3726d`/`b69830b8`/`674d6721` gates; next is step 10 (150 P7-S12).
- 2026-12-24 — **150 (P7-S12) closed**: step 10 checked; text emitter/table `text_stress` 1.041→0.948 ms (−8.9 %, exact captures, residual attributable to vertex writes), cooked font `d0969a7d`/profile scene `5dc6e80c`, opt-in `PSP_TextCache*` (179.4→170.0 µs, 29.6 KB static), final `02318700…`, Lane A 32 MB PASS; 17 open sprints remain; next is step 11 (151 P7-S13).
- 2026-12-24 — **151 (P7-S13) closed**: step 11 checked; `PSP_LIGHT2D_BATCH=1`/`PSP_LIGHT2D_SKIP=1` adopted (exact captures, z0w 3.769→0.549 ms; scissor opt-in/rejected), `PspLight2DBake` additive opt-in exact but slower (+0.891..+1.412 ms, negative recorded), final `94b79eaf…` (text 1,762,036), gates/Lane A PASS; 16 open sprints remain; next is step 12 (143 P9-S10).
- 2026-12-24 — **143 (P9-S10) closed**: step 12 checked; integer converter + copy cleanup adopted (stream_cb −6.1 % user, load_s16 −60.6 %, update −18.2 %, 50-cycle delta 0); event wakeups negative (`PSP_AUDIO_EVENT_WAKE=0`); Lane A+B audio matrix/gates exact, libs `39a659dc…`/`f6dc44f4…` (text 1,765,644); 15 open sprints remain; next is step 13 (154 P9-S11).
- 2026-12-25 — **154 (P9-S11) closed**: step 13 checked; fixed 96-slot pool + alias ownership (stream_load heap 416→0, loadcycle delta 0), ME-only Music verified + counters + direct stream write (stream_update −7.2 %), cooked loader −41.8 %/−36.6 % (probe PASS), 300 s soak 0 underruns/clips, gates exact, libs `1eb89936…`/`7bf17d24…` (text 1,768,876); 14 open sprints remain; next is step 14 (153 P11-S16).
- 2026-12-25 — **153 (P11-S16) closed**: step 14 checked; default-off PSP allocator wrappers/slab + arenas (load arena 39,120 B), open+lseek aligned I/O (Lane A main_stall −4.9 %, read_png 12.7→1.7 ms; Lane B hostfs-noise residual; cooked wave neutral), host/device probes PASS, Lane A+B audio 0/0 (300 s soak blocks=26232 p95 0.031 0/0), gates exact, Lane A 32 MB clean, libs `9f955484…`/`77e1a643…` (text 1,776,836/1,776,828, bss 4,909,444); 13 open sprints remain; next is step 15 (145 P11-S15).
- 2026-12-25 — **145 (P11-S15) closed**: step 15 checked; 3-term Cody-Waite reduction + libm/NaN/zero guards (max err ≤5.36e-7 to ±1000π, ≤1.26e-6 to ±1e7; `PSP_SinCos` separate `rlpsp_sincos.o` preserves default layout/gates), worker VFPU math/attr probe PASS, mutation FAILs=7; 2D opt 6.478→5.085 ms (scene 0 px, 10 HUD fps px), 3D inst 3.444→2.905 ms FBHASH/capture exact, storm neutral 0 px; `PSP_RAYMATH_CORE=1` adopted default (3D showcase 14.52→9.33 ms exact hash/capture); gates `16e3726d…`/`b69830b8…`/`674d6721…`/blend PASS; Lane A 32 MB free 782,336 PASS; libs `cf75fa50…`/`d61e1e8a…` (text 1,792,088, bss 4,909,444); 12 open sprints remain; next is step 16 (155 P7-S14).
- 2026-12-25 — **155 (P7-S14) closed / Phase 7 done**: step 16 checked; combined defaults across 145–154 verified byte-identical on the full gate/fallback matrix (basic/batch/blend/light2d/lights/storm/show2d/3D 400-800/scene_3d 9/9/clip 4/4/scene_2d/classifier/drawbatch 17/17/text/load/bunnymark/audio matrix + 18000-frame soak 0/0/cooked probes `5dc6e80c`); fallbacks `RLPSP_NATIVE=0`/`PSP_BATCH=0`/`PSP_AUDIO_BACKEND=cpu`/`PSP_LOAD_IO=0` PASS; headroom report (show2d 10.19, bunnymark M1 3.29, storm 7.52, text 15.74, 3D merged 7.32 ms), memory/load (libs text 1,792,088/data 103,522/bss 4,909,444; Lane B heap 782,336/524,288, VRAM used 1,180,160 free 916,992; Lane A 32 MB PASS); upstream diff 36 files 19,168+/231− PSP-guarded; docs strict; libs `cf75fa50…`/`d61e1e8a…`; 11 open sprints remain; next is step 17 (159 P13-S17).
- 2026-12-25 — **159 (P13-S17) closed**: step 17 checked; `others` category resolved — `embedded_files_loading` re-verified (`877460d7…` ×2), `rlgl_standalone` PSP rewrite ported (`5bcb283a…` ×2), `gl_scissor_shapes` drop (stencil absent from GE/driver), `raylib_opengl_interop` drop (desktop GL interop); ledger 97/227 ported, 10 possible, 106 blocked, 14 drop (5 of 8 categories audited); no library/driver change; native `rlSetMatrixModelview/Projection` crash recorded as follow-up; docs strict; 10 open sprints remain; next is step 18 (031 P13-S8).
- 2026-12-25 — **031 (P13-S8) closed**: step 18 checked; four `G3` texture rows ported — `textures_image_channel` (`3036cadf…` ×2; 0.5× fudesumi, channels RGBA, 4444/5650, 786,432 B), `textures_image_drawing` (`62a5c1ec…` ×2; font 4444 then unloaded, parrots 5650, peak 524,288 B), `textures_sprite_stacking` (`37771a0a…` ×2; booth repacked 3×512×256 atlases, 4444 786,432 B), `textures_image_generation` (`6a56cd6a…` ×2; one-at-a-time rewrite, 5650 524,288 B, heap declared in source); `explosion.png` (256×256, 262,144 B) prepared for 034; ledger 101/227 ported, 10 possible, 102 blocked, 14 drop (textures 25 ported / 8 blocked); four `text_*` G3 rows remain with P13-S14; no library/driver change; docs strict; 9 open sprints remain; next is step 19 (158 P13-S16).
- 2026-12-25 — **158 (P13-S16) closed / `G9` closed**: step 19 checked; shader policy in the Phase 13 page; 36 shader rows resolved — 19 rewrites with two identical captures (`palette_switch` `da60727a…`, `rounded_rectangle` `376fb17c…`, `shapes_textures` `0cfeb59e…`, `texture_outline` `bb2f3123…`, `multi_sample2d` `512d1100…`, `eratosthenes_sieve` `69779c56…`, `texture_tiling` `c4af58ea…`, `color_correction` `d248d6b4…`, `texture_rendering` `0b7cfea3…`, `mandelbrot_set` `107b50d3…`, `julia_set` `9f8f23ae…`, `game_of_life` `73bb4c27…`, `ascii_rendering` `6df943d1…`, `simple_mask` `3468c53d…`, `texture_waves` `c3c0c3dd…`, `spotlight_rendering` `fa7ba26b…`, `basic_lighting` `1c4442dc…`, `fog_rendering` `e40deec4…`, `mesh_instancing` `cee4a886…` — all ×2), 17 drops; `audio_spectrum_visualizer` possible → 034; ledger 120/227 ported, 11 possible, 65 blocked, 31 drop; no library/driver change; docs strict; 8 open sprints remain; next is step 20 (032 P13-S9).
- 2026-12-25 — **032 (P13-S9) closed / `G4` closed for core/shapes**: step 20 checked; RTT re-verified on b64 (`rtt_probe` upright, `rtt_budget` limits); 11 rows resolved — 9 ports with two identical captures (`core_render_texture` `5c003843…`, `core_2d_camera_split_screen` `89c60229…`, `core_3d_camera_split_screen` `59671a59…`, `core_smooth_pixelperfect` `85e8a863…`, `core_viewport_scaling` `681eaeab…`, `core_window_letterbox` `e7a1ca93…`, `shapes_bullet_hell` `9f5ea4a8…`, `shapes_double_pendulum` `56baf7db…`, `shapes_lines_drawing` `82409969…` — all ×2), 2 drops (`core_vr_simulator` G9 shader + 4096×2048 over the GE 1024 limit, `shapes_top_down_lights` MIN/MAX blend, alpha targets, 16 mask RTs); RTT traps recorded (pad ≤256² 8888 / ≤512×256 5650, attach peak 2×colour+depth, positive source height, opaque RGB, `GenMesh*`+`DrawMesh` for 3D); ledger 129/227 ported, 11 possible, 54 blocked, 33 drop; no library/driver change; docs strict; 7 open sprints remain; next is step 21 (033 P13-S10).
- 2026-12-25 — **033 (P13-S10) closed**: step 21 checked; 5 texture render-target rows ported with two
  identical captures each (`fog_of_war`, `framebuffer_rendering`, `magnifying_glass`, `mouse_painting`,
  `portal_window`), `mouse_painting` save via sample-local `glReadPixels` + `ExportImage`; `G4` fully
  closed; no library/driver change; docs strict; evidence `/home/psp/evidence/p13s10/`; next is step 22
  (034).
- 2026-12-25 — **034 (P13-S11) closed**: step 22 checked; 6 feature rows + 12 drops resolved —
  `textures_sprite_button` re-verified, `textures_sprite_explosion` ported (`2bf3067f…`),
  `textures_to_image` ported via sample-local readback (`0544df11…`), `audio_spectrum_visualizer` G9
  rewrite ported (`e3dd977b…`), both clipboard rows dropped (`G6` closed), 12 drop reasons recorded;
  `G7` resolved for its sample; docs strict; evidence `/home/psp/evidence/p13s11/`; next is step 23 (156).
- 2026-12-25 — **156 (P13-S14) closed**: step 23 checked; 17 text rows resolved — 12 ported with two
  identical captures each (`text_font_filters` G3 rewrite, `text_3d_drawing` G9 rewrite), 1 blocked
  (`text_font_loading` G3), 4 drop; ledger 149/0/39/39; docs strict; evidence
  `/home/psp/evidence/p13s14/`; next is step 24 (157).
- 2026-12-25 — **157 (P13-S15) closed**: step 24 checked; 32 models rows resolved — 27 ported with two
  identical captures each (4 old ports refreshed, 10 rewrites; `UpdateMeshBuffer` animation workaround,
  local analytic meshes, world-space draw helpers; automatic heap for OBJ), 1 blocked
  (`loading_m3d` G8 M3D loader unaligned fault), 4 drop; ledger 176/0/8/43; docs strict; evidence
  `/home/psp/evidence/p13s15/`; next is step 25 (160).
- 2026-12-25 — **160 (P13-S18) closed / Phase 13 done**: step 25 checked; 227-row audit verified 176/176
  ported rows (dir + identical capture pair + `DONE`/`PASS` log, `t1-verify.tsv`), re-homed
  `shapes_collision_area` (`42c4f13f…`) and `shapes_logo_raylib_anim` (`cf4eb72a…`), re-captured
  `core_input_gamepad` (`8851bcc4…`); 8 blocked notes carry owner/trigger (`audio_sound_positioning`
  stale `G8 3D (Phase 10)` → accepted deferral); gates exact (`basic_shapes` `16e3726d…` 284 colours,
  `batch_check` `b69830b8…` 613, `blend_gate PASS`, `scene_3d` `DONE frames 120 scene=both`),
  representatives per category exact, Lane A 32 MB `basic_shapes` `16e3726d…`; `phases/index.md` +
  `memory-map.md` reconciled; no library/driver diff; docs strict; evidence
  `/home/psp/evidence/p13s18/`; Phase 13 has 0 open sprints; 2 open sprints remain (161, 162); next is
  step 26 (161 P12-S1).
- 2026-12-25 — **P13-S18 follow-up**: all 8 blocked corpus rows resolved after the Phase 13 close — 5 core
  input testbeds ported with the sample-local remap (`edaec72e…`, `63c6f841…`, `2163b987…`, `d201deef…`,
  `f20df1c1…`), `text_font_loading` G3 rewrite (`862ba151…`), `models_loading_m3d` (`6ce66e8a…`) after
  `src/external/m3d.h` numeric reads became memcpy-safe, `audio_sound_positioning` 3D rewrite
  (`51e1c5a7…`); libraries rebuilt/installed for the M3D fix (Lane B `e09fa584…`, Lane A `1d3e63ca…`,
  driver `b64` unchanged), gates re-verified exact (`basic_shapes` `16e3726d…`, `batch_check`
  `b69830b8…`, `blend_gate PASS`, `scene_3d`, Lane A 32 MB `16e3726d…`); ledger **184/0/0/43**;
  Phase 13 has 0 blocked rows; 2 open sprints remain (161, 162); next is step 26 (161 P12-S1).
- 2026-12-25 — **P12-S1 (161) closed**: step 26 checked; four configurations built and measured on Lane B
  (shipped pspGL `37cccafc…`, upgraded `ae9a668` @ 8192 `ae8398e7…` Lane B prefix, pspgu b64 `4903f2d0…`;
  libraries `a70a185a…`/`a04a21e4…`/`c85f7c55…`); bunnymark N=1000 vsync 0 work 56.98/35.39/6.33/3.20 ms
  and vsync 1 median 66.734/50.050/16.683/16.683 ms for C1/C2/C3/C4; r1/r2 ≤0.007 %; 1003 prims → 2/3
  submissions, 2 binds; C4 exact recorded native hashes, C3 byte-identical 2D, C1≡C2; GL control shim and
  gaps documented; evidence `/home/psp/evidence/p12s1/`.
- 2026-12-25 — **P12-S2 (162) closed / Phase 12 done**: step 27 checked; matrix validated
  (`/home/psp/evidence/p12s2/t0-validation.md`), release report published
  (`docs/psp/phases/12-release-gate/report.md`), every Phase 12 gate PASS with evidence, decision recorded:
  finish at configuration 4 (native GU; 3.20 vs 6.33 ms work vs pspGL+batcher, pspGL+batcher not within a few
  percent, no workload needs direct-GU); 0 open sprints remain.
- 2026-12-25 — **P12 optional follow-up (`98a32fd50`)**: guard the five pspgu hooks in `rcore_psp.c`
  (`RLPSP_NATIVE=0` links without the shim); `psp_counters` adds upload counters (`uploads=0`/frame,
  `uploadsAll=2 uploadPixelsAll=17408` startup) and pspGL stats/VRAM via existing `glGetStatisticsuivPSP`
  + `__pspgl_vidmem_avail` (`PSPGLSTATS`, C1–C3 vram_free 1,191,936); native library rebuilt clean
  `bc08fe61…`; native five-sample + batch_check + bunnymark gates exact (`16e3726d…`, `42c4f13f…`,
  `cf4eb72a…`, `3901fc49…`, `b69830b8…`, `ae8132dd…`), bunnymark 16.683 / work 3.127 ms; fresh native
  `bunnymark.prx` staged; cubicmap 3D remains pspGL-vs-native, cooked music streaming stays standard;
  evidence `/home/psp/evidence/p12opt/`; open sprints 0.
- 2026-12-25 — **Phase 16 opened; Sprint 163 (P16-S1) written, not started**: revisit all 184 ported
  rows one by one for cooked assets (PSPA1), 480×272 display quality, native PSPGU performance/memory and
  full single-EBOOT launcher coverage; current launcher has 77 entries (74 native; 72 ledger + 2 benchmarks) of 184 ported rows and no
  `.pspa` files; open sprints 1 (163); next is step 28.
- 2026-12-25 — **Sprint 163 scope trim: 3 direct-GL-only rows removed**: deleted `shapes_rectangle_advanced`,
  `textures_polygon_drawing`, `textures_textured_curve` from `psp-tests/samples/` and the launcher; ledger
  reclassified them `drop` (totals **181 ported / 0 possible / 0 blocked / 46 drop**); launcher now **74
  entries = 72 ledger rows + 2 benchmarks**, all native, rebuilt PRX 2,749,770 B / EBOOT 2,750,134 B;
  Sprint 163 target is **181/181** rows with 109 ledger rows missing from the launcher; open sprints 1 (163).
- 2026-12-25 — **P16-S1 (163) closed / Phase 16 done (recorded gaps)**: 183-entry single native launcher
  built and swept 183/183 in raw and cooked builds; 72 cooked outputs verified (69 deployed); 480×272
  layout audit; Lane A 32 MB launcher boot and cooked-vs-raw load-time table deferred (PSP-1000 not
  reachable); open sprints 0.
- 2026-12-25 — **Phase 17 opened; Sprint 164 (P17-S1) written, not started**: cooked assets become the default/standard path — `PSP_COOKED_ASSETS=1` as the standard library default (opt-out `=0`), both-lane rebuild + gates/load measurement, and the local Galaga port cooked by default (pre-baked 512×256 atlas, `title_shine` 540×36 split, font size 7 + 17 sounds cooked, 6 music streams documented raw, deploy manifest, capture parity/60 fps); tasks T0–T9; evidence `/home/psp/evidence/p17s1/`; 1 open sprint (164); Phase 17 page + Sprint 164 in nav/plan | Phase 17 page; Sprint 164 |
- 2026-12-25 — **164 (P17-S1) closed / Phase 17 done**: `PSP_COOKED_ASSETS ?= 1` standard (Lane B `55d1ef03…` / Lane A `db1e557a…`), gates exact, probes 6/6, launcher 183/183 both arms; Galaga cooked-by-default (25 `ASSET: cooked`, 0 raw decodes, 6 music raw; 25 outputs deployed; fixed-dt stage/glow 0 diff, title glyph-only diff; 60 fps 0/0; PRX 3,717,258 B; boot +183.8 ms on ms0); glow fix T10; Lane A boot gap; open sprints 0.
- 2026-12-25 — **Phase 18 opened; Sprints 165–168 written, not started**: CPU-efficiency phase (no FPS-increase/FPS gate): 165 2D fast paths/bulk APIs/shape trig; 166 text/format/UI cache/timing/default font; 167 load I/O/cooked single-open probe/allocator/BSS; 168 VFPU trig/3D/codegen; baseline evidence `/home/psp/evidence/p18s1..s4/`; open sprints 4 (165–168); docs/nav/plan updated | Phase 18 page; Sprints 165–168 |
- 2026-12-26 — **P18-S1 (Sprint 165) closed**: inline/identity cull + direct rectangle wrappers; `PSP_DrawTextureBatch`/`PSP_DrawSolidRects` (mixed-order pending-batch flush fix, parity PASS(0) at 2050); shape trig combined `PSP_SinCos` per vertex (236 sites; table prototype rejected, `PSP_VFPU_SINCOS=0` libm control); bunnymark M1 work 13.377→11.694 ms / avg 13.455→11.971, M6 public bulk 7.745/11.765 ms, storm 9.148→7.588 ms, shape-heavy 9.598→7.870 ms/f, 7k sprites call/bulk 8.894/4.354 ms, rects 7.981/4.505 ms; gates `16e3726d…`/`b69830b8…`/blend PASS/lights `4fcf7049…`/storm `4c091358…`/scene_2d text `1124a11b…`/shapes PASS; Lane B `3f1baa32…`, Lane A `ceb7a914…` (device unreachable, build only); docs strict; open sprints 3 (166–168) | Sprint 165; `/home/psp/evidence/p18s1/final-summary.md` |
- 2026-12-26 — **P18-S2 (Sprint 166) closed**: TextFormat fast subset (no 1 KB memset; 55-case parity PASS; 36.18→5.22 µs) + manual DrawFPS (39.15→10.23 µs); last-used cache fast paths + `psp_2d_lights` static label via `PSP_TextCacheCreate/Replay` (`text_cache_probe PASS`, hash `c0fc3866`, 160.58→139.78 µs); GetFPS per-frame `frameCounter` sampling + integer rounding (13.33→0.564 µs) and GetTime/InitTimer direct `sceKernelGetSystemTimeWide` (9.48→3.209 µs); lazy PSP default font + lazy glyph images (`LoadFontDefaultGlyphImages`): boot zone 5491→0 µs, unused VRAM −65,536 B / heap −98,144 B, used heap −20,912 B, ImageDrawText `1975e0ec` exact; `text_stress` 0.952→0.801 ms, bunnymark M1 work 11.694→11.538 ms; gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d text `1124a11b…`/font `4298c836…`/lights `4fcf7049…` exact; Lane B `36009afd…`, Lane A `0e26a13a…` (device unreachable); docs strict; open sprints 2 (167–168) | Sprint 166; `/home/psp/evidence/p18s2/final-summary.md` |
- 2026-12-26 — **P18-S3 (Sprint 167) closed**: single-open cooked probe (`pspReadFileStatus`; missing→raw fallback, invalid→warning+zero; shared texture/mesh/wave parsers; `FileExists` gone from cooked hooks), Galaga 25-asset cooked boot **1,919→1,566 ms (−352.6 ms, −18.4 %)** with 25 cooked/0 raw/6 music, cooked loader/media/profile times lower and probes PASS (standard + cooked-only), lazy-font identity regression fixed (`rlpspDefaultFontTextureId`, profile heap 84,944→7,712 PASS); `PSP_ALLOC=0` default kept (slab 13,489→7,468 µs microbench, load_path/Galaga neutral; arena 39,120 B 0 overflows opt-in); `RLPSP2D_MAX_SPRITES` default 12,288→**8,192** (slots 1,179,648→786,432 B, BSS 4,909,448→**4,516,232**, −384 KiB), 12,288 opt-in, 4,096 trial rejected; index/pack negative; batch probe parity PASS(0) 2050/mixed/7000, timings preserved; gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d `1124a11b…`/`4298c836…` exact; `psp-cook` 33/33 OK; Lane B `a869c13a…`, Lane A `7262ff31…` (device unreachable); docs strict; open sprints 1 (168) | Sprint 167; `/home/psp/evidence/p18s3/final-summary.md` |
- 2026-12-26 — **P18-S4 (Sprint 168) closed / Phase 18 done**: fast app trig defaults (`TRIG_VFPU=1`) — showcase 6.261→4.896 ms, storm 7.456/7.279→7.256 ms; `PSP_CULL_FAST=3` + direct `transform`/`xf` in `rlpsp_mesh.c` — 3D 10.696/15.174/16.715→8.005/13.677/14.961 ms; `PSP_GC_SECTIONS=1` + `PSP_GC_LINK=1` — lib text 1,811,057→1,810,410 B, PRX 2D 1,785,554→497,734 B / 3D 1,817,486→512,822 B, with `tools/psp-elf-retain.py` keeping `kcall.S.obj` `.lib.stub` (ME audio restored); `-fno-math-errno`/LTO/`-falign-functions=16` rejected; all gates + raymath PARITY PASS exact; Lane B `d56986c3…`, Lane A `da740906…` (device unreachable); docs strict; open sprints 0 → Phase 18 closed | Sprint 168; `/home/psp/evidence/p18s4/final-summary.md` |

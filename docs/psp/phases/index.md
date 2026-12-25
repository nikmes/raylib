# Phases

The roadmap in [§5 of the memory map](../memory-map.md#5-roadmap) is a sequence, not a schedule. Each phase
below has its own page: what it is about, what has to be true before starting, the tasks, and the exit
criteria that end it.

A phase is not started until the previous one's criteria are met **and recorded**. Work inside a phase happens
in [sprints](../templates/sprint.md), and each sprint names the exit criterion it advances.

Sprints carry two identifiers: `NNN` is the global file/traceability number, and `P<N>-S<n>` is the phase/S
label used in titles, the nav and cross-links. Example: `P6-S2` is sprint 015.

The agreed order of the current open work is kept in the
[open sprint execution plan](../plans/execution-plan.md).

| phase | about | state |
|---|---|---|
| [0 — Baseline](00-baseline/index.md) | fork, branch at 6.2, remotes, docs site | **done** |
| [1 — 6.2 boots on pspGL](01-bring-up-6-2/index.md) | the port's platform file, three stubs, four guards | **done** |
| [2 — Instrumentation](02-instrumentation/index.md) | counters and baselines; nothing measurable yet exists | **done** |
| [3 — pspGL upgrade A/B](03-pspgl-upgrade/index.md) | eleven ready-made commits, measured | **done** — fork `ae9a668` @ 8192 words |
| [4 — rlgl batcher](04-rlgl-batcher/index.md) | collapse per-sprite submission, still on GL | **done** — 1,000 sprites at 60 fps, ceiling 1,600 |
| [5 — Native GU backend](05-native-gu-backend/index.md) | drop OpenGL and pspGL entirely | **done** — 2,375 sprites at 60 fps, 2D byte-identical; `DrawMesh` parity deferred to phase 10 |
| [6 — Textures and VRAM](06-textures-vram/index.md) | swizzle, allocation, residency | **done** — sprints 015, 016, 017; CLUT/mipmaps dropped with measurements; 018 not needed |
| [7 — 2D specialisation](07-2d-specialisation/index.md) | text, tile maps, shapes, particles | **done** — 018–023; all exit criteria; cache strips measured null. Follow-on P7-S7 (133) implemented (driver b63) with a recorded residual: T5 light-pass cost 3.55 ms vs ~1.5 ms target; post-close wave P7-S9..S14 (146, 148–151, 155) **closed** 2026-12-23..25: solid-rect/pinned composite, direct-emitter rejection + `PspBatch` opt-in, state-cache opt-in, text/cooked font, light batching/bake, and the combined integration gate (`d61e1e8a…`/`cf75fa50…`, exact gates, headroom/memory/load report) |
| [8 — Input](08-input/index.md) | pad mapping, nub calibration, edge detection | **done** — P8-S1–S4 closed (5/5, 6/6, 5/5 resolved, 5/5) |
| [9 — Audio](09-audio/index.md) | `sceAudio` output without costing frame time | **done** — route A: 8 sounds + 1 streamed track at 60 fps, 0 dropouts in 18,000 frames, clean close; SAS/ME deferred (P9-S6/S7 dropped); P9-S10 (143) written for audio-adapter hot paths; P9-S11 (154) written for fixed voice/stream layer and ME-only music/streams |
| [10 — 3D and advanced](10-3d-advanced/index.md) | models, RTT, culling, ME options | **done** — P10-S7 re-tested the criteria: 60 fps at N=50, work 11.56 ms, 0 arena resets; lit claim corrected; P10-S8 measured the camera/matrix path (cache 13x, GUM dropped, cull is the cost); P10-S9 closed the framebuffer-rotation defect (8-frame RTT 0 diff, sample 16.683/16.684 ms); P10-S10 closed with the post-audit measurements (VFPU enablement fix, dedup/formats dropped, CULL 0 diff). P10-S60 (144) interior hybrid cull/pointer/layout closed 2026-12-23 (default stays `PSP_CULL_FAST=1`, opt-in `=3`, all gates/Lane A exact); P10-S61 (147) text/runtime texture residuals are written for the post-close wave. **2026-12-14:** P10-S52 landed the thin baked entry and native instanced fast batch; native is now the default (`RLPSP_NATIVE ?= 1`, `NATIVE ?= 1`, driver `PSPGU_VFPU ?= 1`), `-O3` stays the default, and the default native showcase holds **~1500 cubes clean at 60 fps** with frustum culling (1040 without; 1060 was GE-bound) |
| [11 — General optimisation](11-general-optimisation.md) | compiler, libc, allocator, I/O, startup — not the renderer | **done 2026-12-06** — 052–054 closed, 055 6/7 (T2 parked), 056–059 closed; 071/072 deferred, 073 dropped, 074 delivered; P11-S13/S14 VFPU raymath done, P11-S15 (145) trig policy/accuracy written; P11-S16 (153) allocator/scoped arenas/direct asset I/O written. Profile and exit table in 059 |
| [12 — Release gate](12-release-gate/index.md) | four configurations, one report | **done** — P12-S1/S2 (161–162) closed 2026-12-25: four arms measured on Lane B, [release report](12-release-gate/report.md) published, all gates evaluated, decision: finish at configuration 4 (native GU; 3.20 vs 6.33 ms work vs pspGL+batcher) |
| [13 — Samples porting](13-samples-porting/index.md) | the whole upstream example corpus (227 samples, 8 categories) as a gated regression suite | **done** — closed 2026-12-25 (P13-S18 + residual follow-up); ledger **181/227 ported** (core 35, shapes 43, textures 30, text 13, models 28, shaders 19, audio 11, others 2), **0 possible**, **0 blocked**, **46 drop** (3 direct-GL-only rows removed 2026-12-25); all eight categories audited; 181/181 ported rows verified (sample dir + two identical captures + `DONE`/`PASS` log, `t1-verify.tsv`); waves closed: P13-S8 `G3`, P13-S16 `G9` (19 rewrites/17 drops), P13-S9/S10 `G4` (RTT), P13-S11 features, P13-S14 text, P13-S15 models (27 ports/1 blocked/4 drop), P13-S17 others, P13-S18 exit audit + follow-up (all 8 blocked rows resolved: 5 input testbeds, `text_font_loading` G3 rewrite, `models_loading_m3d` after `m3d.h` unaligned-read fix — libraries rebuilt Lane B `e09fa584…` / Lane A `1d3e63ca…`, `audio_sound_positioning` 3D rewrite; gates exact `basic_shapes` `16e3726d…` / `batch_check` `b69830b8…` / `blend_gate PASS` / `scene_3d`, Lane A 32 MB `16e3726d…`; evidence `/home/psp/evidence/p13s18/`) |
| [14 — PSP Raylib Games](14-raylib-games/index.md) | complete third-party games as integration tests; first target CppGalaga v3 (224×288, 2D, audio) | **done** — six sprints (082–084, 102, 104, 105); galaga at 60 fps, 0 underruns/300 s, `fail=0 evict=0 reload=0`; P14-S2 T5 (load timing) dropped unmeasured; **P14-S7 (Wolf3D) dropped 2026-12-15**; port code stays outside this repo |
| [15 — Asset pipeline](15-asset-pipeline/index.md) | host-side cookers (PSPA1 textures/meshes/audio/fonts; tilemap later) plus opt-in raylib-style loaders | **done** — P15-S1..S5 (137, 138, 139, 142, 152) closed 2026-12-24; standard + cooked-only profile gates exact, Lane A 32 MB PASS |
| [16 — Cooked corpus and 480×272 launcher](16-corpus-cooked-480p/index.md) | revisit all 181 ported samples one by one; cook assets; full single-EBOOT launcher; 480×272 display | **done** — P16-S1 (163) implemented: 183-entry launcher, 183/183 raw+cooked sweep pass, 69 deployed cooked outputs, layout audit; Lane A/load-time gaps recorded |
| [17 — Cooked assets by default](17-cooked-default/index.md) | promote `PSP_COOKED_ASSETS=1` to the standard library default; cook the local Galaga port (pre-baked atlas, split `title_shine`, font, 17 sounds) with raw fallback and capture parity | **done** — P17-S1 (164) implemented on Lane B: `PSP_COOKED_ASSETS=1` default (Lane B `55d1ef03…` / Lane A `db1e557a…`), gates/probes/launcher 183/183 both arms, Galaga 25 cooked loads/0 raw decodes/6 music raw, fixed-frame parity 0 diff, 60 fps/0 audio underruns, glow fix; Lane A boot gap |
| [18 — CPU efficiency and headroom](18-cpu-efficiency/index.md) | reduce per-frame CPU, boot/load CPU and memory footprint (2D fast paths/bulk APIs, text/format/timing, load/cooked probe/memory, VFPU trig/3D/codegen) with **no FPS-increase gate** | **open** — Sprints 165–168 written, not started |

Notes on ordering that are easy to get wrong:

- **We deviated from the sequence twice, and both deviations are deliberate.** Sprint 010 ran a *probe* inside
  phase 6 before phase 5 because the answer — is fill texel-byte-bound? — decided whether phase 5 was worth
  building. It came back no (fill is rasterisation-rate-bound), so phase 5's case is smaller than it looked and
  phase 6's own deliverable (residency, eviction, per-texture formats) still cannot start: it needs a driver that
  owns VRAM, which is phase 5. A probe is not the phase it lives in; the dependencies below are unchanged.
- **Phase 7's draw rejection does not depend on 5 or 6.** Skipping off-screen draws happens above the driver, in
  rlgl or the batch, so it can be measured before a backend exists — but only on a benchmark whose overdraw is not
  bunnymark's 9.4×.

- **Phase 2 before phase 3 and 4.** Without counters there is no way to attribute a gain to a change, and the
  first two optimisations available are ones we did not write.
- **Input and audio are late, not unimportant.** They are independent of the renderer, they do not block the
  measurements, and starting them early would mix two kinds of risk in one debug session.
- **Phase 11 sits after the renderer phases on purpose.** It profiles the frame and load path those phases
  produce; running it earlier would tune a workload that is about to change.
- **Phase 13 is continuous, not a successor to 12.** It consumes the capabilities of phases 5–11 as they land
  and never blocks them; wave 0 (12 drop-in samples) needs no new capability.

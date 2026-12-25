# Sprint 166 (P18-S2) — Text formatting, UI cache and timing overhead

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S2 |
| Branch / base commit | `master` @ `1c1496c88` (Sprint 164 closed); native libraries Lane B `55d1ef03…` / Lane A `db1e557a…`, `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | library build(s) + sample/probe builds; record `libraylib.a` sha256 and captures |
| Tasks | 0/6 done |
| Status | **Open** — written, not started |

## 0. Handover

**Situation.** Text rendering itself is already fast (P7-S12/S13 glyph-run emitter and
tables), but around it there is avoidable CPU: `TextFormat()` memsets a full 1 KB buffer and calls
`vsnprintf` on every call (`src/rtext.c:2729`); `DrawFPS()` uses `TextFormat("%2i FPS")` every
frame; `DrawTextEx` scans small cache tables for metrics/glyph/index on every call
(`src/rtext.c:1377,1496,1645`); `GetFPS()` calls `GetTime()` (`clock_gettime` + double) each call;
and the default font is eagerly built at boot (`src/rtext.c:158`, 5.7 ms + 65 KB VRAM) with 224
per-glyph `ImageFromImage` allocations. `text_stress` shows `memset` 10.6 %, `_svfprintf_r` 5.3 %
and `textScaledCacheEnsure` 2.9 % of user samples.

**Read before acting**, in this order:

1. [Phase 18](../phases/18-cpu-efficiency/index.md) — adoption rule (no FPS gate).
2. [Sprint 147](../sprints/147-phase10-text-and-runtime-texture.md), [Sprint 150](../sprints/150-phase7-text-run-and-cooked-font.md),
   [Sprint 152](../sprints/152-phase15-cooked-only-profile.md) and
   `/home/psp/evidence/p7s12/final-summary.md`, `/home/psp/evidence/p7s14/final-summary.md`.
3. `src/rtext.c` (`TextFormat` ~2729, `DrawFPS` ~1293, `DrawTextEx` ~1645, caches ~1322-1500,
   `LoadFontDefault` ~158, `GetFontDefault` ~352, `PSP_TextCache*` ~2199), `src/rcore.c`
   (`GetFPS` ~1700, `EndDrawing`/timing), `src/platforms/rcore_psp.c` (`GetTime` ~573),
   `src/rcore.c:720-737` (`LoadFontDefault` call), `src/rtext.c:318` (cooked-only lazy restore).
4. Samples/probes: `psp-tests/profile/text_stress`, `psp-tests/load_path`, `psp-tests/heap_probe`,
   `psp_2d_bunnymark` (HUD `TextFormat("%d bunnies ... %d fps", GetFPS())`), any sample using
   `DrawFPS`.

**First action.** Run T0: baseline `text_stress` (VSYNC=0), `load_path` / boot-zone font timing,
`heap_probe`, `psp_2d_bunnymark` HUD overhead; record `memset`/`_svfprintf_r`/`DrawTextEx`/
`textScaledCacheEnsure` shares and default-font boot/VRAM in `/home/psp/evidence/p18s2/`.

**Hard rules.**

- **Native PSPGU only** (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver `b64`).
- **No FPS gate.** Adopt on `work`/user CPU, boot/load time or memory reduction; FPS is context
  only.
- **Exact text output.** Fast formatters must produce byte-identical strings for supported formats,
  including width/padding/truncation; unsupported formats fall back to `vsnprintf`. Text capture
  gates must remain exact (`scene_2d MODE=text`, `scene_2d MODE=font`, `basic_shapes`,
  `batch_check`, text_stress captures).
- **Public API additive only.** `PSP_TextCache*` and any new helper must not break existing calls
  or desktop builds.
- **Font compatibility.** Lazy/default-font changes must keep `GetFontDefault()`,
  `ImageDrawTextEx`/`DrawText` and shapes texture behaviour identical; preserve cooked-only gates.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check
make -C psp-tests/profile/text_stress clean && make -C psp-tests/profile/text_stress NATIVE=1 -j8
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1 -j8
make -C psp-tests/heap_probe clean && make -C psp-tests/heap_probe NATIVE=1 -j8
make -C psp-tests/samples/psp/psp_2d_bunnymark clean && make -C psp-tests/samples/psp/psp_2d_bunnymark NATIVE=1 MODE=1 COUNT=7000 FRAMES=120 VSYNC=0 -j8
# PSP_BOOT_ZONES=1 for the boot-zone font measurement:
make -C psp-tests/basic_shapes clean && make -C psp-tests/basic_shapes NATIVE=1 PSP_BOOT_ZONES=1 -j8
```

**Do not touch.** Renderer geometry/bulk paths (165), load/cooked probe/memory BSS (167), audio,
driver, upstream desktop behaviour; third-party game assets stay local-only.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Reduce CPU spent on text/UI plumbing and per-frame timing without changing rendered output or
semantics: lower `text_stress`/HUD CPU (formatting, cache lookup), lower default-font boot/VRAM,
and avoid redundant clock/double calls in `GetFPS`/timing. **No FPS increase is required.**

## 2. Why now

After glyph-run rendering and cooked fonts, the remaining text CPU is wrapper/formatting/cache
overhead and eager boot work. Every sample and app draws HUD/FPS text and calls `TextFormat`; the
default font is paid even when unused. These are low-risk CPU/boot/memory wins that cross the whole
library.

## 3. Scope

**In:** `src/rtext.c` (`TextFormat`, `DrawFPS`, `DrawTextEx` cache fast lookup, static text cache,
`LoadFontDefault`/`GetFontDefault`), `src/rcore.c` (`GetFPS`, timing/`WaitTime` if affected),
`src/platforms/rcore_psp.c` (`GetTime`), sample/probe usage of `DrawFPS`/`TextFormat` where it
demonstrates adoption, docs/evidence.

**Out:** glyph vertex emission redesign; renderer bulk APIs (165); load/probe/BSS changes (167);
VFPU trig/3D/compiler rollout (168); driver changes; non-native builds.

## 4. Preconditions

- [ ] Lane B free; driver `b64`; default library recorded; all builds native PSPGU.
- [ ] `text_stress`, `load_path`, `heap_probe`, `scene_2d` text/font captures and `basic_shapes`/
      `batch_check`/`blend_gate` baselines refreshed.
- [ ] Default-font boot zone and VRAM baseline measured (5.7 ms / 65 KB reference from P15-S5).
- [ ] T0 baseline written under `/home/psp/evidence/p18s2/`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and hot-path census.** Measure `text_stress` work/user/top symbols, `TextFormat` calls, `DrawFPS`/HUD cost, cache-ensure cost, `GetFPS`/`GetTime` cost, default-font boot zone + VRAM, `load_path` font timings; record gate captures. | `todo` | baseline archived with exact numbers/hashes | `/home/psp/evidence/p18s2/t0-baseline.md` |
| T1 | **TextFormat/DrawFPS fast paths.** Remove the full 1 KB `memset` from `TextFormat` (only initialise/terminate what `vsnprintf` needs), add a fast path for common integer/string formats (`%d/%i/%u/%s/%%`, widths/padding) with exact fallback to `vsnprintf`, and replace `DrawFPS`'s `TextFormat` call with a small manual formatter. Verify byte-identical output on a generated test matrix and existing captures. | `todo` | format output identical vs old implementation on matrix; text_stress/HUD `memset`/`_svfprintf_r` CPU lower; gates exact | unit/host matrix, device logs |
| T2 | **Text cache and static UI adoption.** Add a last-used pointer fast path in `textGlyphCacheEnsure`/`glyphIndexCacheEnsure`/`textScaledCacheEnsure`; benchmark short repeated `DrawTextEx` calls; document and, where appropriate, use `PSP_TextCacheCreate/Replay` for static HUD labels in a sample; keep dynamic text path unchanged. | `todo` | cache lookup CPU lower; `PSP_TextCache` probe/captures exact; no regression for multi-font/multi-size sequences | profiles/logs, probe |
| T3 | **Timing/FPS overhead.** Make `GetFPS` avoid a fresh `GetTime` clock/double call per invocation (use cached frame time or accumulate frame deltas), replace `roundf` with simple integer conversion, and evaluate `GetTime` via direct `sceKernelGetSystemTimeWide` vs `clock_gettime`; preserve timer/FPS semantics and all time-based tests. | `todo` | per-frame `GetFPS`/`GetTime` cost lower (micro/bench); `GetFrameTime`/FPS behaviour matches; gates exact | microbench/logs |
| T4 | **Lazy or pre-baked default font.** Make the default font lazy for all PSP builds (as already done for `PSP_COOKED_ONLY`) and/or pre-bake its 128×128 atlas/glyph metadata; avoid 224 eager `ImageFromImage` allocations (lazy glyph images or remove when proven unused); keep `ImageDrawText` working. Measure boot font zone, heap and VRAM. | `todo` | boot font zone and VRAM lower (or unchanged if used); gates/captures exact; `ImageDrawText`/default-font tests pass | boot-zone log, heap_probe, captures |
| T5 | **Validation, docs and close.** Run gates/probes/captures, record CPU/boot/VRAM deltas; update Phase 18 page, memory-map, text/API docs; `mkdocs build --strict`; commit/push; lanes free; archive evidence. | `todo` | docs strict; gates exact; evidence complete; no FPS gate used | commit, `/home/psp/evidence/p18s2/` |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| text correctness | exact strings/captures for all existing gates | — | — |
| text/UI CPU | `text_stress`/HUD `work`/user lower than baseline (no FPS requirement) | — | — |
| format CPU | `memset`/`_svfprintf_r` share lower; buffer bytes cleared per call ≤ minimal | — | — |
| timing | `GetFPS` clock/double cost lower; FPS/time semantics identical | — | — |
| boot/memory | default-font boot and/or VRAM lower when font unused; no regression when used | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | text_stress | work / user symbols | 0.931 ms; DrawTextEx 47.8, memset 10.6, _svfprintf_r 5.3, scaledCache 2.9 | p7s14 |
| baseline | Lane B | default font | boot zone / VRAM | 5,723 µs / ~65 KB | P15-S5 |
| baseline | Lane B | load_path | font_atlas | ~50,445 µs | p7s14 |
| change | | | | | |

## 8. Exit criteria

- [ ] `TextFormat` no longer clears 1 KB per call; fast format path exact on the test matrix;
      `DrawFPS` avoids `vsnprintf`.
- [ ] Cache fast lookups and static text adoption measured; text_stress/HUD CPU lower with exact
      captures.
- [ ] `GetFPS`/`GetTime` redundant call/double overhead removed or reduced with identical timing
      semantics.
- [ ] Default font lazy/pre-baked path adopted for PSP with lower unused-font boot/VRAM; all font
      and shape gates exact.
- [ ] Evidence/docs/commit complete; lanes free; **no FPS-increase gate used**.

## 9. Result

_Not implemented yet._

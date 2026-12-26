# Sprint 166 (P18-S2) — Text formatting, UI cache and timing overhead

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S2 |
| Branch / base commit | `master` @ `7004b8215` (Sprint 165 closed); native libraries Lane B `36009afd…` / Lane A `0e26a13a…`, `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / 2026-12-26 (implemented, validated, closed) |
| Build number(s) | Lane B `36009afd…` (text 1,810,277 / data 103,542 / bss 4,909,448), Lane A `0e26a13a…`; control probes `text_cpu_probe`, `font_lazy_probe` |
| Tasks | 6/6 done |
| Status | **Closed** — implemented and validated 2026-12-26 on Lane B; Lane A built/installed (device unreachable) |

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

**Readiness review (2026-12-26, `7004b8215`; evidence `/home/psp/evidence/p18s2/t0-baseline.md`).**
- **Base/tree:** Lane B free; driver `b64` (`4903f2d0…`); Lane B library `3f1baa32…`
  (Sprint 165); all commands native PSPGU. Lane A device unreachable (build/install only).
- **Confirmed facts:** `TextFormat` has 4×1 KB static buffers, `memset`s 1 KB and always
  calls `vsnprintf`; `DrawFPS` calls `TextFormat("%2i FPS")`; the three text caches scan
  from slot 0 every call; `GetFPS` calls `GetTime()` on every invocation; `GetTime` uses
  `clock_gettime` (raw 7.04–7.57 µs vs `sceKernelGetSystemTimeWide` 0.837 µs);
  `LoadFontDefault` runs eagerly in `InitWindow` (boot zone 5491 µs, VRAM 65,540 B) and
  allocates 224 glyph images used only by `ImageTextEx`/`ImageDrawText`.
- **Baseline:** `text_stress` 0.952 ms; TextFormat 29–36 µs/call; DrawFPS 39 µs/call;
  `GetFPS` 13.3 µs/call; `GetTime` 9.48 µs/call; empty/default-font `heap_probe` VRAM
  65,540 B; gates from 165 (`16e3726d…`, `b69830b8…`, blend PASS, scene_2d text
  `1124a11b…`, light `4fcf7049…`).
- **Plan/edge rules:** fast TextFormat subset only (`d/i/u/x/X/c/s/%`, handled flags,
  width, `%s` precision) with `va_copy` + `vsnprintf` fallback for everything else
  (length modifiers, `*`, floats, `#`, NULL `%s`) and exact truncation; FPS samples once
  per completed frame via `frameCounter` (not per call); `GetTime`/`InitTimer` share the
  kernel microsecond counter; PSP default font lazy for all builds with glyph images
  materialised on first `ImageTextEx`; adopt `PSP_TextCacheCreate/Replay` for the static
  `psp_2d_lights` label. No blockers; proceed T0 → T1–T4 → T5.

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

- [x] Lane B free; driver `b64`; default library recorded; all builds native PSPGU.
- [x] `text_stress`, `load_path`, `heap_probe`, `scene_2d` text/font captures and `basic_shapes`/
      `batch_check`/`blend_gate` baselines refreshed.
- [x] Default-font boot zone and VRAM baseline measured (5491 µs / 65,540 B; P15-S5 reference 5723 µs).
- [x] T0 baseline written under `/home/psp/evidence/p18s2/`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline and hot-path census.** Measure `text_stress` work/user/top symbols, `TextFormat` calls, `DrawFPS`/HUD cost, cache-ensure cost, `GetFPS`/`GetTime` cost, default-font boot zone + VRAM, `load_path` font timings; record gate captures. | `done` | baseline archived with exact numbers/hashes | `t0-baseline.md`, `t0-probe2.log`, `t0-text_stress.log`, `t0-load_path.log`, `t0-heap_probe.log`, `t0-bootzone.log`, `t0-font_lazy.log` |
| T1 | **TextFormat/DrawFPS fast paths.** Remove the full 1 KB `memset` from `TextFormat` (only initialise/terminate what `vsnprintf` needs), add a fast path for common integer/string formats (`%d/%i/%u/%s/%%`, widths/padding) with exact fallback to `vsnprintf`, and replace `DrawFPS`'s `TextFormat` call with a small manual formatter. Verify byte-identical output on a generated test matrix and existing captures. | `done` | format output identical vs old implementation on matrix; text_stress/HUD `memset`/`_svfprintf_r` CPU lower; gates exact | `pspTextFormatSupported/Fast` + manual `DrawFPS`; 55-case parity PASS; TextFormat 36.18→5.22 µs, FPS format 29.82→1.69 µs, DrawFPS 39.15→10.23 µs; `text_stress` 0.952→0.801 ms |
| T2 | **Text cache and static UI adoption.** Add a last-used pointer fast path in `textGlyphCacheEnsure`/`glyphIndexCacheEnsure`/`textScaledCacheEnsure`; benchmark short repeated `DrawTextEx` calls; document and, where appropriate, use `PSP_TextCacheCreate/Replay` for static HUD labels in a sample; keep dynamic text path unchanged. | `done` | cache lookup CPU lower; `PSP_TextCache` probe/captures exact; no regression for multi-font/multi-size sequences | last-used checks + `psp_2d_lights` static label via `PSP_TextCacheCreate/Replay`; `text_cache_probe PASS` hash `c0fc3866`, 160.58→139.78 µs; DrawText 4.192→4.056 µs, MeasureTextEx 1.512→1.497, GetGlyphIndex 0.877→0.864; lights capture exact |
| T3 | **Timing/FPS overhead.** Make `GetFPS` avoid a fresh `GetTime` clock/double call per invocation (use cached frame time or accumulate frame deltas), replace `roundf` with simple integer conversion, and evaluate `GetTime` via direct `sceKernelGetSystemTimeWide` vs `clock_gettime`; preserve timer/FPS semantics and all time-based tests. | `done` | per-frame `GetFPS`/`GetTime` cost lower (micro/bench); `GetFrameTime`/FPS behaviour matches; gates exact | `GetFPS` per-frame `frameCounter` sampling + integer rounding; `GetTime`/`InitTimer` direct `sceKernelGetSystemTimeWide`; GetFPS 13.33→0.564 µs, GetTime 9.48→3.209 µs; vsync/time tests unchanged |
| T4 | **Lazy or pre-baked default font.** Make the default font lazy for all PSP builds (as already done for `PSP_COOKED_ONLY`) and/or pre-bake its 128×128 atlas/glyph metadata; avoid 224 eager `ImageFromImage` allocations (lazy glyph images or remove when proven unused); keep `ImageDrawText` working. Measure boot font zone, heap and VRAM. | `done` | boot font zone and VRAM lower (or unchanged if used); gates/captures exact; `ImageDrawText`/default-font tests pass | lazy PSP default font + lazy glyph images (`LoadFontDefaultGlyphImages`); boot zone 5491→0 µs, VRAM −65,536 B unused, heap −98,144 B unused / −20,912 B used; ImageDrawText hash `1975e0ec` exact; `heap_probe` used VRAM unchanged |
| T5 | **Validation, docs and close.** Run gates/probes/captures, record CPU/boot/VRAM deltas; update Phase 18 page, memory-map, text/API docs; `mkdocs build --strict`; commit/push; lanes free; archive evidence. | `done` | docs strict; gates exact; evidence complete; no FPS gate used | `final-summary.md`; gates `16e3726d…`, `b69830b8…`, blend PASS, scene_2d text `1124a11b…` / font `4298c836…`, lights `4fcf7049…`; docs strict; commit pushed; lanes free; Lane A build/install only |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.
- 2026-12-26 — readiness review at `7004b8215` and implementation on Lane B (`36009afd…`), Lane A built/installed (`0e26a13a…`, device unreachable). T0 baseline archived (`t0-baseline.md`): `text_stress` 0.952 ms, TextFormat 29–36 µs/call, DrawFPS 39 µs/call, GetFPS 13.3 µs, GetTime 9.48 µs, boot zone 5491 µs, VRAM 65,540 B. T1 fast TextFormat subset with `va_copy`/`vsnprintf` fallback + truncation parity, manual DrawFPS; 55-case matrix PASS; TextFormat 36.18→5.22 µs, FPS 29.82→1.69 µs, DrawFPS 39.15→10.23 µs; `text_stress` 0.952→0.801 ms (−15.9 %), bunnymark M1 work 11.694→11.538 ms. T2 last-used fast path in all three cache ensures; `text_cache_probe PASS` hash `c0fc3866` (baseline arm 160.58→cache 139.78 µs), DrawText/MeasureTextEx/GetGlyphIndex small reductions; `psp_2d_lights` static `"2D lights"` label adopted via `PSP_TextCacheCreate/Replay`, capture `4fcf7049…` exact. T3 GetFPS samples once per frame via `frameCounter` and integer rounding (13.33→0.564 µs), GetTime/InitTimer use `sceKernelGetSystemTimeWide` (9.48→3.209 µs; raw 0.837 vs 7.04–7.57 µs). T4 lazy default font for all PSP + lazy glyph images materialised in `ImageTextEx`: boot zone 5491→0 µs, unused heap −98,144 B / VRAM −65,536 B, loaded heap −20,912 B, explicit load 4,396 µs, ImageDrawText hash `1975e0ec` exact. T5 gates exact (`16e3726d…`, `b69830b8…`, blend PASS, scene_2d text `1124a11b…` / font `4298c836…` mismatches=0, lights `4fcf7049…`); evidence `final-summary.md`; docs strict; lanes free.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| text correctness | exact strings/captures for all existing gates | 55-case format matrix PASS; gates `16e3726d…`, `b69830b8…`, blend PASS, scene_2d `1124a11b…`/`4298c836…`, lights `4fcf7049…` | `[measured: Lane B, P18-S2]` |
| text/UI CPU | `text_stress`/HUD `work`/user lower than baseline (no FPS requirement) | `text_stress` 0.952→**0.801 ms** (−15.9 %); bunnymark M1 work 11.694→**11.538 ms** | `[measured: Lane B, P18-S2]` |
| format CPU | `memset`/`_svfprintf_r` share lower; buffer bytes cleared per call ≤ minimal | `TextFormat` no longer clears 1 KB; 36.18→**5.22 µs** (FPS 29.82→1.69); DrawFPS 39.15→**10.23 µs** | `[measured: Lane B, P18-S2]` |
| timing | `GetFPS` clock/double cost lower; FPS/time semantics identical | GetFPS 13.33→**0.564 µs**; GetTime 9.48→**3.209 µs**; vsync/time samples unchanged | `[measured: Lane B, P18-S2]` |
| boot/memory | default-font boot and/or VRAM lower when font unused; no regression when used | boot zone 5491→**0 µs (lazy)**; unused heap **−98,144 B**, VRAM **−65,536 B**; used heap −20,912 B; VRAM used unchanged; ImageDrawText exact | `[measured: Lane B, P18-S2]` |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | text_stress | work / user symbols | 0.931 ms; DrawTextEx 47.8, memset 10.6, _svfprintf_r 5.3, scaledCache 2.9 | p7s14 |
| baseline | Lane B | default font | boot zone / VRAM | 5,723 µs / ~65 KB | P15-S5 |
| baseline | Lane B | load_path | font_atlas | ~50,445 µs | p7s14 |
| baseline | Lane B `3f1baa32…` | text_stress 600 VSYNC=0 | avg / fps | 0.952 ms / 1050.3 | T0 refresh |
| baseline | Lane B `3f1baa32…` | TextFormat / DrawFPS / GetFPS / GetTime | µs/call | 36.18 / 39.15 / 13.33 / 9.48 | `text_cpu_probe` |
| baseline | Lane B `3f1baa32…` | boot zone / VRAM / heap unused | µs / B | 5491 µs / 65,540 B / 1,638,512 B | `font_lazy_probe` + bootzone |
| change | Lane B `36009afd…`, b64 | text_stress 600 VSYNC=0 | avg / fps | **0.801 ms** / 1248.2 | −15.9 % avg |
| change | Lane B `36009afd…`, b64 | TextFormat / DrawFPS / GetFPS / GetTime | µs/call | **5.22 / 10.23 / 0.564 / 3.209** | `final-probe.log` |
| change | Lane B `36009afd…`, b64 | bunnymark MODE=1 7k | work / avg | 11.538 / 11.884 ms | T3 HUD win, no FPS gate |
| change | Lane B `36009afd…`, b64 | TextFormat matrix | parity | 55/55 PASS | includes NULL `%s`, flags, truncation, fallbacks |
| change | Lane B `36009afd…`, b64 | font lazy | boot / unused heap / unused VRAM / loaded heap | 0 µs / 1,540,368 B / 1,114,624 B / 1,617,600 B | ImageDrawText `1975e0ec` exact |
| change | Lane B `36009afd…`, b64 | text_cache_probe | text_us baseline/cache, hash | 160.58 / 139.78, `c0fc3866` | PASS |
| change | Lane B `36009afd…`, b64 | gates | captures | `16e3726d…`, `b69830b8…`, blend PASS, `1124a11b…`, `4298c836…`, `4fcf7049…` | all exact |

## 8. Exit criteria

- [x] `TextFormat` no longer clears 1 KB per call; fast format path exact on the test matrix;
      `DrawFPS` avoids `vsnprintf`.
- [x] Cache fast lookups and static text adoption measured; text_stress/HUD CPU lower with exact
      captures.
- [x] `GetFPS`/`GetTime` redundant call/double overhead removed or reduced with identical timing
      semantics.
- [x] Default font lazy/pre-baked path adopted for PSP with lower unused-font boot/VRAM; all font
      and shape gates exact.
- [x] Evidence/docs/commit complete; lanes free; **no FPS-increase gate used**.

## 9. Result

Implemented and closed 2026-12-26. Lane B library `36009afd…` (text 1,810,277 / data
103,542 / bss 4,909,448; +7,865 text / +20 bss vs 165), Lane A `0e26a13a…` (same
sections, device unreachable so build/install only); driver `b64` unchanged.

Adopted changes:

- **T1** — `TextFormat()` drops the 1 KB `memset` and formats a conservative common subset
  (`d/i/u/x/X/c/s/%`, flags `-+0`/space, width, `%s` precision) with exact truncation and a
  `va_copy` + `vsnprintf` fallback for everything else; `DrawFPS()` formats `%2i FPS`
  manually. 55-case parity matrix PASS; TextFormat 36.18→5.22 µs (3-arg) / 29.82→1.69 µs
  (`%2i FPS`), DrawFPS 39.15→10.23 µs.
- **T2** — last-used pointer fast paths in `textGlyphCacheEnsure`, `glyphIndexCacheEnsure`
  and `textScaledCacheEnsure`; `psp_2d_lights` static `"2D lights"` label uses
  `PSP_TextCacheCreate/Replay` (capture `4fcf7049…` exact). `text_cache_probe PASS`
  (`c0fc3866`, 160.58→139.78 µs; DrawText/MeasureTextEx/GetGlyphIndex small reductions).
- **T3** — `GetFPS()` samples once per completed frame from `CORE.Time.frameCounter` and
  frame deltas (no `GetTime()` per call, integer half-up instead of `roundf`), GetFPS
  13.33→0.564 µs; `GetTime()`/`InitTimer()` use `sceKernelGetSystemTimeWide()` directly
  (9.48→3.209 µs; raw 0.837 vs 7.04–7.57 µs).
- **T4** — lazy default font for all PSP builds + lazy glyph images materialised on first
  `ImageTextEx`/`ImageDrawText` (`LoadFontDefaultGlyphImages`); boot zone 5491→0 µs,
  unused heap −98,144 B, unused VRAM −65,536 B, loaded heap −20,912 B, explicit load
  4,396 µs; ImageDrawText hash `1975e0ec` exact; gates and `heap_probe` used-VRAM unchanged.

Overall: `text_stress` 0.952→0.801 ms (−15.9 %), bunnymark M1 work 11.694→11.538 ms;
all gates exact (`16e3726d…`, `b69830b8…`, blend PASS, scene_2d text `1124a11b…`, font
`4298c836…`, lights `4fcf7049…`). Evidence `/home/psp/evidence/p18s2/final-summary.md`.
Follow-ups: Lane A runtime gates when the PSP-1000 is reachable; pre-existing `scene_2d`
Makefile native wrap flags omit `pspguNativeTexImage2D/SubImage2D` (gated with `WRAP=0`);
bunnymark first frame shows a one-time +2 binds/unbinds from lazy shapes-texture switch.

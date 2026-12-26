# Sprint 167 (P18-S3) — Asset load I/O, cooked probe and memory footprint

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S3 |
| Branch / base commit | `master` @ `f3cf3c12c` (Sprint 166 closed); native libraries Lane B `a869c13a…` / Lane A `7262ff31…`, `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / 2026-12-26 (implemented, validated, closed) |
| Build number(s) | Lane B `a869c13a…` (text 1,811,057 / data 103,542 / bss 4,516,232), Lane A `7262ff31…` (same sections); opt-in `PSP_ALLOC=1` / `PSP_COOKED_ONLY=1` builds tested and default restored |
| Tasks | 6/6 done |
| Status | **Closed** — implemented and validated 2026-12-26 on Lane B; Lane A built/installed (device unreachable) |

## 0. Handover

**Situation.** `PSP_COOKED_ASSETS=1` is now the standard default and Galaga/corpus boots use cooked
assets, but transparent resolution does a `FileExists` probe and then opens the same file again in
`PSP_TryLoadCookedTexture/Wave/Font/Mesh` (`src/platforms/rlpsp_asset.c:73-112, 242-255, 447-456`).
The loader probe measures `FileExists` at ~0.25 ms per miss and ~0.57 ms per hit; 25 Galaga assets
≈ 14 ms boot probing, 41 cooked launcher loads also pay it. `load_path` still records font atlas
~50 ms and asset I/O is per-file; load arena/slab allocation exist but are opt-in; BSS is 4.9 MB,
including `rlpsp2dSlots[2][2×12288]` ≈ 1.18 MB (`src/platforms/rlpsp_2d.c:33-36`), which burdens
PSP-1000 memory/cache pressure.

**Read before acting**, in this order:

1. [Phase 18](../phases/18-cpu-efficiency/index.md) — adoption rule (no FPS gate).
2. [Phase 15](../phases/15-asset-pipeline/index.md), [Sprint 152](../sprints/152-phase15-cooked-only-profile.md),
   [Sprint 153](../sprints/153-phase11-allocator-and-direct-io.md),
   [Sprint 164](../sprints/164-phase17-cooked-default.md).
3. `/home/psp/evidence/p17s1/` (`boot-{raw,cooked}.log`, `readiness-summary.md`, `cook-manifest.tsv`),
   `/home/psp/evidence/p11s16/final-summary.md` (allocator/arena/I/O),
   `/home/psp/evidence/p7s14/final-summary.md` (load_path/memory).
4. `src/platforms/rlpsp_asset.c` (`pspCookedSiblingPresent` ~73, try-loaders ~100/242/447, font
   parse ~265, model loaders), `src/platforms/rcore_psp.c` (`pspLoadFileDataIo` ~76,
   `PSP_LoadTextureCooked` ~492, `FileExists` callers), `src/rtextures.c` / `rtext.c` / `raudio.c`
   hooks, `src/platforms/rlpsp_mem.{c,h}`, `src/platforms/rlpsp_2d.c` (BSS/slots),
   `src/Makefile` (`PSP_ALLOC`, `PSP_LOAD_IO`, `PSP_COOKED_ONLY`), `src/config.h`.

**First action.** Run T0: baseline Lane B boot/load (Galaga cooked/raw logs, launcher sweep load
seconds, `load_path`), `FileExists` probe timings, RAM/VRAM/BSS; record in
`/home/psp/evidence/p18s3/`. Lane A boot check if reachable; record unreachable as a gap.

**Readiness review (2026-12-26, `f3cf3c12c`; evidence `/home/psp/evidence/p18s3/t0-baseline.md`).**
- **Base/tree:** Lane B free; driver `b64`; Lane B library `36009afd…` (Sprint 166);
  Lane A `0e26a13a…`; host `psp-cook` tests `Ran 33 tests ... OK`; all builds native PSPGU.
  Lane A device unreachable (build/install only).
- **Confirmed facts:** every transparent cooked hook does `FileExists()` then reopens the
  sibling; `FileExists` probe G is 260.6 µs miss / 571.1 µs hit per call; `rlpsp2dSlots`
  is 1,179,648 B of BSS (12,288 sprites); `PSP_ALLOC=0` default / `1` opt-in slab and
  load arena exist; baseline probes: `cooked_loader_probe PASS`, `cooked_media_probe
  PASS`, `cooked_profile_probe` **failed** its heap check (84,944 B) because Sprint 166's
  lazy default font is forced by `UnloadFont()`/`ImageTextEx()` texture-id comparisons
  (fix included in this sprint); Galaga cooked boot 1,919–1,921 ms with 25 `ASSET:
  cooked`; `load_path` 116,171/1,146/12,876/7,790/2,092/24,549/8,847/50,734 µs;
  `mem_probe` mode0 13,592 µs.
- **Plan/edge rules:** status-aware single open (`pspReadFileStatus`: open fail → raw
  fallback; opened-invalid → existing warning + zeroed handle), shared blob parsers for
  texture/mesh/wave; keep `PSP_COOKED_ONLY`; fix lazy-font identity checks without
  loading; lower pinned-slot default to 8,192 (4,096 trial regressed 7,000-sprite timing
  ~2×) with 12,288 opt-in; re-measure allocator/arena; evaluate index/pack with numbers.
  No blockers; proceed T0 → T1–T4 → T5.

**Hard rules.**

- **Native PSPGU only** (`NATIVE=1`, `RLPSP_NATIVE=1`, `PSP_BATCH=1`, driver `b64`).
- **No FPS gate.** Adopt on CPU/load/boot/memory reduction; FPS is context only.
- **Loader contract preserved.** Missing sibling falls back to raw; present invalid sibling
  returns the documented warning + zeroed handle; successful cooked loads/semantics and call logs
  (`ASSET: cooked ...`) remain; no raw decoder fallback in `PSP_COOKED_ONLY`.
- **No asset format changes required.** PSPA1 v1/v2 stays compatible; `psp-cook` host tests and
  cook manifests remain deterministic/verify-clean.
- **Memory safety.** No leaks/cycles; `RL_FREE` ownership; mixed free rules from Sprint 153; all
  probes pass; no driver change unless a proven defect forces one (record if so).

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSPDEV=/home/psp/pspdev-street
export PATH=$PSPDEV/bin:$PATH
./tools/pspgu-build.sh --check
python3 -m unittest discover -s tools/psp-asset/tests -v
make -C psp-tests/cooked_loader_probe clean && make -C psp-tests/cooked_loader_probe NATIVE=1 PSP_COOKED_ASSETS=1 -j8
make -C psp-tests/cooked_media_probe clean && make -C psp-tests/cooked_media_probe NATIVE=1 PSP_COOKED_ASSETS=1 -j8
make -C psp-tests/cooked_profile_probe clean && make -C psp-tests/cooked_profile_probe NATIVE=1 -j8
make -C psp-tests/load_path clean && make -C psp-tests/load_path NATIVE=1 -j8
make -C psp-tests/heap_probe clean && make -C psp-tests/heap_probe NATIVE=1 -j8
make -C psp-tests/mem_probe clean && make -C psp-tests/mem_probe NATIVE=1 -j8
```

**Do not touch.** Renderer/gameplay geometry (165), text/format/timing (166), VFPU trig/3D/
compiler rollout (168), upstream desktop loaders, third-party game assets; no committing Galaga.

**Done means** §8 below, with evidence in each task row.

## 1. Objective

Cooked/raw asset loading, boot/load CPU and memory footprint drop versus the Sprint 164 baseline:
no redundant `FileExists`+open probe, lower boot/load time with the same cooked/raw semantics,
lower allocator churn where measured, and smaller BSS/slot footprint for PSP-1000 — **without any
FPS-increase gate.**

## 2. Why now

Sprint 164 made cooked loading default, which exposes the double-probe overhead on every asset and
the memory cost of the large static 2D slots. `load_path`/Galaga boot numbers are now measured;
these are pure efficiency gains that also reduce stalls and memory pressure across the corpus and
games.

## 3. Scope

**In:** `src/platforms/rlpsp_asset.c`, `src/platforms/rcore_psp.c`, `src/platforms/rlpsp_mem.{c,h}`,
`src/platforms/rlpsp_2d.c` (BSS/slot capacity), `src/Makefile`/config for relevant switches,
`tools/psp-asset` only if a manifest/index format needs a helper, `psp-tests/load_path`,
`cooked_*_probe`, `heap_probe`, `mem_probe`, samples/probes for boot measurements, docs/evidence.

**Out:** renderer CPU fast paths (165), text formatting/timing/default font (166), trig/3D/compiler
(168), PSPA1 format redesign (unless a tiny compatible optional index is added), driver/GE changes,
GL/pspGL builds, third-party assets.

## 4. Preconditions

- [x] Lane B free; driver `b64`; current default library hashes recorded; all builds native PSPGU.
- [x] Cooked probes/fixtures present (`p15s2`, `p15s3`, `p15s4` fixtures in lane root); host
      `psp-cook` tests pass (33 OK reference).
- [x] Baselines refreshed for Galaga cooked/raw boot load_ms and census, launcher cooked sweep
      load time, `load_path` timings, `heap_probe`, BSS/library sizes.
- [x] T0 baseline written under `/home/psp/evidence/p18s3/`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline load/boot/memory census.** Record Galaga cooked/raw `BOOT load_ms`, census, RAM/VRAM; launcher cooked sweep timing; `load_path` (`main_stall`, read_png/read_ttf/font_atlas); `FileExists` miss/hit probe values; library text/data/BSS + `rlpsp2dSlots` size; Lane A boot if reachable. | `done` | baseline archive complete with hashes/numbers | `t0-baseline.md`, `t0-*` logs; T0 also found the Sprint 166 lazy-font identity regression (`cooked_profile_probe` heap FAIL) |
| T1 | **Single-open cooked probe.** Replace `FileExists` + reopen in `PSP_TryLoadCooked*` (texture/mesh/wave/font/model) with one open/read/parse path: return "not found" on open failure → raw fallback, parse/validate the read bytes and preserve invalid-sibling behaviour/logs; reuse loaded data for loaders; keep `PSP_COOKED_ONLY` path; verify `FileExists` probe cost disappears from cooked hit/miss paths. | `done` | cooked/raw probes PASS; missing→raw fallback, invalid→warning+zero; 25-asset Galaga boot and 41-load launcher boot/load CPU lower; no behavior change in captures | `pspReadFileStatus`, `pspTextureFromCookedData`, `pspMeshFromCookedData`, `pspLoadCookedWaveEx`; Galaga boot **1,919→1,566 ms (−18.4 %)**; loader/media/profile F/load deltas; loader A/B `2889e5d4`, C/E PASS; cooked-only probe PASS; launcher range 78–92 PASS 15/15 |
| T2 | **Allocator/arena adoption evaluation.** Measure `PSP_ALLOC=0` vs `1` and load-arena scope on asset-heavy load paths (Galaga boot, launcher sweep, `load_path`, `mem_probe`/`heap_probe`), plus fragmentation/leak tests; adopt/promote or document as recommended per app only on measured CPU/load/memory benefit. | `done` | alloc/free and load-path timings + heap deltas recorded; all mem/probe gates PASS; decision recorded | mem device mode0 13,489 vs mode1 7,468 µs; load_path default/arena/slab neutral; Galaga slab boot 1,566.8 vs 1,566.1 ms neutral; decision: keep `PSP_ALLOC=0` default, arenas opt-in; all mem/heap probes PASS |
| T3 | **Memory/BSS and pinned-slot footprint.** Audit `rlpsp2dSlots` (`2×2×12,288×24 B`), `rlpsp_batch` buffers and other large BSS; make default capacity lower or allocate pinned slots on first bulk use (with 12,288 opt-in), preserving bulk API capacity/behaviour and gates; measure BSS, boot/load footprint, RAM, and PSP-1000 viability. | `done` | BSS reduced with documented default/opt-in capacity; bulk/parity probes PASS; gates/captures exact; no memory leak | default 8,192 (slots 786,432 B; BSS 4,909,448→4,516,232 = −393,216 B/−384 KiB), 12,288 opt-in; 4,096 trial rejected (~2× 7,000 timing, chunked parity PASS); final probe parity PASS(0) 2050/mixed/7000, timings preserved; gates exact; heap_probe unchanged 0 alloc/frame |
| T4 | **Cooked manifest/index or pack option (scoped).** Evaluate replacing per-asset open/latency with a compatible cooked index/manifest or packed asset container for the corpus/Galaga; prototype only if it preserves `psp-cook` determinism, sibling fallback and `ASSET: cooked` semantics; otherwise record negative/decision and leave per-file path. | `done` | prototype works with same captures/assets or negative recorded with measurements; existing cook tests PASS | negative/decision: leave per-file `.pspa` siblings; T1 removed duplicate probe (FileExists hit 0.57 ms); remaining cost is read/upload/decode (F values) and container would break sibling fallback/cooker/tests; `psp-cook` 33/33 OK |
| T5 | **Validation, docs and close.** Run complete gates/probes/sweeps (or representative + prior exact gates), record load/boot/memory deltas and Lane A status; update Phase 18 page, memory-map, environment/cooked recipe if switches/defaults change; `mkdocs build --strict`; commit/push; lanes unlocked; evidence archive. | `done` | docs strict; commit pushed; all gates/probes PASS; no FPS gate used | `final-summary.md`; gates `16e3726d…`/`b69830b8…`/blend PASS/scene_2d `1124a11b…`/`4298c836…` exact; cooked probes PASS (standard + cooked-only); lens/host tests; docs strict; commit pushed; lanes free; Lane A build/install only |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.
- 2026-12-26 — readiness review at `f3cf3c12c` and implementation on Lane B (`a869c13a…`), Lane A built/installed (`7262ff31…`, device unreachable). T0 archived (`t0-baseline.md`): `cooked_loader_probe` A/B `2889e5d4` PASS, F 3370/9949/32621/1929 µs, G FileExists 260,640/571,095 µs per 1000; `cooked_media_probe` PASS (wave 3771/sound 6243/font 87735 µs); `cooked_profile_probe` failed heap check 84,944 B due to Sprint 166 lazy-font `GetFontDefault()` identity calls (fixed via `rlpspDefaultFontTextureId()` and direct `defaultFont.texture.id`; delta now 7,712 PASS); Galaga boot 1,919–1,921 ms; BSS 4,909,448 B / slots 1,179,648 B. T1 `pspReadFileStatus` + blob helpers remove FileExists+reopen from texture/mesh/wave/font/model hooks (missing→raw, invalid→warning+zero, cooked-only preserved): Galaga boot **1,566–1,570 ms (−352.6 ms, −18.4 %)**, 25 cooked/0 raw/6 music; loader/media/profile load_us deltas (e.g. tex64 3370→2793, mesh 1929→1364, wave 3771→3301, sound 6243→5400); invalid C/E PASS; cooked-only profile PASS; launcher range 78–92 15/15 PASS both arms. T2: mem_probe mode0 13,489 vs mode1 7,468 µs; load_path arena 39,120 B 0 overflows; slab/arena load and Galaga slab boot neutral → default stays `PSP_ALLOC=0`, arenas opt-in. T3: `RLPSP2D_MAX_SPRITES` default 12,288→8,192 (slots 786,432 B, BSS −393,216 B/−384 KiB), 12,288 opt-in; 4,096 trial rejected (7000 bulk 9.9 vs 4.3 ms; chunked parity PASS(0)); final probe 2050/mixed/7000 parity PASS(0), 7000 timings preserved (bulk 4.268, texCall 8.921, rectCall 7.786 ms). T4 negative: no index/pack, per-file siblings kept; `psp-cook` 33/33 OK. T5 gates exact (`16e3726d…`, `b69830b8…`, blend PASS, scene_2d `1124a11b…`/`4298c836…`), text_cpu_probe 55/55 PASS/ImageDrawText `1975e0ec`; evidence `final-summary.md`; docs strict; lanes free.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| loader correctness | missing→raw fallback, invalid→warning+zero, cooked logs unchanged | loader A/B `2889e5d4` exact, C/E PASS; cooked-only probe PASS; `psp-cook` 33/33 OK | `[measured: Lane B, P18-S3]` |
| cooked probe CPU | remove per-asset `FileExists`+reopen; boot/load lower | Galaga boot 1,919→**1,566 ms** (−18.4 %); cooked F tex64 3,370→2,793, mesh 1,929→1,364 µs; media wave 3,771→3,301, sound 6,243→5,400 µs; FileExists no longer called | `[measured: Lane B, P18-S3]` |
| memory | BSS/RAM lower or unchanged; no leaks/overflows | BSS 4,909,448→**4,516,232 B** (−393,216 / −384 KiB); slots 1,179,648→786,432 B; 12,288 opt-in; probe E cycles delta 0 | `[measured: Lane B, P18-S3]` |
| allocator | adopt only if measured CPU/load/memory win on real load paths | slab bench 13,489→7,468 µs but load_path/Galaga boot neutral; default stays `PSP_ALLOC=0`, arena opt-in (39,120 B, 0 overflows) | `[measured: Lane B, P18-S3]` |
| corpus | launcher/probes/gates unchanged; Lane A 32 MB if reachable | launcher range 78–92 15/15 PASS both; gates exact; Lane A built/installed, device unreachable | `[measured: Lane B, P18-S3]` |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | Galaga cooked/raw | boot load_ms / census / heap / PRX | 1924.4 vs 1740.6 ms; 25 cooked / 0 raw / 6 music; heap 38,251,520 vs 38,272,000; PRX 3,717,258 vs 3,694,210 | p17s1 |
| baseline | Lane B | `FileExists` probe | miss/hit per 1000 | ~250,805 / 568,122 µs | p17s1 readiness/probe G |
| baseline | Lane B | `load_path` | main_stall / read_png / read_ttf / font_atlas | 118,318 / 1,930 / 3,502 / 50,445 µs | p7s14 |
| baseline | Lane B | library | text/data/BSS | 1,794,736 / 103,522 / 4,909,444 B (slots ~1.18 MB) | p17s1 |
| baseline | Lane B `36009afd…` | library / slots | text/data/BSS / `rlpsp2dSlots` | 1,810,277 / 103,542 / 4,909,448; 1,179,648 B | T0 |
| baseline | Lane B `36009afd…` | Galaga cooked boot | `BOOT load_ms` | 1,919.0–1,921.1 ms (25 cooked, 6 music) | `t1-base-galaga-boot*.log` |
| baseline | Lane B `36009afd…` | cooked probes | loader/media/profile/FileExists | PASS / PASS / heap FAIL 84,944 / 260.6+571.1 µs per call | T0 |
| change | Lane B `a869c13a…` | Galaga cooked boot | `BOOT load_ms` | **1,566.1 / 1,569.6 ms** (−352.6 ms, −18.4 %) | 25 cooked/0 raw/6 music |
| change | Lane B `a869c13a…` | cooked loader/media/profile | F / load_us / probes | tex64 2,793, mesh 1,364 µs; wave 3,301, sound 5,400 µs; profile PASS heap 7,712; cooked-only PASS | `final-*` logs |
| change | Lane B `a869c13a…` | allocator/arena | mem bench; load_path; Galaga slab | 13,489→7,468 µs; arena 39,120 B 0 overflows neutral; Galaga slab 1,566.8 ms neutral | default `PSP_ALLOC=0` kept |
| change | Lane B `a869c13a…` | BSS / slots | library text/data/BSS; slots | 1,811,057 / 103,542 / **4,516,232**; **786,432 B** (−384 KiB); 12,288 opt-in | `psp-size` |
| change | Lane B `a869c13a…` | batch probe | parity / 7000 timings | PASS(0) 2050/mixed/7000; bulk 4.268, texCall 8.921, rectCall 7.786 ms | 4,096 trial rejected |
| change | Lane B `a869c13a…` | gates | captures | `16e3726d…`, `b69830b8…`, blend PASS, scene_2d `1124a11b…`/`4298c836…` | all exact |

## 8. Exit criteria

- [x] Cooked sibling resolution performs one open/read path (no `FileExists`+reopen); cooked/raw
      fallback/invalid semantics and logs unchanged; measured boot/load CPU or time lower.
- [x] `PSP_ALLOC`/arena adoption or recommendation backed by measured load/allocator numbers and
      probes; no regressions/leaks.
- [x] BSS/pinned-slot footprint reduced or capacity made opt-in/dynamic with bulk behaviour intact;
      memory numbers and Lane A status recorded.
- [x] Cooked index/pack option implemented or explicitly recorded with measurements and decision.
- [x] All gates/probes/captures exact (or documented); evidence/docs/commit complete; **no FPS gate
      used**.

## 9. Result

Implemented and closed 2026-12-26. Lane B library `a869c13a…` (text 1,811,057 / data
103,542 / bss 4,516,232; BSS −393,216 B / −384 KiB vs 166), Lane A `7262ff31…` (same
sections; device unreachable, build/install only); driver `b64` unchanged.

Adopted:

- **T1** — single-open cooked sibling resolution: `pspReadFileStatus()` reports open
  failure (missing → raw fallback) separately from read failure; texture/mesh/wave/font/
  model hooks parse the loaded blob through shared helpers, preserving invalid-sibling
  warnings/zero handles and `PSP_COOKED_ONLY`. `FileExists` is gone from the cooked path.
  Galaga 25-asset cooked boot **1,919 → 1,566 ms (−352.6 ms, −18.4 %)**, 25 cooked/0 raw/
  6 music unchanged; cooked loader/media/profile times lower; loader/media/profile PASS;
  cooked-only profile PASS. Fixed Sprint 166 lazy-font identity comparison regression
  (`rlpspDefaultFontTextureId()` / direct `defaultFont.texture.id`); profile heap delta
  84,944→7,712 B PASS.
- **T2** — kept `PSP_ALLOC=0` default and arenas opt-in: slab wins the 10k alloc/free
  microbench (13,489→7,468 µs) but is neutral on `load_path`/Galaga boot; load arena
  holds 39,120 B with 0 overflows and resets correctly; `mem_probe`/`heap_probe` PASS.
- **T3** — `RLPSP2D_MAX_SPRITES` default lowered 12,288→**8,192** (slots 1,179,648→
  786,432 B; BSS −384 KiB), `RLPSP2D_MAX_SPRITES=12288` opt-in; 4,096 trial rejected
  after measuring ~2× slower 7,000-sprite bulk/per-call timings (chunked parity was
  PASS(0)); final probe parity PASS(0) at 2050/mixed/7000, timings preserved.
- **T4** — no cooked index/pack: T1 removes the duplicate per-asset probe; remaining cost
  is read/upload/decode and per-file sibling semantics/fallback are load-bearing, so the
  per-file path stays; `psp-cook` 33/33 tests OK.

Gates exact (`16e3726d…`, `b69830b8…`, blend PASS, scene_2d `1124a11b…`/`4298c836…`),
launcher range 78–92 PASS 15/15 both arms, `text_cpu_probe` 55/55 PASS and ImageDrawText
`1975e0ec`. Evidence `/home/psp/evidence/p18s3/final-summary.md`. Lane A device unreachable
(build/install only); `scene_2d` gates built `WRAP=0` due to its pre-existing native wrap
flag gap.

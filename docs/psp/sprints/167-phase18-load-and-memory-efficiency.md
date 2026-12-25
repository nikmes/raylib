# Sprint 167 (P18-S3) — Asset load I/O, cooked probe and memory footprint

| | |
|---|---|
| Roadmap phase | [Phase 18 — CPU efficiency and headroom](../phases/18-cpu-efficiency/index.md) |
| Sprint | P18-S3 |
| Branch / base commit | `master` @ `1c1496c88` (Sprint 164 closed); native libraries Lane B `55d1ef03…` / Lane A `db1e557a…`, `PSP_COOKED_ASSETS=1`; driver pspgu `b64` `4903f2d0…` |
| Started / closed | 2026-12-25 (written) / — |
| Build number(s) | library build(s), probes/samples; record `libraylib.a` sha256, boot/load logs and captures |
| Tasks | 0/6 done |
| Status | **Open** — written, not started |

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

- [ ] Lane B free; driver `b64`; current default library hashes recorded; all builds native PSPGU.
- [ ] Cooked probes/fixtures present (`p15s2`, `p15s3`, `p15s4` fixtures in lane root); host
      `psp-cook` tests pass (33 OK reference).
- [ ] Baselines refreshed for Galaga cooked/raw boot load_ms and census, launcher cooked sweep
      load time, `load_path` timings, `heap_probe`, BSS/library sizes.
- [ ] T0 baseline written under `/home/psp/evidence/p18s3/`.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline load/boot/memory census.** Record Galaga cooked/raw `BOOT load_ms`, census, RAM/VRAM; launcher cooked sweep timing; `load_path` (`main_stall`, read_png/read_ttf/font_atlas); `FileExists` miss/hit probe values; library text/data/BSS + `rlpsp2dSlots` size; Lane A boot if reachable. | `todo` | baseline archive complete with hashes/numbers | `/home/psp/evidence/p18s3/t0-baseline.md` |
| T1 | **Single-open cooked probe.** Replace `FileExists` + reopen in `PSP_TryLoadCooked*` (texture/mesh/wave/font/model) with one open/read/parse path: return "not found" on open failure → raw fallback, parse/validate the read bytes and preserve invalid-sibling behaviour/logs; reuse loaded data for loaders; keep `PSP_COOKED_ONLY` path; verify `FileExists` probe cost disappears from cooked hit/miss paths. | `todo` | cooked/raw probes PASS; missing→raw fallback, invalid→warning+zero; 25-asset Galaga boot and 41-load launcher boot/load CPU lower; no behavior change in captures | probe logs, boot/load deltas |
| T2 | **Allocator/arena adoption evaluation.** Measure `PSP_ALLOC=0` vs `1` and load-arena scope on asset-heavy load paths (Galaga boot, launcher sweep, `load_path`, `mem_probe`/`heap_probe`), plus fragmentation/leak tests; adopt/promote or document as recommended per app only on measured CPU/load/memory benefit. | `todo` | alloc/free and load-path timings + heap deltas recorded; all mem/probe gates PASS; decision recorded | `mem_probe`, `heap_probe`, load logs |
| T3 | **Memory/BSS and pinned-slot footprint.** Audit `rlpsp2dSlots` (`2×2×12,288×24 B`), `rlpsp_batch` buffers and other large BSS; make default capacity lower or allocate pinned slots on first bulk use (with 12,288 opt-in), preserving bulk API capacity/behaviour and gates; measure BSS, boot/load footprint, RAM, and PSP-1000 viability. | `todo` | BSS reduced with documented default/opt-in capacity; bulk/parity probes PASS; gates/captures exact; no memory leak | size/BSS/heap logs |
| T4 | **Cooked manifest/index or pack option (scoped).** Evaluate replacing per-asset open/latency with a compatible cooked index/manifest or packed asset container for the corpus/Galaga; prototype only if it preserves `psp-cook` determinism, sibling fallback and `ASSET: cooked` semantics; otherwise record negative/decision and leave per-file path. | `todo` | prototype works with same captures/assets or negative recorded with measurements; existing cook tests PASS | design, probe/log, decision |
| T5 | **Validation, docs and close.** Run complete gates/probes/sweeps (or representative + prior exact gates), record load/boot/memory deltas and Lane A status; update Phase 18 page, memory-map, environment/cooked recipe if switches/defaults change; `mkdocs build --strict`; commit/push; lanes unlocked; evidence archive. | `todo` | docs strict; commit pushed; all gates/probes PASS; no FPS gate used | commit, `/home/psp/evidence/p18s3/` |

### Task log (append-only)

- 2026-12-25 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| loader correctness | missing→raw fallback, invalid→warning+zero, cooked logs unchanged | — | — |
| cooked probe CPU | remove per-asset `FileExists`+reopen; boot/load lower | — | — |
| memory | BSS/RAM lower or unchanged; no leaks/overflows | — | — |
| allocator | adopt only if measured CPU/load/memory win on real load paths | — | — |
| corpus | launcher/probes/gates unchanged; Lane A 32 MB if reachable | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| baseline | Lane B `55d1ef03…`, b64 | Galaga cooked/raw | boot load_ms / census / heap / PRX | 1924.4 vs 1740.6 ms; 25 cooked / 0 raw / 6 music; heap 38,251,520 vs 38,272,000; PRX 3,717,258 vs 3,694,210 | p17s1 |
| baseline | Lane B | `FileExists` probe | miss/hit per 1000 | ~250,805 / 568,122 µs | p17s1 readiness/probe G |
| baseline | Lane B | `load_path` | main_stall / read_png / read_ttf / font_atlas | 118,318 / 1,930 / 3,502 / 50,445 µs | p7s14 |
| baseline | Lane B | library | text/data/BSS | 1,794,736 / 103,522 / 4,909,444 B (slots ~1.18 MB) | p17s1 |
| change | | | | | |

## 8. Exit criteria

- [ ] Cooked sibling resolution performs one open/read path (no `FileExists`+reopen); cooked/raw
      fallback/invalid semantics and logs unchanged; measured boot/load CPU or time lower.
- [ ] `PSP_ALLOC`/arena adoption or recommendation backed by measured load/allocator numbers and
      probes; no regressions/leaks.
- [ ] BSS/pinned-slot footprint reduced or capacity made opt-in/dynamic with bulk behaviour intact;
      memory numbers and Lane A status recorded.
- [ ] Cooked index/pack option implemented or explicitly recorded with measurements and decision.
- [ ] All gates/probes/captures exact (or documented); evidence/docs/commit complete; **no FPS gate
      used**.

## 9. Result

_Not implemented yet._

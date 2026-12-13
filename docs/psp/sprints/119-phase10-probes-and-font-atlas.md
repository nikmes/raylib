# Sprint 119 (P10-S44) — Probe assertions, the font atlas, and the shadow price

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S44 |
| Branch / base commit | `master` @ `5a6365def`; driver pspgu **`b48`** (symbol hash `000f1b9f…`, unchanged from b47 — see §9) |
| Started / closed | 2026-12-13 (written and closed the same day) |
| Build number(s) | driver `b48`: LUMINANCE/LUMINANCE_ALPHA fast paths |
| Tasks | 3/3 — F1, F2 done; F3 formally deferred. Lane B only |

## 0. Handover

**Why this sprint.** It closes the three follow-ups [118](118-phase10-upload-24bit-and-call-site.md) left open.

- **F1 — a probe must fail loudly on a missing asset.** 118 found that a lane without `loadpath/logo.png`
  made `load_path`'s upload zone read 141 µs (an invalid-image return), which is the same order as the
  179/193 µs that 052 and 053 recorded and 116 could not explain. A second gap gave `batch_check` six
  colours. Both probes now refuse to report.
- **F2 — the font atlas is now the largest load zone.** 73.2 ms on Lane B, of which the atlas upload was
  43 ms (512×256 `LUMINANCE_ALPHA` → 8888 on the per-texel path: decode 30.3 + copy 12.6).
- **F3 — the shadow write (1.8 ms) needs a residency policy.** It is deferred, with the conditions written
  down; the sprint does not add a policy nobody asked for.

**What F1 does.**

`psp-tests/load_path`: after both load branches, if the PNG, the texture or the font failed, it logs
`LOAD FAIL assets missing under <dir>`, names the two files, says the zones above are no-ops, and ends with
`DONE load_path FAILED`. `psp-tests/batch_check`: a missing `wabbit_alpha.png` logs `batch_check: FAIL …`
and states that the colour gate is not a 613 reference. Neither probe can now report a fast zone for a load
that did not happen.

**What F2 does.** `uploadTexels` gains LUMINANCE_ALPHA and LUMINANCE sources expanded to grey+alpha in 8888
(r = g = b = luminance), fused through the same one-read band builder as the RGB paths. The font guard in
`chooseFormat` still forces 8888 for these sources, so the expansion always targets 4 bytes.

**Read before acting.** `psp-tests/load_path/main.c`, `psp-tests/batch_check/main.c`,
`tools/pspgu/gl_texture.c` (`uploadTexels`, `uploadTexelsFused`), [118](118-phase10-upload-24bit-and-call-site.md) §8.

## 1. Objective

Ensure a load probe cannot report a no-op as a measurement, and cut the font-atlas upload now that it is
the dominant load zone; price the shadow decision without changing residency.

## 2. Scope

**In:** the two probe assertions, the LA/L fast paths, the measurements, the F3 decision.

**Out:** residency policy, a public pinning API, the atlas rasteriser (stb_truetype), and the format policy.

## 3. Preconditions

- Lane B (PSP Street, 64 MB) only, as in 118; `pspdev-street`; `libraylib.a` at `5a6365def`.
- Lane B root has `loadpath/logo.png`, `loadpath/pixantiqua.ttf`, `textures/bunnymark/wabbit_alpha.png`.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| F1 | **Assert the input** in `load_path` and `batch_check` | done | a hidden asset produces `LOAD FAIL` and `DONE load_path FAILED`; with the asset present, `LOADED` and the zones | §6 row 0 |
| F2 | **LA/L → 8888 fast paths** (fused where possible) | done | font atlas zone down; showcase FBHASH unchanged (text is the parity check) | §6 rows 1-2 — 73.2 → **51.8 ms** |
| F3 | **Shadow write decision** | **deferred** — needs a pinned-residency policy; price already measured | conditions recorded; no API added | §6 row 3, §9 |

## 5. Budgets

- Font atlas zone: at least 25 % off (73.2 ms → ≤55).
- All gates exact; the showcase hash is the LA path's parity gate (it draws text through the atlas).
- Lane B only.

## 5b. Profiler plan

- `PSPGU_UPLOAD_STATS=1` on the atlas shows decode/copy directly; with the fused path, decode holds the
  whole upload and copy reads 0-1 µs.
- The gate is the FBHASH trio; a font-atlas regression shows up as text pixels, which the hash catches.

## 6. Measurements (Lane B, PSP Street)

| # | Arm | Before | After |
|---|---|---|---|
| 0 | `load_path` with the asset hidden | 141 µs upload, silent | **`LOAD FAIL … DONE load_path FAILED`** |
| 1 | font atlas zone (`LoadFontFromMemory`, 32 px) | 73.2 ms (upload 43: decode 30.3 + copy 12.6) | **51.8-52.6 ms** (upload ~22) |
| 2 | 256² RGB PNG upload (`upload_png`) | 8.94 ms | 8.58-8.68 ms (unchanged path) |
| 3 | shadow write, priced in 118 | 7.36 → 5.59 ms without it (~1.8) | **not adopted** |
| 4 | gates on b48 | — | 284 / 613 / FBHASH `86b1e3c2-c4b13eb4-670d502c` / scene 0 diff / work 0.394 ms |

The atlas win is the upload only; the remaining ~30 ms is stb_truetype rasterising 95 glyphs at 32 px into
a 512×256 atlas, which this sprint does not touch.

## 7. Exit criteria

- A missing asset cannot be reported as a timed zone in either probe.
- The atlas upload no longer runs the per-texel loop; gates exact.
- F3 has a written decision and the number that would justify it.
- Docs strict; commit and push.

## 8. Result

**Closed 2026-12-13 on driver `b48`, Lane B only.**

- **F1 — done and tested by breaking it.** With `logo.png` hidden, `load_path` logs `LOAD FAIL assets
  missing under host0:/loadpath`, names the files, says the zones are no-ops, and ends `DONE load_path
  FAILED`. With it restored, `LOADED png=256x256 … glyphs=95`. `batch_check` logs its own FAIL line when
  `wabbit_alpha.png` is absent.
- **F2 — done.** The 512×256 LA atlas upload drops from 43 ms to ~22: `font_atlas` **73.2 → 51.8 ms**.
  The showcase FBHASH is unchanged, so the expanded atlas renders identically. The remaining ~30 ms is the
  rasteriser, not the upload.
- **F3 — deferred, with the price and the condition.** 1.8 ms per 256² upload is real but the shadow is
  the only reload source for an evicted texture; dropping it needs a residency policy that can pin a
  texture for its lifetime. That is a design change with its own gates, and nothing in the current sample
  set needs it. Recorded here so it is not re-derived.

## 9. Follow-ups

- **The driver content hash is symbol-based**, so `b48` reports the same `000f1b9f…` as `b47`: the LA/L
  paths added no symbols. The version string is the only marker. A content hash over section bytes (with
  `__DATE__` stripped) would fix this; it is the same gap 109 noted.
- **The atlas rasteriser (~30 ms)** is stb_truetype at 32 px for 95 glyphs. Smaller sizes or a cached
  atlas on disk would cut it; measure before changing what the font looks like.
- **F3's prerequisite:** a pinned-residency policy (`pin on upload, never evict`) would make the shadow
  optional for pinned textures and free 1.8 ms per 256² plus the shadow RAM. If a game with a big static
  asset set appears, that is the sprint.

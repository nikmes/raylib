# Sprint 031 (P13-S8) — Oversize assets and G3 resolution

| | |
|---|---|
| Roadmap phase | [Phase 13 — Samples porting](../phases/13-samples-porting/index.md) |
| Sprint | P13-S8 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` content hash `0fc304b3…`, unchanged |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | sample builds only; library unchanged |
| Tasks | 0/5 done |
| Status | **Written — not started** |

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

**Hard rules.**

- **Never edit `examples/` resources in place.** Stage transformed assets
  beside the ported sample under `psp-tests/samples/textures/<name>/` and
  record the original, transform and new dimensions/bytes.
- **No driver/library/platform change.** If an asset cannot fit under current
  limits, mark the row `blocked`/`drop` with the measured reason; do not add
  format/VRAM features here (Phase 15/P15-S5 owns cooked/profile changes).
- **Document every visual delta.** Downscale/slice rewrites record before/
  after differing-pixel counts or an explicit fidelity note, and the padded
  byte count/format.
- **Harness contract.** 480×272, bounded frames, `DONE frames N` +
  `sceKernelSleepThread()`, assets under `host0:`, two identical 391,734-byte
  captures per ported sample, evidence `/home/psp/evidence/p13s8/`.
- **Ledger discipline.** Update row/totals in the
  [sample ledger](../phases/13-samples-porting/ledger.md) in the same commit.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; leave `examples/plants/` untouched.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"
./tools/pspgu-build.sh --check                  # b63 content 0fc304b3…, no rebuild

make -C psp-tests/samples/textures/<name> clean
make -C psp-tests/samples/textures/<name> NATIVE=1
./tools/psp-lane.sh --lane b lock --purpose "P13-S8 oversize assets"
./tools/psp-lane.sh --lane b up
PSP_DEVICE_APPROVED=1 ./psp-tests/samples/run_sample.sh textures/<name> 25 /home/psp/evidence/p13s8/<name>
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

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

- [ ] Lane A/B free; driver `b63` verified; sample harness builds.
- [ ] Current ledger/texture budget baseline and P13-S7 findings recorded;
      `examples/textures` resources available.
- [ ] VRAM budget facts current (post-corpus free/depth-off figures from
      memory-map §3/§7); if a new capability is needed, record the block
      instead of changing code.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Measure all `G3` assets and confirm rows.** For `textures_image_channel`, `textures_sprite_stacking`, `textures_image_drawing`, `textures_image_generation` and `explosion.png`, record original/padded dimensions under formats, bytes vs VRAM/depth-off budget and ledger status; list feasible transforms/drop verdicts. | `todo` | measured asset table with before/after bounds; no code change | `/home/psp/evidence/p13s8/t0-assets.md` |
| T1 | **Asset transform/prep.** Apply documented downscale/slice/format/repack transforms (at minimum `booth.png` for sprite_stacking, `explosion.png` for P13-S11, and the fudesumi/parrots + jupiter font assets as needed); record new dimensions/padded bytes and before/after pixel delta/fidelity note. | `todo` | transformed assets staged in sample dirs; transform/provenance records complete; no `examples/` changes | asset records |
| T2 | **Port feasible texture samples.** Copy source/resources, build/run/capture twice for the samples that fit after transform/options (`textures_sprite_stacking`, `textures_image_channel`, `textures_image_drawing` as feasible); add build markers and ledger rows. | `todo` | each ported sample logs `DONE`, two identical captures, ledger `ported` | captures/logs |
| T3 | **Resolve `textures_image_generation`.** Test the one-at-a-time/explicit-heap approach within current limits; port with a documented rewrite if it preserves the sample's intent, else mark `drop` with the measured heap/VRAM reason. | `todo` | explicit port or drop verdict with numbers; ledger updated | notes/logs |
| T4 | **Gates, ledger and docs close.** Verify ledger totals/category tables; confirm no library/driver diff; record asset prep for P13-S11; update Phase 13 page/related rows; `mkdocs build --strict`; archive evidence; unlock lanes. | `todo` | ledger totals consistent; docs strict; evidence archived; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — placeholder replaced with full sprint; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| asset rows | all `G3` rows resolved with measured reasons/transforms | — | — |
| parity | no renderer/driver/library change; other gates unaffected | — | — |
| memory | transformed assets fit the documented VRAM/heap budget; deltas recorded | — | — |
| docs | ledger/totals consistent; `mkdocs --strict` | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| measure | — | G3 assets | padded bytes/VRAM fit | — | T0 |
| transform | — | each transformed asset | dimensions/bytes/pixel delta | — | T1 |
| port | | each ported texture sample | captures/hash | — | two identical |

## 8. Exit criteria

- [ ] Every `G3` sample row and `explosion.png` dependency has an explicit
      ported/transform or drop/blocked verdict with measured dimensions,
      padded bytes and pixel delta/fidelity note.
- [ ] Ported samples have build markers and two identical captures; ledger
      and Phase 13 totals are consistent.
- [ ] No `examples/` or renderer/driver/library changes; evidence archived,
      docs strict, lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Cooked-texture profile improvements belong to Phase 15 (P15-S1..S5).
- Port of `textures_sprite_explosion` is in P13-S11 (034).
- All-corpus audit/close is P13-S18 (160).

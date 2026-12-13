# Sprint 120 (P10-S45) — A driver hash that sees code, and the font-atlas split

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S45 |
| Branch / base commit | `master` @ `ee8dc3f89`; driver pspgu **`b48`**, byte content hash `c5c3a7ca…` |
| Started / closed | 2026-12-13 (written and closed the same day) |
| Build number(s) | tools only; the driver bytes are unchanged from b48 |
| Tasks | 3/3 — H1, H2, A1 done; A2 recorded as the next lever. Lane B only |

## 0. Handover

Two candidates were left open by [109](109-phase10-clut8-mipmaps.md) §9 and
[119](119-phase10-probes-and-font-atlas.md) §9.

**H1 — the driver hash did not see code.** `tools/pspgu-build.sh` hashed `psp-nm libGL.a` symbol lines. b47
added the 24-bit paths and b48 added the atlas paths, and both reported the same `000f1b9f…` as b46: a
code-only change keeps every symbol. Two different drivers could claim one hash, and `109`/`119` both noted
it.

**H2 — the fix, and a bug in the first attempt.** The hash now reads the archive's **object bytes**. The
first version preferred a directory's `*.o` over the archive; `/home/psp/pspdev/psp/lib` contains `crt0.o`
and `crt0_prx.o`, so it hashed those two files on every run and returned a constant digest — a hash that
does not move is worse than the symbol hash, because it looks like it works. The archive is now the truth;
local objects are used only when there is no archive. `--check` prints the byte hash and the legacy symbol
hash side by side.

**A1 — where the atlas zone's 52 ms goes.** 119 measured the font atlas at 51.8 ms after the LA/L fast path
and said "the remaining ~30 ms is stb_truetype". The split shows that is two thirds right: the upload is
now the largest share.

| phase | ms | what |
|---|---|---|
| raster | **19.2** | `LoadFontData`, 95 glyphs at 32 px |
| pack | **8.7** | `GenImageFontAtlas` |
| upload | **~24** | 512×256 LA→8888: expand, shadow (512 KB), swizzled EDRAM (512 KB) |
| total | 51.9 | `LoadFontFromMemory` |

**A2 — what that decides.** The raster and pack are raylib core and app-side: the lever is a prebuilt atlas
(a font asset), not a loop. The upload's remaining lever is the **shadow write** — the 118 F3 number, ~1.8 ms
per 256² (proportionally ~3.6 ms at 512×256) — and that needs a pinned-residency policy, still deferred. No
code change is made for A2.

**Read before acting.** `tools/pspgu-build.sh` (`content_hash`/`symbol_hash`),
`psp-tests/load_path/main.c` (the split), [119](119-phase10-probes-and-font-atlas.md).

## 1. Objective

Make the driver's content hash move when its code moves, prove it with a real change, and split the font
atlas zone so the next optimisation targets the largest phase.

## 2. Scope

**In:** the hash implementation and its self-checks, the atlas split in `load_path`, the records.

**Out:** the rasteriser, a prebuilt-atlas asset pipeline, pinned residency, and any driver change.

## 3. Preconditions

- `tools/pspgu-build.sh --verify-repeat` and `--verify-install` must still pass.
- Lane B only.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| H1 | **Byte hash over archive members**, preferring the archive over stray `*.o` | done | rebuilds are identical; a real source change moves it; the constant-digest bug is gone | §6 rows 0-2 |
| H2 | **Keep the legacy symbol hash** printed beside it, and update the docs that quote hashes | done | `--check` prints both; 109/119 point here | §6 row 3 |
| A1 | **Split the atlas zone** (raster / pack / upload) | done | three numbers plus the total | §6 row 4 — 19.2 / 8.7 / ~24 |
| A2 | **Decide the next lever** | done — recorded, not implemented | the largest phase named, with its condition | §6 row 5, §9 |

## 5. Budgets

- Hash: deterministic across rebuilds; one real code edit must change it; no false positives from
  mtimes or stray objects.
- The atlas split must sum to `font_atlas` within the run spread.
- No driver change, so no gate re-run beyond the hash self-checks (the driver bytes are identical).

## 6. Measurements (Lane B, b48)

| # | Check | Result |
|---|---|---|
| 0 | two consecutive builds | same `c5c3a7ca…` |
| 1 | a real string change in `gl_texture.c` | `591a4a9e…` |
| 2 | revert | `c5c3a7ca…` again |
| 3 | `--verify-repeat` / `--verify-install` | reproducible; installed matches a fresh build |
| 4 | atlas split | raster **19.2**, pack **8.7**, upload **~24**, total **51.9** ms |
| 5 | consecutive `load_path` runs | 51.8-52.6 total; split within ±1 ms |

## 7. Exit criteria

- A code-only driver change moves the content hash; the self-checks pass.
- The legacy hash is still available for records that quote it.
- The atlas split sums to the zone and names the largest phase.
- Docs strict; commit and push.

## 8. Result

**Closed 2026-12-13. No driver change; tools and one probe.**

- **H1/H2 — done.** `content_hash` hashes the archive's object bytes (extracted to a temp dir, sorted by
  name). The first version silently hashed `crt0.o` from `psp/lib`; that is fixed and is the reason the
  sprint exists — the test was "does a real edit move it", not "does it print something". b48 now reports
  **`c5c3a7ca…`** (byte) and `000f1b9f…` (legacy symbols). `--verify-repeat` and `--verify-install` pass.
- **A1 — done.** The 52 ms atlas zone is **raster 19.2 + pack 8.7 + upload ~24**. 119's "~30 ms raster"
  corrected: the upload is the largest phase now.
- **A2 — decided.** The raster/pack belong to the asset pipeline (prebuild the atlas); the upload's lever
  is the shadow write, which needs pinned residency (118 F3). Neither is done here.

## 9. Follow-ups

- **Records before b48 quote only the symbol hash.** 109, 116 (`b46`), 118 (`b47`) and 119 keep their symbol
  values; this sprint adds the byte values from b48 on. The two are not comparable — do not mix them.
- **A prebuilt font atlas** (a cooked image + glyph metrics) would remove the 19.2 + 8.7 ms from every boot
  that loads a TTF. That is an asset-pipeline feature, and it is the only way to remove the raster cost.
- **The upload's ~24 ms at 512×256** is mostly two 512 KB writes (shadow + EDRAM). Pinned residency (F3)
  is the lever; the EDRAM side is near its floor.

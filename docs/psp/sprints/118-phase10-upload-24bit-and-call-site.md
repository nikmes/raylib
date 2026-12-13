# Sprint 118 (P10-S43) — 24-bit uploads, and the call-site question answered

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S43 |
| Branch / base commit | `master` @ `45915dbb`; driver pspgu **`b47`** (`000f1b9f…`) |
| Started / closed | 2026-12-13 (written and closed the same day) |
| Build number(s) | driver `b47`: 24-bit RGB fast paths |
| Tasks | 7/7 — measured on **Lane B (PSP Street, 64 MB)** only |

## 0. Handover

**Why this sprint.** It closes the two follow-ups [116](116-phase10-texture-upload-path.md) left open, and it
corrects one of 116's own explanations.

116 closed with 256² RGBA at 10.8 ms (Lane A) and wrote that an upload costs **31.8 ms mid-session because
`pspguBeginFrame` stalls on a list**, against 10.8 ms idle. The follow-up asked to measure before touching
the sync. This sprint measured it and the explanation is **wrong**.

| same image (256² RGBA), same driver | Lane B |
|---|---|
| upload before any frame (idle) | **7.34 ms** |
| upload between frames, both lists in flight | **7.33 ms** |
| upload inside `BeginDrawing`/`EndDrawing` | **7.24 ms** |

There is no list stall at these call sites. What 116's `load_path` number actually measured was a **24-bit
source**: `host0:/loadpath/logo.png` decodes to `R8G8B8`, and the fast paths added by 116 required
`GL_RGBA`. The per-texel fallback then cost **21.3 ms** for 256² — close to the 20.9 ms `load_path`
reported — and the 31.8 ms on Lane A was that same path plus the slower lane.

**Second finding: the probe can silently test nothing.** On Lane B the `loadpath/` directory was absent, so
`LoadTextureFromImage` returned on an invalid image and the zone read **141 µs** — the same order as the
179/193 µs that 052 and 053 recorded and 116 could not explain. The 141 µs is a no-op, not an upload. The
same class of gap gave `batch_check` six colours (missing `textures/bunnymark/wabbit_alpha.png`) until the
asset was copied. **A zone that does not assert its input loaded is not a measurement.**

**What changed in the driver.**

1. `GL_RGB`/`GL_UNSIGNED_BYTE` → `GU_PSM_8888`: a row expansion with an opaque alpha byte, or the fused
   one-read path when the source pitch equals `tbw`.
2. The fused builder now takes a source stride: 4 copies rows, 3 expands them; both write the shadow and the
   swizzled VRAM from one band buffer.
3. `GL_RGB` → 5650/4444: the same pack as the fallback, hoisted per row (this is the `AUTO` path, which
   chooses 5650 for an RGB source).
4. `PSPGU_NO_RGBFAST=1` is the A/B arm: it restores the per-texel loop for 24-bit sources.

**The shadow question.** 116's second follow-up: the shadow write is the reload source for eviction, so it
cannot simply be dropped. It was priced by building one arm with it skipped: **RGBA 7.36 → 5.59 ms, RGB
9.16 → 7.40**, i.e. **~1.8 ms**. Not adopted — without it an evicted texture has no reload source. If a
pinned-residency policy ever exists, this is the first place to spend it.

**Read before acting.** `tools/pspgu/gl_texture.c` (`uploadTexels`, `uploadTexelsFused`),
`psp-tests/upload_wait` (this sprint's probe), `psp-tests/load_path`, and
[116](116-phase10-texture-upload-path.md) §8.

## 1. Objective

Remove the per-texel penalty for 24-bit sources and prove that an upload's cost does not depend on when it
is called, without moving a pixel.

## 2. Scope

**In:** the RGB fast paths (8888, 5650, 4444), the fused builder's source stride, the A/B flag, the
call-site probe, the measurements and the correction to 116.

**Out:** residency policy changes (the shadow stays), the CLUT/cooked path, the format policy, and the
list submission model.

## 3. Preconditions

- Lane B (PSP Street, 64 MB, port 10000) only, as instructed; Lane A is not used by this sprint.
- `pspdev-street` toolchain; `libraylib.a` built from `45915dbb` for Lane B.
- Lane B host root needs the test assets: `loadpath/logo.png`, `loadpath/pixantiqua.ttf`,
  `textures/bunnymark/wabbit_alpha.png`. Their absence is what produced the phantom numbers above.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Call-site probe.** Same RGBA upload idle, between frames, inside a frame | done | three numbers within the run spread | §6 row 0 — 7.34 / 7.33 / 7.24 ms |
| T1 | **RGB→8888 row expansion** for the fallback shape (no fused) | done | 256² RGB under 11 ms; 0 diff | §6 row 1 |
| T2 | **Fused RGB**: the band builder takes a source stride | done | 256² RGB within 2 ms of RGBA; 0 diff | §6 row 1 — 21.3 → 9.16 |
| T3 | **RGB→5650/4444** (the `AUTO` path for 24-bit sources) | done | `AUTO` upload ≤ 9 ms; 0 diff vs the fallback arm | §6 row 2 — 8.28 vs 16.69 |
| T4 | **Parity A/B** with `PSPGU_NO_RGBFAST=1` on the real PNG | done | captures byte-identical in 8888 and AUTO | §6 rows 1-2 — 0 diff |
| T5 | **Price the shadow write**, then decide | done — measured, **not adopted** | number recorded; no residency change | §6 row 3 — 7.36 → 5.59 |
| T6 | **Gates on Lane B** at the adopted driver | done | 284 / 613 / hashes / scene 0 diff | §6 row 4 |
| T7 | **Close.** Record the correction in 116, the driver hash, and the asset rule | done | 116 §8/§9 corrected; docs strict | §8 |

## 5. Budgets

- 256² 24-bit upload: ≤ 11 ms (from 21.3), and within 2 ms of the RGBA arm.
- 64² RGBA: ≤ 1.1 ms (unchanged).
- Pixels: **0 diff** in every A/B; the RGB paths must produce the same shadow bytes as the fallback.
- Frame time: unmoved; this is a load path.
- Lane B only.

## 5b. Profiler plan

- **Upload path:** `PSPGU_UPLOAD_STATS=1` stays the instrument for decode/copy; `upload_wait` answers the
  call-site question in one run.
- **Frame:** unchanged by construction; the gates' scene work is the control (0.408 ms on Lane B).
- **Assets:** a missing asset is a *test failure*, not a fast path — the probes must assert the image
  loaded before reporting a zone (follow-up F2 below).

## 6. Measurements (Lane B, PSP Street, driver b47)

| # | Arm | Before | After | Pixels |
|---|---|---|---|---|
| 0 | RGBA 256² idle / between / inside | — | 7.34 / 7.33 / 7.24 ms | — |
| 1 | RGB 256² (probe) | 21.29 ms | **9.16 ms** | 0 diff vs `PSPGU_NO_RGBFAST` |
| 1b | RGB 256² real PNG (`load_path`) | 20.74 ms | **8.94-9.01 ms** | 0 diff (captures identical) |
| 2 | RGB 256² `AUTO` (5650) | 16.69 ms | **8.28 ms** | 0 diff vs fallback |
| 3 | RGBA with the shadow write skipped | 7.36 ms | 5.59 ms (**−1.8**) | not shippable |
| 4 | gates | — | 284 / 613 / hashes / scene 0 diff | exact |
| 5 | 64² RGBA | 1.08 ms | 0.99 ms | — |
| 6 | 256² RGBA 8888 / 5650 | 7.14 / 7.22 | unchanged (7.14 / 7.22) | — |

Reference: Lane A measured the same RGBA upload at 10.8 ms and Lane B at 7.1-7.5; the lanes differ, so
numbers are compared within a lane, never across.

## 7. Exit criteria

- 24-bit sources take a fast path in every format the policy can choose (8888, 5650, 4444).
- Every A/B is 0 diff; gates exact; frame unmoved.
- The call-site question is answered with a probe that can be re-run.
- 116's wrong explanation is corrected in place, with a pointer here.
- The asset rule is written down where the probes live.
- Docs strict; commit and push.

## 8. Result

**Closed 2026-12-13 on driver `b47` (`000f1b9f…`), all on Lane B.**

- **T0 — no call-site effect.** 7.34 / 7.33 / 7.24 ms for the same RGBA upload idle, between frames and
  inside a frame. 116's list-wait explanation was wrong; the difference was the RGB source.
- **T1/T2 — RGB→8888.** Row expansion, then the fused one-read builder with a source stride: 21.29 →
  **9.16 ms** (probe), and the real 24-bit PNG 20.74 → **8.94 ms**. Within 1.8 ms of the RGBA arm, of which
  the expansion arithmetic is most.
- **T3 — RGB→5650** (the `AUTO` path): 16.69 → **8.28 ms**.
- **T4 — parity.** Fast vs `PSPGU_NO_RGBFAST` captures are **byte-identical** for 8888 and for `AUTO`/5650.
- **T5 — the shadow write costs ~1.8 ms** and is kept: it is the only reload source for an evicted texture.
  A pinned-residency policy would be needed to spend it; recorded, not done.
- **T6 — gates on Lane B:** `basic_shapes` 284, `batch_check` 613, showcase FBHASH
  `86b1e3c2 / c4b13eb4 / 670d502c`, `scene_3d` 0 diff (work 0.408 ms).
- **The phantom 179/193 µs is now fully explained.** On a lane without `loadpath/logo.png`, the zone times
  an invalid-image return: 141 µs. The asset rule is in §9.

## 9. Follow-ups

- **F1 — assert the input.** `load_path` (and any probe that loads an asset) should fail loudly when the
  image or file is missing, rather than report a fast zone. This is the root of the 052/053/116 confusion.
- **F2 — `load_path`'s font atlas** (74.3 ms on Lane B) has never been in a sprint's target; it is now the
  largest load-zone number. Measure before touching it.
- **F3 — the shadow write (~1.8 ms)** is only worth taking with a residency policy that can pin a static
  texture; that is a design change, not a loop.

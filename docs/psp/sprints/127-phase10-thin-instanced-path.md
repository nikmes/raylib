# Sprint 127 (P10-S52) — the thin baked entry and the instanced API

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S52 |
| Branch / base commit | `master` @ `3fa4c8eb4`; driver pspgu `b54` |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | library/driver only; `PSP_THIN_DRAW` is the control |
| Tasks | 0/6 |

## 0. Handover

**Why this sprint.** P10-S51 measured the per-instance cost on the production native build: **62 µs/cube**
at `-O2` (400 cubes, 27.879 ms), against **15.4 µs/cube** for M3D rebuilt on the same toolchain
(6.158 ms / 400, render verified). Two experiments narrowed the cause (`pspgu-redesign.md` §10):

- borrowing the caller's indices instead of staging them saved 1 % — the driver's index copy is not the cost;
- stubbing the classifier to "clean" saved 33 % but moved pixels at the guard band — the decision layer is
  real and cannot simply be deleted.

What remains is structural: we re-derive per draw (classifier, fmt/layout, client arrays, matrix layering)
what M3D and psp-forge precompute once per mesh. The audit's removal budget is 13-20 µs/call after a thin
entry, which puts 700 cubes inside the 16.68 ms frame if the per-instance loop stops re-entering raylib.

**What exists to reuse.** The baked 20-byte mesh (`pspGePack`, `PspGeMesh`), the exact AABB classifier and
its guard-band margins, `pspguSetCleanHint`, the driver's direct path, the GUM matrix cache, the texture
bind cache (P10-S51 T2), and the declared-but-unimplemented `DrawMeshInstanced` in `src/rmodels.c:1876`.

**Read before acting.** `pspgu-redesign.md` §3 and §10 (especially §10.3/§10.3b),
`m3d-lessons.md` §2 and §10, `src/rmodels.c:1490-1660` (DrawMesh), `src/platforms/rlpsp_mesh.c`
(`pspGeClassifyMesh`, `pspGePack`), `tools/pspgu/gl_draw.c` (`drawArraysImpl`, `drawElementsImpl`),
`src/platforms/rl_native.c` (`rlDrawVertexArray*`), `src/platforms/rlpsp_native_gl.c`.

**Hard rules.**

- **Pixels do not move.** Per-object reference `c548ce27 / 2e7b0b17 / ba894810`, merged `670d502c`; the clip
  edge arm (`clip_probe MESH3D`, EDGE 150/4095/5000/12000) against a `PSPGU_CLEAN_HINT=0` driver must stay
  byte-identical, with both installs passing `pspgu-build.sh --verify-install`.
- **PSP-gated.** Every new path is compiled under `PLATFORM_PSP && GRAPHICS_API_OPENGL_11` and a build flag.
  No public header change, no new symbol on desktop builds, native ELF keeps zero `gl*`.
- **The classification contract stays.** A draw may skip the software clip only when a conservative test
  proves it inside 7.9 of the guard band. When in doubt the answer is dirty.
- **No new renderer.** The thin entry is a submission shape over the existing GE data; merge and the 2D
  batcher are not touched.
- **One lane, one session.** Record the lane, driver object hash and `opt=` for every number.

## 1. Objective

Cut the per-instance submission cost of static meshes from ~62 µs to the 13-20 µs band with two PSP-gated
additions: a thin baked-mesh driver entry and a `DrawMeshInstanced` CPU loop that keeps the per-instance
work out of the raylib surface, then decide on a same-lane A/B whether the instanced path becomes the
documented fast path for repeated meshes.

## 2. Scope

**In:** baked indices/fmt/layout in `PspGeMesh`; `pspguDrawBakedMesh`; the conservative per-object clean
test; the PSP implementation of `DrawMeshInstanced`; the `PSP_THIN_DRAW` control; the 400/700/800 A/B and
the gate set.

**Out:** the merged path's CPU expansion (separate lever), new texture/format policy, 2D, the driver's
submission model, and any change to `DrawMesh` semantics for non-baked meshes.

## 3. Preconditions

- Clean tree at `3fa4c8eb4`; driver b54 installed and `--verify-install` clean.
- Lane B free; the M3D rebuild (`build/m3d.reference.prx`, 400) staged for the reference row.
- `libraylib` arms built with `PSP_MERGE_DRAWS=0` and `-O2`; the merged control with `-O3`.

## 3b. Design: the raylib-side change, gated for PSP

### 3b.1 Layering

```text
raylib DrawMesh            raylib DrawMeshInstanced
   │                           │
   └── baked? ────────────────►├── PSP branch (#if PLATFORM_PSP && GL11)
       │                       │     one entry per batch; per instance:
       │                       │     model matrix + draw command only
       ▼                       ▼
   rlpspDrawBakedMesh()  /  rlpspDrawBakedMeshBatch()
       │
       ▼
   pspguDrawBakedMesh()        driver, GL and native archives
```

`DrawMesh` keeps its current signature and behaviour; its baked branch swaps the client-array setup and
`rlDrawVertexArrayElements` for the thin entry. `DrawMeshInstanced` already exists in `raylib.h` for GL33;
the PSP branch implements the same contract as a CPU loop, so no user-facing concept is added.

### 3b.2 Baked facts (`PspGeMesh` extension)

```c
unsigned short *idx;      // 16-bit, 0-based; NULL when the mesh has no index array
int             idxCount; // mesh->triangleCount*3 (or vertexCount)
unsigned int    fmt;      // GU_* word for this layout
int             offTex, offNrm, offVtx, stride;   // computed once
float           bsphere[4]; // model-space centre + radius, for the clean test
```

Built in `pspGePack`, written back once with the vertices. `rlUpdateVertexBuffer`, `pspGeRemove` and the
existing invalidation paths drop the entry, so stale indices cannot outlive the mesh.

### 3b.3 Driver entry

```c
void pspguDrawBakedMesh(const PspGuBakedDraw *d);
// verts, idx, count, fmt, texture id, colour, model matrix pointer, clean flag
```

Sequence: emit material/texture/colour only when the cached state differs; one GUM matrix update for the
model matrix; one `sceGuDrawArray(GU_TRIANGLES, d->fmt, d->count, d->idx, d->verts)`. No client arrays, no
arena, no per-draw fmt/layout, no clip scan unless `d->clean == 0`. The native and GL archives share the
body; under `RLPSP_NATIVE` the matrix goes to GUM, under GL it uploads the CPU stack as today.

### 3b.4 The clean test

The exact 8-corner AABB classifier stays the authority for merge and for the current per-object path. The
thin path replaces its *per-instance* use with a model-space bounding sphere: transform the centre with the
model matrix, scale the radius by the largest scale component, and prove the sphere inside 7.9 of the
guard band through the cached P×V. A sphere that cannot be proven inside becomes dirty and keeps the
existing clip path. The two tests must agree on every `clip_probe` edge case or the sphere test is
rejected.

### 3b.5 Gating and controls

| switch | default | purpose |
|---|---|---|
| `PSP_THIN_DRAW` | 1 | 0 restores today's `DrawMesh` client-array path exactly |
| `PSP_THIN_CULL` | 1 | 0 skips the sphere test (all clean) — pixel control, not shippable |
| `PSP_INSTANCED` | app-side | showcase arm that calls `DrawMeshInstanced` instead of N `DrawMesh` |

Desktop builds see no change: the new code is inside the PSP/GL11 block, and the public header is untouched.

## 4. Tasks

| ID | Task | Size | Depends on | Verification | Evidence |
|---|---|---|---|---|---|
| T1 | **Bake the facts.** Extend `PspGeMesh` with rebased indices, fmt/layout and the bounding sphere in `pspGePack`; invalidate on update/unload | S | — | 400-cube per-object hashes unchanged; `COUNT`/`CALLPROBE` draws unchanged | §6 row 1 |
| T2 | **Thin entry, DrawMesh.** `pspguDrawBakedMesh` in both driver archives; `DrawMesh`'s baked branch calls it; `PSP_THIN_DRAW=0` restores the old path | M | T1 | per-call driver segment down; pixels 0 diff; merge and 2D untouched | §6 row 2 |
| T3 | **Sphere clean test.** Per-object clean proof from the baked sphere; fallback dirty; exact AABB kept for merge | M | T1 | `clip_probe MESH3D` EDGE 150/4095/5000/12000 identical vs `PSPGU_CLEAN_HINT=0`; showcase 0 diff | §6 row 3 |
| T4 | **Instanced API.** PSP branch of `DrawMeshInstanced` (one entry per batch, per instance matrix + draw); showcase arm behind `PSP_INSTANCED` | M | T2, T3 | 400/700/800 work vs the M3D rebuild; pixels 0 diff; zero `gl*` in the native ELF | §6 row 4 |
| T5 | **Gate and decide.** Controls `PSP_THIN_DRAW=0`, `PSP_THIN_CULL=0`; full 284/613 + checksum + clip edge; choose the documented fast path | M | T4 | every gate passes on the chosen default; the other arm stays buildable | §6 row 5 |
| T6 | **Close.** Record the per-call/per-frame table and the M3D comparison; update the audit, redesign, phase and sprint indexes; docs strict; commit and push | S | T5 | docs strict; clean tree | §8 |

## 5. Budgets

- **Per-call:** ≤ 20 µs (stretch 15) with the thin entry, measured in a production build (frame, not probe).
- **700 cubes:** CPU ≤ 16.68 ms before the 2D pass, i.e. the frame holds 60 fps with vsync on.
- **Pixels:** per-object hashes unchanged; merged unchanged; clip edge arm identical; 284/613 identical.
- **Link:** native ELF still exports no `gl*` entry point; GL control unchanged.
- **Memory:** baked indices ≈ 72 B per cube, in the existing bake table; no new arena or VRAM.

## 5b. Profiler plan

- Per-call: `PSP_CALL_PROBE` with `PSP_MATRIX_PROBE` (proportions) plus the production frame as the total.
- Per-frame: `PHASE_PROBE` (hud/begin3d/ground/cubes/end3d/end) at 400/700/800.
- GE: the `sceGuDrawArray` counter and list/display waits; work vs swap.
- Reference: the M3D rebuild (`20_BENCH_3D`, `-O2`, `COLS=20 ROWS=20/35/40`) on the same lane.

## 5c. Risks

| Item | Impact | Mitigation | Status |
|---|---|---|---|
| Sphere clean test is less conservative than the AABB | a guard-band object loses the software clip | clip edge arm, `PSP_THIN_CULL=0` control, fallback dirty | Planned |
| Baked indices outlive a mesh update | stale or scrambled geometry | invalidate in every update/unload path; checksum arm exercises it | Planned |
| `DrawMeshInstanced` semantics differ from GL33 | apps expect one GPU instanced draw | document the CPU-loop semantics in `raylib.h`/the sprint; same pixels | Planned |
| State leaks between batches | wrong texture/colour on the first instance | material/texture/colour written at batch start and on change; colour gate | Planned |
| Merge regresses | the shipped default gets slower | merge is untouched by the thin entry; merged hashes and work re-run | Planned |
| Driver stale install | false A/B (P10-S51 recorded one) | `--verify-install` on both arms before any comparison | Planned |

## 6. Measurements

Lane B (Street), driver b54, `VSYNC=0`, 250 frames, two runs per point.

| # | Arm | Per-call µs | 400 work | 700 work | 800 work | Captures |
|---|---|---|---|---|---|---|
| 0 | baseline, DrawMesh per-object | 62 (production) | 27.879 | 42.349 | 48.078 | ba894810 |
| 0b | M3D rebuild, same toolchain | 15.4 | 6.158 | 8.998 | 9.503 | verified |
| 1 | T1 baked facts | | | | | |
| 2 | T2 thin entry | | | | | |
| 3 | T3 sphere clean test | | | | | |
| 4 | T4 instanced API | | | | | |
| 5 | merged control | — | 19.762 native `-O2` / 19.826 GL `-O3` | 31.424 / 31.463 | 34.777 / 34.587 | 670d502c |

## 7. Exit criteria

- The thin entry is default on PSP (`PSP_THIN_DRAW=1`) with pixels unchanged and per-call ≤ 20 µs.
- 700 cubes at 400/700/800 measured against M3D on the same lane; the 60 fps frame result recorded.
- The clip edge arm and 284/613 pass on the chosen default; the control arms stay buildable.
- Native ELF zero `gl*`; docs strict; commit and push.

## 7b. Verification

- Both driver arms built cleanly and `--verify-install` clean before each comparison.
- `PSP_THIN_DRAW=0/1` and `PSP_THIN_CULL=0/1` A/Bs; the showcase checksum arm for both `DrawMesh` and
  `DrawMeshInstanced`.
- `clip_probe MESH3D` EDGE 150/4095/5000/12000 against the `PSPGU_CLEAN_HINT=0` control.
- `mkdocs build --strict`; commit and push.

## 8. Result

Not started. The per-call/per-frame table, the M3D comparison and the fast-path decision land here.

## 9. Follow-ups

- The merged path's CPU expansion (55 µs/cube) remains the other lever if uniform runs stay the default.
- A list-splice variant (copying a prebuilt GE command block per instance) is only worth measuring if the
  thin entry leaves ≥5 µs of submission cost.
- Per-backend `PSP_OPT` (`-O2` for native, `-O3` for GL) is a separate build decision.

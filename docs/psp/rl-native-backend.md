# rl-native backend — design proposal

> **Status:** Proposed · **Date:** 2026-12-08 · **Depends on:** phase 5 (native GU
> backend), phase 4 (rlgl batcher), sprint 114 T3 (per-call cost)

## Context

The port has already moved the bottom of the stack twice:

- **Phase 4** put the 2D batcher inside rlgl's `OPENGL_11` implementation
  (`platforms/rlpsp_batch.h`): 1,600 sprites at 60 fps, then 2,375 in phase 5.
- **Phase 5** replaced pspGL with `pspgu` (`tools/pspgu`, `libGL.a`): a GL 1.1
  implementation over `sceGu`. No pspGL symbols in the ELF, VRAM accounted.

What remains is one translation layer that our own measurements say is not free:
`rl*` → GL 1.1 calls → `pspgu` → `sceGu`. Sprint 114 T3 priced the middle of
that path (per-draw GE ~0.5 µs, CPU submission 43 → 1,099 µs at 3,200 draws), and
the per-call work measured in phases 10 is in driver/`rmodels` bookkeeping
(matrix 1–4 µs, cull ~13 µs, clip ~47 µs per call).

The compatibility question is smaller than it looks: raylib's core files never
touch the `RLGL` globals; they call **104 distinct `rl*` functions** of the 174
`RLAPI` declarations in `rlgl.h`.

## Decision to take

Add a **PSP-native backend** that implements the same `rl*` surface directly on
`pspgu`'s internal entry points, selected at build time (`RLPSP_NATIVE=1`), with
the current GL 1.1 path kept as the default and the parity reference.

Not in scope: changing raylib's public API, removing rlgl's declarations, or
forking upstream files in the default build.

## Architecture

```
raylib core (unchanged)            calls the same 104 rl* functions
   ↓
rlgl declarations (unchanged)      rlgl.h keeps its API and types
   ↓
implementation, selected by flag
   ├── upstream GL 1.1  (default)  ── pspgu (libGL.a) ── sceGu
   └── rl-native        (opt-in)   ── pspgu internals (no GL entry points) ── sceGu
```

The native implementation lives in `platforms/rl_native.*` and includes the
driver's internal header (or a new `pspgu_native.h`) for the parts that must not
be re-invented: texture residency and format, the CLUT/cooked path, the depth
bias, the vertex arena, and the submission model.

### Module ownership under the flag

| Layer | Owner | Notes |
|---|---|---|
| Matrix stack | `platforms/rl_native_math.c` | VFPU throughout; measured 3.5 → 1.1 µs per multiply; float32, no GE precision trap |
| 2D batch | reuse `rlpsp_batch.h` | the layout and sprite fast path are already proven; the native path only skips GL typing |
| 3D mesh | reuse `rlpsp_mesh.c` | bake + merge stay; the per-draw call becomes one `pspguDrawBakedMesh`-shaped call with no GL state block |
| Textures | driver internals | upload, format choice, residency, cooked blobs — the same code, called directly |
| Framebuffer/RTT | driver internals | `gl_fbo.c`'s logic moves behind a `pspgu*` entry; the surface is small but parity-critical |
| Immediate mode | native | `rlBegin/rlVertex*` writes into the batcher's buffer, not GL's |

## Compatibility contract

1. `rlgl.h` keeps every declaration, type and enum it has today.
2. The implementation block is chosen by the flag; the default build is
   byte-for-byte the current archive.
3. The 104 `rl*` functions raylib core calls must behave identically at the
   gates; the 70 declared-but-unused entries may share the default
   implementation.
4. `RLPSP_NATIVE` builds must pass the same gate set as the default: `basic_shapes`
   284, `batch_check` 613, `scene_2d`, `scene_3d`, `showcase` FBHASH, capture
   parity.

## What this buys, and what it costs

**Buys:** one less translation per call; a matrix stack on the VFPU; a 3D draw
that is one call with no GL state block; fewer places where PSP limits (512-texel
windows, no shaders, float24) are encoded twice.

**Costs:** a second implementation to keep at parity; drift from upstream raylib
when rlgl's API changes; the driver's internals become a public surface of the
backend, so `pspgu_internal.h` needs a stable subset; every gate has to run
twice.

## Risks

| Risk | Mitigation |
|---|---|
| Two backends diverge silently | gates run both; pixel parity is the acceptance, not the timing |
| Upstream rlgl changes | the flag keeps the default on upstream; the native file only implements the subset core uses, and a build fails loudly on a missing symbol |
| RTT parity | treat `gl_fbo` parity as its own task with captures, before the 3D path |
| Driver internals churn | define `pspgu_native.h` as the allowed subset and keep it small |

## Proposed phases

| Sprint | Scope | Exit |
|---|---|---|
| N1 | skeleton: flag, `platforms/rl_native.c`, matrix + state over pspgu; 2D batch path | `basic_shapes` 284, `batch_check` 613 identical to default |
| N2 | 3D: baked-mesh draw with no GL state block; lighting/fog path | `scene_3d` capture identical; per-call cost measured against the default |
| N3 | textures: reuse driver residency/cooked path; RTT via `gl_fbo` logic | `showcase` FBHASH identical; cooked texture parity |
| N4 | gates and decision: adopt only if default-build parity holds and the per-call cost is lower beyond the run spread | decision recorded in the phase index |

## Open questions

1. Do we accept a build-time flag (two archives per release) or a runtime switch
   (one archive, both paths)?
2. Does the native path keep the GL entry points linked for third-party code that
   calls GL directly, or does it remove `libGL.a` from those builds?
3. Where does `rlglData`/`rlRenderBatch` compatibility end — user code that reads
   `RLGL` internals is rare but legal.

# Sprint 128 (P10-S53) — PSPGU follow-ups: optional levers

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S53 |
| Branch / base commit | `master` @ `ee72a3cab`; driver pspgu `b57` |
| Started / closed | 2026-12-14 (written) / — |
| Build number(s) | driver `b57` (baseline) and later builds; `libraylib` default native (`RLPSP_NATIVE=1`, `NATIVE=1`) |
| Tasks | 0/6 done |

## 0. Handover

**Situation.** The native PSPGU backend is the default (`RLPSP_NATIVE=1`, `NATIVE=1`) and finalized on
driver `b57` (`PSPGU_QUEUE=0`, `PSPGU_VFPU=1`, content hash
`3a229b0362d500cdee2041cf1ef5556f775b202368a9509ba959665da60fedd8`). All parity gates pass byte-for-byte
and the 3D instanced showcase holds the panel refresh at ~1500 cubes; 2D bunnymark runs 7,000 sprites
at ~59.7 fps. Five optional levers were deliberately left opt-in or unexplored; this sprint measures each
one and keeps only those that are exact and pay for themselves.

**Read before acting**, in this order:

1. [Memory map](../memory-map.md) §8 and the `P10-S52` update — the recorded defaults and evidence.
2. [Sprint 127](127-phase10-thin-instanced-path.md) §6i–§6m — ceiling numbers, the queue prototype,
   the queue default decision, and the PSPForge 2D review.
3. `src/platforms/rl_native.c:593` (`rlSetBlendMode`), `tools/pspgu/gl_state.c:160` (`glBlendFunc`),
   `tools/pspgu/gl_draw.c:1942-2090` (merge/pin slots and the queue copy),
   `src/platforms/rlpsp_mesh.c:709-1105` (merge slots), `src/platforms/rlpsp_2d.c` (`rlpspDrawTextureQuadsEx`),
   `tools/psp-texcook.py` (offline CLUT8 cooking).

**First action.** Build and confirm the baseline on Lane B with `PSPGU_QUEUE=0`:
`tools/pspgu-build.sh --check` then run `psp_showcase` at 400 and `psp_2d_bunnymark` MODE=1.

**Hard rules.**

- **Pixels do not move** on any adopted default. Every gate listed in §7b must stay byte-identical.
- **One variable per run; one lane, one session.**
  `export PSP_LANE_OWNER=studio-1; /home/psp/raylib-psp/tools/psp-lane.sh --lane b lock --purpose "<task>"`
  and always unlock. Lane B defaults: `PSPDEV=/home/psp/toolchains/pspdev-street`,
  root `/home/psp/psp-lanes/street`, port `10000`.
- **PSP-gated and PSP-only.** New code lives under `PLATFORM_PSP && GRAPHICS_API_OPENGL_11`; the
  native ELF keeps zero `gl*` references; `pspgu-build.sh --verify-install` must be clean after every
  driver change.
- **A default flips only with a full gate sweep**, not just the benchmark arm. Unsupported or
  pixel-moving experiments are recorded as rejected with numbers.
- **No new renderer.** Each task extends the measured driver/raylib seam; do not revive rejected
  levers (alpha test >0, depth-clear skip, 5650 showcase texture, front-to-back ordering,
  `GU_TRANSFORM_2D` 16-byte vertices).

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status
$L --lane b lock --purpose "P10-S53 T1"

cd /home/psp/raylib-psp
export PSPDEV=/home/psp/toolchains/pspdev-street
tools/pspgu-build.sh --check
tools/pspgu-build.sh                 # default: PSPGU_QUEUE=0 PSPGU_VFPU=1
PSPGU_QUEUE=1 tools/pspgu-build.sh   # queue arm
tools/pspgu-build.sh --verify-install

make -C psp-tests/samples/psp/psp_showcase   PLATFORM=PLATFORM_PSP
make -C psp-tests/samples/psp/psp_2d_showcase PLATFORM=PLATFORM_PSP
make -C psp-tests/samples/psp/psp_2d_bunnymark PLATFORM=PLATFORM_PSP MODE=1 QB_ARM=1
```

**Do not touch.** Other phases, the public desktop ABI, audio, input, the merged-vs-instanced
decision, and any already-rejected lever in §6i/§6l.

## 1. Objective

Decide five open PSPGU levers with device evidence: either make the queued submission model default
without regressing the merged path, ship a public bulk 2D sprite entry, establish whether exact CLUT8
cooking speeds up the 2D fill path without changing pixels, make additive/custom blend modes work on
the native backend, and establish whether any pixel-identical 3D lever raises the ~1500-cube 60 fps
ceiling. Each task ends adopted (`done` with gates) or rejected (`done`/`dropped` with numbers).

## 2. Why now

The finalization pass (127 §6m) closed the backend with two performance levers still opt-in or
unexposed and two correctness/policy questions open: `PSPGU_QUEUE=1` cuts 3D instanced CPU work
22–40 % but penalizes the merged path +18 %; the pinned bulk 2D entry renders 7,000 sprites at
7.112 ms CPU but is parked as a private API; `TEXFMT=4444` reaches 59 fps on the 2D showcase by
quantising colour; and the native `rlSetBlendMode` silently ignores additive blending. Closing them
leaves Phase 10 with no known unmeasured defaults.

## 3. Scope

**In:** zero-copy pinned merge runs under `PSPGU_QUEUE`; the queue-default decision; public exposure
and integration of the pinned bulk 2D path; an exact CLUT8 2D texture-cooking measurement; native
`rlSetBlendMode` mapping with a pixel gate; bounded 3D GE-ceiling experiments; close-out gates and
docs.

**Out:** new texture compression formats, mipmaps, `DrawMeshInstanced` redesign, per-object path
changes, 2D `GU_TRANSFORM_2D`/16-byte vertices, changes to the exact guard-band default
(`PSP_INSTANCED_EXACT=0` stays), and any change that moves default pixels.

## 4. Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | Zero-copy per-run pinned merge buffers under `PSPGU_QUEUE`, then the queue-default decision | `todo` | queue 400-cube merged work ≤ direct 21.073 ms (+2 % max) with instanced gains retained (1500 work ≤ 9.7 ms, borderline edge ≥ ~1540); full self-check gates identical → flip `PSPGU_QUEUE` default to 1 and record | — |
| T2 | Public bulk 2D sprite API: expose `rlpspDrawTextureQuadsEx` in an installed PSP header and wire it into the regular 2D batch seam | `todo` | `qb_probe` builds/runs on default native; 7,000 sprites MODE=6 `QB_ARM=1` ≤ 7.5 ms CPU, `PIN2D mismatches=0`, capture byte-identical to the `DrawTexturePro` loop | — |
| T3 | Exact CLUT8 cooking on the 2D fill path | `todo` | `psp_2d_showcase` with cooked CLUT8 glow/ring/bunny: capture diff 0 vs 8888; measure avg/work vs 19.622 ms (4444 reference 16.949 ms); adopt only if exact and faster | — |
| T4 | Native 2D `rlSetBlendMode` correctness | `todo` | new `blend_gate` probe: ALPHA unchanged, ADDITIVE and ADD_COLORS match CPU expected within 1 LSB; existing gates identical | — |
| T5 | 3D GE ceiling levers | `todo` | bounded experiments against 1500-cube baseline (work 12.398 direct / 9.622 queue, avg 16.697); adopt only pixel-identical ≥5 % ceiling/work gain, else record negative | — |
| T6 | Close: full default gate sweep, docs, install, commit/push | `todo` | §7b full matrix on the shipped defaults; docs strict build; `--verify-install`; memory-map updated | — |

### Task log (append-only)

- 2026-12-14 — sprint written, all tasks `todo`

### T1 — Queue default via zero-copy per-run merge buffers

**Problem.** Under `PSPGU_QUEUE=1`, `pspguDrawMergedArraysPinned*` (`tools/pspgu/gl_draw.c:2073-2100`)
copies each merged run into the per-list arena because a queued list is read at `pspguEndFrame()` while
raylib's `pspMergeVerts[2]`/`pspMergeIdx[2]` (`src/platforms/rlpsp_mesh.c:757-761`) hold one run per
list slot and the next run in the same frame overwrites it. The copy costs +18 % work on the merged
path (400 cubes: queue 24.832 vs direct 21.073 ms, VSYNC=0 100f). The instanced path uses
`pspguDrawBakedBatch` and does not copy, so it gains 22–40 % (400 4.976→3.470, 700 7.210→4.881,
800 7.881→5.350, 1500 12.398→9.622 ms).

**Approach.** Mirror the 2D pinned layout (`rlpsp_2d.c`), which already appends per-list runs with a
per-frame used offset:

- give each driver list slot a per-frame ring/slab of merge runs, reset at frame end, so every run in
  the frame occupies its own range and remains untouched until that list's previous GE run completes;
- either the driver hands raylib the destination pointers (`pspguMergeAlloc(vb, ib)` returning a
  run token + `void*`) and raylib builds directly there (true zero copy), or raylib owns per-list
  run rings sized from the measured worst frame and passes the run token to the pinned entry;
- keep the arena-copy path as fallback when the slab/ring is full; keep the weak-symbol contract so a
  stale driver still links and degrades to the copying entry;
- memory must be accounted in the doc (current static merge buffers are
  2 × (8192×32 + 24576×2) = 622,592 B); do not grow the footprint without recording the delta.

**Decision rule.** Run the full §7b gates with `PSPGU_QUEUE=1` after the change, plus the merged-path
A/B at 400 cubes vs direct. If gates are byte-identical and the merged path is within +2 % of direct,
flip `PSPGU_QUEUE ?= 1` in `tools/pspgu/Makefile`, rebuild, update `environment.md` (driver build/hash)
and the sprint-127 follow-up; otherwise keep `0` and record the remaining gap.

### T2 — Public bulk 2D sprite API

`rlpspDrawTextureQuadsEx` (`src/platforms/rlpsp_2d.c:59`, header `src/platforms/rlpsp_2d.h`) renders
7,000 sprites at 7.112 ms CPU / 4.355 ms GE wait (`PIN2D draws=200 mismatches=0`) versus 13.304 ms for
the `DrawTexturePro` loop, but its header still carries the sprint-100 "unresolved trap" note and the
header is not part of the installed include tree unless staged. Tasks:

- update the stale header comment (the b57 matrix fix resolved the black-screen path); keep it
  PSP-gated and additive;
- ensure the header is installed (`pspgu-build.sh` or the raylib install step) and `qb_probe` builds
  against the installed headers on the default native library (current `qb_probe/Makefile` links
  `-lglut -lGLU -lGL -lpspgu -lpspvfpu`; trim to what default native needs);
- verify the call ordering contract with the regular batch: pinned draws flush pending batch runs
  first, restore `rlpsp.mode`, and integrate frame-end reset (`rlpsp2dFrameEnd`);
- decide whether `DrawTextureQuads` (raylib-style naming) should be the documented wrapper; do not
  break the existing internal name used by tests;
- benchmark `psp_2d_bunnymark` MODE=6 `QB_ARM=1` VSYNC=0 and VSYNC=1, and diff its capture against
  the MODE=1 loop; gate on `mismatches=0` and byte-identical pixels.

### T3 — Exact CLUT8 on the 2D fill path

The 2D showcase is GE fill/texture-fetch bound: default 8888 avg 19.622 ms / 51.0 fps; uploading glow
and ring as 4444 drops to 16.949 ms / 59.0 fps but quantises colour. All showcase 2D demo textures
have ≤256 unique RGBA colours (bunny 15, glow 186, ring 231), and sprint 109 showed offline CLUT8 is
pixel-identical to 8888 at 5,120 vs 8,192 B. Measure CLUT8 fetch on this fill path:

- cook showcase textures with `tools/psp-texcook.py` (CLUT8, exact palette) and load them through the
  existing cooked path; keep 8888 as the library default;
- compare capture diff (must be 0), avg/work/display-wait, and 4444 reference;
- if CLUT8 does not beat 8888 meaningfully (expectation from the sprint 109 3D arm: no GE gain), record
  a negative result; if it matches 4444 speed exactly, decide with the user whether exact-offline
  cooking becomes the recommended asset path for the showcase (policy stays offline).

### T4 — Native `rlSetBlendMode`

`rl_native.c:593` is a no-op, and `rlgl.h`'s `rlSetBlendMode` is compiled only for GL33/ES2, so
`BeginBlendMode(BLEND_ADDITIVE)` never changes the GE blend factors even though `glBlendFunc` in
`tools/pspgu/gl_state.c:160-193` supports `(SRC_ALPHA, ONE)` and `(ONE, ONE)` via `GU_FIX`.

- implement the `rlBlendMode` mapping in the native shim (and keep the GL11/native behavior in step):
  `RL_BLEND_ALPHA` → `GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`; `RL_BLEND_ADDITIVE` →
  `GL_SRC_ALPHA, GL_ONE`; `RL_BLEND_ADD_COLORS` → `GL_ONE, GL_ONE`; `RL_BLEND_ALPHA_PREMULTIPLY` →
  `GL_ONE, GL_ONE_MINUS_SRC_ALPHA`; unsupported modes (`MULTIPLIED`, `SUBTRACT_COLORS`, custom
  equations) log once and stay alpha (no fake support);
- ensure the change flushes pending merged/batch runs first (`RLN_MERGE_FLUSH`, same as today);
- add `psp-tests/blend_gate`: draw known 8888/5650/4444 quads over a fixed background under ALPHA and
  ADDITIVE and compare sample pixels against a CPU model within 1 LSB; record ALPHA before/after and
  confirm existing gates unchanged.

### T5 — 3D GE ceiling

Baseline: showcase 1500 300f avg 16.899 / work 15.254 / swap 1.644 on final default; instanced culled
1500 1000f avg 16.697 (queue work 9.622, direct 12.398), clean ceiling ~1500, borderline ~1520 direct
/ ~1560 queue; beyond that GE/display bound. Test only pixel-identical levers, each as a single
variable on Lane B:

- GE-side state/draw overhead at the 1500-cube scene (e.g. whether the per-instance `sceGuSetMatrix`
  command block can be compacted without touching pixels, and whether the GE list size/spin partition
  helps);
- vertex-format compaction (the bake is 20 B/vertex with `GU_NORMAL_8BIT`; position/normal format
  variants must keep the scene_3d arms identical);
- overdraw/texture-fetch reductions that preserve output exactly (none: front-to-back ordering was
  already rejected for hash movement; 5650 rejected);
- any candidate must show either ≥5 % higher clean cube ceiling or ≥0.5 ms work reduction with hashes
  `c548ce27/2e7b0b17/ba894810` (400), `2d3f1de2/4e498809/e46549f6` (700), `d4aab169/baf36316/7c095832`
  (800), `f8ce38c7/dbe347bf/c56011ff` (1500) unchanged. Otherwise drop with the measured number.

### T6 — Close

Restore the shipped defaults, clean rebuild `libraylib.a` + driver, re-stage headers, `--verify-install`,
run the full §7b matrix, record results in §7 and §9, update `environment.md`, `recipes/benchmarking.md`
if build/run defaults change, and [memory-map](../memory-map.md) §8. Commit and push.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| 2D 7,000 sprites frame | ≤ 16.7 ms (60 fps) | 16.749 ms default (59.7 fps) | `[measured: device]` |
| 3D 1500 cubes frame | ≤ 16.7 ms at panel refresh | 16.697 ms instanced culled | `[measured: device]` |
| merge-path work regression under queue | ≤ +2 % vs direct | +18 % at 400 cubes today | `[measured: device]` |
| static RAM delta from pinned runs | ≤ +64 KiB | — | — |

## 6. Measurements

Record every run with lane, driver build/hash, `opt=`, frame count, and `VSYNC`. Control → change →
control for each lever. Use the existing `psp-tests` harnesses:

- 3D: `psp-tests/samples/psp/psp_showcase` at 400/700/800/1500, VSYNC=1 and VSYNC=0, plus merged
  400 VSYNC=0 100f for T1;
- 2D: `psp_2d_bunnymark` MODE=1 and MODE=6 `QB_ARM=1`, `psp_2d_showcase` default, `TEXFMT=4444`,
  and CLUT8;
- parity: the §7b gate commands.

## 7. Exit criteria

- [ ] each of T1–T5 is `done` with either an adopted change and full gates, or a recorded negative
- [ ] final default build passes the full §7b matrix
- [ ] `tools/pspgu-build.sh --verify-install` clean; content hash and build number recorded
- [ ] `mkdocs build --strict` passes; sprint, environment and memory-map updated
- [ ] Lane B unlocked

### 7b. Verification

Mandatory on any change that enters a default:

```sh
# gates (Lane B, default native library)
psp-tests/basic_shapes/main      -> 284, diff 0 vs gl_bs.raw
psp-tests/batch_check/main       -> 613, diff 0 vs t4_gl_bc.raw
psp-tests/colour_gate/main       -> UNLIT/LIT/HUD/TEXTURED/COLOURGATE PASS
psp-tests/scene_3d/main          -> 9 arms: both/flat/tex/LIGHT=ge/FOG=linear/TEXENV replace/decal/add/TEX5650=1, all 0 diff
psp-tests/rtt_probe/main         -> six modes direct/rtt/readback/depth/churn/size, 0 diff (readback diff=1088, churn created=12 delta=0)
psp-tests/texture_pattern/main   -> 0 diff
psp-tests/cooked_probe/main      -> trilinear c4228525 / 54523
psp_showcase 400/700/800/1500    -> c548ce27/2e7b0b17/ba894810, 2d3f1de2/4e498809/e46549f6,
                                    d4aab169/baf36316/7c095832, f8ce38c7/dbe347bf/c56011ff
psp_2d_bunnymark MODE=1 7000     -> capture identical to reference; MODE=6 PIN2D mismatches=0
native ELFs                    -> zero undefined gl* symbols (nm -u)
```

## 8. Result

_To be written on close._

## 9. Follow-ups

- Carried from Sprint 127 §9: per-object path remains opt-in (`PSP_MERGE_DRAWS=0`), exact guard-band
  classifier opt-in (`PSP_INSTANCED_EXACT=1`), 2D texture default 8888, `PSP_BATCH_CAP=4096`.
- Any task dropped here should be listed with its measured negative and the next phase it would
  belong to.

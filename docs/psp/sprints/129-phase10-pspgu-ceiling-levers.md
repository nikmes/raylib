# Sprint 129 (P10-S54) — PSPGU ceiling levers

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S54 |
| Branch / base commit | `master` @ `a4d8dde0a`; driver pspgu `b59` |
| Started / closed | 2026-12-14 (written) / 2026-12-15 (closed) |
| Build number(s) | driver `b59` baseline; bump `PSPGU_BUILD` (`tools/pspgu/pspgu_internal.h:94`) on driver changes; library default native `-O3` |
| Tasks | 8/8 done |

## 0. Handover

**Situation.** Native PSPGU with driver `b59` is the default
(`RLPSP_NATIVE=1`, `NATIVE=1`, `PSPGU_QUEUE=1`, `PSPGU_VFPU=1`, library `-O3`). Measured ceilings at
P10-S53 close: **~1500 cubes clean @60 fps** (`psp_showcase` instanced, 20×N, frustum culling;
~1540 borderline), **~8,150 bunnies @60 fps** via the per-sprite `DrawTexturePro` loop, and
**~9,500 bunnies @60 fps** via the bulk `rlpspDrawTextureQuadsEx` path. Seven further levers were
identified as untested or only partially tested; this sprint measures each one and adopts only
pixel-identical wins.

**Baselines to compare against (b59, Lane B, final default):**

- 3D instanced: `PSP_INSTANCED=1 COLS=20 ROWS=75 FRAMES=1000 VSYNC=1` → avg 16.697–16.798 ms,
  work 9.709–11.233 ms (session spread); 1540 avg 16.714 ms; 1600 misses. Hashes:
  400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`,
  800 `d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff`; merged 400
  `86b1e3c2/c4b13eb4/670d502c`.
- 2D bunnymark (padded benchmark arrays `BUNNY_PAD 16`): MODE=1 7,000 work 13.702 ms, 60 fps
  ceiling ~8,150 (8,180 drops); MODE=6 7,000 work 7.734 ms, 8,192 holds avg 16.753 / work
  11.433, 9,500 avg 17.229 / p95 16.751, 9,600 drops; MODE=1 vs MODE=6 capture diff 147 px all
  inside the HUD mode text (0 outside).

**Read before acting:**

1. [Sprint 128 §8](128-phase10-pspgu-follow-ups.md) — final defaults, bunnymark sweep and
   array-aliasing correction; [Sprint 127](127-phase10-thin-instanced-path.md) §6h–§6j (transform
   loop, instanced path, submission floor).
2. `src/platforms/rlpsp_2d.c` (`RLPSP2D_MAX_SPRITES`, `rlpsp2dSlots`, pinned branch and
   fallback), `tools/psp-texcook.py` (RGBA-exact CLUT8), `psp-tests/samples/psp/psp_2d_showcase`
   (CLUT arm pattern).
3. `psp-tests/samples/psp/psp_showcase/main.c` (frustum helpers, checker texture, instanced loop
   with 4 trig calls per cube), `src/rlpsp_math.h:32-108` (`rlpsp_sincosf`, VFPU context),
   `tools/pspgu/gl_draw.c:1599-1636` (`pspguDrawBakedBatch`), `tools/pspgu/gl_texture.c:1369-1475`
   (cooked textures).
4. `docs/psp/recipes/benchmarking.md` — lane/session protocol and checksum rules.

**Hard rules.**

- **Pixel parity is the gate.** Any adopted default keeps the §7b matrix byte-identical; for
  hash-checked scenes the four instanced hashes and merged 400 hash must not move.
- **One variable per run; one lane, one session.** Lock Lane B with
  `PSP_LANE_OWNER=studio-1 /home/psp/raylib-psp/tools/psp-lane.sh --lane b lock --purpose "<id>"`,
  `eval "$(… env)"`, and unlock on every exit path. The driver is statically linked into every PRX:
  rebuild the sample after every driver arm; clean stale objects after every flag/arm change.
- **No regressions to the shipped defaults.** `PSPGU_QUEUE=1`, `PSPGU_VFPU=1`, `PSP_OPT=-O3`,
  `RLPSP_NATIVE=1` stay unless a same-session A/B and full gate sweep justify a change.
- **32 MB profile matters.** Any static RAM increase must be measured on the PSP-1000 lane A
  (32 MB) as well as Street lane B; do not make a default that fails boot/loads or starves the heap
  on the 32 MB profile.
- **Do not retry rejected pixel-moving levers:** 5650 showcase texture, front-to-back ordering,
  alpha-test >0, depth-clear skip, 16-byte s8 positions, OBB frustum culling (T5 here is only the
  zero-cost exact circumsphere radius).

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
L=/home/psp/raylib-psp/tools/psp-lane.sh
$L --lane b status && $L --lane b lock --purpose "P10-S54 T1"
eval "$($L --lane b env)"; export PATH="$PSPDEV/bin:$PATH"
cd /home/psp/raylib-psp
./tools/pspgu-build.sh --check
# library rebuild + stage when library changes
(cd src && rm -f *.o platforms/*.o libraylib.a && make PLATFORM=PLATFORM_PSP -j8) | tee /tmp/p10s54_lib.log
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"
# sample/probe: clean, build, copy PRX to $HOSTFS, reset+sleep 6, run, capture after DONE
```

**Do not touch.** Unrelated audio work in the tree, the merged-vs-instanced decision, the exact
guard-band default (`PSP_INSTANCED_EXACT=0`), and any already-rejected lever above.

## 1. Objective

For each of the seven remaining ceiling candidates — pinned 2D capacity, cheaper bulk 2D vertex
emission, MODE=1 call-floor audit, app-side VFPU/table trig, exact circumsphere culling, exact CLUT8
3D texture fetch, and GE command/state compaction — run one bounded same-session A/B and either
adopt a pixel-identical, measured win or record a negative result with its number.

## 2. Scope

**In:** the seven experiments, their probes/arms, the memory ledger for any larger static buffer,
the final close-out gate sweep and docs.

**Out:** changes to the driver submission model, new renderers, quality-losing texture formats,
pixel-moving culling/order changes, audio work, and speculative rewrites not tied to one of the
seven tasks.

## 3. Preconditions

- [ ] Clean tree for our files; driver `b59` content hash `c2485ef9…` installed;
  `./tools/pspgu-build.sh --check` and `--verify-install` clean.
- [ ] Lane B free; `usbhostfs_pc -b 10000` serving `/home/psp/psp-lanes/street`; assets
  `textures/bunnymark/wabbit_alpha.png`, `cook7.psptck`, `glow.psptck`, `ring.psptck` staged.
- [ ] Lane A available for the 32 MB memory check (`PSP_LANE_OWNER`, lane a lock, toolchain
  `/home/psp/pspdev`); stop if another owner holds it.
- [ ] Recorded baseline captures from P10-S53 under `$HOSTFS` (`fin_scene_*`, `queue3_rtt_*`,
  `gl_bs.raw`, `t4_gl_bc.raw`) and the checksum baselines in §0.
- [ ] Profiler binaries present: `/home/psp/psp-performance-studio/build/host-release/tools/cli/psp-studio-cli`,
  `.../tools/trace-analyzer/trace-analyzer`, `target/psp/sampler/sampler.prx`; SDK archive built for
  the active lane toolchain (`make -C /home/psp/psp-performance-studio/target/psp/sdk`).
- [ ] User approval for device use; one lane/session per timing row.

## 4. Tasks

| ID | task | status | verification → expected | evidence |
|---|---|---|---|---|
| T1 | Pinned bulk 2D capacity above 8,192 | `done` | test `RLPSP2D_MAX_SPRITES` 12,288 / 16,384; MODE=6 captures diff 0 vs old fallback at 9,000–12,000 (outside HUD), `PIN2D mismatches=0 fallbacks=0`; ceiling rises above 9,500; PSP-1000 32 MB boot/heap ok; record BSS delta | **Adopted 12,288 default** (`src/Makefile` override + source default). 9,000–12,000 parity vs 8,192 fallback: **0 diff** (0 outside HUD); `PIN2D 200/0/0`; work 9k 15.512→10.394, 10k 16.214→10.989, 12k 35.415→12.710 ms; 10,000 avg 17.012 / p95 16.745 (was 25.089), ceiling above old 9,500. BSS delta +393,216 B (+384 KiB; 768→1,152 KiB); 16,384 opt-in (+786,432 B) also boots/runs on PSP-1000 32 MB: resident partition free 782,336 / max 524,288 B on both lanes; ELF BSS 2,676,408 B (12,288) / 3,069,624 B (16,384) |
| T2 | Cheaper per-sprite vertex emission in the bulk 2D path | `done` | first prove any 16/20-byte or through-mode candidate pixel-identical on a one-quad probe; then ≥0.5 ms less work at 7,000/9,000 or higher ceiling with capture parity; else drop | **Dropped:** tight 24-byte fill loop (pointer increments, 32-bit tint copy) measured 7,000 7.727→7.698 ms, 9,000 9.804→9.738 ms (−0.03 / −0.07 ms, below 0.5 ms bar), reverted. Through-mode/16-byte candidate stays rejected on 079 T4 (exact but slower 0.942→0.972 ms one quad, 8.583→9.531 ms at 1,600 sprites) and 085 T2b |
| T3 | MODE=1 call-floor audit and bulk recommendation | `done` | MODE=1 vs MODE=5 seam at 7,000 quantifies remaining per-call overhead; try at most one library-side reduction; gate capture parity; document bulk API threshold if no gain | MODE=5 fixed to the current `rlpspDrawQuad` fast seam (old rlBegin sequence measured 19.788 ms). 7,000 200f VSYNC=0: MODE=1 work **13.676**, MODE=5 **11.114** ms; residual **2.562 ms** (0.366 µs/sprite); capture diff 145 px HUD only, **0 outside HUD**. Studio hotpaths MODE=1: samples 4518 / user 3648 / kernel 870, DrawTexturePro 40.1%, main 31.1%, memcpy 25.1%, unknown 0; MODE=5: user 3690, main 59.8%, memcpy 36.2%, unknown 0. Residual is the API/ABI body itself; no library-side change met the bar; recipe records **>8,000 sprites → `rlpspDrawTextureQuadsEx`** |
| T4 | App-side trig: VFPU sincos or table in instanced showcase | `done` | hashes `c548…/2d3f…/d4aa…/f8ce…` and merged 400 unchanged; measure work/ceiling (4 trig calls/cube); adopt only if exact + ≥0.5 ms or ≥5 % ceiling, else drop | **Dropped on pixel parity:** VFPU `vrot.p` sincos cut 1500 400f VSYNC=1 work **12.489→5.109 ms** and removed libm trig (37.3% of user samples → 0%), but moved hashes: inst400 60/240 `f2709a64/7c5505cb` (vs `c548ce27/ba894810`), inst700 120 `f247212a` (vs `4e498809`), inst800 240 `4577189e` (vs `7c095832`); merged 400 and inst 1500 matched. Rework reverted. Studio baseline 5979/4280/1699, candidate 4862/2430/2432, unknown 0 both. Retained as opt-in `TRIG_VFPU=1` calling the library `PSP_SinCos()` helper (default 0 keeps libm and all hashes; `psp_showcase` and launcher 3D); library build switch `PSP_VFPU_SINCOS` defaults 1 (VFPU) and `0` makes the helper scalar libm — verified both arms on device |
| T5 | Exact circumsphere culling radius `sqrt(3)/2*s` | `done` | replace `0.9*s` with exact `0.8660254*s` only (no box test); hashes unchanged; 1500/1540/1600 sweep; adopt if measurable win, else record | **Adopted:** exact `0.8660254f*s`; merged 400 and inst 400/700/800/1500 hashes unchanged; 1000f VSYNC=1 work base→exact: 1400 9.854→9.845, 1500 11.233→11.213, 1540 11.567→11.556, 1560 11.620→11.608, 1600 11.820→11.804 ms (avg 1500 16.813→16.797, 1540 16.963→16.931); consistent small exact gain, no ceiling change |
| T6 | Exact CLUT8 3D showcase checker texture | `done` | cook the 64×64 two-colour checker to PSPTCK1 CLUT8; 8888 vs CLUT capture diff 0 and hashes identical; measure work/GE wait/ceiling; adopt only if exact and faster | **Adopted as opt-in arm (`CLUT_TEX=1`):** `gen_checker.py` + staged `showcase_checker.psptck`; merged 400 and inst 400/700/800/1500 hashes identical; 1500 raw capture `cmp` identical. 1500 1000f VSYNC=1: 8888 work **11.211** / avg 16.798 vs CLUT **7.989** / **16.698** (−3.222 ms); ceiling 1600 avg 16.697 / work 8.486, 1700 16.697 / 8.906, **1800 16.696 / 11.293 holds clean** (vs 1500 baseline). Runtime default stays 8888; CLUT remains the offline-asset recommendation |
| T7 | GE command/state compaction for `pspguDrawBakedBatch` | `done` | instrument per-instance list bytes and GE time at 1500; bounded compaction candidates preserving pixels; adopt only ≥0.5 ms work or ≥5 % ceiling with hashes unchanged, else record negative | **Negative:** GE-list capture at 1500: steady list **17,806 words (71,224 B; max 72,860)**, **931 draw commands/frame**, **928 instance matrices**; **19 words (76 B)/instance** = 13 matrix (cmd+12 floats) + 1 vtype + 4 base-address + 1 draw. Aligned path always taken (`models[64*16] aligned(16)`, 64 B chunk stride). `PSPGU_REPLAY` (queue=0 serial attribution): CPU build **8.18 ms** vs GE **12.87–13.33 ms** at 1500 VSYNC=0. Studio sampler 1500: samples 5827 / user 4188 / kernel 1639 / unknown 2; top main 17.2%, `rlpspDrawBakedBatch` 16.7%, libm trig ~36%, `sceGuSetMatrix` 10.3%, `sceGuDrawArray` 4.7%. Chunk 64→512 candidate work 12.478→**13.350 ms** (+0.87, worse), reverted; command-compaction headroom is ≤5/19 fixed words and not worth a raw-list rewrite |
| T8 | Close: full default gate sweep, memory ledger, docs, install, commit/push | `done` | all adopted changes full §7b matrix; 32 MB check if RAM changed; strict docs; `--verify-install`; memory-map updated | Full §7b gates pass: `basic_shapes` 284 + byte-identical `gl_bs.raw`; `batch_check` 613 + identical `t4_gl_bc.raw`; `colour_gate PASS`; `scene_3d` 9/9 identical `fin_scene_*`; `rtt_probe` 6/6 identical `queue3_rtt_*` (`readback diff=1088`, churn `created=12 delta=0`); `texture_pattern` identical `gd_pattern.raw`; `cooked_probe` `c4228525/54523` identical `gd_cooked_native2.raw`; showcase hashes merged 400 `86b1e3c2/c4b13eb4/670d502c`, inst 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff`; 2D MODE=1/MODE=6 capture diff 147 px HUD only / **0 outside**, MODE=6 7.730 ms work `PIN2D 200/0/0`; 11 native ELFs zero undefined `gl*`; driver b59 `--verify-install` clean (`c2485ef9…`); memory ledger Lane A/B above; strict docs pass; push |

### Task log (append-only)

- 2026-12-14 — sprint written, all tasks `todo`
- 2026-12-15 — T1 `done`: `RLPSP2D_MAX_SPRITES` override; default 12,288 (BSS +384 KiB; 16,384 opt-in +768 KiB, both boot on PSP-1000 32 MB); parity 0 diff 9k–12k, `PIN2D 200/0/0`, 10,000 holds (avg 17.012, p95 16.745).
- 2026-12-15 — T2 `done` (negative): tight 24-byte fill loop saved 0.03–0.07 ms (<0.5 ms bar), reverted; through-mode rejected on 079 T4 / 085 T2b.
- 2026-12-15 — T3 `done`: MODE=5 fixed to current fast seam; MODE=1 13.676 vs MODE=5 11.114 ms at 7,000 (residual 2.562 ms); Studio hotpaths both arms; recipe updates bulk threshold >8,000.
- 2026-12-15 — T4 `done` (dropped on parity): VFPU `vrot.p` sincos 12.489→5.109 ms work but moved four frame hashes; reverted; sampler before/after recorded.
- 2026-12-15 — T5 `done` (adopted): exact `0.8660254f*s`; hashes unchanged; 1400–1600 sweep shows 0.009–0.020 ms work improvement.
- 2026-12-15 — T6 `done` (opt-in arm): exact CLUT8 showcase checker; hashes + raw capture identical; 1500 work 11.211→7.989 ms, 1800 holds clean; runtime default stays 8888.
- 2026-12-15 — T7 `done` (negative): GE list 17,806 words / 931 draws / 19 words per instance; replay build 8.18 vs GE 13.0 ms; chunk 64→512 worse (+0.87 ms); no driver change.
- 2026-12-15 — T8 `done`: full default gate matrix, memory ledger, docs strict, install verify, commit/push.

### T1 — Pinned bulk 2D capacity above 8,192

**Current.** `RLPSP2D_MAX_SPRITES 8192` (`src/platforms/rlpsp_2d.c:29-33`) sizes two static slots
(`2 × 16,384 × 24 B = 768 KiB` BSS). One call above 8,192 falls to the chunked batcher (the
9,000–9,500 path); pinned at 8,192 holds 60 fps at 11.433 ms work while the fallback at 9,500 is
~16.0 ms.

**Work.** Make the capacity a build override (`RLPSP2D_MAX_SPRITES`) rather than editing constants
per arm if practical; test 12,288 and 16,384 (BSS deltas relative to 768 KiB: +384 KiB /
+768 KiB). Measure MODE=6 `COUNT=9000/10000/11000/12000` at VSYNC=1, `PIN2D` counters, and capture
parity against the old-capacity fallback at the same count (build old control PRX first). Check
free heap/load on Lane A 32 MB (`PSP_LARGE_MEMORY=0`, log partition/free memory) and Lane B.
Adopted default must keep `PSP_2D` entries with `count <= 8192` unchanged and only raise the cap
if the memory fits both profiles; otherwise make the higher cap opt-in and record the numbers.

### T2 — Cheaper per-sprite vertex emission

**Current.** `RLPspVertex` is 24 B (uv 2f, colour 8888, xyz 3f) and `rlpspDrawTextureQuadsEx`
fills two vertices per sprite in C. Candidate levers: (a) 16-byte `GU_TRANSFORM_2D` through-mode
vertex (uv 16-bit + colour + screen xy) — must first prove one-quad pixel parity and confirm
TexScale/UV semantics on hardware; (b) a tighter 24-byte fill loop (pointer increments, wide
stores, hoisted constants) with the same layout. One candidate at a time; reject any change that
moves a pixel even if faster. Threshold: ≥0.5 ms less work at 7,000 or 9,000 sprites, or a higher
60 fps ceiling, with MODE=1/MODE=6 parity outside HUD. Files: `src/platforms/rlpsp_2d.c`,
`src/platforms/rlpsp_batch.h`, `psp-tests/qb_probe` (one-quad probe), driver if through-mode
needs format support.

### T3 — MODE=1 call-floor audit and bulk recommendation

**Current.** Per-sprite `DrawTexturePro` reaches ~8,150 @60 fps; MODE=6 bulk reaches ~9,500. The
seam-only `MODE=5` arm (direct `rl*` calls without raylib's per-sprite body) isolates what is left
in the raylib call. Run MODE=1 and MODE=5 at 7,000 sprites, 200f, VSYNC=0 on the same build and
record the difference. Sample both arms with the Studio sampler (`hotpaths` top 12) to confirm
where the per-sprite CPU sits (`DrawTexturePro`, `rlpspDrawQuad`, app loop) and record user
attribution/unknown counts; use the plain build for the timing rows. If the per-call residual is
≥0.5 ms at 7,000 and a library-side fast-path
change is possible without changing the public API, try at most one candidate (e.g., further guard
hoisting in `DrawTexturePro`/`rlpspDrawQuad`) with capture parity. If the residual is the API call
itself, record it and update the recipe: >8,000 sprites use `rlpspDrawTextureQuadsEx`. No change
to the per-sprite semantics. Files: `src/rtextures.c`, `src/platforms/rlpsp_batch.h`,
`psp-tests/samples/psp/psp_2d_bunnymark/main.c`, `docs/psp/recipes/benchmarking.md`.

### T4 — App-side trig replacement

**Current.** `psp_showcase` instanced loop calls `sinf`/`cosf` four times per cube (wave, scale,
rotation sin/cos) — ~6,000 calls at 1500 cubes/frame — and the app link uses libm. Existing
`rlpsp_sincosf` (`src/rlpsp_math.h:72-108`, `PSP_VFPU_SINCOS=1`) uses VFPU `vrot.p` with
`rlpsp_vfpu_init()` context; a precomputed table is the scalar alternative. Test in the showcase
`PSP_INSTANCED` loop only; verify the four instanced FBHASH sets and merged 400 stay
byte-identical (trig precision can move edge pixels — if any hash moves, drop or record). Sample
the baseline and candidate with the Studio sampler (`hotpaths --symbols psp_showcase=…`): record
the libm trig share (`__ieee754_rem_pio2f`, `__kernel_sinf/cosf`, `sinf`/`cosf`) before and the
replacement share after, plus user attribution/unknown counts. Measure work at 1500 and the 60 fps
sweep on the plain build; adopt only if exact and ≥0.5 ms work or ≥5 % ceiling. Files:
`psp-tests/samples/psp/psp_showcase/main.c` (and `src/rlpsp_math.h` only if a helper fix is
needed).

### T5 — Exact circumsphere culling radius

**Current.** `sphereInFrustum(..., 0.9f*s)` at `psp_showcase/main.c:328`; the cube is inside
radius `(sqrt(3)/2)*s = 0.8660254*s`. T5 in Sprint 128 tested an oriented-box test and it was
slower; only this zero-cost constant change is in scope here. Verify all four instanced hashes and
merged 400 unchanged, sweep 1400–1600 at 1000f VSYNC=1, and adopt if work or clean ceiling improves
measurably (even a small exact gain, since no extra work is added); otherwise record.

### T6 — Exact CLUT8 3D showcase texture

**Current.** The showcase creates a 64×64 two-colour checker
(`GenImageChecked(64,64,8,8,(236,242,255),(176,192,226))`) and uploads 8888. `PSP_LoadTextureCooked`
and `tools/psp-texcook.py` now support exact RGBA palettes. Add a build arm (e.g.
`CLUT_TEX=1`) that loads a cooked `showcase_checker.psptck` (generate the PNG + cook offline,
stage on `$HOSTFS`) instead of `LoadTextureFromImage`, keeping the non-CLUT default unchanged.
Compare 8888 vs CLUT captures (diff 0) and all four instanced hashes; measure work/GE wait at
1500 and the ceiling sweep; adopt only if exact and ≥0.5 ms work or higher ceiling. The runtime
default texture format stays 8888 unless the user explicitly chooses otherwise.

### T7 — GE command/state compaction for `pspguDrawBakedBatch`

**Current.** `pspguDrawBakedBatch` (`tools/pspgu/gl_draw.c:1599-1636`) emits per instance one
`sceGuSetMatrix(GU_MODEL)` (aligned pointer path) and one `sceGuDrawArray`; queue mode removes the
per-draw syscall. Instrument per-instance command bytes and the 1500-cube build/GE split (the
existing `PSPGU_REPLAY`/phase/counter instrumentation), then test bounded candidates: compacting
the per-instance command sequence, ensuring the aligned matrix path is taken for every chunk, and
reducing redundant per-chunk state. Use Studio’s GE list capture (`PSPGE1`, `geCap`-style
`sceGuStart`/`sceGuFinish` wrap in a measurement copy, `trace-analyzer gelists`/`timeline`) to
count words/draw commands per frame, plus the kernel sampler/hotpaths and the existing
`PSPGU_REPLAY`/`PHASE_PROBE` split for CPU build vs GE time; keep the plain build for timing.
Do not change vertex contract, hashes, or output order. Adopt only with all hashes unchanged and
≥0.5 ms work or ≥5 % ceiling; otherwise record the negative (e.g. if command bytes are already
tiny relative to GE fill). Files: `tools/pspgu/gl_draw.c`,
`src/platforms/rlpsp_mesh.c` (`rlpspDrawBakedBatch` chunk composition), `psp-tests/samples/psp/psp_showcase`.

### T8 — Close

Restore defaults, clean rebuild `libraylib.a` + driver, bump `PSPGU_BUILD` if the driver changed,
stage headers, `--verify-install`, run the full §7b matrix plus the new arm captures, record the
memory ledger (BSS/heap on PSP-1000 and Street), update `environment.md`, `recipes/benchmarking.md`
if thresholds/defaults change, [memory-map](../memory-map.md) §8 and the Phase 10 table; strict
docs; commit and push.

## 5. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| 2D bunnymark 60 fps ceiling | improve over 9,500 (MODE=6) / 8,150 (MODE=1) only via parity-safe means | 9,500 / 8,150 | `[measured: device]` |
| 3D instanced 60 fps ceiling | improve over ~1500 clean cubes only with exact hashes | ~1500 clean | `[measured: device]` |
| pinned slot BSS | report delta; must boot on PSP-1000 32 MB | 768 KiB current | `[measured: device]` |
| per-experiment adoption bar | ≥0.5 ms work or ≥5 % ceiling; hashes/captures exact | — | `[practice]` |

## 5b. Profiler plan (PSP Performance Studio)

The Studio profiler is the attribution instrument for this sprint. Follow the **two-build rule**:
plain builds are the only source of timing claims; `INSTRUMENT=1`/sampler/GE-capture builds are
for structure and attribution and are never quoted as timing.

**Instrument mapping.**

| Need | Instrument | Used by |
|---|---|---|
| CPU hotpaths and library/user split | Kernel sampler `target/psp/sampler/sampler.prx` at 1 kHz + app self-report `host0:/sampler/app.txt` (`name=`, `base=`, `size=`) + `psp-studio-cli capture --samples` + `trace-analyzer hotpaths --symbols <module>=<elf> --top 12` | T3, T4, T7, useful for T2 |
| Exact GU submission counts | `target/psp/sdk/pspstudio_instr.mk` (`INSTRUMENT=1`, `libpspstudio_instr.a`, wraps `sceGuDrawArray`/`sceGuDrawArrayN`/`sceGuTexImage`), `pspstudio_instr_take`/`totals` | T1, T2, T6, T7 |
| GE list contents/word counts | `PSPGE1` capture (`geCap` style wrap of `sceGuStart`/`sceGuFinish`, largest list/frame, as in Studio `target/psp/bench/raylib/gecap.c`) + `trace-analyzer gelists` / `timeline` | T7 (and list sanity for T1/T2) |
| Frame/zone split | `psp-tests/profile/psp_profile.{c,h}` (`PSP_PROFILE=1` zones; compile-out at 0) or existing `PHASE_PROBE`/`PSPGU_REPLAY` | T3, T4, T7 |
| Memory/VRAM | Driver VRAM/residency logs, `sceKernelTotalFreeMemSize`/`MaxFreeMemSize`, PRX BSS/segment size (`psp-size`/`psp-readelf`); `trace-analyzer memory` where a memmap/heap report exists | T1 (32 MB check) |

**App self-report.** The kernel sampler needs the app's text base/size: add a guarded
`reportSelf()` (as in `/home/psp/psp-performance-studio/target/psp/bench/raylib-3d/main.c`) to the
sample/probe copy used for sampling; it finds the module by its unquoted name and writes
`host0:/sampler/app.txt`. Keep it out of default probe behaviour (`#ifdef PSP_PROFILE_SELF`).
Keep the sampler’s unknown-sample count in the evidence; if a module entry is missing, record it
instead of guessing a base.

**Sample run (Lane B; app first, sampler second — do not use `sampler-run.sh` alone because it
resets the console and only starts the sampler):**

```sh
export PSP_LANE_OWNER=studio-1
ROOT=/home/psp/psp-lanes/street
STUDIO=/home/psp/psp-performance-studio
mkdir -p "$ROOT/sampler"
printf 'rate_hz=1000\nduration_ms=5000\n' > "$ROOT/sampler/request.txt"
cp "$STUDIO/target/psp/sampler/sampler.prx" "$ROOT/"
cp psp-tests/samples/psp/psp_showcase/psp_showcase.prx "$ROOT/app.prx"
# With the lane lock held: reset, sleep 7, then launch app; 2 s later launch sampler.
timeout 20 pspsh -p 10000 -e reset >/dev/null 2>&1; sleep 7
( printf "./app.prx\n"; sleep 2; printf "./sampler.prx\n"; sleep 9 ) | timeout 90 pspsh -p 10000
"$STUDIO/build/host-release/tools/cli/psp-studio-cli" capture \
    --samples "$ROOT/sampler/samples.bin" --output /tmp/p10s54_cpu.psptrace
"$STUDIO/build/host-release/tools/trace-analyzer/trace-analyzer" hotpaths \
    /tmp/p10s54_cpu.psptrace --symbols psp_showcase=psp-tests/samples/psp/psp_showcase/psp_showcase.elf --top 12
```

Use the module name matching the self-report (`psp_showcase`, `psp_2d_bunnymark`,
`psp_2d_showcase`). For structure builds, include `pspstudio_instr.mk` in a profiling copy after
the sample's `CFLAGS`/`LIBS` and before `build.mak`:

```make
INSTRUMENT ?= 0
include /home/psp/psp-performance-studio/target/psp/sdk/pspstudio_instr.mk
```

Disable the local `WRAP_COUNTERS`/`--wrap=sceGuDrawArray` path in that copy so two
`__wrap_sceGuDrawArray` definitions do not collide; build the SDK archive first with the lane’s
`$PSPDEV` (`make -C "$STUDIO/target/psp/sdk"`). For GE lists use the Studio `geCap` pattern in a
measurement copy and publish `lists.bin`/frame markers for
`psp-studio-cli capture --frame-times ... --ge-lists lists.bin --output run.psptrace`, then
`trace-analyzer gelists lists.bin` and `timeline run.psptrace`.

**What this cannot show:** cache hit rates, GE vertex-fetch bytes, ME internal time, or driver
residency internals; those use work time, memory counters and driver logs, and are not inferred
from the profiler. A trace never replaces the pixel/checksum gates.

## 6. Measurements

Record lane, driver build/content hash, library `BUILD … opt=-O3`, arm flags, frame count, and
`VSYNC` for every row. Control → change → control in one session. For 2D: MODE=1/5/6 at 7,000 and
9,000–12,000; captures after `DONE`; compare outside HUD panel (`x 4..240, y 4..20` for
bunnymark's HUD; `x 8..252, y 8..64` for 2D showcase). For 3D: `psp_showcase` instanced at
400/700/800/1500 hashes and 1400–1600 timing sweep; scene checksum hashes are deterministic only
with `CHECKSUM=1 VSYNC=0 FRAMES=241`.

## 7. Exit criteria

- [x] each of T1–T7 is `done` with an adopted change + full gates, or a recorded negative
- [x] T3/T4/T7 carry Studio profiler evidence: hotpaths top list with sample/unknown counts
      before (and after where applicable); T7 also has GE-list word/draw counts; timing claims
      remain from plain builds only
- [x] all shipped defaults still pass the full §7b matrix
- [x] any static RAM change measured on PSP-1000 32 MB and Street
- [x] `tools/pspgu-build.sh --verify-install` clean; docs strict; memory-map/phase table updated
- [x] Lane A/B unlocked

### 7b. Verification

Run the Sprint 128 §7b matrix on the final shipped default (driver `b59` or successor):

```sh
# gates (Lane B, default native queue build)
basic_shapes  -> 284, diff 0 vs gl_bs.raw
batch_check   -> 613, diff 0 vs t4_gl_bc.raw
colour_gate   -> UNLIT/LIT/HUD/TEXTURED/COLOURGATE PASS
scene_3d      -> 9 arms: both/flat/tex/LIGHT=ge/FOG=linear/TEXENV replace/decal/add,
                 TEX5650=1 on SCENE=both; all identical to fin_scene_*.raw
rtt_probe     -> direct/rtt/readback/depth/churn/size identical to queue3_rtt_*.raw;
                 readback diff=1088, churn created=12 delta=0
texture_pattern -> identical to gd_pattern.raw
cooked_probe  -> c4228525 / 54523, capture identical to gd_cooked_native2.raw
psp_showcase  -> merged 400 86b1e3c2/c4b13eb4/670d502c;
                 instanced 400 c548ce27/2e7b0b17/ba894810,
                 700 2d3f1de2/4e498809/e46549f6,
                 800 d4aab169/baf36316/7c095832,
                 1500 f8ce38c7/dbe347bf/c56011ff
psp_2d_bunnymark -> MODE=1/MODE=6 capture diff only HUD (0 outside HUD);
                    MODE=6 PIN2D draws=200 mismatches=0 fallbacks=0
native ELFs   -> zero undefined gl* symbols
```

For any new CLUT/through-mode/capacity arm, capture both arms at the same frame and compare raw
bytes; for 3D hashes use `CHECKSUM=1 VSYNC=0 FRAMES=241` with clean rebuilds between ROWS values.
Lane A memory check: boot the largest-BSS sample with `PSP_LARGE_MEMORY=0`, log partition free /
module load, and run one full bunnymark frame loop before adopting a RAM increase.

Profiler evidence for the close: hotpaths top lists and sample/unknown counts for T3 and T4
(baseline vs candidate), T7 (CPU + GE list counts/timeline), and GU counters/GE list capture for
any changed arm; do not quote timing from an instrumented or sampled run.

## 8. Result

Sprint closed 2026-12-15. Shipped defaults unchanged except the pinned bulk 2D capacity: driver **b59** (content hash `c2485ef9…`, `PSPGU_QUEUE=1`, `PSPGU_VFPU=1`), library native `-O3`, 2D runtime format 8888, `PSP_INSTANCED` opt-in (default merged path). All §7b gates pass byte-for-byte.

- **T1 — pinned 2D capacity (adopted).** `RLPSP2D_MAX_SPRITES` is a Make override; default raised 8,192 → **12,288** (slots BSS 768 → 1,152 KiB, +393,216 B). 9,000–12,000 MODE=6 captures vs the old 8,192 fallback are **0 diff** (0 outside HUD); `PIN2D 200/0/0`; work at 9k/10k/12k 15.512→10.394 / 16.214→10.989 / 35.415→12.710 ms; 10,000 avg **17.012**, p95 16.745 (was 25.089), lifting the 60 fps edge past the old 9,500. **16,384** opt-in (+786,432 B) also boots and runs a 12,000-sprite loop on PSP-1000 32 MB: resident partition free **782,336** / max 524,288 B on both Lane A and Street; ELF BSS 2,676,408 B (12,288) / 3,069,624 B (16,384).
- **T2 — cheaper 24-byte fill loop (negative, dropped).** Pointer/32-bit-tint fill loop: 7,000 **7.727→7.698 ms**, 9,000 **9.804→9.738 ms** (−0.03/−0.07 ms, below the 0.5 ms bar); source reverted. The 16-byte through-mode candidate stays rejected by 079 T4 (0.942→0.972 ms one quad; 8.583→9.531 ms at 1,600 sprites) and 085 T2b.
- **T3 — MODE=1 call-floor audit (negative, no library change).** MODE=5 was corrected to call the current `rlpspDrawQuad` seam (the old rlBegin path read 19.788 ms). At 7,000, 200f, VSYNC=0: MODE=1 work **13.676** vs MODE=5 **11.114 ms** — residual **2.562 ms** (0.366 µs/sprite). Capture diff is 145 px in HUD mode text only, **0 outside HUD**. Studio hotpaths (plain build, 0 unknown): MODE=1 samples 4518 / user 3648 / kernel 870 — `DrawTexturePro` 40.1%, main 31.1%, memcpy 25.1%; MODE=5 user 3690 — main 59.8%, memcpy 36.2%. The residual is the public API/ABI call body itself; no library-side change was worth taking. Recipe now states: **above 8,000 sprites use `rlpspDrawTextureQuadsEx`**.
- **T4 — app-side VFPU trig (dropped on pixel parity).** VFPU `vrot.p` sincos cut 1500-cube work **12.489→5.109 ms** (400f VSYNC=1) and removed all libm trig from user samples (37.3% → 0%), but moved hashes: inst 400 frames 60/240 `f2709a64/7c5505cb` (vs `c548ce27/ba894810`), inst 700 frame 120 `f247212a` (vs `4e498809`), inst 800 frame 240 `4577189e` (vs `7c095832`); merged 400 and inst 1500 matched. Rework reverted; the execution path is retained as an opt-in `TRIG_VFPU=1` build flag (default 0 restores libm and the reference hashes) calling the public library helper `PSP_SinCos()`; the library build switch `PSP_VFPU_SINCOS` (default 1) chooses VFPU vs scalar libm inside the helper (`PSP_VFPU_SINCOS=0` with `TRIG_VFPU=1` measured byte-identical to baseline); sampler before/after counts (5979/4280/1699 vs 4862/2430/2432) recorded.
- **T5 — exact circumsphere radius (adopted).** `0.8660254f*s` keeps every hash; 1000f VSYNC=1 work base→exact: 1400 9.854→9.845, 1500 11.233→11.213, 1540 11.567→11.556, 1560 11.620→11.608, 1600 11.820→11.804 ms. Small consistent exact gain, no ceiling change.
- **T6 — exact CLUT8 showcase checker (positive, opt-in).** `gen_checker.py` cooks the 64×64 checker to a 5,120 B PSPTCK1 T8 texture; all five hash sets and the 1500 capture are identical to 8888. 1500 1000f VSYNC=1: 8888 work **11.211** / avg 16.798 vs CLUT **7.989** / **16.698 ms**; 1600/1700/1800 avg 16.697/16.697/16.696 with work 8.486/8.906/11.293 — **1800 holds clean** against the 1500 baseline. Runtime default stays 8888; `CLUT_TEX=1` is the measured offline-asset arm.
- **T7 — GE command/state compaction (negative).** GE list at 1500: steady **17,806 words (71,224 B)**, **931 draws**, **928 instance matrices**, **19 words (76 B)/instance** (13 matrix + 1 vtype + 4 base-address + 1 draw); aligned `sceGuSetMatrix` path taken every chunk. `PSPGU_REPLAY` serial split: CPU build **8.18 ms** vs GE **12.87–13.33 ms** (VSYNC=0). Studio sampler 1500: 5827 / user 4188 / kernel 1639 / unknown 2; main 17.2%, `rlpspDrawBakedBatch` 16.7%, libm trig ~36%, `sceGuSetMatrix` 10.3%, `sceGuDrawArray` 4.7%. Chunk 64→512 candidate worsened work 12.478→13.350 ms and was reverted; per-instance command compaction was dropped as bounded headroom (5 of 19 words are redundant fixed state, GE is vertex/fill-bound).

### Post-close follow-up — opt-in `TRIG_VFPU=1` measurements (2026-12-15)

`TRIG_VFPU=1` now calls the public library `PSP_SinCos()` (library build switch
`PSP_VFPU_SINCOS=1` default, `0` scalar libm; verified byte-identical to baseline with 0).
The opt-in changes frame hashes and is not part of the default gates.

**3D `psp_showcase` instanced, 20×N, VSYNC=1:**

| arm | cubes | frames | avg | fps | work |
|---|---:|---:|---:|---:|---:|
| default 8888 + libm | 1500 | 1000 | 16.797 ms | 59.5 | 11.213 ms |
| default 8888 + libm | 1600 | 1000 | 17.231 ms | 58.0 | 11.804 ms |
| 8888 + TRIG_VFPU=1 | 1500 | 300 | 16.730 ms | 59.8 | 5.619 ms |
| 8888 + TRIG_VFPU=1 | 1600 | 300 | 16.727 ms | 59.8 | 6.228 ms |
| 8888 + TRIG_VFPU=1 | 1700 | 300 / 1000 | 16.731 / 16.831 ms | 59.8 / 59.4 | 8.298 / 7.031 ms |
| 8888 + TRIG_VFPU=1 | 1800 | 1000 | 17.014 ms | 58.8 | 7.527 ms |
| 8888 + TRIG_VFPU=1 | 1900 | 300 | 17.728 ms | 56.4 | 9.822 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 1500 | 300 | 16.726 ms | 59.8 | 5.184 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 1800 | 300 | 16.727 ms | 59.8 | 5.921 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 1900 | 1000 | 16.696 ms | 59.9 | 5.420 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 1920 / 1940 | 300 | 16.725 / 16.729 ms | 59.8 | 6.194 / 6.243 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 2000 | 300 | 17.337 ms | 57.7 | 9.840 ms |
| CLUT_TEX=1 + TRIG_VFPU=1 | 2200 / 2600 / 3000 | 300 | 18.454 / 20.289 / 20.898 ms | 54.2 / 49.3 / 47.9 | 10.910 / 11.012 / 12.533 ms |

8888+TRIG_VFPU work at 1500 fell 11.213 → **5.619 ms**; its 60 fps edge moves from ~1500
to ~1700 (1700 59.4 fps over 1000f; 1800 58.8 fps). CLUT+TRIG_VFPU holds **1900** clean
(1000f 16.696 ms / 59.9 fps / work 5.420 ms); 1940 holds over 300f, 2000 drops (57.7 fps).

**2D `psp_2d_showcase`, 600f VSYNC=1:**

| arm | avg | fps | work |
|---|---:|---:|---:|
| 8888 + libm | 20.905 ms | 47.8 | 9.674 ms |
| 8888 + TRIG_VFPU=1 | 19.402 ms | 51.5 | 3.217 ms |
| CLUT + libm | 16.704 ms | 59.9 | 10.073 ms |
| CLUT + TRIG_VFPU=1 | 16.706 ms | 59.9 | 3.767 ms |

**2D `psp_2d_bunnymark`, 7,000 sprites, 200f VSYNC=0:** MODE=1 work **13.403 ms** (avg
13.475), MODE=5 **10.990 ms** (avg 11.505), MODE=6 **7.734 ms** (avg 11.474, `PIN2D
200/0/0`). No trig in bunnymark; its ceilings are unchanged (~8,150 MODE=1, ~9,800–10,000
MODE=6).

- **T8 — close.** Full §7b matrix passed (all captures byte-identical; showcase hashes merged 400 `86b1e3c2/c4b13eb4/670d502c`, inst 400 `c548ce27/2e7b0b17/ba894810`, 700 `2d3f1de2/4e498809/e46549f6`, 800 `d4aab169/baf36316/7c095832`, 1500 `f8ce38c7/dbe347bf/c56011ff`; 2D MODE=1/MODE=6 diff 147 px HUD only, 0 outside; MODE=6 7.730 ms `PIN2D 200/0/0`); 11 native ELFs zero undefined `gl*`; `--verify-install` clean; headers staged; strict docs; Lane A/B unlocked.

## 9. Follow-ups

- Any negative result stays recorded with its number; do not re-open without a new mechanism.
- Carried from Sprint 128: runtime 2D texture default 8888, CLUT recommended as offline asset path,
  `PSP_BATCH_CAP=4096`, `PSP_INSTANCED_EXACT=0`.

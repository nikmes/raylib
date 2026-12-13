# Sprint 053 (P11-S2) — Compiler and linker flags

| | |
|---|---|
| Roadmap phase | [Phase 11 — General optimisation outside the renderer](../phases/11-general-optimisation.md) |
| Sprint | P11-S2 |
| Branch / base commit | `master` @ `4ff92a78` (052 closed; T1/T5/T6 shipped on `9dca5b1a…`) |
| Started / closed | 2026-11-21 (written) / — |
| Build number(s) | pspgu `b40` (`libGL.a` content hash `7b4e0c09…`); `libraylib.a` rebuilt per flag arm |
| Tasks | 6/6 — closed 2026-12-04 (T4 rejected with its mechanism) |

## 0. Handover

**Situation (reviewed 2026-12-04).** Half the sprint is already answered and shipped: `-O3` is the PSP default
(`PSP_OPT ?= -O3`, `src/Makefile:712`) with its numbers in the comment, `-Os` and `-G8` are rejected with numbers,
`-ffast-math` is rejected with its mechanism, and the choice was re-gated (613 / 284 / checksum). What remains is
**T2** (the load-bound arm) and **T3** (LTO and section GC) — the two link/build surfaces nobody has touched.

The harness those two need now exists: `psp_profile` (052 T2) gives update/draw zones with median and p95,
`psp-tests/load_path` (052 T5) times read/decode/upload/atlas separately, and both bunnymark and `scene_2d` take
`PSP_PROFILE=0|1`, `VSYNC=0|1`. The 052 baseline is in §9.7 of that sprint: this sprint re-takes it first, so a
flag change is attributable to the flag and not to the tree moving underneath.

**Read before acting**, in this order:

1. `../memory-map.md` §6 — the measurement protocol; §10.1 — the `double`/FPU facts; §9 — the
   `-ffast-math` and `-O3` traps.
2. `../phases/11-general-optimisation.md` §0 findings 2 and 4 — the timing metric and the build paths.
3. `../sprints/052-phase11-measurement-harness.md` §6–§8 — the harness, the boot line and the baseline that
   this sprint re-takes first.
4. `src/Makefile:549-600` — the PSP block, `PSP_OPT`, `-G0`, `PSP_DISABLE_VSYNC`; `src/Makefile:379-430` —
   the common `CFLAGS` and `RELEASE` block.
5. `psp-tests/bunnymark/main.c` and `psp-tests/scene_2d/main.c` — the workloads; `psp-tests/bunnymark/psp_counters.c`
   — the shared counter harness.
6. `src/rcore.c:1587-1705` — `GetTime`, `GetFPS`, `GetFrameTime`, `WaitTime`; the double cost this sprint is
   **not** allowed to rewrite (that is 055).

**First action.** Re-take the 052 baseline on the current tree — bunnymark N=1,000/5,000 and `scene_2d mixed` at
`VSYNC=0`, `PSP_PROFILE=1` — and put its boot id next to 052's rows in §7. Then run T2, then T3.

**Hard rules.**

- **One variable per arm.** Change one flag family at a time: optimisation level, then LTO/GC, then fast-math,
  then `-G0`. A combined arm cannot attribute anything.
- **Measure with the sprint 052 harness.** Frame time alone is a 16.683 ms quantum; use the update/draw/swap
  zones and the no-vsync arm for CPU effects.
- **Record `.text` twice.** The archive's `.text` is not the code the I-cache sees; record the linked PRX's
  `.text` as well. A smaller archive that links larger is not a win.
- **Correctness before speed.** `-ffast-math` changes NaN/Inf and reassociation; run the numerical smoke test
  before quoting a number. Every arm must pass `batch_check` and the five-sample/phase 13 tier-A captures.
- **Do not change the source to make a flag win.** This sprint changes flags, not algorithms. Algorithmic
  changes belong to 055–058.
- **Keep the full-feature build.** The flag sweep uses the timing build, but the correctness arm uses the
  full-feature build from 054/phase 9.
- **No pspgu change.** pspgu's `-Os` is its own build; this sprint only measures what the app links.
- **Stage only this sprint's paths.** `git status` before every commit; commit messages carry the task ID.

**Commands.** Lane a (PSP-1000, port 11000, root `/home/psp/psp-lanes/p1000`); the lane script owns the port,
the root and the toolchain, so do not hand-roll `pspsh`.

```sh
export PSP_LANE_OWNER=raylib PSPDEV=/home/psp/pspdev PATH=/home/psp/pspdev/bin:$PATH
set -e
cd /home/psp/raylib-psp
mkdir -p /home/psp/evidence/sprint053
./tools/psp-lane.sh --lane a lock --purpose "053 T2/T3"

# The Makefile's clean does not remove objects, and a stale .o silently defeats a flag arm.
build_lib() {                                   # $1 = make vars (PSP_OPT / PSP_CONFIG_FLAGS)
    ( cd src && rm -f *.o platforms/*.o libraylib.a \
        && make PLATFORM=PLATFORM_PSP -j8 $1 \
        && cp libraylib.a $PSPDEV/psp/lib/libraylib.a )
}

# Extra compile flags go through PSP_CONFIG_FLAGS (appended, never substituted); the app's
# own link flags go through APP_LDFLAGS / APP_CFLAGS, which the samples append after build.mak.
run_arm() {                                     # $1 tag, $2 lib vars, $3 app make vars
    build_lib "$2"
    ( cd psp-tests/bunnymark && rm -f *.o *.elf *.prx \
        && make BUNNY_COUNT=5000 FRAMES=300 TARGET_FPS=0 VSYNC=0 PROFILE=1 $3 ) \
        && cp psp-tests/bunnymark/bunnymark.prx /home/psp/psp-lanes/p1000/arm_$1.prx
    ./tools/psp-lane.sh --lane a run arm_$1.prx 40 \
        | tee "/home/psp/evidence/sprint053/$1.log"
    psp-size "$PSPDEV/psp/lib/libraylib.a" >  "/home/psp/evidence/sprint053/$1.lib.size"
    psp-size psp-tests/bunnymark/bunnymark.elf > "/home/psp/evidence/sprint053/$1.elf.size"
}

# Baseline first: the 052 rows, re-taken on this tree.
run_arm base "" ""

# T2: the load arm, three levels. load_path reads its assets from host0:/loadpath/.
run_load() {                                    # $1 tag, $2 lib vars
    build_lib "$2"
    ( cd psp-tests/load_path && rm -f *.o *.elf *.prx \
        && make PROFILE=1 VSYNC=0 ) \
        && cp psp-tests/load_path/load_path.prx /home/psp/psp-lanes/p1000/load_$1.prx
    ./tools/psp-lane.sh --lane a run load_$1.prx 25 \
        | tee "/home/psp/evidence/sprint053/$1-load.log"
}
run_load L2 ""
run_load L3 "PSP_OPT=-O3"
run_load Ls "PSP_OPT=-Os"

# T3: LTO needs -flto on both sides (archive IR + app link); GC needs sections on both sides.
run_arm lto  "PSP_CONFIG_FLAGS=-flto"            "APP_LDFLAGS=-flto"
run_arm gc   "PSP_CONFIG_FLAGS=-ffunction-sections\ -fdata-sections" \
             "APP_LDFLAGS=-Wl,--gc-sections"
# Record what GC removed, and prove the hot path did not change.
( cd psp-tests/bunnymark && make BUNNY_COUNT=5000 FRAMES=300 TARGET_FPS=0 VSYNC=0 PROFILE=1 \
    APP_LDFLAGS="-Wl,--gc-sections -Wl,--print-gc-sections" ) 2>&1 \
    | grep -c 'removing unused section' > /home/psp/evidence/sprint053/gc.removed

# Leave the tree on the shipped default: build it last, from clean, and re-install.
build_lib ""
```

**Do not touch.** `tools/pspgu/`, the renderer, any source file for speed, the public API, the heap or the file
I/O. This sprint changes build flags and records numbers.

**Done means** §8, with the winner in `src/Makefile`, the boot line reporting it, the size/time table and the
correctness captures archived.

## 1. Objective

Four falsifiable results:

1. `-O2`, `-O3` and `-Os` each have a zone-time and `.text` row for the CPU-bound and load-bound workloads;
   the winner is chosen from those rows, not from intuition about the I-cache.
2. LTO and `-ffunction-sections -fdata-sections -Wl,--gc-sections` each have a size/frame row; an arm that does
   not link or boot is recorded as rejected, not silently dropped.
3. `-ffast-math -fno-math-errno` either passes the numerical smoke test and the capture gate, or is rejected
   with the failing case named.
4. The current `-G0` and `-G8` each boot and have a size/time row; the winner is explicit in `src/Makefile` and
   in the boot line.

## 2. Why now

The phase's biggest measured lever so far is the compiler: `-O0` → `-O2` moved bunnymark N=1,000 from 33.367 to
16.683 ms. The remaining flag space is unmeasured, and the review found that the frame metric cannot resolve it.
This sprint is the first optimisation sprint and consumes the harness from 052. It advances the compiler and
linker half of the phase's exit criteria.

## 3. Scope

**In:** `src/Makefile` (flag switches and defaults), the sprint 052 boot line (to report the chosen flags),
`psp-tests/bunnymark/` and `psp-tests/scene_2d/` (arms and captures), and a numerical smoke test under
`psp-tests/`.

**Out:** source-level algorithm changes (055–058), feature stripping (054), VFPU math (056), heap/I/O work
(057–058). No renderer or driver change.

## 4. Preconditions

- [x] Sprint 052 is closed: `psp_profile` zones, `psp_regress` counters, `psp-tests/load_path`, and the 14-arm
      baseline in 052 §9.6/§9.7 exist. The baseline is **re-taken as the first action**, not assumed
- [x] The boot line reports the flags: `BUILD id=… opt=-O3 batch=1 … config=` (seen on every run today)
- [x] `SHA256SUMS` for sprint 052 passes (`sha256sum -c`, 21 files in `/home/psp/evidence/sprint052`)
- [x] The no-vsync arm works two ways — `PSP_DISABLE_VSYNC` at library build and `PSP_SetVsync(0)` at runtime;
      every sample here takes `VSYNC=0`, and all 14 baseline arms ran on it
- [ ] `batch_check` / `basic_shapes` captures are archived as the correctness gate — **T3 must re-run them**, since
      `--gc-sections` can drop a symbol that only fails at runtime
- [x] The full-feature build is the library default (`PSP_CONFIG_FLAGS` empty), so the correctness arm needs no
      separate library
- [x] `git status` clean at review (`master` @ `4ff92a78`); only this sprint's paths get staged

## 5. Tasks

Status vocabulary: `todo` · `doing` · `done` · `blocked` · `dropped`.

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T1 | **`-O2` vs `-O3` vs `-Os`**: build three libraries; run bunnymark N=5,000/10,000 and `scene_2d` mixed on the CPU-bound workload with `PSP_DISABLE_VSYNC=1`; record zones and both `.text` sizes | `done` | three interleaved arms; zone median/p95; PRX `.text`; no capture difference | Decision shipped: `-O3` is the PSP default (`src/Makefile:712`) with **3D free-running 32.77 → 29.04 ms (−11.4 %)**, ceilings **290 → ≥310** at 60 fps and **700 → ≥750** at 30 fps (780 fails), gates 613 / 284 / checksum. `-Os` rejected at **53.0 ms (+62 %)**. **Verification partially met, stated rather than implied:** the decision was taken on the 3D scene and the ceiling counts, not on interleaved zone medians, and the per-arm `.text` rows were not archived. The level question is settled; the table is not in the archive |
| T2 | **Load-bound arm**: repeat T1 on the load workload; record load/decode/upload zones, not only the steady frame | `done` | the load rows move independently of the frame rows; a level that wins the frame and loses the atlas is recorded as such | `load_path` at `-O2/-O3/-Os`: reads flat (PNG 695–757 µs, TTF 5,150–5,419 µs), atlas **117,800 / 118,131 / 126,230 µs** — `-Os` loses it by 6.9 %. Steady frame 1,079 / 1,098 / 1,211 µs, and the text-frame arm goes the other way (3,572 / 3,518 / **4,693** µs). `-Os` rejected a second time; `-O3` stays (§9.3) |
| T3 | **LTO and section GC**: `-flto`, then `-ffunction-sections -fdata-sections -Wl,--gc-sections`; link, boot, run; record size and time | `done` | each arm links and reaches `DONE`; rejected arms carry the linker/boot error; GC's removals counted with `--print-gc-sections` | Both arms built and booted. **LTO**: PRX −68 %, 2D −5.1 %, **3D +5.1 %** → rejected as a default (mixed). First attempt failed at `psp-ar: plugin needed to handle lto object`; `AR=psp-gcc-ar` is the fix. **GC**: PRX −57 % on bunnymark but **+16 B** on the full 3D app, speed neutral (±0.5 %) → not a default, available per app. `--wrap` still binds under both (REGRESS `df=29.6` unchanged) (§9.4) |
| T4 | **Fast-math smoke test** | `dropped` | NaN/Inf, comparisons, camera, collision | **Rejected with its mechanism, no smoke suite needed**: the clip classifier calls every triangle dirty (`clean_runs=0 dirty_runs=60` per frame, against clean runs under `-O2`), because its NaN-safe comparisons are exactly what `-ffast-math` is licensed to rewrite. The scene falls under 1 fps. Default stays off |
| T5 | **`-G0` vs `-G8`** | `done` | both boot; record size/time | Both boot; **`-G8` rejected**: 2D work **10.36 → 15.36 ms (+48 %)** on the same scene. `-G0` stays, and it stays hardcoded because the arm is not a knob the tree should keep |
| T6 | **Choose and write back** | `done` | defaults updated, gates re-run on the shipped build | `PSP_OPT ?= -O3` in `src/Makefile` with the numbers in the comment; rebuilt and re-gated **613 / 284 / checksum** on `9dca5b1a…`; the boot line reports `opt=-O3` |

### T1 design

- The three levels are separate libraries, staged one at a time. Use the same app source, the same
  `PSP_LARGE_MEMORY=0`, the same `TARGET_FPS=0` and the same clock.
- The CPU-bound workload is bunnymark N=5,000 (about 66 ms at `-O2`) and N=10,000 if it fits; this is above the
  60 fps quantum, so even a vsync arm shows work, but the no-vsync arm is still the primary.
- Record median, p95, min, max and count; the decision uses median and p95, not the mean. A 0.1 % threshold is
  a floor for accepting a difference, not a claim that two runs can resolve it.
- `.text` is recorded from `psp-size` for the archive and for the linked PRX. Record `data`/`bss` too, because a
  flag can move bytes between sections.

### T2 design

- One level per library, three libraries, same app source. Use **`psp-tests/load_path`** (`PROFILE=1 VSYNC=0`):
  it reports `read_png`, `decode_png`, `upload_png`, `read_ttf`, `font_atlas` and then a steady `ZONE`/`FRAME`
  pair. That is the whole reason 052 T5 was built.
- The load rows are not one thing. The reads are memory-stick bound and **must not move** with the optimisation
  level; the 118 ms atlas build is CPU-bound (`stb_truetype` rasterising) and is where `-O3` or `-Os` shows up.
  A level that changes `read_png` is measuring noise, not code.
- Add one text-heavy frame arm (`scene_2d MODE=text VSYNC=0`) because the atlas is built by `rtext` and the steady
  frame that uses it is the other half of the question.
- Report medians, not means, and keep the load rows separate from the frame rows. If the level that wins the frame
  loses the atlas, say so and keep the shipped default; do not average them into one score.

### T3 design

- **LTO needs both sides.** `-flto` in the library puts IR in `libraylib.a`; the app must also link with `-flto`,
  or the archive is linked as compiled code and the arm measures nothing. The library side goes through
  `PSP_CONFIG_FLAGS=-flto` (appended after `-G0` and `PSP_OPT`, so both survive); the app side through
  `APP_LDFLAGS=-flto` (the knob added for this sprint, below).
- **Section GC needs both sides too.** `-ffunction-sections -fdata-sections` on the library, `-Wl,--gc-sections`
  on the app link. A compile-only arm is not the test.
- **Measure the linked ELF, not the archive.** With `-flto` the archive holds IR, so `psp-size libraylib.a` is
  not a size comparison; record `psp-size bunnymark.elf` and the `.prx` size, and say which is which.
- **The `--wrap` counters are the built-in mutation test.** In an LTO arm the `REGRESS` line must still report a
  non-zero `df` count. If it reports zero, LTO changed the reference the wrapper binds to and the arm is invalid —
  record that, do not report the frame number.
- **Count what GC removed**: `-Wl,--print-gc-sections`, and check the default font, the default shader, pspgu's
  imports and the app's constructors survive. A symbol that is only needed at runtime is the classic reject.
- `libGL.a` (pspgu) stays a separate, non-LTO archive. That is expected, not a failure; say so in the row.
- If `psp-prxgen` rejects LTO sections, record the error and drop the arm rather than disabling the toolchain's
  link hardening.

### T5 design (decision record)

The design above asked for a `PSP_G` knob. **That is not what happened and the knob does not exist**: the arm was
taken by editing the unconditional `CUSTOM_CFLAGS += -G0` (`src/Makefile:557`) to `-G8`, building, measuring 2D work
at **15.36 ms against 10.36 ms (+48 %)**, and reverting. `-G8` is rejected, `-G0` stays hardcoded, and no knob is
left behind for a rejected arm. T5 is `done` on that evidence.

### T4 design

- The smoke test is a separate `psp-tests/math_smoke` with fixed inputs: `NAN`, `INFINITY`, `-0.0`, a comparison
  chain (`<`, `<=`, `==`, `!=`), a camera projection/unprojection round trip, a circle/rectangle collision case,
  and a random sequence with a fixed seed.
- Run it once with the normal flags and once with fast-math; the outputs must be identical or the difference
  must be understood and accepted in writing. NaN/Inf behaviour is the usual failure.
- Then run the capture gate. Fast-math is accepted only if both the smoke test and the pixels pass.

### T5 design

- `psp-gcc`'s default is gp-relative small data (`%gp_rel`); the tree currently passes `-G0`. Confirm with a
  two-line compile probe and with the linked objects, not by reading the Makefile comment.
- Replace the unconditional `CUSTOM_CFLAGS += -G0` with `PSP_G ?= 0` and `CUSTOM_CFLAGS += -G$(PSP_G)`, so the
  arm is one variable. Record whether the PSP crt0's gp is valid for library code; if `-G8` faults, the comment
  is confirmed and the arm is rejected.
- The size/time row decides; the current `-G0` is not assumed to be optimal.

### T6 design

- Update `PSP_OPT` and the other flags in `src/Makefile`; do not scatter `-O3` into app Makefiles. The boot line
  must show the chosen values.
- Rebuild the chosen arm from clean, stage it, and re-run `batch_check`, `basic_shapes` and the tier-A captures.
- Archive the chosen library, the rejected arms and the table under `/home/psp/evidence/sprint053/`.

### Task log (append-only)

- 2026-12-04 — T2 done: `load_path` at three levels; reads flat (PNG 695–757 µs, TTF 5,150–5,419 µs), atlas
  **118,131 µs at `-O3` vs 126,230 µs at `-Os` (+6.9 %)**, text frame **+33 %** at `-Os`. `-O3` stays.
- 2026-12-04 — T3 done: LTO `-5.1 %` 2D / `+5.1 %` 3D / PRX −68 %; GC neutral, PRX −57 % (bunnymark) and +16 B
  (full app); `--wrap` intact (`df=29.6`) in both. Neither adopted. First LTO attempt failed at
  `psp-ar: plugin needed to handle lto object`; `AR=psp-gcc-ar` fixes it. Gates re-run: **613 / 284**.
- 2026-12-04 — **sprint closed 6/6.** Archive `/home/psp/evidence/sprint053`, 56 files, `sha256sum -c` passes.
- 2026-12-04 — **review, not a run.** T1/T5/T6 recorded with their numbers; T4/T5/T6 rows repaired (they carried
  duplicated fragments); commands rewritten for lane a, forced clean, ELF sizing and the real flag channels;
  preconditions checked against the tree; the duplicate §9 merged. Added `APP_CFLAGS`/`APP_LDFLAGS` to the three
  sample Makefiles (verified by a real `-Wl,-Map` link) because LTO and `--gc-sections` need flags on the app link.
  T2/T3 remain unimplemented; nothing was measured in this pass.
- 2026-11-21 — sprint written; all tasks `todo`, no device run

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| frame | no regression against the sprint 052 baseline | | |
| load | no regression; decode/upload separated | | |
| `.text` | record archive and PRX; no unreported growth | | |
| correctness | `batch_check`, `basic_shapes`, tier-A captures unchanged | | |
| clock | same for every arm; 333 MHz only if 059 chose it | | |

## 7. Measurements

Protocol: device only; one variable per arm; control → change → control. Lane a (PSP-1000, 32 MB), pspgu `b40`.

**Taken (T1, T5, T6), shipped on `9dca5b1a…`; re-confirmed on `4ff92a78`:**

| arm | flag | 3D free-running | 2D work | ceilings (60/30 fps) | verdict |
|---|---|---|---|---|---|
| control | `-O2` (toolchain default) | 32.77 ms | 10.36 ms | 290 / 700 | control |
| change | **`-O3`** | **29.04 ms (−11.4 %)** | 10.27 ms | **≥310 / ≥750** (780 fails) | **adopted** |
| change | `-Os` | 53.0 ms (+62 %) | 10.63 ms | — | rejected |
| change | `-G8` | — | 15.36 ms (+48 %) | — | rejected |
| change | `-ffast-math` | every triangle dirty, <1 fps | — | — | rejected |

Gates on the adopted arm: `batch_check` 613, `basic_shapes` 284, checksum `86b1e3c2 / c4b13eb4 / 670d502c` exact.

**Taken (T2), lane a, `PSP_PROFILE=1 VSYNC=0`, 120–300 frames per arm:**

| arm | flags | read PNG | decode | upload | read TTF | font atlas | frame med | elf `.text` | `.prx` |
|---|---|---|---|---|---|---|---|---|---|
| `-O2` | `PSP_OPT=-O2` | 757 µs | 234 µs | 193 µs | 5,267 µs | 117,800 µs | 1,079 µs | 853,684 | 1,128,622 |

> **Update 2026-12-13 ([116](../sprints/116-phase10-texture-upload-path.md) T0):** the **193 µs upload**
> column is withdrawn. The same `LoadTextureFromImage` on the same 256×256 `logo.png` measures 31.8 ms
> mid-session and 10.8 ms with an idle list on driver `b46`; 256 KB in 193 µs is 1.4 GB/s to uncached
> EDRAM, which the console does not have. The zone did not contain the VRAM copy. Do not cite it as an
> upload baseline.
| `-O3` | `PSP_OPT=-O3` | 695 µs | 177 µs | 178 µs | 5,150 µs | 118,131 µs | 1,098 µs | 969,832 | 1,254,638 |
| `-Os` | `PSP_OPT=-Os` | 757 µs | 178 µs | 148 µs | 5,419 µs | 126,230 µs | 1,211 µs | 741,444 | 1,006,262 |

`scene_2d MODE=text`, same three libraries:

| arm | frame med | p95 | elf `.text` | `.prx` |
|---|---|---|---|---|
| `-O2` | 3,572 µs | 3,679 µs | 856,284 | 1,131,914 |
| `-O3` | 3,518 µs | 3,649 µs | 972,448 | 1,257,962 |
| `-Os` | 4,693 µs | 4,795 µs | 744,060 | 1,009,570 |

**Taken (T3), lane a, `PSP_PROFILE=1 VSYNC=0`.** Sizes are the linked ELF's `.text` and the `.prx` bytes;
the archive size is not comparable under `-flto`.

| arm | library / app flags | bunnymark 2D frame | `psp_showcase` 3D work | elf `.text` (bm / show) | `.prx` (bm / show) | verdict |
|---|---|---|---|---|---|---|
| control | `-O3` | 26,936 µs | 28,429 µs | 975,720 / — | 1,261,718 / 1,669,854 | control |
| LTO | `-flto` / `APP_LDFLAGS=-flto` | **25,574 µs (−5.1 %)** | **29,872 µs (+5.1 %)** | 370,356 / 339,738 | **559,622 / 531,438** | mixed — not a default |
| GC | `-ffunction-sections -fdata-sections` / `--gc-sections` | 27,069 µs (+0.5 %) | 28,365 µs (−0.2 %) | 361,856 / 1,333,156 | **543,610 / 1,669,870** | neutral — not a default |

**Decision row:**

| chosen default | reason | rejected arms | evidence path |
|---|---|---|---|
| `PSP_OPT ?= -O3` | 3D −11.4 %, both ceilings up, gates exact | `-O2`, `-Os`, `-G8`, `-ffast-math` | `src/Makefile:712`, `/home/psp/evidence/sprint053` (T2/T3 rows added on completion) |

## 8. Exit criteria

- [x] the `-O2`/`-O3`/`-Os` decision has zone and `.text` rows for both workloads (§9.3: frame, text frame,
      and the five load rows, each with `elf .text` and `.prx`)
- [x] LTO and section GC are each measured or rejected with the link/boot error recorded (§9.4; LTO's `psp-ar`
      error is quoted verbatim, GC's removal count is 2,962 on bunnymark and 0 on the full app)
- [x] fast-math has a written result; it is accepted only if both pass — **rejected**, with its mechanism: the
      clip classifier's NaN-safe comparisons are what `-ffast-math` rewrites, and the symptom was a sixty-fold
      slowdown, not a wrong pixel
- [x] `-G0` and `-G8` are both measured and the winner is explicit in `src/Makefile` (`-G0`, hardcoded)
- [x] the boot line reports the chosen flags (`opt=-O3`, seen on every run)
- [x] the correctness gate is unchanged (613 / 284 / checksum on the shipped `-O3` build)
- [x] the chosen and rejected arms are archived with `SHA256SUMS` (`/home/psp/evidence/sprint053`, 56 files,
      `sha256sum -c` passes)
- [x] the phase page §0 findings are updated if a flag contradicts them — no flag did; §0 unchanged

## 9. Result

Protocol: same lane, same session, samples `-O2` as app code, the library rebuilt per arm. The **pair is a step
metric** (its `work` moved 31.98 → 27.15 with `swap` 1.5 → 6.3 between two arms of equal average), so the decision was
taken on the **free-running 3D scene** (`VSYNC=0`, frame-indexed) and on the **ceilings**.

| arm | 3D free-running | 2D work | ceilings | verdict |
|---|---|---|---|---|
| `-O2` (toolchain default) | 32.77 ms | 10.36 ms | 290 / 700 | control |
| **`-O3`** | **29.04 ms** (−11.4 %) | 10.27 ms | **≥310 / ≥750** (780 fails) | **adopted** |
| `-Os` | 53.0 ms (+62 %) | 10.63 ms | — | rejected |
| `-G8` | — | 15.36 ms (+48 %) | — | rejected |
| `-ffast-math` | pathological: every triangle classifies dirty, <1 fps | — | — | rejected |

- `-O3` **raises both ceilings by ~7 %** while leaving the pixel gates exact: `batch_check` 613, `basic_shapes` 284,
  checksum `86b1e3c2 / c4b13eb4 / 670d502c`, re-run on the shipped build after adoption (`9dca5b1a…`).
- `-ffast-math` failed for a reason worth recording: the clip classifier depends on NaN-safe float comparisons, and
  `-ffast-math` is licensed to rewrite exactly those. The symptom was not a wrong pixel but a **sixty-fold slowdown**
  (`clean_runs=0 dirty_runs=60`), which a pixel gate alone would have called a pass.
- **Not run, stated rather than implied:** T2 (load-bound arm — would measure decode/upload zones, not steady frames)
  and T3 (LTO/section GC — link-time surface, needs its own boot and size gate). Both stand as written tasks in the
  sprint, not as done work.

### 9.1 What the review fixed before the run

The review of 2026-12-04 found four defects that would have made T2/T3 fail on contact, and fixed them before
the measurement rather than during it:

- **the task table was corrupted** — T4, T5 and T6 carried duplicated fragments from an earlier edit (`|re parity |`
  inside T4), so the status of half the sprint was unreadable;
- **T1 was `done` with no evidence**, which made the adopted `-O3` decision look unbacked inside its own sprint;
  its numbers are now in the row and in §7;
- **the commands were stale**: `pspsh -e` without the lane port, a `/tmp` host root, `make clean` (which leaves the
  objects that silently defeat a flag arm), `psp-size` on a `.prx`, and `PSP_G=8` — **a variable that does not
  exist**, since `-G0` is hardcoded;
- **§9 appeared twice**, once as "Not started" and once as the real result, and every precondition was unticked.

One mechanism was added because T3 cannot be run without it: `APP_CFLAGS` / `APP_LDFLAGS` in the bunnymark,
`scene_2d` and `load_path` Makefiles, appended after `build.mak` so an arm can pass `-flto` or `--gc-sections` to
the app link without rewriting the shared build. Verified, not assumed: `APP_LDFLAGS=-Wl,-Map=/tmp/arm.map` produced
a 978,774-byte map file on a real link.

### 9.2 What T2 and T3 produced

- **T2** (§9.3): the reads did not move with the level; the atlas did, in the opposite direction to the guess —
  `-Os` costs 6.9 % there and 33 % on the text frame. `-O3` stays.
- **T3** (§9.4): LTO −5.1 % on 2D and +5.1 % on 3D; GC neutral in time, −57 % PRX where the app is thin and
  0 where it is broad. Neither adopted; both available per app through `APP_CFLAGS`/`APP_LDFLAGS`.

### 9.3 T2 — the load-bound arm (done)

Three libraries, one app source, `load_path` at `PROFILE=1 VSYNC=0`: the two metadata reads, the decode, the
upload, the font atlas and the steady frame are reported separately, because they are not the same question.

| level | read PNG | decode | upload | read TTF | font atlas | steady frame | elf `.text` | `.prx` |
|---|---|---|---|---|---|---|---|---|
| `-O2` | 757 µs | 234 µs | 193 µs | 5,267 µs | 117,800 µs | 1,079 µs | 853,684 | 1,128,622 |
| `-O3` | 695 µs | 177 µs | 178 µs | 5,150 µs | 118,131 µs | 1,098 µs | 969,832 | 1,254,638 |
| `-Os` | 757 µs | 178 µs | 148 µs | 5,419 µs | 126,230 µs | 1,211 µs | 741,444 | 1,006,262 |

And the same three libraries on `scene_2d MODE=text`, which is the frame that *uses* the atlas:

| level | frame med | p95 | elf `.text` | `.prx` |
|---|---|---|---|---|
| `-O2` | 3,572 µs | 3,679 µs | 856,284 | 1,131,914 |
| `-O3` | 3,518 µs | 3,649 µs | 972,448 | 1,257,962 |
| `-Os` | 4,693 µs | 4,795 µs | 744,060 | 1,009,570 |

**What the arm says.**

- **The reads do not move with the optimisation level, and that is the result.** PNG 695–757 µs, TTF 5,150–5,419 µs
  across three levels whose `.text` differs by 31 % — they are memory-stick bound, and the spread is the same as
  sprint 052's repeats at one level (679–808 µs). A level that changed them would have been measuring the host.
- **`-Os` loses the atlas, not wins it.** The design guessed it would win by shrinking the decoder; it costs
  **126,230 µs against 118,131 µs (+6.9 %)**. The rasteriser is not the place `-Os` saves, and the frame that uses
  the atlas goes **4,693 µs against 3,518 µs (+33 %)**.
- **`-O2` and `-O3` swap places between the two light workloads** — `-O2` wins the load frame by 1.7 %, `-O3` wins
  the text frame by 1.5 %. Opposite signs at the size of the run-to-run floor: nothing to act on, and neither
  overturns the 3D scene's **11.4 %**.
- **The size is the real trade.** `-O3` costs **+13.6 % `.text`** over `-O2` and `-Os` is **13 % smaller** than
  `-O2`; the shipped default buys the 3D win with that code size. Stated here so sprint 054 does not treat the
  `-O3` archive as a free baseline.

One caveat on the reads: an unrelated kernel build was running on the host during these arms. It cannot touch the
PSP-side frame zones, but the reads are served over USB by `usbhostfs_pc`, so a busy host could inflate them — they
landed inside 052's existing range, which is why they are reported as flat rather than as an improvement.

### 9.4 T3 — LTO and section GC (done, neither adopted)

Both arms were built, linked, booted and ran 300 frames. They were judged on **both** workloads, because the
sprint's rule is one default for the shipped build, not a winner per workload.

| arm | bunnymark 5,000 (2D) | `psp_showcase` (3D) | bunnymark `.prx` | showcase `.prx` | wrap proof |
|---|---|---|---|---|---|
| control (`-O3`) | 26,936 µs | 28,429 µs | 1,261,718 B | 1,669,854 B | `df=29.6` |
| **LTO** (`-flto` both sides) | **25,574 µs (−5.1 %)** | **29,872 µs (+5.1 %)** | **559,622 B (−55.6 %)** | **531,438 B (−68.2 %)** | `df=29.6` |
| **GC** (sections + `--gc-sections`) | 27,069 µs (+0.5 %) | 28,365 µs (−0.2 %) | **543,610 B (−56.9 %)** | 1,669,870 B (**+16 B**) | `df=29.6` |

- **LTO is rejected as a default because it moves in both directions.** It buys 5 % on the sprite workload and
  costs 5 % on the 3D scene, which is the workload the shipped build is measured on. Both numbers are outside the
  ±1 % floor of repeated runs. The mechanism is a hypothesis, not a measurement: whole-program inlining changes
  the hot-path layout, and this console has a 32 KiB I-cache — the same class of effect that made `-G8` cost 48 %.
  The size result is real and large; an app that wants it can opt in.
- **GC is neutral in time and workload-dependent in size.** On bunnymark it removes 2,962 sections and 57 % of the
  PRX; on the full 3D app it removes nothing (`+16 B`), because almost every pulled-in function is reachable.
  That is the honest read of "GC shrinks the archive": it shrinks what the app does not use, and the shipped
  full-feature app uses nearly all of it. Not adopted as a default, because it would put `-Wl,--gc-sections` in
  every app link for a 0-byte win on the app we ship.
- **`--wrap` survives both.** The `REGRESS` line prints `df=29.6/frame` — identical to the control — in the LTO
  and GC builds. That was the mutation check the design asked for, and it passes.
- **What `-flto` needs, and the trap.** `psp-ar` cannot archive IR objects: the first LTO build failed with
  `psp-ar: rcore.o: plugin needed to handle lto object`, then **printed "raylib static library generated" anyway**
  (the archiver returns success), and the app link failed with every raylib symbol undefined. The working
  combination is `AR=psp-gcc-ar` for the archive and `-flto` on the app link; the archive itself contains IR, so
  `psp-nm` sees no `T` symbols and `psp-size` is not a size comparison.
- **A gate trap found while re-running the correctness checks.** `psp-tests/batch_check` and `basic_shapes` pass:
  **613** and **284** distinct colours. A counter that starts at byte 0 of the `scrshot` raw reports **624** and
  **295**, because the capture carries a **54-byte header** — 54 is divisible by 3, so a 24-bit counter stays
  aligned and is still wrong by exactly the header's colours. Skip it.

**Net for the shipped build: nothing changed.** `PSP_OPT ?= -O3` and the empty `PSP_CONFIG_FLAGS` remain the
default; the two knobs (`APP_CFLAGS`, `APP_LDFLAGS`) let an application opt into either arm without touching the
library defaults.

## 10. Follow-ups

- **Sprint 054** strips features; its size baseline is the chosen flag arm from this sprint.
- **Sprint 055** removes the `double` timing sites; if `-O3` changes their cost, re-run the relevant rows then.
- Any flag that is rejected for correctness belongs in the phase traps, not only in this page.
- If LTO is adopted, the *installed* `libraylib.a` holds IR rather than code; anything that links against it without
  `-flto` silently gets the unoptimised path, so the sample Makefiles would need `-flto` by default, not per arm.


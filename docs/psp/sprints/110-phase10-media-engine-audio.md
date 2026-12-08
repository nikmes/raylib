# Sprint 110 (P10-S36) — Media Engine audio mixing

| | |
|---|---|
| Roadmap phase | [Phase 10 — 3D and advanced](../phases/10-3d-advanced/index.md) |
| Sprint | P10-S36 |
| Branch / base commit | `master` @ `ec073ae0`; driver pspgu `b43` (`09356e90…`) |
| Started / closed | 2026-12-06 (written) / 2026-12-08 (dropped — superseded) |
| Build number(s) | library `libraylib.a` rebuilt; EBOOTs rebuilt for the audio samples |
| Tasks | dropped 2026-12-08 — superseded by `../libmeaudio` (design §9, roadmap R08) |

## 0. Handover

> **Dropped 2026-12-08 — do not implement this here.** `../libmeaudio` (the Media Engine audio
> middleware) now owns this work: its design §9 states that both the fork's miniaudio PSP path and
> **this sprint (110, all tasks `todo`) are superseded by libmeaudio, which must not leave a second
> parallel mixer**. The integration is libmeaudio's **R08 — raylib-fork sound adapter** (priority P1,
> release 0.2): a build-time replacement against the pinned `../raylib-psp` fork that keeps raylib's
> public audio API and its decoders.
>
> What raylib-psp keeps: the current CPU mixer and its fast paths (P14-S6) as the fallback and the
> shipped path until the adapter lands, raylib's public audio API, `AudioStream`/`Sound`/`Music`, and
> its decoders. What raylib-psp gains later: one integration sprint consuming R08, blocked until
> libmeaudio has a PSP build and a mixer API — as of 2026-12-08 libmeaudio is host-build only, with
> its ME mixer kernel (S07) in progress.
>
> The body below is kept as the record of what was planned and what it would have cost; it is not a
> work item. The one fact worth carrying: the miniaudio CPU mix costs ~174 µs per callback on a worker
> that preempts the frame loop, which is why the ME is attractive — libmeaudio's own numbers will
> replace this line when R08 lands.

**What the reference does.** Portal64 moves the mix to the second CPU:
`src/system/psp/audio_me.c` (184 lines) boots a tiny Media Engine library through `psp-media-engine-custom-core`'s
`kcall.prx`, then every callback hands the ME a list of `MixJob` (samples pointer, length, fraction, step,
volume) and an accumulator in main RAM. The protocol, as written in the file:

- one `MeShared` block at a fixed 64-byte-aligned address, read through the **uncached alias**
  (`0x40000000 | (uint32_t)&sSharedStorage`);
- the ME invalidates the job and sample ranges before reading them, mixes into the accumulator, then
  **writes back** the accumulator (lines 89-101);
- the CPU writes back the jobs and each job's sample range before signalling, and writeback-invalidates the
  shared block and the accumulator at start so stale CPU lines cannot overwrite the ME's result
  (`audio_me.c:116-117`, `:143-147`);
- the handshake is a single uncached `progress`/`state` word with bounded waits (`ME_START_WAIT_US`
  250 ms, `ME_STOP_WAIT_US` 100 ms, poll 100 µs);
- **PPSSPP is skipped**: `sceIoDevctl("kemulator:", EMULATOR_IS_EMULATOR, ...)` returns 0 there and the
  function returns without booting, because the emulator crashes on the first kcall;
- boot failure and resume from sleep fall back to the CPU path (`src/system/psp/audio_psp.c` keeps it).

`src/system/psp/audio_psp.c` adds the read-ahead thread (above the game, below the mixer), 64-byte-aligned mix
buffers, and the job model the ME consumes.

**What we do.** The mixer is miniaudio's software path on the CPU: `src/platforms/raudio_psp.c` creates a
device worker (`OnPspDeviceInit/Start`, ~:248-300), mixes into a block and writes it with
`sceAudioOutputPannedBlocking` (:404). P14-S6 instrumented it and measured **≈174 µs per callback** with
**0 underruns in 300 s at 59.6 fps**, and left the split between mix and write as the open question — "make the
mixer cheaper, or move it off the thread that preempts the frame loop" (comment at `raudio_psp.c:55-56`).

**Why it matters.** 174 µs is 1 % of a 16.7 ms frame and it lands on a worker that competes with the game
thread; the audio work is perfectly parallel and the ME is idle. The gain is not the 174 µs itself but the
removal of a preemption source from the frame loop, which is the same class of win P14-S6 was chasing. **It is
also the riskiest sprint in this group**: a kernel-call PRX, a second CPU with no MMU view of our pointers, and
a suspend path that must not corrupt state. This sprint exists to measure whether it is worth it, and is allowed
to close with "no".

**Read before acting**, in this order:

1. `src/platforms/raudio_psp.c` — the device worker, the mix probes (`raudioPspMixUs`, `raudioPspMixCpuUs`,
   `raudioPspMixFnUs`), the priority rule (:49), the underrun log (:378) and the music decoder thread (:675).
2. `src/raudio.c` and `src/external/miniaudio.h` — how raylib reaches the device callback and whether a
   callback can be served from a pre-mixed buffer without touching miniaudio's node graph.
3. `docs/psp/sprints/105-phase14-cheap-audio-mix.md` and `104-phase14-audio-underruns.md` — the 174 µs, the
   underrun history and what was already ruled out.
4. `/home/psp/ref/portal64-still-alive-psp/src/system/psp/audio_me.c` — the whole file; it is 184 lines and is
   the design.
5. `docs/psp/sprints/059-phase11-*.md` for the exit-order rule (audio first) and `power-exit-sleep.md`.

**Hard rules.**

- **The ME has no view of our cached memory.** Every range it reads is invalidated on its side, every range it
  writes is written back on its side; every range the CPU publishes is written back before the signal word is
  stored. A missed line is a wrong sample, not a crash.
- **The signal word is uncached.** Both sides read/write it through `0x40000000`; there is no other handshake.
- **The CPU path stays.** Boot failure, sleep/resume, PPSSPP and any error must fall back to the current mixer
  without a restart. The fallback is tested by forcing it.
- **No new preemption in the frame loop.** The CPU must never wait for the ME inside `DrawFrame`; the wait is
  bounded and belongs to the audio worker.
- **PPSSPP is skipped, and that is tested** (the `kemulator:` devctl), because "works in the emulator" is not
  evidence and the emulator crashes on this path.
- **Audio is accepted by ear plus the underrun counter**, not by a waveform diff: the CPU and ME float paths
  will not be bit-identical and chasing that is out of scope.

**Commands.**

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PSPDEV/bin:$PATH
export PSP_LANE_OWNER=raylib
cd /home/psp/raylib-psp
./tools/psp-lane.sh --lane a lock --purpose "P10-S36 Media Engine audio"
./tools/psp-lane.sh --lane a up

( cd src && make clean >/dev/null && make -j4 >/tmp/raylib-build.log 2>&1 )
( cd psp-tests/audio_probe && find . -name '*.o' -delete && make >/tmp/ap.log 2>&1 )
( cd psp-tests/audio_demo  && find . -name '*.o' -delete && make >/tmp/ad.log 2>&1 )
```

**Do not touch.** The GE paths, the audio *API* (raylib's `PlaySound`/`UpdateMusicStream` semantics), the
decoder thread unless T2 says it must change, and the exit order.

**Done means** §8: the ME mixes a real scene, the CPU mix time is freed on the frame thread, the fallback is
proven by forcing it, the sound is clean by ear, and the decision (adopt / park) is recorded with numbers.

## 1. Objective

Move the audio mix off the CPU to the Media Engine, with a proven CPU fallback, so the frame loop loses an
audio preemption source, and measure whether the effect on frame pacing is worth the boot and suspend risk.

## 2. Scope

- In: a minimal ME mix job (the subset of miniaudio's mixer the game actually uses: N voices, float or s16
  sources, linear resample, volume/pan, maybe looping), the shared block, the handshake, the boot via a PRX,
  the CPU fallback, suspend/resume handling, PPSSPP skip, instrumentation of both paths.
- Out: decoding on the ME (Portal64 keeps decode on the CPU for a reason: the read-ahead thread feeds it), the
  music decoder, any change to raylib's audio API, SRC quality changes, and a second ME job type.

## 3. Preconditions

- Clean worktree at `ae481762`; `audio_smoke` and `audio_demo` run clean on lane a; P14-S6's counters are
  present and read 174 µs/callback on the baseline.
- The kcall PRX source (`psp-media-engine-custom-core`) is available and builds with the pspdev in use. If it
  does not build for 6.60/ARK, T0 records that and the sprint closes at T0 with a reason.
- The lane-a console runs the custom firmware the user has; the ME boot is firmware-dependent.
- No sibling agent holds lane a; audio is the most preemption-sensitive test we run.

## 3b. Realignment (2026-12-08)

- **The audio baseline is unchanged.** [104](104-phase14-audio-underruns.md)/[105](105-phase14-cheap-audio-mix.md)
  still read 0 underruns in 300 s, ~174 µs per callback, 59.6 fps; SAS was rejected. Nothing since has touched
  `raudio_psp.c` or the card path — the driver work (108 bake, 111 depth bias, 115 AUTO) is graphics-only.
- The ME cannot be profiled internally: only the CPU-side handshake wall time is measurable. The §5b plan
  stands; add the handshake as an explicit row in §6.
- This sprint is independent of the batch-first renderer proposal; audio is out of its scope.
- Build/tooling traps: `PLATFORM=PLATFORM_PSP` for the library, `psp-lane.sh install` rebuilds the driver,
  headers must be staged for new raylib entries.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | Build the kcall PRX and boot the ME; log the firmware answer | todo | the console logs ME reached `ME_READY`; PPSSPP logs "skipped" | §6 row 0 |
| T1 | Baseline on-device: mix µs, underruns, fps, `audio_smoke` | todo | 174 µs ±, 0 underruns, sound clean | §6 row 1 |
| T2 | Define the job subset: how many voices, which sources | todo | the demo's worst scene fits N jobs; overflow falls back per block | §4.1 |
| T3 | Implement the shared block + handshake + one-voice mix | todo | a 1 kHz sine mixes on the ME, correct by ear and by a returned buffer hash | §4.2 |
| T4 | Move the real mixer: N voices, resample, pan, loop | todo | the demo scene is indistinguishable by ear; CPU mix µs → ~0 on the frame thread | §6 |
| T5 | Fallback: forced boot failure, forced sleep/resume | todo | sound continues on the CPU path; counters show the fallback | §4.3 |
| T6 | Measure: frame time, p95, underruns over ≥300 s, CPU freed | todo | numbers in §6; a negative result is recorded | §6 |
| T7 | Close: adopt or park, record the risk and the driver/library hashes | todo | decision in §8 | §8 |

### 4.1 The job subset

The ME is a small processor with its own cache and no libc; the mix must be a flat loop over a fixed job
layout, no allocation, no function pointers. Count the voices the audio demo actually plays at once (the music
stream plus its effects) and cap the jobs there. A block that exceeds the cap goes to the CPU mixer for that
block only — a mixed-mode block is allowed as long as both sides agree on the accumulator ownership.

### 4.2 The handshake

One `MeShared` block at a fixed, 64-byte-aligned address, read uncached. Fields: `state` (`Idle`, `Booting`,
`Working`, `Halted`), `progress`, `jobs` pointer, `count`, `accumulator` pointer, `samples`. The CPU:

1. writeback each job's sample range and the job array;
2. store `jobs`, `count`, `accumulator`, `samples` (all uncached stores);
3. store `state = Working`;
4. return to its caller — **the wait is not in the frame loop**; the audio worker polls with the ME's bounded
   wait and only then hands the block to `sceAudioOutputPannedBlocking`.

The ME: invalidates jobs and samples, mixes into the accumulator, writebacks the accumulator, stores
`state = Idle`. An `Idle` word is the only completion signal; there is no interrupt and no callback.

### 4.3 Fallback and suspend

Force the failure paths in the build: `PSP_ME_AUDIO=0` skips the boot, `PSP_ME_AUDIO_FAIL=1` returns an error
after `meLibDefaultInit` so the fallback runs with the PRX loaded. Suspend: on the exit callback, stop the ME,
writeback the last accumulator, and mark the CPU path active; on resume, re-boot the ME and re-arm jobs. The
audio must not glitch across a suspend beyond one block, and the log must show the reboots.

## 5. Budgets

- CPU mix on the frame thread: target **≈0 µs**; total audio CPU time may stay similar (the ME does the work).
- Frame time: a p95 improvement is the point; a mean improvement under 0.3 ms is not a win.
- Underruns: 0 over 300 s, as the P14-S6 baseline.
- Boot: the ME boot may add up to 250 ms once, before the first frame; it must not appear per level or per
  sound.
- Memory: the shared block is a few KiB, 64-byte aligned; the job array and accumulator are owned by the audio
  worker.

## 5b. Profiler plan (PSP Performance Studio)

See [profiling with Studio](../profiling-with-studio.md). The instrument here is
mostly the app's own probes; the profiler explains **where the CPU time went**,
which is the sprint's actual claim (removing a preemption source).

- **Primary:** `raudioPspMixUs` / `raudioPspMixCpuUs` / `raudioPspMixFnUs` per
  callback (plain build), the underrun count over 300 s, and the frame
  distribution from `capture --frame-times` (p50/p95). A mean gain under 0.3 ms
  is not a win, per §5.
- **`hotpaths` before/after:** the mix function and its callees should leave the
  frame thread's samples. If samples land on the audio worker, check the thread
  split before claiming a frame win; if the ME does the work, there is nothing
  to sample on the second CPU.
- **GE counts:** unchanged by design (audio does not touch the GE). A difference
  means the build changed something else.
- **Boot and suspend:** record the ME boot (≤ 250 ms, once) and the fallback
  switch as events with timestamps; they are not frame costs and must not be
  averaged into one.

**Not visible:** ME internal time. The ME handshake wait is CPU-side wall clock;
measure it in the app, not in the profiler.

**Implementability note.** The three mix probes exist in
`src/platforms/raudio_psp.c`; the reference implementation is
`/home/psp/ref/portal64-still-alive-psp/src/system/psp/audio_me.c`.

## 6. Measurements

| # | Arm | Build | CPU mix µs | ME mix µs | Frame ms | p95 | Underruns / 300 s | By ear |
|---|---|---|---|---|---|---|---|---|
| 0 | ME boot | | — | — | — | — | — | — |
| 1 | CPU baseline | | 174 | — | | | 0 | clean |
| 2 | ME 1 voice | | | | | | | |
| 3 | ME full | | | | | | | |
| 4 | forced fallback | | 174 | — | | | 0 | clean |

## 7. Exit criteria

- Either adopted with 0 underruns, clean sound, a proven fallback, and a recorded p95/mean; or parked with the
  measured reason (boot risk, firmware, no frame benefit).
- The suspend/resume path is demonstrated on hardware, not reasoned about.
- PPSSPP is skipped and that skip is in the log.
- Exit order still logs audio first; the docs build strict; commit and push.
- Profiler pass recorded (§5b): plain arm for timing, structure arm for counts/lists, separated and named in §8.

## 8. Result

**Dropped 2026-12-08, before implementation.** Superseded by `../libmeaudio` (design §9, R08). No
device time was spent; the only number carried forward is the ~174 µs per callback that motivated the
ME idea, and it belongs to the CPU path this sprint never replaced. This sprint re-opens the Media Engine idea parked after P14-S6; the parking
reason was "not worth opening while the game holds 60 fps and the sound is clean", and T6 is the measurement
that decides whether that still holds.

## 9. Follow-ups

- If adopted, the same job mechanism is the natural home for the music decoder's resample; do not move decode
  before the mixer is proven.
- If parked, the read-ahead thread remains the lever (P14-S6's other direction), and the ME lesson belongs in
  the skill's `media-engine.md` with the firmware that failed or passed.
- A second console model (PSP-3000) on the same firmware is the cheapest way to know whether the boot path is
  portable before shipping the default.

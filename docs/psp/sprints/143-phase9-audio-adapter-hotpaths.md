# Sprint 143 (P9-S10) — raylib audio adapter hot paths

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) (follow-up to P9-S9 / Sprint 117) |
| Sprint | P9-S10 |
| Branch / base commit | `master` @ `6f4f19066` (151 closed; `examples/plants/` untracked — leave); libmeaudio `main` @ `595b84f` (ABI 1.13, API 58, host 61/61; uncommitted S16e/S16f docs + `apps/metracker/main.c` — leave); driver pspgu `b64` content hash `4903f2d0…`, unchanged; baseline `libraylib.a` `94b79eaf…` (1,762,036 / 102,802 / 4,870,068 B) installed on both lanes |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | baseline `94b79eaf…`; final Lane A `39a659dc…`, Lane B `f6dc44f4…` (text 1,765,644 / data 102,802 / bss 4,870,076 B; +3,608 text / +8 bss vs 151); host `audio_convert_probe`; libmeaudio archives p1000 `d9159f08…`/`d6088a74…`/`05509638…`/`c803a2a1…`, street `6f240296…`/`d89a744c…`/`a6ccdcab…`/`907a715f…` |
| Tasks | 6/6 done |
| Status | **Closed 2026-12-24** — exact integer converter adopted at all per-sample sites (NaN-safe, −6.1 % stream_cb / −1.8 % stream_proc user), load/update copies removed (load_s16 −60.6 %, update −18.2 %), event wakeups negative (default polling `PSP_AUDIO_EVENT_WAKE=0`), all Lane A+B gates exact |

## 0. Handover

**Situation.** The PSP audio backend on libmeaudio (`PSP_AUDIO_BACKEND=meaudio`,
the default, `src/platforms/raudio_meaudio.c`) is functionally complete: one
`me_music` slot, `Sound`, `AudioStream`, callbacks/processors, WAV/MP3/QOA/OGG
and module paths all pass on both lanes, with `UpdateMusicStream` p95 ~0.038 ms.
Sprint 134 removed the demo's float rain stream, but the adapter itself still
converts floats with `me_f32_to_s16()` → `lrintf()` per sample at every float
site: static Sound upload/update (`raudioMeLoadSoundFromWave` path at ~line
2101, `raudioMeUpdateStatic` ~2167, `me_upload_static` ~2244), mixed output
processors (`me_mixed_output_tap` ~1865), `UpdateAudioStreamInLockedState`
(~2743), `me_frame_to_s16()` and stream feeders/processors. `lrintf`/soft-float
was the follow-up named by Sprint 134 and 27.8% of `audio_smoke MODE=mix` user
samples in Sprint 130 (small user pool, but it is on the update/loading path
too). The decoder and feeder threads still wake on 2–5 ms timers and take the
global `AUDIO.System.lock` on every poll. This sprint replaces the conversion
with the integer IEEE-754 algorithm already proven byte-identical to `lrintf`
in libmeaudio `codecs/wav/wav_decode.c`, removes avoidable adapter copies, and
makes the polling wakeups event-driven only if measured to win.

**Read before acting**, in this order:

1. [Sprint 117](117-phase9-raylib-audio-libmeaudio.md) and
   [Sprint 134 §9–§10](134-phase7-storm-demo-hotpaths.md) — adapter design,
   `me_f32_to_s16` follow-up, `lrintf` call sites.
2. [Sprint 130 §8.3](130-phase10-whole-library-hotpaths.md) — audio profiles
   (`audio_smoke mix` soft-float/`__muldf3`/`__mulf3`, `music` decode; thread CPU).
3. `src/platforms/raudio_meaudio.c` (full), especially `me_f32_to_s16`,
   `me_frame_to_s16`, `me_mixed_output_tap`, `StreamFeederThread`,
   `PspMusicDecoderThread`, `UpdateAudioStreamInLockedState`,
   `raudioMeUpdateStatic`, `me_upload_static`, `me_upload_static`/group logic.
4. `../libmeaudio/libs/libmeaudio/codecs/wav/wav_decode.c` — the exact integer
   IEEE-754 float32→S16 converter and its unit-tested edge rules (NaN→0,
   ±Inf/|v|>1 clamp ±32767, round-to-nearest ties-even, ±0→0, subnormals).
5. `../libmeaudio/adapters/raylib/COMPATIBILITY.md` (lives in the libmeaudio repo),
   `docs/psp/memory-map.md` §9/§15, `psp-tests/audio_smoke/`, `audio_demo`,
   `audio_ledger`, `lights`.
6. libmeaudio `docs/API.md` audio contract and `S16e` (mixer/stream changes are
   a separate libmeaudio sprint; coordinate results but do not modify libmeaudio
   unless a measured adapter need requires its own change).

**Readiness audit (2026-12-24).** Verified on `6f4f19066` + libmeaudio `595b84f` + driver `b64`; evidence `/home/psp/evidence/p9s10/readiness-summary.md` and `readiness-*` logs. Keep these facts pinned while implementing:

- **Adapter call sites (`src/platforms/raudio_meaudio.c`).** `me_f32_to_s16` 1705-1710
  (definition; clamp `>1`/`<-1` then `(int16_t)lrintf(v*32767.0f)`, no `v != v` test);
  `me_frame_to_s16` 1718-1739 (f32 path 1735-1736); `me_frame_to_f32` 1740-1764 (adjacent
  S16→f32 `/32768.0f`, `/128.0f` for processors); `me_mixed_output_tap` 1839-1877
  (1868 S16→f32, 1869 `me_f32_to_s16`, ≤256-frame chunks, early-out when count 0);
  `raudioMeLoadStaticFromWave` 2070-2146 (RL_CALLOC 2093, 16-bit memcpy 2101, f32 2105,
  free 2121); `raudioMeUpdateStatic` 2149-2225 (RL_CALLOC 2165, stereo 2171, mono average
  2175, free 2215; conversion runs before the lock); `me_upload_static` 2227-2264
  (RL_CALLOC 2240, per-channel 2248, free 2262); `UpdateAudioStreamInLockedState` 2710-2764
  (per-frame `me_frame_to_s16` 2731; processor path `me_frame_to_f32` 2739 → processors →
  `me_f32_to_s16` 2747-2748). Control-rate `lrintf` sites 682/697-698/714, 1468-1471,
  1619/1635-1636/1652, 1786-1787, 2437 are per-call control values — keep out of scope.
- **Converter reference.** `../libmeaudio/libs/libmeaudio/codecs/wav/wav_decode.c:65`
  `static decode_float32(uint32_t)` implements the rule (NaN→0, ±Inf→±32767, clamp [-1,1],
  ties-even `lrintf(v*32767)`, zero/subnormal→0, no float/64-bit-div). Host test
  `tests/unit/test_wav_decode.c` (`host_float32`, 28 edge vectors + 200k xorshift patterns +
  rounding thresholds) passes (`build/host-release/tests/wav_decode` rc=0). **Licensing:**
  `wav_decode.c` is GPL-2.0-or-later, raylib-psp is zlib — implement the helper independently
  in the adapter from the rule; do not copy the source or link `wav_decode_frame`.
  **NaN risk:** current `me_f32_to_s16` has no `v != v` check; the T2 device probe must pin
  device `lrintf(NaN)` and assert the rule (NaN→0) over finite patterns + NaN/Inf edges.
- **T4 ownership fact.** `me_asset_upload_desc` copies the payload synchronously into the
  pool (`../libmeaudio/libs/libmeaudio/src/host/api.c:458 memcpy`), so a 16-bit S16 `Wave`
  can be passed directly with no adapter copy/free. `UpdateSound` conversion happens on the
  caller thread before the lock; a reusable scratch is main-thread-only or guarded.
- **T5 threads.** `PspMusicDecoderThread` 113-239 polls 5000/2000 µs (126, 148, 153, 229),
  locks `AUDIO.System.lock` per poll, created 0x40/64 KiB/VFPU (272); it serves only the
  `cpu_stream` fallback (`reason=busy` etc. — e.g. second concurrent Music in `MODE=music`
  API matrix); ME music (`path=me_music`) pumps from `UpdateMusicStream` on the main thread.
  `PspMusicDecoderSync` 250-256 is called by `UpdateMusicStream` each frame (wake source).
  `StreamFeederThread` 1955-2009 polls 3000 µs (1984), locks per poll, calls the callback
  outside the lock (1988), created 0x40/64 KiB/VFPU (2029); in callback streams the app loop
  need not call `UpdateAudioStream`/`IsAudioStreamProcessed`, so a feeder wake source is
  limited to a timeout fallback or an existing per-frame/output signal. Destroy paths wait
  `sceKernelWaitThreadEnd(..., NULL)` (302, 320, 1931, 1948) — keep a bounded semaphore timeout
  or signal on stop.
- **Harness/fixtures.** `audio_smoke` modes: `api`, `mix [COUNT=16]`, `update`, `stream
  STREAM_ARM=update|callback|processor` (all stream arms attach the mixed processor;
  `processor` also exercises the stream processor), `music` (ME `path=me_music codec=tremor`
  baseline; API matrix WAV/OGG-from-memory fall back `path=cpu_stream reason=busy` and start
  the decoder thread), `lifecycle`, `trackchange`, `pan`, `pitch`, `levels`, `heap`, `tone`.
  Fixtures present on both lanes: `p9s4_target.ogg`, `p9s4_sound.wav`, `country.mp3`,
  `tone.{mp3,wav,qoa}`, `stream.wav`, `wav_2s_mono_f32.wav`, `wav_2s_stereo_s16.wav`,
  `ogg_2s_stereo.ogg`.
- **Profile path.** `tools/psp-profile.sh` (not `psp-tools/...`), needs a `PSP_PROFILE_SELF=1`
  PRX + ELF; it locks the lane itself and reuses an owner-held lock. Verified on Lane B
  `MODE=mix`: samples=4862 user=169 kernel=4693 unknown=0 attributed=100%; top user is
  `memset` 30, `__muldf3` 14, `thread_main` 13, `__adddf3` 12, `DrawTextEx` 10,
  `publish_scope` 10, `__pack_d` 10; `lrintf` not in top 20, user pool only 3.5 % — profile
  `update`/`stream`/`music` too and record a negative if the user-CPU delta is below noise.
- **Baseline (Lane A, all 0 underruns/clips, blocks):** `api` 282; `mix` 1468 (count=16
  valid=11); `update` 129; `stream update` 876 PEAK 2948/2948; `stream callback` 875 PEAK
  2948/2948 (Lane B 870); `stream processor` 876 PEAK 1474/1474; `music` 1062, p95=0.056 ms,
  max=8.429 ms, spikes>2ms=1, time=5.00/length=6.00. `audio_demo`: `fmt=mp3 path=me_music
  codec=libmad`, length=93.56 s, 2 loops ≈ 187 s; logs to `host0:/audio_demo.log` (hostfs
  file, not console); use `DEMO_MUSIC=/tone.mp3` for quick arms or allow the long run.
- **Build/lane trap.** `src/Makefile` picks libmeaudio archives from `$(findstring
  street,$(PSPDEV))`: build under the lane's `eval "$(./tools/psp-lane.sh --lane X env)"`
  (`export PATH="$PSPDEV/bin:$PATH"`) and install the result to that lane; `make -C src`
  alone builds desktop. Lane A/B are free.
- **Second-pass checks (same review).**
  - `me_upload_static` line 2248 is effectively defensive on the ME arm:
    `raudioMeLoadStaticFromWave` sets `assetReady=true, data=NULL`; `LoadSoundAlias`
    calls `me_upload_static` which early-returns at 2234, and the only
    `LoadAudioBuffer(..., AUDIO_BUFFER_USAGE_STATIC)` callers are in the non-ME `#else`
    branches of `LoadSoundFromWave`/`LoadSoundAlias` (raudio.c:1088/1153). Replace the
    site for completeness; do not expect a measured gain there.
  - **T3 deterministic-PCM plan.** There is no existing PCM-hash harness in raylib-psp;
    `audio_smoke` only logs `me_scope_read` peaks and mode lines. Implement the converter
    in a PSP-only header (e.g. `src/platforms/raudio_meaudio_conv.h`, pure integer, also
    usable on host) and add a host+PSP probe (`psp-tests/audio_convert_probe` or similar)
    hashing: converter vs rule over edges + ≥200k patterns (host `lrintf` reference and
    device rule table), and call-site formulas (direct f32 stereo, mono `0.5*(L+R)`,
    mixed-tap S16→f32→processor→S16, stream processor chain). On-device evidence stays
    the audio_smoke matrix logs/peaks + 0 underruns/clips; a private debug hook precedent
    exists (`raudio_meaudio_debug_handle`, raudio_meaudio.c:56) if end-to-end PCM hashing
    is needed.
  - **T4 lifecycle harness.** `audio_smoke MODE=lifecycle` is 10 device init/close
    cycles only (main.c:565-594); the T4 "50× load/update/unload" check needs a new
    loop arm/probe (can live in the same new probe or a mode hook) — plan for it in T4.
  - **Static fallback and link audit.** `PSP_AUDIO_BACKEND=cpu` builds clean (temp-copy
    build rc=0, `libraylib.a` 2,459,972 B, no lane/src change). `tools/psp-meaudio-build.sh`
    builds ME in a temp tree, audits 0 `ma_*` symbols in `raudio.o`, checks merged
    `me_audio_open`/`me_fence_wait`/`meLibOnProcess`/`meLibHandler`, and installs both
    `libraylib.a` and `libraylib_meaudio.a` — use it for the T6 link/host check.
  - **Compatibility doc path.** It lives at `../libmeaudio/adapters/raylib/COMPATIBILITY.md`
    (libmeaudio repo; working tree has uncommitted S16e/S16f docs + `apps/metracker/main.c`
    — leave). No public behavior change is expected from 143; if a nuance changes, update
    the libmeaudio repo separately or record "no compat change needed" at T6.
  - **T5 race caveat.** `PspMusicDecoderThread` reads `music->stream.buffer` before taking
    `AUDIO.System.lock` (line 121) and `PspMusicDecoderSync` assigns `decoder->music = music`
    unlocked (254). Any semaphore/event change must keep the stop path wakeable and not
    widen these races (use the existing lock or atomics); add wake/poll counters so the
    measured decision (wakeups, user samples, update p95, underruns) is logged.

**First action.** Run T0/T1 baseline per the readiness audit: confirm driver `b64` and lane
archives (`libraylib.a` `94b79eaf…`, libmeaudio `p1000`/`street` hashes above), rebuild under
the lane env, archive the audio matrix logs already recorded in
`/home/psp/evidence/p9s10/readiness-summary.md`, and add `update`/`stream`/`music` profiles so
the `lrintf`/soft-float share is attributed before editing.

**Hard rules.**

- **Exact audio output.** The integer converter must match the current
  `me_f32_to_s16()` for every finite float bit pattern tested (random,
  boundaries, subnormals, ±0, ±1, ties, NaN/±Inf) and produce byte-identical
  PCM on a deterministic device vector. Do not change volume/pan/pitch,
  resampling, stream processor math or clipping.
- **No public API/ABI change in this sprint.** raylib public headers unchanged;
  libmeaudio API 58 / ABI 1.13 unchanged. No new threads/priorities without
  measured justification; all PSP threads that use VFPU need
  `PSP_THREAD_ATTR_VFPU` (existing adapter threads already have it).
- **No heap churn in steady state.** `UpdateAudioStream`/`UpdateSound` and
  processor paths must not gain allocations; temporary buffers on the main
  thread must be removed or reused where measured (never on the audio thread).
- **Keep the CPU/miniaudio fallback and `PSP_AUDIO_BACKEND=cpu` behavior intact;
  desktop build stays untouched.**
- **Lane discipline.** Check → lock → work → unlock; Lane A PSP-1000 primary,
  Lane B Street additional; one lane at a time; evidence under
  `/home/psp/evidence/p9s10/`.
- **Do not touch:** libmeaudio mixer/stream fast paths (S16e), music codec
  behavior (S16f), audio format routing logic/fallbacks (S15t/S15n), UI/demos
  except for the test hooks named in tasks.

**Commands.**

```sh
cd /home/psp/raylib-psp
export PSP_LANE_OWNER=studio-1
eval "$(./tools/psp-lane.sh --lane a env)"      # or --lane b (street picks street archives)
export PATH="$PSPDEV/bin:$PATH"
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p9s10_build.log 2>&1
sha256sum src/libraylib.a
./tools/psp-lane.sh --lane a install            # copies libraylib.a + rebuilds pspgu
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"      # only if PSP headers/API change

# audio_smoke arms (each build overwrites audio_smoke.prx)
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=api
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=mix COUNT=16
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=update
for arm in update callback processor; do
  make -C psp-tests/audio_smoke clean
  make -C psp-tests/audio_smoke NATIVE=1 MODE=stream STREAM_ARM=$arm
done
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=music
make -C psp-tests/audio_demo clean && make -C psp-tests/audio_demo NATIVE=1
# audio_demo logs to host0:/audio_demo.log (=$HOSTFS/audio_demo.log); default country.mp3
# is 93.56 s (2 loops ~187 s) - use DEMO_MUSIC=/tone.mp3 for a quick 2-loop arm.

# profile (needs PSP_PROFILE_SELF=1 PRX + ELF; locks the lane itself)
make -C psp-tests/audio_smoke clean
make -C psp-tests/audio_smoke NATIVE=1 MODE=mix PSP_PROFILE_SELF=1
cp psp-tests/audio_smoke/audio_smoke.prx "$HOSTFS/p9s10_prof_mix.prx"
tools/psp-profile.sh --lane a --prx "$HOSTFS/p9s10_prof_mix.prx" \
  --elf psp-tests/audio_smoke/audio_smoke.elf --module audio_smoke \
  --seconds 5 --rate 1000 --warmup 2 --out /home/psp/evidence/p9s10/prof-mix

./tools/psp-lane.sh --lane a lock --purpose "P9-S10 audio adapter hot paths"
./tools/psp-lane.sh --lane a up
./tools/psp-lane.sh --lane a run <prx> 24       # api ~16 s; mix/stream/music 22-30 s
./tools/psp-lane.sh --lane a unlock
mkdocs build --strict
```

**Done means** §8, with evidence in every task row.

## 1. Objective

Remove per-sample `lrintf`/soft-float conversion from all float→S16 paths in the
PSP audio adapter by using the exact integer IEEE-754 converter, remove
avoidable audio-load/update copies, and reduce decoder/feeder thread wakeups
only if measured. All existing audio modes keep byte-identical output, 0
underruns/clips and at least the current `UpdateMusicStream` p95; a measurable
user-CPU reduction is recorded for `audio_smoke` update/mix/stream arms.

## 2. Why now

The adapter is the default PSP audio backend and all codec work is closed
(S15j/S15p/S15q/S15n/S15k/S15l/S15s/S15t/S16b/S16c/S16d). Sprint 134 removed
the demo's float stream, leaving the adapter's own `lrintf` sites as the known
remaining audio CPU cost; the exact integer converter already exists and is
tested in libmeaudio. This is a bounded, high-confidence adapter sprint that
also cleans up the rolling-thread polling before larger game workloads use
`AudioStream` callbacks/processors.

## 3. Scope

**In:** `src/platforms/raudio_meaudio.c`, a PSP-only conversion helper/header
if needed for host/device testing, `psp-tests/` audio probe(s) for converter
parity and adapter arms, `../libmeaudio/adapters/raylib/COMPATIBILITY.md`/docs notes if
behavior/measurement is documented, existing audio samples only for gating.

**Out:** libmeaudio `core/mixer.c`/`core/engine.c`/codecs (S16e/S16f), public
raylib API changes, miniaudio CPU backend rewrite, file decoders (`dr_wav`,
`dr_mp3`, `stb_vorbis`), new audio formats or loop/seek behavior, sample/app
audio design, UI/rendering work.

## 4. Preconditions

- [x] Lane A/B free; both lane archives and current `libraylib.a` hashes recorded
      (`94b79eaf…` both lanes; libmeaudio p1000/street archive hashes in the audit).
- [x] Host/adapter builds clean; `audio_smoke` and `audio_demo` PRXs staged
      with existing fixtures (`tone.mp3`, `tone.qoa`, OGG/WAV fixtures, etc.).
- [x] Baseline audio matrix (api/mix/stream/update/music/callback/processor)
      reports and captures archived; no underruns/clips.
- [x] Current `libmeaudio` commit recorded (`595b84f`; ABI 1.13/API 58/host 61/61;
      S16e/S16f docs written, not closed).
- [x] Converter parity reference (`wav_decode.c` algorithm and unit-test
      expectations) available for host comparison (`build/host-release/tests/wav_decode` PASS).

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T1 | **Baseline, call-site audit and profiling.** Archive current lane archives/logs; enumerate every `me_f32_to_s16`/`lrintf`/float conversion call site with line numbers; run `audio_smoke` `api/mix/stream/update/mixed` and `audio_demo` on Lane A+B; profile update/mix/stream with the Studio sampler/`psp-profile.sh`; record user-symbol shares and update latencies. | `done` | audit table with file:line; baseline reports/logs; profile attribution recorded | `/home/psp/evidence/p9s10/t1-*`: stream_proc `lrintf` 258/1184 user (21.8 %), stream_cb 262/1187 (22.1 %); readiness matrix logs (0 underruns/clips) |
| T2 | **Exact integer float→S16 converter.** Implement a small PSP-only inline helper (`raudio_meaudio_conv.h` or in adapter) matching `me_f32_to_s16` exactly: clamp >1/<−1, NaN→0, ±Inf→±32767, `lrintf(v*32767)` ties-to-even, ±0→0, subnormal handling; use 32-bit hi/lo integer arithmetic with no 64-bit division helpers. Add a probe/test (host if extractable, plus device `psp-tests/audio_convert_probe` or a mode in an existing probe) comparing integer vs `lrintf` on ≥200k random bit patterns, boundaries, NaN/Inf/subnormals, and hashing results. | `done` | parity PASS (0 mismatches) on host/device; converter has no float/VFPU dependency (or explicitly VFPU-free) | `t2-conv_probe.log` / `t2-conv_probe_host.log`: host 40 edges + 2,087,118 sweep + 5,000,000 random mismatches=0; device 40 + 260,350 + 300,000 mismatches=0; NaN new=0 / old traps (FPU IUV), ±Inf ±32767; FORMULA direct/mono/mixed/proc 0, old==new hash `0a5a5085`; BENCH old 395,878→new 320,739 µs (19.0 % faster); `AUDIO_CONVERT_GATE PASS` |
| T3 | **Adopt converter at every site.** Replace `me_f32_to_s16` uses in static Sound load (`raudioMeLoadSoundFromWave`/`me_upload_static`), `UpdateSound` (`raudioMeUpdateStatic`), `me_frame_to_s16`, mixed output tap processors (`me_mixed_output_tap`), `UpdateAudioStreamInLockedState` processors and any callback-feeder conversion. Keep `me_f32_to_s16` as the parity reference/test hook if useful. Verify deterministic PCM vector equality and rerun all audio gate modes. | `done` | all audio modes pass with identical output/peaks; profile shows reduced soft-float/`lrintf`; 0 underruns/clips | `t3-prof-stream_proc.log` user 1184→1163 (−1.8 %, `lrintf` gone), `t3-prof-stream_cb.log` 1187→1115 (−6.1 %); all audio gates same peaks and 0 underruns/clips |
| T4 | **Adapter copy and allocation cleanup.** Remove avoidable temporary copies/allocs where safe: for S16 stereo/mono `Wave` on the ME path pass the source data directly to `me_asset_upload_desc` when channels/sample rate/layout are compatible (no `RL_CALLOC`+copy); reuse a bounded scratch buffer or convert in place for `UpdateSound` where API ownership allows; make `me_frame_to_s16`/stream conversion loops process frames directly instead of per-frame helper calls. Measure load/update latency and heap/fragmentation before/after; keep exact PCM and ownership/unload semantics. | `done` | load/update latency or heap allocation reduced; 50× load/update/unload lifecycle no leak; identical audio output/peaks | `t4-loadcycle-*.log` Lane A control→change: load_s16 3.431→1.351 ms (−60.6 %), load_f32 5.925→4.868 (−17.8 %), update 6.983→5.715 (−18.2 %), unload 1.401→1.356; 50 cycles fail=0 free 765952→765952 delta=0 PASS; Lane B 0.881/3.104/3.741/1.130 delta=0 PASS |
| T5 | **Event-driven decoder/feeder wakeups (measured decision).** Replace fixed 2–5 ms `sceKernelDelayThread` polling in `PspMusicDecoderThread`/`StreamFeederThread` with a bounded semaphore/event woken by `UpdateMusicStream`/stream writes/block completion, retaining a timeout fallback; ensure no main-thread blocking, priority inversion, lost wakeup or stop/deadlock. Measure wake count, user CPU samples, update p95, underruns/clips and `audio_demo` loop/track-change; adopt only if measured gain with no regression, else keep polling and record the negative. | `done` | wakeups/CPU/update latency measured control→change→control; no deadlock/hang across lifecycle/soak; adopt or record negative | **negative recorded, default stays polling** (`PSP_AUDIO_EVENT_WAKE=0`): feeder arm wakeups=877 timeouts=2163, user 1117→1195 (+7.0 %); decoder cpu_stream wakeups=660 timeouts=3651, p95 0.025→0.055 ms, user 1537→1523 (−0.9 %, noise); event arm no hang on stream callback/lifecycle/trackchange/music |
| T6 | **Gates, regressions, docs close.** Lane A+B full audio matrix (`api/mix/stream/update/music/mixed/callback`, `audio_demo` loops, OGG/MP3/QOA/WAV/module smoke, 300 s or gate soak where applicable), `basic_shapes`/`batch_check`/`showcase` captures unaffected; host checks; rebuild lane archives and record hashes; update `COMPATIBILITY.md`/docs results; `mkdocs build --strict`; archive evidence; lanes free. | `done` | every gate green/0 diff; underruns/clips 0; archives recorded; docs strict; lanes free | `final-summary.md`, `final/lane{a,b}-*.log`: Lane A+B audio matrix all DONE 0 underruns/clips, peaks 2948/2948 & 1474/1474, music p95 0.051/0.028 ms, lifecycle pass, trackchange DONE, demo loops=2; gates `blend_gate PASS`, `16e3726d…`, `b69830b8…`, showcase `674d6721…` (run 2 exact, run 1 FPS-HUD only); libs `39a659dc…`/`f6dc44f4…`; link audit 0 `ma_*`; CPU fallback builds |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.
- 2026-12-24 — readiness review on `6f4f19066` + libmeaudio `595b84f` + driver `b64`: call-site audit pinned with line numbers, converter rule/unit-test/NaN-risk and GPL-copy warning pinned, `me_asset_upload_desc` synchronous copy confirmed for T4, thread wake/destroy constraints pinned for T5, fixtures + `tools/psp-profile.sh` verified, baseline matrix measured on Lane A (plus Lane B api/mix/stream-callback/profile mix) with 0 underruns/clips; doc commands corrected (`PLATFORM=PLATFORM_PSP`, lane env/PATH, `MODE=stream STREAM_ARM=...`, `audio_demo` hostfs log/93.56 s); evidence `/home/psp/evidence/p9s10/readiness-summary.md`. Status → ready for implementation.
- 2026-12-24 — second-pass readiness check: `PSP_AUDIO_BACKEND=cpu` temp-copy build rc=0 (2,459,972 B); confirmed `me_upload_static:2248` is defensive-only on the ME arm; pinned T3 deterministic-PCM plan (new PSP-only converter header + host/PSP probe, call-site formulas), T4 50× lifecycle harness gap (`MODE=lifecycle` is device cycles only), T5 race/wake-counter caveat, `tools/psp-meaudio-build.sh` link audit, and the COMPATIBILITY.md path (`../libmeaudio/adapters/raylib/`, external repo). Status stays ready.
- 2026-12-24 — implemented T1–T6 (Lane A primary, Lane B final gates), driver `b64` unchanged. `src/platforms/raudio_meaudio_conv.h` exact integer float→S16 (NaN→0, ±Inf ±32767, clamp |v|≤1, ties-even) + `psp-tests/audio_convert_probe` host/PSP (0 mismatches over edges + 2.1M sweep + 5M random host / 40+260,350+300,000 device; NaN old path traps on device, new 0; 19 % faster than `lrintf`); all per-sample sites now use it (`me_f32_to_s16` wrapper, chunk helpers replacing per-frame helpers, mixed tap, static load/update, defensive `me_upload_static`). T3 profiles: stream_cb user 1187→1115 (−6.1 %), stream_proc 1184→1163 (−1.8 %), `lrintf` gone from top. T4: 16-bit Wave direct upload, `RL_MALLOC` for converted paths, bounded 512 KiB `UpdateSound` scratch freed on close; `audio_smoke MODE=loadcycle` 50 cycles PASS delta 0, load_s16 3.431→1.351 ms (−60.6 %), update 6.983→5.715 ms (−18.2 %). T5 event-wake switch `PSP_AUDIO_EVENT_WAKE` (default 0) implemented with sema/timeout fallback + counters; measured negative on both feeder (+7.0 % user) and decoder (−0.9 % noise, p95 0.025→0.055), polling kept. T6: Lane A+B audio matrix all DONE 0 underruns/clips, lanes 2948/1474 peaks, music p95 0.051/0.028 ms, lifecycle/trackchange/loadcycle/demo loops pass; regression gates `blend_gate PASS`, `basic_shapes 16e3726d…`, `batch_check b69830b8…`, showcase `674d6721…` (identical to P7-S9 raw; other run differs only in FPS HUD bytes); final libs Lane A `39a659dc…`, Lane B `f6dc44f4…` (1,765,644/102,802/4,870,076); `PSP_AUDIO_BACKEND=cpu` builds; link audit 0 `ma_*`; `mkdocs build --strict`; evidence `/home/psp/evidence/p9s10/final-summary.md`. Status → Closed.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| converter parity | 0 mismatches vs `lrintf` rule over ≥200k patterns + edges | host 40 edges + 2,087,118 sweep + 5,000,000 random: 0; device 40 + 260,350 + 300,000: 0; NaN→0 (old device path traps); formula vectors hash `0a5a5085` | final |
| audio output | byte-identical deterministic vectors and unchanged sample peaks; 0 underruns/clips | peaks 2948/2948 (update/callback) and 1474/1474 (processor) unchanged; all modes 0 underruns/clips; finite PCM formula parity exact; NaN no longer traps | final |
| update cost | `UpdateMusicStream` p95 not worse than ~0.038 ms and no new spikes | music p95 0.051 ms Lane A (baseline 0.056) / 0.028 ms Lane B, spikes>2ms=1 (baseline 1); `loadcycle` update 6.983→5.715 ms (−18.2 %) | final |
| thread CPU | measurable user-CPU reduction in update/mix/stream profiles or documented negative | stream_cb user 1187→1115 (−6.1 %), stream_proc 1184→1163 (−1.8 %), `lrintf` removed from top; event-wake arms negative (recorded) | final |
| memory | no new steady-state allocation; lifecycle/leak tests pass | `loadcycle` 50 cycles free 765952→765952 delta 0, fail 0; UpdateSound scratch bounded 512 KiB freed on close; BSS +8 B | final |
| gates | `basic_shapes`/`batch_check`/`showcase` captures unchanged | `blend_gate PASS`, `16e3726d…`, `b69830b8…`, showcase `674d6721…` (identical to P7-S9 raw; FPS-digit-only diff on other run); Lane A+B PASS | final |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | `94b79eaf…` | Lane A profiles 5 s @1 kHz | user samples | stream_proc 1184 (`lrintf` 258), stream_cb 1187 (`lrintf` 262), mix 195, music 539 | `t1-prof-*` |
| change | `39a659dc…` | Lane A profiles | user samples | stream_proc 1163 (−1.8 %), stream_cb 1115 (−6.1 %), `lrintf` absent | `t3-prof-*` |
| loadcycle | control→change | Lane A 50 cycles / 4410-frame stereo | ms per call / heap | load_s16 3.431→1.351 (−60.6 %), load_f32 5.925→4.868 (−17.8 %), update 6.983→5.715 (−18.2 %); free 765952→765952 delta 0 | `t4-loadcycle-*` |
| event wake | `PSP_AUDIO_EVENT_WAKE=0→1` | Lane A stream_cb; cpu_stream music | user / wakeups / p95 | feeder 1117→1195 (+7.0 %), wakeups=877 timeouts=2163; decoder p95 0.025→0.055 ms, user 1537→1523, wakeups=660 timeouts=3651 | negative, default 0 (`t5-*`) |
| gates | Lane A `39a659dc…`, Lane B `f6dc44f4…` | audio matrix, blend/basic/batch/showcase | DONE / peaks / captures | all DONE 0 underruns/clips; peaks 2948/2948, 1474/1474; music p95 0.051/0.028; `16e3726d…`, `b69830b8…`, showcase `674d6721…` | `final/lane*`, `final/gate-*` |

## 8. Exit criteria

- [x] Integer float→S16 converter passes parity over random/edge vectors and
      all adapter call sites use it; output is byte-identical on device vectors.
      (Host/device 0 mismatches; NaN→0 defined, old device path trapped; finite
      output formulas hash-exact `0a5a5085`.)
- [x] Measured adapter user-CPU/update/load improvement (or documented negative
      for each attempted item) recorded with control→change→control. (stream_cb
      −6.1 %, stream_proc −1.8 % user; load_s16 −60.6 %, update −18.2 %; event
      wakeups both negative and recorded.)
- [x] Copy/allocation cleanup shows no leak and no behavioral change; event
      wakeups adopted only with measured gain or recorded negative. (50-cycle
      delta 0; event switch default 0.)
- [x] Lane A+B audio matrix, 0 underruns/clips, regression captures and archive
      hashes recorded; docs strict; evidence archived; lanes free.

## 9. Result

Closed 2026-12-24. **T1** baseline/profiles pinned (stream_proc `lrintf` 21.8 % of user, stream_cb
22.1 %; update mode too short for the 5 s sampler). **T2/T3** exact integer float→S16 converter
`src/platforms/raudio_meaudio_conv.h` adopted at every per-sample site (replaces `lrintf` clamp
path; NaN→0, ±Inf→±32767, clamp |v|≤1, ties-even; no float arithmetic). `audio_convert_probe`
host+device 0 mismatches over edges, 2.1M sweep and 5M random (host) / 40+260,350+300,000
(device); formula vectors hash `0a5a5085` old==new; device bench 395,878→320,739 µs/1M (19.0 %
faster). Finding: old `me_f32_to_s16(NaN)` traps (FPU IUV) on device; new returns 0. Chunk helpers
replace per-frame loops; `lrintf` leaves the stream profiles and user drops 6.1 % (stream_cb) /
1.8 % (stream_proc). **T4** 16-bit `Wave` uploads directly (synchronous pool copy), converted
paths use `RL_MALLOC`, `UpdateSound` reuses a bounded 512 KiB scratch freed on close; new
`MODE=loadcycle` 50 cycles PASS delta 0, load_s16 −60.6 %, load_f32 −17.8 %, update −18.2 %.
**T5** event-driven decoder/feeder wakeups implemented behind `PSP_AUDIO_EVENT_WAKE` (default 0)
with sema/timeout fallback and counters: both arms measured worse/neutral (feeder +7.0 % user;
decoder p95 0.025→0.055 ms, user −0.9 % noise), so polling stays the default and the negative is
recorded. **T6** Lane A and Lane B audio matrices all DONE with 0 underruns/clips, peaks
2948/2948 and 1474/1474, music p95 0.051/0.028 ms, lifecycle/trackchange/loadcycle/demo loops
pass; regression gates `blend_gate PASS`, `basic_shapes 16e3726d…`, `batch_check b69830b8…`,
showcase `674d6721…` (byte-identical to P7-S9 raw; another run differs only in FPS HUD bytes);
final libs Lane A `39a659dc…` / Lane B `f6dc44f4…` (text 1,765,644 / data 102,802 / bss
4,870,076; +3,608 text / +8 bss); `PSP_AUDIO_BACKEND=cpu` builds; link audit 0 `ma_*`. No
public API/ABI change; libmeaudio untouched; COMPATIBILITY.md needs no finite-behavior edit
(NaN now defined as 0). Evidence `/home/psp/evidence/p9s10/final-summary.md`, `t1-*`…`t5-*`,
`final/`.

## 10. Follow-ups

- libmeaudio S16e (mixer/stream hot paths) and S16f (codec ceilings/ME timing)
  remain the core-side performance sprints.
- If OGG/MP3/other decoding is still visible on the main CPU for busy/forced
  CPU fallback, profile via Studio and treat as a libmeaudio codec-fallback
  follow-up.
- Event-driven wakeups need a real free-space/completion signal from the ME
  (libmeaudio) to beat 2 ms polling; the app-frame `UpdateMusicStream` signal
  alone cannot replace the timeout. Keep `PSP_AUDIO_EVENT_WAKE=0` until then.
- The converter is ~19 % faster than `lrintf`; further stream-arm CPU wins are
  in application processors/callbacks (`StreamCallback`/`StreamProcessor`/
  `MixedProcessor` dominate the remaining user pool).

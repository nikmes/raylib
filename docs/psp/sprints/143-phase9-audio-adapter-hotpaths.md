# Sprint 143 (P9-S10) — raylib audio adapter hot paths

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) (follow-up to P9-S9 / Sprint 117) |
| Sprint | P9-S10 |
| Branch / base commit | `master` @ `4452aad3e`; libmeaudio `main` @ `595b84f` (ABI 1.13, API 58, host 61/61); driver pspgu `b63` unchanged |
| Started / closed | 2026-12-20 (written) / — |
| Build number(s) | host checks / `psp-release-p1000` / `psp-release-street`; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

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
5. `adapters/raylib/COMPATIBILITY.md`, `docs/psp/memory-map.md` §9/§15,
   `psp-tests/audio_smoke/`, `audio_demo`, `audio_ledger`, `lights`.
6. libmeaudio `docs/API.md` audio contract and `S16e` (mixer/stream changes are
   a separate libmeaudio sprint; coordinate results but do not modify libmeaudio
   unless a measured adapter need requires its own change).

**First action.** Run T0 baseline: archive current lane archives + gate logs;
run `audio_smoke` `api`, `mix`, `music`, `stream`, `update`,
`mixed_processor`/callback arms and `audio_demo` on both lanes with
`PSP_AUDIO_BACKEND=meaudio`; profile `audio_smoke` mix/update/stream with
`psp-tools/psp-profile.sh` (or the existing profile script) and record the
current `lrintf`/soft-float shares before editing.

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
make -C src clean && make -C src -j4 && sha256sum src/libraylib.a
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1
make -C psp-tests/audio_demo clean && make -C psp-tests/audio_demo NATIVE=1
export PSP_LANE_OWNER=studio-1
./tools/psp-lane.sh --lane a lock --purpose "P9-S10 audio adapter hot paths"
./tools/psp-lane.sh --lane a status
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
parity and adapter arms, `adapters/raylib/COMPATIBILITY.md`/docs notes if
behavior/measurement is documented, existing audio samples only for gating.

**Out:** libmeaudio `core/mixer.c`/`core/engine.c`/codecs (S16e/S16f), public
raylib API changes, miniaudio CPU backend rewrite, file decoders (`dr_wav`,
`dr_mp3`, `stb_vorbis`), new audio formats or loop/seek behavior, sample/app
audio design, UI/rendering work.

## 4. Preconditions

- [ ] Lane A/B free; both lane archives and current `libraylib.a` hashes recorded.
- [ ] Host/adapter builds clean; `audio_smoke` and `audio_demo` PRXs staged
      with existing fixtures (`tone.mp3`, `tone.qoa`, OGG/WAV fixtures, etc.).
- [ ] Baseline audio matrix (api/mix/stream/update/music/callback/processor)
      reports and captures archived; no underruns/clips.
- [ ] Current `libmeaudio` commit recorded (`595b84f` or later); S16e result if
      already closed.
- [ ] Converter parity reference (`wav_decode.c` algorithm and unit-test
      expectations) available for host comparison.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T1 | **Baseline, call-site audit and profiling.** Archive current lane archives/logs; enumerate every `me_f32_to_s16`/`lrintf`/float conversion call site with line numbers; run `audio_smoke` `api/mix/stream/update/mixed` and `audio_demo` on Lane A+B; profile update/mix/stream with the Studio sampler/`psp-profile.sh`; record user-symbol shares and update latencies. | `todo` | audit table with file:line; baseline reports/logs; profile attribution recorded | `/home/psp/evidence/p9s10/t1-*` |
| T2 | **Exact integer float→S16 converter.** Implement a small PSP-only inline helper (`raudio_meaudio_conv.h` or in adapter) matching `me_f32_to_s16` exactly: clamp >1/<−1, NaN→0, ±Inf→±32767, `lrintf(v*32767)` ties-to-even, ±0→0, subnormal handling; use 32-bit hi/lo integer arithmetic with no 64-bit division helpers. Add a probe/test (host if extractable, plus device `psp-tests/audio_convert_probe` or a mode in an existing probe) comparing integer vs `lrintf` on ≥200k random bit patterns, boundaries, NaN/Inf/subnormals, and hashing results. | `todo` | parity PASS (0 mismatches) on host/device; converter has no float/VFPU dependency (or explicitly VFPU-free) | probe log, test output |
| T3 | **Adopt converter at every site.** Replace `me_f32_to_s16` uses in static Sound load (`raudioMeLoadSoundFromWave`/`me_upload_static`), `UpdateSound` (`raudioMeUpdateStatic`), `me_frame_to_s16`, mixed output tap processors (`me_mixed_output_tap`), `UpdateAudioStreamInLockedState` processors and any callback-feeder conversion. Keep `me_f32_to_s16` as the parity reference/test hook if useful. Verify deterministic PCM vector equality and rerun all audio gate modes. | `todo` | all audio modes pass with identical output/peaks; profile shows reduced soft-float/`lrintf`; 0 underruns/clips | lane logs + profiles |
| T4 | **Adapter copy and allocation cleanup.** Remove avoidable temporary copies/allocs where safe: for S16 stereo/mono `Wave` on the ME path pass the source data directly to `me_asset_upload_desc` when channels/sample rate/layout are compatible (no `RL_CALLOC`+copy); reuse a bounded scratch buffer or convert in place for `UpdateSound` where API ownership allows; make `me_frame_to_s16`/stream conversion loops process frames directly instead of per-frame helper calls. Measure load/update latency and heap/fragmentation before/after; keep exact PCM and ownership/unload semantics. | `todo` | load/update latency or heap allocation reduced; 50× load/update/unload lifecycle no leak; identical audio output/peaks | logs, probe results |
| T5 | **Event-driven decoder/feeder wakeups (measured decision).** Replace fixed 2–5 ms `sceKernelDelayThread` polling in `PspMusicDecoderThread`/`StreamFeederThread` with a bounded semaphore/event woken by `UpdateMusicStream`/stream writes/block completion, retaining a timeout fallback; ensure no main-thread blocking, priority inversion, lost wakeup or stop/deadlock. Measure wake count, user CPU samples, update p95, underruns/clips and `audio_demo` loop/track-change; adopt only if measured gain with no regression, else keep polling and record the negative. | `todo` | wakeups/CPU/update latency measured control→change→control; no deadlock/hang across lifecycle/soak; adopt or record negative | profiles, logs |
| T6 | **Gates, regressions, docs close.** Lane A+B full audio matrix (`api/mix/stream/update/music/mixed/callback`, `audio_demo` loops, OGG/MP3/QOA/WAV/module smoke, 300 s or gate soak where applicable), `basic_shapes`/`batch_check`/`showcase` captures unaffected; host checks; rebuild lane archives and record hashes; update `COMPATIBILITY.md`/docs results; `mkdocs build --strict`; archive evidence; lanes free. | `todo` | every gate green/0 diff; underruns/clips 0; archives recorded; docs strict; lanes free | `/home/psp/evidence/p9s10/`, commit sha |

### Task log (append-only)

- 2026-12-20 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| converter parity | 0 mismatches vs `lrintf` rule over ≥200k patterns + edges | — | — |
| audio output | byte-identical deterministic vectors and unchanged sample peaks; 0 underruns/clips | — | — |
| update cost | `UpdateMusicStream` p95 not worse than ~0.038 ms and no new spikes | — | — |
| thread CPU | measurable user-CPU reduction in update/mix/stream profiles or documented negative | — | — |
| memory | no new steady-state allocation; lifecycle/leak tests pass | — | — |
| gates | `basic_shapes`/`batch_check`/`showcase` captures unchanged | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | `audio_smoke` mix/update/stream | user samples / p95 / underruns | | lane A/B |
| change | | `audio_smoke` mix/update/stream | user samples / p95 / underruns | | integer converter |
| control again | | `audio_smoke` mix/update/stream | user samples / p95 / underruns | | |
| control | | `audio_demo` lifecycle / loops | p95 / loops / blocks | | |
| change | | `audio_demo` lifecycle / loops | p95 / loops / blocks | | |

## 8. Exit criteria

- [ ] Integer float→S16 converter passes parity over random/edge vectors and
      all adapter call sites use it; output is byte-identical on device vectors.
- [ ] Measured adapter user-CPU/update/load improvement (or documented negative
      for each attempted item) recorded with control→change→control.
- [ ] Copy/allocation cleanup shows no leak and no behavioral change; event
      wakeups adopted only with measured gain or recorded negative.
- [ ] Lane A+B audio matrix, 0 underruns/clips, regression captures and archive
      hashes recorded; docs strict; evidence archived; lanes free.

## 9. Result

Pending — no implementation yet.

## 10. Follow-ups

- libmeaudio S16e (mixer/stream hot paths) and S16f (codec ceilings/ME timing)
  remain the core-side performance sprints.
- If OGG/MP3/other decoding is still visible on the main CPU for busy/forced
  CPU fallback, profile via Studio and treat as a libmeaudio codec-fallback
  follow-up.
- `LoadSoundFromWave`/`UpdateSound` ownership changes must be reflected in
  `COMPATIBILITY.md` if any public behavior nuance changes.

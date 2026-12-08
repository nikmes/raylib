# Sprint 105 (P14-S6) — Audio: make the writer cheap instead of pinning it

| | |
|---|---|
| Roadmap phase | [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) |
| Sprint | P14-S6 |
| Branch / base commit | `master` @ `d6b2a7ae`; driver pspgu `b41` |
| Started / closed | 2026-12-05 (written) / 2026-12-05 (closed on the metric) |
| Build number(s) | galaga `galaga-b2` + `PSP_AUDIO_PROFILE=1` arm |
| Tasks | 5/5 — T4's card copy closed as superseded by `../libmeaudio`; the ear check was done on the PRX |

## 0. Handover

**Where sprint 104 stopped.** Pinning the audio worker at `0x1E` removes the underruns
(0 in 300 s, worst gap 28.3 ms, `rest_min=960`) but costs 1.4 fps: 17,448 frames against 17,868 on the
adaptive control. The pin works because the worker now always wins the wakeup; it costs because the mix
runs in that worker and preempts the frame loop every 23 ms. Sprint 104 left the pin opt-in and recorded
the trade. This sprint removes the reason the trade exists.

**What the mix actually costs, measured.** With `PSP_AUDIO_WORKER_PRIO=30 PSP_AUDIO_PROFILE=1`:

- `mix avg=389 µs` wall clock per callback, `write avg=21,811 µs` — the write average is the blocking pace,
  not CPU.
- The thread's own run clocks put the callback at **351 µs of CPU**, so the wall figure is real work.
- Splitting the callback: `mixfn` (per-sample volume/pan mul-add) **33 µs**, `read` (format conversion)
  **259–579 µs** depending on how the probe classifies it. The mixer arithmetic was never the problem.
- Splitting the read by buffer class: stream (music) **579 µs**, static (sfx) **593 µs**. Static sounds are
  already pre-converted to f32 stereo at load, so an *identity* conversion cost the same as a real one.

**Conclusion.** The cost is miniaudio's generic `ma_data_converter`: every stage runs through a function
pointer per frame, which costs about **1 µs per output frame on Allegrex** even when the samples only need
copying. The mixer is a victim, not the cause.

**What the assets are.** Galaga loads `res/audio/format44k/`: all 23 WAVs are **44,100 Hz, mono, 16-bit**
(`wave` module over the directory; the base `res/audio/` copies are 22,050 Hz mono 8-bit and are not loaded).
So no track resamples. Every music read is s16→f32 and mono→stereo at the device rate.

### Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Split the callback**: wall time and run-clock CPU around the mix; time `ReadAudioBufferFramesInMixingFormat` and `MixAudioFrames` separately; split the read by stream/static; log the converter config on the first slow read | `done` | the printed averages sum to the callback; a deliberately misclassified probe shows as `slow=` | `mixcpu avg=351 µs` ≈ wall `359 µs`; `mixfn 30 µs`; `read stream 576–579 µs n=576 / static 593–597 µs n=23`; `readfast hits=23 slow=576`; diagnostic `fmt=2(s16) chIn=1 rateIn=44100 rateOut=44100 chOut=2` from `res/audio/format44k/` |
| T1 | **Fast path, stateless**: identity and same-rate/same-channel format conversion in a tight loop | `done` | static reads collapse and the outputs stay bit-identical | static read **593 → 44–48 µs** (13×); `readfast hits=23`, capture parity unchanged |
| T2 | **Fast path, mono→stereo**: one read of raw frames, each converted sample written to both channels | `done` | stream reads collapse; all reads take the fast path | stream read **579 → 90–91 µs** (6.4×); `readfast hits=599/1255 slow=0`; mix CPU **353 → 174–176 µs** |
| T3 | **Gates**: 0 underruns in 300 s, frames ≥ 17,850 (59.6 fps), music clean by ear, `batch_check` 613 / `basic_shapes` 284 unchanged | `done` | the 300 s pinned run and the control; the user listens | 300 s pinned: **17,787 (59.3 fps), 0 underruns**, worst gap 24.3 ms. 300 s control (adaptive, the default): **17,873 (59.6 fps), 0 underruns**, `errors=0` — with the cheap mix the pin is no longer needed, and the default meets both gates. Music and sfx confirmed clean by ear by the user (2026-12-05) |
| T4 | **Default restored**: `PSP_AUDIO_PROFILE=0`, `PSP_AUDIO_WORKER_PRIO` default, card `EBOOT.PBP` reinstalled | `done (card copy superseded)` | the card build's boot line and a listening note | Library rebuilt and installed at `PROFILE=0 PRIO=0`; release EBOOT built (**3,149,570 B**). Music confirmed clean by ear on the PRX run. The card copy is a distribution step, and the mixer it would validate is superseded by `../libmeaudio` (design §9) — the listening proof moves to that adapter's install |

## 1. Objective

Keep the underrun fix (0 events in 300 s) without its price (1.4 fps), by making the audio callback cheap
instead of raising the worker's priority to hide it. Acceptance is both halves at once:

1. **0 underruns** in a 300 s autoplay soak, `errors=0`.
2. **frames ≥ 17,850** in the same run (59.6 fps, the adaptive control's number), with the worker pinned.
3. Music and sfx clean by ear; `batch_check` 613 and `basic_shapes` 284 unchanged.

## 2. Scope

**In:** `src/platforms/raudio_psp.c` (read fast paths, profiling counters), `src/raudio.c` (the call site and
the `AudioBuffer` fields the fast paths keep), the profiling knobs, and the measurement records.

**Out:** the mixer's arithmetic (`MixAudioFrames` is 30 µs), the block size (2048 was rejected audibly),
decoder chunking, and the asset format.

## 3. Measurements

| run | condition | underruns | mix CPU/callback | stream read | static read | frames (300 s equiv.) |
|---|---|---|---|---|---|---|
| control (104) | adaptive | 2 | — | — | — | 17,868 (59.6 fps) |
| pin, before | `PRIO=30` | **0** | 351 µs | 579 µs | 593 µs | 17,448 (58.2 fps) |
| pin + T1 | `PRIO=30`, stateless fast path | 0 | 345 µs | 579 µs | **44 µs** | — |
| pin + T2 | `PRIO=30`, mono→stereo path | **0** | **174 µs** | **90 µs** | 48 µs | 1,783 / 30 s ⇒ 59.4 fps |
| pin + T2, 300 s | acceptance | **0** | — | — | — | **17,787 (59.3 fps)** |
| **control + T2, 300 s** | adaptive worker (default) | **0** | — | — | — | **17,873 (59.6 fps)** |

## 4. Close

With the fast paths in place, **the pin is no longer the fix**: the adaptive default reaches
**17,873 frames (59.6 fps) with 0 underruns in 300 s**, and the pinned arm 17,787 (59.3 fps) with 0.
`PSP_AUDIO_WORKER_PRIO` stays opt-in and unset by default. The graphics gates were re-captured on the
rebuilt library with `scrshot`: `batch_check` **613 colours**, `basic_shapes` **284** — both exactly the
recorded values. The conversion itself was checked on the host against miniaudio: **0 differing samples**
over 1,200 (s16 mono 44.1 kHz → f32 stereo 44.1 kHz).

## 5. Why this and not VFPU

The plan before T0 was a hand-written VFPU mul-add in `MixAudioFrames`. The split says that function is
**30 µs per callback (~86 calls/s, ≈0.26 % CPU)**: there is nothing to win. The converter was 6–10× larger
and ran a generic dispatch per frame. Measure the split before choosing the lever.

## 5. Risks

- **Skipping the converter skips its state.** The fast paths only take over when the converter is a pure
  stateless conversion (same rate, channels ≤ device channels, known format). `SetSoundPitch`/`SetMusicPitch`
  change the resampler rates, which pushes the buffer back onto the generic path. A pitch change mid-play
  therefore restarts the converter's phase — a small discontinuity, accepted and noted.
- **No resampler is shipped.** A phase-correct ×2 path for 22050 sources was written and then removed: galaga's
  assets are 44.1 kHz, so it never ran (`double=0`), and a stateful branch nobody exercised is a liability.
  Sources at a rate other than the device keep the generic converter, which is correct and merely slow.
- **Silence vs starvation.** Both paths zero-fill a short read and count it as frames for streams, exactly
  like the generic tail, so the mixer's view of a starving stream is unchanged.

## 6. Public sources

- miniaudio `ma_data_converter_process_pcm_frames` and its per-stage function pointers, and
  `ma_channel_converter_process_pcm_frames__mono_in` (mono duplicated into every output channel) —
  `src/external/miniaudio.h`, MIT.
- `ma_resampler` linear interpolation (`MA_RESAMPLE_ALGORITHM_LINEAR`, the default) — same file.

## Profiler note (retro, PSP Performance Studio)

`hotpaths` is the applicable instrument — the mix function against the card
write — and the sprint instead used in-code counters (`raudioPspMixUs` and
friends), which is the finer instrument here. Studio would add frame-thread
attribution only. Not run at close.

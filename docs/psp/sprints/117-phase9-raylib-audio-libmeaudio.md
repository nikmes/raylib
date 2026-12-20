# Sprint 117 (P9-S9) — raylib audio on libmeaudio

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) |
| Sprint | P9-S9 |
| Branch / base commit | `master` @ `1e6b94ca`; native PSPGU default driver b59 (`ee72a3cab` + follow-ups); libmeaudio `bf5fe10` (ABI 1.7) |
| Started / closed | 2026-12-08 (written) / 2026-12-14 |
| **State** | **closed; ME arm is now the default (2026-12-15)**: `PSP_AUDIO_BACKEND ?= meaudio`, default `libraylib.a` is self-contained (libmeaudio runtime + ME entries merged; lane A `3bafe72d…` after S14b, Street `a0381b93…` pre-S14b); feeder thread restored; 300 s soak 0 underruns; S14b closed (callbacks, processors, mixed output tap, same-process reopen); desktop blocked by the fork `rlgl.h`; `PSP_AUDIO_BACKEND=cpu` remains explicit fallback |
| Build number(s) | driver pspgu b59; library ABI 1.7 |
| Tasks | **7/7 done** (see §4) |

## 0. Handover

**Why this sprint, and where the block stands.** The Media Engine mixer is libmeaudio's work:
[110](110-phase10-media-engine-audio.md) was dropped because that library's design §9 states the fork's
PSP audio path *and* sprint 110 are superseded by it, and "must not leave a second parallel mixer". The
integration is libmeaudio's **R08 — raylib-fork sound adapter** (priority P1, release **0.2**): a
build-time replacement module or maintained minimal patch set against the pinned fork.

As of 2026-12-14 the library side is done: it has a **PSP build on both lanes**, the ME mixer is
byte-identical to CPU, and the public API is frozen at 37 calls / ABI 1.7 (voice, PCM streams,
fences). The **R08 adapter** is libmeaudio S14
(`../libmeaudio/docs/sprints/S14-raylib-adapter.md`) and is in this fork's working tree. The
preconditions were:

1. ~~libmeaudio has a PSP build and a working ME mixer~~ — **done**;
2. the **R08 adapter** exists, with the private mapping and
   `../libmeaudio/adapters/raylib/COMPATIBILITY.md` — **done**;
3. the libmeaudio commit is recorded here — the adapter compiles against *that* commit, not "master".
   Current baseline: `bf5fe10` (post-S16a/S17 docs; library ABI 1.7, host 51/51).

**What the fork looks like today.** `src/raudio.c` (public API, `OnSendAudioDataToDevice`,
`MixAudioFrames`) plus `src/platforms/raudio_psp.c`, a miniaudio custom backend: one `sceAudio` channel at
`PSP_AUDIO_BLOCK_FRAMES` (default 1024), mixing on miniaudio's device worker, two 64-byte-aligned PCM
buffers, cache writeback, `sceAudioOutputPannedBlocking()`. The fork also hosts a **`PspMusicDecoder`
thread** in `raudio_psp.c` that decodes Music ahead of the mixer and feeds miniaudio's sub-buffers via
`UpdateAudioStreamInLockedState`; `PSP_AUDIO_PROFILE` times the mix/write split. Measured cost of the
device path: **~174 µs of mix CPU per callback, 0 underruns over 300 s at ~59.6 fps**
([105](105-phase14-cheap-audio-mix.md)). That number is the cost of what is being replaced, not the
comparison arm — libmeaudio's own CPU mode is the like-for-like baseline.

**What is replaced, and what is kept** (libmeaudio design §9):

| Replaced | Kept in raylib |
|---|---|
| `src/platforms/raudio_psp.c` as a miniaudio custom backend, its device worker and the `PspMusicDecoder` sink | public audio API: `LoadSound`, `PlaySound`, `LoadAudioStream`, `UpdateMusicStream`, … |
| `raudio.c`'s miniaudio device lifecycle, `ma_data_converter`, `ma_convert_frames`, buffer-list mutexes | raylib's own file decoders (the fork uses no `ma_decoder`) |
| `external/miniaudio.h` on the PSP link | the `AudioStream`/`Sound`/`Music` layout (opaque `rAudioBuffer`/`rAudioProcessor` pointers) |

**The mapping** (from libmeaudio design §9 — this sprint implements the raylib side of it):

| Raylib API | Adapter behaviour |
|---|---|
| `InitAudioDevice`, `CloseAudioDevice`, `IsAudioDeviceReady` | context lifecycle, **actual backend reported** (`ME` or `CPU`), errors logged |
| `LoadWave`, `UnloadWave`, `Wave*` | host PCM tooling, not real-time |
| `LoadSound`, `LoadSoundFromWave`, `UnloadSound` | immutable asset + lifetime mapping |
| `PlaySound`, `StopSound`, `PauseSound`, `ResumeSound` | voice commands |
| `SetSoundVolume`, `SetSoundPitch`, `SetSoundPan` | gain/pitch/pan conversion; **raylib's pan convention must be translated and tested** |
| `LoadSoundAlias`, `UnloadSoundAlias` | shared asset, independent voice/control ownership |
| `UpdateSound` | copy-on-write or synchronised replacement; never overwrite ME memory in use |
| `LoadAudioStream`, `UpdateAudioStream`, `IsAudioStreamProcessed` | PCM stream rings; **preserve the backpressure contract** |
| `Music` lifecycle, seek, time, `UpdateMusicStream` | host streaming facade; preserve consumed-vs-audible semantics |
| user stream callbacks and processors | explicit host path, or unsupported **with a diagnostic** — never run an app function pointer on the ME |

**Two decisions this sprint must make explicit, because 110 and the library disagree:**

- **Fallback is a backend chosen at open time**, not a per-block CPU fallback inside the mixer (design §5
  and §7 win; record the departure in this file rather than implementing both). `AUTO` inside the library
  selects ME and does not fall back; the adapter may retry CPU only when the ME never started.
- **The device period is reconciled once**: the library owns the **512-frame** period and the single
  `sceAudio` channel. `PSP_AUDIO_BLOCK_FRAMES` and the fork's device worker are unused on the `meaudio`
  arm; there is no 1024-frame assembly. `SetAudioStreamBufferSizeDefault` maps to the stream ring
  capacity, not the device block.

**Read before acting**, in this order:

1. `../libmeaudio/libmeaudio-design.md` §5 (protocol), §7 (API), §9 (adapters, mapping, acceptance).
2. `../libmeaudio/adapters/raylib/COMPATIBILITY.md` once it exists — the missing-feature list is a
   deliverable of R08, not of this sprint.
3. `src/raudio.c`, `src/platforms/raudio_psp.c`, `src/external/miniaudio.h` — the symbols this sprint
   replaces and the ones that must keep one definition each.
4. This fork's phase 9: [045](045-phase9-enable-raudio.md) (link line), [046](046-phase9-custom-backend.md)
   (channel ownership, buffers), [104](104-phase14-audio-underruns.md)/[105](105-phase14-cheap-audio-mix.md)
   (the numbers to beat), [110](110-phase10-media-engine-audio.md) (dropped — the departure note).

**Hard rules.**

- **The public API does not change.** A game compiles against the fork unchanged: `Sound`, `Music`,
  `AudioStream` and every call keep their signatures and semantics. No new raylib public entry is added
  for the adapter.
- **One definition of each audio symbol.** The adapter must not leave two `PlaySound`s or two device
  openers; the CPU path is compiled out when the adapter is selected, not shadowed.
- **The CPU path stays buildable.** `PSP_AUDIO_BACKEND=cpu` (the explicit fallback) must still build and
  pass its gates, because it is the fallback when ME audio fails at open.
- **No arbitrary app code on the ME.** Stream callbacks and processors are host-side or unsupported with
  a diagnostic; the ME runs the library's mixer only.
- **Audio is never scheduled from video frames.** The backpressure contract decides when a stream is fed.

## 1. Objective

Ship a raylib-psp build whose audio API is backed by libmeaudio's R08 adapter with unchanged public calls,
a reported backend, explicit unsupported coverage, and no regression against the CPU path: 0 underruns over
300 s, frame time unmoved, gates exact, and a recorded compatibility table.

## 2. Scope

**In:** the build-time backend selection, the adapter call sites in `src/raudio.c`, the removal or
redirection of the miniaudio device worker and `PspMusicDecoder` sink on the `meaudio` arm, the mapping
table's behaviour, the block-size reconciliation, the compatibility report, the A/B against the CPU path.

**Out:** libmeaudio itself (its mixer, ME runtime, codecs and API), raylib's decoders, new audio features
(effects, filters), and any change to `Sound`/`Music`/`AudioStream` layout.

## 3. Preconditions

- **Closed/preconditions met:** the library PSP build, ME mixer and S14a API exist; the R08 adapter
  lands in this tree (libmeaudio `bf5fe10`, ABI 1.7) and is recorded in §8.
- Lane A verified on native PSPGU b59; CPU-path gates remain exact (`batch_check` 613,
  `basic_shapes` 284, showcase hashes, P10-S52/S53); 300 s soak 0 underruns. Refreshed Street archive
  built (`b4eb7f90…`); Street re-run blocked by the console left in USB mass-storage mode.
- The pinned fork commit is the adapter's compile target; a newer master is a re-pin decision, not a merge.

## 3b. Realignment (2026-12-08)

- [110](110-phase10-media-engine-audio.md) is **dropped**; this sprint is where ME audio reaches raylib,
  through the library rather than an ad-hoc `MeShared` job list.
- [105](105-phase14-cheap-audio-mix.md) is **closed**: its fast paths stay as the CPU fallback.
- The library's design wins on every disagreement (fallback at open, versioned command ring, ownership
  protocol). Any departure is recorded here.

## 3c. Alignment with libmeaudio S14 (2026-12-14)

- **Split:** libmeaudio S14 produces the R08 adapter, the private `rAudioBuffer` table and
  `../libmeaudio/adapters/raylib/COMPATIBILITY.md`; this sprint selects the arm and runs the fork gates.
- **Channel:** the library owns the single `sceAudio` channel and 512-frame ring; no 1024 assembly.
- **Pan:** raylib linear → equal-power equivalent in the adapter, so centre is 0.5/0.5 per channel.
- **Formats:** f32/u8/S16 → S16 on the main CPU for Sound, Music and AudioStream.
- **Pitch:** raylib 0.1–10 is clamped to the library's 0.25–4.0; logged once.
- **Music sink:** `PspMusicDecoder` is redirected to `me_stream_write` or disabled on the `meaudio` arm;
  it must not keep feeding miniaudio sub-buffers.
- **Fallback:** `AUTO` does not fall back per block; the adapter retries CPU only if the ME never started.

## 3d. Closeout after native PSPGU finish (2026-12-14, closed)

The native PSPGU backend is implemented and is the default (`P10-S52`,
`ee72a3cab`; follow-up `P10-S53`, driver b59). The audio closeout is complete:

- **Clean archive / default switch (2026-12-15):** `tools/psp-meaudio-build.sh` builds the PSP target
  with `PSP_AUDIO_BACKEND=meaudio` in a temporary copy, merges `libmeaudio_api.a`,
  `libmeaudio_mod.a`, `libmeaudio.a`, `libme-core.a` and `libme-core-lib.a` into the
  archive, audits it, and installs `$PSPDEV/psp/lib/libraylib.a` (with the same file
  as `libraylib_meaudio.a` compatibility alias). `src/Makefile` now defaults to
  `PSP_AUDIO_BACKEND ?= meaudio` and performs the same merge; `raudio_meaudio.c`
  keeps references to `meLibOnProcess`/`meLibHandler`, so apps need no extra
  `-lmeaudio*`/`-lme-core*` libraries or `-Wl,-u` flags. Lane A `3bafe72d…` (S14b), Street
  `a0381b93…`; `raudio.o` has 0 defined / 0 undefined `ma_*` in both. Audio tests
  default to the ME arm and link `-lraylib`; `PSP_AUDIO_BACKEND=cpu` builds/links
  the miniaudio fallback. Default build tone verified on both lanes:
  `libmeaudio backend=2`, 865 blocks, 0 underruns, 0 clips.
- **Music feeder restored:** `PspMusicDecoder` is implemented in
  `platforms/raudio_meaudio.c` with a real PSP semaphore; it decodes ahead of the
  main thread and writes via `me_stream_write`. `UpdateMusicStream` p95 dropped
  from 4.51 ms (main-thread decode) to **0.038 ms** on the 300 s soak, matching the
  CPU arm's 0.025 ms. `GetMusicTimePlayed` uses the library stream consumed-frame
  position plus `meStreamBase` (seek offset) so loop/seek timing is accurate.
- **Tests:** `audio_smoke` adds `MODE=pan` (equal-power scope A/B) and `MODE=update`
  (`UpdateSound` stop/fence/replay); `audio_demo` builds/runs with
  the ME arm by default; `PSP_AUDIO_BACKEND=cpu` is the fallback; device tests reset
  between ME sessions.
- **Lane A result (PSP-1000, native PSPGU b59, clean archive `e31f7306…`):**
  `api` 258 blocks/8 startup underruns/0 clips (`UpdateSound done`, alias valid);
  `pan` `-1 6553/0`, `-0.5 4919/1625`, `0 3276/3276`, `+0.5 1625/4918`,
  `+1 0/6553`, 108 blocks 0 underruns; `update` before=1 applied=0 replay=1
  stopped=0, 130 blocks 0 underruns; `stream` 434 writes/444,416 frames, 868 blocks
  0 underruns; `music` p95 0.036 ms, time 5.04/6.00, 478 writes, 1064 blocks
  0 underruns; `audio_demo` tone.mp3 two loops 243 frames, 192 writes/188,160
  frames, 352 blocks 0 underruns; 300 s `musicmix` 26,423 blocks, 0 underruns,
  0 clips, p95 0.038 ms max 0.311 ms, 13,060 writes/13,342,640 frames, 60 fps.
- **CPU arm / Street:** CPU arm miniaudio lifecycle 10/10 (heap 782,336 constant),
  CPU musicmix 1800 frames p95 0.025 ms 0 underruns. Prior-archive Street
  (E1000) evidence: `api` 230 blocks/5 startup, identical pan peaks, `update` 93
  blocks, `stream` 433 writes/443,392 frames 0 underruns, `audio_demo` 214
  frames/350 blocks 0 underruns, 300 s `musicmix` 26,258 blocks 0 underruns/0 clips
  (p95 2.92 ms before the feeder fix). The refreshed Street archive was built and
  audited; the new-archive Street re-run is blocked because the console was left in
  USB mass-storage mode by the P10-S54 manual test.
- **Gates:** graphics gates remain exact (`284/613` byte-identical, native default,
  P10-S52/S53); the audio arm touches no draw/VRAM path and adds no VRAM.
- **Residual limits:** desktop remains blocked by the committed fork `rlgl.h`
  issue (graphics); `meaudio` supports same-process close/reopen via ABI 1.8 (cross-process reset still required); stream callbacks/processors
  are refused with a diagnostic. The ME arm is the default; the miniaudio CPU arm
  is an explicit fallback (`PSP_AUDIO_BACKEND=cpu`).


## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Dependency check.** libmeaudio PSP build, mixer, R08 adapter, pinned commit; the adapter's COMPATIBILITY.md read and summarised | **done** | artifacts exist; commit recorded (`bf5fe10`, ABI 1.7, `COMPATIBILITY.md`) | §8 |
| T1 | **Backend selection.** `PSP_AUDIO_BACKEND=meaudio|cpu` (`meaudio` = libmeaudio, now default; `cpu` = miniaudio fallback), one definition per symbol, miniaudio leaves the link on the meaudio arm, CPU arm still builds | done | both arms build; default `libraylib.a` self-contained with merged libmeaudio runtime/entries; meaudio `raudio.o` 0/0 `ma_*`; clean archive script; lane A `3bafe72d…` after S14b (pre-S14b `9c67c58a…`), Street `a0381b93…`; default tone backend=2, 0 underruns | §6 |
| T2 | **Sound mapping.** Load/play/stop/pause/resume/volume/pitch/pan, multi-instance voices, `UpdateSound` replacement; equal-power pan translation tested against the CPU arm | done | `api` matrix passes; `MODE=pan` hardware scope peaks match equal-power on both lanes; `MODE=update` before=1 applied=0 replay=1 stopped=0, 0 underruns | §6 |
| T3 | **Streams and Music.** f32/u8/S16→S16, `AudioStream` rings with backpressure, `IsAudioStreamProcessed`, Music seek/time; redirect `PspMusicDecoder` to `me_stream_write` | done | feeder thread restored (semaphore + `me_stream_write`); `UpdateMusicStream` p95 0.038 ms; `audio_demo` loops 243 frames 0 underruns; `music` p95 0.036 ms/1064 blocks; seek/time via stream position | §6 |
| T4 | **Channel ownership.** Library owns `sceAudio` at 512; remove the fork device worker from the `meaudio` arm; no 1024 assembly | done | no underrun at the seam; no `sceAudio` in the adapter | §4.1 |
| T5 | **Unsupported surface.** User callbacks/processors: host path or diagnostic; the list is written into this fork's docs as well as the adapter's | done | calls log once; compatibility rows done; fork phase index updated | §6 |
| T6 | **Gates and A/B.** CPU vs ME arm: 613/284/hashes, galaga by ear, 300 s soak, 10× init/close drift, frame time, audio_demo, pan A/B, UpdateSound | done | lane A native PSPGU: all smoke modes/audio_demo/300 s soak 0 playback underruns, 60 fps, p95 0.038 ms; CPU lifecycle 10/10 drift 0, CPU musicmix p95 0.025 ms; graphics gates 284/613 from P10-S52/S53 untouched | §6 |
| T7 | **Close.** Numbers, backend report, re-pin note, phase 9 index and memory-map open question 6 updated | done | phase index + memory map + mkdocs nav updated; S14/117 docs agree; local commits | §8 |

### 4.1 The block-size seam — decided

**The library owns the channel at 512 frames.** On the `meaudio` arm:

- The library's output thread owns the single `sceAudio` channel and its 3 × 512 stereo S16 ring.
- The fork's device worker and `PSP_AUDIO_BLOCK_FRAMES` are compiled out; no 1024-frame assembly exists.
- `SetAudioStreamBufferSizeDefault` selects the **stream ring capacity** (1024..32768 frames), not the
  device block. It is read before the first stream and ignored afterwards with a warning.

This is the first shape from the original review and is fixed, not a preference. The second shape is
not implemented.

## 5. Budgets

- Underruns: 0 over 300 s pinned, same load as [105](105-phase14-cheap-audio-mix.md).
- Lifecycle: 10 init/close loops with zero heap drift and no failure to re-open (phase 9's standard).
- Frame time: not worse than the CPU arm outside its spread; the audio worker must not preempt the frame.
- ME headroom: reported from the library's telemetry, not estimated.
- Gates: 613 / 284 / hashes exact; no new VRAM.

## 5b. Profiler plan (PSP Performance Studio)

- **Frame CPU:** the audio worker must not appear as a frame preemption source; `hotpaths` unchanged
  against the CPU arm.
- **Underruns:** the library's own telemetry is the number; the profiler records the frame median/p95
  around it so a starved frame and a starved stream are distinguishable.
- **GE:** unmoved — no draw, no list word, no texture changes in this sprint.
- **Load:** the asset upload path is the library's; record where decoding actually happens (host) rather
  than assuming.

## 6. Measurements

| # | Arm | Backend | Underruns / 300 s | Frame med/p95 | Mix CPU | Gates | Compat |
|---|---|---|---|---|---|---|---|
| 0 | CPU path (explicit fallback via `PSP_AUDIO_BACKEND=cpu`) | miniaudio | 0 | 60 fps; musicmix UpdateMusicStream p95 0.025 ms (1800 frames) | ~174 µs/cb | 613 / 284 / hashes | full |
| 1 | ME arm (lane A, PSP-1000, native PSPGU b59, archive `e31f7306…`) | libmeaudio ME (backend=2) | **0** (300 s `musicmix`: 26,423 blocks, 13,060 stream writes / 13,342,640 frames; api 8 startup only) | 60 fps; UpdateMusicStream p95 **0.038 ms**, max 0.311 ms | library telemetry (ME load unavailable) | graphics gates untouched (P10-S52/S53 284/613 byte-identical); no VRAM added | listed |
| 2 | CPU fallback of the library | libmeaudio CPU | — (not separately run this pass; library CPU parity in S14a) | — | — | — | listed |
| 3 | lifecycle loop, CPU arm | miniaudio | — | — | — | 10× init/close, heap 782,336 constant, drift 0 | — |
| 4 | ME arm (Street, E1000) | libmeaudio ME | prior archive: 26,258 blocks / 0 underruns / 0 clips; refreshed archive built (`b4eb7f90…`) but lane B left in USB mass storage after P10-S54 | 60 fps; prior p95 2.92 ms (main-thread decode before feeder fix) | — | — | listed |

Audio smoke details (lane A new archive): `api` 258 blocks/8 startup/0 clips;
`pan` 108 blocks/0 underruns (`-1 6553/0`, `-0.5 4919/1625`, `0 3276/3276`,
`+0.5 1625/4918`, `+1 0/6553`); `update` 130 blocks/0 underruns; `stream` 434
writes/444,416 frames, 868 blocks/0 underruns; `music` p95 0.036 ms, time
5.04/6.00, 1064 blocks/0 underruns; `audio_demo` tone.mp3 two loops 243 frames,
192 writes/188,160 frames, 352 blocks/0 underruns. CPU arm: lifecycle 10/10.
The default `libraylib.a` now merges libmeaudio and runs this ME arm on both lanes; `PSP_AUDIO_BACKEND=cpu` remains buildable as the miniaudio fallback.

## 7. Exit criteria

- The public audio calls are unchanged and the game compiles against the fork with no source edits.
- Backend is reported (`ME`/`CPU`) and the unsupported list is documented in both repositories.
- 0 underruns over 300 s, lifecycle drift 0, frame time not worse, gates exact.
- The block-size decision and the channel owner are written down.
- The libmeaudio commit is recorded; docs strict; commit and push.

## 8. Result

**Closed 2026-12-14.** Raylib's public audio API runs on libmeaudio's ME mixer through the
`PSP_AUDIO_BACKEND=meaudio` adapter with no public header changes and no miniaudio runtime in
the default `libraylib.a` (merged runtime/entries; lane A `3bafe72d…` S14b, Street `a0381b93…` pre-S14b;
`raudio.o` 0 defined / 0 undefined `ma_*`; same archive aliased as `libraylib_meaudio.a`). The baseline is libmeaudio `bf5fe10` (ABI 1.7, host 51/51), native PSPGU default driver
b59. `PspMusicDecoder` is restored as a real feeder thread writing `me_stream_write` under a PSP
semaphore; `UpdateMusicStream` p95 is 0.038 ms in the 300 s soak (was 4.51 ms with main-thread
decode; CPU arm 0.025 ms). `GetMusicTimePlayed` uses the stream's consumed-frame position plus the
seek base, so loop/seek timing is exact (`audio_demo` loops at t=0.02 s).

Lane A (PSP-1000, native PSPGU b59): `api` 258 blocks/8 startup/0 clips; `pan` hardware scope peaks
`-1 6553/0`, `-0.5 4919/1625`, `0 3276/3276`, `+0.5 1625/4918`, `+1 0/6553`; `update` 130 blocks
0 underruns; `stream` 434 writes/444,416 frames, 868 blocks 0 underruns; `music` p95 0.036 ms,
time 5.04/6.00, 1064 blocks 0 underruns; `audio_demo` tone.mp3 two loops 243 frames, 192 writes/
188,160 frames, 352 blocks 0 underruns; 300 s `musicmix` 26,423 blocks, 0 underruns, 0 clips, p95
0.038 ms max 0.311 ms, 13,060 writes/13,342,640 frames, 60 fps. CPU arm miniaudio lifecycle 10/10
with constant heap; CPU musicmix p95 0.025 ms, 0 underruns. Prior-archive Street (E1000) evidence
recorded in §6 (0 underruns, 26,258 blocks over 300 s, identical pan peaks, `audio_demo` 214
frames); its refreshed archive was built and audited, but the console was left in USB mass-storage
mode by the P10-S54 manual test so the new-archive Street re-run is blocked/not re-measured.

Residual limits: desktop remains blocked by the committed fork `rlgl.h` (`RLPSP_FLUSH`/`rlglData`),
which is graphics work; the `meaudio` arm supports same-process close/reopen via ABI 1.8 (cross-process reset still required); stream callbacks/processors are supported through host-side paths in S14b. **Default switch (2026-12-15):** `src/Makefile` now defaults to
`PSP_AUDIO_BACKEND ?= meaudio`; default `libraylib.a` is self-contained (libmeaudio runtime and ME
entry points merged), audio tests default to the ME arm and link `-lraylib`, and both lanes boot the
default build with `libmeaudio backend=2`, 865 blocks, 0 underruns. `PSP_AUDIO_BACKEND=cpu` remains the
explicit miniaudio fallback. Street's full audio suite was verified on the prior archive; the merged
default was verified by default tone on both lanes.

## 9. Follow-ups

- The `meaudio` arm is now the default; decide whether to delete the fork's miniaudio
  PSP fallback once the one-session-per-boot and callback/processor limits are accepted
  or revisited.
- Desktop raylib remains blocked by the fork `rlgl.h` `RLPSP_FLUSH`/`rlglData` fields
  (graphics-side, not the adapter).
- Re-run the full Street audio suite on the merged default archive (`a0381b93…`)
  when convenient; prior full-suite Street numbers remain recorded in §6 and the
  default boot/tone is verified on both lanes.
- `UpdateSound`/`pan` are now covered by `audio_smoke MODE=update|pan`; keep those
  modes in device regression so the mapping cannot drift.
- The same adapter is what METracker's audio uses; a change in the mapping must be
  agreed in libmeaudio, not patched here.
- **S14b follow-up (closed 2026-12-17):** `../libmeaudio/docs/sprints/S14b-raylib-audio-compat.md`
  implements the compatibility gaps: stream callbacks (host `stream_feeder`),
  stream and mixed processors (library output tap `me_audio_set_output_tap`), and
  same-process `CloseAudioDevice`→`InitAudioDevice` reopen (ABI 1.8 ME park/ready
  handshake; cross-process reset still required). Lane A evidence: `audio_smoke`
  stream callback/processor peaks, `me_session` 10 cycles ME/CPU, three sample
  apps; `audio_demo` completed two full loops (`loops=2 frames=11160 length=93.56`,
  16,124 blocks, 0 underruns/0 clips); Lane B was not retested in S14b. Default lane A archive hash
  `3bafe72d…`.
- **S15j follow-up (closed 2026-12-17, Lane A verified; Lane B not tested):**
  `../libmeaudio/docs/sprints/S15j-xm-mod-sequencer.md` adds ABI 1.10
  `me_seq_pause`/`me_seq_set_loop` and routes XM/MOD `Music` on the `meaudio` arm
  through the library sequencer (`path=me_seq`, one-module policy, no jar context,
  no `AudioBuffer`/`me_stream` feeder; `raudio.c` + `raudio_meaudio.c`). Lane A
  `module_playing` XM and MOD: 600 frames, 60 fps, 0 underruns, one-module
  rejection, pause freeze/resume; `me_seq_pause` ME/CPU pass; library regressions
  unchanged; host 57/57. `PSP_AUDIO_BACKEND=cpu` source path is unchanged and was
  not rerun in S15j. Seek and per-Music volume/pan/pitch are unsupported for the
  sequencer path and log once; time length/played are Partial.
  - **Lane B / CPU-arm follow-up (2026-12-17):** the S15j sample pair and
    `me_seq_pause` reran on Lane B (Street): XM/MOD 600 frames/60 fps/0
    underruns, ME/CPU pause harness pass (`491`/`503` blocks); the
    `PSP_AUDIO_BACKEND=cpu` control sample built in a temporary jar archive and
    ran on Lane B (`fmt=xm path=cpu_jar`, `second_valid=1`, 600 frames at
    59 fps, one startup underrun); METracker rebuilt with the current archive
    (needs `-lpspmath` for `vfpu_sincos`) and ran on Lane B with
    `host0:/mod.mod` (`open=0 load=0 start=0 backend=2`).
  - **Lane A rerun (2026-12-17):** the same follow-up PRXs ran on PSP-1000:
    `me_seq_pause` ME 492 / CPU 503 blocks (0 underruns), XM/MOD samples 600
    frames/60 fps/0 underruns, CPU-arm control 60 fps `path=cpu_jar`
    (callbacks 0 underruns), METracker `open=0 load=0 start=0 backend=2`
    (screenshot hash `29710e71`).
- **S15p follow-up (closed 2026-12-17, Lane A verified; Lane B not tested):**
  `../libmeaudio/docs/sprints/S15p-sequencer-transport.md` adds exact module
  duration, row-granular seek, and per-module gain/pan via ABI 1.11 descriptor
  reserved words. The raylib module path now maps `GetMusicTimeLength`
  (exact), `SeekMusicStream` (row granular), `SetMusicVolume`/`SetMusicPan`
  (sequencer output only); `SetMusicPitch` remains unsupported. New
  `module_transport` sample XM/MOD: 300 frames 60 fps, 0 underruns, exact
  lengths 62.021/144.167 s, seek/time progression, no volume/pan warnings;
  existing module_playing/module/harness regressions unchanged.
- **S15q follow-up (closed 2026-12-18, Lane A verified; Lane B not tested):**
  `../libmeaudio/docs/sprints/S15q-module-pitch-resampler.md` adds the bounded
  Q16.16 output resampler, ABI 1.12 pitch word, and raylib `SetMusicPitch`
  (0.25–4.0) plus pitch-scaled media-time `GetMusicTimePlayed`. New
  `module_pitch` sample XM/MOD: 300 frames 60 fps, 0 underruns, lengths
  62.021/144.167 s, 1.5× media-time during pitch 1.5 then 1.0× after restore;
  `me_seq_pitch` ME/CPU unity and pitch-1.5 hashes identical (`7756d219`/
  `993ea5b7` XM, `ec55beff`/`5739d51d` MOD); regressions at unity unchanged.
- **S15n follow-up (closed 2026-12-18, Lane A verified; Lane B not tested):**
  `../libmeaudio/docs/sprints/S15n-raylib-music-matrix.md` routes raylib Music
  through one logged path and adds `PSP_MUSIC_BACKEND=auto|me_offload|cpu_stream`
  (`src/Makefile`, `-DPSP_MUSIC_BACKEND_MODE=0|1|2`).
  - MP3 and QOA now use libmeaudio `me_music` on the ME backend (`path=me_music
    codec=libmad|qoa`): file or caller memory source (no copy), 4 KiB
    validator/pending staging (`host/music_input.h`), one read+write attempt per
    `UpdateMusicStream`, 4-chunk prefill on Play, metadata-only load scan.
  - OGG stays `path=cpu_stream codec=cpu reason=cap` until S15l; WAV/FLAC stay
    `cpu_stream`; modules remain `me_seq`; `me_offload` rejects unavailable
    formats (`path=unsupported reason=cap|busy`). One `me_music` slot: a second
    compressed Music falls back to `cpu_stream reason=busy` in auto.
  - Matrix on Lane A (default archive `133e05d8…`): MP3/QOA 600 frames 60 fps
    0 underruns/0 clips, blocks 1043, writes 0; OGG 477 writes/487,832 frames;
    WAV 477 writes/488,104 frames; XM `me_seq` length 62.021, blocks 871;
    natural end (`EOF_TEST=1`) `ended=1 playing=0`; trackchange/lifecycle pass.
    Forced `cpu_stream` MP3 `reason=forced`; forced `me_offload` MP3 valid and
    second MP3/OGG rejected. Default archive restored after forced builds.
  - Residuals: `me_music` seek unsupported (logs once), loop is adapter reset,
    played time one-block lag, 44.1 kHz fixtures only; Lane B not tested.

### S15n Lane B regression and pins (2026-12-18)

- **Pinned commits:** libmeaudio `25d1be0` (S15h–S15q + S15n docs), raylib-psp
  `d28645ac` (S15n adapter + fixes). Default archives from the clean worktree:
  Lane A `bc92df49…`, Lane B (Street) `c90400f0…`, both self-contained ME arm
  with 0 `ma_*` symbols. The S15n regression run used `e7caa58`/`7e14639` with
  archives `60422631…`/`f1cf817b…`.
- **Lane B (Street, E1000) results:** MP3/QOA `path=me_music` 600 frames 60 fps
  0 underruns/0 clips blocks 1040 (second compressed `cpu_stream reason=busy`);
  OGG `cpu_stream reason=cap` blocks 1054; WAV `cpu_stream` blocks 1041;
  `musicmix` 1004; natural-end MP3 `ended=1 playing=0` blocks 1472; trackchange
  792; lifecycle 10/10 cycles pass; stream update/callback/processor 0
  underruns; XM/MOD `path=me_seq` module_playing/transport/pitch 0 underruns,
  exact lengths 62.021/144.167; sample apps (`stream_callback`, `stream_effects`,
  `mixed_processor`, `sound_loading`, `sound_multi`, `music_stream`,
  `raw_stream`, `audio_demo`) 0 underruns; library harnesses `me_music_me`
  `e58b1526…` / `_qoa` `42f261cd…` `match=1`, `me_seq_pause`/`transport`/`pitch`
  ME/CPU pass, `me_wav_stream` 441,000 frames 0 underruns, `me_session` ME+CPU
  pass=1 10 cycles. Evidence:
  `/home/psp/evidence/libmeaudio/2026-12-18/lane-b-regression/`.
- **Build note:** the `src/Makefile` street branch now selects
  `build/psp-release-street/libs/libmeaudio` (fixed in `d28645ac`, which also
  guards invalid-Music `GetMusicTimeLength`/`GetMusicTimePlayed` against
  `sampleRate == 0`). The device rerun of the guard is still pending.
- **Found follow-up:** sample apps without `resources/` fixtures trap in
  `GetMusicTimeLength` because raylib divides by `sampleRate` 0 for an invalid
  `Music`; a guard would make invalid-Music calls safe on PSP.

- **S15l follow-up (closed 2026-12-19, Lane A + Street verified):**
  `../libmeaudio/docs/sprints/S15l-ogg-tremor-playback.md` enables OGG Vorbis
  codec id 3 through `me_music_*` (`ME_MUSIC_CAP_OGG`, mask `0x7`) using the
  pinned Tremor `820fb323…` + minimal libogg `06a5e026…` subset, streaming
  `ogg_decode` bridge, static allocator and extended `music_input` Ogg
  validation. No raylib source change was needed for the capability-driven
  path: `audio_smoke MODE=music MUSIC=/p9s4_target.ogg` on Lane A and Street logs
  `AUDIO: music fmt=ogg path=me_music codec=tremor`, `length=6.000`, 600 frames
  60 fps, 0 underruns/0 clips (blocks 1062/1052); a second concurrent OGG load
  logs `path=cpu_stream reason=busy`. Libraries/archives: clean raylib
  `3a51103b1` + current libmeaudio worktree; Lane A `be7dfb33…`, Street
  `f3fc1998…`. Evidence: `/home/psp/evidence/libmeaudio/2026-12-19/s15l/`.

- **S15r integration closeout (closed 2026-12-19, Lane A + Lane B):**
  `../libmeaudio/docs/sprints/S15r-raylib-integration-closeout.md` adds lane
  CMake presets (`psp-release-p1000`/`psp-release-street`), commits/pins
  libmeaudio `201da863` + raylib-psp `05a308bd4`, and rebuilds clean-worktree
  default archives (Lane A `b3bd2c14…`, Lane B `64becd65…`, 0 `ma_*` symbols).
  Pinned smoke on both lanes: OGG `path=me_music codec=tremor`, MP3
  `codec=libmad`, QOA `codec=qoa`, WAV `path=cpu_stream`, XM `path=me_seq`
  (one-module rejection), lifecycle 10/10, all 0 underruns/0 clips. Accepted
  limits remain documented in `COMPATIBILITY.md`; libmeaudio has no remote
  configured (push blocked). Evidence:
  `/home/psp/evidence/libmeaudio/2026-12-19/s15r/`.


- **S16b dynamic pool and static-Sound memory (closed 2026-12-19, Lane A + Lane B):**
  `../libmeaudio/docs/sprints/S16b-pool-and-raylib-memory.md` moves the sample
  pool out of the wire arena into a runtime block: ABI 1.13 has a 2 MiB fixed
  control arena (`ME_ABI_ARENA_BYTES=2,097,152`) and `me_audio_config.pool_bytes`
  (default 1 MiB, max 4 MiB, 64-byte aligned). The adapter adds
  `SetAudioPoolSize(bytes)` and `PSP_AUDIO_ME_POOL_KB` (default 1024), logs
  `AUDIO: libmeaudio pool=%u KiB`, uploads static Sounds directly to S16 with
  mono preserved and no retained stereo float `AudioBuffer->data`, shares asset
  groups for aliases, and re-uploads the group on `UpdateSound` (full-frame
  required). WAV Music remains `cpu_stream`.
  - Lane A archive `9fd57e9d18214d7e7b88ae9bc4bee9c5795080ea1633b61c0b72593c7b016360`,
    Lane B `8b6e245026a6526e113a239d52e352d3810e01ffdf74930922a2b0a283078419`
    (0 `ma_*` in `raudio.o`, ME symbols present).
  - Smoke: Lane A `audio_smoke` lifecycle 10/10, api/update/music/musicmix
    0 underruns/0 clips; Lane B lifecycle, music and module XM `path=me_seq`
    0/0; Galaga Lane A `pool=4096 KiB`, 17 sounds + 6 tracks, 0 upload/stream
    failures, 60 fps, heapFree 5,848,064, boot RAM free 6,257,664. Evidence:
    `/home/psp/evidence/libmeaudio/2026-12-19/s16b/`.


- **S15t WAV Music on ME codec id 4 (closed 2026-12-19, Lane A + Lane B):**
  `../libmeaudio/docs/sprints/S15t-raylib-wav-music.md` wires the S15s WAV codec
  into raylib `Music`. `.wav` selects `me_music` (`ME_MUSIC_CAP_WAV`); the host
  probes RIFF/WAVE via `music_wav` and feeds only `data` payload bytes with
  descriptor `reserved[0]=wav_format`, `reserved[1]=block_align`; short source
  is malformed and rewind seeks to `data_offset`. Logs
  `AUDIO: music fmt=wav path=me_music codec=wav`; busy/cap cases fall back
  explicitly to `cpu_stream`. Lane A + Street `audio_smoke MODE=music
  MUSIC=/p9s4_sound.wav`: length 3.000, 600 frames 60 fps, 0 underruns/0 clips;
  OGG regression 0/0. Archives Lane A `69fa2a4f…`, Lane B `957f4097…`;
  evidence `/home/psp/evidence/libmeaudio/2026-12-19/s15t/`.

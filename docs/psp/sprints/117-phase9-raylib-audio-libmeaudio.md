# Sprint 117 (P9-S9) — raylib audio on libmeaudio

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) |
| Sprint | P9-S9 |
| Branch / base commit | `master` @ `1e6b94ca`; driver pspgu `b45` (`09356e90…`) |
| Started / closed | 2026-12-08 (written) / — |
| **State** | **unblocked 2026-12-14**: library PSP build, ME mixer and S14a voice/stream API exist; the adapter is libmeaudio S14 (R08), pending |
| Build number(s) | library only if the adapter lands in-tree; the DSP backend is libmeaudio's |
| Tasks | 0/7 — ready to start when the S14 adapter lands |

## 0. Handover

**Why this sprint, and where the block stands.** The Media Engine mixer is libmeaudio's work:
[110](110-phase10-media-engine-audio.md) was dropped because that library's design §9 states the fork's
PSP audio path *and* sprint 110 are superseded by it, and "must not leave a second parallel mixer". The
integration is libmeaudio's **R08 — raylib-fork sound adapter** (priority P1, release **0.2**): a
build-time replacement module or maintained minimal patch set against the pinned fork.

As of 2026-12-14 the library side is done: it has a **PSP build on both lanes**, the ME mixer is
byte-identical to CPU, and the public API is frozen at 37 calls / ABI 1.5 (voice, PCM streams,
fences). What does not exist yet is the **R08 adapter itself** — libmeaudio S14
(`../libmeaudio/docs/sprints/S14-raylib-adapter.md`). So this sprint is no longer blocked on the
library; it starts when S14 lands, and must not start before:

1. ~~libmeaudio has a PSP build and a working ME mixer~~ — **done**;
2. the **R08 adapter** exists, with the private mapping and
   `../libmeaudio/adapters/raylib/COMPATIBILITY.md`;
3. the libmeaudio commit is recorded here — the adapter compiles against *that* commit, not "master".
   Current baseline: `bf3fbf1` (S16 umbrella).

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
- **The CPU path stays buildable.** `PSP_AUDIO_BACKEND=cpu` (the current default) must still build and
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

- **Unblocked** on the library: PSP build, ME mixer and the S14a voice/stream API exist. The pending
  artifact is the R08 adapter (libmeaudio S14). Record its commit in §8 when it lands.
- Lane A free; driver `b45`; the CPU path at `1e6b94ca` passes its gates: `batch_check` 613,
  `basic_shapes` 284, showcase hashes, galaga audio by ear, 0 underruns/300 s.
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

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Dependency check.** libmeaudio PSP build, mixer, R08 adapter, pinned commit; the adapter's COMPATIBILITY.md read and summarised | **library side done**; adapter pending (S14); record `bf3fbf1` now, update at start | artifacts exist; commit recorded | §8 |
| T1 | **Backend selection.** `PSP_AUDIO_BACKEND=meaudio|cpu` (`cpu` = the fork's miniaudio path, `meaudio` = the library), one definition per symbol, miniaudio leaves the link on the meaudio arm, CPU arm still builds | done | both arms build/run; meaudio `raudio.o` and archive have 0 defined / 0 undefined `ma_*` | §6 |
| T2 | **Sound mapping.** Load/play/stop/pause/resume/volume/pitch/pan, multi-instance voices, `UpdateSound` replacement; equal-power pan translation tested against the CPU arm | done (pan analytical) | `api` matrix passes; pan table exact by construction; hardware PCM A/B pending | §6 |
| T3 | **Streams and Music.** f32/u8/S16→S16, `AudioStream` rings with backpressure, `IsAudioStreamProcessed`, Music seek/time; redirect `PspMusicDecoder` to `me_stream_write` | done | stream/music pass; 300 s 0 underruns; seek resets the ring | §6 |
| T4 | **Channel ownership.** Library owns `sceAudio` at 512; remove the fork device worker from the `meaudio` arm; no 1024 assembly | done | no underrun at the seam; no `sceAudio` in the adapter | §4.1 |
| T5 | **Unsupported surface.** User callbacks/processors: host path or diagnostic; the list is written into this fork's docs as well as the adapter's | partial | calls log once; compatibility rows done; fork phase index updated | §6 |
| T6 | **Gates and A/B.** CPU vs ME arm: 613/284/hashes, galaga by ear, 300 s soak, 10× init/close drift, frame time | partial | audio 300 s 0 underruns both lanes; CPU lifecycle 10/10; meaudio one-session deviation; graphics gates/frame time pending | §6 |
| T7 | **Close.** Numbers, backend report, re-pin note, phase 9 index and memory-map open question 6 updated | partial | phase index + memory map updated; local commits; push pending | §8 |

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
| 0 | CPU path (current) | miniaudio | 0 | reference | ~174 µs/cb | 613 / 284 / hashes | full |
| 1 | ME arm | libmeaudio ME | | | library telemetry | | listed |
| 2 | CPU fallback of the library | libmeaudio CPU | | | | | listed |
| 3 | lifecycle loop, both arms | | — | — | — | 10× init/close, drift 0 | — |

Any arm that fails a gate is recorded with its failure; the CPU path remains the shipped default until
the ME arm passes all of them.

## 7. Exit criteria

- The public audio calls are unchanged and the game compiles against the fork with no source edits.
- Backend is reported (`ME`/`CPU`) and the unsupported list is documented in both repositories.
- 0 underruns over 300 s, lifecycle drift 0, frame time not worse, gates exact.
- The block-size decision and the channel owner are written down.
- The libmeaudio commit is recorded; docs strict; commit and push.

## 8. Result

**Unblocked 2026-12-14; adapter implemented on Street.** The library side is complete: PSP build
on both lanes, ME=CPU PCM parity, 37-call API at ABI 1.5 (voice, streams, fences), S16 layout
(`bf3fbf1`). The `meaudio` arm opens the library, owns the channel, maps Sound/voices,
aliases/`UpdateSound`, AudioStream and Music, refuses callbacks/processors with a warning, and the
library now publishes idle silence (one-shot Sounds end with 0 underruns).

Street evidence: `sound` 0 underruns, `api` 2 startup, `stream` 0, `musicmix` 0 (time 5.03/6.00);
300 s musicmix: 26,028 blocks, 0 underruns, 0 clips. PSP-1000 300 s musicmix (final no-miniaudio build): 26,094 blocks, 0 underruns, 0 clips.
CPU arm (miniaudio) lifecycle 10/10. The meaudio arm is one session per boot by design. Desktop is
blocked by the committed `rlgl.h` at HEAD (`RLPSP_FLUSH`/`rlglData`); a clean `git archive` build reproduces it, so it is graphics work, not the audio adapter. The CPU
path remains the shipped default until the desktop check is unblocked.

## 9. Follow-ups

- If the adapter proves stable, the miniaudio backend is deleted from the fork's PSP build rather than
  kept behind a flag; a dead fallback is worse than none.
- `UpdateSound` copy-on-write and the pan convention are the two places raylib's semantics can be
  silently wrong; both need a test that fails when the adapter is absent.
- The same adapter is what METracker's audio will use; a change in the mapping must be agreed in
  libmeaudio, not patched here.

# Sprint 117 (P9-S9) — raylib audio on libmeaudio

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) |
| Sprint | P9-S9 |
| Branch / base commit | `master` @ `1e6b94ca`; driver pspgu `b45` (`09356e90…`) |
| Started / closed | 2026-12-08 (written) / — |
| **State** | **blocked** on `../libmeaudio` R08 + a PSP build of the library (host-build only as of 2026-12-08) |
| Build number(s) | library only if the adapter lands in-tree; the DSP backend is libmeaudio's |
| Tasks | 0/7 — blocked, not started |

## 0. Handover

**Why this sprint, and why it is blocked.** The Media Engine mixer is libmeaudio's work:
[110](110-phase10-media-engine-audio.md) was dropped because that library's design §9 states the fork's
PSP audio path *and* sprint 110 are superseded by it, and "must not leave a second parallel mixer". The
integration is libmeaudio's **R08 — raylib-fork sound adapter** (priority P1, release **0.2**): a
build-time replacement module or maintained minimal patch set against the pinned fork.

That adapter does not exist yet. As of 2026-12-08 libmeaudio is **host-build only** — its PSP build is
listed as absent, the `me_*` API is a proposal, and its ME mixer kernel (S07) is in progress. So this
sprint is written to be ready the day R08 lands, and must not start before:

1. libmeaudio has a **PSP build** (`docs/BUILD.md` gains the device target) and a working ME mixer;
2. its **R08 adapter** exists, with the private mapping and the compatibility table;
3. the libmeaudio commit is recorded here — the adapter compiles against *that* commit, not "master".

**What the fork looks like today.** `src/raudio.c` (public API, `OnSendAudioDataToDevice`,
`MixAudioFrames`) plus `src/platforms/raudio_psp.c`, a miniaudio custom backend: one `sceAudio` channel at
`PSP_AUDIO_BLOCK_FRAMES` (default 1024), mixing on miniaudio's device worker, two 64-byte-aligned PCM
buffers, cache writeback, `sceAudioOutputPannedBlocking()`. Measured cost of that path: **~174 µs of mix
CPU per callback, 0 underruns over 300 s at ~59.6 fps**
([105](105-phase14-cheap-audio-mix.md)). That number is the cost of what is being replaced, not the
comparison arm — libmeaudio's own CPU mode is the like-for-like baseline.

**What is replaced, and what is kept** (libmeaudio design §9):

| Replaced | Kept in raylib |
|---|---|
| `src/platforms/raudio_psp.c` as a miniaudio custom backend | public audio API: `LoadSound`, `PlaySound`, `LoadAudioStream`, `UpdateMusicStream`, … |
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
  and §7 win; record the departure in this file rather than implementing both).
- **The device period is reconciled once**: the fork's 1024-frame `sceAudio` block against libmeaudio's
  3 × 512-frame stereo S16 output ring. Either `PSP_AUDIO_BLOCK_FRAMES` is configured to match or the
  adapter converts between them — and the file says **which side owns the channel**.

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

**In:** the build-time backend selection, the adapter call sites in `src/raudio.c`, the removal of the
miniaudio backend from the PSP link, the mapping table's behaviour, the block-size reconciliation, the
compatibility report, the A/B against the CPU path.

**Out:** libmeaudio itself (its mixer, ME runtime, codecs and API), raylib's decoders, new audio features
(effects, filters), and any change to `Sound`/`Music`/`AudioStream` layout.

## 3. Preconditions

- **Blocked** until libmeaudio has: a PSP build, a working ME mixer, and R08's adapter artifact.
  Record the libmeaudio commit in §8 when the block clears.
- Lane A free; driver `b45`; the CPU path at `1e6b94ca` passes its gates: `batch_check` 613,
  `basic_shapes` 284, showcase hashes, galaga audio by ear, 0 underruns/300 s.
- The pinned fork commit is the adapter's compile target; a newer master is a re-pin decision, not a merge.

## 3b. Realignment (2026-12-08)

- [110](110-phase10-media-engine-audio.md) is **dropped**; this sprint is where ME audio reaches raylib,
  through the library rather than an ad-hoc `MeShared` job list.
- [105](105-phase14-cheap-audio-mix.md) is **closed**: its fast paths stay as the CPU fallback.
- The library's design wins on every disagreement (fallback at open, versioned command ring, ownership
  protocol). Any departure is recorded here.

## 4. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Dependency check.** libmeaudio PSP build, mixer, R08 adapter, pinned commit; the adapter's COMPATIBILITY.md read and summarised | todo | the four artifacts exist; commit recorded | §8 |
| T1 | **Backend selection.** `PSP_AUDIO_BACKEND=meaudio|cpu`, one definition per symbol, miniaudio leaves the link on the ME arm, CPU arm still builds | todo | both arms link; `miniaudio.h` absent from the ME arm's map | §6 |
| T2 | **Sound mapping.** Load/play/stop/pause/resume/volume/pitch/pan, aliases, `UpdateSound` copy-on-write; pan convention tested against the CPU arm | todo | API matrix passes; pan matches within the recorded tolerance | §6 |
| T3 | **Streams and Music.** `AudioStream` rings with backpressure, `IsAudioStreamProcessed`, Music seek/time/consumed semantics | todo | stream matrix passes; seek 0.2 s and time queries agree with the CPU arm | §6 |
| T4 | **Block size and channel ownership.** Reconcile 1024 frames with the 3 × 512 ring; document who owns `sceAudio` | todo | no underrun at the seam; the file says which side owns the channel | §4.1 |
| T5 | **Unsupported surface.** User callbacks/processors: host path or diagnostic; the list is written into this fork's docs as well as the adapter's | todo | every unsupported call logs once and returns a documented value | §6 |
| T6 | **Gates and A/B.** CPU vs ME arm: 613/284/hashes, galaga by ear, 300 s soak, 10× init/close drift, frame time | todo | exact gates; 0 underruns; drift 0; frame time not worse | §6 |
| T7 | **Close.** Numbers, backend report, re-pin note, phase 9 index and memory-map open question 6 updated | todo | decision in §8; docs strict; commit and push | §8 |

### 4.1 The block-size seam

The fork's device callback runs once per `PSP_AUDIO_BLOCK_FRAMES` (1024) and libmeaudio's output ring holds
3 × 512 frames. Two legal shapes:

- **Library owns the channel at its ring size** — the fork's block is set to the ring's 512 and
  `PSP_AUDIO_BLOCK_FRAMES` becomes the library's period; raylib's callback disappears from the device
  path.
- **Adapter owns a 1024-frame assembly** — the library fills 3 × 512, the adapter concatenates into the
  fork's callback block.

Prefer the first: fewer copies, one period, and the ownership question answers itself. The sprint records
the choice and why; the fallback is the second shape if the library's ring cannot be configured.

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

**Blocked 2026-12-08.** Not started: libmeaudio has no PSP build and no R08 adapter yet (host build only,
S07 in progress). When the block clears, record the libmeaudio commit here and start at T0. The CPU path
remains the shipped default until every gate in §7 passes.

## 9. Follow-ups

- If the adapter proves stable, the miniaudio backend is deleted from the fork's PSP build rather than
  kept behind a flag; a dead fallback is worse than none.
- `UpdateSound` copy-on-write and the pan convention are the two places raylib's semantics can be
  silently wrong; both need a test that fails when the adapter is absent.
- The same adapter is what METracker's audio will use; a change in the mapping must be agreed in
  libmeaudio, not patched here.

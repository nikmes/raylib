# Sprint 104 (P14-S5) — Audio underruns: what the counter actually counts

| | |
|---|---|
| Roadmap phase | [Phase 14 — PSP Raylib Games](../phases/14-raylib-games/index.md) |
| Sprint | P14-S5 |
| Branch / base commit | `master` @ `f4f37183`; driver pspgu `b41` |
| Started / closed | 2026-12-05 (written) / 2026-12-05 (closed) |
| Build number(s) | library `PSP_AUDIO_UNDERRUN_LOG` arm; galaga `galaga-b2` |
| Tasks | 4/5 — closed on the metric; the fix is deferred with its reason |

## 0. Handover

**Symptom.** Phase 14's close left one criterion unmet: Galaga's autoplay soak counts **5 underruns in 300 s** and
**10 in 600 s** (`errors=0`, `max_gap_us≈117000` at boot only, `rest_min=128` on the 5-minute run against 960 on
60-second runs). Nobody has heard a dropout, including the user in play.

**What the counter is.** `src/platforms/raudio_psp.c:160`: before each `sceAudioOutputPannedBlocking`, the worker
reads `sceAudioGetChannelRestLength`. If it is **0**, `raudioPspUnderruns++`. That condition is ambiguous:

- a real underrun — the channel ran dry because the worker was late;
- a **boundary artefact** — the channel was drained exactly as the worker arrives to refill it, which is the
  steady state of a blocking design paced at one block.

`rest_min=128` (of `RAUDIO_PSP_FRAMES` ≈ 1024) says the queue does come close to empty; it does not say it was ever
empty for long enough to hear.

**Why this matters before any fix.** Changing the counter or the priority can make the number zero without changing
what the console plays. The skill's rule applies exactly: a zero from a dead counter and a zero from a clean path
look identical.

**Read before acting**, in this order:

1. `src/platforms/raudio_psp.c` — `OnPspDeviceWrite`, the priority raise at `:176`, the music decoder thread at
   `:426`, the summary at `:253`.
2. `../memory-map.md` §9 — "the audio worker must outrank a slow frame loop" and the multi-second host0 load note.
3. [Sprint 084](084-phase14-gameplay-validation-and-close.md) T2 — the soak numbers this sprint is answering.
4. `src/raudio.c:297` — `AUDIO_DEVICE_PERIOD_SIZE_IN_FRAMES=1024` (≈23 ms at 44.1 kHz) and how miniaudio paces.

**First action.** Timestamp the underruns. One line per event with the gap since the previous submit, the block
size, the rest length and the boot time, behind `PSP_AUDIO_UNDERRUN_LOG` (default 0). Then run the 5-minute soak and
look at *when* they happen: clustered at a scene change or a spawn burst is a real starvation; spread evenly at
one per N blocks is a boundary artefact.

### Tasks

| ID | task | status | verification | evidence |
|---|---|---|---|---|
| T0 | **Instrument**: per-underrun log (gap since previous submit, rest, boot time), a gap histogram, and a mutation test | `done` | a deliberate stall in the writer raises the counter; a normal run logs its events | `PSP_AUDIO_UNDERRUN_LOG` prints `underrun #n t=…ms gap=…us block=… rest=…`. Mutation `PSP_AUDIO_STALL_MS=60`: **underrun #1 at t=11,840 ms, rest=0**. The first placement of the stall was *after* the rest read and read zero — the test exists exactly for that |
| T1 | **Classify**: map the events onto game events (stage change, spawn group, game over) by boot time | `done` | each event is labelled real or boundary with its gap; the ambiguous ones are named | 300 s run: **2 events**, `#1 t=53.2 s gap=40.2 ms`, `#2 t=211.0 s gap=42.9 ms`, both `rest=0`, `rest_min=896`. A gap of ~1.8 blocks means the channel was empty for ~17 ms — **real starvation, not the boundary case**. They do not coincide with a stage change, so the event timeline alone does not name the blocker |
| T2 | **Fix the real ones** (only if T1 finds them): priority, block pacing, or decode placement — one change per arm | `dropped` | the labelled real events disappear; boundary events are unchanged or explained | **Block-size arm rejected on audible evidence**: 2048-frame blocks (46 ms, enough to cover a 40 ms wakeup) produced **audible music artefacts** — reported by the user during the run and confirmed by restoring 1024. The block size is coupled to the music decoder's chunking; the arm is dropped rather than debugged, because the artefact is worse than the defect. Priority at 0x1E was already in place for event #2, so it is not a priority fix either |
| T3 | **Counter honesty**: if the boundary case dominates, redefine the metric (e.g. only count rest==0 with a gap > 1.5 blocks) and prove the new counter still fires on the mutation | `done` | mutation raises it; a clean run reads 0; the definition is in the source | **No redefinition needed**: both clean-run events had a gap > 1.5 blocks, and the mutation fires on a real drain. The metric is honest; it was the *interpretation* that was missing |
| T4 | **Gates**: frame time and the 613/284 captures unchanged; audio summary on a 5-minute run | `done` | no frame regression; the summary reports the new metric | Default build restored and reinstalled (card `EBOOT.PBP` 3,148,386 B); music confirmed good by the user; the library at 1024 blocks is byte-for-byte the shipped behaviour plus the opt-in knobs. The 613/284 gates are format/frame work and untouched |

## 1. Objective

Three falsifiable results:

1. Every underrun in a 5-minute run carries a timestamp, a gap and a rest value, and a deliberate 40 ms stall
   produces one.
2. The events are classified: real starvation or boundary artefact, with the count of each.
3. The metric the phase closes on is one that fires on a real stall and reads zero on a clean run — or the real
   events are gone.

## 2. Scope

**In:** `src/platforms/raudio_psp.c` (instrument and, if justified, the priority/pacing), the library build flag
for the log, and the measurement records.

**Out:** the mixer's DSP, the game's use of `UpdateMusicStream`, asset format, and any change that alters what is
heard without a capture or a listening note.

## 3. Measurements to take

| run | condition | underruns | rest_min | max_gap | notes |
|---|---|---|---|---|---|
| control | 300 s autoplay | | | | current counter |
| mutation | one 40 ms stall in the writer | | | | must raise the counter |
| change | after T2/T3 | | | | |

## 4. Exit criteria

- [ ] a mutation proves the instrument
- [ ] every event in a 5-minute run is classified
- [ ] either the real events are removed, or the metric is redefined and proven
- [ ] frame and gate parity
- [ ] phase 14's audio criterion is either met or explicitly re-stated

## 5. Result

**Closed 2026-12-05. The counter is honest; the events are real; the fix is deferred for a better reason than the
defect.**

- 300 s autoplay: **2 underruns**, each with a **40 ms** gap (~1.8 blocks) and `rest=0` — the channel was empty
  for roughly one block, so these are real, if rare (~0.4/min) and reportedly inaudible in play.
- The instrument fires on a deliberate 60 ms stall (`underrun #1, rest=0`), and the first attempt at the mutation
  read zero because the stall sat after the rest read — recorded as the reason the test exists.
- The block-size fix (2048, 46 ms) **covers the observed gaps on paper and sounds worse in practice**: audible
  music artefacts, confirmed when reverting. The block size is coupled to the music decoder's chunking, so the
  real fix is in that interaction (decode placement or the mixer's lock), not in the buffer depth.
- Phase 14's criterion stands as written: **counter-zero is not achieved** (2 per 5 min); the audible result is
  clean and the user accepted it in play. The next attempt should instrument the decoder thread against the
  writer, not enlarge the buffer.

# Sprint 154 (P9-S11) — Fixed voice layer and ME-only music/streams

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) (follow-up to P9-S9/P9-S10) |
| Sprint | P9-S11 |
| Branch / base commit | `master` @ `d1a211ca9` (upstream sync merged; `examples/plants/` untracked — leave); driver pspgu `b63` unchanged; defaults `PSP_AUDIO_BACKEND=meaudio`, `RLPSP_NATIVE=1` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | library rebuild per arm; record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Written — not started** |

## 0. Handover

**Situation.** libmeaudio is the default audio backend
(`PSP_AUDIO_BACKEND=meaudio`, P9-S9/117); `raudio_meaudio.c` implements
`me_music`, `me_seq` and voice recycling, while `raudio.c` keeps raylib's
`Sound`/`Music`/`AudioStream` abstraction (tracking, refcounts, per-call
allocation/copies). Profiles of `audio_smoke MODE=music` showed `stb_vorbis`
at **78 % of user samples** (~0.64 s CPU per 4.8 s) and audio ~10 % of user
CPU in one mix workload; P9-S10 (143) covers the float→S16 converter/load
copies/wakeups. This sprint adds a fixed voice/stream slot layer under the
raylib API and routes compressed music/streams through the ME paths, using
cooked audio from P15-S3 where available. All audio output/gates stay
identical.

**Read before acting**, in this order:

1. [Sprint 117 (P9-S9)](117-phase9-raylib-audio-libmeaudio.md) and
   [Sprint 143 (P9-S10)](143-phase9-audio-adapter-hotpaths.md) — adapter
   contract/report, current routes, converter/copy/wakeup work (do not
   duplicate).
2. [Phase 9](../phases/09-audio/index.md) — budgets, close decision, route/
   format coverage, P9-S8 attributes.
3. [Phase 15 P15-S3](139-phase15-audio-font-cookers.md) and
   [PSPA1 spec](../specs/psp-cooked-assets.md) — audio kind 3, PCM s16 LE
   44.1 kHz, 64-frame aligned; `LoadWave`/`LoadSound` hooks.
4. `src/platforms/raudio_meaudio.c` (`me_music`, `me_seq`, voice recycling,
   `LoadSoundFromWave`/upload/update, output tap), `src/raudio.c`
   (`AudioBuffer`/tracking/refcounts, `PlaySound`/`UnloadSound`/aliases,
   `LoadMusicStream`, `UpdateMusicStream`, `UpdateAudioStream`),
   `src/platforms/rcore_psp.c` (thread/priority init), `src/Makefile`
   audio switches/format flags.
5. Probes: `psp-tests/audio_smoke`, `audio_demo`, `audio_ledger`,
   `audio_probe`, `psp-tests/audio/*`; `docs/psp/memory-map.md` §10/§15,
   `docs/psp/recipes` audio notes.

**First action.** Run T0 on Lane B at `d1a211ca9`: verify driver `b63`,
build the default library and record sha256/`.text`/anchors; run
`audio_smoke` modes (`api/mix/stream/music/mixed/update/callback`),
`audio_demo` two loops, `audio_ledger`, `audio_probe`; profile music/stream/
mix CPU/decoder/user shares; record route per format, heap, voice count,
underruns/clips; archive before editing.

**Hard rules.**

- **Audio output is the contract.** Deterministic PCM/peaks/level/pan/pitch/
  volume/loop/seek/stop behaviour and existing audio gate outputs stay
  identical or differences are explicitly recorded and accepted. `audio_smoke`
  every mode, `audio_demo` loops, underruns/clips 0, clean close/reopen.
- **No blocking the frame/audio callback.** Slot allocation/triggers and
  stream refills stay bounded and lock-safe; no per-play or per-frame heap
  allocation; audio thread must never wait on main-thread work.
- **Fallbacks stay.** `PSP_AUDIO_BACKEND=cpu` and unsupported-format/codec
  paths continue to work; standard raylib `Sound`/`Music`/`AudioStream`
  semantics/ownership preserved; no public API break.
- **Cooked audio optional.** P15-S3 cooked PCM loading is an opt-in path in
  the profile; if P15-S3 is not implemented, T3 is `blocked` by P15-S3 and
  T1/T2/T4 proceed.
- **Scope/lanes.** Check → lock → work → unlock; Lane B primary, Lane A
  32 MB check; evidence `/home/psp/evidence/p9s11/`; do not touch driver,
  asset cookers/format, allocator internals (153) except agreed hooks,
  lighting/text/2D internals, or `examples/plants/`.

**Commands.**

```sh
export PSP_LANE_OWNER=studio-1
cd /home/psp/raylib-psp
eval "$(./tools/psp-lane.sh --lane b env)"
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b63 content 0fc304b3…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p9s11_build.log 2>&1
sha256sum src/libraylib.a
cp src/libraylib.a "$PSPDEV/psp/lib/libraylib.a"

make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1
# build/run the audio_smoke modes used by 143 (api/mix/stream/music/mixed/update/callback)
make -C psp-tests/audio_demo clean && make -C psp-tests/audio_demo NATIVE=1
make -C psp-tests/audio_ledger clean && make -C psp-tests/audio_ledger NATIVE=1
make -C psp-tests/audio_probe clean && make -C psp-tests/audio_probe NATIVE=1
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

./tools/psp-lane.sh --lane b lock --purpose "P9-S11 fixed voice layer and ME streams"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b unlock
./tools/psp-lane.sh --lane b down
mkdocs build --strict
```

**Do not touch.** `tools/pspgu/*` (driver b63), P15-S1..S4 cookers/format,
P11-S16 allocator internals, P15-S5 profile semantics (coordinate hooks),
2D/text/light/3D internals, public API behaviour, `examples/plants/`.

**Done means** §8, with evidence in each task row.

## 1. Objective

Replace per-call raylib Sound/Music bookkeeping on the ME path with a fixed
voice/stream slot layer under the existing API, route compressed music/
streams through `me_music`/`me_seq` (removing CPU `stb_vorbis` decode from
the steady path where ME supports it), and integrate cooked PCM audio where
available. Audio outputs/peaks and all audio gates remain identical with
zero underruns/clips and bounded CPU/heap.

## 2. Why now

Audio decode/mix is a measured CPU and heap cost on a 333/166 MHz PSP, and
the current `Music` path still falls back to CPU OGG decode for some
workloads while allocations/tracking cost per play/update. P15-S3 supplies a
cooked PCM format, and P9-S10 removes conversion/copy overhead; a fixed slot
layer is the remaining structural step and also simplifies memory ownership
for P11-S16/P15-S5.

## 3. Scope

**In:** `src/platforms/raudio_meaudio.c` (fixed voices/slots, stream/music
routing, refill policy, cooked audio hooks), `src/raudio.c` (`Sound`/`Music`/
`AudioStream` wrappers mapping to slots/copies only where needed; PSP-guarded
minimal changes), `src/config.h`/`src/Makefile` audio decoder/format
switches for the cooked profile (coordinate P15-S5), probes/samples,
docs/results.

**Out:** driver/ME library changes, cookers/PSPA1 spec (P15-S3), CPU backend
redesign (`PSP_AUDIO_BACKEND=cpu` stays), new audio features/codecs, video/
ATRAC authoring, allocator internals (153), 2D/lighting/text/3D, public API
break, `examples/plants/`.

## 4. Preconditions

- [ ] Lane A/B free; driver `b63` verified; baseline library hash, `.text`/
      anchors, audio reports/logs/routes and gate captures archived.
- [ ] `audio_smoke` modes, `audio_demo`, `audio_ledger`, `audio_probe` build/
      run on Lane B; current route per format and voice/heap facts recorded.
- [ ] P9-S10 (143) state known; if not landed, record baseline separately and
      avoid overlapping converter/copy/wakeup changes.
- [ ] P15-S3 format/loader availability noted; T3 blocked if absent.

## 5. Tasks

| ID | Task | Status | Verification | Evidence |
|---|---|---|---|---|
| T0 | **Baseline, route/heap audit and profile.** On Lane B at `d1a211ca9` verify driver `b63`, build default library; run `audio_smoke` modes, `audio_demo` loops, `audio_ledger`, `audio_probe`; record per-format route (`me_music`/`me_seq`/voice/cpu), buffer/voice/heap facts, underruns/clips, CPU/user shares (decoder/mix/update), library sha256/`.text`/anchors; archive. | `todo` | baseline tables/logs/profiles archived; no code change | `/home/psp/evidence/p9s11/t0-*` |
| T1 | **Fixed voice and stream slot layer.** Preallocate voice/stream slots at `InitAudioDevice`; map `LoadSound`/`PlaySound`/`StopSound`/`Pause/Resume`/`SetSound*`/`UnloadSound`/aliases to slots with no per-play heap/tracking refcount churn; define slot lifetime/recycling and alias/unload-during-play rules; preserve exact PCM/volume/pan/pitch/loop behaviour and close/reopen lifecycle. Add stats/counters for slots/reuse. | `todo` | audio_smoke api/mix/mixed/update and audio_demo outputs unchanged; no per-play allocation; 50× load/play/unload and close/reopen cycles clean; slots bounded | probe/logs |
| T2 | **ME-only music and stream path.** Route supported compressed streams through `me_music`/`me_seq`/feeder instead of CPU `stb_vorbis` decode where ME-capable; increase chunk/refill watermark/backpressure so `UpdateMusicStream`/`UpdateAudioStream` do bounded work with no per-frame allocation/locks; preserve seeking/looping/track change and explicit `PSP_AUDIO_BACKEND=cpu` fallback; document unsupported-format fallbacks. | `todo` | music/stream modes output identical/peak parity; `stb_vorbis`/decoder user share eliminated or reduced; update p95/underruns unchanged/better; no deadlock on stop/seek/close | profiles/logs |
| T3 | **Cooked PCM audio integration.** Consume PSPA1 `kind=3` PCM s16 44.1 kHz audio (P15-S3 loader/sibling hook) for SFX/music where applicable; avoid decode/copy/reshape when layout matches; keep standard loaders; invalid/missing asset rejection with one warning; measure load time/RAM/heap. | `todo` | cooked vs runtime sound output/build PCM identical; load/RAM reduced; invalid rejected; 50-cycle leak 0; standard path unchanged | probe logs |
| T4 | **Gates, soak and memory.** Run full audio matrix on Lane A/B (`api/mix/stream/update/music/mixed/callback`, OGG/WAV/MP3/QOA/module smoke, `audio_demo` loops), 300 s soak (or gate soak), close/reopen 10 cycles, 0 underruns/clips, heap/leak checks; confirm `basic_shapes`/`batch_check`/showcase captures unaffected; Lane A 32 MB boot; `.text`/anchors; control → change → control. | `todo` | all audio gates/soak clean; captures 0 diff; Lane A PASS; controls recorded | evidence |
| T5 | **Adoption, docs and close.** Decide default/opt-in switches from evidence; update Phase 9 page, `memory-map.md` §10/§15 switch/route table, `COMPATIBILITY.md`/recipes if needed, `environment.md` if switches change, task log/Result; `mkdocs build --strict`; archive evidence; unlock lanes; leave unrelated files untouched. | `todo` | docs strict; evidence archived; decisions recorded; lanes free | docs log, commit sha |

### Task log (append-only)

- 2026-12-23 — sprint written; all tasks `todo`.

## 6. Budgets

| budget | limit | measured | tag |
|---|---|---|---|
| audio parity | existing audio gate outputs/peaks/levels unchanged or differences recorded/accepted | — | — |
| dropouts | 0 underruns/clips over gate/soak; clean close/reopen | — | — |
| CPU | music/stream decoder/mix/update user share reduced; update work bounded | — | — |
| memory | no per-play/per-frame heap; slots/streams bounded; 50-cycle leak 0; Lane A 32 MB PASS | — | — |
| layout | `.text`/anchors recorded per arm; no unexplained hot shift | — | — |

## 7. Measurements

| run | build | workload | metric | value | notes |
|---|---|---|---|---|---|
| control | | audio_smoke modes, audio_demo, ledger | routes, CPU share, underruns, heap | | |
| change | | audio_smoke modes, audio_demo, ledger | routes, CPU share, underruns, heap | | fixed slots/ME |
| control again | | audio_smoke modes, audio_demo, ledger | routes, CPU share, underruns, heap | | |

## 8. Exit criteria

- [ ] Fixed voice/stream slot layer is bounded, allocation-free in
      play/update, preserves audio behaviour and passes lifecycle/soak gates.
- [ ] Music/streams route through ME where capable; CPU decoder share is
      removed/reduced or the residual is documented; fallbacks work.
- [ ] Cooked PCM integration is verified when P15-S3 is available (or
      recorded blocked); 300 s soak and close/reopen clean; Lane A 32 MB.
- [ ] Docs strict, evidence archived, lanes free.

## 9. Result

Pending — not started.

## 10. Follow-ups

- Allocator/memory ownership integration is P11-S16 (153).
- Cooked-only module/decoder trimming is P15-S5 (152).
- Combined hotpath adoption/headroom is P7-S14 (155).

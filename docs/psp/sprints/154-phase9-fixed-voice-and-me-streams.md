# Sprint 154 (P9-S11) — Fixed voice layer and ME-only music/streams

| | |
|---|---|
| Roadmap phase | [Phase 9 — Audio](../phases/09-audio/index.md) (follow-up to P9-S9/P9-S10) |
| Sprint | P9-S11 |
| Branch / base commit | `master` @ `4696fec8b` (143 closed; `examples/plants/` untracked — leave); driver pspgu `b64` content hash `4903f2d0…` unchanged; libmeaudio `main` @ `595b84f` (ABI 1.13, API 58, host 61/61; working tree uncommitted S16e/S16f docs + metracker edit — leave); defaults `PSP_AUDIO_BACKEND=meaudio`, `RLPSP_NATIVE=1`, `PSP_MUSIC_BACKEND=auto` |
| Started / closed | 2026-12-23 (written) / — |
| Build number(s) | baseline Lane A `39a659dc…`, Lane B `f6dc44f4…` (text 1,765,644 / data 102,802 / bss 4,870,076 B); rebuild per arm and record `libraylib.a` sha256 per lane |
| Tasks | 0/6 done |
| Status | **Ready for implementation** — readiness review 2026-12-25; Lane B baseline (ledger/probe/demo/profiles/routes) archived, voice/slot and routing model audited, P15-S3 cooked audio confirmed available |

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

**Readiness audit (2026-12-25).** Verified on `4696fec8b` + libmeaudio `595b84f` + driver `b64`; evidence `/home/psp/evidence/p9s11/readiness-summary.md` and `readiness-b-*`. Keep these facts pinned while implementing:

- **Baseline (Lane B, final `f6dc44f4…`).** `audio_ledger`: start heap=1,640,120 free=782,336; init
  d_heap=1,100,928 d_free=−16,384; music_load d_heap=5,200 (`path=me_music codec=tremor`); stream_load
  416; warmup 65,552 (first stream ring); after_600 d_heap=**0**; refills=432 (43.20/s); unloads return;
  close frees rest. `audio_probe` (pure pspsdk) DONE; `audio_demo` (`DEMO_MUSIC=/tone.mp3`) loops=2
  (`mp3 path=me_music codec=libmad`). Fixture gap: Lane B `audio/target.ogg` missing (only
  `resources/target.ogg`) — staged from `/home/psp/psp-lanes/p1000/audio/target.ogg`; stage it in
  commands before running `audio_ledger`.
- **Profiles (Lane B, 5 s @ 1 kHz).** `music` user **221** (`memset` 53, `thread_main` 17, `__muldf3`
  16; **no `stb_vorbis`**); route log: primary OGG `path=me_music codec=tremor`, API-matrix WAV and
  memory-OGG `path=cpu_stream reason=busy`. `stream STREAM_ARM=processor` user **738**
  (`me_stream_write_locked` 152, `me_mixed_output_tap` 130, processors 139). `mix` user **152**.
- **T1 slot/allocation facts.** Per-play already allocation-free (`PlayAudioBuffer` → `me_play_static`:
  `me_upload_static` early return, `me_params`, `me_voice_play`, `me_drop_stale_voices` ≤16
  `me_voice_status` calls, evict at `ME_ADAPTER_MAX_VOICES=16`; `IsAudioBufferPlayingInLockedState`
  scans voices per call). Per-load allocates: `AudioBuffer` (`raudioMeLoadStaticFromWave`,
  `LoadSoundAlias`, `LoadAudioBuffer`), `TrackAudioBuffer` list links, `me_stream_create` stream slot
  (8 max), CPU-fallback Music stream + `PspMusicDecoder` (64 KiB stack, 4 KiB PCM), `PspMeMusic` (~5.2
  KB incl. 4 KiB stage). libmeaudio limits: 64 assets, 128 voices (oldest recycled), 8 streams, 1
  music slot, 512-frame blocks. **Alias gap:** `LoadSoundAlias` shares `asset`/`assetGroup` with
  `ownsData=false`, but `UnloadSound(source)` releases the asset without checking live aliases (no
  explicit group refcount despite COMPATIBILITY wording) — T1 must define/fix alias and
  unload-during-play lifetime. T1's measurable lever is per-load/alias/stream AudioBuffer + tracking
  churn and caps/stats, not per-play heap.
- **T2 routing facts.** Primary compressed Music is **already ME-only**: `LoadMusicStream`/FromMemory
  try `psp_me_music_try_load_*` first (MP3/QOA/OGG/WAV cap mask `0xF` via single `me_music` slot;
  MOD/XM via `me_seq`); CPU fallback only on `reason=busy` (second concurrent Music / slot held),
  validation/cap failure, forced `PSP_MUSIC_BACKEND=cpu_stream` (mode 2) or `me_offload` (mode 1
  rejects fallback). `PspMeMusicUpdate` pumps one 4096-byte stage read/write with `pending_len`
  backpressure (`psp_me_prefill` 4× at play), no per-frame heap. `SeekMusicStream` on ME music is a
  warn-once stub (`PspMeMusicSeek`); CPU fallback seeks via `me_stream_reset`. AudioStream is a
  PCM-only host ring (`me_stream_create`, 1024–32768, callback feeder or app `UpdateAudioStream`); no
  compressed stream decode in raylib. `PSP_AUDIO_EVENT_WAKE=0` (143 negative). T2's remaining work:
  verify/measure routes, bounded pump/refill/backpressure tuning, fallback documentation; the
  single-slot concurrent-Music CPU fallback cannot be removed without a libmeaudio change (out of
  scope).
- **T3 cooked audio is unblocked (P15-S3 closed).** `PSP_LoadCookedWave` /
  `PSP_TryLoadCookedWave` in `src/platforms/rlpsp_asset.c:131-212`; `LoadWave` hook
  `src/raudio.c:888-901` under `PSP_COOKED_ASSETS=1`/`PSP_COOKED_ONLY=1`; sibling `<path>.pspa`;
  Wave 44.1 kHz s16, channels 1/2, frames multiple of 64; invalid/absent contract defined.
  `LoadSound` uses the hooked `LoadWave` and 143's direct S16 upload; music/streaming stay standard.
  `cooked_media_probe` covers arms A–F incl. cooked `LoadSound`+`PlaySound`, invalid sibling and
  50-cycle leak; fixtures `make -C psp-tests/cooked_media_probe fixtures STAGE="$HOSTFS"`. Current
  loader reads the whole file (`LoadFileData`) then allocates+copies PCM (`RL_MALLOC`+`memcpy`); a
  one-allocation direct read is the T3 load/memory lever.
- **Build/command fixes.** Build `(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8)` under the
  lane env/PATH then install (`./tools/psp-lane.sh --lane X install`); `src/Makefile` picks the
  libmeaudio archives from `$(findstring street,$(PSPDEV))`. `audio_probe` is pure pspsdk (no
  `NATIVE=1`); `audio_smoke` has no `mixed`/`callback` modes — use
  `MODE=stream STREAM_ARM=processor|callback|update`; `audio_ledger` needs
  `$HOSTFS/audio/target.ogg`; `tools/psp-profile.sh` needs a `PSP_PROFILE_SELF=1` PRX + ELF. Lanes are
  free.

**First action.** Run T0 per the readiness audit: confirm driver `b64` and final libs
(`39a659dc…`/`f6dc44f4…`), rebuild under the lane env, stage `$HOSTFS/audio/target.ogg` on Lane B,
and re-run/archive the Lane B audio matrix, `audio_ledger`, `audio_probe`, `audio_demo` and
`music`/`stream`/`mix` profiles before editing.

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
eval "$(./tools/psp-lane.sh --lane b env)"      # Lane A: --lane a
export PATH="$PSPDEV/bin:$PATH"

./tools/pspgu-build.sh --check                    # b64 content 4903f2d0…, no rebuild
(cd src && make clean && make PLATFORM=PLATFORM_PSP -j8) > /tmp/p9s11_build.log 2>&1
sha256sum src/libraylib.a
./tools/psp-lane.sh --lane b install              # copies libraylib.a + rebuilds pspgu
cp src/raylib.h src/rlgl.h src/raymath.h src/rcamera.h src/psp_raymath.h "$PSPDEV/psp/include/"
cp -r src/platforms "$PSPDEV/psp/include/"        # if PSP headers change
tools/psp-meaudio-build.sh                        # temp-tree ME link audit (0 ma_*)

# audio_smoke arms (each build overwrites audio_smoke.prx)
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=api
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=mix COUNT=16
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=update
for arm in update callback processor; do
  make -C psp-tests/audio_smoke clean
  make -C psp-tests/audio_smoke NATIVE=1 MODE=stream STREAM_ARM=$arm
done
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=music
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=loadcycle
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=lifecycle
make -C psp-tests/audio_smoke clean && make -C psp-tests/audio_smoke NATIVE=1 MODE=trackchange

# fixtures: audio_ledger wants $HOSTFS/audio/target.ogg; cooked probe fixtures for T3
cp /home/psp/psp-lanes/p1000/audio/target.ogg "$HOSTFS/audio/target.ogg" 2>/dev/null || true
make -C psp-tests/cooked_media_probe fixtures STAGE="$HOSTFS"

make -C psp-tests/audio_ledger clean && make -C psp-tests/audio_ledger NATIVE=1
make -C psp-tests/audio_probe clean && make -C psp-tests/audio_probe   # pure pspsdk, no NATIVE
make -C psp-tests/audio_demo clean && make -C psp-tests/audio_demo NATIVE=1 DEMO_MUSIC=/tone.mp3
make -C psp-tests/basic_shapes NATIVE=1
make -C psp-tests/batch_check NATIVE=1

# profile (needs PSP_PROFILE_SELF=1 PRX + ELF; locks the lane itself)
make -C psp-tests/audio_smoke clean
make -C psp-tests/audio_smoke NATIVE=1 MODE=music PSP_PROFILE_SELF=1
cp psp-tests/audio_smoke/audio_smoke.prx "$HOSTFS/p9s11_prof_music.prx"
tools/psp-profile.sh --lane b --prx "$HOSTFS/p9s11_prof_music.prx" \
  --elf psp-tests/audio_smoke/audio_smoke.elf --module audio_smoke \
  --seconds 5 --rate 1000 --warmup 2 --out /home/psp/evidence/p9s11/prof-music

./tools/psp-lane.sh --lane b lock --purpose "P9-S11 fixed voice layer and ME streams"
./tools/psp-lane.sh --lane b up
./tools/psp-lane.sh --lane b run <prx> 24
./tools/psp-lane.sh --lane b unlock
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

- [x] Lane A/B free; driver `b64` verified; baseline library hashes
      (`39a659dc…`/`f6dc44f4…`), `.text`/bss, audio reports/logs/routes and gate
      captures recorded.
- [x] `audio_smoke` modes, `audio_demo`, `audio_ledger`, `audio_probe` build/
      run on Lane B; current route per format and voice/heap facts recorded
      (`$HOSTFS/audio/target.ogg` staged for `audio_ledger`).
- [x] P9-S10 (143) closed (`4696fec8b`): converter/copy/wakeup work landed;
      avoid duplicating it.
- [x] P15-S3 format/loader available (`PSP_LoadCookedWave` + `LoadWave` hook);
      T3 is unblocked.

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
- 2026-12-25 — readiness review on `4696fec8b` + libmeaudio `595b84f` + driver `b64`: Lane B baseline (`audio_ledger` init/music 5,200/stream 416/warmup 65,552/after_600 0 delta, music OGG `me_music`; `audio_probe` DONE; `audio_demo` loops=2; profiles music user 221 no `stb_vorbis`, stream_proc 738, mix 152); pinned voice/slot allocation inventory and alias-lifetime gap (T1), current ME-only primary Music routing + CPU fallback reasons (`busy`/forced) and 1-slot limit (T2), P15-S3 cooked audio hooks/probe available (T3), corrected build/fixture/command facts (`PLATFORM=PLATFORM_PSP`, `audio_probe` pure pspsdk, `STREAM_ARM=`, `audio/target.ogg` staging, `tools/psp-profile.sh`); evidence `/home/psp/evidence/p9s11/readiness-summary.md`. Status → ready for implementation.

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

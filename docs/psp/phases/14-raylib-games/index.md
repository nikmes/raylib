# Phase 14 — PSP Raylib Games

| | |
|---|---|
| State | **closed 2026-12-05** — six sprints done (082–084, 102, 104, 105); the game runs start to game over at **60 fps** with stable memory and **0 underruns in 300 s** on the default audio worker. One task was dropped unmeasured (P14-S2 T5, load timing). P14-S7 (Wolf3D) was dropped 2026-12-15. Port at `/home/psp/galaga-psp` (outside this repo) |
| Depends on | Phases 5–10 closed (renderer, textures/VRAM, input, audio, 3D); Phase 13 for the text and input paths it validated |
| Exit criterion | one complete third-party game runs on a PSP-1000 at 60 fps from a cold launch to game over, with stable input, all sprites and text, audio without dropouts, two identical captures, and no crash in a 10-minute soak — without a change to raylib's public API; any library change is its own sprint |

## What this phase is about

Phases 1–13 proved the library with probes, benchmarks and the upstream example corpus. None of them is a game:
they run for seconds, have no state machine, do not load a full asset set, and do not keep audio, input and
rendering alive together for minutes. Phase 14 ports **complete, small games** as integration tests with
gameplay. A game exercises the boundaries between features, where the probes stop: a title scene handing over
to a stage, entities spawning and dying while a music stream plays, a font atlas used every frame, and memory
that must not fragment over a long run.

The phase is deliberately gated on a real, existing codebase rather than a purpose-built demo. The first target
is [CppGalaga v3](https://github.com/TheCoderRaman/CppGalaga): a 224×288, 60 Hz, single-player Galaga clone
with 24 engine-agnostic translation units and interchangeable SDL2/SFML/olcPixelGameEngine backends. It is the
right size — small enough to finish, large enough to find the seams.

Port code lives **outside** this repository. CppGalaga has no licence file and carries Namco Galaga art and
audio; the port, its assets and any EBOOT stay local (`/home/psp/galaga-psp`) and are never committed. This
repository keeps the phase and sprint documents, the measurement records, and any library fix that the port
proves is needed.

## Target audit — CppGalaga v3

Source: `/home/psp/ref/CppGalaga/Galaga_v3`, cloned from `TheCoderRaman/CppGalaga` at `b1232a6` (2019-06-03),
read-only. Three variants exist; v3 is the only one with the media-layer split.

| item | value | tag |
|---|---|---|
| Game core | 24 non-backend `.cpp` files, 4,051 lines, engine-agnostic; largest is `GameController.cpp` (1,135 lines) | `[measured: source scan, 2026-11-23]` |
| Platform seam | `Renderer` (6 methods), `Game` (one entry point), `AudioPlayer` (6 functions), `Keyboard` (2 functions) | `[public: include/infra/media_layer/, include/infra/Keyboard.hpp]` |
| Input used by gameplay | `LEFT`, `RIGHT`, `FIRE` only; `PAUSE` and `EXIT` exist in the enum but are never read | `[measured: grep, 2026-11-23]` |
| Logical screen | 224×288, fixed 60 Hz step (`TIME_STEP` 16,667 µs) | `[public: include/infra/Util.hpp, src/infra/*_impl/Game.cpp]` |
| Graphics | 27 PNGs; animation sheets are 384×16 (24 frames of 16×16); `title_shine` is 540×36; `enemy_beam` is 138×80 | `[measured: PNG headers, 2026-11-23]` |
| Audio | 23 mono 44.1 kHz 16-bit WAVs, 7.0 MB on disk; decoded to the device's **f32 stereo** format they are **27.5 MiB** (SFX 11.8, music 15.7), so music and long clips must stream | `[derived: src/raudio.c f32/stereo conversion + WAV headers, 2026-11-23]` |
| Heap | the auto heap leaves ~768 KB free; an asset-heavy port must declare `PSP_HEAP_SIZE_KB` in its main source | `[measured: PSP-1000, environment.md]` |
| Text | PressStart2P at 8 px, fixed 8-pixel advance; two text calls alias to the same renderer path | `[public: res/font/, src/infra/*_impl/Renderer.cpp]` |
| Core build | 23 of the 24 non-backend files pass `psp-gcc 15.2.0 -std=gnu++14 -fsyntax-only`; the 24th, `src/infra/Game.cpp`, is an obsolete pre-split entry point that includes headers that no longer exist and is deleted by the port | `[measured: psp-gcc 15.2.0, 2026-11-23]` |
| Licence | no `LICENSE` in the repository; art and audio are Namco material | `[measured: repository scan, 2026-11-23]` |

**Texture budget is the first real constraint.** At pspgu's default 8888 the padded set is **908,544 B** against
**913,344 B free** (memory map §3) — before the font atlas. The largest items are `title_shine` 540×36 →
1024×64 = 262,144 B, `enemy_beam` 138×80 → 256×128 = 131,072 B, and thirteen 384×16 sheets at 512×16 =
32,768 B each (425,984 B). At 16 bits the same set is **454,272 B**. `[derived: PNG dimensions + pspgu
power-of-two padding, 2026-11-23]`

## Capability map

The port needs nothing new from the library; every row below is a measured path from an earlier phase.

| CppGalaga seam | raylib-psp facility | state |
|---|---|---|
| `drawPoint` (100 background stars) | `DrawPixel` on the shapes texture; the PSP batch coalesces the run | Phase 7: 3,000 shapes = 4 draws, one bind |
| `drawRectangle` (outline, debug only) | `DrawRectangleLines` | Phase 7 |
| `drawSprite(sprite, dst, src, size)` | `DrawTextureRec`/`DrawTexturePro`; 512-pixel windows for wide sheets | Phases 6–7 |
| `drawText1`/`drawText2` (8 px grid) | `LoadFontEx` at 8 px plus **fixed 8-pixel advance** in the backend, or a pre-baked bitmap atlas | Phase 7 text path; fixed advance is port-side |
| `setTranslation` | logical→physical offset in the backend | — |
| `isKeyPressed`/`isKeyPressedOnce` | D-pad/nub plus CROSS; the game's own consumed-state map is kept | Phase 8 |
| `playSound`/`playMusic` | `Sound`/`Music` over miniaudio's PSP backend; aliases for overlapping repeats | Phase 9 |
| game loop / fixed step | `InitWindow`/`EndDrawing`, vsync-paced, accumulator at 1/60 s | Phases 1–5 |
| asset paths | `host0:` for PSPLink, `ms0:/PSP/GAME/<TITLE>/` for an EBOOT | Phase 13 harness pattern |

## Known gaps and risks

- **Screen geometry.** The game is 224×288 portrait; the PSP displays 480×272 landscape. There is no integer
  scale that fits. The recommended v1 is **logical height 272**, drawn 1:1 and centred at x = 128: pixel-perfect,
  224×272 visible, 16 logical rows shorter. The layout change is more than the constant: the HUD's scale centre
  `(112,144)` must become `(112,136)`, the lives text at `Hud.cpp:145` (`y = 278`) must move to
  `SCREEN_HEIGHT - 10`, and `Path.cpp`'s cell height changes. The alternative is a rotated **tate** mode
  (288×224), deferred until the straight port runs.
- **The installed `libGL.a` is not pspgu.** `tools/pspgu-build.sh --check` currently reports a pspGL build. The
  512-window, residency and 16-bit-format facilities the port relies on are pspgu features. S1 settles the target:
  install the current pspgu (b37 on `master`; build it from a **clean worktree**, because the main tree carries
  uncommitted b33-era `tools/pspgu/` content) or repack every texture to ≤512 and accept pspGL's 2022 path.
- **`PlaySound` restarts a buffer; it does not allocate a voice.** Overlapping repeats of the same SFX cut each
  other off. Galaga repeats `fighter_shot` and explosion sounds, so the backend keeps a small `LoadSoundAlias`
  pool and round-robins it.
- **Audio memory is the second budget.** `LoadSound` converts every file to f32 stereo at the device rate, so the
  7.0 MB WAV set costs 27.5 MiB as Sounds. Music must be streamed; the long SFX (over ~2 s: `fighter_captured`,
  `formation_scaled`, `fighter_explosion`, `enemy_beam`, `enemy_beam_fighter_captured`, `fighter_rescued`) need a
  streaming or trimming decision before loading all 17 as Sounds.
- **Heap must be declared.** The auto heap leaves ~768 KB. Declare `PSP_HEAP_SIZE_KB(n);` in the port's main
  source (the PSPSDK Make variable of the same name is not wired by `build.mak`) and verify the boot free figure.
- **Music semantics.** SDL_mixer plays one music stream at a time; raylib starts a stream per call and does not
  stop the previous one. The backend must stop the current stream before starting the next, and pump
  `UpdateMusicStream` once per frame.
- **Startup I/O.** ~50 file opens (27 PNG + 23 WAV); Memory Stick opens cost ~17 ms each. A cold load of 1–2 s is
  expected and must be measured, not hidden behind a black screen.
- **128-pixel side bars.** At 1:1, 224 of 480 columns are occupied. This is a scope decision, not a defect; the
  tate option is the only way to use the panel's long axis for the game's long axis.

## Readiness review (2026-11-23)

The three sprints were re-read against the source and the toolchain after they were written. Six findings changed
the plan; all are now in the task tables.

| finding | evidence | fixed in |
|---|---|---|
| **The C++ build recipe works, but `build.mak` does not provide it.** | A `/tmp` app using `std::string`, `std::map`, `std::list`, `std::shared_ptr` and `std::function` linked to a 2.64 MB PRX with an explicit `%.o: %.cpp` rule and `-lstdc++`. PSPSDK's `build.mak` supplies no `.cpp` rule and links with `psp-gcc`. | P14-S1 T2 |
| **The heap cannot be left on auto.** | Auto heap leaves ~768 KB (`environment.md`); the STL and `LoadSound` need more. `PSP_HEAP_SIZE_KB(n);` is a source macro, not a `build.mak` variable. | P14-S1 T2, P14-S2 T5 |
| **Audio does not fit as decoded Sounds.** | `LoadSound` converts to f32 stereo at the device rate: the 7.0 MB WAV set becomes **27.5 MiB** (SFX 11.8, music 15.7). Music must stream; long SFX must stream or be shortened. | P14-S2 T4 |
| **The 8-pixel text path has public accessors.** | `GetGlyphIndex()` and `GetGlyphAtlasRec()` are exported; `LoadFontEx` already sets `TEXTURE_FILTER_POINT`. The port must still force an 8-pixel advance. | P14-S1 T4 |
| **Submission counters need a source.** | pspgu exports `pspguVramStats`, `pspguResidencyStats` and `pspguWindowStats`; raylib exposes no public draw counter. Logical draw counts must be counted in the backend. | P14-S1 T6/T8 |
| **The installed driver is pspGL, not pspgu.** | `tools/pspgu-build.sh --check` reports a pspGL build; pspgu b37 is on `master`. The main tree's `tools/pspgu/` is b33-era and locally edited, so the driver must be built from a clean worktree. | P14-S1 T1 |

The review did **not** change the display recommendation (272-high, 1:1, centred), the local-only licensing rule,
or the sprint order. It did add an explicit heap decision to S1, an audio streaming decision to S2, and the
counter-source split to S1.

## Implementation status (2026-11-24)

The port is built and running on the PSP-1000. It lives at `/home/psp/galaga-psp`; only this documentation
lives in the repository.

**Build.** `make RUN_SECONDS=... START_SCENE=... AUTOPLAY=... STRETCH=1 AUDIO=1 MUSIC=1`. The Makefile has
an explicit `%.o: %.cpp` rule and `-lstdc++ -lm`; `Game.cpp` declares `PSP_HEAP_SIZE_KB(16384);`. The port
deletes the stale `src/infra/Game.cpp`, binds the raylib colour macros locally, and replaces `getchar()`/`exit()`
in `Util.cpp` with `TraceLog`.

**Display.** Full-screen stretch is the default (`STRETCH=1`): the 224×272 logical frame is mapped to 480×272
with point filtering. `STRETCH=0` restores the 224×272 centred, pixel-perfect layout.

**Renderer.** 27 PNGs and the PressStart2P 8 px atlas load; sprites use `DrawTexturePro`, text uses
`GetGlyphIndex`/`GetGlyphAtlasRec` with a fixed 8-pixel advance. The 540-wide `title_shine` is sampled through
pspgu's 512-window path.

**Audio.** 17 SFX are decoded `Sound`s and 6 tracks are `Music` streams on a 16 MiB heap, using the direct
`PlaySound`/`PlayMusicStream` path and the proven phase-9 `libraylib.a` (1024-frame blocks, adaptive worker).
The 512-frame block, 0x20 worker and command-queue experiment was **reported broken by ear**; that source was
reverted. The pspgu driver is built quiet (`PSPGU_VERBOSE=0`) for gameplay.

**Measured.** Title: 600 frames at 60 fps, two byte-identical captures, VRAM 1,766,912 B used / 330,240 free,
30 textures resident, 0 allocation failures. The direct-audio stage is 60 fps for the first ~15 s, then a
main-thread audio stall (72–102 ms, 20–30 fps at t=21–30 s); the user confirmed the audio itself is now correct.
The aggressive autoplay soak reached **GAMEOVER at t≈75 s** (stage 1, score 2320, lives 0) with no crash, then
ran the post-game attract at 44–45 fps; it was stopped at t≈173 s when the audio was corrected. The 10-minute
soak is **not complete**; its log is `/tmp/galaga-soak.log`.

**Fixes found by the port.** `Hud::set1UpBlinking` and `Entity::commitZOrderChange` were declared `bool` with no
`return`; GCC let them fall through into the next function (the former crashed the stage). The game's `ol::Color`
names collide with raylib's colour macros, so the backend `#undef`s them after `raylib.h`.

**Closed (2026-12-05).** The paragraph above is the 2026-11-24 snapshot; later sprints finished its open ends.
The soak completed at **600 s / 35,733 frames / 60 fps** with flat heap and VRAM (084 T2). The audio stall was
attributed in [P14-S4](../../sprints/102-phase14-galaga-frame-smoothness.md) and the underruns were removed in
[P14-S5](../../sprints/104-phase14-audio-underruns.md) and [P14-S6](../../sprints/105-phase14-cheap-audio-mix.md):
**0 in 300 s** on the default worker, mix CPU 351 → 174 µs. Input feel and packaging were signed off in 084 T5/T6.

## Sprints

| sprint | scope | state |
|---|---|---|
| [P14-S1 — Backend and first frame](../../sprints/082-phase14-backend-and-first-frame.md) | **closed 8/8**: port scaffold, display decision, renderer, 8 px text, input, fixed-step loop; title and stage render, two identical captures, 0 load/VRAM failures. Physical D-pad/nub/CROSS confirmed later in P14-S3 T5 | `done` |
| [P14-S2 — Assets, VRAM and audio](../../sprints/083-phase14-assets-vram-and-audio.md) | **7/8**: textures at 4444 auto (1,766,912/330,240 B, 0 failures), 8 px atlas, 17 Sounds + 6 Music with alias pools, EBOOT installed. T5 (load timing) dropped unmeasured at the 2026-12-05 reconciliation | `done` |
| [P14-S3 — Gameplay validation and close](../../sprints/084-phase14-gameplay-validation-and-close.md) | **closed 7/7**: autoplay tape, 600 s soak (35,733 frames, 60 fps, heap flat), frame attribution, user-confirmed input, EBOOT + README, phase close. The audio criterion it left open was closed by P14-S6 | `done` |
| [P14-S4 — Galaga frame smoothness](../../sprints/102-phase14-galaga-frame-smoothness.md) | **closed 11/11**: path table, clamp, hygiene, `Vec2` inlined; combat p95 **16.79–16.83**, 0–1 frame over 20 ms. Atlas at 4444: switches **8–15 → 3.7–4.7**, `sub` 1.4 ms, `evict/reload/fail` **0/0/0** | `done` |
| [P14-S5 — Audio underruns](../../sprints/104-phase14-audio-underruns.md) | **closed**: counter proven by mutation; 2 real events/300 s at 40 ms gaps; 2048-block arm rejected (audible); pinning the worker gives 0 events but costs 1.4 fps, so it is opt-in (`PSP_AUDIO_WORKER_PRIO`) and the default trades the events for frames | `done` |
| [P14-S6 — Cheap audio mix](../../sprints/105-phase14-cheap-audio-mix.md) | **closed on the metric**: the converter, not the mixer, cost 351 µs/callback; stateless and mono→stereo fast paths take it to 176 µs (stream read 579 → 90 µs); default worker now **17,873 frames / 0 underruns in 300 s**; pin stays opt-in; 613/284 gates exact | `done` — T4's card copy superseded by libmeaudio |
| [P14-S7 — Wolfenstein 3D through raylib](../../sprints/106-phase14-wolf3d-raylib-presentation.md) | **dropped 2026-12-15**: abandoned at the user's request; 3/8 completed (T0 build form, T1 raylib presentation, T6 6.3 ms/frame presentation measurement), T2–T5 and T7 abandoned. Historical evidence remains in the sprint file; port stays outside this repo and is not maintained | `dropped` |

The order is deliberate: the seam and the display decision first, because every later measurement is taken
through them; assets and audio next, because they decide whether the port fits at all; validation last, because
it measures a build that is no longer moving.

## Exit criteria

- [x] P14-S1: title scene and one stage frame render correctly, input works, 600 frames without a crash
- [x] P14-S2: texture set fits with zero allocation failures (`fail=0` at 4444 + atlas); 8 px text matches;
      0 audio dropouts in 300 s on the default worker after P14-S6 (was 5 at phase close; the audio conversion
      fast path removed the starvation)
- [x] P14-S3: a 10-minute deterministic run reaches game over with stable heap and VRAM, 60 fps and p95 recorded
- [x] two identical captures for the title and the first stage, archived with the build number
- [x] no change to raylib's public API beyond `PSP_SetTextureFormat`, which has its own sprint (103)
- [x] the library's own gates still pass on the same install (`basic_shapes` 284, `batch_check` 613, `scene_2d` PASS)

## Open decisions

1. **Display mode** — A (272, 1:1, centred; recommended) or C (tate, rotated). Settled in P14-S1 T1.
2. **Driver target** — the current pspgu (b37 on `master`) with `--texfmt=auto` (recommended) or the currently
   installed pspGL with all textures repacked to ≤512. Settled in P14-S1 T1.
3. **Port home** — `/home/psp/galaga-psp` (outside this repository), keeping upstream pristine. Settled in
   P14-S1 T2.
4. **Distribution** — local only until the upstream licence and asset rights are resolved. Recorded here as the
   standing assumption.

## Related

- [Memory map §5 — roadmap](../../memory-map.md#5-roadmap) and [§7 — reference sources](../../memory-map.md#7-reference-sources-read-only-outside-this-repo)
- [Phase 6 — Textures and VRAM](../06-textures-vram/index.md), [Phase 7 — 2D specialisation](../07-2d-specialisation/index.md)
- [Phase 8 — Input](../08-input/index.md), [Phase 9 — Audio](../09-audio/index.md)
- [Phase 13 — Samples porting](../13-samples-porting/index.md) for the asset-staging and input-remap patterns
- [Sprint template](../../templates/sprint.md)

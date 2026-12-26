# Environment, toolchain and device

Operational facts for this machine and this console: what is installed, where, and how a build reaches the
hardware. Design facts live in the [memory map](memory-map.md) (§3 hardware limits, §10 compute units) and the
reference material index is §11 there — this page does not repeat them.

Last verified: 2026-12-25.

## Host

| item | value |
|---|---|
| OS | Ubuntu 24.04.4 LTS, x86_64, 20 cores |
| pspdev | `/home/psp/pspdev`, release **v20261101** |
| toolchain tarball | `pspdev-ubuntu-latest-x86_64.tar.gz`, sha256 `5dc9d785a5fd490ee9d5204b90f715efb6c46940ba3944036bbef9c993c17713` (matches the published release digest) |
| compiler | `psp-gcc 15.2.0` |
| PSPSDK | `/home/psp/pspdev/psp/sdk` |
| exports | `PSPDEV` and `PATH` in `~/.bashrc`; the archive also carries `usbhostfs_pc` and `pspsh` |
| PPSSPP | **not installed** — it answers "does it render", never "how fast" or "how much" |
| docs venv | `/home/psp/mkdocs-venv` (MkDocs 1.6.1 + Material 9.8.2), nothing installed system-wide |
| asset cooker | `tools/psp-asset/psp-cook` (Python 3.11+, Pillow 10.2 with FreeType; `ffmpeg` optional only for compressed audio) — `cook`, `texture`, `mesh`, `audio`, `font`, `tilemap`, `model`, `inspect`, `verify`; host-only, never linked into the device library. Cooked fixture tests: `python3 -m unittest discover -s tools/psp-asset/tests -v`; device gates `psp-tests/cooked_asset_probe`, `cooked_media_probe`, `cooked_tilemap_probe`, `cooked_model_probe` (`make fixtures` then `make NATIVE=1`) |

```sh
export PSPDEV=/home/psp/pspdev
export PATH=$PATH:$PSPDEV/bin
```

## Device

- **PSP-1000**, 32 MB. Partition 2 is 25,165,824 B total and **25,149,440 B free** with PSPLink idle.
- Firmware **6.60**: `sceKernelDevkitVersion()` returns `0x06060010`.
- **ARK-family custom firmware**, established from export evidence rather than a version string: the
  `SystemControl` module (kernel, attr 2007) exports `syslib`, `KUBridge` and `SystemCtrlForUser` — the
  PRO/ARK lineage. `sctrlHoroscope` is resident, and `flash0:/kd/horoscope.prx` (3,248 B) is the only
  non-stock file found in `flash0:/kd`.
- The exact ARK version is **not readable** from the host or from PSPLink: no `SETTINGS.TXT` on the stick,
  `ms0:/PSP/SYSTEM` empty, no version-bearing module name among the 50 loaded, and `strings` on
  `horoscope.prx` yields only `sctrlHoroscope`. `modexp` prints NIDs, not names. Read it from the console's
  own CFW menu rather than guessing.
- Because `ms0:/PSP/SYSTEM` is empty, ARK reads its settings from the **flash copy**, not the stick. Harmless
  on a 32 MB model (high memory is never granted on a PSP-1000); it is the same fallback that silently gives
  a 64 MB console 24 MB when a stick mounts slowly.
- `satellite.prx` in `flash0:/vsh/module` is stock Sony (`~PSP`, `VshCtrlSatelite`), not an ARK file.
- No rumble motors, no analog triggers, one nub (raw 0–255 per axis).

## Memory facts (measured on this console)

- **`PSP_HEAP_SIZE_KB` is honoured.** `PSP_HEAP_SIZE_KB(1024)` costs 1,465,856 B off the partition:
  1 MB heap + 256 KB main-thread stack + 4 KB thread. Measured `entry free=23,683,584 max=23,421,440`.
- **With the auto heap the program sees ~768 KB free** (782,336 / 786,432 measured) even on a fresh console:
  libcglue takes `largest − 512 KB` at module init, *before* `main`. Moving the counter call to the top of
  `main` changes nothing. Declare the heap instead of chasing the read point.
- **Bulk-2D slot BSS fits both profiles.** With the P18-S3 default `RLPSP2D_MAX_SPRITES=8192` `rlpsp_2d.o` BSS is 791,360 B (slots 786,432 B; −393,216 B vs the 12,288 build); `RLPSP2D_MAX_SPRITES=12288` opt-in restores 1,179,712 B (+393,216 B); `16384` is 1,572,928 B (+786,432 B). A 12,000-sprite `psp_2d_bunnymark` PRX (ELF BSS 2,676,408 B) boots and runs on the PSP-1000 32 MB (resident partition free 782,336 B / max 524,288 B, identical on Street); idle partition 2 is 25,149,440 B on Lane A and 57,655,296 B on Lane B.
- **`kill` in pspsh leaks the module's heap.** After killing one auto-heap module the partition stayed at
  1,202,944 instead of returning to 25,149,440. `reset` restores it exactly. Reset before any measurement.
- `mallinfo()` returns `arena=0 fordblks=0` here — unusable as a heap probe. `modinfo` works and gives the
  load address and segment size.

## Getting a build onto the console

**Memory stick (USB mass storage).** Device enumerates as `054c:01c8`; `1.9 GB` vfat on `/dev/sda1`.

```sh
sudo mount -o uid=1003,gid=1003,umask=000 /dev/sda1 /home/psp/psp-stick
```

`uid`/`umask` are what make the mount writable by uid 1003 — without them it is owned by root and deploys
fail. `psp` has `(ALL : ALL) NOPASSWD: ALL` (check with `sudo -n -l`; a single `sudo -n true` probe was
misleading once). Stick contains `MEMSTICK.IND` and `PSP/GAME/{ray,runtime2d}`. Always `sync`, verify both
sides of a copy, and `umount` before unplugging: an interrupted FAT copy costs a corrupt stick and can cost a
silent fallback to the small memory partition.

`hello-psp/deploy.sh` does copy → `sync` → sha256 both sides; it refuses to run if `PSP_MS_ROOT` is not a
mount point.

**PSPLink (USB).** Device enumerates as `054c:01c9`; the udev rule in `/etc/udev/rules.d/50-psplink.rules`
gives `MODE="0666"` and a `/dev/psp` symlink. `ms0:/PSP/GAME/psplink/psplink.ini` has `resetonexit=0`.

## PSPLink workflow

This is the version that works. Sprint 001 paid for every line.

```sh
# start in the directory you want as host0:
usbhostfs_pc &

pspsh -e "reset"                        # clean partition, no leaked heap

# run, keeping the log alive; NEVER send 'exit'
( printf './app.prx\n'; sleep 30 ) | pspsh

# capture only once the app has stopped drawing (see below)
pspsh -e "scrshot host0:/shot.raw"

# next run
pspsh -e "reset"
```

- **`exit` is PSPLink's shutdown command**, not a shell logout. Sending it ends the session and drops the
  console to the XMB; the USB device disappears. Let the pipe close on EOF instead — pspsh disconnects and
  PSPLink stays. `pspsh -e "cmd"` is safe: it never sends `exit`.
- **End a session on the last rendered frame.** Do not send shell `exit` and do not `reset` after the final run;
  leave the last app sleeping at `DONE` with its frame on screen. The next `reset` returns to the PSPLink
  Bootstrap/banner screen with the link still alive (the banner screen itself is black, not a crash). Reaching
  the XMB via shell `exit` requires relaunching PSPLink manually from the Memory Stick.
- **Keep the shell attached for the whole run.** `pspsh -e "./app.prx"` returns immediately and the app's
  `TRACELOG` output is lost; a crash then looks exactly like a hang.
- **The app must not call `sceKernelExitGame`.** `resetonexit=0` only suppresses the reset loop (the log line
  becomes `sceKernelExitGame caught!` instead of `Resetting psplink`); the session still ends. Tests log
  `DONE frames N` and call `sceKernelSleepThread()`, staying resident, so the host keeps control.
- **Do not `scrshot` while the app is rendering** — it freezes the app a couple of seconds later. Verified:
  two captures 2 s apart were pixel-identical on an animating demo, and the frame log stopped at the capture.
  Capture after `DONE`, when the app is asleep and the framebuffer holds the last frame.
- `reset`, never `kill`, between runs.
- If PSPLink does go away, relaunch it on the console: **Game → Memory Stick → PSPLink**.
- Verified end to end: two consecutive `run → DONE → reset → run` cycles both logged `DONE frames 600  fps 30`
  with PSPLink enumerated throughout.

### Driver switching and capture (sprint 014 corrections)

- `tools/pspgu-build.sh` installs pspgu over `$PSPDEV/psp/lib/libGL.a`; `--restore` puts pspGL back, and
  `--check` reports which is installed. The current default state is **pspgu installed** (`b64`,
  `4903f2d0…`); the shipped pspdev pspGL archive is kept at `$PSPDEV/psp/lib/libGL.a.pspgl-backup` and
  `tools/pspgl-build.sh` rebuilds the fork. The fork's content hash is `2ab7378e…` when built with the
  `/home/psp/pspdev` prefix and `ae8398e7…` when built with the `/home/psp/pspdev-street` prefix (same
  commit `ae9a668`, flags and `psp-gcc 15.2.0`; the install prefix is in debug info).
- The backup test was broken until sprint 014: it piped `grep -c pspguBeginFrame` (output `0`/`1`) into
  `grep -q pspgu`, so every pspgu install overwrote the pspGL backup with pspgu. An A/B could then measure
  pspgu against itself. `--restore` now refuses an archive containing `pspguBeginFrame`; rebuild pspGL from
  its pinned commit with `tools/pspgl-build.sh`.
- **Check the build marker before trusting a run.** The boot line is
  `[PSPGU] GU up: pspgu bNN, ...`. If it is not the build you just made, the archive is stale:
  `tools/pspgu-build.sh --verify-install` compares the installed object bytes with a fresh build. The content
  hash in `--check` covers symbols only, so it does **not** change when code changes.
- **`scrshot` writes its BMP in BGR byte order.** When comparing it with a `glReadPixels` PNG of the same
  frame, swap the capture's channels first; the two then agree within one 5-6-5 step (measured max 7).
- **`glReadPixels` reads the last completed frame** when called after `EndDrawing`, which is the frame the
  display received. Called while a list is open, it finishes and waits for that list and reads the current
  draw buffer. It is a diagnostic path, not a per-frame call.
- The display uses **three framebuffers** and switches with `PSP_DISPLAY_SETBUF_NEXTHSYNC` after the vblank
  wait. `NEXTFRAME` delays the switch by a full vblank, which makes the display read the buffer the next frame
  is drawing: the symptom is a torn horizontal band, visible only while the app is moving.

## Building

```sh
cd /home/psp/raylib-psp/src && make PLATFORM=PLATFORM_PSP     # -> libraylib.a
cp libraylib.a $PSPDEV/psp/lib/libraylib.a                    # samples resolve -lraylib here
for h in raylib.h rlgl.h raymath.h psp_raymath.h rcamera.h; do cp src/$h $PSPDEV/psp/include/$h; done
cp -r src/platforms $PSPDEV/psp/include/     # rlgl.h includes platforms/rlpsp_batch.h
```

- Stage **headers as well as the archive**: samples compile against `$PSPDEV/psp/include`, so an unstaged
  header silently builds a 5.5-era app against a 6.x library. Since P10-S25 the staged `rlgl.h` includes
  `platforms/rlpsp_batch.h`, so `src/platforms/` must be staged too or every sample fails to compile
  (`fatal error: platforms/rlpsp_batch.h: No such file or directory`).
- Apps pass `PSP_LARGE_MEMORY=0`; the PSPSDK default writes `MEMSIZE=2`, a 40 MB request on a 32 MB console.
- **Opt-in VFPU raymath (P11-S13/S14/S15):** apps that want the PSP VFPU math header include
  `raylib.h` first, then `psp_raymath.h` instead of `raymath.h` (or build with
  `USE_PSP_RAYMATH=1` where the Makefile has the switch). `PSP_RAYMATH_VFPU=0` restores the
  scalar implementations. `PSP_RAYMATH_CORE=1` (default since P11-S15, Sprint 145) builds
  `rcore.c`/`rmodels.c`/platform mesh code against `psp_raymath.h`; 3D showcase work dropped
  14.52→9.33 ms with identical hashes/captures. `PSP_RAYMATH_CORE=0` is the scalar-core
  control/fallback. `PSP_SinCos`/core math require the calling thread's VFPU attribute
  (`PSP_RaymathInit()` once per thread or `PSP_THREAD_ATTR_VFPU`); see [VFPU math](recipes/vfpu-math.md).
- Backups of what pspdev shipped, restorable: `/home/psp/libraylib-pspdev-5.5.a.bak`,
  `/home/psp/libraylib-pspdev-5.5-headers/`, and the 6.2-validated archive
  `/home/psp/libraylib-psp62-validated.a.bak`.
- Staged at the time of writing: the default **native `-O3`** 6.5-dev cooked-default build — Lane B
  `sha256 1908d153…` (4,089,948 B), Lane A `e977d7be…` (4,088,932 B), headers `RAYLIB_VERSION "6.5-dev"`.
  `PSP_COOKED_ASSETS=1` is the standard default since P17-S1 (Sprint 164); raw-default archives
  `bc08fe61…` (Lane B) / `1d3e63ca…` (Lane A) are kept in `/home/psp/evidence/p17s1/` as the `=0` control.
- **pspgu is the installed `libGL.a` / `libpspgu_native.a`.** The in-tree driver (`tools/pspgu`, version **b66**)
  is installed with `tools/pspgu-build.sh`; `PSPGU_VFPU` defaults to `1` (`PSPGU_VFPU=0` restores the scalar
  clip/matrix path), `PSPGU_QUEUE` defaults to `1` (P10-S53: zero-copy merged runs in the per-list arena plus
  async `GU_SEND` submission; `PSPGU_QUEUE=0` restores the direct control), and the final install verifies clean
  with content hash `58ed0183…` (b65 fixed the software-clip clean-run emitter to keep `GU_INDEX_16BIT` on indexed draws; b66 initialises disabled `ClipV` attributes so FPU garbage cannot trap in `clipLerp`). `--check` reports a **content hash over the archive's object bytes** and, on a
  second line, the **legacy symbol hash** that b43–b48 records quote — the two are not comparable.
  `--verify-install` compares the installed objects with a fresh build. pspGL is kept at
  `$PSPDEV/psp/lib/libGL.a.pspgl-backup`; `--restore` puts it back. Another session can switch this library: run
  `--check` before any renderer gate build.
- **Link lines.** The default native app links
  `-lraylib -lpspmath -lpng -lz -lpspgu_native -lpspgum -lpspgu -lpspvfpu -lpspge -lpspdisplay -lpspctrl -lpsppower`
  and then `-lpspaudio -lpthread -latomic`. The GL control (`RLPSP_NATIVE=0` library + `NATIVE=0` app) links
  `-lraylib -lpspmath -lpng -lz -lglut -lGLU -lGL -lpspgu -lpspvfpu`. Direct-GL probes stay on the GL-only Makefile
  defaults and require the `RLPSP_NATIVE=0` archive. The five pspgu-only hooks (`pspguGetTextureFormat`,
  `pspguSetTextureFormat`, `pspguSetDepthBias`, `pspguLoadCookedTexture`, `pspguResidencyStats`) are guarded
  by `RLPSP_NATIVE` since the P12 follow-up (`98a32fd50`): the GL control archive returns 8888 for the format
  query, no-ops the setters, returns a zeroed cooked texture and zeroes residency, so it links against pspGL
  without the P12-S1 shim. `rlpspSetForceCleanHint(1)` marks the next `DrawMesh` as inside the guard band so the
  driver skips its per-triangle clip scan (used by the camera-aligned ocean in `psp_3d_pirate_seas`); the baked
  `DrawMeshInstanced` batch now also restores the texture binding for untextured materials.
- **Sample link (`PSP_GC_LINK`, default `1`, P18-S4 / Sprint 168).** `psp-tests/samples/Makefile.inc`
  appends `-Wl,--gc-sections`; the library is compiled with `-ffunction-sections -fdata-sections`
  (`PSP_GC_SECTIONS=1`), so unused library functions are dropped (sample PRX 1.79→0.50 MB, 0 px
  change). The libmeaudio merge in `src/Makefile` runs
  `python3 tools/psp-elf-retain.py kcall.S.obj .lib.stub` (sets GNU OSABI + `SHF_GNU_RETAIN`) —
  without it ld GCs the `kcall` import table and the ME audio bridge silently becomes no-ops
  (`meLibDefaultInit()` returns success, no sound, `UpdateAudioStream` backpressure). Set
  `PSP_GC_LINK=0` to keep every section.
- **Sample fast trig (`TRIG_VFPU`, default `1` in 2D showcase/storm since P18-S4).** The 2D
  showcase and storm Makefiles default to `PSP_SinCos()` (`TRIG_VFPU=1`; `=0` restores libm
  `sinf`/`cosf`). `InitWindow()` calls `PSP_RaymathInit()` on the main thread; worker threads
  calling `PSP_SinCos`/core math need `PSP_RaymathInit()` or `THREAD_ATTR_VFPU`. Accuracy contract
  and measured values are in [VFPU math](recipes/vfpu-math.md).
- **Pre-Phase-5 pspGL fallback.** `TheMrIron2/pspgl` @ `ae9a668` built with
  `PSPGL_DLIST_SIZE_WORDS=8192`; rebuild with `tools/pspgl-build.sh` and check with `--check` (content hash
  `2ab7378e…` with the Lane A toolchain prefix, `ae8398e7…` with the Lane B prefix; the archive's own sha256
  changes every build because two objects embed `__DATE__`). Both shipped and fork pspGL export
  `glGetStatisticsuivPSP` (`GL_STATS_QUEUEWAITTIME_PSP`, `GL_STATS_CMDISSUES_PSP`) and
  `__pspgl_vidmem_avail()`; the Phase 2 harness uses them for `PSPGLSTATS queue_wait_us= cmd_issues=
  vram_free=` on the GL control arms.
- Test app: `psp-tests/basic_shapes` (bounded 600 frames, logs `DONE`, sleeps).
- **Single launcher / cooked corpus (P16-S1, 2026-12-25):** `psp-tests/launcher`
  builds one 480×272 EBOOT with **183 entries** (181 ported rows + 2 benchmarks):
  `make -C psp-tests/launcher NATIVE=1` → PRX 3,469,866 B / EBOOT 3,470,230 B
  (sha256 `619c89f6…` / `3eeb5196…`, cooked-default library). `LAUNCHER_SWEEP=1` builds a sweep test
  variant (`SWEEP=1`; `sweep_index.txt` `start end` range or all). Cooked siblings
  are produced by `python3 psp-tests/launcher/cook_assets.py <resource-dir>`
  (72 outputs verified, 69 deployed); P16-S1 validated 183/183 cooked entries. **P17-S1 (164):**
  `PSP_COOKED_ASSETS=1` is now the standard default (`=0` explicit opt-out, raw libs in
  `/home/psp/evidence/p17s1/`); the cooked-default launcher sweep is 183/183 (41 `ASSET: cooked`)
  and the `=0` arm 183/183 (0); gates exact (`basic_shapes 16e3726d…`, `batch_check b69830b8…`,
  `blend_gate PASS`), 6/6 cooked probes PASS; Galaga local port runs cooked-by-default from ms0
  (`25 ASSET: cooked`, 6 raw music, 60 fps, 0 audio underruns). Evidence `/home/psp/evidence/p17s1/`.

### Build switches for the batched path (sprint 007)

| switch | effect |
|---|---|
| `PSP_OPT` | optimisation level, **default `-O3`** (since sprint 053; `-O2` was the sprint 008–052 default). Measured 2026-12-14 on the default native fast-batch build: `-O3` 9.142 ms work at 700 cubes vs `-O2` 13.152 ms (400: 6.071 vs 6.872). Empty or `-O0` reproduces the sprint 001–007 measurements |
| `RLPSP_NATIVE` | **default `1`**: native PSPGU backend (`-DRLPSP_NATIVE=1`); `RLPSP_NATIVE=0` builds the GL 1.1 control archive |
| `NATIVE` | app/sample switch, **default `1`** in the raylib sample/probe Makefiles: links `libpspgu_native.a` and the native libs; `NATIVE=0` links `-lGL`. Direct-GL probes keep the GL default |
| `PSPGU_VFPU` | driver build switch, **default `1`** since 2026-12-14: enables the VFPU clip/matrix helpers in `gl_draw.c`; `PSPGU_VFPU=0` restores the scalar path |
| `PSP_INSTANCED_EXACT` | library switch, **default `0`**: `1` selects the exact guard-band classifier in `DrawMeshInstanced` (per-instance AABB classify/cull and `DrawMesh` fallback, pixel parity with the per-object reference; 700 cubes work 21.769 ms); `0` is the fast batch that trusts the GE clip |
| `PSP_CULL_FAST` | library switch, **default `3` since P18-S4 (Sprint 168)** (`1` before): `3` = visible-frustum interior pre-accept + exact fallback (3D 400/700/800 work 10.696/15.174/16.715→8.005/13.677/14.961 ms, hashes/gates exact); `1` = exact-only control; `0` legacy; `2` measurement-only trust-GE-clip |
| `PSP_GC_SECTIONS` | library switch, **default `1` since P18-S4**: adds `-ffunction-sections -fdata-sections` (library text 1,811,057→1,810,410 B); intended with sample `PSP_GC_LINK=1`; `0` keeps whole functions |
| `PSP_GC_LINK` | sample link switch, **default `1` since P18-S4**: `-Wl,--gc-sections` in `psp-tests/samples/Makefile.inc` (sample PRX ~1.8 MB→0.5 MB); `0` keeps every section |
| `TRIG_VFPU` | sample switch, **default `1` in `psp_2d_showcase` and `psp_2d_storm_street` since P18-S4** (others opt-in): `1` calls `PSP_SinCos()` (`PSP_TRIG_VFPU`); `0` restores libm `sinf`/`cosf` (showcase 4.896 vs 6.261 ms work, storm 7.256 ms, captures exact/0 px) |
| `PSP_BATCH_CAP` | library switch, **default `4096`** vertices per 2D batch: raising it to 16384 cut 7,000-sprite work only 14.011 -> 13.801 ms, so the default stays; exposed for A/B |
| `PSPGU_QUEUE` | driver build switch, **default `1` since P10-S53**: `1` builds each frame as a `GU_SEND` list and enqueues once per frame, removing the per-draw `sceGeListUpdateStallAddr` syscall (showcase 1500 work 9.709 vs 12.398 ms direct; all gates byte-identical). Merged runs now build zero-copy in the per-list arena via `pspguMergeAlloc`, with a two-template index cache, so the merged 400-cube path is at parity with direct (23.594 vs 23.665 ms same-session); `PSPGU_QUEUE=0` restores `GU_DIRECT`; driver `b59` |
| `PSP_BATCH=1` / `0` | **`1` is the default since sprint 009**: one static 4,096-vertex buffer, one `glDrawArrays` per texture run, 2-vertex sprites for axis-aligned quads. `0` is the immediate GL11 path — one `glBegin`/`glEnd` per primitive — kept as the reference arm; since P7-S10 it forces `RLPSP_NATIVE=0` because the native immediate entries are batcher inlines |
| `PSP_COOKED_ONLY` | library switch, **default `0`**: cooked-only profile (P15-S5/152) disables runtime image/font/model/audio decoders, generators, compression/automation/screen capture, routes loads through PSPA1 only and lazy-loads the default font (full text 790,052 B, −54.7 %); add `RAYLIB_MODULE_MODELS=FALSE RAYLIB_MODULE_AUDIO=FALSE` for the 2D trim (331,901 B, −81.0 %) |
| `PSP_2D_DIRECT` | library switch, **default `0`**: opt-in direct UV quad emitter arm (P7-S10); rejected as default (MODE=1 14.108 vs 13.267 ms) |
| `PSP_STATE_CACHE` | library switch, **default `0`**: opt-in native state change-cache arm (P7-S11); probe pixel-exact, storm writes 400→3, CPU neutral (−0.16 %), so default stays 0 |
| `PSP_BATCH_NO_SPRITES=1` | forces the two-triangle quad path inside the batch, so the `GL_SPRITES_PSP` primitive can be A/B'd at one optimisation level |
| `PSP_BATCH_TRACE=1` | logs every `rlPspBatchFlush` (texture, mode, vertex count, sprites emitted) and every deferred texture switch — the only way to see what a wrong frame actually submitted |
| `PSP_BATCH_LOCK=1` | wraps each batched draw in `glLockArraysEXT`/`glUnlockArraysEXT`. Measured: no effect on pspGL `ae9a668` (sprint 007 T5) |
| `PSP_COOKED_ASSETS` | library switch, **default `1` since P17-S1 (Sprint 164)**; `0` is the explicit opt-out: `1` makes `LoadTexture`/`LoadModel`/`LoadWave`/`LoadFontEx` resolve a `<path>.pspa` sibling beside the original asset (`cooked_*_probe`, `PSP_TryLoadCooked*`; model hook routes `.obj` to v1 kind 2 and `.gltf/.glb` to v2 kind 6); absent sibling falls back to the raw loader. Since P18-S3 (Sprint 167) resolution is a **single open** (`pspReadFileStatus`): open failure falls back to raw, an opened invalid sibling warns and returns the zeroed handle, and there is no separate `FileExists` probe (the old host0 probe cost 0.26 ms miss / 0.57 ms hit; Galaga 25-asset cooked boot 1,919→1,566 ms). Cook with `tools/psp-asset/psp-cook cook <src> --out <dir>`; see [cooked assets](recipes/cooked-assets.md) |

```sh
make PLATFORM=PLATFORM_PSP                                    # native default, -O3, batched, 2-vertex sprites
make PLATFORM=PLATFORM_PSP RLPSP_NATIVE=0                     # GL control archive
make PLATFORM=PLATFORM_PSP PSP_BATCH=1 PSP_BATCH_NO_SPRITES=1 # batched, triangles only
make PLATFORM=PLATFORM_PSP PSP_BATCH=0                        # reference library (immediate mode)
make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1                  # cooked-only full profile
make PLATFORM=PLATFORM_PSP PSP_COOKED_ONLY=1 RAYLIB_MODULE_MODELS=FALSE RAYLIB_MODULE_AUDIO=FALSE  # 2D cooked-only profile
make PLATFORM=PLATFORM_PSP PSP_OPT=-O0                        # reproduce the pre-sprint-008 numbers
```

`PSP_BATCH=1` is a **2D** mode: `rlNormal3f` is dropped, so lit 3D is unaffected only because the PSP build
lights nothing. Do not default it on before the samples with 3D content have been compared.

## Documentation site

`raylib-psp-docs.service`, `enabled` via `multi-user.target.wants`, runs as `psp` from the repo and serves
**http://0.0.0.0:8100** (LAN `http://192.168.0.147:8100`). Ports 8000/8080 belong to `docker-proxy`;
10000–10007 belong to usbhostfs/PSPLink.

```sh
sudo systemctl restart raylib-psp-docs
journalctl -u raylib-psp-docs -f
/home/psp/mkdocs-venv/bin/mkdocs build --strict     # what CI would run
```

- The source is `docs/psp/memory-map.md` inside the repo; `PSP_MEMORY_MAP.md` at the repo root is a symlink.
  Documentation must stay inside `docs/` or `mkdocs serve` will not watch it.
- First start failed with `status=226/NAMESPACE`: `ReadWritePaths` named `.cache`, which did not exist, and
  systemd cannot bind-mount a missing path. Keep that directory present.
- Hardening: `NoNewPrivileges`, `PrivateTmp`, `ProtectSystem=strict`, `ProtectHome=read-only`, writes limited
  to `site/` and `.cache/`.
- MkDocs reserves `/templates/` at the docs root (`_default_exclude = ['.*', '/templates/']`); files there are
  collected but built as "excluded", and `--strict` does not fail on it. Templates live under `psp/templates/`.

## Evidence

Device evidence is kept outside the tree, never committed:

| path | contents |
|---|---|
| `/home/psp/evidence/sprint001/` | `frame-060.raw`/`.png` — basic_shapes on 6.2, 284 colours; `psplink-banner.raw`/`.png` — the black screen that was PSPLink, not the app |
| `/home/psp/evidence/sprint002/` | created by sprint 002 |

## Known unknowns

- **Target frame rate is not stated.** Observed: a steady **30 fps** with `SetTargetFPS(60)` on a demo that
  draws ~12 shapes. Whether that is pspGL's `eglSwapBuffers` pacing or our `SwapScreenBuffer` lacking vsync
  handling is unresolved — a phase 2 question.
- PPSSPP is not installed; if it is wanted for yes/no checks, it is an AppImage from ppsspp.org.

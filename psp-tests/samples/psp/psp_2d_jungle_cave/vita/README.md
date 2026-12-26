# psp_2d_jungle_cave — PS Vita build (v2d)

This directory builds the same `../main.c` for PS Vita against v2d (native SceGxm 2D library,
raylib 6.2 2D subset); the PSP build stays the sample-root `Makefile`. See `../docs/sprint-001-psvita-port.md` for the plan,
tasks and evidence.

## Build

```sh
export VITASDK=/home/psvita/vitasdk
export V2D_DIR=/path/to/v2d            # v2d 2.2.0 checkout
cd psp-tests/samples/psp/psp_2d_jungle_cave
cmake -S vita -B build-vita -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DV2D_DIR=$V2D_DIR
cmake --build build-vita
```

Output: `build-vita/psp_2d_jungle_cave.vpk` (title `VJCV00001`, app "Jungle Cave"), saved data in
`ux0:data/VJCV00001/` (`log.txt`, `intothecaves.sav`, cached `shaders/`). The console needs the
user's own `libshacccg.suprx` at `ur0:data/external/libshacccg.suprx` or
`ur0:data/libshacccg.suprx`.

Options (cache variables): `CAVE_FRAMES` (default 0 = play until quit), `CAVE_VSYNC` (1),
`CAVE_LIGHTS` (1), `CAVE_LIGHT_DOWNSCALE` (2), `CAVE_TEST`, `TITLE_TEST`, `CAVE_FIXED_SEED`,
`CAVE_VITA_SHOTS`, `CAVE_PROFILE`, `GAME_TITLE_ID`.

## Controls

Same as PSP: D-pad/left stick move and climb, Cross jump, Square shoot, Start next cave/select,
Circle back. On Vita only, Circle or Select on the title screen quits the game
(`v2d_request_close()`); Start never exits.

## Assets

- `audio/creepy_cavern_crawl.ogg` — the 45 s 48 kHz stereo Vorbis render (v5, 8 channels, 6
  patterns, 23 samples) of the same "Creepy Cavern Crawl" arrangement as the PSP sample's
  embedded XM (`audio_data.h`), from `~/vita-work/creepy-cavern-crawl/music/creepy_cavern_crawl_preview.ogg`
  (sha256 `1266d0261d61a2a5a979b12500dded26d1a1549b53c654009d5ed0b96bed085e`). v2d streams
  OGG/MP3/WAV/QOA and has no XM/MOD decoder. `embed_blob.py` turns it into
  `build-vita/generated/audio_data_vita.{c,h}` at build time (`audio_creepy_cavern_ogg`).
- `sce_sys/` — LiveArea/icon assets based on the v2d template (indexed PNGs).

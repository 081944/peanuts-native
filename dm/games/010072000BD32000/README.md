# World of Final Fantasy Maxima (`010072000BD32000`)

Update 1.0.1 (`v65536`), SDK 4.5.0. Square Enix / Tose engine rendering through **NVN**, with CRI USM movies. Modules: `main` (`5767fd44…`), `subsdk0` (`ec958165…`, GLSLC), `subsdk1` (`30357805…`, NintendoSDK_movie), and `sdk` (`e01ad538…`, nnSdk 4.5.0).

## Shaders and layout

- **Modules.** 64-bit NPDM with `sys_resource 0x0` (no virtual address memory), standard 4 GB layout (`mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `mem_used 0x4800000` for the 72 MB of rewritten modules).
- **Shaders.** 11,529 unique shaders (`4,336` vertex, `7,190` pixel, `2` compute, `1` geometry): `8,501` in `masterNX64/GxArchivedFile001.dat` (a Square Enix `GDAT` archive wrapped in `NXZR` when RomFS is Zstd-packed, holding raw GLSLC outputs and `BILZ`-compressed `\0bsp` / `\0bsv` / `\0kps` NVN shader blobs) plus `3,028` embedded in `main`.

## Found on this game

- `NXZR` raw-chunk fallback and `GDAT` (`BILZ` + `GLSLC`) archive reading in `dm/gfx/tools/shader_split.py`.
- `ccmp` jump-table bounds recognition in `dm/tools/patch_nso.py` (`main+0x460768`: `cmp w18, #0; ccmp w13, #0xd, #2, ne; b.hi`).

## Open

- `nvnBlendStateSetAdvancedNormalizedDst` is logged as unimplemented (`[RED]`, non-fatal on the title screen).

## Frame rate

- **60 fps gameplay with automatic 30 fps cutscene hold (`game.tsv` + `patches.py`):** Gameplay uses real delta-time (`Timer->dt = 1/measured_fps`, `Timer->frameScale = measured_fps/30`), so `present_interval display` unlocks smooth 60 fps at normal speed. In-engine cutscenes set `Timer->constFrameRateFlag` (`[x19, #0x100] = 1` via `setEnableConstFrameRate` / `main+0x4b88d0`) and step at a fixed `1/30 s` per rendered frame. A `FRAME_STEP` stub at `main+0x6a8c08` publishes `constFrameRateFlag` to `dm_fps_state+0x24` with elapsed-step mode (`+0x3c = 1`), so `hle_fpslock.c` automatically holds 30 fps during fixed-rate cutscenes and pre-rendered movies while keeping gameplay at 60 fps.

## Android dedicated APK

- **Configuration:** `android/games/010072000BD32000/` builds `dev.nxnative.android.woff` (`World of Final Fantasy Maxima`), using the shared host, bundled Turnip, rounded-square control icon (`ic_woff`), and game-local paths under `/sdcard/Games/WorldOfFinalFantasy` (`android-pack`, `save`, `RomFS`, `updates/65536/exefs`, seeded language `zh-Hans`).
- **Verification (2026-12-02):** `pack_android.py` rewrote `main`, `subsdk0`, `subsdk1`, and `sdk` (v65536 / display 1.0.1) and built all 11,529 shaders (7,190 pixel, 4,336 vertex, 2 compute, 1 geometry; 11,959 SPIR-V modules, all valid for `spirv-val`, inputs `9f0934257e3e`). On an Adreno 740 with bundled Turnip (Mesa 26.0.0-devel, driver ID 18) on Peanuts Native 0.1.10, the dedicated debug APK ran gameplay at locked **60.0 fps** (`interval 1 100 %`, frame time p50 `16.66 ms`, GPU busy p50 `6.5 ms`, 152 graphics + 2 compute pipelines, 0 failed) with texture flickering resolved and cutscenes automatically held at normal 30 fps speed, and was force-stopped afterwards. The system driver was not tested.

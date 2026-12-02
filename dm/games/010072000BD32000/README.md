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

## Android dedicated APK

- **Configuration:** `android/games/010072000BD32000/` builds `dev.nxnative.android.woff` (`World of Final Fantasy Maxima`), using the shared host, bundled Turnip, rounded-square control icon (`ic_woff`), and game-local paths under `/sdcard/Games/WorldOfFinalFantasy` (`android-pack`, `save`, `RomFS`, `updates/65536/exefs`, seeded language `zh-Hans`).
- **Verification (2026-12-02):** `pack_android.py` rewrote `main`, `subsdk0`, `subsdk1`, and `sdk` (v65536 / display 1.0.1) and built all 11,529 shaders (7,190 pixel, 4,336 vertex, 2 compute, 1 geometry; 11,959 SPIR-V modules, all valid for `spirv-val`, Vulkan chain `3ab42fe3d929`, inputs `9f0934257e3e`). On an Adreno 740 with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK reached the rendered 1920×1080 Chinese title screen at 30.0 fps (`interval 2 100 %`, over 1,450 frames) with `DM_LANG=zh-Hans` and `DM_SAVE=/sdcard/Games/WorldOfFinalFantasy/save`, and was force-stopped afterwards. The system driver and gameplay past the title screen were not tested.

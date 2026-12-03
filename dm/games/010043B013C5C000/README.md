# NEO: The World Ends with You

Title ID `010043B013C5C000`, update `1.03` (`v196608`), NintendoSDK `10.4.1`. Square Enix / h.a.n.d. Unity `2019.4.16f1` IL2CPP title on NVN.

## Files and shaders

- Modules: `main` (`59fdec2df3dffe4a8d2dc772025585b2`), `subsdk0` (`NintendoSDK_movie`, `84e50460493a12f26100e5150fbff271`), `sdk` (`nnSdk 10.4.1`, `d9add76fc264863d85fbbd1d70076c76`). `subsdk0` and `sdk` match Advance Wars 1+2: Re-Boot Camp (`0100300012F2A000`), so the existing SDK 10.4.1 patches in `dm/tools/sdk_patches.py` apply directly.
- NPDM declares 16 MB system resource (`sys_resource 0x1000000`, `IsVirtualAddressMemoryEnabled = true`); uses the 16 GB alias region layout (`mem_reserve 0x428000000`, `mem_alias 0x400000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`).
- Shaders: 25,543 unique shaders (21 compute, 2,402 geometry, 9,248 pixel, 13,872 vertex; 25,532 from `Data/` UnityFS bundles and serialized assets, 11 from `main`; 21 compute shader answer rows, 11 variation pairs).

## Android dedicated APK

- **Configuration:** `android/games/010043B013C5C000/` builds `dev.nxnative.android.neotwewy` (`NEO: The World Ends with You`), using the shared host, bundled Turnip, rounded-square control icon (`ic_neotwewy`), and game-local paths under `/sdcard/Games/NEOTWEWY` (`android-pack`, `save`, `RomFS`, `updates/196608/exefs`, `aoc/0`, `aoc/1`, seeded language `ja` for the Japanese-slot Chinese localization patch `CN_Patch` overlaid onto `RomFS/Data/StreamingAssets/Assets/`).
- **Verification (2026-12-03):** `pack_android.py` rewrote `main`, `subsdk0`, and `sdk` (v196608 / display `1.03`) and built all 25,543 shaders (21 compute, 2,402 geometry, 9,248 pixel, 13,872 vertex; 34,024 SPIR-V modules, all valid for `spirv-val --target-env vulkan1.3`, chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `db7fd3b81d58`). On an Adreno 740 with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK booted cleanly with `DM_LANG=ja` and `DM_SAVE=/sdcard/Games/NEOTWEWY/save` (244 graphics + 21 compute pipelines, 0 failed, `interval 1 100 %`, 54.0 fps during initial warm-up, GPU busy p50 3.7 ms, no unexpected `[RED]`/`UNIMPL`/`CRASH` lines). The imported save file (`gamesave`) retained its SHA-256 hash, and the app was force-stopped afterwards. The system driver and gameplay past the opening/title screens were not tested.

# LOLLIPOP CHAINSAW RePOP (`0100DD301A686000`)

<!-- PEANUTS: a Peanuts Native profile and note (Banana Native has none for this title). -->

Update v1310720 (the NSP names it 1.22) over the base game v0, SDK 20.5.17. Dragami Games, Unreal Engine 4.27, NVN; modules `main`, `subsdk0` (NintendoSDK_movie, which `main` imports from) and `sdk`. No add-on content.

**Status: bring-up.** The profile is the survey's guess (`dm/games/profile_guess.py`, `android/PER-GAME-NUP.md`) with this game's shader tables (below). The pack boots on an AYN Thor (Turnip) into its own title screen and the first playable scene; the note's Android section has the run.

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.22 (`v1310720`) | update | `89f76888939adcdf69f8b0e647d84cad` | the tables are this version's |

`sdk` `0023a1b06130cd795f7bc4613772af0a`, `subsdk0` `ab62fe8edd07a6a293f885d54359e559`; `main.npdm` declares 80 MB of system resource.

## Files and shaders

- An IoStore container, `lollipop/Content/Paks/pakchunk0-Switch.utoc` / `.ucas` (the profile's `romfs_marker`), beside `pakchunk0-Switch.pak` and `global.utoc` / `.ucas`, as [Minecraft Dungeons II](../0100A7C01B792000/README.md).
- The RomFS is 111 files: the containers, 99 Bink movies (`.bk2`) and the UFS/NonUFS manifests.
- The shaders are in the container's two shader libraries, `ShaderArchive-Global-SF_GLSL_SWITCH_MOBILE-SP_GLSL_SWITCH_MOBILE` (1,916) and `ShaderArchive-lollipop_Chunk0-SF_GLSL_SWITCH_MOBILE-SP_GLSL_SWITCH_MOBILE` (8,166), Oodle-compressed (`shader_groups ShaderArchive-Global-=global ShaderArchive-=game`).
- **How the tables were made (Windows):** `unoodle` ([dm/third_party/ooz](../../third_party/ooz/README.md)) decoded both libraries in 4.9 s (10,082 records), and `shader_split.py` with `DM_UE_DECODE` on the decoded archives found **9,828 unique shaders** (compute 1,208, pixel 7,712, vertex 908; game 7,921, global 1,907; 1,816 variation pairs, 906 vertex shaders padded). ooz is not the game's own Oodle and its output has no checksum; the phone can check the tables against its own decoder (Prepare), which this pack does not do.

## Android dedicated APK

- **Configuration:** `android/games/0100DD301A686000/` builds `dev.nxnative.android.lollipop` (`LOLLIPOP CHAINSAW RePOP`), using the shared host, bundled Turnip, rounded-square control icon (`ic_lollipop`), and game-local paths under `/sdcard/Games/LollipopChainsawRePOP` (`LollipopChainsawRePOP.nup`, `android-pack`, `save`, seeded language `zh-Hans`). The single-file `.nup` (6.33 GiB, one package `update/1310720`, 111 files) is the base NSP and its 1.22 update merged; no language was trimmed.
- **Pack:** `pack_android.py` rewrote `main`, `subsdk0` and `sdk` and built all 9,828 shaders (12,944 modules, every one valid for `spirv-val --target-env vulkan1.3`; chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `3c675539b2d1`). Library 83.3 MB (265.1 MB of SPIR-V before compression), pack 217.8 MiB.
- **Verification (2026-12-06):** on an AYN Thor (Adreno 740) with bundled Turnip (Mesa 26.0.0-devel `git-5ac41be677`, driver ID 18, Vulkan 1.4.335) the dedicated debug APK booted straight from `LollipopChainsawRePOP.nup` (`DM_ROMFS …nup:update/1310720/romfs`, `DM_SAVE=/sdcard/Games/LollipopChainsawRePOP/save`): the title screen (`GAME START`, `© DRAGAMI GAMES`), the opening cutscene with Chinese subtitles (「没错！就是我的生日！今天我满18岁咯！」), then the options menu in Chinese. 6,984 frames, `interval 1 100 %`, 59.6 labels a second (59.8 in the last window), 2 dropped frames of 300, frame time p50/p95 16.80/18.50 ms, GPU p50/p95 4.28/5.85 ms, 139 draws and 7 render passes a frame, 0 failed pipelines, 0 audio underruns, memory footprint 1,808 MiB, and 0 `[RED]` lines beyond the 13 expected `not yet on Android` stubs. The app was force-stopped afterwards. A second start (this build, `zh-Hant`) reached the title again at 59.5 fps; readiness reads WARN because the profile's status row is `bring-up` (`missing (degraded): Status on Android`).
- **The game's NACP has no language the phone asked for as Simplified Chinese** (`0xb0fd`; the launcher's note `the game's NACP languages 0xb0fd lack the one asked for`): the launcher falls back to Traditional Chinese, and the game's menus are Traditional (`選項`, `音量`, `字幕`) while the opening movie's subtitles came out Simplified. `peanuts-auto.json` seeds `zh-Hant`, the language the game names.
- **The launcher's card showed its letter tile (`L`), not the icon,** on the first start (`ic_lollipop.png` is in the APK and is the game's cover). Not checked again: the card is only up while a library page shows, and this game starts straight into the title.

## Open

- **The 5.7 GB `.ucas` could not be scanned whole on this PC (7.4 GB of RAM):** the first split ended with `[RED] lollipop/Content/Paks/pakchunk0-Switch.ucas: MemoryError`, which cost no shader (they all come from the decoded libraries) but the file's whole-file scan. The tables were made on a copy of the RomFS without it (109 files of at most 200 MB); a machine with more memory runs the same split on the real RomFS. The power-of-two-free threshold the split scans a file at is not a profile key.
- **`unoodle` has no Windows build:** it is POSIX (`mmap`, `mprotect`, `sysconf`) and its pipes are text-mode in the C runtime. The PC build here used a small `sys/mman.h` shim over `VirtualAlloc` and binary `stdin` / `stdout`, outside the tree, with the pinned `kraken.cpp` and the same compiler flags otherwise. A Windows build in `dm/third_party/ooz` would make this the default.
- The memory keys are Unreal's survey guess (`mem_reserve 0x1028000000`, `mem_alias 0x1000000000`, `app_pool 0xCD500000`); the heap check has not run.
- Not tested: a level past the opening, the movies, save and load.

# LIVE A LIVE

Title ID `0100C29017106000` (JP/Asia edition), update `1.0.1` (`v65536`), NintendoSDK `12.3.2`. Square Enix / historia HD-2D title on Unreal Engine 4.27 / NVN (`Richard`).

## Files and shaders

- Modules: `main` (`74f3ceda545e5dee5e1a09cb08ba3a15`), `subsdk0` (`NintendoSDK_movie`, `dade22cfe6f24efe62d76409522c850b`), `sdk` (`nnSdk 12.3.2`, `5bcf525f24eb28658a8d67ac27800d9b`).
- NPDM declares 80 MB system resource (`sys_resource 0x5000000`); uses the same Unreal Engine 4.27 / SDK 12.3.2 memory layout as OCTOPATH TRAVELER II (`mem_reserve 0xF0000000`, `mem_alias 0xC8000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`).
- Shaders: 14,736 unique shaders (166 compute, 12,404 pixel, 2,166 vertex; 13,622 game, 589 global, 493 engine from `Richard/Content/Paks/Richard-Switch.pak`, 32 in `main`; 166 compute answer rows, 4,332 variation pairs).

## Frame rate and resolution

- Uses `fps_target 60` so `hle_fpslock.c` writes Unreal Engine 4's `t.MaxFPS 60` and `rhi.SyncInterval 1` console variables, unlocking 60 fps (`present_interval 1`).
- `patches.py` overrides the parsed width/height loads in `r.SetRes`'s sink (`main+0x2e10be0`, `+0x2e10bfc`, `+0x2e10c20`) to `1280x720`, keeping Docked (`SwitchConsole`) graphics settings (ambient occlusion and grass cull distance) while rendering and presenting at native `1280x720`.

## Android dedicated APK

- **Configuration:** `android/games/0100C29017106000/` builds `dev.nxnative.android.lal` (`LIVE A LIVE`), using the shared host, bundled Turnip, rounded-square icon (`ic_lal`), and game-local paths under `/sdcard/Games/LiveALive` (`LiveALive.nup`, `android-pack`, `save`, seeded language `zh-Hans`). The single-file Zstd `.nup` (4.33 GiB, 102 files in `update/65536`) trims 10 unused non-CN/JP/EN tutorial Bink videos (`MOV_T_UI_Tutorial_*_{DE,ES,FR,IT,ZHKO}00.bk2`, 34.33 MB) while keeping Simplified/Traditional Chinese, Japanese, English, and all shared movies and assets intact.
- **Verification (2026-12-04):** `pack_android.py` rewrote `main`, `subsdk0`, and `sdk` (v65536 / display `1.0.1`) with the Docked 720p `r.SetRes` cuts and built all 14,736 shaders (166 compute, 12,404 pixel, 2,166 vertex; 16,820 SPIR-V modules, all valid for `spirv-val --target-env vulkan1.3`, chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `49439af9f89f`). On an AYN Thor (Adreno 740) with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK booted directly from `LiveALive.nup` (`DM_ROMFS=/sdcard/Games/LiveALive/LiveALive.nup:update/65536/romfs`, `DM_LANG=zh-Hans`, `DM_SAVE=/sdcard/Games/LiveALive/save`) in Docked mode at `1280x720` (`WindowInitialize swap chain 3 textures, interval 1, first 1280x720`), reaching the Simplified Chinese autosave notice screen at `interval 1 100 %` (`60.0 fps`, GPU busy p50/p90 `1.9/3.2 ms` vs `4.2/7.2 ms` at 1080p, GPU clock floor `0 %`, 0 failed pipelines, no unexpected `[RED]`/`UNIMPL`/`CRASH` lines), and was force-stopped afterwards. The system driver and in-game chapters were not tested.

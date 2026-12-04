# Valkyria Chronicles 4

Title ID `0100C11009378000` (JP/Asia edition, *戦場のヴァルキュリア4*), update `1.0.1` (`v65536`), NintendoSDK `4.5.0`. SEGA CANVAS Engine on `nn::gfx` / NVN.

## Files and shaders

- Modules: `main` (`13197ccf3745e1c5afef8383187708e2`), `subsdk0` (`NintendoSDK_movie`, `73f98f5f7a34d4c520bda7c1a19cd9bd`), `sdk` (`nnSdk 4.5.0`, `d95547528dcd684e2813ec83d338a472`).
- NPDM declares 0 MB system resource (`sys_resource 0x0`, `IsVirtualAddressMemoryEnabled = false`); uses the standard 4 GB memory layout (`mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`).
- Shaders: 6,870 unique shaders (3,435 pixel, 3,435 vertex; 6,712 `NSGZ` gzip-wrapped `BNSH` shaders in `/FEN_0000.CPK/FENRIR_SHADER_NEW_NX64_.HSG`, 158 in `main`).

## Found on this game

- SEGA CANVAS `NSGZ` gzip-wrapped `BNSH` shader container support in `dm/gfx/tools/shader_split.py`.

## Frame rate

- The SEGA CANVAS engine couples game logic and animation speed to its native `present_interval 2` (30 fps) step; forcing `present_interval display` / 60 fps runs gameplay at 2x speed. The profile therefore keeps native 30 fps for 1x game speed, and `android/games/0100C11009378000/assets/peanuts-auto.json` seeds LSFG 2x frame generation (`lsfg: true`, `lsfg_mult: 2`) for 60 fps display once `Lossless.dll` is placed in a known folder.

## Android dedicated APK

- **Configuration:** `android/games/0100C11009378000/` builds `dev.nxnative.android.vc4` (`Valkyria Chronicles 4`), using the shared host, bundled Turnip, rounded-square control icon (`ic_vc4`), and game-local paths under `/sdcard/Games/ValkyriaChronicles4` (`ValkyriaChronicles4.nup`, `android-pack`, `save`, seeded language `zh-Hant`). The single-file Zstd `.nup` (8.70 GiB, 10 packages: `update/65536` plus all 9 DLCs `0100c11009379001`–`005`, `065`, `068`, `06d`, `06f`) removes the 10 Korean CPKs (`*_KO.CPK`, 1,170.0 MB) while keeping Japanese and Traditional Chinese intact.
- **Verification (2026-12-03):** `pack_android.py` rewrote `main`, `subsdk0`, and `sdk` (v65536 / display `1.0.1`) and built all 6,870 shaders (3,435 pixel, 3,435 vertex; 7,193 SPIR-V modules, all valid for `spirv-val --target-env vulkan1.3`, chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `9fda8addf5d2`). On an AYN Thor (Adreno 740) with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK booted directly from `ValkyriaChronicles4.nup` (`DM_ROMFS=/sdcard/Games/ValkyriaChronicles4/ValkyriaChronicles4.nup:update/65536/romfs`, all 9 DLCs mounted, `DM_LANG=zh-Hant`, `DM_SAVE=/sdcard/Games/ValkyriaChronicles4/save`), rendering the SEGA logo and opening watercolor canvas sequence at `interval 1 100 %` (56.8 fps during initial pipeline warm-up, 34 graphics pipelines, 0 failed, GPU busy p50/p90 3.0/3.3 ms, no unexpected `[RED]`/`UNIMPL`/`CRASH` lines). All twelve imported Eden save files (`vplay-0000`–`0004` + `vsystem`) retained their SHA-256 hashes, and the app was force-stopped afterwards. The system driver and combat gameplay speed at 60 fps were not tested.

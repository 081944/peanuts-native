# Disco Elysium - The Final Cut

Title ID `01006C5015E84000`, update `1.0.12` (`v786432`), NintendoSDK `11.4.9`. ZA/UM Unity `2020.3.12f1` IL2CPP title on NVN.

## Files and shaders

- Modules: `main` (`26bdcc17f782a7b1abeddfac288cd847`), `subsdk0` (`NintendoSDK_movie`, `cc5159d2f4b4d255a387f1411abb5807`), `sdk` (`nnSdk 11.4.9`, `5bb30f7980902b19b8babdc891061ef2`), plus one runtime NRO (`Plugins/AmplifyTextureNative.nro`, collected and rewritten as `nro0`).
- NPDM declares 16 MB system resource (`sys_resource 0x1000000`, `IsVirtualAddressMemoryEnabled = true`); uses the 16 GB alias region layout (`mem_reserve 0x428000000`, `mem_alias 0x400000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`).
- Shaders: 6,183 unique shaders (56 compute, 1 geometry, 3,065 pixel, 3,061 vertex; 6,172 from `Data/` UnityFS bundles and serialized assets, 11 from `main`; 56 compute shader answer rows, 3,064 variation pairs).

## Frame rate

- **Current: 60 fps (`present_interval display`, `fps_limit 60`, `fps_limit_max 120`).** FPSLocker Warehouse lists Disco Elysium - The Final Cut as needing no engine patch: Unity steps by elapsed time and requests present interval 2. Verified on AYN Thor (Adreno 740, Android 13, bundled Turnip v26.0.0-R8): menus and in-room gameplay run at 60 fps (`GPU busy p50 5.3–5.7 ms`).

## Rendering

- **Resolved: intermittent missing UI portraits and toolbar icons on Turnip.** Unity issues `OP_CLEAR_DS` over the active scene color+depth target (`c0=serial 924`, `depth=serial 925`) before drawing UI quads at `z=0` with `GREATER_OR_EQUAL` depth test. With `DM_VK_PASS_KEEP=1` and `DM_VK_PASS_CLEARS=1`, that clear ran via in-pass `vkCmdClearAttachments(DEPTH | STENCIL)` inside dynamic rendering, leaving stale depth/LRZ on Turnip so UI elements over 3D geometry were depth-rejected while elements over empty background still appeared. Fixed in `engine/gfx/vk_android/vka_draw.c` (`vka_rp_clear` returns `0` for `ci < 0` while `R.on` on `VK_DRIVER_ID_MESA_TURNIP`, ending the pass and clearing outside via `vkCmdClearDepthStencilImage`). Verified on AYN Thor (Turnip v26.0.0-R8) with Harry's portrait, health/morale bars, and all toolbar icons rendering consistently.

## Android dedicated APK

- **Configuration:** `android/games/01006C5015E84000/` builds `dev.nxnative.android.discoelysium` (`Disco Elysium`), using the shared host, bundled Turnip, rounded-square control icon (`ic_discoelysium`), and game-local paths under `/sdcard/Games/DiscoElysium` (`DiscoElysium.nup`, `android-pack`, `save`, seeded language `zh-Hans`). The single-file Zstd `.nup` (5.98 GiB, 2,105 files in `update/786432`) removes 62 unused non-CN/EN/JP localization AssetBundles (39.8 MB) while keeping Simplified/Traditional Chinese, English, Japanese text bundles and all English voice assets intact.
- **Verification (2026-12-03):** `pack_android.py` rewrote `main`, `subsdk0`, `sdk`, and `nro0` (`Plugins/AmplifyTextureNative.nro`, v786432 / display `1.0.12`) and built all 6,183 shaders (56 compute, 1 geometry, 3,065 pixel, 3,061 vertex; 6,608 SPIR-V modules, all valid for `spirv-val --target-env vulkan1.3`, chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `c7b3cddce004`). On an AYN Thor (Adreno 740) with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK booted directly from `DiscoElysium.nup` (`DM_ROMFS=/sdcard/Games/DiscoElysium/DiscoElysium.nup:update/786432/romfs`, `DM_LANG=zh-Hans`, `DM_SAVE=/sdcard/Games/DiscoElysium/save`, `nro0` mapped), rendering the opening copyright/loading screen cleanly (`interval 2 100 %`, GPU busy p50/p90 0.8/1.0 ms, no unexpected `[RED]`/`UNIMPL`/`CRASH` lines). All five imported Eden save files (`SaveSlotCache`, `SaveSlots`, `Settings`) retained their SHA-256 hashes, and the app was force-stopped afterwards. The system driver and gameplay past the initial loading screen were not tested.

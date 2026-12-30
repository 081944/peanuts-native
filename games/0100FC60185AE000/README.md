# Mario + Rabbids Sparks of Hope (Asia) (`0100FC60185AE000`)

Asian release of [Mario + Rabbids Sparks of Hope](../0100317013770000/README.md), update `1.6.2225577` (`v393216`) over the base game, SDK 13.3.5 (`sdk` build `43211771ed39e7fcef03d88e27091831`, identical to the western release), `main` build `2545826ca04fc82c8cc6cc426281edf3`, Ubisoft's Snowdrop engine on NVN.

## Memory and patches

- Uses the same 5 GB guest block (`mem_reserve 0x140000000`, `mem_alias 0x118000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `sys_resource 0x1000000`) and the same 7 Snowdrop allocator / unused 272-byte slot pool cuts in [`patches.py`](patches.py) as the western release `0100317013770000`. All 7 cut sites (`0x1642c8`, `0x1642fc`, `0x164300`, `0x164308`, `0x16430c`, `0x164338`, `0x94354`) and their callee targets (`0x122ff0`, `0x168310`, `0x123484`) were verified byte-for-byte in `main` build `2545826ca04fc82c8cc6cc426281edf3`.

## Files and shaders

- Base + update `1.6.2225577` (`v393216`, 325 RomFS files, 5.33 GB) plus 4 bundled DLC packages (`0100fc60185af001`, `0100fc60185af005`, `0100fc60185af006`, `0100fc60185af007`). All assets live in Snowdrop `.sdfdata` slices.
- Shaders: 23,282 unique (`281` compute, `2,601` pixel, `20,400` vertex; 24,679 SPIR-V modules, every one valid for `spirv-val --target-env vulkan1.3`, 0 errors).

## Frame rate

- **Current: 60 fps (`present_interval display`, `fps_limit 60`, `fps_limit_max 120`).** FPSLocker Warehouse lists this exact `main` (`2545826CA04FC82C`, `1.6.2225577`) as needing no engine patch: the game requests present interval 2 and steps by elapsed time. Verified on AYN Thor (Adreno 740, Android 13, bundled Turnip v26.0.0-R8): menus hold 60.0 fps and the opening castle grounds run at 57–60 fps (GPU busy p50 15.8–16.2 ms).

## Rendering

- **Resolved: pitch-black shadows and blown-out auto-exposure when standing in shadow.** Snowdrop's SSAO pass (`5422071412303eca`) writes a linear `640x360` `R8_UNORM` buffer (stride 640), and the horizontal blur pass (`507c0f4758bdf725`) samples the exact same memory address as a linear `160x360` `RGBA8_UNORM` texture (stride 640, packing 4 horizontal `R8` samples per `RGBA8` texel) before the vertical blur (`ce069865a9f9f86d`) writes back to the `640x360` `R8_UNORM` target sampled by deferred lighting (`4ee0c8b51bec5171`). Because `vka_tex.c` only synced uncompressed-to-BC aliases, the `160x360` `RGBA8` alias stayed all zeros, zeroing the final SSAO buffer and multiplying all ambient/indirect lighting by zero. Fixed in `engine/gfx/vk_android/vka_tex.c` (`bpb_alias_match` + scratch buffer `vkCmdCopyImageToBuffer` / `vkCmdCopyBufferToImage` sync); verified on AYN Thor (Turnip v26.0.0-R8) in the castle grounds with soft ambient-lit shadows restored.

## Android dedicated APK

- Dedicated debug package `dev.nxnative.android.mrsoh` (`android/games/0100FC60185AE000/`), auto-launching `/sdcard/Games/MarioRabbidsSparksOfHope/MarioRabbidsSparksOfHope.nup` (`update/393216/romfs` + 4 DLCs, Zstd level 3, 7.87 GiB) with `/sdcard/Games/MarioRabbidsSparksOfHope/android-pack` (278.2 MiB) and `/sdcard/Games/MarioRabbidsSparksOfHope/save`, `language: zh-Hans`.
- Verified on AYN Thor (Adreno 740, Android 13, bundled Turnip v26.0.0-R8): boots cleanly from the `.nup` into the castle grounds at 57–60 fps with shadows and ambient lighting rendering normally.

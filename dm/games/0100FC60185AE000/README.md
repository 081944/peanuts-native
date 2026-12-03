# Mario + Rabbids Sparks of Hope (Asia) (`0100FC60185AE000`)

Asian release of [Mario + Rabbids Sparks of Hope](../0100317013770000/README.md), update `1.6.2225577` (`v393216`) over the base game, SDK 13.3.5 (`sdk` build `43211771ed39e7fcef03d88e27091831`, identical to the western release), `main` build `2545826ca04fc82c8cc6cc426281edf3`, Ubisoft's Snowdrop engine on NVN.

## Memory and patches

- Uses the same 5 GB guest block (`mem_reserve 0x140000000`, `mem_alias 0x118000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `sys_resource 0x1000000`) and the same 7 Snowdrop allocator / unused 272-byte slot pool cuts in [`patches.py`](patches.py) as the western release `0100317013770000`. All 7 cut sites (`0x1642c8`, `0x1642fc`, `0x164300`, `0x164308`, `0x16430c`, `0x164338`, `0x94354`) and their callee targets (`0x122ff0`, `0x168310`, `0x123484`) were verified byte-for-byte in `main` build `2545826ca04fc82c8cc6cc426281edf3`.

## Files and shaders

- Base + update `1.6.2225577` (`v393216`, 325 RomFS files, 5.33 GB) plus 4 bundled DLC packages (`0100fc60185af001`, `0100fc60185af005`, `0100fc60185af006`, `0100fc60185af007`). All assets live in Snowdrop `.sdfdata` slices.
- Shaders: 23,282 unique (`281` compute, `2,601` pixel, `20,400` vertex; 24,679 SPIR-V modules, every one valid for `spirv-val --target-env vulkan1.3`, 0 errors).

## Android dedicated APK

- Dedicated debug package `dev.nxnative.android.mrsoh` (`android/games/0100FC60185AE000/`), auto-launching `/sdcard/Games/MarioRabbidsSparksOfHope/MarioRabbidsSparksOfHope.nup` (`update/393216/romfs` + 4 DLCs, Zstd level 3, 7.87 GiB) with `/sdcard/Games/MarioRabbidsSparksOfHope/android-pack` (278.2 MiB) and `/sdcard/Games/MarioRabbidsSparksOfHope/save`, `language: zh-Hans`.
- Verified on Adreno 740 (Android 13, bundled Turnip): boots cleanly from the `.nup` to the Simplified Chinese title screen ("马力欧+疯狂兔子 星耀之愿", "按 A"). Detailed frame-rate logcat collection was skipped because the device disconnected after the capture run.

# Shadows of the Damned: Hella Remastered (`010037A01F96C000`)

Update 1.0.1 (`v65536`) over base 1.0, SDK 17.5.6, Unreal Engine 3 (`FishGame`) on NVN. Modules loaded: `main`, `subsdk1` (`NintendoSDK_movie`), `sdk` (`subsdk0` is `GLSLC`, not loaded).

All game assets and shaders live in `fishgame/data.vfs` (4.89 GB, uncompressed VFS3 v16 archive with UTF-16LE names): `GlobalShaderCache-GLSLC.bin` and 366 `.xxx` UE3 packages (Zstd chunk blocks) carry 42,443 unique precompiled NVN shaders (12,742 vertex, 29,701 pixel), each stored as a Zstd-compressed `GLSLCgpuCodeHeader` followed by control and code sections.

## Builds

- `v65536` (1.0.1): `main=5b863a6efce084b099e9f6f7e27fe3e5`, `subsdk1=540b08ec046f39a50014ed6cd9117eb9`, `sdk=38873c89d24e5d11020e8d0aafe51cab`.

## Memory

- `mem_used 0x5000000`: the rewritten `main`, `subsdk1`, and `sdk` modules occupy 80 MB, above the default 64 MB deducted from `app_pool`; without this key `nninitStartup` (`main+0x80588`) requests `SetHeapSize(0xc8c00000)` and aborts with `Result 0x1003`.

## Android

- **Status (2026-12-26):** verified on AYN Thor (Adreno 740, Turnip Mesa 26.0.0-R8 through `DM_VK_DRIVER`, unified generic APK `dev.nxnative.android.peanuts`).
- **Shaders:** 42,443 / 42,443 translated (44,533 modules, all passing `spirv-val --target-env vulkan1.3`, 157.1 MB `dmsh_vk.lib`; 229.2 MiB `android-pack`).
- **Run:** renders the 3D opening sequence and `PRESS ANY BUTTON` title screen cleanly with real audio (`AudioRenderer` 48 kHz), 31.8 fps (game native 30 fps interval 2, 369–505 draws/frame, GPU busy p50 8.9 ms, 234 graphics pipelines compiled with 0 failures), 0 `[RED]` lines. Gameplay past the title screen is not checked yet.

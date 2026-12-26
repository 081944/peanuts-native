# Shadows of the Damned: Hella Remastered (`010037A01F96C000`)

Update 1.0.1 (`v65536`) over base 1.0, SDK 17.5.6, Unreal Engine 3 (`FishGame`) on NVN. Modules loaded: `main`, `subsdk1` (`NintendoSDK_movie`), `sdk` (`subsdk0` is `GLSLC`, not loaded).

All game assets and shaders live in `fishgame/data.vfs` (4.89 GB, uncompressed VFS3 v16 archive with UTF-16LE names): `GlobalShaderCache-GLSLC.bin` and 366 `.xxx` UE3 packages (Zstd chunk blocks) carry 42,443 unique precompiled NVN shaders (12,742 vertex, 29,701 pixel), each stored as a Zstd-compressed `GLSLCgpuCodeHeader` followed by control and code sections.

## Builds

- `v65536` (1.0.1): `main=5b863a6efce084b099e9f6f7e27fe3e5`, `subsdk1=540b08ec046f39a50014ed6cd9117eb9`, `sdk=38873c89d24e5d11020e8d0aafe51cab`.

## Memory

- `mem_used 0x5000000`: the rewritten `main`, `subsdk1`, and `sdk` modules occupy 80 MB, above the default 64 MB deducted from `app_pool`; without this key `nninitStartup` (`main+0x80588`) requests `SetHeapSize(0xc8c00000)` and aborts with `Result 0x1003`.

## Frame rate

- Native Switch rate is 30 fps (`present_interval 2`, plus `MaxSmoothedFrameRate=32` in `Coalesced_*.bin`).
- `UGameEngine::GetMaxTickRate` (`main+0xa0be88`, vtable slot `+0x288`) reads `MaxSmoothedFrameRate` (`float`) from `*(GEngine + 0x694)` where `GEngine` is the global pointer at `main+0x3a89d40`. `UEngine::UpdateTimeAndHandleMaxTickRate` (`main+0x1126e8`) computes real `DeltaTime` from `nn::os::GetSystemTick`, so raising `MaxSmoothedFrameRate` preserves 1x game speed.
- Profile sets `fps_target 60`, `present_interval display`, `fps_limit 60`, `fps_modes 30,40,45,60`, and `fps_lock 5b863a6efce084b099e9f6f7e27fe3e5 fps_f32 0x3a89d40/0x694 1 0 UE3 MaxSmoothedFrameRate`.

## Android

- **Status (2026-12-26):** verified on AYN Thor (Adreno 740, Turnip Mesa 26.0.0-R8 through `DM_VK_DRIVER`, unified generic APK `dev.nxnative.android.peanuts`).
- **Shaders:** 42,443 / 42,443 translated (44,533 modules, all passing `spirv-val --target-env vulkan1.3`, 157.1 MB `dmsh_vk.lib`; 229.2 MiB `android-pack`).
- **Resolution:** renders internally at 1280x720 (`WindowCrop 0,0 1280x720` in a 1920x1080 swapchain), upscaled to 1080p via SGSR 1.
- **Run (60 fps unlocked, default SGSR 1):** renders the 3D opening sequence and `PRESS ANY BUTTON` title screen cleanly with real audio (`AudioRenderer` 48 kHz) at **58.7–59.6 fps** (`interval 1` 100%, frame time p50 16.67 ms, 297/300 frames on 1 refresh, 369–534 draws/frame, GPU busy p50 7.7–11.8 ms, replay recording 1.9–3.0 ms, `vkQueuePresentKHR` 0.2 ms), 0 `[RED]` lines. Gameplay past the title screen is not checked yet.

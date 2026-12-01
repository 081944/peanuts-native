# A Hat in Time

Title ID `010056E00853A000`, update `1.0.4` (`v262144`), NintendoSDK `6.5.0`. Gears for Breakfast's Unreal Engine 3 game ported to Switch with Virtual Programming's eON layer on NVN.

## Files and shaders

- Modules: `main` (`746f0d697eeee2dd5f0b80e300cea96f`), `subsdk0` (GLSLC, `8d073b25b9abda677e6967cef9ef6070`), `subsdk1` (`nnSdk`, `b2872a7bcc589969fb7afb8e372414e4`), `sdk` (`nnSdk`, `fe1fe692f483d980431794a2bc777727`).
- `eONprecompiledShaders32.dat` is an `NXZR` Zstd-chunked container (586 × 256 KiB chunks, 153,530,427 bytes uncompressed) holding 5,472 GLSLC outputs (5,541 unique shaders: 4,714 pixel, 827 vertex; 5,408 variation pairs). Three additional runtime shaders (`95cad9461b0371bf`, `aaffb5363f6655f7`, `b17c5df6f464a2af`) are included via `nvn_shdump` for 5,544 shaders total (4,716 pixel, 828 vertex).

## Found on this game

- `NXZR` Zstd-chunked container decompression in `dm/gfx/tools/shader_split.py`.
- VertexA + VertexB shaders with non-empty `c1` (`ctl+0x6fc` > 0) between VertexA and VertexB in `dm/gfx/tools/dmsh_build.py` (`vertex_ab`; 559 of 800 type-0 vertex shaders).
- `nvnCommandBufferDrawTexture` (`OP_DRAW_TEX`) replay on Vulkan in `dm/gfx/vk_android/vka_exec.c` (needed for the splash screen and 2D texture blits).
- Owned `tex_t` snapshot copies for `OP_SET_RT` across `qstate`, `R`, `PC`, `g_miss_rt`, and `RUN` in `dm/gfx/vk_android/vka_exec.c` / `vka_draw.c`, plus `TEX0` magic validation and `mipLevels` clamping in `dm/gfx/vk_android/vka_tex.c` (prevented reused command memory from corrupting `vkCreateImage` and prevented `PC` pass-clear aliasing from clearing the top-left 640×360 of the 1280×720 swapchain).

## Android dedicated APK

- **Configuration:** `android/games/010056E00853A000/` builds `dev.nxnative.android.ahatintime` (`A Hat in Time`), using the shared host, bundled Turnip, rounded-square control icon (`ic_ahatintime`), and game-local paths under `/sdcard/Games/AHatInTime` (`android-pack`, `save`, `RomFS`, `updates/262144/exefs`, seeded language `zh-Hans`).
- **Verification (2026-12-01):** `pack_android.py` rewrote `main`, `subsdk0`, `subsdk1`, and `sdk` and built all 5,544 shaders (4,716 pixel, 828 vertex; 5,783 SPIR-V modules, all valid for `spirv-val`, chain `9041804d5228`, Vulkan chain `3ab42fe3d929`, inputs `86ce6c9f64cf`). On an Adreno 740 with bundled Turnip (Mesa 26.0.0-devel, driver ID 18), the dedicated debug APK rendered both the splash screen and the full 3D title screen (`A` prompt) cleanly at ~30–31.8 fps (over 1,200 frames, 260 graphics pipelines, 0 failed) with `DM_LANG=zh-Hans`, `DM_SAVE=/sdcard/Games/AHatInTime/save`, and default `DM_VK_PASS_CLEARS=1`. The app was force-stopped afterwards. The system driver and gameplay past the title screen were not tested.

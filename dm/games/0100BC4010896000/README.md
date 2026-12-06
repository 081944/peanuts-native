# Catherine: Full Body, Asian release (`0100BC4010896000`)

Base game 1.0.0 (v0), SDK 8.2.1: the Korean / Traditional Chinese eShop release, under its own title ID (its NACP supports `ko` and `zh-Hant` only). Atlus's GFD engine on NVN, as in the western release ([0100BF00112C0000](../0100BF00112C0000/README.md)), whose note covers the engine, the CRI middleware, the shader shapes and every fix the game needed. Modules `main`, `subsdk0` (GLSLC), `subsdk1` (NintendoSDK_movie) and `sdk`; `subsdk0`, `subsdk1` and `sdk` are the western builds, and `main` (`be55eb75…`) is not the western profile's 1.0.1a (`93a79c77…`), so the NSP script's lookup by main build does not find the western profile for it. This profile starts as a copy of the western one (same keys, same shader tables) with its own build row.

## What it needs

| Setting | Where | Why |
|---|---|---|
| `mem_used 0x6000000` (96 MB) | [`game.tsv`](game.tsv) | the rewritten modules take 92 MB, more than the default 64 MB; see [the western note, Memory](../0100BF00112C0000/README.md#memory) |
| 4 GB layout: `mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000` | `game.tsv` | the block of the other games without virtual address memory: 256 MB in front + 256 MB alias region + 256 MB stack region + 3.25 GB heap region |
| the 2 shaders it compiles at boot | the host's GLSLC capture, as for the western release | compiled at run time from GLSL sources in `main` |

[`patches.py`](patches.py) lowers the docked window and render dimensions in `main` (`0x2f34f0`: `0x2f3514` / `0x2f3520`) from 1920×1080 to 1280×720 while preserving docked mode. No `sdk_patches.py` cut: its `sdk` is the same build (`5fd4f531…`).

## Files and shaders

- Everything is in the same five CRI CPK archives as the western release; `romfs_marker` is `data/Model.cpk`.
- The shader tables are the western release's: the GLSLC outputs of `data/shaders_binary` and of `main` are the same bytes in this build, so every `shader_map.tsv` key resolves here too.

## Found on this game

- **Resolved (Android Vulkan): movies looped back and forth across their first 3 frames.** CRI Sofdec2 writes its decoded RGBA8 frames from the CPU into a ring of three 1920x1088 linear textures (`NVN_TEXTURE_FLAGS_LINEAR | NVN_TEXTURE_FLAGS_IMAGE`) placed in a `CPU_NO_ACCESS` memory pool (`0xa1`). Metal's `tex_linear` backs all linear textures directly on the pool buffer, but `vka_tex.c` (`storage_mode`) downgraded `ST_TRACK` to `ST_FILL` for `CPU_NO_ACCESS` pools, so those 3 textures uploaded once and never re-uploaded. Keeping linear textures on `ST_TRACK` in `CPU_NO_ACCESS` pools fixes video playback (verified on Turnip at 30.0 fps).
- **Resolved (Android Vulkan): cutscene character face showed the wrong streamed texture.** The game's resource thread reuses a staging buffer for `nvnCommandBufferCopyBufferToTexture` (`OP_COPY_B2T`) about a frame after recording; with the asynchronous replay worker and direct `vkCmdCopyBufferToImage` from guest pool memory, the next streamed texture overwrote the staging block before the GPU copied it. `vka_exec.c` (`copy_bt`) now snapshots CPU-written `CopyBufferToTexture` sources into `vka_scratch`, and `vka_worker.c` drains `OP_COPY_B2T` submissions before `mtl_sub_commit` returns.
- **Resolved (Android host): 3D scenes dropped to 19–23 fps despite 5–8 ms GPU time.** The guest main thread (`0x1001`, priority 44, core 0) wakes higher-priority same-core job peers hundreds of times per frame; without `DM_MAIN_HANDOFF_NOTIFY=1`, `dm_yield_to_core_peers` polled with 50 µs `nanosleep` (stalling ~45 ms/frame under Android timer slack). Defaulting `DM_MAIN_HANDOFF_NOTIFY=1` on Android (`hle_thread.c`) restores locked 30.0 fps (60 fps with LSFG 2x).
- **Frame rate:** Cutscenes and movies step by real delta time (`g_dt`), but menus, logos and gameplay logic count native 30 fps frames (`present_interval 2`), so forcing 60 fps presentation runs menus and gameplay at 2x speed. The profile keeps native 30 fps for 1x speed and `android/games/0100BC4010896000/assets/peanuts-auto.json` seeds LSFG 2x (`lsfg: true`, `lsfg_mult: 2`) for 60 fps display.

## Open

- Not tested on the Mac or the iPhone; the Android pack is what has been run.
- The base game alone is packed; this release's update (if one exists) is not known.

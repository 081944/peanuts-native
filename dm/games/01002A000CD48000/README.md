# Resident Evil 6 (`01002A000CD48000`)

Base game v0 with update v131072 (1.0.2), SDK 6.5.0. Capcom's MT Framework 2.x, rendering with **NVN**. Modules `main`, `subsdk0` and `sdk`.

This profile was written from the verified nx2android bring-up of the same title (d:/Temp/HH/RE6NX2A/RE6_PORT_NOTES.md) and a survey of the extracted game files. It was packed for Android and played on an AYN Thor (Adreno 740, Turnip): the title screen runs at 60 fps (frame p50 16.7 ms, GPU busy p50 8.9 ms at 1080p; 5–6 ms at 720p), with the pack's 80,274 translated shaders and no red line.

## What was found

- **Modules.** `main` `061d2a06…`, `subsdk0` `b9c00c02…`, `sdk` `b2872a7b…`; the update changes `main`.
- **RomFS.** 15,298 MiB, packed by nx2android's `porter/romfs_pack.py` in its **NXZR** format (each file as zstd blocks behind a 32-byte header). Sizes: `nativeNXx64/arc` 11,851 MiB (models, textures, scenarios), `sound` 2,281 MiB, `sound_dlc` 607 MiB, `movie` 424 MiB, `sa` 122 MiB. The Android host reads it in place with `DM_ROMFS_ZSTD=1` (`hle_fs.c` `zf_*`), so the 15 GB folder nx2android already has is reused as is.
- **Shaders.** MT Framework packages: `nativeNXx64/arc` holds `ARC\0` archives whose entries here are 0x50 bytes with a 64-byte path (the 0x90/128-byte form The Great Ace Attorney Chronicles uses); the rest sit in `main`. 80,274 keys (`shader_map.tsv` 9.4 MB, `shader_pairs.tsv` 2.7 MB), one library of 374 MB in the pack.
- **Textures.** MT Framework streams character textures into pool pages from the CPU after `nvnTextureInitialize` and never flushes them, so the profile sets `tex_flush_upload` and `tex_dirty_upload` (otherwise characters upload as black).
- **Memory.** 4 GB layout: `mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `sys_resource 0x0`, `mem_used 0x4e00000`.

## Generic changes this game needed

- `dm/gfx/tools/shader_split.py`: the MT Framework archive reader detects the 0x50-byte entry form by validating each entry (offset bounds, printable path), and keeps the 0x90-byte form for other games.
- `dm/tools/patch_nso.py`: in `far_base`, the jump window is 32 instructions instead of 16 (RE6's bounds check at `main+0x7a352c` is 22 instructions before `br x18`).

Neither is a game-specific branch: both are the existing readers accepting one more layout.

## Open

- Only the title screen was measured; gameplay scenes, saves and the movie path were not checked.
- No `vk_prewarm.bin` or `pso_manifest.tsv`: a first run compiles pipelines on the frame path (3 long frames in the first session).
- No `patches.py`.
- `sound_dlc` (DLC) was not mounted or played.
- No readiness row (`readiness.tsv`), so the game is not marked supported on Android.

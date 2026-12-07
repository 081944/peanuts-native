# The Wonderful 101: Remastered (`0100B1300FF08000`)

Update 1.1.0 (`v655360`) over the base game, SDK 9.3.1 (`sdk` build `ad3fdfbd62a5f4b082d385ffe420d440`), `main` build `37d0b748ee7db805365e05c42d252bb6`. PlatinumGames' engine (Wii U remaster) on NVN, CRI CPK archives (`data000.cpk`, `data001.cpk`), Wwise audio, and Sofdec USM movies.

## Memory

- The NPDM declares 0 MB of system resource (`sys_resource 0x0`); `nninitStartup` sets the heap via `SetMemoryHeapSize(pool - used)` in the standard 4 GB guest block (`mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`).
- **Resolved: startup null-pointer crash (`pc=sdk+0xcc4d4`).** The rewritten modules take `0x5400000` (84 MB), exceeding the default `0x4000000` (64 MB) reported used memory, so `SetHeapSize(0xc9400000)` + modules (`0x5400000`) exceeded `app_pool` (`0xcd500000`) and left the heap at 0.03 GB. Setting `mem_used 0x5600000` in [`game.tsv`](game.tsv) fixes the heap setup.

## Files and shaders

- RomFS holds `data000.cpk` (2.66 GB), `data001.cpk` (2.18 GB), `movie_ui/` (1.70 GB of Sofdec USM movies), and `sound/` (1.58 GB of Wwise `.wem` streams and SE banks), plus 4 DLC packages (`0100B1300FF09001`–`004`, with DLC 4 adding `staffroll_n005.usm`).
- Shaders: 1,073 unique (`856` pixel, `217` vertex; 1,092 SPIR-V modules, every one valid for `spirv-val --target-env vulkan1.3`, 0 errors), stored as single-stage BNSH `.vso`/`.pso` files inside `data000.cpk` (`shader.dat`, `shader2.dat`, `shadereff2.dat`). `dmsh_vk.lib` is 3.4 MB (`android-pack` 86.6 MiB).

## Android dedicated APK

- Dedicated debug package `dev.nxnative.android.tw101` (`android/games/0100B1300FF08000/`), auto-launching `/sdcard/Games/TheWonderful101/TheWonderful101.nup` (`update/655360/romfs` + 4 DLCs) with `/sdcard/Games/TheWonderful101/android-pack` and `/sdcard/Games/TheWonderful101/save`, `language: ja`.
- Language/voice trim & Chinese patch for `.nup`: baked the Simplified Chinese translation `data000.cpk` (which patches 29 `ui/*.dat` files on the Japanese `*_j.dat` channel, hence `language: ja`) and removed English voice/SE (`sound/stream/English(US)` and `sound/se/us`, 2,802 files / 148.1 MiB) while keeping Japanese voice intact. Final Zstd level-3 `.nup`: 7.37 GiB (5 packages, 4,017 files; down from 9.36 GB raw NSPs).
- Verified on Adreno 740 (Android 13, bundled Turnip Mesa 26.0.0-devel R8): boots cleanly from `.nup` into the opening movie with Simplified Chinese subtitles at locked 60.0 fps (`interval 1 100 %`, 300/300 on-grid presents, 1.0/2.0 ms p50/p90 GPU busy, 38 graphics pipelines with 0 failures). Default `op_mode handheld` (720p, bilinear scaling via `"upscaler": "bilinear"`) cuts combat GPU busy time from ~21–27 ms (1080p docked at 401 MHz GPU) to 7.7–9.4 ms p50 and enables native Switch touchscreen input.
- **Performance (`PN_LOCK_SPIN=50`):** In gameplay, `main thread` and the two `JobScheduler` workers (cores 1 and 2) hammer `ArbitrateLock` ~52,600 times/s (526,338 calls / 507,190 futex sleeps in 10 s, 96.4% sleep rate), stalling the main thread for ~33 ms/frame in `guest waits` and capping gameplay at ~24.4 fps even while 720p GPU busy is only 7.8–9.2 ms at 401 MHz. Setting `"env": { "PN_LOCK_SPIN": "50" }` in `peanuts-auto.json` lets 99.7% of contended spins catch the unlock in ~2.8 µs average and raises gameplay from 24.4 fps to locked 60.0 fps at 401 MHz GPU.
- **Dual-screen Wii U GamePad output (`DM_VK_SUBSCREEN=854x480`):** TW101 renders its GamePad (DRC) sub-screen every frame into a dedicated single-buffered `854x480` `VK_FORMAT_R8G8B8A8_UNORM` offscreen target and composites it as a PiP draw on the final swapchain pass. With `"subscreen": "854x480"` in `peanuts-auto.json`, `SubScreenDisplay` opens a non-focusable `SurfaceView` `Presentation` on AYN Thor's `Screen-2` (`1240x1080`), `vka_subscreen.inc` captures a 3-slot GPU snapshot at `vka_present_fill()` (between Frame N's last submit and Frame N+1's first submit, eliminating single-buffer clear/redraw flicker), blits it 16:9 centered at 60 fps to `Screen-2`, suppresses the redundant PiP draw on `Screen-1`, and maps touches inside the 16:9 area directly to Switch touchscreen input (`nxhost_input_sub_touch`).


# METAL GEAR SOLID: Peace Walker - Master Collection Version

Title ID: `0100C6F01C4F8001` (Program 1; Program 0 `0100C6F01C4F8000` is the Unity Master Collection launcher)
Builds: `1.3.0` (`v131072`, `main` `bca1a793e41a4836ef3c03286b18e816`), `1.3.1` (`v196608`, `main` `623d6c46537ca39a793da5939c3a4a32`)
SDK: `19.3.11` (`subsdk0` `NintendoSDK_movie`, `sdk` `nnSdk`)
Engine: Konami Master Collection engine (NVN, 104 GLSLC shaders in `SHADER/NX/glslc/*.glslc`)

## Status

- **Android (Turnip v26.0.0-R8 on Adreno 740)**: Boots cleanly to the title screen at a locked **60.0 fps** (`interval 1 100%`, `frame time p50 16.66 ms`, `on-screen 300/300` dropped 0, GPU busy p50/p90 `5.0 / 9.8 ms`, 25 graphics + 1 compute pipelines, 0 failed). Audio (`audren` 0.09 ms mean) and transactional save mount work out of the box.

## Profile notes

- **Multi-program title**: The NSP contains two programs. Program 0 (`0100C6F01C4F8000`) is the Unity launcher; Program 1 (`0100C6F01C4F8001`) is Peace Walker itself. Packing and rewriting must extract Program 1 (`--title 0100C6F01C4F8001`).
- **Memory layout**: NPDM declares `0` system resource and `main` has a 625.8 MB `.bss` section; `mem_reserve 0xe0000000` and `app_pool 0xCD500000` leave the required ~2.53 GB heap.
- **Native 60 fps (`patches.py`)**: The Switch build defaults to 30 fps (`SetFpsMode(1)`) in `sub_71005d5600` (`main+0x5d5600`) and guards 60 fps (`mode 0`) via a global flag at `GOT[0x1830410]`. Four `CUTS` in `games/0100C6F01C4F8001/patches.py` (identical offsets on v1.3.0 and v1.3.1) force `SetFpsMode(0)` at init and clear the 30 fps override, so the engine itself presents at `interval 1` (60 fps) with normal game speed and no `present_interval display` override.

## Found on this game

- **`nn::time::AdjustableNetworkSystemClock` / `StandardNetworkSystemClock::GetSystemClockContext`** (`engine/host/hle_time.c`): `sdk` calls `AdjustableNetworkSystemClock::GetCurrentTime` / `Adjust` / `GetSystemClockContext` and `StandardNetworkSystemClock::GetSystemClockContext` during early initialization; leaving them unhooked returns `Result 0x74` and aborts in `sdk`.
- **`nn::ngc::ProfanityFilter::SkipAtSignCheck`** (`engine/host/hle_misc.c`): Called during platform/network setup; stubbed to return `void`.

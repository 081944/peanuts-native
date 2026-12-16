# Yomawari 3 (`01007730185E4000`)

Base game v0 (the Korean release, 요마와리3: 떠도는 밤; no update), SDK 13.3.0 (`nnSdk-13_3_0-Release`). Nippon Ichi Software's own adventure engine (`Nmpl::Gra`) on **NVN**, linked into `main`, with NintendoWare beside it in `sdk`. Modules `main` and `sdk`.

The profile came from `dm/games/profile_guess.py` over the dump's ExeFS and RomFS; its memory keys are the tool's rule, not measured.

## What was found

- **Modules.** `main` `c2ebadde…` (1.8 MB, 317 imports), `sdk` `2bf35192…` (6.0 MB, 27,151 exports), `rtld` `567cdd4c…`. No subsdk. The rewriter takes `main` and `sdk`.
- **Graphics.** `main` imports `nvnBootstrapLoader` and nothing of Vulkan, EGL or OpenGL; the engine is its own (`Nmpl::Gra`, `CGraShaderMgrBase`), not `nn::gfx`. No GLSLC output, GLSL source or SPIR-V in `main`, and no `glslc*` import.
- **Shaders, 221** (61 vertex, 159 pixel, 1 geometry), all single-stage programs:
  - 207 loose in `main` (a control section and its code area the code hands to NVN itself, found by `raw_shaders`' code evidence);
  - 14 in the game's own animation containers, `Data/Anime/*.fad` (control section + the code area at the next 16 bytes, read by [`adjacent_programs`](../../../peanuts-docs/reference/shaders.md#a-program-in-the-games-own-animation-container-is-not-in-the-shader-library-android)); the title and menu effects use them.
  - A vertex shader is padded against the pixel-shader cover (`separable_pairs`), as the engine pairs vertex and pixel programs per draw.
- **RomFS, 252 files, 2.7 GB.** `Data/Map/` (26 `.ymwr.head` / `.ymwr.mat` pairs, `000_OpenWorld.ymwr_MIX.mat` 920 MB), `Data/Anime/` (29 `.fad`), `Data/Texture/` (125 `.nltx`), `Data/Sound_BGM/` (`.at9`), `Data/Sound_SE/SePack.arc`, `Data/Font/`, `Data/Database/`, `Data/Script/script.lub`. No DLC.
- **The game's containers.** `.ymwr.head` is a `YKCMP_V1` header and a zlib stream; `.mat` is its own compressed form (no zlib, zstd or Yaz0 frame). Neither is decoded by the tooling, and neither needs to be: the shaders are in `main` and the `.fad` files.
- **Memory.** The NPDM declares no system resource (no virtual address memory), and `main` imports `nn::os::SetMemoryHeapSize`, so the profile's 4 GB block (`mem_reserve 0x100000000`, 256 MB alias and stack regions) is `profile_guess.py`'s rule for a game that sets a heap.
- **Pack.** 19.5 MiB; the RomFS stays in the dump. The shader library is 0.3 MB (212 modules for the 207 of the first split, 226 for the 221).

## Verified on Android

AYN Thor (Adreno 740, Turnip 26.0.0-R8 through `DM_VK_DRIVER`, Android 13), 2026-12-11:

- The game boots to its frame loop and the title sequence draws: the intro screens and their text (the game's own fonts), 59.7–61 fps presented on the 60 Hz panel, GPU busy 0.7 ms at the median (1.4 ms p90), 768 MiB of GPU memory, 3 and 6 draws in the first frames, the worst frame 123 ms.
- The first playable scene draws and plays: past the warning screen and the bathroom prologue (its dialogue boxes) the left stick walks the girl and the camera follows, at 60 fps with audren rendering 0.17 ms a frame; the only `[RED]` line is `nvnQueueResetMemoryUsageCounts`.
- The console language follows `DM_LANG`: with `zh-Hans` the text and its fonts are Simplified Chinese (`Data/Font/NotoSansSC-*.otf`), with `ko` Korean. `GameDefaults.java` seeds `zh-Hans` by default in the unified generic APK.
- The accelerometer setup screen ("shake the controller", one run) reads the controller's six-axis sensor: the game imports `GetSixAxisSensorHandles`, `StartSixAxisSensor` and `GetSixAxisSensorState` (not `GetSixAxisSensorStates`), asks for npad No1 with the FullKey style, and the host's handle reads as connected; a `DM_CTL` `Shake~2.0` was logged as a state read with the shake on it. That run stayed on the screen; the next boot did not show it.
- The first run logged `[RED] vk: shader 2ae2a0d38145cc4e (program stage 0) is not in the shader library`, the first of the 14 programs held by `Data/Anime/*.fad`. With `adjacent_programs` reading them the split finds 221 shaders and the next runs log no missing shader (226 modules in the library).
- `nvnQueueResetMemoryUsageCounts` is called a few times a run (a `[RED]` line; the host's stub, nothing drawn by it).
- The launcher asks to make the shaders again when the APK's profile digests differ from the pack's: the APK is rebuilt after the profile's shader tables change (the host takes the library only when the digests agree).

## Open

- The intro was reached; the save menu was not opened yet.
- The accelerometer setup screen did not take the injected shake in the run that showed it: what the screen waits for (a longer shake, a tilt, the state's direction) is not known.
- `nvnQueueResetMemoryUsageCounts` is unimplemented in the host: what the game reads back from it is not known (its `x1` points at a 0x18-byte structure).
- The `.ymwr` map containers are not decoded by any tool; if a later scene asks for something the split cannot see, this is where to look.
- No `readiness.tsv` rows: the game is not marked as supported on Android.

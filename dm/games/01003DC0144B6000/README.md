# Outer Wilds (`01003DC0144B6000`)

Update `1.1.15.1027` (`v327680`), NintendoSDK `14.3.0`. Mobius Digital / Annapurna Interactive's Unity `2019.4.40f1` (IL2CPP) game with FMOD on NVN.

## Files and shaders

- Modules: `main` (`cd9af768102ed946bf265100f3ccdeed`), `subsdk0` (`NintendoSDK_movie`, `c781dd63daf0ddcdb9975da50a198f93`), `sdk` (`nnSdk-14_3_0`, `2aef2cffb104ee7c9e212fd2f4c731e9`).
- Shaders: 20,355 shaders (21 compute, 1 geometry, 10,153 pixel, 10,180 vertex; 19,532 in `Data/`, 442 in `StreamingAssets/`, 370 in `Resources/`, 11 in `main`; 21 compute facts, 46 variation pairs).
- Add-on content: `aoc/1` (Echoes of the Eye).

## Found on this game

- **60 fps unlock (`patches.py`, `game.tsv`):** `main` (`cd9af768102ed946bf265100f3ccdeed`) hardcodes `OWTime.s_fixedTimestep` to `1/30f` (`0x3d088889`) at `main+0x18eb5ac` (`09a1a772`); patching to `0991a772` restores `1/60f` (`0x3c888889`, PC 60 Hz physics default), paired with `present_interval display` and `fps_target 60` in `game.tsv`.
- **ACEScc 2D LUT floor clamp (`dm/gfx/vk_android/vka_spvpatch.c` `vka_spv_aces_floor`, `DM_VK_ACES_FLOOR`):** Unity PostProcessing v2's 2D ACES LUT baker (`1336ea8a75a3b653`) clamped linear RGB with `NMax(0.0, x)` before `Log2`, producing `-inf` → `NaN` in HSV conversion on Vulkan/Adreno and baking pure black (space background) as grey with black halos around stars. Raising the `0.0` floor to `2^-16` (`0x37800000`, the ACEScc black floor) in any fragment shader containing `ACEScc_MIDGRAY` (`0x3ed3c1dc`), `Log2`, and `NMax`/`FMax` against `0.0` restores pure black deep space with crisp stars without rebuilding shader libraries.

## Android dedicated APK

- **Configuration:** `android/games/01003DC0144B6000/` builds `dev.nxnative.android.outerwilds` (`Outer Wilds`), using the shared host, bundled Turnip, rounded-square control icon (`ic_outerwilds`), and game-local paths under `/sdcard/Games/OuterWilds` (`android-pack`, `save`, `RomFS`, `aoc/1`, seeded language `zh-Hans`).
- **Verification (2026-12-01):** `patch_nso.py` rewrote `main` with the `0x18eb5ac` 60 Hz physics cut (`cuts 1`). On an Adreno 740 with bundled Turnip (Mesa 26.0.0-devel R8, driver ID 18), the dedicated debug APK (`dev.nxnative.android.outerwilds`) logged `pixel shader 1336ea8a75a3b653: 3 ACEScc floor clamps raised 0.0 → 2^-16 (DM_VK_ACES_FLOOR)` and `present tick 60 Hz, interval mode display`, rendered the title screen with pure black space background and crisp stars (verified by screenshot), and held a locked **60.0 fps** across frames 1200–2700 (300/300 frames, 0 dropped, on-screen p99 16.66–16.67 ms, 296–298 draws in 31 render passes, recording 1.84 ms, GPU busy p50 11.2–11.3 ms at 295–401 MHz) with `DM_LANG=zh-Hans` and `DM_SAVE=/sdcard/Games/OuterWilds/save`. The app was force-stopped afterwards. The system driver and gameplay past the title screen were not tested.

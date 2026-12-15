# Yomawari & Shin Yomawari (`010043D00BA32000`)

The two-game collection for Switch (夜廻＆深夜廻 for Nintendo Switch), patch 1.0.1 (v65536), SDK 4.4.1 (`nnSdk-4_4_1-Release`), the only language
Traditional Chinese. One application holding both games: `main` is a small launcher (516 KB NSO) that mounts `rom:/nro/lua.nro`, shows its own menu
and then loads the picked game from `rom:/nro/yomawari.nro` or `rom:/nro/shinYomawari.nro` with `nn::ro::LoadModule`, each with its data file
(`ymwr1.dat`, `ymwr2.dat`) mounted through Nippon Ichi Software's own Nmpl engine on **NVN**. Modules `main` and `sdk`.

The profile came from `dm/games/profile_guess.py` over the dump's ExeFS and RomFS; its memory keys are the tool's rule, not measured.

## What was found

- **Modules.** `main` `7456280065ba…` and `sdk` `af7348498c77…`, from the 1.0.1 patch; `rtld` `d33817c0c763…` is replaced by the host. No subsdk. The
  rewriter takes `main` and `sdk`.
- **The launcher.** `main` imports `nn::ro` (`Initialize`, `LoadModule`, `UnloadModule`, `GetBufferSize`, `LookupModuleSymbol`, `RegisterModuleInfo`)
  and mounts `rom:/.nrr/nx014.nrr`, which registers three NROs loose in the RomFS; `nro_collect.py` collects them by the NRR's SHA-256s, all three are
  rewritten into the pack's `nro.tsv` and mapped at start.
- **How the menu picks a game.** `main`'s loop calls `titleInit` / `titleMenu` each round; `titleMenu` returns `1` for Yomawari and anything else for
  Shin Yomawari, and the loop then mounts `ymwr1.dat` or `ymwr2.dat` and calls `loadAndStarupGameModule("yomawari", "yomawari1_startup")` or
  `("shinYomawari", "yomawari2_startup")`. `main+0x314` is the `bl titleMenu`; the variants replace it with `mov w0,#1` / `mov w0,#2`.
- **The two APKs.** `game.tsv`'s two `variant` rows (`yomawari`, `shin`) and `patches.py`'s `VARIANT_CUTS` for the one surveyed build:
  `pack_android.py` rewrites `main` a second time per variant into `<pack>/<variant>/`, and the host loads that copy when `DM_PATCH_VARIANT` names it.
  Each APK passes its own through `peanuts-auto.json`'s `env`; both use the same dump and the same pack, and each has its own save folder
  (`.../save/yomawari`, `.../save/shin`). The second APK's description and assets are under `android/games/010043D00BA32000/shin/` and it is built
  with `scripts/build_game_apk.py --game 010043D00BA32000 --apk shin`; the plain pack keeps the collection's menu.
- **Shaders, 85** (60 pixel, 24 vertex, 1 geometry): 47 loose in the launcher's `main` and 38 in the two game NROs (18 in `yomawari.nro`, 20 in
  `shinYomawari.nro`), every one a control section with its code area at the control's own end — not at the next 16 bytes, which is the finding in
  [A code area at the control section's end](../../../docs/reference/shaders.md#a-code-area-at-the-control-sections-end-not-16-byte-aligned-android).
  `lua.nro` holds none. A vertex shader is padded against its pixel-shader cover (`separable_pairs`).
- **RomFS, 15 files, 1518.5 MB.** `/nro/` (the three NROs and `lua.nro`), `/.nrr/nx014.nrr`, `ymwr1.dat` (451 MB) and `ymwr2.dat` (1101 MB), the
  collection's own animation container `nx014.fad` (35 MB), and the `.nlsd` / `.at9` audio. `ymwr1.dat` and `ymwr2.dat` are `PS_FS_V1` archives: a
  `u32` file count at +8 and 0x40-byte entries from +0x10 (a 0x30-byte name, `u64` size, `u64` offset), holding the games' audio (AT9) and data. No
  tool decodes the format; nothing needed it, the programs are in the NROs.
- **Memory.** The NPDM declares no system resource and `main` imports `nn::os::SetMemoryHeapSize`, so the profile's 4 GB block is
  `profile_guess.py`'s rule.
- **Pack.** 32.3 MiB; the RomFS stays in the dump. The shader library is 0.1 MB (85 modules), and the pack holds `yomawari/` and `shin/` beside the
  launcher's own modules.

## Verified on Android

AYN Thor (`c53b4da`, Adreno 740, Turnip 26.0.0-R8 through `DM_VK_DRIVER`, Android 13), 2026-12-11, the two dedicated packages:

- `dev.nxnative.android.yomawari` (env `DM_PATCH_VARIANT=yomawari`): boots straight to Yomawari's title screen — the collection's menu never runs — and
  the 開始遊戲 / OPTION menu draws in Traditional Chinese. 開始遊戲 reaches the opening scene (the stone doorway) and its sound; 60 fps presented,
  GPU busy p50/p90 1.1/2.1 ms, 26 draws, audren rendering (11,308 of 12,000 frames not silent). No missing shader, no crash.
- `dev.nxnative.android.shinyomawari` (env `DM_PATCH_VARIANT=shin`): the log says `main: variant shin`, and it boots to Shin Yomawari's warning
  screens, its "no save data" screen (the save is written to the APK's own folder as `YMWR2SAVE`) and its 深夜廻 title screen. 60 fps, no missing
  shader, no crash; the title's sounds render (468 of 24,000 frames not silent).
- Both runs used the same pushed dump and `android-pack`; only the save folders and the variant differ.

## Open

- Play past the opening scene was not driven: the two title screens and Yomawari's intro were, not a save's gameplay.
- The collection's own menu (the plain pack without `DM_PATCH_VARIANT`) was not run on the phone; the launcher's code is unchanged there.
- The `PS_FS_V1` archives are not decoded by any tool; if a later scene asks for a shader the NROs do not hold, this is where to look.
- No `readiness.tsv` rows: the collection is not marked as supported on Android.

## Found on this game

- [A code area at the control section's end, not 16-byte aligned](../../../docs/reference/shaders.md#a-code-area-at-the-control-sections-end-not-16-byte-aligned-android):
  without it the split found no shader at all. <!-- PEANUTS -->

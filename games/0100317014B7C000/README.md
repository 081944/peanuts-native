# Bomb Rush Cyberfunk (`0100317014B7C000`)

Update 1.0.20515 (v327680) over the base game, with the add-on content "Bomb Rush Cyberfunk DLC - Base & Jay" (`0100317014B7D001`). SDK 15.3.2 (NintendoSDK_NVN 15.3.2). Team Reptile's Unity game: Unity 2021.3.20f1, IL2CPP, FMOD. Modules `main`, `subsdk0` (NintendoSDK_movie) and `sdk`. RomFS 112 files, 1.37 GB: 87 UnityFS bundles under `Data/` (1.33 GB, of which `Data/StreamingAssets/Assets/music` 462 MB), the managed assemblies and the `.fods` language files.

## What it needs

| Setting | Where | Why |
|---|---|---|
| `shader_groups /Data/=data` | [`game.tsv`](game.tsv) | every shader is a Unity `Shader` object in a UnityFS bundle under `Data/`, read by `unityfs.py` |
| `zip_store .assets:.dat:.fods:.resource:.ress` | [`game.tsv`](game.tsv) | already-compressed data the pack stores as is |
| a 5 GB guest block, `mem_reserve 0x140000000`, `mem_alias 0x118000000` | [`game.tsv`](game.tsv) | the survey's provisional layout, not measured yet |

## Shaders

The Unity bundles hold the Shader objects; the split finds 64,082 (compute 91, geometry 3, pixel 31,996, vertex 31,992) and 31,992 variation pairs. The pack's library translates all 64,082 (67,565 modules, every one valid for `spirv-val --target-env vulkan1.3`, 215.3 MB, 669.6 MB of SPIR-V before compression).

## Chinese translation (a files mod)

The Chinese fan translation is the phone's Eden mod (`files/load/0100317014B7C000/CNPatch`): three files replace the game's own under the update's RomFS — `Data/StreamingAssets/LanguageFiles/English.fods` (the Chinese text), `Data/StreamingAssets/Assets/stable_fonts` (the CJK font set, 35 MB against the game's 27 MB) and `Data/resources.assets`. It retexts the English language file, so the game and its Android APK run in English (`en-US`), not in a Chinese console language.

The `.nup` stays the game as dumped (its `English.fods` is the original, 2,023,285 bytes); the translation is a **files mod** beside the archive, in the launcher's mods folder (`android/…/dev/peanuts/mods/ModStore.java`, launched through `DM_ROMFS_OVERLAY`): `/sdcard/Games/BombRushCyberfunk/mods/cn/` with `mod.json` (`{"name":"Chinese","version":"1.0","enabled":true,"order":0,"kind":"files"}`) and `romfs/Data/…` holding the three files in the Eden layout (`<mod>/romfs`). A rebuilt `.nup` was made too but not shipped: the mod needs no 1.5 GB repack and keeps the dump intact.

## Android (AYN Thor, dedicated APK, 2026-12-09)

- `.nup` 1,507,675,515 bytes (base 1.0.0 + update 1.0.20515 + the Base & Jay add-on); Android pack 311.7 MiB (shader library `inputs 922dd25d63c5`, `vk chain a935ce9c22e5`); the library translates all 64,082 shaders into 67,565 modules.
- Runs on the Thor with Turnip: the title screen, the central menu (中心菜单 / 开始游戏 / 选项) and the skateboard menu (滑板菜单 / 选择你的滑板 / 空插槽 / 后退) are Chinese, so the files mod's overlay is read — the `.nup`'s own `English.fods` is the original. The menus present 30.0 fps (interval 2), 0 dropped of 300 frames, p99 33.33 ms, footprint 782 MiB. No `[RED]` lines.

## Open

- The SDK is 15.3.2; the host's NVN object sizes and API version have not been audited for it.
- The 5 GB memory layout comes from the survey's provisional profile; only the run above exercises it.
- The pack is the merged 1.0.20515; the base game 1.0.0 alone is untested.

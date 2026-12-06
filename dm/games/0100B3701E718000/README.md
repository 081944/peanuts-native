# Romancing SaGa 2: Revenge of the Seven (`0100B3701E718000`)

<!-- PEANUTS: a Peanuts Native profile and note (Banana Native has none for this title). -->

The Asian release (base `v0`), with update `v196608` (the release names it 1.1.0) over it: SDK 16.2.6, Square Enix, **Unreal Engine 4** (IoStore containers with LZ4-compressed shader archives), NVN, `NintendoSDK_movie` in `subsdk0`. Modules `main`, `subsdk0`, `sdk`. The add-on `0100B3701E719001` (a bonus accessory set) is in the `.nup` as `addon/0100b3701e719001/romfs`: its RomFS holds one 3-byte `dummy.dat`, because the set is content the base already has and the add-on only carries the entitlement the game checks. The pack's `aoc 1` row gives it to the game.

**Status (current): plays on an AYN Thor (Turnip 27 / Mesa 26.0.0-devel, driver ID 18), 60 fps in the field.** First run 2026-12-06 from a pack built on a PC: autosave notice, first-run brightness panel, the opening Bink movie with Chinese subtitles, the character choice, the tavern scene, then the first dungeon (`封印之地 內部`). 22,800 frames, no crash; the last 300-frame windows 0 dropped, `p99` 16.68 ms; 421 graphics + 21 compute pipelines with 0 failed; 0 audio underruns; footprint 2,498 MiB (peak 2,629). The tavern interior, the heaviest scene seen, sat at 48–54 fps. 13 `[RED]` lines, all the expected `not yet on Android` NVN stubs. The add-on `0100B3701E719001` is in the `.nup` and given to the game (`[nxlaunch] DLC 0100B3701E719001 v0 (add-on 1) …: given to the game`, `[dm] aoc: reporting 1 add-on contents {1}`, `fs mount aoc0`), 60 fps through the opening with 1 dropped frame of 298. Not run on the system driver. <!-- PEANUTS -->

## Builds

| Version | Build | `main` build ID | Shaders |
|---|---|---|---|
| 1.1.0 (`v196608`) | update | `5d1d2676db1fea78e19f04ccd331d1e5` | the tables are this version's |

`subsdk0` `220d36873cbb6d5dc39a9a37127ea80d`, `sdk` `a5cb2175cad2ca2afdd4c13577dbd079`.

## Files and shaders

- Its RomFS is 61 files, 9.59 GB: `Game/Content/Paks/pakchunk0-Switch.utoc` / `.ucas`, `pakchunk1-Switch.utoc` / `.ucas`, `pakchunk2` (empty), `global.utoc` / `.ucas` and the `.pak` of chunk 0 and 1, plus 47 Bink 2 movies in `Game/Content/Movies/30FPS` (`zip_store` keeps the split off all of them).
- The shaders are in the containers' three LZ4-compressed shader archives, `ShaderArchive-Game_Chunk0-SF_GLSL_SWITCH` (25,196 shaders), `ShaderArchive-Game_Chunk1-SF_GLSL_SWITCH` (1,784) and `ShaderArchive-Global-SF_GLSL_SWITCH` (1,411), Oodle inside (`shader_groups ShaderArchive-Global-=global ShaderArchive-=game`).
- **How the tables were made:** on a PC, `shader_split.py` with `DM_UE_DECODE` and `DM_OODLE_OOZ` (the open-source ooz decoder, `unoodle`, [dm/third_party/ooz](../../third_party/ooz/README.md)) on the `.nup` directly, `J=8`: the three archives decoded in 4.0 s and the split took 2 min. **26,811** shaders (compute 1,362, geometry 3, pixel 19,706, vertex 5,740; game 25,401, global 1,410; 5,740 variation pairs, 5,739 vertex shaders padded). ooz is not the game's own Oodle and its output has no checksum; the phone's Prepare decodes the same archives with the game's own decoder and keeps its targeted split only when the tables are the same.
- **`pakchunk1-Switch.ucas` (5.5 GB) could not be scanned on this PC** (`[RED] … MemoryError`): it holds cooked packages whose shaders, if any, are inline. The shader archives carry every shader the run drew — 0 failed pipelines and no missing-shader line — so nothing was lost; a machine with more than 7.4 GB of RAM would settle it.
- The pack: 30,530 modules, every one valid for `spirv-val --target-env vulkan1.3`; library 203.9 MB (658.0 MB of SPIR-V); pack 329.1 MiB. Chain `9041804d5228`, Vulkan chain `a935ce9c22e5`, inputs `ab6d220659f9`.

## Frame rate

The game asks for `rhi.SyncInterval` **2** (30 fps); the launcher's 60 cap lifts it to 1 (`DM_FPS_TARGET`, `main: Unreal rhi.SyncInterval (game thread) 2 → 1 vsyncs`), and the host's frame step raises the hold to 2 vsyncs when 60 does not hold. The menus and the movie ran at 60; the tavern interior asked for 16.8–27 ms of GPU a frame and sat at 48–54 fps; the dungeon held 59.9. A player who prefers the game's own pace sets the cap to 30.

## Memory

The survey's Unreal guess: `mem_reserve 0x1028000000`, `mem_alias 0x1000000000`, `app_pool 0xCD500000`, with the NPDM's 100 MB of system resource (`sys_resource 0x6400000`). The rewriter cut `FMallocBinned3` in this `main` (`main.cuts.tsv`: its constructor call at `0x1871014`). The run's footprint stayed at 2.5–2.6 GB; no heap check was run.

## Open

- A run on the system driver (Adreno's own Vulkan driver).
- The tavern interior at 60: it needs 16.8–27 ms of GPU a frame there; `DM_VK_GPU_FLOOR` and the hold keep it at 48–54.
- Longer play: battles, the overworld, the rest of the movies, saves and their reload.
- The add-on is given to the game (`aoc: reporting 1 add-on contents {1}`, `fs mount aoc0`); the accessories it unlocks were not looked for in the item menu.
- `pakchunk1-Switch.ucas` unscanned on the packing PC (above).
- Language: the dump folder has no control data, so the profile seeds `zh-Hant`; the game's menus and subtitles came up in Traditional Chinese.

## Notes

- **The first two screens take input, not time:** the autosave notice (`本遊戲具有自動儲存功能…`) waits for A, and the first launch adds the brightness panel (`畫面亮度`). `android/tools/nxctl.sh A~0.2` with `NX_PKG=dev.nxnative.android.rsaga2` is what answered them; `adb shell input keyevent` did not.
- **The launcher's card showed its letter tile (`R`) on the first run,** before the icon loaded, as it did for LOLLIPOP CHAINSAW RePOP; the icon is in the APK and shows after the card is drawn again.

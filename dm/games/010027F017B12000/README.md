# Inscryption (`010027F017B12000`)

Update 1.41.2 (v196608) over the base game, SDK 14.3.0. Unity 2019.4.39f1 IL2CPP with FMOD on NVN. Modules `main`, `subsdk0` (the SDK's movie module) and `sdk`. The update carries the whole RomFS, so the `.nup` holds update 196608 alone (3.36 GB) and the base game is not in it. First bring-up, on Android only: the title, the menu (Chinese, from the seeded `zh-Hans`), a new game's opening and the first card game, where the hand, the eight table slots, the dialogue and the camera all render. No Mac or iOS build was made, no host change was needed and no rewriter cut of the game's own modules.

## What it needs

| Setting | Where | Why |
|---|---|---|
| `sys_resource 0x1000000` | [`game.tsv`](game.tsv) | the NPDM's 16 MB of system resource: virtual address memory |
| 5 GB guest layout with the hardware pool: `mem_reserve 0x140000000`, `mem_alias 0x118000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000` | `game.tsv` | the block of the other Unity games with virtual address memory; the run maps 1.26 GB and stays inside it ([Memory](#memory)) |
| `depth_mode zero` | `game.tsv` | the build logs `depth mode near=0`, so the pipeline bases made before the game runs take the `main0_z` vertex entries |
| `present_interval display`, `fps_limit 60`, caps 30 to 60 | `game.tsv` | the game asks for present interval 2, the only thing holding it at 30 fps; with display pacing it runs 60 ([Frame rate](#frame-rate)) |
| `shader_groups /Data/=data` | `game.tsv` | everything is under `Data/`: the player's serialized files and the `StreamingAssets` bundles |
| No `pad_layout` (the 2D default) | `game.tsv` | the pad and the left stick move the menu selection and the in-game camera, A confirms and B goes back |
| SDK-wide cuts of `sdk` (`AddressRegionManager`: node area 1 GB → 62 MB, region alignment 4 MB / 32 MB / 1 GB → 2 MB) | `dm/tools/sdk_patches.py` `MATCH_CUTS`, `sdk` build `2aef2cff…` | the rules every SDK 14 build takes; both apply here by function match |

## Memory

- The NPDM declares 16 MB of system resource, so `IsVirtualAddressMemoryEnabled` is true: `nninitStartup` hands application pool − used to StandardAllocator as one 3.14 GB region at alias +0.06 GB (returning to `main+0x325110`) and sets no heap.
- Measured (AYN Thor, Turnip 26.0.0-R8, first run, about 20 minutes from the title to the first card game): 1.26 GB of the alias region mapped, the highest region at +3.76 GB of 4.38 GB, footprint 1.51 GB at the title and 1.57 GB at its peak, thermal status 0. About 0.6 GB of the alias region was left, so later chapters are worth watching ([Open](#open)).
- The `sdk` module takes the SDK-wide cuts above; the region alignment matters here as on [Subnautica: Below Zero](../010014C011146000/README.md#memory), because Unity's regions are sized N MB + 252 KB and spill past the sdk's size classes.

## Files and shaders

- RomFS: 111 files, 3.3 GB, all under `Data/`: the player's serialized files (`resources.assets` 345 MB, `resources.assets.resS` 1.73 GB, `globalgamemanagers`, `sharedassets*.assets`), 318 MB of `.bundle` files in `Data/StreamingAssets`, `Data/Managed` and `Data/Plugins`.
- 74,397 shaders: 39,194 vertex, 35,121 pixel, 58 compute and 24 geometry, read by `unityfs.py` with Unity 2019.4's layouts, from the `Shader` objects of the serialized files and the bundles; 11 are the player's GLSLC outputs in `main`. `shader_map.tsv` is 7.4 MB and `pso_pairs.tsv` 1.3 MB, the largest of any profile.
- The Android library has 79,117 modules in 320.6 MB; all pass `spirv-val` (Vulkan 1.3). Of what a readiness row could ask for, it needs shader draw parameters (the 39,194 vertex modules), the geometry shader feature (24 modules), storage image writes without format (28 modules) and subgroup ballot, shuffle and vote (30 modules); none uses more than Vulkan's minimum shared memory (`dm/tools/library_caps.py` on the v196608 library).
- The first start makes the 58 compute pipelines ahead in 0.6 s (`compute warm-up: 58 of the library's 58 compute shaders`) and builds the rest of what it draws as it goes: 109 graphics pipelines by the first card game, 0 failed.

## Frame rate

- 60 fps, not the Switch's 30: the game asks for present interval 2, which `present_interval display` ignores, and nothing else holds it at 30 — with the interval pinned (or `DM_PRESENT_INTERVAL=display` alone) the run is a steady 60.0 fps at interval 1, so there is no engine-side 30 cap to write. Measured: 60.0–60.1 fps, frame time p50 16.7 ms, GPU busy p50 4.8–6.2 ms with 28 to 125 draws.
- Its animations follow the time that really passed (Unity's `deltaTime`; the PC version runs uncapped): from the same save, the view before the pan, the hand framing and the board reached by a 0.4 s stick hold match at 30 and 60 fps screenshot for screenshot, as on [Monster Train 2](../010051701FB46000/README.md#frame-rate).
- The profile sets `fps_limit 60` with caps 30 to 60 (`fps_limit_max 60`, `fps_limit_min 30`).

## Tested on Android

The test app with this profile only (`android/games/010027F017B12000`), the pack made from the `.nup` of update 196608: `/sdcard/Games/Inscryption` holds the `.nup` (3.36 GB), the pack (411.7 MiB, whose shader library is 320.6 MB) and `save`. The build IDs are the `build` row's (`main` `036a768c…`, `subsdk0` `c781dd63…`, `sdk` `2aef2cff…`); the rewrite cuts nothing in `main` or `subsdk0`.

| Device | Driver | Readiness | Result |
|---|---|---|---|
| AYN Thor (Snapdragon 8 Gen 2, Adreno 740, 14.9 GiB, Android 13) | Turnip 26.0.0-R8 (Mesa 26.0.0-devel, git-5ac41be677; driver version 0x6463063; Vulkan 1.4.335) | passes | a save played with scripted input for about 20 minutes: the title, the menu (Chinese), a new game's opening and the first card game — dialogue, the hand with a wolf card, the eight table slots and the camera — at the game's own 30.0 fps (interval 2) first, and at 60.0–60.1 fps (interval 1) with `present_interval display`; 109 and 64 graphics + 58 compute pipelines, 0 failed, footprint 1.51 GB typical and 1.57 GB peak, thermal status 0, no crash and no `[RED]` line but the host's Metal counter stubs |

- Input was the scripted `ctl.txt` (d-pad, left stick, A and B); a physical pad and the touch screen were not used.
- Sound: one `AudioOut` (AAudio, 48 kHz stereo) with 2 underruns in the first 2,000 device callbacks (35 ms zero-padded at startup) and none after; nobody has listened to it yet.
- The driver differences are keyed on what the driver reports (`driverID` 18), as everywhere else in the host.

## Routes

- From a fresh save, once the title shows (`按任意键开始`): `A` at the menu's `新游戏`, then `A` on `继续` once the menu returns — the game writes its save at the new game, and `继续` opens the cabin. The opening's narration advances with `A`; the card game is played with the left stick and `A`.
- The opening credits (the studio and voice-actor crawl) are reached from the menu's fourth icon; `B` returns to the menu.

## Open

- Only one device and driver, and only the first card game: later chapters, the map, the cabins and the ends are not played.
- The alias region is the one thing to watch: at 30 fps it reached +3.76 GB of 4.38 GB with 1.26 GB mapped, and at 60 fps at the card table's hand view +4.26 GB with 2.25 GB mapped — 0.12 GB of headroom. Compare the `[mem] alias region mapped up to` lines on later chapters before trusting the 5 GB block on a smaller device; if it overflows, a smaller `mem_alias` or the pool is the place to look.
- The first press of `A` on `新游戏` did not leave the menu in this run; `继续` (the save the game had just written) did. Whether that is the game's own flow or an input edge the scripted path missed is not settled.
- 60 fps is verified in the opening and the first card game only; scenes with more going on (the map, later cabins) are unmeasured, and a 120 Hz panel is untested (display mode would offer 120).
- Sound is unverified by ear, and the touch screen is untested.

## Found on this game

- Nothing new: the split read the loose serialized files with the Unity 2019.4 layouts `unityfs.py` already carries ([Unity ComputeShader objects](../../../docs/reference/shaders.md#unity-computeshader-objects), the `COMPUTE_2019_4` and `Shader` forms), the [size-class alignment cut](../../../docs/reference/memory.md#size-class-alignment-doubles-unitys-regions) and the node area's [function-matched cut](../../../docs/reference/memory.md#the-sdks-address-region-node-area) applied by function match, and the host needed no change of its own.

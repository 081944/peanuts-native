# DRAGON QUEST BUILDERS 2 (`01001C500E72E000`)

Update 1.7.3d (v327680) over the base game, SDK 5.4.0 (NVN 5.4.0, Pia 5.11.3). Koei Tecmo's KTGL engine on NVN, as the `glslcCompile` calls in `main` and `subsdk0` show. Modules `main`, `subsdk0` (GLSLC), `subsdk1` (NintendoSDK_movie) and `sdk`. The game compiles its shaders with GLSLC as it loads them, so whole GLSLC outputs are the shader source: 2,068 in `LINKDATA.BIN`, 33 in `main`, and 3 compiled at run time (captured with `DM_NVN_SHDUMP`).

First bring-up on Android on 2026-12-08: the title, character creation, the opening and the ship's cabin in play on the Thor. The profile is the survey's provisional one; nothing game-specific has been needed yet.

## What it needs

| Setting | Where | Why |
|---|---|---|
| 4 GB layout: `mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `sys_resource 0x0` | [`game.tsv`](game.tsv) | the NPDM declares no system resource; `main` sets a heap of at most the pool − 64 MB |
| `pad_layout simple` | `game.tsv` | the 2D gamepad layout, as the provisional profile wrote it |

No `patches.py`. The SDK 5.4.0 NVN object sizes and API version have not been audited one by one ([NVN objects](../../../docs/reference/nvn-objects.md)); the host's SDK 7+ sizes carried this game through the route below.

## Files and shaders

- Almost everything is in `LINKDATA.BIN` (1,252,467,264 bytes) and its `.IDX`, indexed by the engine; the rest of the 82 RomFS files are sound (`.g1l.nx`) and movies (`.mp4`, in Japanese, Korean, simplified and traditional Chinese). No DLC.
- 2,104 shaders (compute 32, pixel 1,555, vertex 517), 516 variation pairs, all GLSLC outputs `shader_split.py` reads whole: `LINKDATA.BIN` 2,068, `main` 33, and 3 captured at run time (`090a021f74f49365` a vertex shader on the character creation screen; `573adc75b947b77c` and `fbf71745fc934d2f` pixel shaders on the first black screens).
- The merged 1.7.3d `.nup` is 2,061,113,617 bytes; the Android pack is 76.6 MiB with all 2,104 shaders valid and 2,219 modules through `spirv-val`.

## Peanuts Native on Android

<!-- PEANUTS begin -->
### AYN Thor, dedicated APK (2026-12-08)

- Built on Windows: `nximport_cli` (MinGW, zlib built locally) read the base NSP and the solid update NSZ and wrote one merged 1.7.3d `.nup`; `pack_android.py` then rewrote the modules and built the Vulkan library from the split package.
- Turnip v26.0.0 R8 (driver ID 18) ran the title, the main menu, character creation and name entry, the opening cutscene and the ship's cabin under control, all in simplified Chinese. Walking, the cell door prompt and the in-game menu (`+`) worked; the game created its system save (`NX6400000-SYSTEM`).
- Ship's cabin, standing: 53.1 fps (60 fps window), p99 33.35 ms, 39–42 of 300 frames dropped, GPU busy p50/p90 14.1/28.1 ms at 1920x1080, footprint 1.3 GiB. The drops are the GPU's at 1080p; resolution scaling was not tried.
- A cold start shows `LOADING` for about a minute before the title (the 2,104-shader library and the 1.25 GB `LINKDATA.BIN`); relaunches are shorter.
- The library missed 3 shaders the game compiles at run time (the first black screens and the character creation screen). `DM_NVN_SHDUMP` captured them, the split and pack were rebuilt and the red `not in the shader library` lines stopped.
- `[RED]` lines: the `mtl_*` names not yet on Android (13) and one AAudio line when the app was stopped (`the AAudio stream did not stop … DISCONNECTED: closing it`).
<!-- PEANUTS end -->

## Open

- SDK 5.4.0: the NVN object sizes, the NVN API version and the service layouts are those of a much older SDK than the games the host was written against; only the route above has shown them to work. Whether a base 1.0.0 build (`main` `7222e13e…` was not seen: the nup carries the merged 1.7.3d copy only) needs anything else is not known.
- The route stops in the ship's cabin. The tutorial island, building, the full in-game menus and a long run are not tried.
- 1080p is GPU-limited in this scene (about 13 % of frames dropped); the game's own resolution and the launcher's resolution setting have not been compared.
- Not tried: DLC (none), online (NEX), the movies (the route's cutscenes were rendered in 3D), suspend/resume in a scene, and the base game's own RomFS.

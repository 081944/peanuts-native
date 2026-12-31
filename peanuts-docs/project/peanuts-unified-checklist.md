# Peanuts Unified: upstream merge & rebase checklist

This branch (`peanuts-unified`) layers custom 60 fps unlocks, dual-screen subscreen output, custom native runtime hooks (`runtime_android.c`), and Android launcher conveniences on top of upstream Peanuts Native. When merging or rebasing onto a new upstream release, verify every section below so custom features are not silently dropped.

## 1. Custom 60 fps unlocks & frame-rate behavior

Upstream periodically refactors how frame-rate limits are stored (for example, moving `k_locks[]` out of `engine/host/hle_fpslock.c` into `games/<title ID>/game.tsv` `fps_lock` rows in v0.2.3). Check all of the following after any upstream sync:

| Game | Title ID | Mechanism | Files to verify |
|---|---|---|---|
| A Hat in Time | `010056E00853A000` | UE3 `MaxSmoothedFrameRate` (`0x2265248/0x71c`, `fps_f32`, `scale=2` -> 62 fps at target 60) | `games/010056E00853A000/game.tsv` (`fps_target 60`, `fps_lock ...`), `engine/host/fpslocker_rows.h` (`fpl_parse` must allow `scale <= 10` for `FPL_FPS_F32`) |
| Shadows of the Damned: Hella Remastered | `010037A01F96C000` | UE3 `MaxSmoothedFrameRate` (`0x3a89d40/0x694`, `fps_f32`) | `games/010037A01F96C000/game.tsv` |
| Disco Elysium - The Final Cut | `01006C5015E84000` | Display pacing (`present_interval display`, `fps_limit 60`) | `games/01006C5015E84000/game.tsv` |
| Inscryption | `010027F017B12000` | Display pacing (`present_interval display`, `fps_limit 60`) | `games/010027F017B12000/game.tsv` |
| Mario + Rabbids: Sparks of Hope (Asia) | `0100FC60185AE000` | Display pacing (`present_interval display`, `fps_limit 60`) | `games/0100FC60185AE000/game.tsv` |
| Paper Mario: The Origami King | `0100A3900C3E2000` | Display pacing (`present_interval display`, `fps_limit 60`) | `games/0100A3900C3E2000/game.tsv` |
| World of Final Fantasy Maxima | `010072000BD32000` | Display pacing + automatic 30 fps cutscene hold | `games/010072000BD32000/game.tsv` (`present_interval display`), `games/010072000BD32000/patches.py` |
| FATAL FRAME: Maiden of Black Water | `010082F015576000` | `fps_target 60` + `fps_hold off` | `games/010082F015576000/game.tsv` |
| Persona 5 Royal (Asia) | `01004B10157F2000` | `fps_target 60`, `fps_limit 60`, `fpslocker_plan` | `games/01004B10157F2000/game.tsv` |

### Stale `own_rate` cache guard

- **`app/src/main/java/dev/peanuts/app/Prefs.java`**:
  - `ownRate()` must return `false` when `Profile.of(titleId).fpsLocks` is non-empty.
  - `rates()` must fall back to `startRates()` when cached `host_rates` is `0` / `own_rate` is `true` from an older APK that lacked `fps_lock`. Otherwise `Prefs.fpsCap()` collapses to `0` (`DM_FPS_TARGET=0`) and disables the newly added 60 fps unlock.

### Upstream `fps_limit 30` defaults

Upstream defaults these 60 fps-capable profiles to `fps_limit 30` (switchable to 60 fps in Game Settings):
- Outer Wilds (`01003DC0144B6000`)
- Luigi's Mansion 3 (`0100DCA0064A6000`)
- Pokémon Legends: Z-A (`0100F43008C44000`)

## 2. Dual-screen subscreen & custom runtime hooks

### Live Vulkan subscreen (`DM_VK_SUBSCREEN`)

Used by **The Wonderful 101: Remastered (`0100B1300FF08000`)** to render the GamePad screen on the secondary display (`Screen-2`, `854x480`):

- **`app/src/main/java/dev/peanuts/app/GameDefaults.java`**: `0100B1300FF08000` entry sets `subscreen = "854x480"` and `PN_LOCK_SPIN=50`.
- **`app/src/main/java/dev/peanuts/app/GameActivity.java`**:
  - `onCreate()` must check **both** `AutoLaunch.subscreen(this)` and `GameDefaults.subscreen(id)` before calling `SubScreenDisplay.start(this, sub[0], sub[1])`.
  - `settingsEnv()` must pass `DM_VK_SUBSCREEN=<spec>` from `GameDefaults.subscreen(id)` (and `AutoLaunch.subscreen(this)`).
- **`app/src/main/java/dev/peanuts/app/SubScreenDisplay.java`**: manages the secondary `Presentation` `SurfaceView` and forwards surface/touch to `Native.setSubSurface` / `Native.subTouch`.

### Per-game native runtime libraries (`games/<title ID>/runtime_android.c`)

Built by `app/build.gradle` (`nxRtLibs` -> `pn_rt_<title ID>`) and loaded by the generic host at launch:

| Game | Title ID | File(s) | Purpose |
|---|---|---|---|
| Resident Evil 6 | `01002A000CD48000` | `games/01002A000CD48000/runtime_android.c` | Ada live in-scene costume switching (paired with RE6 dual-screen companion) |
| Resident Evil 4 | `010099A00BC1E000` | `games/010099A00BC1E000/runtime_android.c` | Ashley live in-scene costume switching (paired with RE4 dual-screen companion) |
| Persona 5 Royal (Asia) | `01004B10157F2000` | `games/01004B10157F2000/runtime_android.c`, `costumes.inc` | Additive costume table extension |
| FATAL FRAME: Maiden of Black Water | `010082F015576000` | `games/010082F015576000/runtime_android.c`, `costumes.inc` | Additive costume and accessory hooks |

Verify after merging that `app/build.gradle` still collects `nxRtLibs` and `app/host/CMakeLists.txt` still builds every `pn_rt_<title ID>` target.

## 3. Other `peanuts-unified` launcher customizations

- **Bundled GPU driver fallback (`app/src/main/java/dev/peanuts/app/GpuDriver.java`)**: if a game's saved custom driver directory is missing (e.g., an older Turnip folder was removed), fall back to `BundledDriver.defaultDirectory()` instead of the Qualcomm system driver.
- **Per-game defaults (`app/src/main/java/dev/peanuts/app/GameDefaults.java`)**: tuned language, `resScale`, `upscaler`, `lsfg`, `subscreen`, extra env vars, and preserving existing `<gameDir>/save` folders.
- **Frontend `.nutshell` launch & ABI-compatible shader libraries (`FrontendLaunch.java`, `Game.java`)**: `shadersPlayable()` accepts ABI-compatible older shader libraries (`Pack.playableLibrary` / `Pack.legacyLibrary`) so frontend launches do not fail after a shader chain bump.

## 4. Quick post-merge verification

1. **Static checks**:
   - Confirm `games/010056E00853A000/game.tsv` contains `fps_lock` for `746f0d697eeee2dd5f0b80e300cea96f`.
   - Confirm `engine/host/fpslocker_rows.h` (`fpl_parse`) accepts `FPL_FPS_F32` `scale <= 10`.
   - Confirm `GameActivity.java` `onCreate` calls `GameDefaults.subscreen(id)`.
   - Confirm all four `games/*/runtime_android.c` files exist and are picked up by `nxRtLibs` in `app/build.gradle`.
   - Run `python3 engine/peanuts/profile/gen_runtime_profile.py check-all`.
2. **Device smoke checks (AYN Thor, Turnip)**:
   - **The Wonderful 101 (`0100B1300FF08000`)**: logcat shows `subscreen: opened Presentation on display 4 (Screen-2) for 854x480` and `[dm] [vk] subscreen: swapchain`.
   - **A Hat in Time (`010056E00853A000`)**: logcat shows `UE3 MaxSmoothedFrameRate 32 → 62 fps` and `60.0 fps`.
   - **RE6 / RE4**: logcat loads `pn_rt_01002A000CD48000` / `pn_rt_010099A00BC1E000` and secondary screen companion responds to costume toggles.

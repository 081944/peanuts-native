# One APK per game

A finished game can be built as its own APK: its own `applicationId`, label, icon and lower-screen
companion, opening straight into that game. The host, profiles and shaders are the same as the
Peanuts app; the APK adds only a small build description and the game's assets. The pack and RomFS
stay outside the APK, at the paths the description names, so saves and game folders are unchanged.

The framework lives on `peanuts-per-game`. A game branch (`re6`, `mgs4`, or another title) merges that branch
and adds `dm/games/<title ID>/` and `android/games/<title ID>/`.

## Layout

```
android/games/<title ID>/
  config.json                     build description (package suffix, label, icon, pack engine)
  assets/peanuts-auto.json        what AutoLaunch puts into the launcher Intent
  assets/companions/<name>/       optional lower-screen companion (dualscreen/manifest.json)
  res/                            optional per-game icon and colours
  out/<slug>.apk                  build output (git-ignored)
```

```
dm/games/<title ID>/              profile: game.tsv, shader tables, patches.py, README.md
dm/tools/nx_extract_exefs/        ExeFS extractor (C#, LibHac); built on first use
scripts/extract_exefs.py          NSP + prod.keys → exefs/
scripts/make_game_icon.py         control icon → res/
scripts/build_game_apk.py         config.json → APK
```

## File flow

```
NSP + prod.keys ── scripts/extract_exefs.py ── exefs/ + control.nacp + icon.jpg
dump folder   ── scripts/pack_android.py  ── <dump>/<title ID>-work/android-pack/
icon.jpg      ── scripts/make_game_icon.py ── android/games/<id>/res/
profile + android-pack + config.json + peanuts-auto.json
              ── scripts/build_game_apk.py ── android/games/<id>/out/<slug>.apk
```

Only the ExeFS comes from the NSP; the APK does not carry the game. A pack needs a RomFS, so either
use the dump folder the game was extracted from or pair an extracted ExeFS with an existing RomFS
of the same version.

## RE6 end to end

Values used by the RE6 APK:

| Item | Value |
|---|---|
| title ID | `01002A000CD48000` |
| applicationId | `dev.nxnative.android.re6` |
| label | `Resident Evil 6` |
| game folder on the phone | `/sdcard/Games/ResidentEvil6` |
| pack | `/sdcard/Games/ResidentEvil6/android-pack` |
| saves | `/sdcard/Games/ResidentEvil6/save` |
| profile | `dm/games/01002A000CD48000/` |
| icon resource | `ic_re6` |

1. **ExeFS from the NSPs.** Base and update both work; an update's RomFS is a patch and is not
   extracted.

   ```sh
   python scripts/extract_exefs.py --nsp "Resident Evil 6 [01002A000CD48000][USA][v0](eShop).nsp" \
       --keys prod.keys --out F:/Games/roms/RE6_dump/base
   python scripts/extract_exefs.py --nsp "Resident Evil 6 [01002A000CD48800][USA][v131072].nsp" \
       --keys prod.keys --out F:/Games/roms/RE6_dump/updates/131072
   ```

   The output is `exefs/` plus `control.nacp` and `icon.jpg`. The build IDs printed for base and
   update differ; pack the build the profile's `build` rows describe.

2. **Pack.** From a dump folder with the ExeFS and RomFS:

   ```sh
   python scripts/pack_android.py F:/Games/roms/RE6_dump --version 131072
   ```

   The pack is `<dump>/<title ID>-work/android-pack/`. Copy it and the RomFS to the phone's game
   folder (`/sdcard/Games/ResidentEvil6/`).

3. **Profile and shaders.** `dm/games/<title ID>/` holds `game.tsv`, the shader tables and
   `patches.py`; build the shader library as in [android/SHADERS.md](../SHADERS.md).

4. **Build description.** `android/games/<title ID>/config.json`:

   ```json
   {
     "slug": "re6",
     "label": "Resident Evil 6",
     "icon": "ic_re6",
     "game": "/sdcard/Games/ResidentEvil6",
     "pack": "/sdcard/Games/ResidentEvil6/android-pack",
     "save": "/sdcard/Games/ResidentEvil6/save",
     "pack_engine": "fake"
   }
   ```

5. **Runtime Intent.** `android/games/<title ID>/assets/peanuts-auto.json`:

   ```json
   {
     "game": "/sdcard/Games/ResidentEvil6",
     "pack": "/sdcard/Games/ResidentEvil6/android-pack",
     "save": "/sdcard/Games/ResidentEvil6/save",
     "run": true,
     "skip_driver_prompt": true,
     "companion": ""
   }
   ```

   The `game`, `pack` and `save` values are what the app uses; keep them equal to `config.json`.
   `run: true` starts the game (with `false` the app opens the game's card and waits).

6. **Icon.** From the `icon.jpg` the extractor wrote:

   ```sh
   python scripts/make_game_icon.py --game 01002A000CD48000 --source F:/Games/roms/RE6_dump/icon.jpg
   ```

   This writes full-size rounded-square mipmaps under `android/games/<title ID>/res/`, without an
   inset or border. Both launcher icon slots use the same artwork and shape. The resource name is
   `config.json`'s `icon`. An adaptive icon is omitted because the device's mask can force a circle;
   a launcher's own icon normalization remains a launcher setting.

7. **Lower screen (optional).** Put a companion package under
   `assets/companions/<name>/dualscreen/manifest.json` and set `"companion": "companions/<name>"`.
   The manifest must name the game's `title_id`; the runtime matches it to the running title. On
   first launch `AutoLaunch` copies the directory to `<pack>/../peanuts/<name>`, where the companion
   runtime scans; nothing in the host changes per game.

8. **Build and install.**

   ```sh
   python scripts/build_game_apk.py --game 01002A000CD48000
   adb install -r android/games/01002A000CD48000/out/re6.apk
   ```

   The package is `dev.nxnative.android.re6`, beside the test app `dev.nxnative.android.peanuts`.
   It opens directly into `GameActivity`; there is no Home screen, no "Who's playing?" and no Turnip
   recommendation when `skip_driver_prompt` is true.

## MGS4 build description

The `mgs4` branch uses the same per-game APK flow as RE6, with these existing values:

| Item | Value |
|---|---|
| program/profile ID | `0100D0B01C4F4002` |
| applicationId | `dev.nxnative.android.mgs4` |
| label | `METAL GEAR SOLID 4` |
| game folder | `/sdcard/Games/MGS4` |
| pack | `/sdcard/Games/MGS4/android-pack` |
| saves | `/sdcard/Games/MGS4/save` |
| icon resource | `ic_mgs4` |

The [game note](../../dm/games/0100D0B01C4F4002/README.md) records the resolved startup abort and verified title-screen run. Gameplay beyond that screen remains unverified.

## config.json

| Key | Meaning |
|---|---|
| `slug` | applicationId suffix: `dev.nxnative.android.<slug>` (lower-case letters and digits) |
| `label` | app name |
| `icon` | resource base name made by `make_game_icon.py` |
| `game` | game folder on the phone |
| `pack` | pack folder inside it |
| `save` | save folder; the launcher stores it as `save_<title ID>` |
| `pack_engine` | `fake` for a pre-packed game, or `native` with `pack_stage` for on-device Prepare |
| `pack_stage` | the on-device packer stage (native only) |
| `version` | optional version name for the APK |

`game`, `pack` and `save` are also in `peanuts-auto.json`; the runtime file is authoritative, and
the build script checks that all three are present in both.

`peanuts-auto.json` can also name `title_id` and `language` (a console language code such as
`zh-Hans`). For the matching title, the first successful addition seeds that language when no
language is saved. Existing choices and later changes, including Phone language, are preserved.
Other games and APKs without these fields retain their normal language behavior.

## How the APK starts a game

`MainActivity.onCreate` calls `AutoLaunch.fill(this, getIntent())` before its normal Intent handling.
When `assets/peanuts-auto.json` exists and the Intent does not already name a game, `AutoLaunch` adds
`game`, `pack`, `save` and `run`; the existing `fromIntent` path then checks the pack, sets the save
folder and starts `GameActivity`. The game process is the same `:game` process as the test app.

The save path is unchanged by the package name: `save` is stored as `Prefs.folder("save_<title ID>")`,
so a new applicationId still writes to `/sdcard/Games/<game>/save`.

## Merging peanuts-native

All framework files are new; only three upstream files have hooks:

- `android/app/build.gradle`: the `manifestPlaceholders` default and `apply from: 'peanuts-games.gradle'`
- `android/app/src/main/AndroidManifest.xml`: `${nxIcon}` and `${nxIconRound}`
- `android/app/src/main/java/dev/nxnative/android/MainActivity.java`: the `AutoLaunch.fill` call and
  the `!AutoLaunch.skipDriverPrompt()` guard

Merge `main` into `peanuts-per-game`, then merge `peanuts-per-game` into the game branch. Conflicts
stay on those lines; everything under `android/games/`, the three scripts and the C# tool are new.

## Adding another game

1. `git switch -c add-<title> peanuts-per-game`
2. Add `dm/games/<title ID>/` (profile, shader tables, note; see [dm/games/README.md](../../dm/games/README.md)).
3. Extract or obtain the dump, build its pack, copy pack and RomFS to `/sdcard/Games/<folder>/`.
4. Add `android/games/<title ID>/config.json` and `assets/peanuts-auto.json`.
5. Run `make_game_icon.py` with the game's control icon.
6. Add a companion package if the game gets a lower screen.
7. `python scripts/build_game_apk.py --game <title ID>`, install and run.

## Troubleshooting

| Symptom | Cause |
|---|---|
| Opens Home instead of the game | `peanuts-auto.json` missing, `run` false, or the Intent already named a game |
| Turnip dialog still appears | `skip_driver_prompt` false, or the config asset did not load |
| Wrong icon | `config.json`'s `icon` does not match the resource `make_game_icon.py` wrote |
| "Pack from other tools" | the pack was built by a different rewriter; re-pack with this branch |
| Companion page missing | `dualscreen/manifest.json` lacks the title ID, or the copy failed before storage permission |
| Prepare does not build a pack | `pack_engine` is `fake`; use `native` with an on-device stage |

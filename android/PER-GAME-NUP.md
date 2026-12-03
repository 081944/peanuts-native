# Per-game dedicated APK and Zstd NUP workflow

Standard procedure for bringing a Switch 1 title onto Android as a dedicated single-game APK (`dev.nxnative.android.<slug>`) backed by a single-file Zstd-compressed `.nup` archive (`android/NUP.md`).

## 1. Branch and pre-flight checks

1. Start a dedicated game branch from `peanuts-per-game`:
   ```sh
   git checkout -b <slug> peanuts-per-game
   ```
   Reusable host, launcher, tooling, and documentation changes stay on `peanuts-per-game`; game-specific profiles, icons, and configs stay on `<slug>`.
2. Check whether the title already has a profile under `dm/games/<title_id>/`.
3. Inspect the dump container (`.nsp` or `--merged` `.xci`) and verify `ExeFS/main.npdm`:
   - `flags & 1` must be `1` (AArch64). 32-bit ARM (`a32`) titles cannot run in Peanuts Native — stop and report immediately if `is_64bit` is false.
   - Record the base `title_id`, update version (decimal), display version, and `main` / `subsdk*` / `sdk` NSO build IDs.

## 2. Extract dump, check emulator mods and saves

1. Extract into `<rom folder>/<title_id>-work/dump/` (never inside the repository):
   - Merged base + update into `dump/updates/<version>/` (`ExeFS/`, `RomFS/`, `control.nacp`, `icon.jpg`).
   - Any add-on DLCs into `dump/dlc/<dlc_title_id>/0/romfs/` (the layout `dm/tools/nup_pack.py` reads).
2. Check connected test device for existing emulator mods (`load/<title_id>/`) and saves (`nand/user/save/.../<title_id>/`):
   - If a localization patch or RomFS mod exists (e.g., `CN_Patch`), inspect its `config.ini` to determine the required target `language` (such as `ja` when a Chinese patch replaces the Japanese locale) and verify every patched file matches its RomFS target.
   - Never modify or delete the emulator's original save folder; copy saves into the game's portable save folder during deployment.

## 3. Game profile and shader tables (new titles only)

Skip if `dm/games/<title_id>/` already exists and matches the dump's build IDs.

1. Create `dm/games/<title_id>/game.tsv` (matching `main.npdm` `sys_resource` / memory layout and `sdk` build IDs), stub `.tsv` tables, `README.md`, and add its row to `dm/games/README.md`.
2. Run `dm/gfx/tools/shader_split.py` on the **unmodified** extracted `RomFS` + `ExeFS/main` with `DM_GAME=<title_id>` to generate `shader_map.tsv`, `shader_facts.tsv`, `shader_pairs.tsv`, `pso_pairs.tsv`, and the shader package `<work>/android-shaders/pkg`.
3. Verify that any overlaid localization mod files do not replace shader-bearing archives (or re-verify shader split if they do).

## 4. Trim unused languages and pack `.nup`

1. Overlay any RomFS localization patch into `dump/updates/<version>/RomFS/`.
2. Audit `RomFS/` for safe, standalone unused-language assets following these retention rules:
   - **Voice / audio:** Keep **Japanese** voice as primary (strip non-Japanese voice archives/movies when safely standalone, e.g., English-only voice `.cpk` or `*_E.usm` variants).
   - **Text / UI localization:** Keep **Chinese** (`zh-Hans` / Chinese patch) **plus at least one fallback language (Japanese or English, preferring the game's default boot language)**, and keep all `Common` / shared assets and shader-bearing files. Never delete files listed in `shader_map.tsv` or `shader_files.tsv`.
3. Pack the trimmed update and all DLCs into a single Zstd-compressed `.nup`:
   ```sh
   python3 dm/tools/nup_pack.py <work>/dump <work>/<Name>.nup --level 3
   ```

## 5. Pack Android code and Vulkan shaders

Run `scripts/pack_android.py` directly against the `.nup` (reusing `<work>/android-shaders/pkg` or `--shader-cache` when already split/built):

```sh
python3 scripts/pack_android.py <work>/<Name>.nup --out <work>/android-pack -J 12
```

Confirm all shaders translate and pass `spirv-val`, and that `android-pack/pack.tsv` references `<Name>.nup:update/<version>/romfs` and any `addon/<dlc_id>/romfs` entries.

## 6. Dedicated APK config, icon, and build

1. Create `android/games/<title_id>/config.json`:
   ```json
   {
     "slug": "<slug>",
     "label": "<Game Label>",
     "icon": "ic_<slug>",
     "game": "/sdcard/Games/<Folder>/<Name>.nup",
     "pack": "/sdcard/Games/<Folder>/android-pack",
     "save": "/sdcard/Games/<Folder>/save",
     "pack_engine": "fake"
   }
   ```
2. Create `android/games/<title_id>/assets/peanuts-auto.json` with matching `title_id`, `language`, `game`, `pack`, `save`, `"run": true`, `"skip_driver_prompt": true`, and `"companion": ""`.
3. Generate rounded-square launcher icons from the extracted control icon:
   ```sh
   python3 scripts/make_game_icon.py --game <title_id> --source <work>/dump/updates/<version>/icon.jpg
   ```
4. Build the debug APK:
   ```sh
   python3 scripts/build_game_apk.py --game <title_id>
   ```

## 7. Deploy and verify on device (Turnip)

1. Identify the target test device explicitly when multiple ADB devices are connected (`adb -s <serial>`).
2. Install `android/games/<title_id>/out/<slug>.apk` and grant storage access:
   ```sh
   adb -s <serial> install -r android/games/<title_id>/out/<slug>.apk
   adb -s <serial> shell appops set --uid dev.nxnative.android.<slug> MANAGE_EXTERNAL_STORAGE allow
   ```
3. Push `<Name>.nup` and `android-pack/` to `/sdcard/Games/<Folder>/`. Do not push unpacked `RomFS/`.
4. Create `/sdcard/Games/<Folder>/save/` matching `peanuts-auto.json`'s `"save"` path (the launcher prompts if it is missing), copy any imported emulator save files into it, and record their SHA-256 hashes. If the launcher resolves a `.nup` default save under `<title_id>-work/save/`, keep it in sync as well.
5. Wake the screen, launch `dev.nxnative.android.<slug>/dev.nxnative.android.MainActivity`, run ~20–25 s on bundled Turnip, capture a screenshot (`screencap -p` to device then `adb pull`), and force-stop the package afterwards.
6. Inspect the run log under `/sdcard/Games/<Folder>/<title_id>-work/.banana/logs/`:
   - Confirm `DM_ROMFS` mounted `<Name>.nup:update/<version>/romfs` (and DLCs if present).
   - Confirm target language, frame pacing / FPS, 0 failed pipelines, no unexpected `[RED]` / `CRASH` / `UNIMPL` lines, and that imported save files are intact.

## 8. Document, validate, and commit

1. Record the configuration, `.nup` trimming details, shader counts, and Turnip verification results in `dm/games/<title_id>/README.md`.
2. Run validation checks (`python3 dm/peanuts/profile/gen_runtime_profile.py check-all` and `python3 -m unittest dm.tools.tests.test_docs`).
3. Stage only source files (never `.apk`, `.so`, `.nup`, keys, or game dumps) and commit on `<slug>`.

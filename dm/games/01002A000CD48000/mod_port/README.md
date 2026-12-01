# RE6 PC-to-Switch mod toolkit

This directory versions the dependency lock, configuration format and the exact Model Editor core used by the Ada converters. User commands stay in `scripts/`. Game resources, generated overlays, executable tools, virtual environments and build trees stay in the external game work directory.

The supported recipes are the measured `RE6NudeADABak` and `QiPaoBai` replacements for RE6 update 131072. This is not a general PC-mod converter. The dedicated diagnostic host also supports experimentally validated live switching between Original and Ada replacement. Conversion findings and device acceptance are in the [game note](../README.md#pc-mod-portability-2026-12-01-partial-validation).

## Tracked layout

| Path relative to the repository | Purpose |
|---|---|
| `scripts/re6_mod_tools.py` | Unified configuration, dependency build, diagnosis and recipe commands |
| `scripts/port_re6_ada_mod.py` | Ada model and texture conversion; standalone CLI retained |
| `scripts/port_re6_qipao_mod.py` | White dress recipe; standalone CLI retained |
| `scripts/compare_re6_retail_port.py` | PC retail conversion compared with Switch retail resources |
| `scripts/validate_re6_mod.py` | Independent repository C decoder checks for generated texture mips |
| `scripts/prepare_re6_runtime_assets.py` | Separate resource namespaces for the experimental live switcher |
| `dm/games/01002A000CD48000/mod_port/config.example.json` | Version 1 portable path configuration |
| `dm/games/01002A000CD48000/mod_port/dependencies.lock.json` | Upstream revisions, source hashes, reference encoder hash and vendored file hashes |
| `dm/games/01002A000CD48000/mod_port/requirements.txt` | Validated Python dependency versions |
| `dm/games/01002A000CD48000/mod_port/vendor/re6-model-editor/` | Unmodified dependency subset, with upstream licenses and notices |
| `dm/tools/tests/test_re6_mod_port.py` | ARC preservation, packed colour and layout tests |
| `dm/tools/tests/test_re6_mod_tools.py` | Configuration, dependency integrity and safe extraction tests |

The research-only Revil source checkout and SideLoader investigation are not runtime dependencies. They are referenced in the game note; copying those trees or historical failed conversions is unnecessary for running this toolkit.

## Configure once per computer

Use Python 3.11 or newer with the versions in `requirements.txt`. On Windows the source build additionally needs Visual Studio 2022 with C++ tools, a Windows SDK including `fxc.exe`, CMake and clang on `PATH`. The encoder currently makes this a Windows workflow.

From the repository root:

```powershell
python -X utf8 scripts/re6_mod_tools.py init
```

Edit `.re6-mod.local.json`. It is ignored by Git. An alternate config is selected with `--config <file>` before the command. Paths use strings; forward slashes work on Windows. Relative paths resolve from the configuration file's directory, independently of the terminal's current directory. Do not commit machine paths.

| Config field | Meaning |
|---|---|
| `schema_version` | Must be `1` |
| `switch_romfs` | Original extracted Switch RomFS root containing `nativeNXx64/arc/NX`; these converters require ordinary unwrapped ARC v7 inputs |
| `pc_original` | Original PC resource root containing `nativePC/arc/DX9` |
| `pc_mods.ada` | Ada replacement root containing `nativePC/arc/DX9` |
| `pc_mods.qipao` | White dress replacement root containing `nativePC/arc/DX9` |
| `work_root` | External work directory, normally `<dump parent>/01002A000CD48000-work/mod-port/toolkit` |
| `texconv` | Encoder executable path; optional, defaults to `<work_root>/tools/texconv.exe` |

Install Python packages using the interpreter that will run the toolkit. A venv belongs under the external `work_root`, not in the checkout:

```powershell
python -m venv <work_root>/.venv
& <work_root>/.venv/Scripts/python.exe -m pip install -r dm/games/01002A000CD48000/mod_port/requirements.txt
```

Subsequent examples use `python`; substitute that venv interpreter if needed. No Blender installation is required for the vendored core.

## Restore executable tools from source

```powershell
python -X utf8 scripts/re6_mod_tools.py build-tools
python -X utf8 scripts/re6_mod_tools.py doctor
```

`build-tools` downloads the locked DirectXTex source revision, verifies the archive SHA-256, and builds `texconv` in Release x64 with DirectX11 enabled and OpenMP disabled. It also compiles `nvn_layout.dll` from this repository's `nvn_tex.c` and `nvn_deswizzle.c`. Nothing is downloaded into the repository. The external build tree retains upstream licensing files. `tools/build.json` records executable hashes and layout source hashes. Existing encoder outputs and source trees are never overwritten; for a repeated build use a fresh external work root and encoder path. A failed partial build is retained for diagnosis.

The source-built encoder can produce slightly different BC blocks from the original Microsoft May 2026 reference executable even at the same source revision, due to build differences. Treat its output as a new conversion candidate. For byte-identical reproduction of the accepted overlays, keep the existing reference executable and verify it against the lock. To copy it into a new configured encoder path:

```powershell
python -X utf8 scripts/re6_mod_tools.py import-encoder <existing-texconv.exe>
```

The destination `texconv` path must not exist. If tools have already been built, set `texconv` in the local config to a new path such as `<work_root>/tools/reference/texconv.exe` before importing. This does not replace the independently built native verifier. `doctor` accepts either the locked reference encoder or the source-built executable matching the local build receipt. An unknown executable is rejected. No executable is stored in Git.

## Convert and compare

```powershell
python -X utf8 scripts/re6_mod_tools.py port ada --name ada-v4
python -X utf8 scripts/re6_mod_tools.py port qipao --name qipao-v2
python -X utf8 scripts/re6_mod_tools.py compare --name retail-control
python -X utf8 scripts/re6_mod_tools.py validate <work_root>/outputs/ada-v4
python -X utf8 scripts/re6_mod_tools.py validate <work_root>/outputs/qipao-v2
```

Run names allow ASCII letters, digits, dots, underscores and hyphens. Each run gets a new output directory. Existing outputs are refused, and inputs are read only. These commands do not install an APK, deploy an overlay, access a phone or change a save.

```text
<work_root>/
  .venv/                         optional Python environment
  tools/
    DirectXTex-<commit>/          verified upstream source
    directxtex-build/             CMake build tree
    texconv.exe                  source-built encoder (default path)
    reference/texconv.exe         optional accepted reference encoder
    nvn_layout.dll               independent decoder built from repository source
    build.json                   build provenance
  outputs/<run-name>/
    romfs/nativeNXx64/arc/NX/     generated overlay (port recipes)
    encoding/                    intermediate DDS/images
    report.json                  converter-specific resource/input hashes and measurements
    toolkit-run.json             schema 1; script, lock and encoder hashes, action and variant
    layout-validation.json       schema 1; independent decoder results, when requested
```

The existing converter `report.json` formats remain unchanged. `toolkit-run.json` is a separate versioned envelope. `layout-validation.json` checks each changed or newly included ordinary power-of-two, single-image BC4/BC5/BC3 texture against the independent C decoder, including mip offsets and bytes. Unsupported resources are listed explicitly; they are not counted as checked. Each archive's SHA-256 is included. An existing validation report is refused. Offline verification never sets `device_verified` to true.

## Package a game-local library and release APK

After conversion and validation, prepare a new external library directory:

```powershell
python -X utf8 scripts/prepare_re6_mod_library.py --ada-output <accepted-ada-output> --qipao-output <accepted-qipao-output> --out <new-library-directory>
```

The packager checks the exact five/seven archive sets against their conversion reports before creating output. It copies the overlays into `ada-replacement/romfs/` and `qipao-white/romfs/`, writes disabled `mod.json` manifests and a hash catalog, and refuses an existing output. Copy the resulting contents into the portable game's `mods/` directory. Both variants remain disabled, so the default is the original costume. The catalog explicitly reports `live_switch_available: false`; this library does not implement an immediate costume change.

Build the dedicated signed release with `python -X utf8 scripts/build_re6_release.py`. Set `JAVA_HOME` and `ANDROID_HOME` for the local Android toolchain. The ignored `.local/signing/release.json` supplies `store_file`, `key_alias` and `store_password`; a relative keystore path resolves beside that config. Signing credentials go to Gradle through environment variables. The wrapper runs `assembleRelease` and `lintRelease`, then copies the APK into the ignored `android/games/01002A000CD48000/out/re6.apk`. It uses package `dev.nxnative.android.re6`, label `Resident Evil 6`, the generic native host and the existing mod runtime. Use `--version` and `--version-code` for subsequent releases; keep the existing release keystore for updates. Never commit the signing config, keystore or APK.

Focused library verification: `python -X utf8 -m unittest dm.tools.tests.test_re6_mod_library`.

### Experimental runtime resources

`scripts/prepare_re6_runtime_assets.py --ada-output <accepted-ada-output> --qipao-output <accepted-qipao-output> --out <new-external-directory>` exports campaign character resources into separate `pl06a0` and `pl06b0` folder namespaces. It verifies the accepted archive hashes, refuses conflicting resources and existing output, retains spelling, and changes only equal-length character-folder references inside MRL payloads. Every aliased material texture must be present in the export. Models, texture payloads and chain data remain byte-identical to their accepted input entries. Shared references outside the character folder continue to use retail resources.

This writes an enabled file-only MOD containing new resource identities; it does not replace retail paths or choose a starting costume. Copy the export into `mods/runtime-costumes/` beneath the portable game folder. `runtime-assets.json` records output hashes and leaves `device_verified` false: exporting a new set cannot certify its device behaviour. The compiled companion and game-owned hook are enabled only in the per-title diagnostic host with `DM_RE6_LIFECYCLE=switch-test`. Build that host with `-PnxGames=01002A000CD48000 -PnxGenericHost=false`; the generic formal-release host does not compile the hook. `observe` enables tracing only, and an unset switch disables both tracing and switching.

On 2026-12-01 the owner confirmed successful live switching in Ada campaign gameplay on Turnip R8. Logs recorded eight completed changes, four in each direction including cached-resource reuse, with both model and material installed on the game thread and actor/transform checks passing. The lower screen waits for the original material binding before enabling Original and Ada replacement. Requests carry an actor generation; loaded resources are retained through the engine resource manager and released when the tracked actor is destroyed. Build ID, original hook targets, setter entries and matching 51-bone metadata are checked before guest changes.

This remains a diagnostic feature. White dress resources are exported but its 48-bone model is refused by the live switcher. Damage material transitions, cutscenes, LOD changes, multiple Ada instances and destruction after switching still require device coverage. The formal release defaults to original clothing and its archive-library catalog keeps `live_switch_available: false` because that package has no live-switch backend.

Focused runtime verification:

```powershell
python -X utf8 -m unittest dm.tools.tests.test_re6_lifecycle dm.tools.tests.test_re6_runtime_assets dm.tools.tests.test_env_switches dm.tools.tests.test_docs
```

## Dependency maintenance and licenses

The Model Editor subset is an initial documented vendor import at commit `7d8add95b7cd583be1c88280b91552b4302ecc25`. The files are unmodified and checked individually against `dependencies.lock.json`. It includes only the package initializers and the three used core modules: `mod211`, `tex` and `vertex`. The upstream `LICENSE`, `NOTICE.md` and `LICENSES` attribution files are retained. This subset is GPL-3.0-or-later; the repository's top-level MIT license does not relicense it. Preserve the upstream license obligations when distributing software incorporating this dependency.

DirectXTex is MIT-licensed and remains an external source build at the locked revision. The native texture decoder is already repository source; do not vendor another copy of it. Updating a dependency requires an explicit revision/hash update, retained notices, focused tests, a retail control comparison and fresh MOD verification. Do not silently track an upstream branch head.

```powershell
python -X utf8 -m unittest dm.tools.tests.test_re6_mod_port dm.tools.tests.test_re6_mod_tools dm.tools.tests.test_docs
```

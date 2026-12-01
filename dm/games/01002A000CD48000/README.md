# Resident Evil 6 (`01002A000CD48000`)

Base game v0 with update v131072 (1.0.2), SDK 6.5.0. Capcom's MT Framework 2.x, rendering with **NVN**. Modules `main`, `subsdk0` and `sdk`.

This profile was written from the verified nx2android bring-up of the same title (d:/Temp/HH/RE6NX2A/RE6_PORT_NOTES.md) and a survey of the extracted game files. It was packed for Android and played on an AYN Thor (Adreno 740, Turnip): the title screen runs at 60 fps (frame p50 16.7 ms, GPU busy p50 8.9 ms at 1080p; 5–6 ms at 720p), with the pack's 80,274 translated shaders and no red line.

## What was found

- **Modules.** `main` `061d2a06…`, `subsdk0` `b9c00c02…`, `sdk` `b2872a7b…`; the update changes `main`.
- **RomFS.** 15,298 MiB, packed by nx2android's `porter/romfs_pack.py` in its **NXZR** format (each file as zstd blocks behind a 32-byte header). Sizes: `nativeNXx64/arc` 11,851 MiB (models, textures, scenarios), `sound` 2,281 MiB, `sound_dlc` 607 MiB, `movie` 424 MiB, `sa` 122 MiB. The Android host reads it in place with `DM_ROMFS_ZSTD=1` (`hle_fs.c` `zf_*`), so the 15 GB folder nx2android already has is reused as is.
- **Shaders.** MT Framework packages: `nativeNXx64/arc` holds `ARC\0` archives whose entries here are 0x50 bytes with a 64-byte path (the 0x90/128-byte form The Great Ace Attorney Chronicles uses); the rest sit in `main`. 80,274 keys (`shader_map.tsv` 9.4 MB, `shader_pairs.tsv` 2.7 MB), one library of 374 MB in the pack.
- **Textures.** MT Framework streams character textures into pool pages from the CPU after `nvnTextureInitialize` and never flushes them, so the profile sets `tex_flush_upload` and `tex_dirty_upload` (otherwise characters upload as black).
- **Memory.** 4 GB layout: `mem_reserve 0x100000000`, `mem_alias 0x10000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000`, `sys_resource 0x0`, `mem_used 0x4e00000`.

## Generic changes this game needed

- `dm/gfx/tools/shader_split.py`: the MT Framework archive reader detects the 0x50-byte entry form by validating each entry (offset bounds, printable path), and keeps the 0x90-byte form for other games.
- `dm/tools/patch_nso.py`: in `far_base`, the jump window is 32 instructions instead of 16 (RE6's bounds check at `main+0x7a352c` is 22 instructions before `br x18`).

Neither is a game-specific branch: both are the existing readers accepting one more layout.

## Found on this game

- **Changed, 2026-11-30:** Auto touch controls now check attached controllers before the first frame, independently of player assignment; see [Touch controls remain visible until the first controller button](../../../docs/reference/services.md#android-touch-controls-remain-visible-until-the-first-controller-button). The dedicated launcher icon uses identical, full-size rounded-square artwork for both icon slots, without an adaptive circle mask or inset. A launcher's own icon normalization can still override its display.

- **Resolved, 2026-11-30:** the shared launcher now keeps runtime configuration, logs and caches under this dump's `.banana/`, with the existing save in `save/`. A canonical test APK verified the paths and Turnip R8, ran about 4,500 frames around 60 fps, and was stopped after the check. See [Runtime settings lost when replacing an APK](../../../docs/reference/packing.md#runtime-settings-lost-when-replacing-an-apk-android). After the owner removed the older APK, the dedicated APK was rebuilt in the primary checkout and installed successfully as `dev.nxnative.android.re6`, labelled `Resident Evil 6`. The build and Android lint passed; the APK contains the shared host, only the RE6 runtime profile, and the hash-verified bundled Turnip R8. Game-folder access was granted and the existing save hash remained unchanged. The installed dedicated app was not launched during this packaging check.

- **Resolved, 2026-11-30:** immediate exit while loading `system\\app_shader\\AppShaderPackage`, followed by the SDK's `Break` at `sdk+0x371744`. The file was NXZR-compressed but the host returned the stored bytes with decompression disabled by default. See [NXZR files exposed as compressed bytes](../../../docs/reference/packing.md#nxzr-files-exposed-as-compressed-bytes). Updated test APKs reached the frame loop on Thor with Turnip R8, the 80,274-shader library and NXZR decoding enabled by default. A session using the game's own `save` directory ran over 11,000 frames around 60 fps without an unexpected error group. Existing save data was preserved.
- **Resolved default, 2026-11-30:** adaptive GPU control existed but was disabled by default. See [Fixed GPU floor by default](../../../docs/reference/frame-rate.md#fixed-gpu-floor-by-default-android). A fresh APK session with no adaptive environment override logged the auto controller, a released floor and 220 MHz at 59.9 fps in a light scene. Earlier live comparisons also observed 348 and 550 MHz. These are scene-dependent clock observations; charging and changing scenes prevent a quantified power-saving claim.

## PC mod portability investigation (2026-12-01, open)

The runtime bring-up above does not establish PC mod compatibility. No converted mod has been validated in game in this investigation. Start with existing MT Framework tools and references; RE Engine / Monster Hunter Rise resource conversion is a different pipeline.

### Measured inputs

The owner's migrated backup contains `YuanBan` (9 original PC ARC files, 21.6 MiB), `QiPaoBai` (110 ARC files, 612.6 MiB), and `RE6NudeADABak` (111 ARC files, 191.6 MiB). These names identify local input sets, not distributable assets. All nine original PC archives were compared with both mod sets by decompressed entry content; their entry sizes were checked against the ARC size mask. Scenario archives have no matching PC original in this backup and have not been classified.

| Archive | QiPaoBai changed entries / additions | RE6NudeADABak changed entries / additions |
|---|---|---|
| `MenuAda.arc` | 4 / 0 (3 MOD, 1 CTC) | 1 / 0 (MOD) |
| `uPl06AdaA.arc` | 2 / 0 (MOD, CTC) | 1 / 0 (MOD) |
| `uPl06HandLeftAdaA.arc`, `uPl06HandRightAdaA.arc` | 1 / 0 each (MOD) | 0 / 0 each |
| `uPl06HeadAdaA.arc`, `uPl06AcHeadAdaA.arc` | 0 / 0 each | 0 / 0 each |
| `uPlTex0600_0.arc`, `_1.arc`, `_2.arc` | 33 / 30 each (5 MRL, 28 TEX changed) | 3 / 0 each (TEX) |

Additions are included in changed counts. Counts are per archive, not unique resources across archives. A small installed footprint can therefore come from entry deltas rather than copying every PC archive.

The extracted Switch update has matching archives under `nativeNXx64/arc/NX/`, whereas the PC backup uses `nativePC/arc/DX9/`. This is an observed path mapping for these archives, not a general platform conversion rule. The following pairs were sampled directly:

| Resource | PC | Switch | Implication |
|---|---|---|---|
| ARC | Version 7, 0x50-byte entries | Version 7, 0x50-byte entries | Reuse an existing ARC reader/writer, preserving the Switch archive's unrelated entries. `uPl06AdaA.arc` has 87 PC entries versus 112 Switch entries. |
| MOD | Version 211 (`0xD3`) | Version 211 (`0xD3`) | A shared version is promising but does not prove mesh, skeleton, material hash or vertex-layout compatibility. |
| MRL | Version 33 in sampled PC material | Version 36 in sampled Switch material | PC material bytes cannot be assumed compatible; preserve the Switch material when possible and establish the differences before adding new materials. |
| TEX | Version `0x9A` | Version `0xA1` | Requires a target-specific writer and payload layout, not just a renamed archive or patched version byte. Sampled Switch normal / mask / colour format IDs are `0x1F` / `0x19` / `0x2B`. |

### Existing tools and source checks

Sources were fetched and inspected on 2026-12-01; support claims below are scoped to the inspected documentation/code, not a successful local conversion.

- [RE6 ARC Tool / ARC Studio](https://github.com/Dimcirui/RE6-ARC-Tool): PC ARC v7 extraction, integrity checking and repacking, preserving unchanged compressed streams; PC TEX/DDS write-back. Its [ARC implementation](https://github.com/Dimcirui/RE6-ARC-Tool/blob/HEAD/re6arc/arc.py) documents the size flags and 0x50-byte table. Candidate for container handling, not a demonstrated Switch TEX writer.
- [RE6 Model Editor](https://github.com/Dimcirui/RE6-Model-Editor): MOD 211 import/export with a dependency-free core, plus MRL, CTC and CCL tools. The author reports extensive PC round-trip checks but explicitly lists missing in-game verification for exported resources. Its [TEX module](https://github.com/Dimcirui/RE6-Model-Editor/blob/HEAD/re6_model_editor/core/tex.py) explicitly handles PC TEX and builds version 154 (`0x9A`); it is not a Switch `0xA1` writer.
- [RandomTBush's Capcom MT Framework Switch TEX script](https://github.com/RandomTBush/RTB-QuickBMS-Scripts/blob/master/Textures/CapcomMTFrameworkSwitch_TEX.bms): existing Switch TEX-to-DDS layout/format reference, including `0x19` as BC4, `0x1F` as BC5 and `0x2B` as BC3 sRGB. This is a decoder with stated limitations, not a reverse converter; validate its output on RE6 samples and verify every mip before deriving a writer.
- [RevilLib toolset](https://github.com/PredatorCZ/RevilLib/blob/master/toolset/README.md): ARC extraction/creation and MT Framework TEX-to-DDS with an explicit `NSW` platform option. [Its texture implementation](https://github.com/PredatorCZ/RevilLib/blob/master/src/tex.cpp) applies NX tiling and distinguishes PC/NSW normal-map formats, but the inspected loader dispatch does not register `0xA1`. Test support first; do not promise RE6 Switch conversion from the platform option alone. The older [RevilToolset](https://github.com/PredatorCZ/RevilToolset) is archived and directs development to RevilLib.
- [Albam](https://github.com/Brachi/albam): reusable MT Framework format definitions and Blender import/export reference; also credited by RE6 Model Editor. Check the precise resource variant before adopting a parser/exporter.
- [re6-recomp](https://github.com/MithrandirTheBrave/re6-recomp) credits PC mod import, but its inspected [PcLooseMod.java](https://github.com/MithrandirTheBrave/re6-recomp/blob/HEAD/android/java/io/github/iamwilmar/mhriseport/PcLooseMod.java) recognizes `natives/STM` to `natives/NSW` and explicitly references Rise 16.0.1. This inherited feature does not establish RE6 `nativePC` ARC conversion.

### Next experiments and acceptance gates

1. Use the existing ARC tooling to inventory entry deltas and references, rather than transplant complete PC archives. Finish classifying scenario files only after the character path works. Keep game assets and scratch tools in the dump's work directory.
2. Prove a Switch archive no-op round trip: preserve every decompressed entry, order, type, flags and all unrelated Switch resources; verify archive integrity, then verify menu and gameplay loading. The host also supports NXZR-wrapped files; distinguish the outer storage wrapper from the inner ARC/TEX formats before changing a deployed asset.
3. Prove one texture replacement using an original Switch material and model. Decode a known original Switch TEX with an existing reference, compare dimensions, channels, format and mip offsets, then implement only the missing `0xA1` write-back/layout path. PC normal/mask pixels may require conversion to BC5/BC4 and channel interpretation; copying PC BC3/BC1 payloads with the same format byte is insufficient. Gate on offline decode comparison and an in-game visual check.
4. Verify MOD 211 compatibility with the existing editor/core and target skeleton/material IDs before testing a replacement mesh. A same-version header alone is not the gate. Use a resource with unchanged material dependencies first.
5. Port `QiPaoBai` after the simpler path passes. It adds 30 entries to each sampled texture archive and changes material references and chain physics; resolve new textures, MRL 33-to-36 compatibility, skeleton/weights and CTC dependencies explicitly. Do not replace the target's material library or physics wholesale without validation.
6. Package only validated deltas through the runtime's existing mod mechanism after checking its overlay rules. Also maintain a standard Switch RomFS layout when targeting a real Switch. Test menu and campaign copies of Ada, head/hands, cutscenes, LOD changes and costumes; use the test APK, copied saves, both system and Turnip drivers, then force-stop it.

The attached Android device was `unauthorized` during this investigation, so no device run or mod-installation claim is made. The milestone is one verified texture and one verified mesh in game before attempting the entire costume or batch scenario replacement.

## Open

- Gameplay was exercised briefly with existing saves; full campaign progression, save round trips and the movie path remain unverified.
- No `vk_prewarm.bin` or `pso_manifest.tsv`: a first run compiles pipelines on the frame path (3 long frames in the first session).
- No `patches.py`.
- `sound_dlc` (DLC) was not mounted or played.
- No readiness row (`readiness.tsv`), so the game is not marked supported on Android.

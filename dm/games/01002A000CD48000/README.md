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

## PC mod portability (2026-12-01, partial validation)

The versioned [mod toolkit guide](mod_port/README.md) covers the unified CLI, local configuration schema, pinned dependency sources, executable builds and independent texture validation. The three original recipe commands remain available. Game assets and generated outputs stay in the external game work directory.

Toolkit verification on 2026-12-01: the unified entry point, vendored dependency subset and pinned reference encoder reproduced all 5 accepted Ada v4 and all 7 accepted white-dress v2 ARC files byte-for-byte. The repository C decoder matched 93 Ada mip levels and 819 dress mip levels across supported changed or newly included resources (the latter includes reused native textures, beyond the earlier 117 converted-mip check); 10 unsupported dress texture occurrences were listed separately. The retail comparison completed with 31 supported texture pairs. All 32 converter, toolkit and documentation tests passed. DirectXTex and the native verifier were also built from source. The source-built encoder produced small compression differences from the reference executable (maximum texture-channel mean absolute difference 0.00557/255 across these candidates); its outputs were not visually accepted. No new phone run or APK rebuild was needed for the byte-identical reference reproduction.

The runtime bring-up above does not establish general PC mod compatibility. The recovered Ada replacement now has a converted model and textures validated in the opening Ada campaign on Turnip R8, with the owner's visual acceptance. Other costumes and full campaign progression remain separate checks. Start with existing MT Framework tools and references; RE Engine / Monster Hunter Rise resource conversion is a different pipeline.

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

The device was initially unauthorized; after authorization, the previous test overlay and evidence were recovered. The following results supersede that initial device limitation.

### Ada conversion and retail control experiment

`scripts/port_re6_ada_mod.py` ports the measured `RE6NudeADABak` deltas: one body model in each of two character archives, and three textures in each of three texture archives. It retains original Switch skeleton data, material names, unrelated archive entries, target texture dimensions and mip storage. It imports the external RE6 Model Editor core at commit `7d8add95b7cd583be1c88280b91552b4302ecc25` for MOD parsing and vertex layout definitions, and uses Microsoft's DirectXTex `texconv` for BC encoding. No external source or game data is vendored.

- **Resolved black surface:** the recovered conversion had converted the MOD's offsets and material names but retained PC biased UNORM8 normal/tangent bytes. The Switch declarations use signed normalized bytes. Converting those fields made the replacement model shade visibly; it did not by itself establish correct material colour.
- **Resolved colour encoding:** the Switch base map stores `Cr, opacity, Cb, luma` in BC3 RGBA. Ordinary PC RGB cannot be written directly. The Switch fragment shader subtracts `0.482353` (123/255) from both chroma components, rather than the JPEG centre of 128/255. This was checked in original shader `09e4bd7268a1723e` (`ps_nativenxx64.bin#28055`, GameStage package) and found in 1,286 of a 1,600-fragment-shader sample. TEX's BC storage format alone does not describe these shader channel semantics.
- **Resolved encoder transform:** asking `texconv` for BC3 sRGB output gamma-encoded the packed chroma channels again: an early candidate's channel error was about 48/60 out of 255. Encode raw `BC3_UNORM`, retain the original TEX header, and use `-sepalpha` so luma in alpha cannot premultiply chroma during resizing/mip generation.
- **Normal/mask maps:** PC DXT5nm alpha/green become Switch BC5 red/green; original pairs identify green as the BC4 mask source. Original Switch MRLs stay in place.

At the owner's suggestion, `scripts/compare_re6_retail_port.py` sends original PC resources through those same conversion functions and compares the decoded results with original Switch resources. This distinguishes conversion errors from intentional MOD changes. In texture archive `_0`, 31 textures were compared and four unsupported formats were reported rather than guessed. With the correct chroma centre, the original face base map's raw RGBA mean absolute errors are approximately `1.26, 0, 0.99, 1.01` out of 255; the shirt's are `1.08, 0, 1.22, 0.54`; hand chroma errors are below 0.02. Before correcting the centre, face chroma errors were about 5.9/5.4. Compression and differing mip generation prevent a byte-equality expectation. The skeleton and material-name sections of the converted original body match the Switch template exactly; groups, geometry ordering, mesh metadata and indices are not byte-identical and are not claimed to be.

The fourth candidate's nine changed textures (93 mip levels) were also decoded with the repository's independent C `nvn_tex.c` / `nvn_deswizzle.c`: every offset and linear mip matched the Python writer. Unit coverage is `python -m unittest discover -s dm/tools/tests -p test_re6_mod_port.py`; nine tests cover ARC preservation/error cases, GOB addressing, and independent packed-colour inverse checks.

Example commands (Python requires NumPy and Pillow; the editor source and `texconv` are external inputs):

```sh
python scripts/compare_re6_retail_port.py --pc-original "$PC_ORIGINAL" --switch-romfs "$SWITCH_ROMFS" --model-editor "$EDITOR_SOURCE" --texconv "$TEXCONV" --out "$NEW_CONTROL_OUTPUT"
python scripts/port_re6_ada_mod.py --pc-mod "$PC_MOD" --switch-romfs "$SWITCH_ROMFS" --model-editor "$EDITOR_SOURCE" --with-textures --pc-original "$PC_ORIGINAL" --texconv "$TEXCONV" --out "$NEW_MOD_OUTPUT"
```

Both commands require a new output directory and write hashes and measurements to `report.json`. A conversion report's `device_verified: false` is intentional: offline conversion does not certify a device run. Device evidence is recorded separately. The output is a standard `romfs/nativeNXx64/arc/NX/` overlay, not a complete game or a claim of testing on physical Switch hardware. Sampled PC `sa/DX9/S*.arc` files each held an `rShaderPackage`, not scenario geometry; PC DX9 shader packages were not copied to the NVN game.

### Device validation scope

The owner authorized the separate debug application ID `dev.nxnative.android.re6modtest` because this computer's debug certificate cannot update the installed canonical test APK. The canonical and dedicated apps were retained; every candidate used a separate copied save. The recovered canonical environment file was restored. The accepted fourth candidate was checked in the Ada menu and controllable submarine opening with Turnip R8; the owner walked and examined it and accepted its appearance. Earlier candidates were rejected for black, purple or pink surfaces. The final run used the unchanged host and shader library. System-driver testing was explicitly skipped at the owner's request. Full campaign, cutscene/LOD/costume coverage and physical Switch deployment remain unverified.

The isolated debug APK was built successfully with `assembleDebug`, `-PnxGames=01002A000CD48000`, `-PnxGenericHost=true`, `-PnxPackEngine=fake`, and `-PnxApp=re6modtest`. This source revision's generic debug resource set needs an ignored build-local init script that adds `src/peanuts/res` to the **debug** resources for `ic_close`; adding it to main instead duplicates resources. This is a local build recipe, not a shared launcher fix or a release APK validation. Android lint was not run for this test APK.

### QiPaoBai native-costume port

`scripts/port_re6_qipao_mod.py` reuses the original Switch Omake00 dress as its material/skeleton reference. The PC replacement body has 48 bones and 96 meshes; its skeleton matches that reference, and its 1,244-byte CTC file is identical to the Switch dress's. Both replacement hands also match the native dress hand skeletons. This avoids inventing a PC MRL 33 to Switch MRL 36 translator: the output retains native Switch dress and hand materials, deformation/lookup textures and chain physics, then converts the PC model geometry and twelve ordinary 2D textures with the validated Ada pipeline. The native deformation and lookup resources are reused, not claimed to be converted from PC.

Seven archives carry the body/menu, both hands and three texture sets. Required dress textures are added with their exact native resource names; original head resources and unrelated compressed entries remain. The first device candidate rendered a floating head: the added names had been folded to lowercase, and the runtime tried and failed to find the material's `_BM`, `_NM`, `_MM` and `_MVTF` texture paths as loose files. A controlled second candidate changed only the added resource spelling, preserving the native case. The body and white dress then appeared; the missing dress-resource lines disappeared. Keep case-folded dictionary keys separate from the stored archive names.

The owner confirmed the second candidate displays normally in the Ada submarine opening on Turnip R8. Screenshots show the white dress, arms, hands and normal head. The sampled gameplay log reached about 7,200 frames, reported 60 fps in its latest pacing window, and contained no unexpected error group; pipeline compilation still caused initial long frames. The game was force-stopped after checking. Twelve focused unit tests passed, including preservation of unrelated streams when adding resources and a regression for native resource spelling. An independent C decoder verified all 117 converted mip levels and their target offsets. This is opening-scene visual validation, not full cloth-physics, campaign, damage-state, cutscene or LOD coverage. System-driver testing was skipped at the owner's request, and no physical Switch was tested.

```sh
python scripts/port_re6_qipao_mod.py --pc-mod "$QIPAO_PC_MOD" --switch-romfs "$SWITCH_ROMFS" --model-editor "$EDITOR_SOURCE" --texconv "$TEXCONV" --out "$NEW_QIPAO_OUTPUT"
```

### Runtime costume switching feasibility (2026-12-01, open)

The two validated overlays do not establish live switching. `hle_fs.c` copies `DM_ROMFS_OVERLAY` into the mount when the game mounts RomFS; changing an environment line later does not replace that mount's paths or the game's already loaded resources. File redirection and rebuilding a live player model are separate operations.

Existing Android infrastructure can observe guest functions: `probe.c` installs the trap handler and supports `DM_DEVTOOLS=1` with `DM_PROBE_LIVE`. This is an observation mechanism, not a verified RE6 costume-change API. The update main build `061d2a06cd700785e987c42ce2d72231` contains distinct `uPl06AdaA` and `uPl06AdaOmake00` registrations, with string-reference instructions at `main+0xb31b4` and `main+0xb3334`. Disassembly shows class-registration setup at those references; they are **not** identified reload functions and must not be called as such. The module exports only 19 defined dynamic symbols, none identifying the required model-change API.

Community source inspected: [RE6 SideLoader](https://github.com/Dimcirui/RE6-SideLoader), commit `96f5c76fd4575ee1e80d50a388b1dc0348264e16`, particularly `src/hooks.cpp` and `src/loose.cpp`. It hooks Windows file imports and the archive resource load path; it does not demonstrate a Switch player rebuild or immediate costume switch. PC executable addresses and Windows IAT hooks cannot be used as Switch ARM64 call targets. No existing ready-to-use Switch runtime costume hook was verified in this search.

The replacement body and white dress use 51 and 48 bones respectively, and have different material/texture and chain-physics sets. A complete switch must coordinate body, hands, model/material references, animation bindings and chain state on the game thread, with asynchronous resource completion and a safe lifetime for the old resources. Switching a GPU buffer or model pointer alone is not a supported implementation. Candidate variants also need distinct resource identities or explicit engine cache/lifetime handling, since both current overlays replace the same base paths.

The initial feasibility check proposed read-only tracing of Ada's creation, resource-load and release sequence before calling an engine model setter. The subsequent diagnostic implementation and device results below supersede that initial unimplemented status.

The requested interaction is a lower-screen touch during Ada campaign play, with an immediate change in the current scene and preserved player state. The existing companion Presentation and runtime supply the lower-screen UI. On this native host, `Settings::IsNceEnabled()` is always true and `pnrt_stubs.cpp` rejects generic Call/Sequence actions; a companion button cannot call an arbitrary guest function through that bridge. The implementation uses compiled companion JNI to enqueue a generation-tagged request, which the game-owned Ada update hook consumes on the guest game thread. Format-2 helpers were investigated but are not used by this implementation.

### Dedicated MOD release (2026-12-01, verified)

The signed, non-debuggable `dev.nxnative.android.re6` release (`1.0.2-mods.1`, version code `20261201`) built with `assembleRelease` and `lintRelease` and auto-launched successfully after integrating the shared trusted auto-launch fix. Both accepted overlays are installed beneath the portable game's `mods/`, with disabled manifests and a catalog declaring the original costume as default. All twelve deployed ARC hashes match their accepted conversion outputs. The owner entered Ada gameplay and confirmed the original costume. This verifies release deployment and the default costume; live switching remains open.

The previous dedicated test APK was uninstalled after backing up its APK, private data and full external test tree. Every external test-file hash was checked against the backup. Sixteen test-save directories were moved intact into the game's `backups/` directory and verified before removing the old test root. The formal save was retained. Build and library recipes are in [the toolkit guide](mod_port/README.md#package-a-game-local-library-and-release-apk). No system-driver test was performed, as requested by the owner.

### Ada lifecycle map (2026-12-01, static analysis only)

For main build `061d2a06cd700785e987c42ce2d72231`, apply the ELF dynamic table's `R_AARCH64_RELATIVE` addends before inspecting vtables: the raw NSO pointer slots are zero. Class registration writes the preceding class's DTI vtable before registering the next name; verify mappings by the returned resource paths to avoid an adjacent-class error.

| Item (main-relative offsets) | `uPl06AdaA` | `uPl06AdaOmake00` |
|---|---|---|
| DTI descriptor | `0x2920830` | `0x29208d8` |
| Allocation factory (unit size `0x5e00`) | `0xb4ba60` | `0xb4b4f0` |
| Unit vtable | `0x26a77c8` | `0x26a6328` |
| Resource-list getter (slot `+0x150`) | `0xb4bbf0` | `0xb4b680` |
| Resource list | `0x26a7cd8` | `0x26a6838` |
| Resource-count getter (slot `+0x158`) | `0xb4bc00` | `0xb4b690` |
| Resource count (not costume ID) | 28 | 29 |
| First model resource | `data/chara/pl/pl0600/model/pl0600` | `data/chara/pl/pl0600/model/pl0690` |

Ada's normal resource setup method (vtable slot `+0x30`) is `main+0xbcbd70`; it calls `main+0x4535a0` at `main+0xbcbe6c` with the unit in `x0`, resource list in `x1`, and count in `w2`. That loader iterates 16-byte resource entries and invokes unit virtual slots `+0x160` and `+0x180`. These are static lifecycle observations, not verified live-reload APIs. Reset, release, animation/hands/physics rebinding and game-thread dispatch remain unverified. Do not invoke a factory or loader on the live actor based on these offsets alone.

`DM_PROBE` observation trampolines borrow `x16` and cannot replay PC-relative first instructions. In particular the resource-list getters start with `adrp` and are unsuitable probe sites. Verify entry instructions and gate the build before preparing a bounded trace.

The first bounded device trace on Turnip R8 verified the original factory, setup, resource load and normal-exit destructor. The same object reached setup at 97.4602 seconds, loaded 28 resources at 97.4607 seconds, and reached `main+0xb4bad0` on return to the main menu at 295.8533 seconds; all four events were on guest thread `0x1001`. The decoded object vtable and resource-list pointers match the static map above. The formal save hash was unchanged; the debug run used its own copied save. The debug process was stopped after collecting the trace. These observations establish lifecycle identity and threading, not a live costume switch.

Static follow-up identifies the unit manager's states at object `+0x14`: low bits 1 become 2 before the virtual `+0x30` start call; state 4 unlinks the unit and calls its virtual `+0x08` destructor. Re-entering that full lifecycle would destroy the actor. Ada's resource installer is `main+0xb1cbc0`, falling through `main+0x49ffb0` and `main+0x44ecd0`. The latter installs a model through virtual `+0xb8` only when actor `+0x120` is empty. Ada's `+0xb8` target is `main+0x49bca0`, which resets its `+0x3618` helper and tail-calls `main+0x12de800(actor, model)`. That routine checks for identical resources, compares bone data, releases/reallocates model-dependent structures and delegates resource ownership to `main+0x1247700`. Calling the resource-list loader again would bypass model installation while `+0x120` remains populated. The model setter, related animation bindings and physics ownership still require runtime verification before any live call.

Additional community reference: [RE6CabbyCodes engine notes](https://github.com/SirCabby/RE6CabbyCodes/blob/1fd68649aebd1e0d6a1489d22d13fcbd566851e0/docs/engine.md) and `src/units.cpp` at that revision describe PC MT Framework unit start/destruction and game-thread dispatch. The independently inspected Switch unit-manager instructions corroborate the mechanism, with different field offsets and virtual slots. This source is architectural evidence, not a Switch costume-reload implementation or a source of portable executable addresses.

The opt-in game-owned `runtime_android.c` observer was built in the per-title Android host and installed in the isolated debug APK. With `DM_RE6_LIFECYCLE=observe`, the owner entered Ada gameplay and walked for about 20 seconds without a reported problem. Logs show original-model start and first update, both state 2 on guest thread `0x1001`, 51 bones and the same actor/model identity. A native synthetic-memory harness checks disabled/unknown modes, wrong builds, altered vtables, conflicting probes, page-permission rollback, preserved original call results and actor invalidation. The observer's destruction wrapper has offline coverage; its on-device normal-exit check remains pending. It does not implement live switching and is absent from the generic host used by the formal release.

The first experimental lower-screen model-switch candidate changed Ada's model in the current scene, but the owner reported incomplete clothing/texture changes. The screenshot shows replacement geometry retaining the red-shirt surface. A bounded live read verified that actor `+0x120` held the aliased `pl06a0` model while actor `+0x130` still held retail `rMaterial` at `data/chara/pl/pl0600/model/pl0600_0`. `main+0x124b390` explicitly resolves material names from `+0x130` when it is non-null, before considering the new model's own materials. This is a retained material override, not evidence of a Vulkan cache defect. `main+0x124d3c0(actor, material)` releases/retains that override and tail-calls the material-slot rebuild. The material DTI is `main+0x2a5c718`; the resource-list entry at `main+0x2a5e040` is `rCnsTinyChain`, not a material. The corrected implementation waits for both aliased model and material resources, sets the model and then invokes the engine material setter. Diagnostic acceptance is recorded below; formal-release integration remains separate.

The material-switch candidate initially rejected lower-screen clicks despite a logged active Ada. The material variant had been sampled only when `start()` returned, before the asynchronous material binding was available; a bounded gameplay read later found the expected retail `pl0600_0` override. The implementation now retries variant discovery on the actor's normal game-thread updates and keeps the UI disabled with an explicit material-wait status until the exact retail path is identified. Synthetic coverage exercises an absent start-time material followed by a later binding.

**Current diagnostic validation (2026-12-01):** the owner confirmed successful live switching after the material-binding correction. The Turnip R8 gameplay log records eight completed switches between Original and Ada replacement, four in each direction including cached-resource reuse. Each installed both model and material on guest thread `0x1001` and passed retained actor/transform checks. This establishes the opening-scene same-skeleton path; damage material transitions, cutscenes, LOD changes, multiple Ada instances and destruction after live switching remain unverified.

**Three-costume live switching and signed release update (2026-12-01, device-verified on Turnip R8):** disassembly of `main+0x12de800` (called by `main+0x49bca0`) shows a full bone/skinning reallocation path when the target bone count differs (51 ↔ 48), and `main+0xb1d1bc` installs Ada's chain physics (`actor + 0x4f18`, `cCnsTinyChain`) via `main+0x138e8f0(chain, rCnsTinyChain*)` (`DTI main+0x2a5e040`) followed by `chain->vtable[+0xf8](chain, actor)` (`main+0x13845e0`) plus a reset write at `chain + 0x3d0`.

- **Resolved 48-bone White dress skeletal misalignment:** the initial 3-costume implementation called `cCnsTinyChain::setResource` (`main+0x138e8f0`) after `setModel`, without detaching constraints before `uModel::setModel` freed `actor + 0x568` (`cJoint[]`), without calling `cCnsTinyChain::setModel` (`main+0x13845e0`) to re-attach chain nodes and rebuild `chain + 0x374`/`0x378` bone indices via `actor + 0x570`, and without restoring `actor + 0x3618` LookAt constraints (`main+0x1033600`) or other `cConstraint`s attached to `cJoint + 0x08`. Because bone indices after index 4 are completely reordered between the 51-bone `pl0600` skeleton and the 48-bone `pl06b0` skeleton (e.g. indices `8..12` and `31..37` shift from scarf/tie/breast to right arm and left leg), stale bone indices and orphaned constraints misaligned the skeleton. An intermediate candidate with a 64-constraint buffer fixed the upper body while truncating the remaining 10 leg constraints on bones `38..50`; raising the buffer to 512 (74 constraints observed live) resolved the leg animation as well. `runtime_android.c` now detaches all `cConstraint`s and unbinds `cCnsTinyChain` before `setModel`, rebinds `cCnsTinyChain` (`setResource` -> `vtable[+0xf8](chain, actor)` -> `chain+0x3d0 = 1`), restores `actor + 0x3618` LookAt constraints and generic `cConstraint`s after `setModel`, marks `actor + 0x126d = 1` for joint-order recomputation, and applies pending switches before `frame_original` so `updateMotion`/`updateJoint` immediately evaluate the new skeleton on the same frame.

`runtime_android.c` and `AdaCostumes.java` support all three costumes (`1` Original 51-bone `pl0600`, `2` Ada replacement 51-bone `pl06a0`, `3` White dress / Qipao 48-bone `pl06b0`), coordinating model, material override, chain physics and constraints on the guest game thread with build/vtable/entry-word and post-set checks. `scripts/build_re6_release.py` builds the signed, non-debuggable dedicated release (`dev.nxnative.android.re6`) with `-PnxGenericHost=false` so the dedicated host and companion UI are included out of the box (with `DM_RE6_LIFECYCLE=off` to disable). Focused native-harness, runtime-asset, mod-library, environment and documentation tests (17 tests, including end-to-end 51→48 constraint/chain rebinding) passed. On-device testing on AYN Thor with Turnip R8 (`1.0.2-mods.4`) verified five live switches across all three costumes (`1 → 2 → 3 → 1 → 2 → 3`, 51 ↔ 48 bones, `rebound_cns=74` on each switch) with normal full-body and leg animation confirmed by the owner; the app was force-stopped afterwards.

### Startup black interval: file check (2026-12-01, open)

The owner reported an initially black picture with sound, followed by the title picture. A startup run with no automated button input eventually displayed the complete logo and `PRESS ANY BUTTON`; the screenshot was too late to capture the reported black interval. The root cause remains unverified.

A full path inventory compared 60,646 local extracted RomFS files with 38,719 device files. All 21,927 absent paths belong to French, German, Italian, Polish, Portuguese, Russian or Spanish resources (language directory or filename suffix); no movie file is absent. All 39 distinct successful startup `app:/` open paths exist in the device inventory. The startup log's only missing paths are `resource/startup.xfw` and `nativeNXx64/sa/NX_64/Init.arc` (the latter requested twice); both are also absent from the local extraction, so this does not establish a transfer omission or whether those probes are required. The device's `re6logo.mp4`, `re6title.mp4` and `Title.arc` match the local extraction by SHA-256. The first logo decoder returned 502 frames in this run; this proves decoded outputs, not correct on-screen presentation during the black interval. There is no evidence from these checks of a missing current-language startup resource causing the symptom. The owner's requested scope was a file check only; no rendering fix or automatic input was added.

## Open

- Gameplay was exercised briefly with existing saves; full campaign progression, save round trips and the movie path remain unverified.
- No `vk_prewarm.bin` or `pso_manifest.tsv`: a first run compiles pipelines on the frame path (3 long frames in the first session).
- No `patches.py`.
- `sound_dlc` (DLC) was not mounted or played.
- No readiness row (`readiness.tsv`), so the game is not marked supported on Android.

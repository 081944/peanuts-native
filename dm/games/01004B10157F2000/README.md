# Persona 5 Royal, Asian release (`01004B10157F2000`)

Update 1.0.2 (`v65536`), SDK 13.3.2, Atlus GFD / Needle on NVN with CRI middleware.
Modules: `main`, `subsdk0` (NintendoSDK_movie), `sdk`.

**Current:** the dedicated Android debug APK builds and boots with the full Vulkan shader library
on Turnip. Simplified Chinese startup screens and the original save's load list render.
Both operation modes use patched 1280x720 internal rendering, with dock mode still the default.
The 60 FPS presentation policy and build-gated fade timing plan are enabled; sustained gameplay
performance remains under user testing. Extraction confirms the same three module build IDs as
the [western release](../01005CA01580E000/README.md), while this Asian release uses
`CPK/ALL_ASIA.CPK` and has its own profile and shader tables.

## Baseline

- The memory layout and `mem_used 0x4c00000` follow the identical executable builds in the western profile.
- `render_cond on` honors conditional rendering used by the pause menu. The earlier Android reference
  project reports conditional clears otherwise erasing its background; validate this in the current renderer.
- Build the dedicated APK with `python scripts/build_game_apk.py --game 01004B10157F2000`.
  It uses the shared per-game framework and the existing game folder. The pack is prepared on the PC;
  the simulated on-device preparation engine does not prepare game files.
- Phone verification uses the dedicated `dev.nxnative.android.p5r` debug package and a separate test save, following
  [Android testing](../../../android/TESTING.md). Existing saves must not be overwritten.
- The dedicated APK seeds Simplified Chinese once (`language: zh-Hans` in its auto-launch asset),
  preserving existing and later language choices. Startup prompts and the load list were verified
  in Simplified Chinese; later dialogue remains under user testing.
- Test pristine game resources first. A pre-existing `PATCH1.CPK` may already contain mods;
  compare it with the freshly extracted update before treating a run as vanilla.

## Shaders and initial verification

On 2026-12-01 a fresh full scan of the Asian 1.0.2 extraction found 30,646 unique shaders:
29,526 pixel, 1,114 vertex and 6 compute. `main` holds 228; nine GSC entries in `ALL_ASIA.CPK`
hold 30,418. All four generated tables match an independent indexed extraction byte for byte.
The western map was used only as the temporary index, with its archive path changed to the Asian
archive; the committed tables were generated from the Asian bytes. All 30,646 keys translated,
producing 30,658 SPIR-V modules including 12 uint variants; all passed Vulkan 1.3 `spirv-val`.
The full Android library is 120,146,812 bytes, using chain `f36b2a1bcf19`, Vulkan chain
`c1eff1d2d8c1`, profile input digest `1463c4d137d2` and ABI `288a138fa7d1`.

The dedicated debug APK builds and installs. Full-library Turnip R8 runs rendered startup screens,
the title scene and the load list with a pristine `PATCH1.CPK` overlay. The user's first run also
reached heavier 3D rendering, with windows around 40 FPS and 23.5 ms GPU time. This is not a full
playthrough or a sustained 60 FPS result. Test runs were force-stopped afterwards.

### Save selection (resolved)

An isolated test-save selection persisted in portable settings after the first diagnostic run,
so that process could not see the existing save. A fresh copy of the original save was then
selected for verification: the load list recognized populated slots, including slot 12 at
April 19 after school, level 6, play time 7:28. The original contains 12 `DATAxx/DATA.DAT`
files and `SYSTEM/SYSTEM.DAT`; all 13 original file hashes were unchanged after verification.
The test process was stopped and the launcher selection restored to the game's default `save/`
directory without starting another game. The dedicated APK's auto-launch asset also selects
that original directory. Loading into gameplay and saving remain under user testing.

### 60 FPS (enabled; performance validation open)

The earlier NX2Android reference forces `nvnWindowSetPresentInterval` to 1 at `main+0x1049144`
for build `d4b150b29a931cd381e2a30318fc299f`. The original Asian instruction was verified as
`ldr w1, [x20, #0x30]`. Its two other patches increase handheld resolution from 960x540 to
1280x720; those are not needed for the frame-rate change.

This profile uses the host's `present_interval display` to ignore the game's interval-2 request,
with `fps_target 60` and `fps_limit 60`. It also reuses the reviewed FPSLocker fade timing plan
for the identical main build: the four original words at `0xebdf5c..0xebdf68` were checked against
the extracted Asian image, and its state address is within the module's BSS. The loader validates
the build and expected words before applying the 19-word plan. See
[reviewed code plans](../../../docs/reference/frame-rate.md#reviewed-fpslocker-warehouse-memory-writes-on-android)
for the shared mechanism.

The rebuilt APK's phone log reports `reviewed FPS code plan: 19 words; selected`, a 60 FPS limit,
and `present tick 60 Hz, interval mode display`. Startup samples reach 60.0-60.1 FPS.
GPU-heavy scenes can still fall below 60; the unlock does not establish stable performance
throughout the game.

### 720p internal rendering

At the user's request, `patches.py` sets both handheld and dock internal rendering to
1280x720, preserving the default dock operation mode. The exact main build and original
instruction bytes gate all four cuts. In the configuration
constructor at `0x10a4c40`, `0x10a4c80` supplies the 960 width and `0x10a4c90` supplies the 540
height. The patched instructions supply 1280 and 720 respectively. The earlier NX2Android
reference writes zero to the width field instead; this port uses an explicit 1280 width.
This deliberately changes the game's own resolution policy, not the renderer.
The dock constants at `0x10a4cfc` and `0x10a4d00` change from 1440x810 to 1280x720.
Output targets remain 1280x720 handheld and 1920x1080 docked. Sustained performance at 720p
needs user testing.

On 2026-12-01 all four rewritten instructions were checked against both the original NSO and
the final Android pack, including explicit 1280 width immediates. The APK rebuild and installation
succeeded. A short Turnip R8 boot reached the frame loop with 60.0-60.1 FPS startup samples;
this does not validate later 720p gameplay performance. The test used a save copy, was stopped,
and the original save selection was restored; all 13 original save hashes remained unchanged.
The focused patch registry/rewrite-key tests (9) and profile/docs tests (33) passed in separate
test processes. Their combined invocation fails Git-dependent documentation fixtures on this
Windows environment; it is not claimed to pass.

### GPU cost investigation (open)

On 2026-12-01 the animated title scene ran below 60 FPS on Turnip R8 while the device exposed
a 401 MHz maximum GPU frequency (680 MHz appears in its available frequency list). The present
interval remained 1 and the cap 60. Slow windows had 23-28 ms GPU busy time and about 8-10 ms
replay recording, without pipeline compilation stalls. This identifies a GPU bottleneck but
does not establish which device policy imposed the frequency limit.

GPU timestamps on a representative title frame with counted occlusion queries gave 27.80 ms:
23.89 ms in render passes, 2.59 ms in compute and 1.25 ms in clears/copies. An independent run
using a save copy and `DM_VK_OCCLUSION=0` still measured about 24 ms. Frame 25824 measured 23.90 ms:

| Work identified by attachments | GPU time | Draws |
|---|---:|---:|
| 1280x720, B10G11R11 + A2B10G10R10 + depth/stencil | 5.79 ms | 1,094 |
| 1280x720, A2B10G10R10 + depth/stencil | 5.85 ms | 1,191 |
| 1920x1080 RGBA8 output passes | 3.58 ms | 63 |
| 1024x1024 depth-only passes | 1.70 ms | 903 |
| 1280x720 A2B10G10R10 without depth | 1.28 ms | 58 |
| Compute, mostly key `6601414b49fb0a19` | 2.67 ms | 448 dispatches of that key |

These attachment groups describe the measured work, not verified game-level pass names.
The compute shader's application role remains unconfirmed. Other passes, transfers and timestamp
gaps account for the remainder. Grouping used `DM_VK_GPUPROF_SPLIT=100000`, above the frame's draw
count, to obtain pass-shape totals without adding per-draw splits. Disabling the 150-draw in-pass
chunking reduced pass/submission counts but did not demonstrate a material GPU-time improvement.
The scene is animated and its work changes over time; the query-on/off runs are not an identical
captured-frame comparison and their difference is not an isolated query cost.

The NX2Android reference enables asynchronous replay, disables its adaptive FPS governor and
enables descriptor set splitting. Its saved settings use dock mode with SR off; its Vulkan
backend writes a fixed samples-passed value rather than running real occlusion queries. Its
older performance note also mentions GPU turbo and prime-core affinity, but those switches
are absent from the later on-device env file. Different renderer implementations and scene
workloads prevent attributing the regression to one missing setting. The current host already
uses asynchronous replay; copying old switch names does not establish equivalent behavior.

Temporary query/profiling overrides were removed after testing and the original save selection
restored.

On 2026-12-03, live controlled A/B profiling in Shujin Academy 2F hallway on Turnip R8 (Adreno 740 @ 401 MHz) isolated two major GPU bottlenecks:
- **Occlusion queries (`DM_VK_OCCLUSION=0`):** P5R issues ~485 `SAMPLES_PASSED` resets/reports (~523 `vkCmdBeginQuery`/`vkCmdEndQuery`) per frame inside its 1280×720 G-buffer pass (`#18`, 477 draws). On Turnip, each `vkCmdEndQuery` stalls per tile (`ZPASS_DONE` + `CP_WAIT_REG_MEM`) even without `VK_QUERY_CONTROL_PRECISE_BIT` (`DM_VK_OQ_PRECISE=0` remained at 20.9 ms). Disabling Vulkan occlusion queries (`DM_VK_OCCLUSION=0`, matching the reference port) dropped `#18` from 9.73 ms to 4.11 ms (-5.62 ms).
- **Mid-pass chunking (`DM_VK_CHUNK_PASS=0`):** Without active occlusion queries, mid-pass splitting (`150`) added 8 extra GMEM store+loads (+1.87 ms: 18.60 → 16.73 ms, raising 1080p-output hallway FPS from 41.8 to 54.5 fps at 401 MHz).
- **Native 720p output (`op_mode handheld`):** Switching `game.tsv` to `op_mode handheld` keeps 1280×720 internal 3D rendering (from `patches.py`) while dropping the five 1920×1080 dock output/UI passes to 1280×720.

`runtime_android.c` now defaults `DM_VK_OCCLUSION=0` and `DM_VK_CHUNK_PASS=0` (overridable via env/`ctl.txt`), and `game.tsv` sets `op_mode handheld`. User-verified on the release-signed APK at 60.0 fps (GPU busy 15.1–15.2 ms even in 3,400-draw scenes).

Focused profile, documentation, packer, game-list, language and frontend checks ran 51 tests:
passed, one skipped for a missing JVM test dependency. The complete Python suite was also attempted
on Windows before correcting the environment/profile loader: 1,650 tests, 105 failures, 211 errors,
64 skips. Its errors include Windows paths split at a drive colon, javac encoding and POSIX-only
fixtures (`os.pread`, symlink privileges). The external-profile separator was fixed in shared tooling;
the focused checks pass with the JDK's encoding configured. The full suite is not claimed green.
Host/graphics `make` tests have not run on this Windows host.
The later FPS/profile/docs check ran 35 tests: 33 passed and the two C fixture tests could not
start because `cc` is unavailable. The Android host and APK rebuild succeeded, and the plan's
selection and presentation mode were verified on the phone.

## MOD integration

The user's earlier NX2Android reference supplies two components, now integrated:

- CPK resource handling: answer hints under `SC/`, character models under `BASE/`, and retention of
  the vanilla opening movie in `PATCH1.CPK`.
- A native costume extension hooks `ParseItemTbl` at `main+0x89ff30`, expands the 286-entry outfit
  table to 406 entries, maps model slots starting at 177, and replaces item name/count dispatch.
  Virtual counts expose only the 37 mapped outfits; setters ignore expanded indices to preserve
  the original save inventory bounds. Original and DLC item dispatch remains unchanged.

Every fixed address requires the exact registered main build and expected original instructions.
An absent or different build rejects hooks. `runtime_android.c` runs after relocation and before
guest startup; the dedicated APK selects the compiled game host (`generic_host: false`).
It checks both entry prologues and all four relocated dispatch targets before writing any hook.

Static inspection of the freshly extracted main confirms that `ParseItemTbl` starts with the
position-independent words `a9bd7bfd f9000bf5 910003fd a9024ff4`. The item dispatch slots are zero
in the on-disk image and require relocation before validating their targets. The reference also
patches a generic BMD bounds branch and skips the network prompt; neither change is imported.

The message-renderer hook at `main+0xee41e0` remaps expanded outfit descriptions to their cloned
template at indices 96..105, only for the dress-help bank. The game registers `datDressHelp.bmd`
as help slot 11 at `0x98515c..0x985164`; its runtime bank ID is at `0x1ded134 + 11*4`.
Other message banks keep their original bounds behavior. `costumes.inc` supplies the same model
mapping to native hooks and the resource builder.

```sh
python scripts/build_p5r_mod.py --source-cpk <original-mod>/PATCH1.CPK \
  --vanilla-cpk <dump>/updates/65536/RomFS/CPK/PATCH1.CPK --out <work>/mods/p5r-expanded
```

The builder verifies every output member: 37 remapped models in slots 177..186, four unchanged
NPC/overworld models, 353 `SC/` answer hints, and original `PATCH1/MOVIE/MOV000.USM` (395 members).
It refuses unreviewed paths and existing output folders. `TocSize` includes the 16-byte TOC
chunk header: omitting it caused CRI `GET_TOC` heap errors and a startup crash even though the
development reader could round-trip the archive. A regression assertion covers this field.

Install the generated folder at `<game>/mods/p5r-expanded/`. Its `mod.json` enables a file MOD at
order 0; the existing manager supplies its `romfs/` in `DM_ROMFS_OVERLAY`. The `.p5r-costumes-v1`
marker records the executable build and archive SHA-256. The native hook checks the selected
highest-priority replacement archive against this marker before activation.
Restart the game after changing MOD selection. `DM_P5R_COSTUMES=0` explicitly disables hooks.

If the raw update archive already contains older mods, preserve it and enable a separate
`p5r-original` file MOD at order 1000 with the pristine update at `romfs/CPK/PATCH1.CPK`.
It provides original resources when the expanded MOD is disabled. Remove diagnostic overlay
overrides so the MOD manager controls precedence. Equipped outfit IDs can persist in saves:
equip original outfits before disabling this MOD.

On 2026-12-01 a copied-save run on Turnip R8 confirmed hook installation and expansion from
286 to 406 entries. Slot 12 loaded into the palace safe room. The equipment list retained
original/DLC entries and displayed Joker's `MOD 1 (155)` and `MOD 2 (175)` at count one.
Equipping MOD 2 loaded its new model and returned to gameplay without a crash; the user confirmed
success. The process was stopped and original save selection restored. All 37 models, answer-hint
scenes, saving/reloading an expanded equipped ID and the disabled-MOD fallback remain unchecked.

The initial dedicated application release is 1.0.0. Build its signed APK with
`python scripts/build_game_apk.py --game 01004B10157F2000 --release`, using the project-local
[release signing configuration](../../../android/SIGNING.md). It uses the same portable game,
pack and original save directories as the development APK. The release certificate differs
from Android's debug certificate, so it cannot replace an installed debug APK directly.
Release artifacts were checked for their signature, disabled debugging, application version,
ZIP layout and platform API references; gameplay verification used the debug package above.

## Offline startup

At the user's request, the exact main build's instruction at `0xcb446c` changes from
`mov w8, #1` (`28008052`) to `b 0xcb4954` (`3a010014`). This follows the NX2Android reference's
network sequence skip: the target sets `x0` to -1 and branches to the original epilogue at
`0xcb5110`. It deliberately bypasses the game's startup confirmation, independently of costume
MOD selection. The rewriter checks the build and original bytes. The final rewritten main was
checked for the branch, and the independent test APK reached the opening movie without answering
a network question.

## Secondary display map

The dedicated APK selects `dev.p5r.P5RCompanion` through its packaged launch asset. It uses the
shared [compiled companion page](../../../docs/reference/packing.md#compiled-companion-pages-in-dedicated-apks)
path, retaining the normal secondary-display placement, Off setting and controller focus policy.
The map view polls at 20 Hz while visible and supports a player direction marker, a short trail,
dragging, pinch/button zoom, follow/reset and cycling map layers.

`companion_android.c`, included by this game's `runtime_android.c`, follows the NX2Android
reference's field task, resource handle and model-node traversal. It requires the registered
main build before publishing its base. Every guest copy uses `plat_mem_read`; traversal has a
total budget, position/quaternion values are checked, and task/tag/manager roots are checked
again before returning a valid snapshot. Calendar is at `0x22162c8`, field task/tag at
`0x22c5468`/`0x22c5460`, and model buckets at `0x22cbb20`. No game memory is written by the map reader.

Prepare resources outside the repository:

```sh
python scripts/build_p5r_maps.py --cpk <dump>/updates/65536/RomFS/CPK/ALL_ASIA.CPK \
  --out <work>/companion/p5r-map
```

Copy that folder to `<game>/peanuts/p5r-map/`, with `index.json` directly inside it. The Asian
archive stores `ROADMAP.TBL` under `SC/FIELD/PANEL/ROADMAP/`, while its shared DDS images are under
`BASE/FIELD/PANEL/ROADMAP/`. The builder uses the existing CPK/CRILAYLA reader and Pillow's DDS
decoder, prepares PNGs and preserves field offsets, texture group indices and scale/1.5 world
conversion. The actual extraction produced 267 images for 210 fields (10,272,502 bytes including
the index). Resources are external to the APK and must remain with the game.

On 2026-12-01 an independent debug APK on Turnip R8 used a save copy. Logs confirmed the exact-build
reader and companion Presentation on Screen-2, and the lower display rendered its map interface.
Development was then paused at the user's request; the user subsequently reported that a short
manual test worked normally. Detailed scene transitions, coordinate/heading accuracy in other
areas, multiple floors, display removal/reconnection and activity recreation remain open.
The signed 1.0.0 APK has not yet been updated with this feature.

## Upstream dual-screen companion (2026-12-03)

The custom Java/JNI `P5RCompanion` (`P5RCompanion.java`, `companion_android.c`, `map_assets.py`, `scripts/build_p5r_maps.py`) has been retired in favour of the upstream `eden-duo-companions` `persona5royal-1.1.0` package bundled under `android/games/01004B10157F2000/assets/companions/p5r` (configured via `"companion": "companions/p5r"` in `peanuts-auto.json`).

- Asian P5R v1.0.2 (`01004B10157F2000`) shares the exact 20-byte `main` build ID (`D4B150B29A931CD381E2A30318FC299F2B0EE36D`) with the Western release (`01005CA01580E000`).
- Adaptation applied to the bundled `persona5royal-1.1.0` package:
  - Remapped `title_id` to `01004B10157F2000` in `dualscreen/manifest.json`, `package.json`, and the `android-arm64-v8a` module (`01004B10157F2000.so`: `EdenDsmodModuleApi::title_id` at `0x1245b0` plus the two `MOVZ/MOVK` checks at `0x5d1c4` and `0x96680`).
  - Remapped `ALL_USEU` → `ALL_ASIA` (3 occurrences) and the 11 `EN/` CPK table/asset paths → `SC/` in `01004B10157F2000.so`, with updated SHA-256 in the manifests.
  - Added `GameEnv.ensureBuildId` to `AutoLaunch.java` (on `peanuts-per-game`) so dedicated APKs pass the full 64-character `PN_BUILD_ID` (requires `updates/131072/exefs` beside the game folder).
- **Verification (2026-12-03):** Release-signed `p5r-release.apk` installed on an AYN Thor (Adreno 740, Turnip). `AutoLaunch` extracted `companions/p5r`, the companion runtime loaded `01004B10157F2000.so` (33 pages, 263 map areas, 154 icon cells, 2,354 output families, live scene polling active, `ALL_ASIA.CPK` 74,113 files + `PATCH1.CPK` 395 files opened, 2,600 art recipes, 504 prewarmed sprites, `SC/FONT/FONT0.FNT` 160 glyphs), and displayed on `display 4 "Screen-2"`. Existing saves (`SYSTEM.DAT`, `DATA01/DATA.DAT`) retained their SHA-256 hashes, and the app was force-stopped afterwards.
- **Open:** `SC/BATTLE/TABLE/NAME.TBL` uses Asian character encoding that the Western `.so`'s Latin/ASCII table decoder cannot decode (`NAME.TBL arcana 1 undecodable`), so text names sourced from `NAME.TBL` stay empty while live state, maps, and art work.

## Found on this game

- A dedicated signed APK initially opened setup instead of the game because the external-command
  gate removed its asset defaults; see the resolved
  [dedicated release auto-launch](../../../docs/reference/packing.md#a-dedicated-release-opens-setup-instead-of-its-game) mechanism.
- The shared executable builds use the existing
  [Needle extraction](../../../docs/reference/shaders.md#needle-shader-containers-in-main-and-gfd-archives)
  and [linear render-target storage fix](../../../docs/reference/nvn-objects.md#linear-render-target-storage-without-the-linear-flag).

## Open

- Validate later Chinese dialogue, gameplay, audio, input and actual load/save on Turnip.
- Measure 60 FPS timing and performance in gameplay, including fades and scene transitions.
- Validate remaining costume models, answer-hint scenes and MOD disable/reload cases.
- Extend secondary-map validation to transitions, other areas, multiple floors and display lifecycle changes.
- Validate 720p rendering and its performance on Turnip; Fill remains outside the baseline.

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
restored. No query bypass, lower resolution, device performance-mode change or GPU-clock change
was retained. Next: compare an identical captured frame, inspect the expensive geometry shaders
and output passes, and retain counted query semantics in a final optimization.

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

## MOD integration after baseline gameplay

The user's earlier NX2Android reference has two separate components:

- CPK resource handling: answer hints under `SC/`, character models under `BASE/`, and retention of
  the vanilla opening movie in `PATCH1.CPK`. Archive precedence and original resources need verification.
- A native costume extension hooks `ParseItemTbl` at `main+0x89ff30`, expands the 286-entry outfit
  table to 406 entries, maps model slots starting at 177, and replaces item name/count dispatch.
  Review the complete reader/writer and inventory bounds before porting. Original and DLC outfits and
  the user's save must retain their meaning. Do not import unrelated startup/network skips.

Every fixed address requires the exact registered main build and expected original instructions.
An absent or different build must reject hooks. The reference's permissive empty-build check is
not suitable for this port. No costume hook is enabled during baseline bring-up.

Static inspection of the freshly extracted main confirms that `ParseItemTbl` starts with the
position-independent words `a9bd7bfd f9000bf5 910003fd a9024ff4`. The item dispatch slots are zero
in the on-disk image and require relocation before validating their targets. The reference also
patches a generic BMD bounds branch and skips the network prompt; those changes need separate
justification and must not be copied as part of the costume hook by default.

## Secondary display after MOD validation

The reference reads field ID, player position/yaw and calendar state from guest memory. It indexes
`BASE/FIELD/PANEL/ROADMAP` in `ALL_ASIA.CPK`, parses `ROADMAP.TBL`, decompresses CRILAYLA and decodes
DXT1/DXT5 images for an Android `Presentation` map with a live player marker.

Port this through the repository's companion framework after reviewing its memory snapshots and
resource APIs. Validate scene transitions, invalid pointers, map coordinates, display removal,
activity recreation and stopping the game. MOD controls and map display must follow actual game
state, with exact build gating and no writes from the map reader.

## Found on this game

- The shared executable builds use the existing
  [Needle extraction](../../../docs/reference/shaders.md#needle-shader-containers-in-main-and-gfd-archives)
  and [linear render-target storage fix](../../../docs/reference/nvn-objects.md#linear-render-target-storage-without-the-linear-flag).

## Open

- Validate later Chinese dialogue, gameplay, audio, input and actual load/save on Turnip.
- Measure 60 FPS timing and performance in gameplay, including fades and scene transitions.
- Integrate and validate the costume hooks and CPK mods, then the secondary-screen companion.
- Validate 720p rendering and its performance on Turnip; Fill remains outside the baseline.

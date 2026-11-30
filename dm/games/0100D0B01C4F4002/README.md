# METAL GEAR SOLID 4 (`0100D0B01C4F4002`)

Guns of the Patriots - Master Collection Version, update v393216 (1.4.4), program index 2. The existing profile names `main` build `3e7443aca182388f98e13069311fb51f` and `sdk` build `f118ae1c2e7728471aaf1a0d58484968`.

## Android configuration

The dedicated APK is `dev.nxnative.android.mgs4`, labelled `METAL GEAR SOLID 4`. Its existing build description and automatic-launch asset are under `android/games/0100D0B01C4F4002/`. It uses the shared host, bundled Turnip, default NXZR decoding, adaptive GPU control and [portable game data](../../../android/README.md#game-data-layout-for-every-apk). Its icon follows the shared rounded-square generator.

The existing prebuilt pack's module IDs match this profile. Its Vulkan library has 998 shaders and the current chain `c1eff1d2d8c1`; its profile-input digest is `cc1e417592f8`. These checks establish compatibility, not complete shader coverage or a playable game. Memory and NVN values in the profile remain unmeasured.

## Startup diagnosis

The older APK's 2026-11-30 abort is an allocation failure while reading `common/additions/ReplacementMapIndex.dat`, not evidence that the profile needs more memory. The matching `main` reads the header at `+0x37751c`; when its first word is not `0xff`, it seeks back to zero (`+0x377548`, seek implementation `+0x343b60`) and reads an entry count. It reserves hash buckets at `+0x377648` through `+0x37aba0`, which calls `operator new` at `+0x37abc4`. The SDK's `operator new` (`+0x5dc3c0`) throws `std::bad_alloc` on this exact backtrace (`+0x5dc428`).

The stored file is NXZR: 7,504 bytes, decoded size 231,304 bytes. Decoding its block produces header words `0xff, 2, 68`. Exposing its stored bytes instead makes the count `0x525a584e` (1,381,652,558), leading to 2,147,483,648 eight-byte buckets (16 GiB). The shared default-on decoder addresses this cause; see [NXZR files exposed as compressed bytes](../../../docs/reference/packing.md#nxzr-files-exposed-as-compressed-bytes). No allocation clamp, abort bypass or memory-profile change is warranted.

The reference port also has account, shared-storage xattr and shader-extraction changes. They have not been tied to this failure and have not been copied into this profile or host.

## Android verification

On 2026-11-30, the canonical test app reached the Chinese autosave notice and then the rendered title screen on an Adreno 740 with bundled Turnip 26.0.0 R8. The log confirms NXZR decoding, 998 shaders loaded, and approximately 30 fps at both screens. No C++ allocation abort recurred. The host and launcher native libraries and bundled driver are byte-identical to the dedicated APK's. The test app was force-stopped afterwards; all ten existing save files retained their SHA-256 hashes. The system driver was not tested, following the user's Turnip-only requirement.

Two relevant diagnostics remain: the host lacks `nvnQueueBuilderGetMemorySize`, and buffer-to-texture copies of packed depth-stencil format `0x35` are not implemented. Neither prevented this title-screen run; their consequences during gameplay are unverified. No reference-port stubs were added to suppress these lines.

## 60 fps test

The 30 fps title-screen run requested NVN present interval 2 on a 60 Hz display. The profile now selects `present_interval display`, using the existing host path that presents once per display tick, and `fps_limit_present 1`, exposing the launcher's presentation-only frame limit with a default of 60 fps. Choosing Game owned restores the game's original interval. This is an intentional experimental timing change requested for testing, not a new engine timing patch. No fixed-address write, shader change or frame generation is involved. Gameplay speed, animation and movie/audio synchronization at 60 fps remain unverified.

The reference Android port uses the same `DM_PRESENT_INTERVAL=display` path with `DM_FPS_TARGET=60`. On 2026-12-01, the canonical test APK on an Adreno 740 with bundled Turnip R8 reached the autosave notice and rendered opening animation. The log reports interval 1 throughout, 59.9-60.1 game frames per second in steady samples, and 16.67 ms median frame times. Five-second windows around loading and scene transitions dipped to 50-58 fps. Frame generation was disabled. The agent force-stopped the test after recording the result; this was not a crash. All ten save files retained their hashes across the measured run. Interactive gameplay and audio/movie synchronization still need verification.

## Found on this game

- [NXZR files exposed as compressed bytes](../../../docs/reference/packing.md#nxzr-files-exposed-as-compressed-bytes): the replacement-map header becomes an enormous allocation request before the first frame.

## Open

- The updated dedicated APK built successfully. An initial update was refused because the old APK used a different signing certificate. After the user explicitly authorized removing that old app, the dedicated APK was installed successfully with shared-storage access granted. All ten existing game-local save files retained their SHA-256 hashes. The dedicated app was not launched as an agent test.
- Gameplay beyond the title screen, full shader coverage, rendering correctness and save round trips remain unverified.

# Paper Mario: The Origami King (`0100A3900C3E2000`)
<!-- games table row: sdk=8.3.1 | engine=Intelligent Systems' engine on NintendoWare -->

Update 1.0.1 (v65536), SDK 8.3.1. Intelligent Systems' engine on NintendoWare (G3d, Vfx, Atk) on NVN, as [Paper Mario: The Thousand-Year Door](../0100ECD018EBE000/README.md) later. Modules `main`, `subsdk0` (the SDK's movie library) and `sdk`. No game code is cut and no host rule is added. On the Mac (Apple M6): the title, a new game, the opening drive into Toad Town and up to Peach's castle, with Mario under control and walking there, at 30 fps (as on the Switch) with sound and no red line beyond the known unbound-slot one. A short check only; the battles (the ring puzzle), the first world, saves and the iPhone are not tested. On the phone the same route runs with the profile presenting on the display tick: 60 fps at the title and in the menus, 48–52 in the castle courtyard, where the GPU needs about 19 ms a frame ([Tested on Android](#tested-on-android)).

## What it needs

| Setting | Where | Why |
|---|---|---|
| Node area 1 GB → 62 MB, regions of 4 MB and more aligned to 2 MB (SDK 20's) | `packer/sdk_patches.py` SDK-wide rules, `sdk` build `86a2afd8…` (`sdk+0xc96f0` / `+0xc9790`, `+0xc98f4` / `+0xc98fc` / `+0xc9900`) | the SDK-wide rules' cuts (implementation 1 of each), which the provisional profile was booted with (before 2026-10-29 also a row of this build, as the rules skipped builds a profile names). [Blasphemous](../0100698009C6E000/README.md) 1.0.8 ships the same `sdk`; with no virtual address memory it never reaches them. See [Memory](#memory) |
| 5 GB block: `mem_reserve 0x140000000`, `mem_alias 0x118000000`, `mem_stack 0x10000000`, `app_pool 0xCD500000` | [`game.tsv`](game.tsv) | Engage's block, as the provisional profile guessed: 256 MB in front + 4.375 GB alias region + 256 MB stack region + 128 MB heap region (never used) |
| `sys_resource 0x800000` | `game.tsv` | the NPDM declares 8 MB of system resource |
| `present_interval display`, `fps_limit 60` with caps 30 to 60 (`fps_limit_min` / `fps_limit_max`) | [`game.tsv`](game.tsv) | the game asks for present interval 2 (30 fps) but steps its world by the time that really passed, so presenting every display tick runs it at 60 where the GPU allows; no code patch and no engine clock to write ([Frame rate](#frame-rate)) |

Everything else is the provisional profile's guess, unchanged.

## Memory

- 8 MB of system resource (virtual address memory) and no heap: `main` never calls `SetMemoryHeapSize`.
- `nninitStartup` makes the game's malloc a StandardAllocator over 62 GB of address space (the region returns to `main+0x5c05ac`); the host's cap gives it 4.06 GB ([StandardAllocators over 12 to 62 GB of address space](../../../docs/reference/memory.md#standardallocators-over-12-to-62-gb-of-address-space)). It fits the 4.375 GB alias region after the 62 MB node area and with 32 MB alignment (this `sdk` build aligns regions of 1 GB and more to 1 GB). 1.39 GB mapped at boot. Resident on the Mac: 1.3 GB at frame 300, 2.9 GB by frame 1,800 (still the title), then flat at 3.0–3.2 GB through the opening and the castle (frame 8,400).
- On the phone (AYN Thor): the alias region reached 2.30 GB of its 4.375 GB by the castle (frame 11,900), footprint 2.8 GB, thermal 0. About 1.6 GB of the block was still free on the route tested ([Open](#open)).

## Rendering

9,438 shaders (4,633 vertex, 4,328 pixel, 477 compute), all BNSH: 3,763 in `shaders/*.bfsha.zst` and 5,675 in the particle effects (`effect/*.ptcl.zst`). Every one translated and built on the first split.

- **Resolved: magenta 16×16 blocks** (exactly (255, 0, 255), on the 16-pixel grid, a 16×16 or 16×8 block in some frames: on the castle path, beside the HUD) on the Mac. The anti-aliasing pass (`shaders/aa.bfsha` variation 1, pixel shader `8dc20835c07cd7ff`) samples the 1920×1080 RGB10A2 scene target (format 90) it renders into, once a frame ([Same-pass feedback read through a snapshot](../../../docs/reference/rendering.md#same-pass-feedback-read-through-a-snapshot)). With `DM_NVN_FB_SNAP=all` the only snapshotted shader was this one; with it in a `feedback_snap` key the same route's screenshots (frames 3,600–5,400) went from 258–261 magenta pixels to 0–6 (single pixels of the festival confetti). The host now finds the draw itself (it writes the attachment it samples) and the key is gone: on 2026-10-30 the route's 19 screenshots (every 100 frames from 3,600) held up to 273 magenta pixels in blocks with `DM_NVN_FB_SNAP=0` and 0–8 single pixels without a list, and this shader was the only one snapshotted. Variation 0 (`62cf4a72bc36a17b`) was not drawn on this route.
- `stage 0 cb5 has no uniform buffer bound` at the title, as on The Thousand-Year Door ([An unbound uniform slot reads the zero bank](../../../docs/reference/rendering.md#an-unbound-uniform-slot-reads-the-zero-bank)).

## Frame rate

- 60 fps on the phone, from the profile: the game asks for present interval 2 (30 fps), as on the Switch, but steps its world by the time that really passed, so `present_interval display` runs it at 60 wherever the GPU allows, with a 60 cap the launcher's panel may lower to 30. No frame step and no engine clock to write.
- The step is real time, checked by holding the left stick 2 s at the castle at 30 and at 60: Mario walks the same distance, and the same presses reach the same courtyard scene, screenshot for screenshot, at about 4 minutes.
- Measured at 60 on the phone: the title 60.0–60.2 fps (GPU busy 9.7–9.8 ms a frame), the opening drive and Toad Town 60, the castle courtyard 48.7–51.8 (GPU busy 19.6 ms at p50 and 39.2 at p90, so 1,418 of 14,088 frames missed the 16.7 ms tick). That courtyard is the GPU's limit: the same 19 ms a frame at 30 fps, where every frame landed. A lighter scene, or a smaller resolution from the launcher, holds 60.
- Before the profile took display pacing the game ran 30 fps on the Mac (33.3 ms a frame, 5–7 ms of GPU); a Mac run at the new pacing is not measured yet.

## Mac routes

- A fresh save reaches Peach's castle with Mario under control with `DM_KEYS="25:A~0.3,32:A*80/2.5"` (the title, which starts a new game on an empty save; A every 2.5 s through the opening; control at about 210 s, frame 6,300). With 60 presses the route stops on Luigi's "park the kart" line before the castle. Presses of 0.15 s at the title were sometimes missed; 0.3 s holds took.

## Tested on Android

The app with this profile only ([`android/games/0100A3900C3E2000`](../../android/games/0100A3900C3E2000)), `dev.nxnative.android.origamiking`, and its pack made from the `.nup` of update 65536: `/sdcard/Games/OrigamiKing` holds the `.nup` (6.37 GB), the pack (137.4 MiB, whose shader library is 95.3 MB) and `save`. Nothing of the profile changed for Android: the `.nup`'s build IDs are the `build` row's (`main` `e74395f0…`, `subsdk0` `a4b620d9…`, `sdk` `86a2afd8…`), the split read the profile's tables byte for byte (71 of 12,611 RomFS files, 242 containers read directly), and all 9,438 shaders translated on the first build — 11,759 modules in 95.3 MB, every one valid for `spirv-val` vulkan1.3. What a readiness row would ask for: shader draw parameters (the 4,633 vertex modules), subgroup ballot, shuffle and vote (384 compute modules), and storage image writes without format (the same 384).

| Device | Driver | Readiness | Result |
|---|---|---|---|
| AYN Thor (Snapdragon 8 Gen 2, Adreno 740, 14.9 GiB, Android 13) | Turnip 26.0.0-R8 (Mesa 26.0.0-devel, git-5ac41be677; driver version 0x6463063; Vulkan 1.4.335) | passes | the Mac route played with scripted input for 6.6 minutes (frame 11,900): the title, a new game, the opening into Toad Town and up to Peach's castle, Mario under control and walking — first at the game's own 30.0 fps, then, with the profile's display pacing, at 60.0–60.2 in the title and the opening and 48.7–51.8 in the castle courtyard ([Frame rate](#frame-rate)); 232 graphics + 5 compute pipelines, 0 failed, 83 on the frame path; footprint 2.8 GB, thermal 0, no crash and no red line but the uniform-copy one below |

- The title, the menus and the dialogue are Chinese (`DM_LANG=zh-Hans`).
- Input was the scripted `ctl.txt`: `A~0.3` at the title and then one every 2.5 s, as on the Mac; Mario came under control after the last of them (about four minutes in, the castle gate), and the left stick (`L0/1~2.0`) then walks him with the camera following, up his path and back. A physical pad and the touch screen were not used.
- Sound: one `AudioOut` (AAudio, 48 kHz stereo) and the `subsdk0` movie decoder opened; nobody has listened to it yet, and no movie played on this route.
- One `[RED]` line, once: `uniform buffer at 0x40345f8000 is not in placed guest RAM: bound as a copy of the CPU's bytes`, at frame 7,271 as the heap mapped 2.30 GB of the alias region; the summary counts 1,480 such bindings in that window, and the frames before and after it were right ([A uniform buffer in a pool's unplaced granule is bound as a copy](../../../docs/reference/memory.md#a-uniform-buffer-in-a-pools-unplaced-granule-is-bound-as-a-copy-android)).

## Found on this game

- [A uniform buffer in a pool's unplaced granule is bound as a copy](../../../docs/reference/memory.md#a-uniform-buffer-in-a-pools-unplaced-granule-is-bound-as-a-copy-android): its one red line on the phone.
- Nothing else new: every mechanism it needed was there. It is listed under [Same-pass feedback read through a snapshot](../../../docs/reference/rendering.md#same-pass-feedback-read-through-a-snapshot).

## Open

- Not tested: battles (the ring puzzle), the first world past the castle, saves and loading, the movies, the iPhone (no IPA built). On the phone the same: the route stops at the castle gate.
- 60 fps is GPU-bound where the picture is heavy: the castle courtyard holds about 19 ms of GPU a frame, so it runs 48–52 with dropped frames at the 60 tick. A resolution scale, the frame generation the launcher offers, or a lighter scene is where the rest of the 60 fps effort goes; the Mac at the new pacing is not measured either.
- Android: the alias region is the one thing to watch later — 2.30 GB of 4.375 GB used at the castle, so later worlds with more on screen are worth comparing the `[mem] alias region mapped` lines on. The count of uniform buffers bound as copies (1,480 here) and what each costs is not measured, and the touch screen is untested.

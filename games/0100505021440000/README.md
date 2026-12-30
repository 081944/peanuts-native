# DRAGON QUEST VII Reimagined (Asia) (`0100505021440000`)

The Asia program ID comes from `main.npdm`. This profile registers update 1.2.0 (v131072) with `main` build `2af81ff85004a975d22f43414e582aac`. The `sdk` and movie `subsdk0` match [the other release](../0100A9D01C446000/README.md), whose Unreal Engine 4.27 memory, graphics and input settings are the starting point for this profile.

The 1.2.0 control data declares Korean, Traditional Chinese and Simplified Chinese. The launcher can use the phone's language or the game's language setting.

The 1.2.0 RomFS yielded 64,949 records across the two Unreal shader archives and 62,901 unique shader keys. The keys and stage pairs match the other release. The game archive orders its shaders differently, so this profile carries a map generated from the Asia RomFS for targeted splitting. The manual integer-output fact applies to the same shader key in both releases.

## Android

**Status (2026-12-17):** a pack made from the 1.2.0 update alone (`main`, `subsdk0`, `sdk` and the shader library; 914 MiB) runs on an AYN Thor (Adreno 740, Turnip 26.0.0-R8 through `DM_VK_DRIVER`, the generic APK `dev.nxnative.android.peanuts`): the save-data message of the first boot, the Unreal Engine logo, the title screen with its Chinese UI, the new adventure log and the name entry (the host's native text box), at 58.4-58.7 fps with 117 draws a frame, 12.7 ms of GPU time and no `[RED]` line. The opening movie, sound and gameplay past the name entry are not checked yet.

The Vulkan library holds 62,900 of the 62,901 shaders: the compute shader below is left out, so the pack was built with the phone's Try anyway (`DMSH_VK_REQUIRE_ALL=0`); every module it does hold passes `spirv-val --target-env vulkan1.3`.

- **Open: compute shader `4c587d2ed1d5f5b0` fails Vulkan translation.** The build reproduces the [other release's bindless image handle issue](../0100A9D01C446000/README.md): `BindlessElimination` throws "Metal image atomics require a statically resolved image handle" because the shader loads the image handle from shared memory, and `GenerateBindlessAccess` takes a handle only from `c[2]`, a phi of its words or a load from an input or storage buffer. Fixing it generally means letting a workgroup-memory load name an image and giving the atomic its format, which changes the translation chain and so rebuilds every game's library; until then the shader is out of this pack, and this run logged no `[RED]` line for a dispatch of it.

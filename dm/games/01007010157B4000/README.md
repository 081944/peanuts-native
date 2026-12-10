# Labyrinth of Galleria: The Moon Society (01007010157B4000)

Nippon Ichi's dungeon RPG on PhyreEngine draws through the console's OpenGL driver
(`subsdk0`, NintendoSDK_OpenGL) instead of NVN: `main` links EGL and GL and never
`nvnBootstrapLoader`, so every frame goes through the host's EGL/GL bridge on Android
([rendering.md](../../../docs/reference/rendering.md)).

## Builds and files

- Base `01007010157B4000`, update 1.0.2 (`v131072`, `01007010157B4800`), `sdk` 11.4.3.
  Modules `main`, `sdk`.
- The Chinese patch replaces `updates/131072/romfs/data_patch1.0.2.dat` and rewrites
  `main`; the IPS build ID matches the Japanese 1.0.2 `main`. The Android pack is built
  without NVN shaders (`--no-shaders`): the game compiles its GL programs itself.

## Profile

- `shader_note`: no NVN shaders; `dm/gfx/vk_android/vka_gl.c` forwards EGL and GL to the
  phone's OpenGL ES.
- Memory keys are the survey's guesses (`mem_reserve` 4 GiB, `mem_alias` and `mem_stack`
  256 MiB, `app_pool` 0xCD500000, no system resource), not yet checked by the heap check.

## Status

- **Resolved: black picture after startup.** At start-up (`main+0x5bee74..0x5bf754`)
  PhyreEngine unconditionally iterates over the pre-baked NVIDIA console program binaries
  packed in `data.dat` (`CacheOutput/<hash>_<fmt>.cach`, format `0x8e21`), calls
  `glCreateProgram` + `glProgramBinary` (`main+0x5bf5c8`) without checking
  `GL_LINK_STATUS`, `glGetError`, or driver extensions, and inserts every unlinked
  program into its global cache map (`0xaa48c0`). Later shader setup (`main+0x6e12a0`)
  hits that map and skips its own GLSL compilation path (`main+0x6e13d8 -> 0x6da058`).
  - `patches.py` skips the preload loop with a single-instruction cut at `main+0x5beea8`
    (`b.eq #0x5bf754` → `b #0x5bf754`), keeping the cache map empty so every shader
    compiles and links from the 945 `#version 300 es` GLSL sources in `data.dat`.
  - `dm/gfx/vk_android/vka_gl.c` (`vka_glattr.h` `vkg_sanitize_glsl`) adapts the console
    GLSL sources at `glShaderSource`: `#extension GL_NV_gpu_shader5 : require` (942
    shaders) becomes `#extension GL_EXT_gpu_shader5 : enable`, and the 3 MRT depth-of-field
    fragment shaders (`RenderDoFPSHorizontal` / `RenderDoFPSVertical`) that write
    `gl_FragData[0..1]` under `#version 300 es` are rewritten to
    `layout(location=0) out vec4 _vkg_fd[2];`. All 945/945 shaders pass
    `glslangValidator`.
- Verified on an AYN Thor (Android 13, system OpenGL ES 3.2 on Adreno 740): renders at
  1920x1080 with audio, reaches the Chinese title screen and enters New Game (opening
  prologue and system save commit) with zero GL errors; NVN and Turnip are not involved.

## Found on this game

- Android titles that render through EGL/GL: the host's EGL window surface, direct OpenGL
  import forwards, desktop-GL translations, GLSL ES source adaptation
  (`vkg_sanitize_glsl`), program-binary extension/format hiding in
  `dm/gfx/vk_android/vka_gl.c`, and first-frame overlay dismissal in `GameActivity.java`.

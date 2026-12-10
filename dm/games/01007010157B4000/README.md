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

- Boots, audio runs and the game presents frames, but the picture is black (open).
- Found: at start-up the engine loads eight precompiled program binaries with
  `glProgramBinary` (format `0x8e21`, the console driver's own); the phone's driver
  rejects them (`GL_LINK_STATUS` false), and the draw calls then run with no program or
  pipeline bound. The UI still submits about 600 quads a frame.
- Rendering goes through the phone's system OpenGL ES (Adreno) with the host's EGL
  window surface; NVN and Turnip are not involved.

## Found on this game

- Android titles that render through EGL/GL: the host's EGL window surface, the direct
  OpenGL import forwards, and the desktop-GL translations in
  `dm/gfx/vk_android/vka_gl.c`.

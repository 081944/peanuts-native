# FATAL FRAME: Maiden of Black Water (010082F015576000): the rewriter's patches of this game's own builds.
# dm/tools/patch_nso.py loads every profile's patches.py and applies those of a module's NSO build ID;
# CUTS, OBS and FRAME_STEP as described there ("Registered patches"). Patches of Nintendo SDK module builds are in dm/tools/sdk_patches.py
from nso_asm import ADRP, B

# FATAL FRAME: Maiden of Black Water 1.0.5 (v327680, main 8bfbf5b8a7098443eccb7b250592f251): 60 fps in gameplay with 30 fps during pre-rendered movies.
# KTGL computes its minimum frame delta at main+0x39abf8 (`ucvtf s0, s8; fdiv s8, s9, s0` -> 1/30.0f) and its frame sleep period at main+0x39b2d8
# (`ldr w9, [x19, #0xa8]` -> 30, then `udiv 1000000000 / w9`). Based on FPSLocker-Warehouse 8BFBF5B8A7098443.yaml (masagrator), adapted as dynamic
# FRAME_STEP stubs reading the host's state page (FS_STATE_OFF +0 = float target_fps, +4 = uint32 movie_playing from hle_movie.c dm_movie_playing()):
#   - When target_fps > 30 and no movie is playing: main+0x39abf8 loads 1/60.0f (0x3c888889) from .rodata at main+0xe03eb0 into s8, and main+0x39b2d8
#     sets w9 = 60 (16.67 ms target).
#   - When target_fps <= 30, target_fps == 0, or a pre-rendered MP4 movie is playing (movie_playing != 0): both sites run the game's original 30 fps
#     instructions, and hle_nvn.c fps_step_cap() holds presentation at 30 fps so MP4 cutscenes play at 1x speed without audio desync.
# Register liveness verified from main disassembly:
#   - At 0x39abf8 (after bl 0x39e6c0, before `mov w27, wzr` at 0x39ac00): x16, x17, x27, s0 and flags are dead.
#   - At 0x39b2d8 (immediately after `bl 0xc54430` GetSystemTick): x16, x17, w9 and flags are dead.
def frame_step(ctx):
    here, emit, fs_site, fs_put, FS_STATE_OFF = ctx.here, ctx.emit, ctx.site, ctx.put, ctx.state
    fs_site(0x39abf8, '00d9217e'); fs_site(0x39b2d8, '69aa40b9')

    # Site 1: main+0x39abf8 (min_delta = 1/60.0f at 60 fps without movie, else original 1/30.0f)
    start = here(); emit(ADRP(16, here(), FS_STATE_OFF))
    for w in (0xb9400611,   # ldr  w17, [x16, #4]      movie_playing
              0x35000111,   # cbnz w17, orig (+8)
              0xb9400210,   # ldr  w16, [x16]          target_fps (float bits)
              0x52a83e11,   # mov  w17, #0x41f00000    30.0f
              0x6b11021f,   # cmp  w16, w17
              0x5400008d):  # b.le orig (+4)
        emit(w)
    emit(ADRP(27, here(), 0xe03eb0))
    emit(0xbd4eb368)        # ldr  s8, [x27, #0xeb0]   1/60.0f (0x3c888889)
    emit(B(here(), 0x39ac00))
    emit(0x7e21d900)        # orig: ucvtf s0, s8
    emit(0x1e201928)        # fdiv s8, s9, s0
    emit(B(here(), 0x39ac00))
    fs_put(0x39abf8, [B(0x39abf8, start)], 'KTGL min_delta: 1/60.0f at 60 fps when no movie plays, else original 1/30.0f (state page target fps + movie flag)')

    # Site 2: main+0x39b2d8 (frame timer divisor = 60 at 60 fps without movie, else original [x19, #0xa8] = 30)
    start = here(); emit(ADRP(16, here(), FS_STATE_OFF))
    for w in (0xb9400611,   # ldr  w17, [x16, #4]      movie_playing
              0x350000f1,   # cbnz w17, orig (+7)
              0xb9400210,   # ldr  w16, [x16]          target_fps (float bits)
              0x52a83e11,   # mov  w17, #0x41f00000    30.0f
              0x6b11021f,   # cmp  w16, w17
              0x5400006d,   # b.le orig (+3)
              0x52800789):  # mov  w9, #60
        emit(w)
    emit(B(here(), 0x39b2dc))
    emit(0xb940aa69)        # orig: ldr w9, [x19, #0xa8]
    emit(B(here(), 0x39b2dc))
    fs_put(0x39b2d8, [B(0x39b2d8, start)], 'KTGL frame timer divisor: 60 at 60 fps when no movie plays, else original [x19, #0xa8] (state page target fps + movie flag)')

FRAME_STEP = {'8bfbf5b8a7098443eccb7b250592f251': frame_step}

BINDING = [
    {'what': '60 fps frame step with 30 fps movie hold: KTGL min_delta and frame timer', 'now': 'build', 'goal': 'game', 'purpose': 'frame rate',
     'checked': 'main 8bfbf5b8a7098443 (1.0.5), where 0x39abf8 and 0x39b2d8 were disassembled and verified',
     'why': "the game's own KTGL frame loop sites and .rodata 1/60.0f constant; the host's frame-step state page and dm_movie_playing() hold are shared",
     'blocked': 'one build on hand'},
]

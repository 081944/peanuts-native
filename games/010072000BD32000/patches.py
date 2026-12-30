# World of Final Fantasy Maxima (010072000BD32000): the rewriter's patches of this game's own builds.
# dm/tools/patch_nso.py loads every profile's patches.py and applies those of a module's NSO build ID;
# CUTS, OBS and FRAME_STEP as described there ("Registered patches"). Patches of Nintendo SDK module builds are in dm/tools/sdk_patches.py
from nso_asm import ADRP, B

# World of Final Fantasy Maxima 1.0.1 (v65536, main 5767fd44c331b44b606a31d326ad656d): 60 fps in gameplay with automatic 30 fps hold in cutscenes.
# At main+0x6a8c08 (`ldr w8, [x19, #0x100]`), the Timer update reads constFrameRateFlag (set to 1 by setEnableConstFrameRate / 0x4b88d0 and
# 0x4b93f4 during in-engine cutscenes, 0 during gameplay):
#   - When constFrameRateFlag == 0 (gameplay): Timer->dt = 1/measured_fps and Timer->frameScale = measured_fps/30.0f, so present_interval display
#     runs gameplay at smooth 60 fps normal speed.
#   - When constFrameRateFlag == 1 (in-engine cutscene): Timer->dt is fixed to 1/30.0f and the cutscene timeline (0x76ccf0 / 0x76e238) steps 1/30 s
#     per rendered frame. Writing constFrameRateFlag to dm_fps_state+0x24 with elapsed-step mode (+0x3c = 1) lets hle_fpslock.c fps_limit_wait()
#     automatically hold 30 fps during fixed-rate cutscenes (and pre-rendered movies) while leaving gameplay unlocked at 60 fps.
# Register liveness at main+0x6a8c08 (after `blr x8` at 0x6a8c00, before `ldr x20, [x20, #0xad0]` at 0x6a8c0c): x16 and x17 are dead.
def frame_step(ctx):
    here, emit, fs_site, fs_put, FS_STATE_OFF = ctx.here, ctx.emit, ctx.site, ctx.put, ctx.state
    fs_site(0x6a8c08, '680241b9')

    start = here()
    emit(0xb9410268)            # ldr  w8, [x19, #0x100]   original: w8 = Timer->constFrameRateFlag
    emit(ADRP(16, here(), FS_STATE_OFF))
    emit(0x52800031)            # mov  w17, #1
    emit(0xb9003e11)            # str  w17, [x16, #0x3c]   dm_fps_state+0x3c = 1 (elapsed-step mode)
    emit(0xb9002608)            # str  w8,  [x16, #0x24]   dm_fps_state+0x24 = constFrameRateFlag (1 -> 30 fps hold)
    emit(B(here(), 0x6a8c0c))
    fs_put(0x6a8c08, [B(0x6a8c08, start)], 'WOFF Timer update: publish constFrameRateFlag to dm_fps_state+0x24 (elapsed-step) for automatic 30 fps cutscene hold')

FRAME_STEP = {'5767fd44c331b44b606a31d326ad656d': frame_step}

BINDING = [
    {'what': '60 fps gameplay with automatic 30 fps cutscene hold: Timer->constFrameRateFlag hook', 'now': 'build', 'goal': 'game', 'purpose': 'frame rate',
     'checked': 'main 5767fd44c331b44b (1.0.1), where main+0x6a8c04..0x6a8c68 (Timer update) and 0x4b88d0 (setEnableConstFrameRate) were disassembled',
     'why': "the game's own Timer update site and constFrameRateFlag offset (+0x100); the host's dm_fps_state elapsed-step 30 fps cinematic hold is shared",
     'blocked': 'one build on hand'},
]

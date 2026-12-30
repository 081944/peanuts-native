# METAL GEAR SOLID: Peace Walker - Master Collection Version (0100C6F01C4F8001): the rewriter's patches of this game's own builds.
# dm/tools/patch_nso.py loads every profile's patches.py and applies those of a module's NSO build ID;
# CUTS, OBS and FRAME_STEP as described there ("Registered patches"). Patches of Nintendo SDK module builds are in dm/tools/sdk_patches.py

# Native 60 fps mode (0 = 60 fps, 1 = 30 fps, 2 = 20 fps) via SetFpsMode (v1.3.1 main+0x253770) and GOT[0x1830410]:
# forces the engine's own 60 fps mode so gameplay runs at 60 fps at 1x speed (no speedup).
CUTS = {
    # v1.3.0 (v131072)
    'bca1a793e41a4836ef3c03286b18e816': [
        (0xaaadc,  '20008052', 'e0031f2a', 'MGSPW 60fps: mov w0, #1 -> mov w0, wzr before SetFpsMode'),
        (0xab050,  '00849f1a', 'e0031f2a', 'MGSPW 60fps: csinc w0, w0, wzr, hi -> mov w0, wzr before SetFpsMode'),
        (0x83b280, '40008052', 'e0031f2a', 'MGSPW 60fps: mov w0, #2 -> mov w0, wzr before SetFpsMode'),
        (0x253398, '13159f1a', 'f303082a', 'MGSPW 60fps: csinc w19, w8, wzr, ne -> mov w19, w8 (keep 60fps mode)'),
    ],
    # v1.3.1 (v196608)
    '623d6c46537ca39a793da5939c3a4a32': [
        (0xab64c,  '20008052', 'e0031f2a', 'MGSPW 60fps: mov w0, #1 -> mov w0, wzr before SetFpsMode (0x253770)'),
        (0xabbc0,  '00849f1a', 'e0031f2a', 'MGSPW 60fps: csinc w0, w0, wzr, hi -> mov w0, wzr before SetFpsMode (0x253770)'),
        (0x83be00, '40008052', 'e0031f2a', 'MGSPW 60fps: mov w0, #2 -> mov w0, wzr before SetFpsMode (0x253770)'),
        (0x253f18, '13159f1a', 'f303082a', 'MGSPW 60fps: csinc w19, w8, wzr, ne -> mov w19, w8 (keep 60fps mode from GOT[0x1830410])'),
    ],
}

BINDING = [
    {'what': 'native 60 fps engine mode: SetFpsMode calls and mode clamp', 'now': 'build', 'goal': 'game', 'purpose': 'frame rate',
     'checked': 'main 623d6c46537ca39a (1.3.1), ported from 1.3.0 (bca1a793e41a4836) and verified on device',
     'why': "the game's own SetFpsMode call sites and mode guard; forces native mode 0 (60 fps) at 1x speed",
     'blocked': 'two builds registered; function fingerprint not added yet'},
]

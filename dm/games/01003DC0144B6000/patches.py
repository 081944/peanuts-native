# Outer Wilds (01003DC0144B6000): the rewriter's patches of this game's own builds.
# dm/tools/patch_nso.py loads every profile's patches.py and applies those of a module's NSO build ID;
# CUTS, OBS and FRAME_STEP as described there ("Registered patches"). Patches of Nintendo SDK module builds are in dm/tools/sdk_patches.py

# Outer Wilds 1.1.15.1027 (v327680, main cd9af768102ed946bf265100f3ccdeed):
#   0x18eb5ac: OWTime.s_fixedTimestep initialization builds 0x3d088889 (1/30f, Switch 30 Hz physics lock) via
#              `mov w9, #0x8889; movk w9, #0x3d08, lsl #16` (`29119152 09a1a772`).
#              Changing the movk immediate to #0x3c88 (`0991a772`) restores 0x3c888889 (1/60f, PC 60 Hz physics default).
CUTS = {
    'cd9af768102ed946bf265100f3ccdeed': [
        (0x18eb5ac, '09a1a772', '0991a772', 'OWTime.s_fixedTimestep 1/30f -> 1/60f (PC 60 Hz physics)'),
    ],
}

BINDING = [
    {'what': '60 Hz physics fixed timestep: OWTime.s_fixedTimestep constant', 'now': 'build', 'goal': 'game', 'purpose': 'frame rate',
     'checked': 'main cd9af768102ed946 (1.1.15.1027), where 0x18eb5ac was verified in the NSO text',
     'why': "Switch-specific 1/30f constant in OWTime's static initializer; paired with present_interval display for full 60 fps",
     'blocked': 'one build on hand'},
]

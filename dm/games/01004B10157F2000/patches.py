"""Reviewed 720p rendering for Persona 5 Royal 1.0.2.

The user requests native 1280x720 rendering instead of the game's 960x540
handheld default and 1440x810 dock default, preserving dock mode. These constants are in the game's render configuration
constructor, verified against the original module and the NX2Android port.
Output targets remain 1280x720 handheld and 1920x1080 docked.
"""

CUTS = {
    'd4b150b29a931cd381e2a30318fc299f': [
        (0x10a4c80, '0978c0f2', '09a0c0f2', 'handheld render width 960 -> 1280'),
        (0x10a4c90, '88438052', '085a8052', 'handheld render height 540 -> 720'),
        (0x10a4cfc, '08b480d2', '08a080d2', 'dock render width 1440 -> 1280'),
        (0x10a4d00, '4865c0f2', '085ac0f2', 'dock render height 810 -> 720'),
        (0xcb446c, '28008052', '3a010014', 'skip startup network confirmation via its return-minus-one path'),
    ],
}

BINDING = [
    {'what': 'startup network confirmation', 'now': 'build', 'goal': 'game',
     'purpose': 'runtime', 'why': 'user-requested offline startup, matching the reference network sequence return path',
     'kept': 'exact 1.0.2 build and original instruction; no general network services changed',
     'checked': 'branch target 0xcb4954 returns -1 through the original epilogue'},
    {'what': '720p internal render dimensions', 'now': 'build', 'goal': 'game',
     'purpose': 'rendering', 'why': "the game's own handheld and dock render configuration constants",
     'kept': 'fixed offsets are restricted to the reviewed 1.0.2 main build',
     'checked': 'original instructions and replacement immediates verified by disassembly'},
]

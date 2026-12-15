"""Docked 1280x720 resolution for Catherine: Full Body (Asia) 1.0.0.

In main (build be55eb75256c6e0cb4538c7085d02052), function 0x2f34f0 selects the
window and render dimensions from nn::oe::GetOperationMode(): 1920x1080 when
docked and 1280x720 when handheld. These two cuts lower the docked dimensions
to 1280x720 while preserving docked mode.
"""

CUTS = {
    'be55eb75256c6e0cb4538c7085d02052': [
        (0x2f3514, '08878052', '085a8052', 'dock resolution height 1080 -> 720'),
        (0x2f3520, 'e90f1932', '09a08052', 'dock resolution width 1920 -> 1280'),
    ],
}

BINDING = [
    {'what': 'docked 1280x720 resolution', 'now': 'build', 'goal': 'game',
     'purpose': 'rendering', 'why': 'user-requested 1280x720 resolution in docked mode',
     'kept': 'fixed offsets restricted to base 1.0.0 main build be55eb75256c6e0cb4538c7085d02052',
     'checked': 'original instructions and replacement immediates verified by disassembly in 0x2f34f0'},
]

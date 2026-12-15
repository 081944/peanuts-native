# LIVE A LIVE (0100C29017106000): patches of this game's own builds, keyed by NSO build ID.
# The rewriter asserts each original byte sequence before applying a CUTS entry.
CUTS = {
  # 1.0.1 (v65536) main: r.SetRes sink (main+0x2e10b74) parses SwitchDeviceProfiles.ini's +CVars=r.setres=1920x1080
  # into [sp+#0xc] (ResX) and [sp+#0x8] (ResY) before writing GSystemResolution (main+0x75d7bf0).
  # Replace the parsed width/height loads with 1280x720 so Docked (SwitchConsole) mode keeps its higher AO and grass
  # distance settings while rendering and presenting at native 1280x720.
  '74f3ceda545e5dee5e1a09cb08ba3a15': [
    (0x2e10be0, 'f40f40b9', '14a08052', 'r.SetRes sink: ldr w20, [sp, #0xc] -> mov w20, #1280 (Docked 720p width)'),
    (0x2e10bfc, 'f50b40b9', '155a8052', 'r.SetRes sink: ldr w21, [sp, #8] -> mov w21, #720 (Docked 720p height, path 1)'),
    (0x2e10c20, 'f50b40b9', '155a8052', 'r.SetRes sink: ldr w21, [sp, #8] -> mov w21, #720 (Docked 720p height, path 2)'),
  ],
}

BINDING = [
    {'what': 'Docked 1280x720 output resolution in r.SetRes sink', 'now': 'build', 'goal': 'game', 'purpose': 'rendering',
     'checked': '1.0.1 (v65536) main disassembly at main+0x2e10b74 (CVarSetRes sink)',
     'why': 'keeps SwitchConsole graphics profile (AO/grass) while lowering output from 1920x1080 to 1280x720'},
]

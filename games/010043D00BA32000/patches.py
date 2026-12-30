"""Yomawari & Shin Yomawari (010043D00BA32000): the collection's two games as an APK each.

The collection is one application whose main is a launcher. Its menu (titleMenu, main+0x1658) returns the game the player picks, and main's loop
(main+0x314) loads that game's NRO: w26 == 1 is Yomawari (rom:/nro/yomawari.nro, ymwr1.dat), anything else Shin Yomawari (rom:/nro/shinYomawari.nro,
ymwr2.dat). The variants below hand that call site a fixed answer, so the menu is never drawn and the pack's <variant>/main starts the one game.
pack_android.py rewrites main once per variant row of game.tsv into <pack>/<variant>/, and the host loads it when DM_PATCH_VARIANT names the variant
(loader.c); each APK of the collection passes its own through peanuts-auto.json's "env". The plain pack keeps the launcher as it is, so the test app
still shows the collection's menu.

Build 7456280065ba4067ae03f1a92c82c172 (v65536, display 1.0.1): the only build surveyed, so the cuts are keyed to it. Another build needs the call
site carried over with dm/tools/nso_fnmap.py and checked by disassembly (the branch's encoded target changes with the function's address)."""

_MAIN = '7456280065ba4067ae03f1a92c82c172'   # v65536 (1.0.1), the collection's only build

# (offset, original bytes, new bytes, reason): the bl at main+0x314 (titleMenu, target 0x1658) becomes mov w0,#1 / mov w0,#2; the mov w26,w0 at
# main+0x318 and the cmp/ccmp that follows it are untouched, so main's loop takes the same path as a player's pick
VARIANT_CUTS = {
    'yomawari': {_MAIN: [
        (0x314, 'd1040094', '20008052', 'bl titleMenu (main+0x314) -> mov w0,#1: the pack starts Yomawari, not the collection menu'),
    ]},
    'shin': {_MAIN: [
        (0x314, 'd1040094', '40008052', 'bl titleMenu (main+0x314) -> mov w0,#2: the pack starts Shin Yomawari, not the collection menu'),
    ]},
}

BINDING = [
    {'what': "the collection's two games as APKs (VARIANT_CUTS['yomawari'] / ['shin'], game.tsv's two variant rows)", 'now': 'build', 'goal': 'build',
     'purpose': 'runtime', 'why': "one application and one title ID hold both games; the launcher's menu is the only place that picks one, "
     "and an APK of its own has to start that game without a menu"},
]

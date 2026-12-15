"""Synthetic CPK round-trip and expanded inventory mapping contracts; no game data."""
import hashlib
import json
from pathlib import Path
import tempfile
import struct
import unittest

import mod_archive as mod


class ModArchive(unittest.TestCase):
    def test_costume_slots_preserve_character_and_vanilla_inventory(self):
        rows = mod.costumes()
        self.assertEqual(len(rows), 37)
        self.assertEqual(len({(c, m) for _, c, _, m, _ in rows}), 37)
        for index, character, _, model, _ in rows:
            self.assertEqual((index - 16) % 10, character - 1)
            self.assertEqual(150 + (index - 16) // 10, model)
            self.assertIn(96 + (index - 16) % 10, range(96, 106))

    def test_utf_and_aligned_cpk_round_trip(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'test.cpk'
            payload = {'SC/test/a.bin': bytes(range(256)), 'empty.bin': b'', 'MODEL/name.gmd': b'model' * 719}
            mod.pack(payload, path)
            raw = path.read_bytes()
            header = mod.cpk.utf_at(raw, 16, struct.unpack_from('<I', raw, 8)[0])
            _, (fields,) = mod.cpk.utf(header)
            toc = fields['TocOffset']
            self.assertEqual(fields['TocSize'], 16 + struct.unpack_from('<I', raw, toc + 8)[0])
            for entry in mod.cpk.files(path):
                self.assertEqual(entry[1] % 2048, 0)
                self.assertEqual(mod.cpk.read(path, entry), payload[entry[0]])
            with self.assertRaises(FileExistsError):
                mod.pack(payload, path)

    def test_unreviewed_source_refused_before_output_creation(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source, base, out = root / 'mod.cpk', root / 'base.cpk', root / 'out'
            mod.pack({'unreviewed.bin': b'x'}, source)
            mod.pack({'PATCH1/MOVIE/MOV000.USM': b'original movie'}, base)
            with self.assertRaisesRegex(ValueError, 'unreviewed mod member'):
                mod.build(source, base, out)
            self.assertFalse(out.exists())

    def test_complete_overlay_preserves_movie_and_model_bytes(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source, base, out = root / 'mod.cpk', root / 'base.cpk', root / 'out'
            payload = {f'SC/hint/{i:03}.bin': bytes([i % 256]) for i in range(353)}
            payload.update({name: b'npc model' for name in mod.KEEP})
            for index, char, original, _, _ in mod.costumes():
                payload[f'BASE/MODEL/CHARACTER/{char:04}/C{char:04}_{original:03}_00.GMD'] = str(index).encode()
            mod.pack(payload, source)
            mod.pack({'PATCH1/MOVIE/MOV000.USM': b'original movie'}, base)
            archive = mod.build(source, base, out)
            entries = {e[0]: e for e in mod.cpk.files(archive)}
            self.assertEqual(len(entries), 395)
            self.assertEqual(mod.cpk.read(archive, entries['PATCH1/MOVIE/MOV000.USM']), b'original movie')
            for index, char, _, model, _ in mod.costumes():
                name = f'BASE/MODEL/CHARACTER/{char:04}/C{char:04}_{model:03}_00.GMD'
                self.assertEqual(mod.cpk.read(archive, entries[name]), str(index).encode())
            marker = (out / 'romfs' / '.p5r-costumes-v1').read_text().split()
            self.assertEqual(marker, ['p5r-costumes-v1', mod.BUILD, hashlib.sha256(archive.read_bytes()).hexdigest()])
            self.assertTrue(json.loads((out / 'mod.json').read_text())['enabled'])


if __name__ == '__main__':
    unittest.main()

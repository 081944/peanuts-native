"""Synthetic roadmap offsets, texture groups and portable PNG asset contracts."""
from io import BytesIO
import json
from pathlib import Path
import struct
import tempfile
import unittest

import map_assets as maps
import mod_archive


def table(road=None, textures=None):
    if road is None:
        road = struct.pack('<HHhhH6x', 1, 2, -30, 40, 0)
    if textures is None:
        textures = struct.pack('<hhIf60x', 1, 7, 1, 23.44)
    members = {'roadmap.bin': road, 'texpack.bin': textures}
    return struct.pack('>I', len(members)) + b''.join(
        name.encode().ljust(32, b'\0') + struct.pack('>I', len(data)) + data for name, data in members.items())


class MapAssets(unittest.TestCase):
    def test_signed_offsets_and_world_to_map_scale(self):
        field = maps.parse_table(table())['001_002']
        self.assertEqual((field['ox'], field['oy']), (-30, 40))
        self.assertEqual(field['texture'][:3], (1, 7, 1))
        self.assertAlmostEqual(field['texture'][3], 23.44 / 1.5, places=5)

    def test_empty_texture_groups_keep_original_group_indices(self):
        empty = struct.pack('<hhIf60x', -1, -1, 0, 0)
        texture = struct.pack('<hhIf60x', 8, 2, 2, 30)
        road = struct.pack('<HHhhH6x', 9, 1, 0, 0, 1)
        self.assertEqual(maps.parse_table(table(road, empty + texture))['009_001']['texture'], (8, 2, 2, 20))

    def test_truncated_and_duplicate_fields_refused(self):
        valid = table()
        for data in (b'', valid[:20], valid[:-1]):
            with self.assertRaises(ValueError): maps.parse_table(data)
        row = struct.pack('<HHhhH6x', 1, 2, 0, 0, 0)
        with self.assertRaisesRegex(ValueError, 'duplicate field'):
            maps.parse_table(table(row + row))

    def test_nonfinite_scale_refused(self):
        with self.assertRaisesRegex(ValueError, 'scale'):
            maps.parse_table(table(textures=struct.pack('<hhIf60x', 1, 1, 1, float('nan'))))

    def test_chinese_table_and_base_dds_produce_valid_png(self):
        from PIL import Image
        with tempfile.TemporaryDirectory() as folder:
            archive, output = Path(folder) / 'maps.cpk', Path(folder) / 'result'
            dds = BytesIO()
            Image.new('RGBA', (8, 8), (255, 0, 0, 255)).save(dds, format='DDS')
            mod_archive.pack({
                'SC/FIELD/PANEL/ROADMAP/ROADMAP.TBL': table(),
                maps.PREFIX + 'RMAP_001_7_0.DDS': dds.getvalue(),
            }, archive)
            manifest = maps.build(archive, output)
            field = manifest['fields']['001_002']
            self.assertEqual(field['layers'][0]['bounds'], (0, 0, 8, 8))
            with Image.open(output / field['layers'][0]['file']) as image:
                self.assertEqual(image.getpixel((3, 3)), (255, 0, 0, 255))
            self.assertEqual(json.loads((output / 'index.json').read_text())['build'], maps.BUILD)
            with self.assertRaisesRegex(ValueError, 'already exists'): maps.build(archive, output)


if __name__ == '__main__':
    unittest.main()

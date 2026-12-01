"""RE6 mod container safety and Tegra addressing, without game data."""
import importlib.util
from pathlib import Path
import struct
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location("re6_mod_port", ROOT / "scripts/port_re6_ada_mod.py")
port = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(port)
sys.path.insert(0, str(ROOT / "scripts"))
import port_re6_qipao_mod as qipao
sys.path.pop(0)


class Archive(unittest.TestCase):
    def setUp(self):
        self.entries = [(b"resource".ljust(64, b"\0"), port.MODEL, 0x40000003,
                         zlib.compress(b"old"), b"old"),
                        (b"untouched".ljust(64, b"\0"), port.TEXTURE, 0x40000004,
                         zlib.compress(b"keep", 1), b"keep")]

    def test_replacement_preserves_unrelated_stream_and_flags(self):
        data = port.arc_replace(self.entries, {("resource", port.MODEL): b"replacement"})
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "a.arc"
            p.write_bytes(data)
            parsed = port.arc_read(p)
        self.assertEqual(parsed[0][4], b"replacement")
        self.assertEqual(parsed[0][2] >> 29, 2)
        self.assertEqual(parsed[1], self.entries[1])

    def test_missing_target_is_an_error(self):
        with self.assertRaises(ValueError):
            port.arc_replace(self.entries, {("absent", port.MODEL): b"x"})

    def test_bad_stream_size_is_rejected(self):
        data = bytearray(port.arc_replace(self.entries, {}))
        struct.pack_into("<I", data, 8 + 72, 0x40000042)
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "bad.arc"
            p.write_bytes(data)
            with self.assertRaises(ValueError):
                port.arc_read(p)

    def test_target_is_never_overwritten(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "existing"
            p.write_bytes(b"original")
            with self.assertRaises(FileExistsError):
                port.write_new(p, b"replacement")
            self.assertEqual(p.read_bytes(), b"original")

    def test_costume_additions_keep_unrelated_streams(self):
        updates = {("resource", port.MODEL): b"new model",
                   ("dress_texture", port.TEXTURE): b"new texture"}
        data = qipao.merge_archive(self.entries, updates)
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "dress.arc"
            p.write_bytes(data)
            parsed = port.arc_read(p)
        self.assertEqual(parsed[1], self.entries[1])
        self.assertEqual(parsed[0][4], b"new model")
        self.assertEqual(parsed[2][4], b"new texture")

    def test_costume_rejects_truncated_resource_names(self):
        with self.assertRaises(ValueError):
            qipao.merge_archive(self.entries, {("x" * 64, port.TEXTURE): b"x"})

    def test_costume_preserves_native_resource_spelling(self):
        key = ("dress_bm", port.TEXTURE)
        data = qipao.merge_archive(self.entries, {key: b"texture"}, {key: "Dress_BM"})
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "dress.arc"
            p.write_bytes(data)
            parsed = port.arc_read(p)
        self.assertEqual(parsed[-1][0].split(b"\0")[0], b"Dress_BM")


class PackedColour(unittest.TestCase):
    def test_grey_has_neutral_chroma_and_separate_opacity(self):
        from PIL import Image
        import numpy as np
        src = np.array([[[v, v, v, 37] for v in (0, 64, 128, 255)]], dtype=np.uint8)
        packed = np.asarray(port.pack_yuva(Image.fromarray(src)))
        self.assertTrue(np.all(packed[:, :, 0] == 123))
        self.assertTrue(np.all(packed[:, :, 2] == 123))
        self.assertTrue(np.all(packed[:, :, 1] == 37))
        np.testing.assert_array_equal(packed[:, :, 3], src[:, :, 0])

    def test_independent_ycbcr_inverse_recovers_colour(self):
        from PIL import Image
        import numpy as np
        src = np.array([[[190, 140, 120, 255], [40, 90, 150, 19], [210, 30, 60, 0]]], dtype=np.uint8)
        packed = np.asarray(port.pack_yuva(Image.fromarray(src)), dtype=float)
        cr, _, cb, y = (packed[:, :, i] for i in range(4))
        rgb = np.stack((y + 1.402 * (cr - 123),
                        y - 0.344136 * (cb - 123) - 0.714136 * (cr - 123),
                        y + 1.772 * (cb - 123)), axis=-1)
        self.assertLess(float(np.abs(rgb - src[:, :, :3]).max()), 2.0)


class GobLayout(unittest.TestCase):
    def test_first_gob_hand_calculated_addresses(self):
        a = port.block_addresses(16, 32, 16, 1)
        for (x, y), expected in { (0, 0): 0, (16, 0): 32, (32, 0): 256,
                                  (0, 1): 16, (0, 2): 64, (48, 7): 496 }.items():
            self.assertEqual(int(a[y, x]), expected)

    def test_blocks_do_not_alias_and_tail_fits_one_gob(self):
        import numpy as np
        for w, h, bpb in [(1024, 1024, 16), (256, 256, 8), (1, 1, 8)]:
            a = port.block_addresses(w, h, bpb, 16)
            self.assertEqual(len(np.unique(a)), a.size)
        self.assertLess(int(port.block_addresses(1, 1, 8, 16).max()), 512)

    def test_unknown_texture_is_rejected(self):
        data = bytearray(32)
        data[:4] = b"TEX\0"
        data[4] = 0x9A
        with self.assertRaises(ValueError):
            port.switch_tex_linear(data)


if __name__ == "__main__":
    unittest.main()

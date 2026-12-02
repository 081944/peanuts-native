"""Tests for NXZR Zstd-chunked container decompression in shader_split.py."""
import importlib.util
import os
from pathlib import Path
import struct
import tempfile
import unittest

os.environ.setdefault('DM_GAME', '010015100B514000')
REPO = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('shader_split', REPO / 'dm/gfx/tools/shader_split.py')
ss = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ss)


def make_nxzr(chunks, *, ver=1, raw_size=None, raw_indices=()):
    zstd = ss.zstd_mod()
    raw = b''.join(chunks)
    if raw_size is None:
        raw_size = len(raw)
    comp = [c if i in raw_indices else zstd.compress(c) for i, c in enumerate(chunks)]
    nchunks = len(comp)
    data_base = 0x20 + (nchunks + 1) * 8
    offs = [data_base]
    for c in comp:
        offs.append(offs[-1] + len(c))
    hdr = struct.pack('<4sIQIIQ', b'NXZR', ver, raw_size, 0x40000, nchunks, 0)
    tbl = struct.pack(f'<{nchunks + 1}Q', *offs)
    return hdr + tbl + b''.join(comp)


class TestNxzr(unittest.TestCase):
    def test_decompresses_multi_chunk_nxzr_via_plain_blob(self):
        payload = make_nxzr([b'hello ' * 100, b'world!' * 50])
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / 'eONprecompiledShaders32.dat'
            p.write_bytes(payload)
            out, kind = ss.plain_blob(str(p), 'eONprecompiledShaders32.dat', payload[:16])
        self.assertIsNone(kind)
        self.assertEqual(out, b'hello ' * 100 + b'world!' * 50)

    def test_decompresses_mixed_zstd_and_raw_chunks(self):
        payload = make_nxzr([b'hello ' * 100, b'raw-chunk-bytes', b'tail!' * 40], raw_indices=(1,))
        self.assertEqual(ss.nxzr(payload, '/mixed.dat'), b'hello ' * 100 + b'raw-chunk-bytes' + b'tail!' * 40)

    def test_size_mismatch_returns_original(self):
        payload = make_nxzr([b'abc'], raw_size=999)
        self.assertEqual(ss.nxzr(payload, '/bad.dat'), payload)

    def test_gdat_extracts_bilz_shader_entry(self):
        import zlib
        ctl = bytearray(0x848)
        struct.pack_into('<IIIIIIII', ctl, 0, 0x98761234, 1, 0xe, 0x120, 0xb, 0x840, 0, 0)
        struct.pack_into('<I', ctl, 0x20, 0x848)
        code = bytearray(0x100)
        struct.pack_into('<I', ctl, 0x704, len(code))
        struct.pack_into('<I', code, 0, 0x12345678)
        struct.pack_into('<I', code, 0x30, 5 << 10)  # pixel shader SPH type
        dec = b'\x00' * 0x40 + struct.pack('<II', len(ctl), len(code)) + bytes(ctl) + bytes(code)
        z = zlib.compress(dec)
        entry = b'\x00bsp' + b'\x00' * 0x7c + b'BILZ' + struct.pack('>III', len(dec), len(z), 7) + z
        gdat = b'GDAT' + struct.pack('<III', 1, 16, len(entry)) + entry
        got = ss.gdat_shaders(gdat, '/masterNX64/GxArchivedFile001.dat')
        self.assertEqual(len(got), 1)
        self.assertEqual(got[0][1], 'ps')
        self.assertEqual(got[0][2], bytes(ctl))
        self.assertEqual(got[0][3], bytes(code))


if __name__ == '__main__':
    unittest.main()

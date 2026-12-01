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


def make_nxzr(chunks, *, ver=1, raw_size=None):
    zstd = ss.zstd_mod()
    raw = b''.join(chunks)
    if raw_size is None:
        raw_size = len(raw)
    comp = [zstd.compress(c) for c in chunks]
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

    def test_size_mismatch_returns_original(self):
        payload = make_nxzr([b'abc'], raw_size=999)
        self.assertEqual(ss.nxzr(payload, '/bad.dat'), payload)


if __name__ == '__main__':
    unittest.main()

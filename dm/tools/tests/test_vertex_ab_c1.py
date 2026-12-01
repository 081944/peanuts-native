"""Tests for vertex_ab() handling of non-empty c1 between VertexA and VertexB."""
import ast
from pathlib import Path
import struct
import unittest

REPO = Path(__file__).resolve().parents[3]


def load_vertex_ab():
    src = (REPO / 'dm/gfx/tools/dmsh_build.py').read_text(encoding='utf-8')
    tree = ast.parse(src)
    fn = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'vertex_ab')
    ns = {'struct': struct, 'sys': __import__('sys')}
    exec(compile(ast.Module(body=[fn], type_ignores=[]), 'dmsh_build.py', 'exec'), ns)
    return ns['vertex_ab']


vertex_ab = load_vertex_ab()


class TestVertexAbC1(unittest.TestCase):
    def _build_pair(self, c1_bytes):
        a_sph = 0x30
        a_len = 0x70  # 0x50 SPH + 0x20 instructions
        c1_off = 0x100
        c1_size = len(c1_bytes)
        b_base = (c1_off + c1_size + 0xff) & ~0xff
        b_sph = b_base + 0x30
        b_len = 0x70
        code = bytearray(b_sph + b_len)
        code[0:4] = bytes.fromhex('78563412')
        struct.pack_into('<I', code, a_sph, 0x0061)  # type 0 (VertexA)
        code[c1_off:c1_off + c1_size] = c1_bytes
        struct.pack_into('<I', code, b_sph, 0x0461)  # type 1 (VertexB)
        ctl = bytearray(0x760)
        struct.pack_into('<2I', ctl, 0x6fc, c1_size, c1_off)
        struct.pack_into('<6I', ctl, 0x748, a_sph, a_len, 0, b_sph, b_len, 0)
        return bytes(code), bytes(ctl)

    def test_merges_with_c1_between_parts(self):
        c1_payload = b'\x81\x80\x00\x3c\x66\x66\x66\xbf'
        code, ctl = self._build_pair(c1_payload)
        merged, c1 = vertex_ab('testkey', code, ctl)
        self.assertEqual(len(merged), 0x30 + 0x50 + 0x20 + 0x20)
        self.assertEqual(c1[:len(c1_payload)], c1_payload)
        self.assertEqual(len(c1), 0x100)

    def test_merges_with_empty_c1(self):
        code, ctl = self._build_pair(b'')
        merged, c1 = vertex_ab('testkey', code, ctl)
        self.assertEqual(len(merged), 0x30 + 0x50 + 0x20 + 0x20)
        self.assertEqual(c1, b'')


if __name__ == '__main__':
    unittest.main()

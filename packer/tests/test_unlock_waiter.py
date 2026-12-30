"""patch_nso.py's search for unfenced CAS-unlock waiter checks (unlock_waiter_barrier_sites), on hand-assembled words, without game files."""
import ast
from pathlib import Path
import struct
from typing import Any
import unittest

tree = ast.parse((Path(__file__).resolve().parents[1] / 'patch_nso.py').read_text(encoding='utf-8'))
ns: dict[str, Any] = {'struct': struct}
exec(compile(ast.Module([n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'unlock_waiter_barrier_sites'], []), 'patch_nso.py', 'exec'), ns)
find = ns['unlock_waiter_barrier_sites']

NOP, CLREX, DMB_ISH = 0xD503201F, 0xD5033F5F, 0xD5033BBF
def str_x(rt, rn, imm=0): return 0xF9000000 | (imm // 8) << 10 | rn << 5 | rt
def ldr_x(rt, rn, imm=0): return 0xF9400000 | (imm // 8) << 10 | rn << 5 | rt
def stur_x(rt, rn, simm): return 0xF8000000 | (simm & 0x1FF) << 12 | rn << 5 | rt
def ldur_x(rt, rn, simm): return 0xF8400000 | (simm & 0x1FF) << 12 | rn << 5 | rt
def ldr_w(rt, rn, imm=0): return 0xB9400000 | (imm // 4) << 10 | rn << 5 | rt
def adrp(rd): return 0x90000000 | rd
def cmp_w1(rn): return 0x7100041F | rn << 5
def b_lt(off=3): return 0x5400000B | (off & 0x7FFFF) << 5
def img(*w): return b''.join(struct.pack('<I', x) for x in w)

class UnlockWaiterBarrier(unittest.TestCase):
    def test_sp_and_fp_forms_found(self):
        # sp-indexed form (PhyreEngine PMutex::Unlock): dead reload is at clrex + 8
        c1 = img(NOP, CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(8), b_lt(), NOP)
        self.assertEqual(find(c1, [(0, len(c1))]), [12])
        # x29 unscaled form with adrp before waiter load (Galleria main+0x61c2e0)
        c2 = img(CLREX, stur_x(8, 29, -0x68), ldur_x(8, 29, -0x68), ldur_x(8, 29, -0x58), adrp(8), ldr_w(8, 8, 0x87C), cmp_w1(8), b_lt())
        self.assertEqual(find(c2, [(0, len(c2))]), [8])

    def test_different_spill_reg_and_xzr_found(self):
        # str x9 -> ldr x8 -> ldr x8 (spill reg differs from dead reload reg)
        c1 = img(CLREX, str_x(9, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), ldr_w(8, 19, 0x14), cmp_w1(8), b_lt())
        self.assertEqual(find(c1, [(0, len(c1))]), [8])
        # ldr xzr -> ldr xzr (Galleria main+0x6b5044)
        c2 = img(CLREX, str_x(8, 21, 0x318), ldr_x(31, 21, 0x318), ldr_x(31, 21, 0x328), ldr_x(8, 19, 0x10), ldr_w(8, 8, 0), cmp_w1(8), b_lt())
        self.assertEqual(find(c2, [(0, len(c2))]), [8])

    def test_non_matching_or_fenced_left_alone(self):
        cases = (
            ('already fenced', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), DMB_ISH, ldr_w(8, 22, 0), cmp_w1(8), b_lt())),
            ('different spill slot', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x20), ldr_x(8, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(8), b_lt())),
            ('second load uses reload reg as base', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 8, 0x28), ldr_w(8, 22, 0), cmp_w1(8), b_lt())),
            ('second load writes other reg', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(9, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(8), b_lt())),
            ('cmp against other reg', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(9), b_lt())),
            ('branch not b.lt', (CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(8), 0x54000060)),
        )
        for name, w in cases:
            code = img(*w)
            self.assertEqual(find(code, [(0, len(code))]), [], name)

    def test_range_is_respected(self):
        code = img(CLREX, str_x(8, 31, 0x18), ldr_x(8, 31, 0x18), ldr_x(8, 31, 0x28), ldr_w(8, 22, 0), cmp_w1(8), b_lt())
        self.assertEqual(find(code, [(0, 24)]), [])
        self.assertEqual(find(code, [(0, len(code))]), [8])


if __name__ == '__main__':
    unittest.main()

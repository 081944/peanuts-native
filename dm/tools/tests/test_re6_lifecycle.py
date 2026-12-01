"""Run the game-owned lifecycle observer against synthetic memory and guest calls."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]


class Lifecycle(unittest.TestCase):
    def test_native_gates_and_forwarding(self):
        compiler = shutil.which("clang") or shutil.which("gcc")
        if not compiler:
            self.skipTest("clang/gcc is unavailable")
        with tempfile.TemporaryDirectory() as folder:
            work = Path(folder)
            (work / "sys").mkdir()
            (work / "sys/mman.h").write_text(
                "#define PROT_READ 1\n#define PROT_WRITE 2\nint mprotect(void *, size_t, int);\n")
            (work / "dm.h").write_text('''
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint8_t *base; char name[32], build_id[33]; } module_t;
extern module_t *g_mod;
extern int g_nmod;
int plat_mem_read(uint64_t, void *, size_t);
int plat_mem_region(uint64_t, uint64_t *, uint64_t *, int *);
size_t plat_page_size(void);
void die(const char *);
void mock_log(void);
const char *mock_getenv(const char *);
#define getenv mock_getenv
#define LOG(...) mock_log()
''')
            source = ROOT / "dm/games/01002A000CD48000/runtime_android.c"
            (work / "runtime_under_test.c").write_text(f'#include "{source.as_posix()}"\n')
            executable = work / "lifecycle.exe"
            subprocess.run([compiler, "-std=c11", "-I", str(work),
                            str(Path(__file__).with_name("re6_lifecycle_harness.c")),
                            "-o", str(executable)], check=True, capture_output=True, text=True)
            result = subprocess.run([str(executable)], check=True, capture_output=True, text=True)
            self.assertIn("forwarding and invalidation passed", result.stdout)


if __name__ == "__main__":
    unittest.main()

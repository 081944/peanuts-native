"""RE6 release-library integrity and original-costume defaults."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
import prepare_re6_mod_library as library
sys.path.pop(0)


class Library(unittest.TestCase):
    def inputs(self, root):
        sources = {}
        for key, _, _, _, count in library.RECIPES:
            source = root / key
            arcs = source / "romfs/nativeNXx64/arc/NX"
            arcs.mkdir(parents=True)
            entries = []
            for index in range(count):
                data = f"fixture-{key}-{index}".encode()
                name = f"unit{index}.arc"
                (arcs / name).write_bytes(data)
                entries.append({"name": name, "sha256": hashlib.sha256(data).hexdigest()})
            (source / "report.json").write_text(json.dumps({"archives": entries}), encoding="utf-8")
            sources[key] = source
        return sources

    def test_defaults_and_copied_bytes(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            sources = self.inputs(root)
            output = root / "library"
            library.prepare(sources, output)
            catalog = json.loads((output / "re6-costumes.json").read_text())
            self.assertEqual(catalog["default_costume"], "original")
            self.assertFalse(catalog["live_switch_available"])
            self.assertEqual(len(catalog["files_sha256"]), 12)
            for relative, digest in catalog["files_sha256"].items():
                self.assertEqual(hashlib.sha256((output / relative).read_bytes()).hexdigest(), digest)
            for key, name, _, _, _ in library.RECIPES:
                self.assertFalse(json.loads((output / name / "mod.json").read_text())["enabled"])
                for source in (sources[key] / "romfs/nativeNXx64/arc/NX").glob("*.arc"):
                    self.assertEqual(source.read_bytes(), (output / name / "romfs/nativeNXx64/arc/NX" / source.name).read_bytes())
            with self.assertRaises(FileExistsError):
                library.prepare(sources, output)

    def test_corruption_or_incomplete_set_refused_before_output(self):
        for mode in ("corrupt", "missing", "extra"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                sources = self.inputs(root)
                arc = sources["qipao"] / "romfs/nativeNXx64/arc/NX/unit0.arc"
                if mode == "missing":
                    arc.unlink()
                elif mode == "extra":
                    arc.with_name("extra.arc").write_bytes(b"extra")
                else:
                    arc.write_bytes(b"changed after conversion")
                output = root / "library"
                with self.assertRaises(ValueError):
                    library.prepare(sources, output)
                self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()

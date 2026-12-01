"""Separate costume resource names without modifying accepted inputs."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
import prepare_re6_runtime_assets as runtime
import port_re6_ada_mod as port
sys.path.pop(0)


class Assets(unittest.TestCase):
    def source(self, root, key, count):
        source = root / key
        folder = source / "romfs/nativeNXx64/arc/NX"
        folder.mkdir(parents=True)
        entries = []
        for name, kind, payload in [(port.BODY, port.MODEL, b"model bytes"),
                (port.BODY, 0x2749C8A8, runtime.PREFIX + b"texture\\skin\0"),
                (runtime.PREFIX.decode() + "texture\\skin", port.TEXTURE, b"texture bytes")]:
            entries.append((name.encode().ljust(64, b"\0"), kind, len(payload), zlib.compress(payload), payload))
        archive = port.arc_replace(entries, {})
        reports = []
        for index in range(count):
            name = f"unit{index}.arc"
            (folder / name).write_bytes(archive)
            reports.append({"name": name, "sha256": hashlib.sha256(archive).hexdigest()})
        (source / "report.json").write_text(json.dumps({"archives": reports}))
        return source

    def test_isolated_paths_and_material_references(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            sources = {key: self.source(root, key, count) for key, _, count in runtime.VARIANTS}
            output = root / "runtime"
            runtime.prepare(sources, output)
            for _, namespace, _ in runtime.VARIANTS:
                model = output / f"romfs/nativeNXx64/data/chara/pl/{namespace}/model/pl0600.mod"
                self.assertEqual(model.read_bytes(), b"model bytes")
                material = model.with_suffix(".mrl").read_bytes()
                self.assertIn(namespace.encode(), material)
                self.assertNotIn(runtime.PREFIX, material)
                self.assertEqual(len(material), len(runtime.PREFIX + b"texture\\skin\0"))
            report = json.loads((output / "runtime-assets.json").read_text())
            self.assertFalse(report["device_verified"])
            self.assertEqual(len(report["files_sha256"]), 6)
            with self.assertRaises(FileExistsError):
                runtime.prepare(sources, output)

    def test_changed_input_refused_before_creating_output(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            sources = {key: self.source(root, key, count) for key, _, count in runtime.VARIANTS}
            (sources["ada"] / "romfs/nativeNXx64/arc/NX/unit0.arc").write_bytes(b"corrupt")
            with self.assertRaises(ValueError):
                runtime.prepare(sources, root / "runtime")
            self.assertFalse((root / "runtime").exists())


if __name__ == "__main__":
    unittest.main()

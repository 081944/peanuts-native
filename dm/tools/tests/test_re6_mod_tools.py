"""Portable RE6 configuration, dependency integrity and source extraction safety."""
from pathlib import Path
import io
import json
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "scripts"))
import re6_mod_tools as toolkit
sys.path.pop(0)


class Config(unittest.TestCase):
    def config(self, folder, **overrides):
        data = {"schema_version": 1, "switch_romfs": "dump/romfs", "pc_original": "pc/original",
                "pc_mods": {"ada": "pc/ada", "qipao": "pc/dress"}, "work_root": "work"}
        data.update(overrides)
        path = Path(folder) / "config.json"
        path.write_text(json.dumps(data), encoding="utf-8")
        return path

    def test_relative_paths_use_config_location_not_cwd(self):
        with tempfile.TemporaryDirectory() as folder:
            config = toolkit.load_config(self.config(folder))
            self.assertEqual(config["switch_romfs"], Path(folder).resolve() / "dump/romfs")
            self.assertEqual(config["texconv"], Path(folder).resolve() / "work/tools/texconv.exe")

    def test_outputs_must_stay_outside_checkout(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(ValueError):
                toolkit.load_config(self.config(folder, work_root=str(ROOT / "outputs")))

    def test_unknown_schema_and_empty_paths_are_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            for change in ({"schema_version": 2}, {"switch_romfs": ""}):
                with self.subTest(change=change), self.assertRaises(ValueError):
                    toolkit.load_config(self.config(folder, **change))

    def test_run_names_cannot_escape_outputs(self):
        with tempfile.TemporaryDirectory() as folder:
            config = toolkit.load_config(self.config(folder))
            for name in ("../old", "a/b", "a\\b", "", ".."):
                with self.subTest(name=name), self.assertRaises(ValueError):
                    toolkit.output_path(config, name)

    def test_completed_runs_are_not_overwritten(self):
        with tempfile.TemporaryDirectory() as folder:
            config = toolkit.load_config(self.config(folder))
            out = toolkit.output_path(config, "accepted-v4")
            out.mkdir(parents=True)
            (out / "keep").write_bytes(b"accepted")
            with self.assertRaises(FileExistsError):
                toolkit.output_path(config, "accepted-v4")
            self.assertEqual((out / "keep").read_bytes(), b"accepted")

    def test_local_configuration_is_not_embedded_in_example(self):
        example = json.loads((toolkit.DATA / "config.example.json").read_text(encoding="utf-8"))
        self.assertEqual(example["schema_version"], 1)
        self.assertFalse(Path(example["work_root"]).is_absolute())


class Dependencies(unittest.TestCase):
    def test_pinned_vendor_bytes_match_manifest(self):
        toolkit.verify_vendor()

    @staticmethod
    def archive(name, payload=b"source"):
        out = io.BytesIO()
        with zipfile.ZipFile(out, "w") as archive:
            member = zipfile.ZipInfo("placeholder")
            # Preserve the raw spelling that Windows ZipInfo normally normalizes.
            member.filename = member.orig_filename = name
            archive.writestr(member, payload)
        return out.getvalue()

    def test_normal_source_archive_extracts_without_root_prefix(self):
        with tempfile.TemporaryDirectory() as folder:
            dst = Path(folder) / "source"
            toolkit.extract_source(self.archive("revision/src/file.c"), dst)
            self.assertEqual((dst / "src/file.c").read_bytes(), b"source")
            with self.assertRaises(FileExistsError):
                toolkit.extract_source(self.archive("revision/src/file.c", b"other"), dst)
            self.assertEqual((dst / "src/file.c").read_bytes(), b"source")

    def test_archive_traversal_is_rejected_before_creating_output(self):
        for name in ("revision/../../escape", "/absolute", "revision/C:/drive", "revision/a\\b"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as folder:
                dst = Path(folder) / "source"
                with self.assertRaises(ValueError):
                    toolkit.extract_source(self.archive(name), dst)
                self.assertFalse(dst.exists())


if __name__ == "__main__":
    unittest.main()

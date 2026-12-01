#!/usr/bin/env python3
"""Package validated RE6 overlays for the launcher's game-local mods directory."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys

import re6_mod_tools as toolkit

TITLE = "01002A000CD48000"
RECIPES = (
    ("ada", "ada-replacement", "Ada replacement", "4", 5),
    ("qipao", "qipao-white", "Ada white dress", "2", 7),
)


def prepare(sources, output):
    output = toolkit.external(output)
    if output.exists():
        raise FileExistsError(f"Library output already exists: {output}")
    checked = []
    for key, folder, name, version, count in RECIPES:
        source = sources[key].resolve()
        report = json.loads((source / "report.json").read_text(encoding="utf-8"))
        expected = {entry["name"]: entry["sha256"] for entry in report["archives"]}
        archives = sorted((source / "romfs/nativeNXx64/arc/NX").glob("*.arc"))
        if len(archives) != count or {p.name for p in archives} != set(expected):
            raise ValueError(f"Unexpected archive set for {key}")
        for archive in archives:
            if toolkit.digest(archive) != expected[archive.name]:
                raise ValueError(f"Archive differs from conversion report: {archive.name}")
        checked.append((folder, name, version, source, archives))
    output.mkdir(parents=True)
    files = {}
    for order, (folder, name, version, source, archives) in enumerate(checked):
        mod = output / folder
        for archive in archives:
            dest = mod / "romfs/nativeNXx64/arc/NX" / archive.name
            dest.parent.mkdir(parents=True, exist_ok=True)
            data = archive.read_bytes()
            with dest.open("xb") as stream:
                stream.write(data)
            files[dest.relative_to(output).as_posix()] = hashlib.sha256(data).hexdigest()
        manifest = {"name": name, "version": version, "enabled": False, "order": order, "kind": "files"}
        (mod / "mod.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    catalog = {"schema_version": 1, "title_id": TITLE, "default_costume": "original",
               "live_switch_available": False,
               "costumes": [{"id": "original", "name": "Original", "mod_folder": None}] +
               [{"id": key, "name": name, "mod_folder": folder} for key, folder, name, _, _ in RECIPES],
               "files_sha256": files}
    (output / "re6-costumes.json").write_text(json.dumps(catalog, indent=2) + "\n", encoding="utf-8")
    print(f"Prepared {len(checked)} disabled mods ({len(files)} ARC files): {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ada-output", type=Path, required=True)
    parser.add_argument("--qipao-output", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    prepare({"ada": args.ada_output, "qipao": args.qipao_output}, args.out)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"[RED] {error}")

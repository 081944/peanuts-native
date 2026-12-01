#!/usr/bin/env python3
"""Export accepted Ada overlays into separate experimental loose-resource namespaces."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import sys

import port_re6_ada_mod as port
import re6_mod_tools as toolkit

PREFIX = b"data\\chara\\pl\\pl0600\\"
EXTENSIONS = {port.MODEL: "mod", port.TEXTURE: "tex", 0x2749C8A8: "mrl", 0x535D969F: "ctc"}
VARIANTS = (("ada", "pl06a0", 5), ("qipao", "pl06b0", 7))


def collect(source, namespace, expected_count):
    report = json.loads((source / "report.json").read_text(encoding="utf-8"))
    hashes = {e["name"]: e["sha256"] for e in report["archives"]}
    archives = sorted((source / "romfs/nativeNXx64/arc/NX").glob("*.arc"))
    if len(archives) != expected_count or set(hashes) != {p.name for p in archives}:
        raise ValueError("Unexpected accepted archive set")
    for archive in archives:
        if toolkit.digest(archive) != hashes[archive.name]:
            raise ValueError(f"Archive no longer matches conversion report: {archive.name}")
    resources = {}
    replacement = PREFIX.replace(b"pl0600", namespace.encode("ascii"))
    for archive in archives:
        if archive.name.startswith("Menu"):
            continue  # Runtime resources use the campaign copy.
        for raw, kind, _, _, payload in port.arc_read(archive):
            name = raw.split(b"\0")[0]
            if not name.startswith(PREFIX):
                continue
            if kind not in EXTENSIONS:
                raise ValueError(f"Unknown character resource class: {kind:#x}")
            renamed = replacement + name[len(PREFIX):]
            relative = PurePosixPath(renamed.decode("ascii").replace("\\", "/") + "." + EXTENSIONS[kind])
            if relative.is_absolute() or any(part in ("..", ".") or ":" in part for part in relative.parts):
                raise ValueError("Unsafe resource path")
            # Only MRLs contain external texture paths in these accepted character resources.
            # Equal-length namespace strings preserve all binary offsets and field sizes.
            rewritten = payload.replace(PREFIX, replacement) if kind == 0x2749C8A8 else payload
            if relative in resources and resources[relative] != rewritten:
                raise ValueError(f"Conflicting campaign resource: {relative}")
            resources[relative] = rewritten
    body = PurePosixPath(f"data/chara/pl/{namespace}/model/pl0600.mod")
    if body not in resources:
        raise ValueError("Character body is absent")
    for relative, payload in resources.items():
        if relative.suffix != ".mrl":
            continue
        for match in re.finditer(re.escape(replacement) + rb"[ -~]+\x00", payload):
            texture = PurePosixPath(match.group()[:-1].decode("ascii").replace("\\", "/") + ".tex")
            if texture not in resources:
                raise ValueError(f"Aliased material texture is absent: {texture}")
    return resources


def prepare(sources, output):
    output = toolkit.external(output)
    if output.exists():
        raise FileExistsError(f"Runtime output already exists: {output}")
    checked = [(key, collect(sources[key], namespace, count)) for key, namespace, count in VARIANTS]
    output.mkdir(parents=True)
    entries = {}
    for key, resources in checked:
        for relative, payload in resources.items():
            destination = output / "romfs/nativeNXx64" / str(relative)
            destination.parent.mkdir(parents=True, exist_ok=True)
            with destination.open("xb") as stream:
                stream.write(payload)
            entries[destination.relative_to(output).as_posix()] = hashlib.sha256(payload).hexdigest()
    (output / "mod.json").write_text(json.dumps({"name": "Ada runtime resources (experimental)",
        "version": "1", "enabled": True, "order": 20, "kind": "files"}, indent=2) + "\n", encoding="utf-8")
    (output / "runtime-assets.json").write_text(json.dumps({"schema_version": 1,
        "title_id": "01002A000CD48000", "device_verified": False,
        "files_sha256": entries}, indent=2) + "\n", encoding="utf-8")
    print(f"Exported {len(entries)} experimental runtime resources: {output}")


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

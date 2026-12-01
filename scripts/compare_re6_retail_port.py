#!/usr/bin/env python3
"""Convert original RE6 PC resources and compare them with original Switch data.

Uses the same conversion functions as port_re6_ada_mod.py. Writes a new report
and comparison images; never changes the inputs or installs anything.
Compression differences are measured, not treated as byte equality failures.
"""
from __future__ import annotations

import argparse
import io
import json
from pathlib import Path
import struct
import sys

import port_re6_ada_mod as port


def decode(data):
    from PIL import Image
    info, levels = port.switch_tex_linear(data)
    # Decode raw BC3 channels without applying a display colour transform.
    dxgi = {0x19: 80, 0x1F: 83, 0x2B: 77}[info["format"]]
    dds = port.dds_header(info["width"], info["height"], info["mips"], dxgi)
    return Image.open(io.BytesIO(dds + b"".join(levels))).convert("RGBA")


def compare_images(converted, target):
    import numpy as np
    a = np.asarray(converted, dtype=float)
    b = np.asarray(target, dtype=float)
    if a.shape != b.shape:
        raise ValueError("Decoded dimensions differ")
    correlation = []
    for i in range(4):
        x, y = a[:, :, i].ravel(), b[:, :, i].ravel()
        correlation.append(float(np.corrcoef(x, y)[0, 1]) if x.std() and y.std() else None)
    return {"mae_rgba": np.abs(a - b).mean((0, 1)).tolist(),
            "bias_rgba": (a - b).mean((0, 1)).tolist(),
            "correlation_rgba": correlation}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--pc-original", type=Path, required=True)
    p.add_argument("--switch-romfs", type=Path, required=True)
    p.add_argument("--model-editor", type=Path, default=port.MODEL_EDITOR_ROOT)
    p.add_argument("--texconv", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True, help="New, non-existing directory")
    p.add_argument("--archive", default="uPlTex0600_0.arc", choices=[f"uPlTex0600_{i}.arc" for i in range(3)])
    args = p.parse_args()
    if args.out.exists():
        p.error("Output already exists; choose a new directory")
    sys.path.insert(0, str(args.model_editor.resolve()))
    source = args.pc_original / "nativePC/arc/DX9"
    target = args.switch_romfs / "nativeNXx64/arc/NX"
    pc_entries = port.arc_read(source / args.archive)
    nx_entries = port.arc_read(target / args.archive)
    nx_map = {(e[0], e[1]): e[4] for e in nx_entries}
    report = {"archive": args.archive, "pc_sha256": port.sha((source / args.archive).read_bytes()),
              "switch_sha256": port.sha((target / args.archive).read_bytes()),
              "textures": [], "models": [], "device_verified": False}
    for entry in pc_entries:
        name, kind, _, _, data = entry
        if kind != port.TEXTURE:
            continue
        path = name.split(b"\0")[0].decode("ascii")
        row = {"path": path}
        report["textures"].append(row)
        template = nx_map.get((name, kind))
        if template is None:
            row["status"] = "missing-target"
            continue
        info = port.tex_info(template)
        if (info["format"] not in (0x19, 0x1F, 0x2B) or info["images"] != 1
                or not info["width"] or not info["height"]
                or info["width"] & (info["width"] - 1) or info["height"] & (info["height"] - 1)):
            row.update(status="unsupported-target", target=info)
            continue
        work = args.out / "encoding" / str(len(report["textures"]))
        converted, details = port.texture_to_switch(data, template, args.texconv, work)
        a, b = decode(converted), decode(template)
        row.update(status="compared", **compare_images(a, b), details=details,
                   pc_sha256=port.sha(data), switch_sha256=port.sha(template),
                   converted_sha256=port.sha(converted))
        a.save(work / "converted-raw.png")
        b.save(work / "switch-raw.png")
        print(f"{path}: MAE {row['mae_rgba']}; bias {row['bias_rgba']}")
    for name in ("MenuAda.arc", "uPl06AdaA.arc"):
        pc = port.resource(port.arc_read(source / name), port.BODY, port.MODEL)
        nx = port.resource(port.arc_read(target / name), port.BODY, port.MODEL)
        converted, details = port.model_to_switch(pc, nx)
        ca, na = (struct.unpack_from("<7Q", d, 0x28) for d in (converted, nx))
        sections = {}
        for i, label in enumerate(("skeleton", "groups", "materials", "meshes-and-bounds", "vertices", "indices")):
            a, b = converted[ca[i]:ca[i + 1]], nx[na[i]:na[i + 1]]
            sections[label] = {"converted_size": len(a), "switch_size": len(b), "byte_equal": a == b}
        report["models"].append({"archive": name, "details": details,
                                 "converted_sha256": port.sha(converted), "switch_sha256": port.sha(nx),
                                 "sections": sections})
    port.write_new(args.out / "report.json", (json.dumps(report, indent=2) + "\n").encode())
    print(f"Wrote retail comparison; device validation remains separate: {args.out}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ImportError, struct.error) as e:
        sys.exit(f"[RED] {e}")

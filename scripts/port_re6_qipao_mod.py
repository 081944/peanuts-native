#!/usr/bin/env python3
"""Build an isolated QiPaoBai overlay using the native Switch Ada dress assets.

Uses the retail Omake00 skeleton, materials and chain physics rather than
converting PC material bytecode. Model/texture conversion comes from the Ada
porter. Requires the owner's original Switch resources and external tools.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib

import port_re6_ada_mod as port

MRL, CTC = 0x2749C8A8, 0x535D969F
PREFIX = port.BODY.rsplit("\\", 1)[0] + "\\"


def entry_key(entry):
    return entry[0].split(b"\0")[0].decode("ascii").lower(), entry[1]


def merge_archive(original, updates, resource_names=None):
    """Replace explicit resources and append dependencies; retain unrelated streams."""
    keys = {entry_key(e) for e in original}
    replacements = {key: data for key, data in updates.items() if key in keys}
    merged = list(original)
    for (path, kind), data in updates.items():
        if (path, kind) in keys:
            continue
        # Dictionary lookup is case-folded, but the engine's resource IDs are
        # generated from the archive spelling. Keep native suffixes such as _BM.
        spelling = (resource_names or {}).get((path, kind), path)
        if spelling.lower() != path:
            raise ValueError("Resource spelling names a different lookup key")
        name = spelling.encode("ascii")
        if len(name) > 63:
            raise ValueError("Resource path exceeds ARC name field")
        merged.append((name.ljust(64, b"\0"), kind, 0x40000000 | len(data), zlib.compress(data, 9), data))
    return port.arc_replace(merged, replacements)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("pc-mod", "switch-romfs", "texconv", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--model-editor", type=Path, default=port.MODEL_EDITOR_ROOT)
    args = parser.parse_args()
    if args.out.exists():
        parser.error("Output already exists; choose a new directory")
    sys.path.insert(0, str(args.model_editor.resolve()))
    pc = args.pc_mod / "nativePC/arc/DX9"
    nx = args.switch_romfs / "nativeNXx64/arc/NX"
    native_body = port.arc_read(nx / "uPl06AdaOmake00.arc")
    source_body = port.arc_read(pc / "uPl06AdaA.arc")
    dress = PREFIX + "pl0690"
    model, details = port.model_to_switch(port.resource(source_body, port.BODY, port.MODEL),
                                         port.resource(native_body, dress, port.MODEL))
    native_chain = port.resource(native_body, dress, CTC)
    if port.resource(source_body, port.BODY, CTC) != native_chain:
        raise ValueError("PC chain physics differ from the native dress; explicit conversion required")
    native_mrl = port.resource(native_body, dress, MRL)
    report = {"stage": "native-dress-model-and-textures", "device_verified": False,
              "body_model": details, "native_chain_byte_equal": True,
              "textures": [], "hand_models": {}, "archives": [], "inputs": {}}
    textures = {}
    resource_names = {}
    source_textures = port.arc_read(pc / "uPlTex0600_0.arc")
    for entry in native_body:
        path, kind = entry_key(entry)
        if kind != port.TEXTURE or not (path.startswith((PREFIX + "pl0690").lower())
                or path in {r"data\chara\textures\pl_vtf", r"data\chara\textures\pl_cloth0_dm",
                            r"data\chara\textures\bh_antique_bm", r"data\chara\textures\pl_blood_bm"}):
            continue
        native = entry[4]
        resource_names[path, kind] = entry[0].split(b"\0")[0].decode("ascii")
        info = port.tex_info(native)
        if info["format"] in (0x19, 0x1F, 0x2B) and info["images"] == 1:
            converted, meta = port.texture_to_switch(port.resource(source_textures, path, kind), native,
                                                    args.texconv, args.out / "encoding" / str(len(textures)))
            report["textures"].append({"path": path, "source": "converted-pc", **meta,
                                        "sha256": port.sha(converted)})
        else:
            # Reuse native dress deformation/lookup/cube resources unchanged.
            converted = native
            report["textures"].append({"path": path, "source": "native-switch-dress", **info,
                                        "sha256": port.sha(native)})
        textures[path, kind] = converted
    if len(textures) != 14:
        raise ValueError("Unexpected native dress texture dependency set")
    hands = {}
    for side, number in (("Right", "1"), ("Left", "2")):
        native = port.arc_read(nx / f"uPl06Hand{side}AdaOmake00.arc")
        source = port.arc_read(pc / f"uPl06Hand{side}AdaA.arc")
        native_path, source_path = PREFIX + "pl069" + number, PREFIX + "pl060" + number
        converted, meta = port.model_to_switch(port.resource(source, source_path, port.MODEL),
                                               port.resource(native, native_path, port.MODEL))
        hands[number] = converted, port.resource(native, native_path, MRL)
        report["hand_models"][side] = meta
        report["inputs"][f"native-hand-{side}"] = port.sha((nx / f"uPl06Hand{side}AdaOmake00.arc").read_bytes())
    for name in ("MenuAda.arc", "uPl06AdaA.arc", "uPl06HandLeftAdaA.arc", "uPl06HandRightAdaA.arc",
                 "uPlTex0600_0.arc", "uPlTex0600_1.arc", "uPlTex0600_2.arc"):
        original = port.arc_read(nx / name)
        updates = dict(textures)
        if name.startswith("uPlTex"):
            index = name.removesuffix(".arc")[-1]
            updates[(PREFIX + "pl0600_" + index).lower(), MRL] = native_mrl
            for number, (_, material) in hands.items():
                updates[(PREFIX + "pl060" + number + "_" + index).lower(), MRL] = material
        else:
            if name in ("MenuAda.arc", "uPl06AdaA.arc"):
                updates[port.BODY.lower(), port.MODEL] = model
                updates[port.BODY.lower(), MRL] = native_mrl
                updates[port.BODY.lower(), CTC] = native_chain
            for number, (hand_model, material) in hands.items():
                if name == "MenuAda.arc" or ("Right" if number == "1" else "Left") in name:
                    updates[(PREFIX + "pl060" + number).lower(), port.MODEL] = hand_model
                    updates[(PREFIX + "pl060" + number).lower(), MRL] = material
        result = merge_archive(original, updates, resource_names)
        dest = args.out / "romfs/nativeNXx64/arc/NX" / name
        port.write_new(dest, result)
        checked = port.arc_read(dest)
        by_key = {entry_key(e): e for e in checked}
        for entry in original:
            if entry_key(entry) not in updates and entry != by_key[entry_key(entry)]:
                raise ValueError("Unrelated Switch resource changed")
        for key, value in updates.items():
            if by_key[key][4] != value:
                raise ValueError("Written resource differs from requested payload")
        report["archives"].append({"name": name, "sha256": port.sha(result), "updates": len(updates),
                                    "additions": len(checked) - len(original)})
        report["inputs"][name] = port.sha((nx / name).read_bytes())
    report["inputs"]["native-dress"] = port.sha((nx / "uPl06AdaOmake00.arc").read_bytes())
    port.write_new(args.out / "report.json", (json.dumps(report, indent=2) + "\n").encode())
    print(f"Wrote QiPaoBai overlay to {args.out}; device validation is still required.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ImportError, struct.error, zlib.error, subprocess.CalledProcessError) as e:
        sys.exit(f"[RED] {e}")

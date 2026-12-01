#!/usr/bin/env python3
"""Compare generated RE6 texture mips with the repository's independent C decoder."""
from __future__ import annotations

import argparse
import ctypes as c
import hashlib
import json
from pathlib import Path
import struct
import sys

import port_re6_ada_mod as port


class TextureDesc(c.Structure):
    _fields_ = [(name, c.c_int) for name in ("target", "format", "flags", "samples")] + [
        (name, c.c_uint32) for name in ("width", "height", "depth", "levels", "stride")] + [
        ("pkg_block_h", c.c_int)]


def decoder(path):
    lib = c.CDLL(str(path.resolve()))
    lib.nvn_tex_level_offset.argtypes = [c.POINTER(TextureDesc), c.c_uint]
    lib.nvn_tex_level_offset.restype = c.c_uint64
    lib.nvn_deswizzle.argtypes = [c.POINTER(TextureDesc), c.c_uint, c.c_uint,
                                c.c_void_p, c.c_void_p, c.c_size_t]
    lib.nvn_deswizzle.restype = c.c_int
    return lib


def validate_texture(data, lib):
    info, levels = port.switch_tex_linear(data)
    w, h = info["width"], info["height"]
    bh = min(16, 1 << (max(1, (max(1, h // 4) + 7) // 8) - 1).bit_length())
    desc = TextureDesc(1, {0x19: 0x49, 0x1F: 0x4B, 0x2B: 0x48}[info["format"]],
                       0, 1, w, h, 1, info["mips"], 0, bh.bit_length())
    offsets = struct.unpack_from(f"<{info['mips']}I", data, 20)
    payload = data[20 + 4 * info["mips"]:]
    storage = c.create_string_buffer(payload)
    for level, expected in enumerate(levels):
        if lib.nvn_tex_level_offset(c.byref(desc), level) != offsets[level]:
            raise ValueError(f"Independent decoder mip offset differs at level {level}")
        out = c.create_string_buffer(len(expected))
        pitch = max(1, (max(1, w >> level) + 3) // 4) * (8 if info["format"] == 0x19 else 16)
        if lib.nvn_deswizzle(c.byref(desc), level, 0, storage, out, pitch):
            raise ValueError(f"Independent decoder refused level {level}")
        if out.raw != expected:
            raise ValueError(f"Independent decoder bytes differ at level {level}")
    return len(levels)


def validate(output, switch_romfs, library):
    lib = decoder(library)
    arcs = sorted((output / "romfs/nativeNXx64/arc/NX").glob("*.arc"))
    if not arcs:
        raise ValueError("No generated ARC files found")
    rows, skipped, checked, mips = [], [], 0, 0
    for archive in arcs:
        originals = port.arc_read(switch_romfs / "nativeNXx64/arc/NX" / archive.name)
        original_map = {(e[0], e[1]): e[4] for e in originals}
        changed = 0
        for name, kind, _, _, data in port.arc_read(archive):
            if kind != port.TEXTURE or original_map.get((name, kind)) == data:
                continue
            resource = name.split(b"\0")[0].decode("ascii")
            info = port.tex_info(data)
            if (info["version"] != 0xA1 or info["format"] not in (0x19, 0x1F, 0x2B)
                    or info["images"] != 1 or not info["width"] or not info["height"]
                    or info["width"] & (info["width"] - 1) or info["height"] & (info["height"] - 1)):
                skipped.append({"archive": archive.name, "resource": resource, "texture": info})
                continue
            mips += validate_texture(data, lib)
            checked += 1
            changed += 1
        rows.append({"archive": archive.name, "sha256": port.sha(archive.read_bytes()),
                     "checked_textures": changed})
    if not checked:
        raise ValueError("No changed textures supported by the ordinary 2D decoder")
    return {"schema_version": 1, "match": True, "mip_checks": mips,
            "texture_checks": checked, "archives": rows, "unsupported_textures": skipped,
            "native_library_sha256": hashlib.sha256(library.read_bytes()).hexdigest(),
            "device_verified": False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--switch-romfs", type=Path, required=True)
    parser.add_argument("--native-library", type=Path, required=True)
    args = parser.parse_args()
    report = args.output / "layout-validation.json"
    if report.exists():
        parser.error("Validation report already exists; it is never overwritten")
    result = validate(args.output, args.switch_romfs, args.native_library)
    port.write_new(report, (json.dumps(result, indent=2) + "\n").encode("utf-8"))
    print(f"Independent decoder: {result['mip_checks']} mips match; {len(result['unsupported_textures'])} unsupported textures listed")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, struct.error) as error:
        sys.exit(f"[RED] {error}")

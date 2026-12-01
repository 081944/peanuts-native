#!/usr/bin/env python3
"""Port the tested RE6 Ada PC resource deltas onto original Switch ARC files.

Requires the external RE6 Model Editor source (GPL-3.0-or-later) for its
MOD 211 parser and vertex layout table; no third-party code is vendored.
Writes new files only. Original game archives and saves are never modified.
"""
from __future__ import annotations

import argparse
import hashlib
import importlib
import json
import io
from pathlib import Path
import struct
import subprocess
import sys
import zlib


MODEL = 0x58A15856
TEXTURE = 0x241F5DEB
BODY = r"data\chara\pl\pl0600\model\pl0600"
MODEL_EDITOR_ROOT = Path(__file__).resolve().parents[1] / "dm/games/01002A000CD48000/mod_port/vendor/re6-model-editor"


def tex_info(data):
    if data[:4] != b"TEX\0" or len(data) < 20:
        raise ValueError("Not a TEX file")
    bits = int.from_bytes(data[4:16], "little")
    return {"version": data[4], "width": (bits >> 38) & 8191,
            "height": (bits >> 51) & 8191, "mips": (bits >> 32) & 63,
            "images": (bits >> 64) & 255, "format": data[13]}


def dds_header(width, height, mips, dxgi):
    header = bytearray(148)
    header[:4] = b"DDS "
    struct.pack_into("<7I", header, 4, 124, 0xA1007, height, width, 0, 0, mips)
    struct.pack_into("<II4s", header, 76, 32, 4, b"DX10")
    struct.pack_into("<I", header, 108, 0x401008)
    struct.pack_into("<5I", header, 128, dxgi, 3, 0, 1, 0)
    return bytes(header)


def block_addresses(width, height, bpb, base_height):
    """Tegra X1 GOB addressing; see dm/gfx/tex/nvn_deswizzle.c.

    Restricted to the power-of-two, ordinary 2D textures used by this mod.
    The target TEX's offsets/sizes are checked separately, never inferred away.
    """
    import numpy as np
    rows = max(1, (height + 3) // 4)
    row_bytes = max(1, (width + 3) // 4) * bpb
    bh = min(base_height, 1 << (max(1, (rows + 7) // 8) - 1).bit_length())
    x = np.arange(row_bytes, dtype=np.int64)[None, :]
    y = np.arange(rows, dtype=np.int64)[:, None]
    gobs = (row_bytes + 63) // 64
    return ((y // (8 * bh)) * gobs * 512 * bh + (x // 64) * 512 * bh
            + (y % (8 * bh) // 8) * 512 + (x % 64 // 32) * 256
            + (y % 8 // 2) * 64 + (x % 32 // 16) * 32
            + (y % 2) * 16 + x % 16)


def switch_tex_linear(data):
    import numpy as np
    info = tex_info(data)
    w, h, mips, fmt = (info[k] for k in ("width", "height", "mips", "format"))
    if info["version"] != 0xA1 or info["images"] != 1 or not w or not h or w & (w - 1) or h & (h - 1):
        raise ValueError("Expected single-image, power-of-two Switch TEX 0xA1")
    if fmt not in (0x19, 0x1F, 0x2B):
        raise ValueError(f"Unsupported target TEX format {fmt:#x}")
    bpb = 8 if fmt == 0x19 else 16
    offsets = struct.unpack_from(f"<{mips}I", data, 20)
    start = 20 + 4 * mips
    if struct.unpack_from("<I", data, 16)[0] != len(data) - start or not offsets or offsets[0] != 0:
        raise ValueError("Unexpected Switch TEX storage size")
    base_bh = min(16, 1 << (max(1, (max(1, h // 4) + 7) // 8) - 1).bit_length())
    levels = []
    for level, offset in enumerate(offsets):
        end = offsets[level + 1] if level + 1 < mips else len(data) - start
        addr = block_addresses(max(1, w >> level), max(1, h >> level), bpb, base_bh)
        if end <= offset or int(addr.max()) >= end - offset:
            raise ValueError("Mip address exceeds target storage span")
        raw = np.frombuffer(data, np.uint8, end - offset, start + offset)
        levels.append(raw[addr].tobytes())
    return info, levels


def pack_yuva(image):
    """Pack RE6 Switch base colour as Cr, opacity, Cb, luma in BC3 RGBA.

    The TEX format describes BC3 storage, not the shader's colour encoding.
    Retail PC/NX pairs distinguish this from an ordinary RGB base map. The
    original Switch fragment shaders subtract 0.482353 from both chroma
    components (123/255), rather than the usual JPEG centre of 128/255.
    """
    import numpy as np
    from PIL import Image
    rgba = np.asarray(image.convert("RGBA"), dtype=np.float64)
    r, g, b, a = (rgba[:, :, i] for i in range(4))
    y = 0.299 * r + 0.587 * g + 0.114 * b
    cr = 123.0 + 0.5 * r - 0.418688 * g - 0.081312 * b
    cb = 123.0 - 0.168736 * r - 0.331264 * g + 0.5 * b
    packed = np.stack((cr, a, cb, y), axis=-1)
    return Image.fromarray(np.clip(np.rint(packed), 0, 255).astype(np.uint8))


def texture_to_switch(pc, target, texconv, work):
    """Keep target dimensions/layout; DirectXTex encodes each required BC format."""
    from PIL import Image
    import numpy as np
    codec = importlib.import_module("re6_model_editor.core.tex")
    info, original_levels = switch_tex_linear(target)
    image = Image.open(io.BytesIO(codec.to_dds(pc))).convert("RGBA")
    r, g, b, a = image.split()
    fmt = info["format"]
    if fmt == 0x1F:
        # PC DXT5nm stores normal X in alpha and Y in green; Switch uses BC5 RG.
        image = Image.merge("RGBA", (a, g, Image.new("L", image.size, 0), Image.new("L", image.size, 255)))
    elif fmt == 0x19:
        # Retail PC/NX pair comparison identifies green as the mask channel.
        image = Image.merge("RGBA", (g, g, g, Image.new("L", image.size, 255)))
    elif fmt == 0x2B:
        image = pack_yuva(image)
    work.mkdir(parents=True, exist_ok=False)
    png = work / "input.png"
    image.save(png)
    # These are packed shader inputs, including the YUV base map. Requesting
    # sRGB output makes texconv gamma-encode the packed channels a second time.
    # Encode raw BC3 values; the target TEX header retains its original format.
    dxgi = {0x19: 80, 0x1F: 83, 0x2B: 77}[fmt]
    format_name = {0x19: "BC4_UNORM", 0x1F: "BC5_UNORM", 0x2B: "BC3_UNORM"}[fmt]
    # The alpha component carries luma, not opacity, in the packed base map.
    # Filtering must never use it to premultiply the chroma components.
    cmd = [str(texconv), "-nologo", "-sepalpha", "-f", format_name, "-w", str(info["width"]), "-h", str(info["height"]),
           "-m", str(info["mips"]), "-dx10", "-o", str(work), str(png)]
    subprocess.run(cmd, check=True, capture_output=True)
    dds = (work / "input.dds").read_bytes()
    if dds[:4] != b"DDS " or dds[84:88] != b"DX10" or struct.unpack_from("<I", dds, 128)[0] != dxgi:
        raise ValueError("Unexpected DirectXTex DDS output")
    if (struct.unpack_from("<I", dds, 16)[0], struct.unpack_from("<I", dds, 12)[0], struct.unpack_from("<I", dds, 28)[0]) != (info["width"], info["height"], info["mips"]):
        raise ValueError("DirectXTex output dimensions/mips differ")
    out = bytearray(target)
    start = 20 + 4 * info["mips"]
    offsets = struct.unpack_from(f"<{info['mips']}I", target, 20)
    out[start:] = bytes(len(out) - start)
    pos = 148
    bpb = 8 if fmt == 0x19 else 16
    base_bh = min(16, 1 << (max(1, (info["height"] // 4 + 7) // 8) - 1).bit_length())
    expected = []
    for level, original in enumerate(original_levels):
        raw = dds[pos:pos + len(original)]
        if len(raw) != len(original):
            raise ValueError("Truncated encoded mip chain")
        addr = block_addresses(max(1, info["width"] >> level), max(1, info["height"] >> level), bpb, base_bh)
        tiled = np.frombuffer(out, np.uint8, offset=start + offsets[level])
        tiled[addr.ravel()] = np.frombuffer(raw, np.uint8)
        pos += len(raw)
        expected.append(raw)
    if pos != len(dds) or switch_tex_linear(out)[1] != expected:
        raise ValueError("Switch TEX reverse decode differs from DirectXTex mips")
    return bytes(out), {**info, "encoder": sha(texconv.read_bytes()),
                        "encoding": format_name, "colour_channels": "Cr,A,Cb,Y" if fmt == 0x2B else "raw",
                        "mip_sha256": [sha(v) for v in expected]}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def arc_read(path):
    data = path.read_bytes()
    if data[:4] != b"ARC\0" or struct.unpack_from("<H", data, 4)[0] != 7:
        raise ValueError(f"Expected unwrapped RE6 ARC v7: {path}")
    count = struct.unpack_from("<H", data, 6)[0]
    if 8 + count * 80 > len(data):
        raise ValueError(f"Truncated archive table: {path}")
    entries = []
    for i in range(count):
        raw, kind, size, flags, offset = struct.unpack_from("<64s4I", data, 8 + 80 * i)
        if offset < 8 + count * 80 or offset + size > len(data):
            raise ValueError(f"Invalid ARC span: {path}, entry {i}")
        stream = data[offset:offset + size]
        payload = zlib.decompress(stream)
        if len(payload) != flags & 0x1FFFFFFF:
            raise ValueError(f"Invalid ARC inflated size: {path}, entry {i}")
        entries.append((raw, kind, flags, stream, payload))
    keys = [(e[0].split(b"\0")[0].lower(), e[1]) for e in entries]
    if len(set(keys)) != len(keys):
        raise ValueError(f"Duplicate resource keys: {path}")
    return entries


def resource(entries, name, kind):
    found = [e[4] for e in entries if e[1] == kind and e[0].split(b"\0")[0].decode("ascii").lower() == name.lower()]
    if len(found) != 1:
        raise ValueError(f"Expected exactly one {name}, class {kind:#x}")
    return found[0]


def arc_replace(entries, replacements):
    count = len(entries)
    offset = (8 + count * 80 + 0x7FFF) & ~0x7FFF
    table, streams, used = bytearray(), [], set()
    for name, kind, flags, stream, payload in entries:
        key = (name.split(b"\0")[0].decode("ascii").lower(), kind)
        if key in replacements:
            payload = replacements[key]
            stream = zlib.compress(payload, 9)
            flags = (flags & 0xE0000000) | len(payload)
            used.add(key)
        table += struct.pack("<64s4I", name, kind, len(stream), flags, offset)
        streams.append(stream)
        offset += len(stream)
    if used != replacements.keys():
        raise ValueError(f"Replacement has no target entry: {replacements.keys() - used}")
    return struct.pack("<4sHH", b"ARC\0", 7, count) + table + bytes(((8 + count * 80 + 0x7FFF) & ~0x7FFF) - 8 - len(table)) + b"".join(streams)


def model_to_switch(pc, target, signed_vectors=True):
    mod211 = importlib.import_module("re6_model_editor.core.mod211")
    layouts = importlib.import_module("re6_model_editor.core.vertex").FORMATS
    import numpy as np
    model = mod211.Mod211.parse(pc)
    if target[:6] != b"MOD\0\xd3\0":
        raise ValueError("Expected Switch MOD 211 template")
    nb, nm, nt = struct.unpack_from("<3H", target, 6)
    old = struct.unpack_from("<7Q", target, 0x28)
    if nb != model.boneCount or old[0] != 0xA4 or old[3] - old[2] != nt * 128:
        raise ValueError("Unsupported Switch skeleton/header/material layout")
    names = [target[old[2] + i * 128:old[2] + (i + 1) * 128] for i in range(nt)]
    by_hash = {(~zlib.crc32(n.split(b"\0")[0])) & 0xFFFFFFFF: n for n in names}
    if any(h not in by_hash for h in model.materials):
        raise ValueError("PC model adds materials absent from the Switch template")
    skeleton = model.bones + model.lmat.astype("<f4").tobytes() + model.amat.astype("<f4").tobytes() + model.remap
    target_skeleton = target[old[0]:old[1]]
    # Retail PC/NX skeletons differ by float rounding in bone lengths/matrices.
    # Verify identities and transforms, then keep the target's exact skeleton.
    bones_size = nb * 24
    for i in range(nb):
        at = i * 24
        if skeleton[at:at + 4] != target_skeleton[at:at + 4]:
            raise ValueError("Bone identities differ; explicit retargeting required")
        a = np.frombuffer(skeleton, "<f4", 5, at + 4)
        b = np.frombuffer(target_skeleton, "<f4", 5, at + 4)
        if not np.allclose(a, b, rtol=1e-6, atol=1e-5):
            raise ValueError("Bone transforms differ; explicit retargeting required")
    if not np.allclose(np.frombuffer(skeleton, "<f4", nb * 32, bones_size),
                       np.frombuffer(target_skeleton, "<f4", nb * 32, bones_size), rtol=1e-6, atol=1e-5):
        raise ValueError("Bind matrices differ; explicit retargeting required")
    if skeleton[-256:] != target_skeleton[-256:]:
        raise ValueError("Bone remap differs; explicit retargeting required")
    skeleton = target_skeleton
    vertices = bytearray(model.vertices)
    touched = set()
    for m in model.meshes:
        f = layouts.get(m.blocktype)
        if f is None or f.stride != m.blockSize or f.pos != "s16":
            raise ValueError(f"Unverified vertex layout {m.blocktype:#x}")
        start = m.vertexOffset + (m.vertexSub + m.vertexBase) * m.blockSize
        end = start + m.vertexCount * m.blockSize
        if end > len(vertices):
            raise ValueError("Mesh vertices exceed vertex buffer")
        for offset in (f.nrm, f.tan):
            if offset is None:
                continue
            for i in range(m.vertexCount):
                at = start + i * m.blockSize + offset
                if at in touched:
                    continue
                touched.add(at)
                if signed_vectors:
                    # PC UNORM8 vectors encode [-1,1] with a 127.5 bias.
                    # Switch vertex declarations use SNORM8 for these fields.
                    for j in range(4):
                        value = round((vertices[at + j] / 255.0 * 2.0 - 1.0) * 127.0)
                        vertices[at + j] = value & 255
    materials = b"".join(by_hash[h] for h in model.materials)
    meshes = b"".join(m.pack()[:44] + bytes(12) for m in model.meshes)
    boxes = struct.pack("<I", len(model.bboxes)) + b"".join(model.bboxes)
    groups = model.groups
    bo = 0xA4
    go = bo + len(skeleton)
    mo = go + len(groups)
    me = mo + len(materials)
    vo = me + len(meshes) + len(boxes)
    fo = vo + len(vertices)
    indices = model.faces.astype("<u2").tobytes()
    tail = fo + len(indices)
    pad = (-tail) % 4
    tail += pad
    head = bytearray(target[:bo])
    head[:0x24] = pc[:0x24]
    struct.pack_into("<7Q", head, 0x28, bo, go, mo, me, vo, fo, tail)
    head[0x60:0xA0] = pc[0x40:0x80]
    result = bytes(head) + skeleton + groups + materials + meshes + boxes + vertices + indices + bytes(pad) + model.trailer
    if len(result) < tail or len(meshes) != len(model.meshes) * 56:
        raise ValueError("Internal model size mismatch")
    # Geometry, UVs, weights and skeleton stay byte exact; only vector fields change.
    return result, {"meshes": len(model.meshes), "materials": [n.split(b"\0")[0].decode() for n in (by_hash[h] for h in model.materials)], "vector_fields": len(touched), "signed_vectors": signed_vectors}


def write_new(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as f:
        f.write(data)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--pc-mod", type=Path, required=True, help="PC mod root containing nativePC")
    p.add_argument("--switch-romfs", type=Path, required=True)
    p.add_argument("--model-editor", type=Path, default=MODEL_EDITOR_ROOT, help="Model Editor source root (default: pinned in-repository core)")
    p.add_argument("--out", type=Path, required=True, help="New, non-existing output directory")
    p.add_argument("--keep-pc-vectors", action="store_true", help="Diagnostic control: retain PC vector bytes")
    p.add_argument("--with-textures", action="store_true", help="Also port the three changed shirt textures per archive")
    p.add_argument("--pc-original", type=Path, help="Original PC root containing nativePC; required with textures")
    p.add_argument("--texconv", type=Path, help="Official Microsoft DirectXTex texconv executable")
    args = p.parse_args()
    if args.out.exists():
        p.error("Output already exists; choose a new directory")
    if args.with_textures and (not args.pc_original or not args.texconv or not args.texconv.is_file()):
        p.error("--with-textures requires --pc-original and --texconv")
    sys.path.insert(0, str(args.model_editor.resolve()))
    source = args.pc_mod / "nativePC/arc/DX9"
    target = args.switch_romfs / "nativeNXx64/arc/NX"
    pc = resource(arc_read(source / "uPl06AdaA.arc"), BODY, MODEL)
    report = {"stage": "model-only", "inputs": {}, "archives": [], "device_verified": False}
    for name in ("MenuAda.arc", "uPl06AdaA.arc"):
        entries = arc_read(target / name)
        original = resource(entries, BODY, MODEL)
        converted, details = model_to_switch(pc, original, not args.keep_pc_vectors)
        key = (BODY.lower(), MODEL)
        result = arc_replace(entries, {key: converted})
        dest = args.out / "romfs/nativeNXx64/arc/NX" / name
        write_new(dest, result)
        checked = arc_read(dest)
        for before, after in zip(entries, checked):
            changed = (before[0].split(b"\0")[0].decode().lower(), before[1]) == key
            if before[:3] != after[:3] and not changed:
                raise ValueError("Unrelated entry metadata changed")
            if not changed and before[3:] != after[3:]:
                raise ValueError("Unrelated compressed stream changed")
        report["archives"].append({"name": name, "sha256": sha(result), "model_sha256": sha(converted), **details})
        report["inputs"][name] = sha((target / name).read_bytes())
    report["inputs"]["pc_model"] = sha(pc)
    if args.with_textures:
        report["stage"] = "model-and-textures"
        cache = {}
        for i in range(3):
            name = f"uPlTex0600_{i}.arc"
            originals = arc_read(args.pc_original / "nativePC/arc/DX9" / name)
            mods = arc_read(source / name)
            original_map = {(e[0], e[1]): e[4] for e in originals}
            entries = arc_read(target / name)
            replacements, changes = {}, []
            if {(e[0], e[1]) for e in mods} != original_map.keys():
                raise ValueError("Texture mod adds/removes resources; this port requires existing materials")
            for entry in mods:
                raw_name, kind, _, _, payload = entry
                if original_map[raw_name, kind] == payload:
                    continue
                path = raw_name.split(b"\0")[0].decode("ascii")
                if kind != TEXTURE or not path.startswith(BODY + "_"):
                    raise ValueError(f"Unexpected non-shirt resource delta: {path}, class {kind:#x}")
                template = resource(entries, path, kind)
                cache_key = (sha(payload), sha(template))
                if cache_key not in cache:
                    cache[cache_key] = texture_to_switch(payload, template, args.texconv,
                                                       args.out / "encoding" / f"texture-{len(cache)}")
                converted, details = cache[cache_key]
                replacements[path.lower(), kind] = converted
                changes.append({"path": path, "pc_sha256": sha(payload), "switch_sha256": sha(converted), **details})
            if len(replacements) != 3:
                raise ValueError(f"Expected three changed textures in {name}; found {len(replacements)}")
            dest = args.out / "romfs/nativeNXx64/arc/NX" / name
            result = arc_replace(entries, replacements)
            write_new(dest, result)
            checked = arc_read(dest)
            for before, after in zip(entries, checked):
                key = (before[0].split(b"\0")[0].decode("ascii").lower(), before[1])
                if key not in replacements and before != after:
                    raise ValueError("Unrelated target texture archive entry changed")
            report["archives"].append({"name": name, "sha256": sha(result), "textures": changes})
            report["inputs"][name] = sha((target / name).read_bytes())
    write_new(args.out / "report.json", (json.dumps(report, indent=2) + "\n").encode())
    print(f"Wrote verified {report['stage']} overlay to {args.out}; device validation is still required.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ImportError, struct.error, zlib.error, subprocess.CalledProcessError) as e:
        sys.exit(f"[RED] {e}")

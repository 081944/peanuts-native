"""Prepare P5R roadmaps from the user's Asian CPK for the compiled Android companion."""
from io import BytesIO
import json
import math
from pathlib import Path
import re
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'gfx/tools'))
import cpk

BUILD = 'd4b150b29a931cd381e2a30318fc299f'
PREFIX = 'BASE/FIELD/PANEL/ROADMAP/'


def parse_table(data):
    if len(data) < 4:
        raise ValueError('truncated ROADMAP.TBL')
    count, = struct.unpack_from('>I', data)
    if count > 64:
        raise ValueError('unexpected ROADMAP.TBL member count')
    offset, parts = 4, {}
    for _ in range(count):
        if offset + 36 > len(data):
            raise ValueError('truncated roadmap member header')
        name = data[offset:offset + 32].split(b'\0', 1)[0].decode('ascii').lower()
        size, = struct.unpack_from('>I', data, offset + 32)
        offset += 36
        if size > len(data) - offset or name in parts:
            raise ValueError('invalid roadmap member extent or duplicate name')
        parts[name] = data[offset:offset + size]
        offset += size
    road, texture = parts.get('roadmap.bin', b''), parts.get('texpack.bin', b'')
    if not road or len(road) % 16 or not texture or len(texture) % 0x48:
        raise ValueError('missing or malformed roadmap/texpack tables')
    groups, inside = [], False
    for offset in range(0, len(texture), 0x48):
        major, minor, layers, scale = struct.unpack_from('<hhIf', texture, offset)
        if major == -1:
            if not inside:
                groups.append(None)
            inside = False
        elif not inside:
            if not 1 <= layers <= 32 or not math.isfinite(scale) or scale <= .01:
                raise ValueError('invalid roadmap texture dimensions or scale')
            groups.append((major, minor, layers, scale / 1.5))
            inside = True
    fields = {}
    for offset in range(0, len(road), 16):
        major, minor, ox, oy, group = struct.unpack_from('<HHhhH', road, offset)
        if group >= len(groups) or groups[group] is None:
            continue
        key = f'{major:03}_{minor:03}'
        if key in fields:
            raise ValueError('duplicate field roadmap')
        fields[key] = dict(ox=ox, oy=oy, texture=groups[group])
    return fields


def build(archive, output):
    from PIL import Image
    archive, output = Path(archive).resolve(), Path(output).resolve()
    if output.exists():
        raise ValueError('output folder already exists')
    all_entries = cpk.files(archive)
    entries = {e[0][len(PREFIX):]: e for e in all_entries if e[0].startswith(PREFIX)}
    localized = 'SC/FIELD/PANEL/ROADMAP/'
    entries.update({e[0][len(localized):]: e for e in all_entries if e[0].startswith(localized)})
    if 'ROADMAP.TBL' not in entries:
        raise ValueError('Asian archive has no Simplified Chinese ROADMAP.TBL')
    fields = parse_table(cpk.read(archive, entries['ROADMAP.TBL']))
    decoded = {}
    # Decode first so a malformed input never leaves a partially usable metadata index.
    for info in fields.values():
        major, minor, layers, _ = info['texture']
        for layer in range(layers):
            name = f'RMAP_{major:03}_{minor}_{layer}.DDS'
            if name in decoded or name not in entries:
                continue
            if not re.fullmatch(r'RMAP_\d+_\d+_\d+\.DDS', name):
                raise ValueError('invalid roadmap image name')
            with Image.open(BytesIO(cpk.read(archive, entries[name]))) as image:
                if image.format != 'DDS' or min(image.size) < 1 or max(image.size) > 4096:
                    raise ValueError('invalid roadmap DDS dimensions')
                rgba = image.convert('RGBA')
                bounds = rgba.getchannel('A').point(lambda a: 255 if a > 24 else 0).getbbox()
                buffer = BytesIO()
                rgba.save(buffer, format='PNG')
                decoded[name] = (buffer.getvalue(), rgba.size, bounds or (0, 0, *rgba.size))
    output.mkdir(parents=True)
    for name, (image, _, _) in decoded.items():
        (output / (name[:-4] + '.png')).write_bytes(image)
    manifest = dict(format=1, build=BUILD, fields={})
    for key, info in sorted(fields.items()):
        major, minor, layers, scale = info['texture']
        images = []
        for layer in range(layers):
            name = f'RMAP_{major:03}_{minor}_{layer}.DDS'
            if name not in decoded:
                images.append(None)
                continue
            _, (w, h), bounds = decoded[name]
            images.append(dict(file=name[:-4] + '.png', width=w, height=h, bounds=bounds))
        manifest['fields'][key] = dict(ox=info['ox'], oy=info['oy'], scale=scale, layers=images)
    (output / 'index.json').write_text(json.dumps(manifest, separators=(',', ':')) + '\n', encoding='utf-8')
    print(f'Prepared {len(decoded)} roadmap images for {len(fields)} fields')
    return manifest

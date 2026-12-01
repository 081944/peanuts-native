"""Build the reviewed P5R expanded-costume resource overlay from user-owned CPKs."""
import hashlib
import json
from pathlib import Path
import re
import struct
import sys

PROFILE = Path(__file__).resolve().parent
sys.path.insert(0, str(PROFILE.parents[1] / 'gfx' / 'tools'))
import cpk

BUILD = 'd4b150b29a931cd381e2a30318fc299f'
KEEP = {
    'BASE/MODEL/CHARACTER/0004/C0004_003_00.GMD',
    'BASE/MODEL/CHARACTER/1009/C1009_001_00.GMD',
    'BASE/MODEL/CHARACTER/1009/C1009_002_00.GMD',
    'BASE/MODEL/CHARACTER/1009/C1009_071_00.GMD',
}


def costumes():
    rows = []
    for line in (PROFILE / 'costumes.inc').read_text(encoding='utf-8').splitlines():
        if not line.startswith('P5R_OUTFIT('):
            continue
        m = re.fullmatch(r'P5R_OUTFIT\((\d+), (\d+), (\d+), (\d+), "([^"]+)"\)', line)
        if not m:
            raise ValueError(f'invalid costume mapping: {line}')
        index, character, source, model = map(int, m.groups()[:4])
        if index != 16 + (model - 150) * 10 + character - 1 or not 286 <= index < 406:
            raise ValueError(f'invalid model/item mapping: {line}')
        rows.append((index, character, source, model, m[5]))
    if len(rows) != 37 or len({r[0] for r in rows}) != 37:
        raise ValueError('expected 37 distinct costume slots')
    return rows


def utf(name, columns, rows):
    """Minimal unmasked CRI @UTF writer; every column has per-row storage."""
    strings = bytearray(b'<NULL>\0')
    offsets = {'<NULL>': 0}

    def string(s):
        if s not in offsets:
            offsets[s] = len(strings)
            strings.extend(s.encode('utf-8') + b'\0')
        return offsets[s]

    table_name = string(name)
    cols = b''.join(bytes([0x50 | kind]) + struct.pack('>I', string(key)) for key, kind in columns)
    formats = {2: '>H', 4: '>I', 6: '>Q', 10: '>I'}
    width = sum(struct.calcsize(formats[kind]) for _, kind in columns)
    data = bytearray()
    for row in rows:
        for key, kind in columns:
            value = string(row[key]) if kind == 10 else row[key]
            data.extend(struct.pack(formats[kind], value))
    rows_off = 24 + len(cols)
    body = struct.pack('>HHIIIHHI', 0, rows_off, rows_off + len(data),
                       rows_off + len(data) + len(strings), table_name, len(columns), width, len(rows))
    body += cols + data + strings
    body += bytes((-len(body)) % 8)
    return b'@UTF' + struct.pack('>I', len(body)) + body


def pack(entries, destination):
    entries = sorted(entries.items())
    align = 2048

    def rounded(n):
        return (n + align - 1) // align * align

    columns = [('DirName', 10), ('FileName', 10), ('FileSize', 4), ('ExtractSize', 4),
               ('FileOffset', 6), ('ID', 4), ('UserString', 10)]
    rows = []
    for i, (name, data) in enumerate(entries):
        parent, _, filename = name.rpartition('/')
        if not filename or name.startswith('/') or '..' in name.split('/') or '\\' in name:
            raise ValueError(f'unsafe archive member: {name}')
        rows.append(dict(DirName=parent, FileName=filename, FileSize=len(data), ExtractSize=len(data),
                         FileOffset=0, ID=i, UserString='<NULL>'))
    toc_size = len(utf('CpkTocInfo', columns, rows))
    content = rounded(align + 16 + toc_size)
    cursor = content
    for row, (_, data) in zip(rows, entries):
        row['FileOffset'] = cursor - align
        cursor = rounded(cursor + len(data))
    toc = utf('CpkTocInfo', columns, rows)
    header = dict(UpdateDateTime=0, FileSize=cursor, ContentOffset=content, ContentSize=cursor-content,
                  TocOffset=align, TocSize=len(toc) + 16, Files=len(rows), Groups=0,
                  EnabledPackedSize=sum(len(data) for _, data in entries),
                  EnabledDataSize=sum(len(data) for _, data in entries),
                  Version=7, Revision=14, Align=align, Sorted=1, EnableFileName=1, CpkMode=1,
                  Tvers='P5R expanded costumes', Codec=0, DpkItoc=0)
    sizes = {'Version', 'Revision', 'Align', 'Sorted', 'EnableFileName'}
    wide = {'UpdateDateTime', 'FileSize', 'ContentOffset', 'ContentSize', 'TocOffset', 'TocSize',
            'EnabledPackedSize', 'EnabledDataSize'}
    hdr = utf('CpkHeader', [(key, 10 if key == 'Tvers' else 2 if key in sizes else 6 if key in wide else 4)
                            for key in header], [header])
    if len(hdr) + 16 > align:
        raise ValueError('CPK header exceeds its reserved block')
    with Path(destination).open('xb') as stream:
        stream.write(b'CPK ' + struct.pack('<III', 0xff, len(hdr), 0) + hdr)
        stream.seek(align)
        stream.write(b'TOC ' + struct.pack('<III', 0xff, len(toc), 0) + toc)
        for row, (_, data) in zip(rows, entries):
            stream.seek(align + row['FileOffset'])
            stream.write(data)
        stream.seek(cursor - 1)
        stream.write(b'\0')
    actual = cpk.files(destination)
    if [e[0] for e in actual] != [name for name, _ in entries]:
        raise ValueError('CPK verification failed: member list differs')
    for ent, (_, data) in zip(actual, entries):
        if cpk.read(destination, ent) != data:
            raise ValueError(f'CPK verification failed: {ent[0]}')


def build(source, vanilla, out):
    source, vanilla, out = Path(source).resolve(), Path(vanilla).resolve(), Path(out).resolve()
    if out.exists():
        raise ValueError(f'output already exists: {out}')
    remap = {}
    for _, char, original, model, _ in costumes():
        prefix = f'BASE/MODEL/CHARACTER/{char:04}'
        remap[f'{prefix}/C{char:04}_{original:03}_00.GMD'] = f'{prefix}/C{char:04}_{model:03}_00.GMD'
    base = {e[0]: cpk.read(vanilla, e) for e in cpk.files(vanilla)}
    if set(base) != {'PATCH1/MOVIE/MOV000.USM'}:
        raise ValueError('expected pristine 1.0.2 PATCH1.CPK containing only PATCH1/MOVIE/MOV000.USM')
    payload = dict(base)
    counts = [0, 0, 0]
    for ent in cpk.files(source):
        name = ent[0]
        if name in remap:
            target = remap[name]; counts[0] += 1
        elif name in KEEP:
            target = name; counts[1] += 1
        elif name.startswith('SC/'):
            target = name; counts[2] += 1
        else:
            raise ValueError(f'unreviewed mod member: {name}')
        if target in payload:
            raise ValueError(f'duplicate mod member: {target}')
        payload[target] = cpk.read(source, ent)
    if counts != [37, 4, 353]:
        raise ValueError(f'expected 37 costumes, 4 other models, 353 hints; found {counts}')
    archive = out / 'romfs' / 'CPK' / 'PATCH1.CPK'
    archive.parent.mkdir(parents=True)
    pack(payload, archive)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (out / 'romfs' / '.p5r-costumes-v1').write_text(f'p5r-costumes-v1 {BUILD} {digest}\n', encoding='ascii')
    (out / 'mod.json').write_text(json.dumps(dict(name='P5R costumes and answer hints', version='1.0',
                                enabled=True, order=0, kind='files'), indent=2) + '\n', encoding='utf-8')
    print(f'Built and verified {len(payload)} members; 37 costumes, 353 hints; SHA-256 {digest}')
    return archive

#!/usr/bin/env python3
"""Build an extensible, collision-free additive costume mod overlay for
Trails in the Sky 1st Chapter (01001E9023920000).

Features:
- Accepts both unpacked RomFS directories and Switch .zip mod archives (--pack "Name=path").
- Supports both costume models (chr500X_cYY.mdl / chr000X_cYY.mdl) and base outfit models
  (chr5000.mdl, chr0001.mdl, chr5002.mdl, chr5004.mdl, chr5006.mdl, etc.) across all 8 party members.
- Assigns non-conflicting model IDs (chr*00X_c90, c91, ...), fresh ItemTableData IDs (3150+),
  CostumeParam rows, companion .mi files (preferring mod-supplied .mi for physics/jiggle mods),
  and DLCTableData packs (dlc_id 160+, aoc_index 159+, Switch AOC 160+).
- Isolates every mod's .xtx textures via same-length in-place renaming inside the pack's .mdl
  material string table (<1-byte len><ascii stem>), eliminating both inter-pack texture collisions
  and vanilla texture overwrites.
- Supports optional --extra "Name=path" direct-replacement packs (NPC models such as Josette/Aina
  and standalone UI/prop textures), also isolating any .mdl-referenced .xtx textures.

Usage:
  python scripts/build_trails1st_costumes.py \
      --vanilla E:\\roms\\1stmod-work\\extracted \
      --out E:\\roms\\1stmod-work\\trails-costumes \
      --pack "性感服装套组=E:\\roms\\1stmod\\01001E9023920000\\romfs" \
      --pack "餐厅蓝无安全裤=E:\\roms\\1stmod\\Estell - Restaurant Blue - No Shorts Blue[B].zip" \
      --extra "兔子包粉胡萝卜=E:\\roms\\1stmod\\Rabbit Bag - Default - Pink Carrot[B].zip"
"""
import argparse
import json
import os
import re
import shutil
import struct
import sys
import zipfile

CHAR_NAMES = {
    0: ('艾丝蒂尔', '艾絲蒂爾', 'Estelle', 'chr5000'),
    1: ('约书亚', '約書亞', 'Joshua', 'chr0001'),
    2: ('雪拉扎德', '雪拉紮德', 'Scherazard', 'chr5002'),
    3: ('奥利维尔', '奧利維爾', 'Olivier', 'chr0003'),
    4: ('克萝赛', '克蘿賽', 'Kloe', 'chr5004'),
    5: ('阿加特', '阿加特', 'Agate', 'chr0005'),
    6: ('缇妲', '緹妲', 'Tita', 'chr5006'),
    7: ('金', '金', 'Zin', 'chr0007'),
}

# Matches playable party character models: chr5000.mdl, chr5000_c65.mdl, chr0001.mdl, chr0001_c00.mdl, etc.
MODEL_RE = re.compile(r'^(chr[05]00([0-7]))(?:_(c\d{2}))?\.mdl$', re.IGNORECASE)
# Unused model suffixes per character (30 additive slots per character)
MODEL_SLOTS = [f'c{i}' for i in range(90, 100)] + [f'c{i}' for i in range(80, 90)] + [f'c{i}' for i in range(70, 80)]

BASE_ITEM_ID = 3150   # 3150..3299 is 150 free slots inside the costume ID range
BASE_DLC_ID = 160     # Vanilla max dlc_id is 157 (aoc 156); 160+ maps to Switch AOC 160+


def parse_tbl(data):
    assert data[:4] == b'#TBL', 'Not a #TBL file'
    hdr_count = struct.unpack_from('<I', data, 4)[0]
    sections = []
    for i in range(hdr_count):
        off = 8 + i * 80
        name_raw, h, doff, rsz, rcnt = struct.unpack_from('<64sIIII', data, off)
        name = name_raw.split(b'\x00', 1)[0].decode('utf-8', 'replace')
        sections.append({'index': i, 'hdr_off': off, 'name': name, 'hash': h, 'doff': doff, 'rsz': rsz, 'rcnt': rcnt})
    return sections


def cstr(data, off):
    if off <= 0 or off >= len(data):
        return ''
    end = data.find(b'\x00', off)
    if end < 0:
        end = len(data)
    return data[off:end].decode('utf-8', 'replace')


def align8(buf):
    rem = len(buf) & 7
    if rem:
        buf.extend(b'\x00' * (8 - rem))


def append_str(buf, text):
    off = len(buf)
    buf.extend(text.encode('utf-8') + b'\x00')
    return off


def append_u32_array(buf, vals):
    align8(buf)
    off = len(buf)
    for v in vals:
        buf.extend(struct.pack('<I', v))
    return off


def extend_tbl_section(orig_bytes, sec_name, build_new_rows_fn):
    """Extend one #TBL section safely by relocating ONLY that section's row array to EOF.
    All existing bytes and pointers in every section remain 100% intact.
    """
    sections = parse_tbl(orig_bytes)
    sec = next(s for s in sections if s['name'] == sec_name)
    out = bytearray(orig_bytes)
    align8(out)
    old_rows = orig_bytes[sec['doff'] : sec['doff'] + sec['rcnt'] * sec['rsz']]
    new_rows = build_new_rows_fn(orig_bytes, sec, out)
    align8(out)
    new_doff = len(out)
    out.extend(old_rows)
    for r in new_rows:
        assert len(r) == sec['rsz'], f'{sec_name}: row size {len(r)} != {sec["rsz"]}'
        out.extend(r)
    new_rcnt = sec['rcnt'] + len(new_rows)
    struct.pack_into('<II', out, sec['hdr_off'] + 68, new_doff, sec['rsz'])
    struct.pack_into('<I', out, sec['hdr_off'] + 76, new_rcnt)
    return bytes(out)


def normalize_romfs_rel(path_str):
    p = path_str.replace('\\', '/').lstrip('/')
    low = p.lower()
    idx = low.find('romfs/')
    if idx >= 0:
        return p[idx + 6:]
    idx = low.find('asset/')
    if idx >= 0:
        return p[idx:]
    return p


def read_pack_files(source_path):
    """Read all files from a directory or .zip archive into {rel_romfs_path: bytes}."""
    files = {}
    if os.path.isfile(source_path) and source_path.lower().endswith('.zip'):
        with zipfile.ZipFile(source_path, 'r') as z:
            for info in z.infolist():
                if info.is_dir():
                    continue
                rel = normalize_romfs_rel(info.filename)
                if rel:
                    files[rel] = z.read(info)
        return files
    if os.path.isdir(source_path):
        # Resolve romfs/ if nested
        base = source_path
        for sub in ('romfs', os.path.join('01001E9023920000', 'romfs')):
            cand = os.path.join(source_path, sub)
            if os.path.isdir(cand):
                base = cand
                break
        for dp, _, fns in os.walk(base):
            for fn in fns:
                fp = os.path.join(dp, fn)
                rel = os.path.relpath(fp, base).replace('\\', '/')
                files[rel] = open(fp, 'rb').read()
        return files
    raise SystemExit(f'Mod source not found: {source_path}')


def make_isolated_stem(old_stem, pack_id, tex_idx, used_stems):
    """Generate a globally unique ASCII texture stem with the EXACT same byte length as old_stem."""
    L = len(old_stem)
    # Try readable tag + preserved tail first, then increment counter if ever needed
    for salt in range(256):
        tag = f'm{pack_id:02x}{(tex_idx + salt) & 0xff:02x}'
        if L > len(tag):
            cand = tag + old_stem[len(tag):]
        else:
            cand = tag[:L]
        if len(cand) == L and cand.lower() not in used_stems:
            used_stems.add(cand.lower())
            return cand
    raise SystemExit(f'Cannot allocate isolated texture stem for {old_stem!r}')


def isolate_pack_textures(mdl_map, xtx_map, pack_id, used_stems):
    """Rename every .xtx referenced by any .mdl in mdl_map (via <1-byte len><ascii stem>)
    in-place to a globally unique same-length stem.
    Returns (patched_mdl_map, isolated_xtx_map, unreferenced_xtx_map).
    """
    patched_mdls = {k: bytearray(v) for k, v in mdl_map.items()}
    iso_xtx = {}
    unref_xtx = {}
    tex_idx = 0
    for xfn in sorted(xtx_map):
        stem = os.path.splitext(xfn)[0]
        try:
            stem_b = stem.encode('ascii')
        except UnicodeEncodeError:
            unref_xtx[xfn] = xtx_map[xfn]
            continue
        pat = bytes([len(stem_b)]) + stem_b
        referenced = any(pat in mdata for mdata in patched_mdls.values())
        if not referenced:
            unref_xtx[xfn] = xtx_map[xfn]
            continue
        new_stem = make_isolated_stem(stem, pack_id, tex_idx, used_stems)
        tex_idx += 1
        new_pat = bytes([len(stem_b)]) + new_stem.encode('ascii')
        for mfn in patched_mdls:
            if pat in patched_mdls[mfn]:
                patched_mdls[mfn] = bytearray(bytes(patched_mdls[mfn]).replace(pat, new_pat))
        iso_xtx[f'{new_stem}.xtx'] = xtx_map[xfn]
    return {k: bytes(v) for k, v in patched_mdls.items()}, iso_xtx, unref_xtx


def parse_specs(specs):
    out = []
    for spec in specs or []:
        if '=' in spec:
            name, path = spec.split('=', 1)
        else:
            path = spec
            name = os.path.splitext(os.path.basename(os.path.normpath(path)))[0]
        out.append((name.strip(), os.path.abspath(path.strip())))
    return out


def main():
    ap = argparse.ArgumentParser(description='Build collision-free additive costume overlay for Trails in the Sky 1st Chapter')
    ap.add_argument('--vanilla', required=True, help='Folder with extracted vanilla table_sc/, table_tc/, asset/common/model_info/')
    ap.add_argument('--out', required=True, help='Output mod folder (writes mod.json, romfs/, aoc/)')
    ap.add_argument('--pack', action='append', help='Additive costume pack as "DisplayName=path/to/romfs_or_zip" (repeatable)')
    ap.add_argument('--extra', action='append', help='Direct replacement pack (NPC / UI / prop) as "Name=path" (repeatable)')
    ap.add_argument('--vanilla-dlc-dir', help='Optional folder of user-dumped retail DLC .nsp/.nsz files (e.g. [01001E9023921XXX]) to expose alongside additive mod AOCs')
    ap.add_argument('--group-dlc', choices=('per-pack', 'per-char', 'single'), default='per-char',
                    help='How to group additive costumes into DLCTableData entries (default: per-char)')
    args = ap.parse_args()

    packs = parse_specs(args.pack)
    extras = parse_specs(args.extra)
    if not packs and not extras:
        raise SystemExit('No mod packs provided (use --pack and/or --extra)')

    out_romfs = os.path.join(args.out, 'romfs')
    out_aoc = os.path.join(args.out, 'aoc')
    if os.path.isdir(out_romfs):
        shutil.rmtree(out_romfs)
    if os.path.isdir(out_aoc):
        shutil.rmtree(out_aoc)
    os.makedirs(os.path.join(out_romfs, 'asset', 'common', 'model'), exist_ok=True)
    os.makedirs(os.path.join(out_romfs, 'asset', 'common', 'model_info'), exist_ok=True)
    os.makedirs(os.path.join(out_romfs, 'asset', 'nx', 'image'), exist_ok=True)

    # Parse vanilla t_costume.tbl to map model_name -> (chr_id, item_id, row) and default per chr_id
    costume_orig = open(os.path.join(args.vanilla, 'table_sc', 't_costume.tbl'), 'rb').read()
    c_sec = next(s for s in parse_tbl(costume_orig) if s['name'] == 'CostumeParam')
    vanilla_costumes = {}
    default_costume_by_chr = {}
    for i in range(c_sec['rcnt']):
        row = costume_orig[c_sec['doff'] + i * c_sec['rsz'] : c_sec['doff'] + (i + 1) * c_sec['rsz']]
        chr_id, item_id, flag, s0, s1 = struct.unpack_from('<IHHQQ', row, 0)
        mname = cstr(costume_orig, s1)
        if mname:
            vanilla_costumes[mname] = (chr_id, item_id, row)
            if chr_id in CHAR_NAMES and item_id > 0 and chr_id not in default_costume_by_chr:
                default_costume_by_chr[chr_id] = (mname, item_id, row)

    chr_slot_idx = {}
    used_stems = set()
    next_item_id = BASE_ITEM_ID
    next_pack_id = 1

    added_costumes = []
    pack_groups = []   # (group_name, [item_ids])

    for pack_name, src_path in packs:
        files = read_pack_files(src_path)
        mdl_all = {os.path.basename(k): v for k, v in files.items() if k.lower().endswith('.mdl')}
        mi_all = {os.path.basename(k).lower(): v for k, v in files.items() if k.lower().endswith('.mi')}
        xtx_all = {os.path.basename(k): v for k, v in files.items() if k.lower().endswith('.xtx')}

        # Keep only playable character costume/base .mdl files for additive slots
        playable_mdls = {fn: data for fn, data in mdl_all.items() if MODEL_RE.match(fn)}
        if not playable_mdls:
            raise SystemExit(f'Pack {pack_name!r} ({src_path}): no playable chr*00[0-7]*.mdl found')

        pack_id = next_pack_id
        next_pack_id += 1
        patched_mdls, iso_xtx, _unref_xtx = isolate_pack_textures(playable_mdls, xtx_all, pack_id, used_stems)

        for xfn, xdata in iso_xtx.items():
            open(os.path.join(out_romfs, 'asset', 'nx', 'image', xfn), 'wb').write(xdata)

        pack_items = []
        pack_chr_counts = {}
        for fn in sorted(patched_mdls):
            cid = int(MODEL_RE.match(fn).group(2))
            pack_chr_counts[cid] = pack_chr_counts.get(cid, 0) + 1
        pack_chr_seen = {}

        for fn in sorted(patched_mdls):
            m = MODEL_RE.match(fn)
            chr_prefix = m.group(1).lower()
            chr_id = int(m.group(2))
            orig_suffix = m.group(3).lower() if m.group(3) else None
            orig_model = f'{chr_prefix}_{orig_suffix}' if orig_suffix else chr_prefix

            if orig_model in vanilla_costumes:
                _, orig_item_id, base_row = vanilla_costumes[orig_model]
                template_model = orig_model
            else:
                # Base model (e.g. chr5000.mdl, chr0001.mdl): clone that character's first vanilla costume row
                template_model, orig_item_id, base_row = default_costume_by_chr[chr_id]

            slot_i = chr_slot_idx.get(chr_id, 0)
            if slot_i >= len(MODEL_SLOTS):
                raise SystemExit(f'Too many costume mods for {chr_prefix} (max {len(MODEL_SLOTS)})')
            chr_slot_idx[chr_id] = slot_i + 1
            new_model = f'{chr_prefix}_{MODEL_SLOTS[slot_i]}'
            new_item_id = next_item_id
            next_item_id += 1

            # Write isolated .mdl
            open(os.path.join(out_romfs, 'asset', 'common', 'model', f'{new_model}.mdl'), 'wb').write(patched_mdls[fn])

            # Companion .mi: prefer mod's own .mi (e.g. jiggle physics), then vanilla orig_model.mi, then template_model.mi
            mi_written = False
            if f'{orig_model}.mi' in mi_all:
                open(os.path.join(out_romfs, 'asset', 'common', 'model_info', f'{new_model}.mi'), 'wb').write(mi_all[f'{orig_model}.mi'])
                mi_written = True
            else:
                for cand in (orig_model, template_model):
                    van_mi = os.path.join(args.vanilla, 'asset', 'common', 'model_info', f'{cand}.mi')
                    if os.path.isfile(van_mi):
                        shutil.copy2(van_mi, os.path.join(out_romfs, 'asset', 'common', 'model_info', f'{new_model}.mi'))
                        mi_written = True
                        break
            if not mi_written:
                print(f'WARNING: missing .mi for {orig_model} -> {new_model}', file=sys.stderr)

            sc_chr, tc_chr, en_chr, _ = CHAR_NAMES[chr_id]
            pack_chr_seen[chr_id] = pack_chr_seen.get(chr_id, 0) + 1
            var_tag = f' {chr(64 + pack_chr_seen[chr_id])}' if pack_chr_counts[chr_id] > 1 else ''
            added_costumes.append({
                'chr_id': chr_id,
                'orig_model': orig_model,
                'orig_item_id': orig_item_id,
                'base_row': base_row,
                'new_model': new_model,
                'new_item_id': new_item_id,
                'pack_name': pack_name,
                'sc_name': f'{pack_name}{var_tag}·{sc_chr}',
                'sc_desc': f'{sc_chr}专用的追加MOD服装（{pack_name}{var_tag}）。',
                'tc_name': f'{pack_name}{var_tag}·{tc_chr}',
                'tc_desc': f'{tc_chr}專用的追加MOD服裝（{pack_name}{var_tag}）。',
            })
            pack_items.append(new_item_id)
            print(f'  [pack {pack_id:02d}] {orig_model:12s} -> {new_model} (item {new_item_id}, {len(iso_xtx)} iso xtx): {pack_name}{var_tag}·{sc_chr}')

        if pack_items:
            pack_groups.append((pack_name, pack_items))

    # Process optional direct-replacement extras (NPC models & standalone UI/prop textures)
    extra_count = 0
    for extra_name, src_path in extras:
        files = read_pack_files(src_path)
        mdl_all = {os.path.basename(k): v for k, v in files.items() if k.lower().endswith('.mdl') and not MODEL_RE.match(os.path.basename(k))}
        xtx_all = {os.path.basename(k): v for k, v in files.items() if k.lower().endswith('.xtx')}
        if mdl_all:
            pack_id = next_pack_id
            next_pack_id += 1
            patched_mdls, iso_xtx, unref_xtx = isolate_pack_textures(mdl_all, xtx_all, pack_id, used_stems)
            for mfn, mdata in patched_mdls.items():
                open(os.path.join(out_romfs, 'asset', 'common', 'model', mfn), 'wb').write(mdata)
            for xfn, xdata in iso_xtx.items():
                open(os.path.join(out_romfs, 'asset', 'nx', 'image', xfn), 'wb').write(xdata)
            for xfn, xdata in unref_xtx.items():
                open(os.path.join(out_romfs, 'asset', 'nx', 'image', xfn), 'wb').write(xdata)
            print(f'  [extra] {extra_name}: {len(patched_mdls)} NPC mdl(s), {len(iso_xtx)} iso xtx, {len(unref_xtx)} direct xtx')
        else:
            for xfn, xdata in xtx_all.items():
                open(os.path.join(out_romfs, 'asset', 'nx', 'image', xfn), 'wb').write(xdata)
            print(f'  [extra] {extra_name}: {len(xtx_all)} direct xtx')
        extra_count += 1

    # Build DLC groups
    added_dlcs = []
    next_dlc_id = BASE_DLC_ID
    if args.group_dlc == 'single' and added_costumes:
        groups = [('全量MOD服装合集', [c['new_item_id'] for c in added_costumes])]
    elif args.group_dlc == 'per-char' and added_costumes:
        by_chr = {}
        for c in added_costumes:
            by_chr.setdefault(c['chr_id'], []).append(c['new_item_id'])
        groups = [(f'{CHAR_NAMES[cid][0]}服装合集', items) for cid, items in sorted(by_chr.items())]
    else:
        groups = pack_groups

    for gname, item_ids in groups:
        dlc_id = next_dlc_id
        next_dlc_id += 1
        added_dlcs.append({
            'dlc_id': dlc_id,
            'aoc_idx': dlc_id - 1,   # Switch AOC index N -> t_dlc aoc_index N-1
            'pack_name': gname,
            'item_ids': item_ids,
        })
        aoc_dir = os.path.join(out_aoc, str(dlc_id))
        os.makedirs(aoc_dir, exist_ok=True)
        open(os.path.join(aoc_dir, '.keep'), 'wb').write(b'')

    # Expose user-dumped retail DLC entitlement indices (e.g. 01001E9023921001 -> AOC 1) alongside mod AOCs
    vanilla_dlc_count = 0
    if args.vanilla_dlc_dir and os.path.isdir(args.vanilla_dlc_dir):
        dlc_re = re.compile(r'01001E9023921([0-9A-Fa-f]{3})', re.IGNORECASE)
        seen_aoc = set()
        for fn in sorted(os.listdir(args.vanilla_dlc_dir)):
            m = dlc_re.search(fn)
            if not m:
                continue
            aoc_num = int(m.group(1), 16)
            if aoc_num <= 0 or aoc_num >= BASE_DLC_ID or aoc_num in seen_aoc:
                continue
            seen_aoc.add(aoc_num)
            aoc_dir = os.path.join(out_aoc, str(aoc_num))
            os.makedirs(aoc_dir, exist_ok=True)
            open(os.path.join(aoc_dir, '.keep'), 'wb').write(b'')
            vanilla_dlc_count += 1
        print(f'  [vanilla-dlc] exposed {vanilla_dlc_count} retail AOC entitlements from {args.vanilla_dlc_dir}')

    if added_costumes:
        # 1. Patch t_costume.tbl
        def build_costume_rows(orig, sec, blob):
            rows = []
            for c in added_costumes:
                row = bytearray(c['base_row'])
                struct.pack_into('<IH', row, 0, c['chr_id'], c['new_item_id'])
                m_off = append_str(blob, c['new_model'])
                struct.pack_into('<Q', row, 16, m_off)
                rows.append(bytes(row))
            return rows

        patched_costume = extend_tbl_section(costume_orig, 'CostumeParam', build_costume_rows)

        # 2. Patch table_sc, table_tc, table_kr
        for lang_dir in ('table_sc', 'table_tc', 'table_kr'):
            van_lang = os.path.join(args.vanilla, lang_dir)
            if not os.path.isdir(van_lang):
                continue
            out_lang = os.path.join(out_romfs, lang_dir)
            os.makedirs(out_lang, exist_ok=True)
            open(os.path.join(out_lang, 't_costume.tbl'), 'wb').write(patched_costume)

            item_orig = open(os.path.join(van_lang, 't_item.tbl'), 'rb').read()
            i_sec = next(s for s in parse_tbl(item_orig) if s['name'] == 'ItemTableData')
            item_by_id = {}
            for i in range(i_sec['rcnt']):
                r = item_orig[i_sec['doff'] + i * i_sec['rsz'] : i_sec['doff'] + (i + 1) * i_sec['rsz']]
                item_by_id[struct.unpack_from('<H', r, 0)[0]] = r

            is_tc = (lang_dir == 'table_tc')
            def build_item_rows(orig, sec, blob):
                rows = []
                for idx, c in enumerate(added_costumes):
                    row = bytearray(item_by_id[c['orig_item_id']])
                    struct.pack_into('<H', row, 0, c['new_item_id'])
                    n_off = append_str(blob, c['tc_name'] if is_tc else c['sc_name'])
                    d_off = append_str(blob, c['tc_desc'] if is_tc else c['sc_desc'])
                    struct.pack_into('<QQ', row, 200, n_off, d_off)
                    struct.pack_into('<I', row, 220, 2600 + idx)
                    rows.append(bytes(row))
                return rows

            patched_item = extend_tbl_section(item_orig, 'ItemTableData', build_item_rows)
            open(os.path.join(out_lang, 't_item.tbl'), 'wb').write(patched_item)

            dlc_orig = open(os.path.join(van_lang, 't_dlc.tbl'), 'rb').read()
            def build_dlc_rows(orig, sec, blob):
                rows = []
                empty_off = append_str(blob, '')
                for d in added_dlcs:
                    ioff = append_u32_array(blob, d['item_ids'])
                    qoff = append_u32_array(blob, [1] * len(d['item_ids']))
                    if is_tc:
                        title = f'MOD服裝套組：{d["pack_name"]}'
                        desc = f'DLC【使用後可獲得道具】\n獲得追加MOD服裝「{d["pack_name"]}」（共 {len(d["item_ids"])} 套）。'
                    else:
                        title = f'MOD服装套组：{d["pack_name"]}'
                        desc = f'DLC【使用后可获得道具】\n获得追加MOD服装“{d["pack_name"]}”（共 {len(d["item_ids"])} 套）。'
                    noff = append_str(blob, title)
                    doff = append_str(blob, desc)
                    row = struct.pack('<IIQQQQQQQ', d['dlc_id'], d['aoc_idx'], ioff, len(d['item_ids']), qoff, len(d['item_ids']), noff, doff, empty_off)
                    rows.append(row)
                return rows

            patched_dlc = extend_tbl_section(dlc_orig, 'DLCTableData', build_dlc_rows)
            open(os.path.join(out_lang, 't_dlc.tbl'), 'wb').write(patched_dlc)

    mod_meta = {
        'name': f'Additive Costumes ({len(added_costumes)} outfits / {len(added_dlcs)} DLCs + {extra_count} extras)',
        'version': '2',
        'enabled': True,
        'order': 1,
        'kind': 'files',
    }
    open(os.path.join(args.out, 'mod.json'), 'w', encoding='utf-8').write(json.dumps(mod_meta, ensure_ascii=False, indent=2) + '\n')
    print(f'\nDone! Wrote {len(added_costumes)} additive costumes in {len(added_dlcs)} DLC pack(s) + {extra_count} extra(s) to {args.out}')


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Build an extensible additive costume mod overlay for Trails in the Sky 1st Chapter (01001E9023920000).

Each input mod pack (containing Switch RomFS asset/common/model/chr500X_cYY.mdl and asset/nx/image/*.xtx)
is assigned non-conflicting model IDs (chr500X_c90, c91, ...), new ItemTableData IDs (3150+),
new CostumeParam rows, companion .mi files copied from vanilla, and its own DLCTableData pack
(dlc_id 160+, aoc_index 159+, Switch AOC 160+) so vanilla costumes are never overwritten and
adding more costume packs later only requires re-running this script.

Usage:
  python scripts/build_trails1st_costumes.py \
      --vanilla E:\\roms\\1stmod-work\\extracted \
      --out E:\\roms\\1stmod-work\\trails-costumes \
      --pack "性感服装套组=E:\\roms\\1stmod\\01001E9023920000\\romfs"
"""
import argparse
import json
import os
import re
import shutil
import struct
import sys

CHAR_NAMES = {
    0: ('艾丝蒂尔', '艾絲蒂爾', 'Estelle'),
    1: ('约书亚', '約書亞', 'Joshua'),
    2: ('雪拉扎德', '雪拉紮德', 'Scherazard'),
    3: ('奥利维尔', '奧利維爾', 'Olivier'),
    4: ('克萝赛', '克蘿賽', 'Kloe'),
    5: ('阿加特', '阿加特', 'Agate'),
    6: ('缇妲', '緹妲', 'Tita'),
    7: ('金', '金', 'Zin'),
}

MODEL_RE = re.compile(r'^chr500([0-7])_(c\d{2})\.mdl$', re.IGNORECASE)
# Unused model suffixes per character (30 packs per character)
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
    build_new_rows_fn(orig_bytes, sec, blob_buf) -> list[bytes] of new rows.
    """
    sections = parse_tbl(orig_bytes)
    sec = next(s for s in sections if s['name'] == sec_name)
    out = bytearray(orig_bytes)
    align8(out)
    # Build new rows & strings/arrays into a staging tail after the relocated section array
    old_rows = orig_bytes[sec['doff'] : sec['doff'] + sec['rcnt'] * sec['rsz']]
    # Reserve space for relocated section + new rows by first generating rows with placeholder offsets?
    # Even simpler: place new strings/arrays FIRST at EOF, then place the relocated + new rows right after!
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


def load_packs(args):
    packs = []
    for spec in args.pack or []:
        if '=' in spec:
            name, path = spec.split('=', 1)
        else:
            path = spec
            name = os.path.basename(os.path.normpath(path))
        packs.append((name.strip(), os.path.abspath(path)))
    if args.mods_root and os.path.isdir(args.mods_root):
        for entry in sorted(os.listdir(args.mods_root)):
            full = os.path.join(args.mods_root, entry)
            if not os.path.isdir(full):
                continue
            romfs = os.path.join(full, 'romfs')
            if not os.path.isdir(romfs):
                # Also accept <pack>/01001E9023920000/romfs or direct asset/
                alt = os.path.join(full, '01001E9023920000', 'romfs')
                romfs = alt if os.path.isdir(alt) else full
            meta_path = os.path.join(full, 'pack.json')
            name = entry
            if os.path.isfile(meta_path):
                meta = json.loads(open(meta_path, 'r', encoding='utf-8').read())
                name = meta.get('name', name)
            packs.append((name, romfs))
    if not packs:
        raise SystemExit('No mod packs provided (use --pack "Name=path" or --mods-root dir)')
    return packs


def main():
    ap = argparse.ArgumentParser(description='Build additive costume overlay for Trails in the Sky 1st Chapter')
    ap.add_argument('--vanilla', required=True, help='Folder with extracted vanilla table_sc/, table_tc/, asset/common/model_info/')
    ap.add_argument('--out', required=True, help='Output mod folder (writes mod.json, romfs/, aoc/)')
    ap.add_argument('--pack', action='append', help='Mod pack as "DisplayName=path/to/romfs" (repeatable)')
    ap.add_argument('--mods-root', help='Folder whose sorted subfolders are mod packs')
    args = ap.parse_args()

    packs = load_packs(args)
    out_romfs = os.path.join(args.out, 'romfs')
    out_aoc = os.path.join(args.out, 'aoc')
    if os.path.isdir(out_romfs):
        shutil.rmtree(out_romfs)
    if os.path.isdir(out_aoc):
        shutil.rmtree(out_aoc)
    os.makedirs(os.path.join(out_romfs, 'asset', 'common', 'model'), exist_ok=True)
    os.makedirs(os.path.join(out_romfs, 'asset', 'common', 'model_info'), exist_ok=True)
    os.makedirs(os.path.join(out_romfs, 'asset', 'nx', 'image'), exist_ok=True)

    # Parse vanilla t_costume.tbl to map model_name -> (orig_row_bytes, orig_item_id)
    costume_orig = open(os.path.join(args.vanilla, 'table_sc', 't_costume.tbl'), 'rb').read()
    c_sec = next(s for s in parse_tbl(costume_orig) if s['name'] == 'CostumeParam')
    vanilla_costumes = {}
    for i in range(c_sec['rcnt']):
        row = costume_orig[c_sec['doff'] + i * c_sec['rsz'] : c_sec['doff'] + (i + 1) * c_sec['rsz']]
        chr_id, item_id, flag, s0, s1 = struct.unpack_from('<IHHQQ', row, 0)
        mname = cstr(costume_orig, s1)
        if mname:
            vanilla_costumes[mname] = (chr_id, item_id, row)

    # Track allocated slots per character and texture collisions
    chr_slot_idx = {}
    seen_xtx = {}
    next_item_id = BASE_ITEM_ID
    next_dlc_id = BASE_DLC_ID

    added_costumes = []   # list of dicts: chr_id, orig_model, orig_item_id, new_model, new_item_id, pack_name, sc_name, tc_name
    added_dlcs = []       # list of dicts: dlc_id, aoc_idx, pack_name, item_ids

    for pack_idx, (pack_name, romfs_dir) in enumerate(packs):
        mdl_dir = os.path.join(romfs_dir, 'asset', 'common', 'model')
        img_dir = os.path.join(romfs_dir, 'asset', 'nx', 'image')
        if not os.path.isdir(mdl_dir):
            raise SystemExit(f'Pack {pack_name!r}: missing {mdl_dir}')

        pack_items = []
        pack_chr_counts = {}
        mdl_files = sorted(fn for fn in os.listdir(mdl_dir) if MODEL_RE.match(fn))
        for fn in mdl_files:
            cid = int(MODEL_RE.match(fn).group(1))
            pack_chr_counts[cid] = pack_chr_counts.get(cid, 0) + 1
        pack_chr_seen = {}

        for fn in mdl_files:
            m = MODEL_RE.match(fn)
            chr_id = int(m.group(1))
            orig_suffix = m.group(2).lower()
            orig_model = f'chr500{chr_id}_{orig_suffix}'
            if orig_model not in vanilla_costumes:
                raise SystemExit(f'Vanilla CostumeParam has no {orig_model}')
            _, orig_item_id, _ = vanilla_costumes[orig_model]

            slot_i = chr_slot_idx.get(chr_id, 0)
            if slot_i >= len(MODEL_SLOTS):
                raise SystemExit(f'Too many costume mods for chr500{chr_id}')
            chr_slot_idx[chr_id] = slot_i + 1
            new_model = f'chr500{chr_id}_{MODEL_SLOTS[slot_i]}'
            new_item_id = next_item_id
            next_item_id += 1

            # Copy .mdl under new non-conflicting name
            shutil.copy2(
                os.path.join(mdl_dir, fn),
                os.path.join(out_romfs, 'asset', 'common', 'model', f'{new_model}.mdl'),
            )
            # Copy companion .mi from vanilla (or from mod if it ships one)
            mod_mi = os.path.join(romfs_dir, 'asset', 'common', 'model_info', f'{orig_model}.mi')
            van_mi = os.path.join(args.vanilla, 'asset', 'common', 'model_info', f'{orig_model}.mi')
            mi_src = mod_mi if os.path.isfile(mod_mi) else van_mi
            if os.path.isfile(mi_src):
                shutil.copy2(mi_src, os.path.join(out_romfs, 'asset', 'common', 'model_info', f'{new_model}.mi'))
            else:
                print(f'WARNING: missing .mi for {orig_model}', file=sys.stderr)

            sc_chr, tc_chr, en_chr = CHAR_NAMES[chr_id]
            pack_chr_seen[chr_id] = pack_chr_seen.get(chr_id, 0) + 1
            var_tag = f' {chr(64 + pack_chr_seen[chr_id])}' if pack_chr_counts[chr_id] > 1 else ''
            added_costumes.append({
                'chr_id': chr_id,
                'orig_model': orig_model,
                'orig_item_id': orig_item_id,
                'new_model': new_model,
                'new_item_id': new_item_id,
                'pack_name': pack_name,
                'sc_name': f'{pack_name}{var_tag}·{sc_chr}',
                'sc_desc': f'{sc_chr}专用的追加MOD服装（{pack_name}{var_tag}）。',
                'tc_name': f'{pack_name}{var_tag}·{tc_chr}',
                'tc_desc': f'{tc_chr}專用的追加MOD服裝（{pack_name}{var_tag}）。',
            })
            pack_items.append(new_item_id)
            print(f'  [{pack_idx+1}] {orig_model} -> {new_model} (item {new_item_id}: {pack_name}{var_tag}·{sc_chr})')

        if os.path.isdir(img_dir):
            for fn in sorted(os.listdir(img_dir)):
                if not fn.lower().endswith('.xtx'):
                    continue
                if fn in seen_xtx:
                    print(f'WARNING: texture {fn} in {pack_name!r} collides with earlier pack {seen_xtx[fn]!r}', file=sys.stderr)
                seen_xtx[fn] = pack_name
                shutil.copy2(os.path.join(img_dir, fn), os.path.join(out_romfs, 'asset', 'nx', 'image', fn))

        if pack_items:
            dlc_id = next_dlc_id
            next_dlc_id += 1
            added_dlcs.append({
                'dlc_id': dlc_id,
                'aoc_idx': dlc_id - 1,   # Switch AOC index N -> t_dlc aoc_index N-1
                'pack_name': pack_name,
                'item_ids': pack_items,
            })
            aoc_dir = os.path.join(out_aoc, str(dlc_id))
            os.makedirs(aoc_dir, exist_ok=True)
            open(os.path.join(aoc_dir, '.keep'), 'wb').write(b'')

    # 1. Patch t_costume.tbl (identical across table_sc, table_tc, table_kr)
    def build_costume_rows(orig, sec, blob):
        rows = []
        for c in added_costumes:
            _, _, base_row = vanilla_costumes[c['orig_model']]
            row = bytearray(base_row)
            struct.pack_into('<IH', row, 0, c['chr_id'], c['new_item_id'])
            m_off = append_str(blob, c['new_model'])
            struct.pack_into('<Q', row, 16, m_off)
            rows.append(bytes(row))
        return rows

    patched_costume = extend_tbl_section(costume_orig, 'CostumeParam', build_costume_rows)

    # 2. Patch table_sc, table_tc (and table_kr if present)
    for lang_dir in ('table_sc', 'table_tc', 'table_kr'):
        van_lang = os.path.join(args.vanilla, lang_dir)
        if not os.path.isdir(van_lang):
            continue
        out_lang = os.path.join(out_romfs, lang_dir)
        os.makedirs(out_lang, exist_ok=True)
        open(os.path.join(out_lang, 't_costume.tbl'), 'wb').write(patched_costume)

        # Patch t_item.tbl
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
                struct.pack_into('<I', row, 220, 2600 + idx)   # sort_id right after vanilla costumes
                rows.append(bytes(row))
            return rows

        patched_item = extend_tbl_section(item_orig, 'ItemTableData', build_item_rows)
        open(os.path.join(out_lang, 't_item.tbl'), 'wb').write(patched_item)

        # Patch t_dlc.tbl
        dlc_orig = open(os.path.join(van_lang, 't_dlc.tbl'), 'rb').read()
        d_sec = next(s for s in parse_tbl(dlc_orig) if s['name'] == 'DLCTableData')
        # Clone last DLC row's structure (zeroed unk string)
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

    # Write mod.json
    mod_meta = {
        'name': f'Additive Costumes ({len(added_costumes)} outfits / {len(added_dlcs)} pack(s))',
        'version': '1',
        'enabled': True,
        'order': 1,
        'kind': 'files',
    }
    open(os.path.join(args.out, 'mod.json'), 'w', encoding='utf-8').write(json.dumps(mod_meta, ensure_ascii=False, indent=2) + '\n')
    print(f'Done! Wrote {len(added_costumes)} costumes in {len(added_dlcs)} DLC pack(s) to {args.out}')


if __name__ == '__main__':
    main()

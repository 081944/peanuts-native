# A VFS3 archive: Level-5 VFS3 v16 gen 1 (vfs3_members, Ni no Kuni II) or uncompressed UTF-16LE VFS3 v16 (vfs3_uncompressed_members, UE3).
# A reader of shader_split.py: shader_readers.py has the contract and the order

MAGICS = ((0, b'VFS3\x10\0\0\0'),)
JOB = None


def scan(ss, path, rel, head, args, found, trees):
    with ss.open(path, 'rb') as f:
        if head[:12] == ss.VFS3:
            for name, data in ss.vfs3_members(f, rel):
                label = f'/{rel}/{name}'; shaders = ss.glslc_shaders(data, label)
                if len(shaders) != 1 or shaders[0][1] != ss.VFS3_STAGES[ss.os.path.splitext(name)[1].lower()]: ss.red(f'{label}: VFS3 shader stage mismatch')
                found.extend(shaders)
            return rel, ss.uniq_keys(found), ss.var_pairs(found), trees
        for name, data in ss.vfs3_uncompressed_members(f, rel):
            label = f'/{rel}/{name}'
            body = ss.ue3_body(data, label) if ss.ue3_package(data[:16]) else data
            found.extend(ss.ue3_shaders(body, label))
    return rel, ss.uniq_keys(found), ss.var_pairs(found), trees

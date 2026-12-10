# Labyrinth of Galleria: The Moon Society's own code, keyed by the NSO build ID.
CUTS = {
    # 1.0.2 (v131072, JP and CN-patched main): at startup PhyreEngine iterates over the
    # pre-baked NVIDIA console shader cache blobs (CacheOutput/<hash>_<fmt>.cach inside
    # data.dat, format 0x8e21), calls glCreateProgram + glProgramBinary (main+0x5bf5c8)
    # without checking GL_LINK_STATUS, glGetError or GL_OES_get_program_binary, and
    # inserts every entry into the global cache map (0xaa48c0). Later, shader setup
    # (main+0x6e12a0) hits that map and reuses the unlinked programs instead of running
    # its own GLSL source compiler/linker fallback (main+0x6e13d8 -> 0x6da058).
    # Skipping the preload loop at main+0x5beea8 leaves the acquire/release pair
    # (0x5bee98 / 0x5bf770) and list free (0x5bf774) balanced and keeps the cache map
    # empty so every shader compiles and links cleanly from the GLSL sources in data.dat.
    'cdb74e938b168e722b2ad100a9b8ee04': [
        (0x5beea8, '60450054', '2b020014', 'PhyreEngine GL shader cache preload: skip pre-baked 0x8e21 glProgramBinary loop so shaders compile from GLSL source'),
    ],
}

BINDING = [
    {'what': 'PhyreEngine GL shader cache preload: skip pre-baked 0x8e21 glProgramBinary loop', 'now': 'build', 'goal': 'engine', 'purpose': 'shaders',
     'checked': 'Labyrinth of Galleria 1.0.2 main (PhyreEngine GL), 2026-12-10',
     'why': 'PhyreEngine unconditionally populates its GL program cache map from console-cooked 0x8e21 program binaries without checking GL_LINK_STATUS or driver extensions, '
            'so no GL layer query spoof can trigger the GLSL source fallback; skipping the preload loop restores the engine\'s own GLSL compilation path. A function-matched '
            'engine cut could carry this across other PhyreEngine OpenGL titles once a second build is available',
     'blocked': 'only one PhyreEngine OpenGL main is in the repository to fingerprint'},
]

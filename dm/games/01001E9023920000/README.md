# Trails in the Sky 1st Chapter — Clouded Leopard build (`01001E9023920000`)

<!-- PEANUTS -->
The profile targets update **1.0.6.1 (`v393216`)** only: SDK 19.3.13, NVN, and the build IDs in [game.tsv](game.tsv). It is the same game as [the Nihon Falcom build](../01002C9022770000/README.md) (SDK 21.4.4) and not the same build: all three modules (`main`, `subsdk0`, `sdk`) differ, so that profile's patches, cuts and observation gates do not run here, and its shader keys are a separate table. The publisher is Clouded Leopard; the RomFS carries Korean, Simplified Chinese and Traditional Chinese scripts (`script_kr`, `script_sc`, `script_tc`) next to the shared assets.

The shader split of its RomFS and `main` gives 6,600 keys, 6,594 of them the same keys as the Falcom build's tables; 6 are new to this build. The tables name the RomFS file each shader sits in; they contain no shader programs. Prepare uses the player's own dump.

The memory keys are the survey's reading of what `main` asks for: a 5 GB block with a large alias region, and the application pool rounded down as the Falcom build's. The heap check (the Mac `heap_check` of `scripts/build_ipa_from_nsp.py`) has not run, so `mem_reserve` and `mem_alias` differ from the Falcom profile's 18.75 GB and 16 GiB and are the first thing to check if the game cannot allocate its heap. These are reservation sizes, not physical RAM measurements.

Not yet run on a device: the profile is the survey's, the shader library builds (6,600 shaders, every module valid for `spirv-val --target-env vulkan1.3`) and the pack is made. Bring-up comes next.

## Found on this game

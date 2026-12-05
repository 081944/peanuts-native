# Trails in the Sky 1st Chapter — Clouded Leopard build (`01001E9023920000`)

<!-- PEANUTS -->
The profile targets update **1.0.6.1 (`v393216`)** only: SDK 19.3.13, NVN, and the build IDs in [game.tsv](game.tsv). It is the same game as [the Nihon Falcom build](../01002C9022770000/README.md) (SDK 21.4.4) and not the same build: all three modules (`main`, `subsdk0`, `sdk`) differ, so that profile's patches, cuts and observation gates do not run here, and its shader keys are a separate table. The publisher is Clouded Leopard; the RomFS carries Korean, Simplified Chinese and Traditional Chinese scripts (`script_kr`, `script_sc`, `script_tc`) next to the shared assets.

The shader split of its RomFS and `main` gives 6,600 keys, 6,594 of them the same keys as the Falcom build's tables; 6 are new to this build. The tables name the RomFS file each shader sits in; they contain no shader programs. Prepare uses the player's own dump.

The memory keys are the Falcom profile's (18.75 GB block, 16 GiB alias, 256 MB stack, `app_pool` 0xCD500000): the survey's first reading (5 GB with a 4.375 GB alias) left a 128 MB heap region, and on the Thor `main` asked `SetHeapSize 0x81200000` at `nninitStartup` and aborted with Result 0x1003 at `main+0x570800` (`SetHeapSize OOM: req 0x81200000 > cap 0x8000000`). With the Falcom keys the heap region is 2.625 GB and the request succeeds. The heap check (the Mac `heap_check` of `scripts/build_ipa_from_nsp.py`) has not run, so these are reservation sizes taken from the same engine, not measurements.

Brought up on an AYN Thor (Adreno 740) with **Turnip T30** (Mr. Purple Turnip, `PurpleVK 26.3.0-devel (git-62ac221a33)`, driver ID 18): update 1.0.6.1 over the base `.nup`, the title screen (`Ver.1.0.6.1`) draws, New Game reaches the opening cutscenes with the Simplified Chinese subtitles, 60 FPS. The system Adreno driver (ID 8, `69e13475cb`, 12/27/23) also reaches the title screen and the opening cutscenes; it has not been played far enough to say whether the 3D field stays black as it does with the Falcom build's 1.0.7. Not tested: save and load, a battle, the field after the opening, `gpu_timestamps segment` (the Falcom profile's dynamic-resolution key, which this profile does not carry yet).

## Found on this game

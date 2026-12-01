#!/usr/bin/env python3
"""Builds one game's APK: android/games/<title ID>/config.json names its package suffix, label and paths.

    python3 scripts/build_game_apk.py --game 01002A000CD48000

The APK is dev.nxnative.android.<slug> ("Resident Evil 6" here), installs beside the Peanuts test app,
and opens straight into the game (android/app/src/main/java/dev/nxnative/android/AutoLaunch.java).
The game, pack and save paths stay where the config says; no game data goes into the APK.

The on-device packer needs a stage built on the Mac/Linux (android/ONDEVICE.md); without one (or with
"pack_engine": "fake" in the config) the APK is built with the simulated engine, which only affects
"Prepare" on the phone: an existing pack still runs.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True, help="title ID of the profile in dm/games (16 upper-case hex digits)")
    ap.add_argument("--pack-engine", choices=("native", "fake"), help="override config.json's pack_engine")
    args = ap.parse_args()

    title = args.game
    if not re.fullmatch(r"[0-9A-F]{16}", title):
        sys.exit(f"--game must be a title ID (16 upper-case hex digits), not {title}")
    profile = REPO / "dm" / "games" / title / "game.tsv"
    if not profile.is_file():
        sys.exit(f"dm/games/{title}/game.tsv is missing: the APK can only carry a game the repository has a profile for")

    game_dir = REPO / "android" / "games" / title
    config_file = game_dir / "config.json"
    if not config_file.is_file():
        sys.exit(f"android/games/{title}/config.json is missing")
    cfg = json.loads(config_file.read_text(encoding="utf-8"))
    slug = cfg.get("slug", "")
    if not re.fullmatch(r"[a-z][a-z0-9]*", slug):
        sys.exit(f"config.json: slug must be lower-case letters and digits, not {slug!r}")
    label = cfg.get("label", slug)
    auto_file = game_dir / "assets" / "peanuts-auto.json"
    if not auto_file.is_file():
        sys.exit(f"android/games/{title}/assets/peanuts-auto.json is missing")
    for key in ("game", "pack", "save"):
        if not cfg.get(key):
            sys.exit(f"config.json: {key} is missing")
    runtime = json.loads(auto_file.read_text(encoding="utf-8"))
    for key in ("game", "pack", "save"):
        if runtime.get(key) != cfg.get(key):
            sys.exit(f"android/games/{title}/assets/peanuts-auto.json: {key} differs from config.json")

    engine = args.pack_engine or cfg.get("pack_engine", "fake")
    if engine not in ("native", "fake"):
        sys.exit(f"config.json: pack_engine must be native or fake, not {engine!r}")
    stage = cfg.get("pack_stage") or os.environ.get("NX_PACK_STAGE")
    if engine == "native" and not stage:
        sys.exit("pack_engine native needs pack_stage in config.json or NX_PACK_STAGE")

    app = REPO / "android" / "app"
    gradlew = app / ("gradlew.bat" if os.name == "nt" else "gradlew")
    cmd = [
        str(gradlew), "assembleDebug",
        f"-PnxGames={title}",
        "-PnxApp=peanuts",
        f"-PnxAppId={slug}",
        f"-PnxAutoGame={title}",
        f"-PnxLabel={label}",
        f"-PnxPackEngine={engine}",
    ]
    if stage:
        cmd.append(f"-PnxPackStage={stage}")
    if "generic_host" in cfg:
        if not isinstance(cfg["generic_host"], bool):
            sys.exit("config.json: generic_host must be a boolean")
        cmd.append(f"-PnxGenericHost={str(cfg['generic_host']).lower()}")
    version = cfg.get("version")
    if version:
        cmd.append(f"-PnxVersion={version}")

    print(f"Building {label} ({title}) as dev.nxnative.android.{slug}")
    subprocess.run(cmd, cwd=app, check=True)

    apks = sorted((REPO / "android" / "app" / "build" / "outputs" / "apk" / "debug").glob("*.apk"),
                  key=lambda p: p.stat().st_mtime)
    if not apks:
        sys.exit("the build finished but no APK is in android/app/build/outputs/apk/debug")
    apk = apks[-1]
    out_dir = game_dir / "out"
    out_dir.mkdir(parents=True, exist_ok=True)
    out = out_dir / f"{slug}.apk"
    shutil.copy2(apk, out)
    print(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

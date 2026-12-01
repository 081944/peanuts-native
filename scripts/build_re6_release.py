#!/usr/bin/env python3
"""Build the signed, non-debuggable dedicated RE6 APK with the existing mod runtime."""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
TITLE = "01002A000CD48000"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--signing-config", type=Path, default=ROOT / ".local/signing/release.json")
    parser.add_argument("--version", default="1.0.2-mods.2")
    parser.add_argument("--version-code", type=int, default=20261202)
    args = parser.parse_args()
    if args.version_code < 1:
        parser.error("Version code must be positive")
    cfg = json.loads(args.signing_config.read_text(encoding="utf-8"))
    store = Path(cfg["store_file"])
    if not store.is_absolute():
        store = args.signing_config.resolve().parent / store
    if not store.is_file():
        raise ValueError("Release keystore is missing")
    env = os.environ.copy()
    env.update(NX_SIGN_STORE=str(store), NX_SIGN_ALIAS=cfg["key_alias"], NX_SIGN_PASS=cfg["store_password"],
               PYTHONUTF8="1")
    app = ROOT / "android/app"
    gradlew = app / ("gradlew.bat" if os.name == "nt" else "gradlew")
    command = [str(gradlew), "assembleRelease", "lintRelease", f"-PnxGames={TITLE}",
               "-PnxApp=peanuts", "-PnxAppId=re6", f"-PnxAutoGame={TITLE}",
               "-PnxLabel=Resident Evil 6", "-PnxRelease=true", "-PnxGenericHost=false",
               "-PnxPackEngine=fake", f"-PnxVersion={args.version}", f"-PnxVersionCode={args.version_code}",
               "--console=plain"]
    subprocess.run(command, cwd=app, env=env, check=True)
    source = app / "build/outputs/apk/release/nxnative-release.apk"
    output = ROOT / f"android/games/{TITLE}/out/re6.apk"
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source, output)
    print(f"Signed RE6 release: {output}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(f"[RED] {error}")

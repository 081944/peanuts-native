#!/usr/bin/env python3
"""Extracts a program's ExeFS from an NSP with the user's own keys.

    python3 scripts/extract_exefs.py --nsp <game or update.nsp> --keys <prod.keys> --out <dump folder>

Writes <out>/exefs (and control.nacp/icon.jpg when the NSP has them). A base NSP and an update
NSP both work: an update's code section is complete on its own, while its RomFS is a patch and is
not extracted. Keys are read from the path given and are never copied into the repository.
The tool is dm/tools/nx_extract_exefs (C#, LibHac); the first run builds it with dotnet.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
PROJECT = REPO / "dm" / "tools" / "nx_extract_exefs" / "nx_extract_exefs.csproj"
DLL = PROJECT.parent / "bin" / "Release" / "net9.0" / "nx_extract_exefs.dll"


def build() -> None:
    if not shutil.which("dotnet"):
        sys.exit("dotnet is needed to build dm/tools/nx_extract_exefs (a .NET 9 SDK or newer)")
    sources = [PROJECT, PROJECT.parent / "Program.cs"]
    if DLL.is_file() and all(DLL.stat().st_mtime >= p.stat().st_mtime for p in sources if p.is_file()):
        return
    subprocess.run(["dotnet", "build", "-c", "Release", str(PROJECT)], check=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--nsp", required=True, help="the game's or update's NSP")
    ap.add_argument("--keys", required=True, help="prod.keys (title.keys is not needed: the NSP carries its tickets)")
    ap.add_argument("--out", required=True, help="the dump folder to write exefs/ into")
    ap.add_argument("--force", action="store_true", help="replace an existing exefs/")
    args = ap.parse_args()

    nsp = Path(args.nsp)
    keys = Path(args.keys)
    out = Path(args.out)
    if not nsp.is_file():
        sys.exit(f"{nsp} is missing")
    if not keys.is_file():
        sys.exit(f"{keys} is missing")
    exefs = out / "exefs"
    if exefs.exists() and not args.force:
        sys.exit(f"{exefs} exists: pass --force to replace it")

    build()
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run(["dotnet", str(DLL), str(keys), str(nsp), "-", str(out), "--exefs-only"], check=True)

    made = out / "ExeFS"
    if not made.is_dir():
        sys.exit(f"the extractor wrote no {made}")
    # On Windows ExeFS and exefs are the same directory: rename through a temporary name for the
    # lower-case spelling, and never rmtree it as if it were a different directory.
    same = os.path.normcase(str(made)) == os.path.normcase(str(exefs))
    if exefs.exists() and not same:
        shutil.rmtree(exefs)
    if made.name != exefs.name:
        tmp = out / "exefs.tmp"
        if tmp.exists():
            shutil.rmtree(tmp)
        os.rename(made, tmp)
        os.rename(tmp, exefs)
    print(exefs)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

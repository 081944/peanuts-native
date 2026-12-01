#!/usr/bin/env python3
"""Prepare P5R companion map assets beside the user's dump, never inside the repository."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'dm/games/01004B10157F2000'))
import map_assets


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cpk', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path)
    args = parser.parse_args()
    if args.out.resolve() == ROOT or ROOT in args.out.resolve().parents:
        parser.error('extracted maps must stay beside the game dump')
    try:
        map_assets.build(args.cpk, args.out)
    except (OSError, ValueError) as error:
        parser.exit(1, f'error: {error}\n')


if __name__ == '__main__':
    main()

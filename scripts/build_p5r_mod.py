#!/usr/bin/env python3
"""Build P5R's reviewed expanded-costume mod from the user's original mod and pristine update CPKs."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'dm' / 'games' / '01004B10157F2000'))
import mod_archive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source-cpk', required=True, type=Path)
    parser.add_argument('--vanilla-cpk', required=True, type=Path)
    parser.add_argument('--out', required=True, type=Path, help='a new mod folder outside the repository')
    args = parser.parse_args()
    output = args.out.resolve()
    if output == ROOT or ROOT in output.parents:
        parser.error('game resources must stay outside the repository, beside the ROM dump')
    try:
        mod_archive.build(args.source_cpk, args.vanilla_cpk, output)
    except (OSError, ValueError) as error:
        parser.exit(1, f'error: {error}\n')


if __name__ == '__main__':
    main()

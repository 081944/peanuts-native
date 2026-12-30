#!/usr/bin/env python3
"""Makes one game's launcher icon from its control icon (icon.jpg/icon.png).

    python3 scripts/make_game_icon.py --game 01002A000CD48000 --source "F:/Games/roms/RE6_extract/icon.jpg"

Writes android/games/<title ID>/res: full-size rounded-square mipmaps for both launcher icon slots.
The game's config.json names the resource ("icon": "ic_re6"), which the
per-game Gradle hook sets as the APK's android:icon / android:roundIcon.
"""
import argparse
import json
import re
import sys
from pathlib import Path

from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parent.parent
LEGACY = {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}


def square(img: Image.Image) -> Image.Image:
    w, h = img.size
    side = min(w, h)
    return img.crop(((w - side) // 2, (h - side) // 2, (w + side) // 2, (h + side) // 2))


def rounded_square(img: Image.Image, size: int) -> Image.Image:
    # Supersample the corner mask; the artwork fills the complete square without an inset or border.
    scale = 4
    out = img.resize((size, size), Image.Resampling.LANCZOS).convert("RGBA")
    mask = Image.new("L", (size * scale, size * scale), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size * scale - 1, size * scale - 1), radius=size * scale * 0.14, fill=255)
    mask = mask.resize((size, size), Image.Resampling.LANCZOS)
    out.putalpha(mask)
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", required=True)
    ap.add_argument("--source", required=True)
    ap.add_argument("--name", help="resource name (default: config.json's icon)")
    args = ap.parse_args()

    title = args.game
    if not re.fullmatch(r"[0-9A-F]{16}", title):
        sys.exit(f"--game must be a title ID (16 upper-case hex digits), not {title}")
    game_dir = REPO / "android" / "games" / title
    config_file = game_dir / "config.json"
    if not config_file.is_file():
        sys.exit(f"android/games/{title}/config.json is missing")
    cfg = json.loads(config_file.read_text(encoding="utf-8"))
    name = args.name or cfg.get("icon")
    if not name or not re.fullmatch(r"[a-z][a-z0-9_]*", name):
        sys.exit("the icon name must be lower-case letters, digits and _, e.g. ic_re6 (config.json's icon)")
    if not cfg.get("icon"):
        cfg["icon"] = name
        config_file.write_text(json.dumps(cfg, indent=2) + "\n", encoding="utf-8")
        print(f"config.json: icon = {name}")

    src = Path(args.source)
    if not src.is_file():
        sys.exit(f"{src} is missing")
    img = square(Image.open(src).convert("RGB"))
    res = game_dir / "res"
    for density, size in LEGACY.items():
        d = res / f"mipmap-{density}"
        d.mkdir(parents=True, exist_ok=True)
        icon = rounded_square(img, size)
        icon.save(d / f"{name}.png")
        icon.save(d / f"{name}_round.png")   # Android's roundIcon slot uses the same fixed shape.
        (d / f"{name}_foreground.png").unlink(missing_ok=True)
    # An adaptive icon inherits the device's mask (a circle on Thor), overriding the requested shape.
    (res / "mipmap-anydpi-v26" / f"{name}.xml").unlink(missing_ok=True)
    print(res)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

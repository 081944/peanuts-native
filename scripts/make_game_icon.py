#!/usr/bin/env python3
"""Makes one game's launcher icon from its control icon (icon.jpg/icon.png).

    python3 scripts/make_game_icon.py --game 01002A000CD48000 --source "F:/Games/roms/RE6_extract/icon.jpg"

Writes android/games/<title ID>/res: legacy mipmaps, round mipmaps, an adaptive icon for API 26+,
and its background colour. The game's config.json names the resource ("icon": "ic_re6"), which the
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
FOREGROUND = {"mdpi": 108, "hdpi": 162, "xhdpi": 216, "xxhdpi": 324, "xxxhdpi": 432}


def square(img: Image.Image) -> Image.Image:
    w, h = img.size
    side = min(w, h)
    return img.crop(((w - side) // 2, (h - side) // 2, (w + side) // 2, (h + side) // 2))


def round_icon(img: Image.Image, size: int) -> Image.Image:
    out = img.resize((size, size), Image.LANCZOS).convert("RGBA")
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, size - 1, size - 1), fill=255)
    out.putalpha(mask)
    return out


def background(img: Image.Image) -> str:
    w, h = img.size
    pts = [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1), (w // 2, 0), (w // 2, h - 1), (0, h // 2), (w - 1, h // 2)]
    cs = [img.getpixel(p)[:3] for p in pts]
    r = sum(c[0] for c in cs) // len(cs)
    g = sum(c[1] for c in cs) // len(cs)
    b = sum(c[2] for c in cs) // len(cs)
    return f"#{r:02x}{g:02x}{b:02x}"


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
        img.resize((size, size), Image.LANCZOS).save(d / f"{name}.png")
        round_icon(img, size).save(d / f"{name}_round.png")
    # API 26+: the game icon on a background it was drawn on (the adaptive mask keeps the middle)
    bg = background(img)
    for density, size in FOREGROUND.items():
        d = res / f"mipmap-{density}"
        d.mkdir(parents=True, exist_ok=True)
        canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        inner = int(size * 0.66)
        canvas.paste(img.resize((inner, inner), Image.LANCZOS), ((size - inner) // 2, (size - inner) // 2))
        canvas.save(d / f"{name}_foreground.png")
    anydpi = res / "mipmap-anydpi-v26"
    anydpi.mkdir(parents=True, exist_ok=True)
    (anydpi / f"{name}.xml").write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
        f'    <background android:drawable="@color/{name}_background" />\n'
        f'    <foreground android:drawable="@mipmap/{name}_foreground" />\n'
        '</adaptive-icon>\n',
        encoding="utf-8")
    values = res / "values"
    values.mkdir(parents=True, exist_ok=True)
    (values / "colors.xml").write_text(
        '<?xml version="1.0" encoding="utf-8"?>\n'
        '<resources>\n'
        f'    <color name="{name}_background">{bg}</color>\n'
        '</resources>\n',
        encoding="utf-8")
    print(res)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

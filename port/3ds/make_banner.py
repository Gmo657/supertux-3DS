#!/usr/bin/env python3
"""Bannière 256x128 du menu HOME : le logo du jeu sur fond bleu."""
import sys
from PIL import Image, ImageDraw

logo_path, out = sys.argv[1], sys.argv[2]
banner = Image.new("RGBA", (256, 128))
draw = ImageDraw.Draw(banner)
for y in range(128):
    draw.line([(0, y), (255, y)], fill=(30 + y // 3, 90 + y // 2, 170 + y // 2, 255))
logo = Image.open(logo_path).convert("RGBA")
logo = logo.crop(logo.getbbox())
logo.thumbnail((240, 116), Image.LANCZOS)
banner.alpha_composite(logo, ((256 - logo.width) // 2, (128 - logo.height) // 2))
banner.save(out, "PNG")

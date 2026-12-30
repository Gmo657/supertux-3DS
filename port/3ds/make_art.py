#!/usr/bin/env python3
"""Icône 48x48 et bannière 256x128 du menu HOME, à partir des images du jeu.
   make_art.py dossier_data icone.png banniere.png"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

data, icon_path, banner_path = sys.argv[1:4]


def art(name):
    return Image.open(os.path.join(data, name)).convert("RGBA")


def sky(width, height, top, bottom):
    image = Image.new("RGBA", (width, height))
    draw = ImageDraw.Draw(image)
    for y in range(height):
        mix = y / (height - 1)
        draw.line([(0, y), (width, y)],
                  fill=tuple(round(a + (b - a) * mix) for a, b in zip(top, bottom)) + (255,))
    return image


def fit(image, width, height):
    image = image.crop(image.getbbox())
    image.thumbnail((width, height), Image.LANCZOS)
    return image


# Icône : le Tux officiel sur fond de ciel (le menu HOME n'a pas de transparence).
icon = sky(48, 48, (30, 90, 180), (150, 210, 250))
tux = fit(art("images/engine/icons/supertux-256x256.png"), 47, 47)
icon.alpha_composite(tux, ((48 - tux.width) // 2, (48 - tux.height) // 2))
icon.convert("RGB").save(icon_path)

# Bannière : ciel, collines enneigées, logo, Tux et la signature du portage.
banner = sky(256, 128, (24, 70, 160), (140, 205, 250))
hills = art("images/background/antarctic/snowy_trees.png")
hills = hills.crop(hills.getbbox()).resize((256, 56), Image.LANCZOS)
banner.alpha_composite(hills, (0, 72))
logo = fit(art("images/engine/menu/logo_3ds.png"), 150, 100)
banner.alpha_composite(logo, (12 + (150 - logo.width) // 2, 4 + (100 - logo.height) // 2))
tux = fit(art("images/engine/icons/supertux-256x256.png"), 88, 90)
banner.alpha_composite(tux, (162, 16))
font = ImageFont.truetype(os.path.join(data, "fonts/SuperTux-Medium.ttf"), 14)
draw = ImageDraw.Draw(banner)
draw.rectangle([0, 109, 255, 127], fill=(18, 52, 112, 255))
draw.text((128, 118), "3DS port by Gmo657", font=font, anchor="mm", fill=(255, 255, 255, 255))
banner.save(banner_path)

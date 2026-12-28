#!/usr/bin/env python3
"""Prépare les données du jeu pour la 3DS.

Copie data/ sans le son (coupé pour l'instant) et réduit de moitié les images
de data/images. La liste des images réduites est écrite dans
images/halved.txt : le jeu continue ainsi à raisonner en taille d'origine.
Les images de largeur ou hauteur impaire sont gardées telles quelles.

usage : prepare_data.py data_source dossier_de_sortie
"""
import shutil
import sys
from pathlib import Path

from PIL import Image

SKIP = {"music", "sounds", "speech"}

src, out = Path(sys.argv[1]), Path(sys.argv[2])
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(src, out, ignore=lambda d, names: SKIP & set(names) if Path(d) == src else set())

halved = []
for path in sorted((out / "images").rglob("*.png")):
    with Image.open(path) as image:
        width, height = image.size
        if width % 2 or height % 2:
            continue
        # « RGBa » : alpha prémultiplié, pour éviter des bords sombres.
        small = image.convert("RGBA").convert("RGBa").resize((width // 2, height // 2), Image.BOX)
    small.convert("RGBA").save(path)
    halved.append(path.relative_to(out).as_posix())

(out / "images" / "halved.txt").write_text("".join(p + "\n" for p in halved))
print(f"{len(halved)} images réduites")

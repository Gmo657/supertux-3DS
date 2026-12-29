#!/usr/bin/env python3
"""Prépare les données du jeu pour la 3DS.

Copie data/, ré-encode le son en mono 22 kHz (moins de place et de calcul) et
réduit de moitié les images de data/images. La liste des images réduites est écrite dans
images/halved.txt : le jeu continue ainsi à raisonner en taille d'origine.
Les images de largeur ou hauteur impaire sont gardées telles quelles.
Toutes sont ensuite enregistrées en QOI, bien plus rapide à décoder que le PNG
sur 3DS. Elles gardent leur nom en .png : SDL_image reconnaît le contenu.

usage : prepare_data.py data_source dossier_de_sortie
"""
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image



def shrink_audio(path):
    """Même nom et même format : les fichiers .music donnent les boucles en secondes."""
    codec = ["libvorbis", "-q:a", "1"] if path.suffix == ".ogg" else ["pcm_s16le"]
    tmp = path.with_name("tmp_" + path.name)
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(path), "-vn", "-map_metadata", "-1",
                    "-fflags", "+bitexact", "-ac", "1", "-ar", "22050", "-c:a", *codec, str(tmp)],
                   check=True)
    tmp.replace(path)


def to_qoi(path):
    tmp = path.with_name(path.stem + ".tmp.qoi")
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", str(path), "-pix_fmt", "rgba",
                    "-frames:v", "1", "-c:v", "qoi", "-f", "image2", str(tmp)], check=True)
    tmp.replace(path)

src, out = Path(sys.argv[1]), Path(sys.argv[2])
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(src, out)

sounds = [p for p in out.rglob("*") if p.suffix in (".ogg", ".wav")]
with ThreadPoolExecutor() as pool:
    list(pool.map(shrink_audio, sounds))
print(f"{len(sounds)} sons ré-encodés")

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

# Logo de l'écran du bas : affiché pixel pour pixel, donc hors de halved.txt.
with Image.open(src / "images/engine/menu/logo_3ds.png") as logo:
    logo.convert("RGBa").resize((200, 120), Image.LANCZOS).convert("RGBA").save(
        out / "images/engine/menu/logo_bas.png")

(out / "images" / "halved.txt").write_text("".join(p + "\n" for p in halved))
print(f"{len(halved)} images réduites")

images = sorted(out.rglob("*.png"))
with ThreadPoolExecutor() as pool:
    list(pool.map(to_qoi, images))
print(f"{len(images)} images en QOI")

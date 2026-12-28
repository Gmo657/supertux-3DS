# SuperTux 0.7.0.1 sur New 3DS (en cours)

Rien n'est encore jouable. Étapes prévues :

1. ✅ Compiler avec devkitARM (`port/3ds/build.sh`, lancé par GitHub Actions) : produit un `.3dsx` qui n'embarque pas encore les données du jeu.
2. Écrire un rendu citro2d (le rendu SDL sur 3DS est logiciel).
3. ✅ Réduire les images de moitié (`port/3ds/prepare_data.py`) et les inclure dans le `.3dsx` ; journal dans `sdmc:/3ds/supertux2/log.txt`. À essayer sur console.
4. Son, commandes, mémoire.

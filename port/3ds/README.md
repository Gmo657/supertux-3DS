# SuperTux 0.7.0.1 sur New 3DS (en cours)

Compilé par GitHub Actions (`port/3ds/build.sh`), qui produit une `.cia` et un `.3dsx` contenant les données du jeu.

- **CIA (conseillée)** : à installer avec FBI. Elle demande le mode mémoire étendue de la New 3DS (178 Mo), 804 MHz et le cache L2 (`port/3ds/cia.rsf`).
- `.3dsx` : se lance depuis le Homebrew Launcher, avec la mémoire que celui-ci accorde.

- Affichage par la puce graphique (citro2d), images réduites de moitié, pas d'éclairage.
- Son sur la puce son (ndsp), ré-encodé en mono 22 kHz. **Il faut `sdmc:/3ds/dspfirm.cdc`** : lancer une fois l'homebrew DSP1 sur la console. Sans ce fichier, le jeu est muet.
- Journaux : `sdmc:/3ds/supertux2/log.txt` et `etapes.txt`.

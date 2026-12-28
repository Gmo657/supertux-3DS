#!/bin/bash
# Lance le .3dsx dans l'émulateur Azahar (sur GitHub Actions) et relève les étapes.
# usage : emulate.sh fichier.3dsx
set -u
GAME=$(realpath "$1")
sudo apt-get update -qq
sudo apt-get install -y -qq xvfb libgl1-mesa-dri libfuse2t64 libjack-jackd2-0 libpulse0 libasound2t64 libegl1 libopengl0 libxkbcommon-x11-0 \
  libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 libxcb-shape0 libxcb-xinerama0 >/dev/null
echo "== Fichiers d'Azahar"
gh release view --repo azahar-emu/azahar --json tagName,assets --jq '.tagName, .assets[].name'
mkdir -p emu && cd emu
gh release download --repo azahar-emu/azahar --pattern '*.AppImage' --clobber || exit 1
APP=$(ls *.AppImage | grep -vi -e wayland -e room | head -1); echo "choisi : $APP"
chmod +x "$APP"
DATA=$HOME/.local/share/azahar-emu
mkdir -p "$DATA/sdmc/3ds" # présent sur une vraie carte SD
APPIMAGE_EXTRACT_AND_RUN=1 LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a "./$APP" "$GAME" > emu.log 2>&1 &
for t in 30 90 180 300; do
  sleep $((t - ${prev:-0})); prev=$t
  echo "== Après $t s"
  cat "$DATA/sdmc/3ds/supertux2/etapes.txt" 2>/dev/null || echo "(pas de etapes.txt)"
  pgrep -f azahar >/dev/null || { echo "l'émulateur s'est arrêté"; break; }
done
echo "== log.txt du jeu"; tail -n 60 "$DATA/sdmc/3ds/supertux2/log.txt" 2>/dev/null
echo "== Journal de l'émulateur"
grep -iE 'critical|error|unmapped|fatal|break|panic|exception' "$DATA"/log/*.txt emu.log 2>/dev/null | tail -n 40 | cut -c1-200
tail -n 15 emu.log | cut -c1-200

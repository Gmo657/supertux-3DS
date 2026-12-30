#!/bin/bash
# Lance le jeu (.cxi ou .3dsx) dans l'émulateur Azahar (sur GitHub Actions) et relève les étapes.
# usage : emulate.sh fichier.cxi
set -u
GAME=$(realpath "$1")
sudo apt-get update -qq
sudo apt-get install -y -qq xvfb imagemagick xdotool libgl1-mesa-dri libfuse2t64 libjack-jackd2-0 libpulse0 libasound2t64 libegl1 libopengl0 libxkbcommon-x11-0 \
  binutils-arm-none-eabi libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 libxcb-shape0 libxcb-xinerama0 >/dev/null
echo "== Fichiers d'Azahar"
gh release view --repo azahar-emu/azahar --json tagName,assets --jq '.tagName, .assets[].name'
mkdir -p emu && cd emu
gh release download --repo azahar-emu/azahar --pattern '*.AppImage' --clobber || exit 1
APP=$(ls *.AppImage | grep -vi -e wayland -e room | head -1); echo "choisi : $APP"
chmod +x "$APP"
DATA=$HOME/.local/share/azahar-emu
mkdir -p "$DATA/sdmc/3ds" # présent sur une vraie carte SD
SD=$DATA/sdmc/3ds/supertux2
mkdir -p "$SD"
# L'émulateur simule la puce son : un fichier vide suffit (une vraie console
# a besoin du vrai, extrait par DSP1).
touch "$DATA/sdmc/3ds/dspfirm.cdc"
Xvfb :9 -screen 0 1280x960x24 >/dev/null 2>&1 &
export DISPLAY=:9 LIBGL_ALWAYS_SOFTWARE=1 APPIMAGE_EXTRACT_AND_RUN=1

capture() { import -window root -resize 640x480 -quality 45 "$1.jpg"; }

essai() { # nom niveau
  echo "== Essai : $1"
  rm -f "$SD/niveau.txt" "$SD/etapes.txt"
  [ -n "$2" ] && echo "$2" > "$SD/niveau.txt"
  setsid "./$APP" "$GAME" > emu.log 2>&1 &
  local emu=$!
  sleep 130
  # Appuyer sur A (touche « a » d'Azahar) pour passer l'écran de titre du niveau,
  # puis avancer vers la droite.
  if [ -n "$2" ]; then
    xdotool mousemove 640 400 click 1
    capture "$1-1-intro"
    xdotool keydown a; sleep 0.5; xdotool keyup a; sleep 6
    capture "$1-2-depart"
    xdotool keydown Right; sleep 2; xdotool keyup Right; sleep 1
    capture "$1-3-apres"
    sleep 15
    xdotool keydown m; sleep 0.5; xdotool keyup m; sleep 3
    # Pleine résolution, écrans seuls, pour juger les textures et les textes.
    import -window root -crop 420x500+430+225 -quality 55 "$1-4-pause.jpg"
  fi
  cat "$SD/etapes.txt" 2>/dev/null || echo "(pas de etapes.txt)"
  capture "$1"
  echo "accès mémoire invalides avant fermeture : $(cat "$DATA"/log/*.txt 2>/dev/null | grep -c unmapped)"
  cat "$DATA"/log/*.txt 2>/dev/null | grep -m5 unmapped | cut -c1-200
  if [ -f ../supertux2.elf ]; then
    for pc in $(cat "$DATA"/log/*.txt 2>/dev/null | grep unmapped | grep -o 'PC 0x[0-9A-F]*' | cut -c4- | sort | uniq -c | sort -rn | head -8 | awk '{print $2}'); do
      echo "$pc : $(arm-none-eabi-addr2line -Cfip -e ../supertux2.elf "$pc" | tr '\n' ' ')"
    done
  fi
  pgrep -f azahar >/dev/null || echo "l'émulateur s'est arrêté"
  # Tout le groupe : sinon l'essai précédent tourne encore et fausse les mesures.
  kill -- -"$emu" 2>/dev/null; pkill -f -i azahar; sleep 5
}
essai menu ""
essai niveau /levels/world1/welcome_antarctica.stl

echo "== log.txt du jeu"; tail -n 60 "$DATA/sdmc/3ds/supertux2/log.txt" 2>/dev/null
echo "== Journal de l'émulateur"
grep -iE 'critical|error|unmapped|fatal|break|panic|exception' "$DATA"/log/*.txt emu.log 2>/dev/null | tail -n 40 | cut -c1-200
tail -n 15 emu.log | cut -c1-200

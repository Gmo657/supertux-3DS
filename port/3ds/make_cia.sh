#!/bin/bash
# Emballe le jeu compilé en .cia (à installer) et en .cxi (pour l'émulateur).
# makerom et bannertool sont compilés depuis leurs sources.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=$ROOT/build-3ds

git clone -q --depth 1 --branch makerom-v0.18.4 https://github.com/3DSGuy/Project_CTR "$B/src/ctr"
make -C "$B/src/ctr/makerom" deps >/dev/null
make -C "$B/src/ctr/makerom" -j"$(nproc)" >/dev/null
MAKEROM=$B/src/ctr/makerom/bin/makerom

git clone -q https://github.com/carstene1ns/3ds-bannertool "$B/src/bannertool"
git -C "$B/src/bannertool" checkout -q 734d33be79fd3f8c29c6296158f06ac7c5ca9dcb
(cd "$B/src/bannertool/source" &&
  g++ -O2 -std=c++17 -DVERSION='"1.2.3"' -DSTBI_ONLY_PNG -DSTBI_NO_LINEAR -DSTBI_NO_STDIO \
    -DSTB_VORBIS_NO_PUSHDATA_API -DSTB_VORBIS_NO_STDIO -DDR_WAV_NO_STDIO -I. -Ipc \
    ./*.cpp 3ds/*.cpp pc/*.cpp -o ../bannertool)
BANNERTOOL=$B/src/bannertool/bannertool

# Petite fanfare du jeu, jouée quand on sélectionne la bannière (3 s au plus).
ffmpeg -v error -y -i "$ROOT/data/sounds/welldone.ogg" -t 2.9 -af afade=t=out:st=2.4:d=0.5 \
  -ar 22050 -ac 2 -c:a pcm_s16le "$B/banner.wav"
"$BANNERTOOL" makebanner -i "$B/banner.png" -a "$B/banner.wav" -o "$B/banner.bnr"

common=(-rsf "$ROOT/port/3ds/cia.rsf" -target t -exefslogo -elf "$B/supertux/supertux2.elf"
  -icon "$B/supertux2.smdh" -banner "$B/banner.bnr" -DAPP_ROMFS="$B/romfs")
"$MAKEROM" -f cia -o "$B/supertux2.cia" "${common[@]}"
"$MAKEROM" -f ncch -o "$B/supertux2.cxi" "${common[@]}"
ls -l "$B/supertux2.cia" "$B/supertux2.cxi"

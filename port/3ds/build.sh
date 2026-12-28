#!/bin/bash
# Compilation de SuperTux pour 3DS (dans l'image devkitpro/devkitarm).
# Étape 1 : relever tout ce qui ne compile pas encore.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
PREFIX=$ROOT/build-3ds/deps
TOOLCHAIN=$DEVKITPRO/cmake/3DS.cmake
mkdir -p "$PREFIX"

echo "== Paquets devkitPro"
for p in 3ds-cmake 3ds-pkg-config 3ds-sdl2 3ds-sdl2_image 3ds-sdl2_ttf 3ds-freetype \
         3ds-libpng 3ds-zlib 3ds-libogg 3ds-libvorbis 3ds-libvorbisidec; do
  dkp-pacman -S --needed --noconfirm "$p" >/dev/null 2>&1 && echo "ok       $p" || echo "MANQUANT $p"
done
echo "== Paquets 3DS disponibles"
dkp-pacman -Slq | grep '^3ds-' | tr '\n' ' '; echo

# Bibliothèques compilées depuis les sources
dep() { # nom dépôt tag options...
  local name=$1 url=$2 tag=$3; shift 3
  echo "== $name $tag"
  git clone -q --depth 1 --branch "$tag" "$url" "$ROOT/build-3ds/src/$name" &&
  cmake -S "$ROOT/build-3ds/src/$name" -B "$ROOT/build-3ds/obj/$name" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DCMAKE_BUILD_TYPE=Release "$@" >/dev/null &&
  cmake --build "$ROOT/build-3ds/obj/$name" -j"$(nproc)" --target install 2>&1 | grep -E 'error|Error' 
  [ "${PIPESTATUS[0]}" = 0 ] && echo "ok $name" || echo "ÉCHEC $name"
}
dep physfs https://github.com/icculus/physfs release-3.2.0 -DPHYSFS_BUILD_SHARED=OFF -DPHYSFS_BUILD_TEST=OFF
dep fmt https://github.com/fmtlib/fmt 11.0.2 -DFMT_TEST=OFF -DFMT_DOC=OFF
dep glm https://github.com/g-truc/glm 1.0.1 -DGLM_BUILD_TESTS=OFF -DBUILD_SHARED_LIBS=OFF

echo "== Configuration de SuperTux"
cmake -S "$ROOT" -B "$ROOT/build-3ds/supertux" \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$PREFIX" -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
  -DENABLE_OPENGL=OFF -DENABLE_NETWORKING=OFF -DUSE_SYSTEM_SDL2_TTF=ON \
  -DUSE_STATIC_SIMPLESQUIRREL=ON -DSUPERTUX_PCH=OFF -DBUILD_TESTING=OFF || exit 1

echo "== Compilation"
cmake --build "$ROOT/build-3ds/supertux" -j"$(nproc)" -- -k

#!/bin/bash
# Compilation de SuperTux pour 3DS (dans l'image devkitpro/devkitarm).
# Étape 1 : relever tout ce qui ne compile pas encore.
set -uo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
# L'image est jetable : on installe tout avec les bibliothèques 3DS.
PREFIX=$DEVKITPRO/portlibs/3ds
TOOLCHAIN=$DEVKITPRO/cmake/3DS.cmake
mkdir -p "$ROOT/build-3ds/src"
git config --global --add safe.directory "$ROOT"
git config --global advice.detachedHead false

echo "== Paquets devkitPro"
for p in 3ds-cmake 3ds-pkg-config 3ds-physfs 3ds-freetype \
         3ds-libpng 3ds-zlib 3ds-libogg; do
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
dep SDL2 https://github.com/libsdl-org/SDL release-2.32.8 -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF
dep SDL2_image https://github.com/libsdl-org/SDL_image release-2.8.8 -DBUILD_SHARED_LIBS=OFF \
  -DSDL2IMAGE_VENDORED=OFF -DSDL2IMAGE_SAMPLES=OFF \
  -DSDL2IMAGE_QOI=ON -DSDL2IMAGE_BACKEND_STB=OFF -DSDL2IMAGE_DEPS_SHARED=OFF
dep ogg https://github.com/xiph/ogg v1.3.5 -DBUILD_SHARED_LIBS=OFF -DBUILD_TESTING=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
dep vorbis https://github.com/xiph/vorbis v1.3.7 -DBUILD_SHARED_LIBS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
dep fmt https://github.com/fmtlib/fmt 11.0.2 -DFMT_TEST=OFF -DFMT_DOC=OFF
dep glm https://github.com/g-truc/glm 1.0.1 -DGLM_BUILD_TESTS=OFF -DBUILD_SHARED_LIBS=OFF

echo "== OpenAL réduit, sur la puce son de la 3DS"
git clone -q --depth 1 --branch 1.24.3 https://github.com/kcat/openal-soft "$ROOT/build-3ds/src/openal"
cp -r "$ROOT/build-3ds/src/openal/include/AL" "$PREFIX/include/"
"$DEVKITARM/bin/arm-none-eabi-gcc" -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft \
  -D__3DS__ -O2 -I"$PREFIX/include/AL" -I"$DEVKITPRO/libctru/include" \
  -c "$ROOT/port/3ds/openal_3ds.c" -o "$ROOT/build-3ds/openal_3ds.o" || exit 1
"$DEVKITARM/bin/arm-none-eabi-ar" rcs "$PREFIX/lib/libopenal.a" "$ROOT/build-3ds/openal_3ds.o"
cat > "$PREFIX/lib/pkgconfig/openal.pc" <<EOF
Name: OpenAL
Description: ndsp
Version: 1.24.3
Libs: -L$PREFIX/lib -lopenal
Cflags: -I$PREFIX/include -I$PREFIX/include/AL
EOF

# La 3DS n'a pas de bibliothèques partagées : les versions « SHARED » de Squirrel
# et simplesquirrel deviennent statiques (dans la copie jetable seulement).
SSQ=$ROOT/external/simplesquirrel
sed -i -E 's/(add_library\([^ ]+) SHARED/\1 STATIC/' "$SSQ/CMakeLists.txt" \
  "$SSQ/libs/squirrel/squirrel/CMakeLists.txt" "$SSQ/libs/squirrel/sqstdlib/CMakeLists.txt"

echo "== Configuration de SuperTux"
cmake -S "$ROOT" -B "$ROOT/build-3ds/supertux" \
  -DCMAKE_PROJECT_SUPERTUX_INCLUDE="$ROOT/port/3ds/compat.cmake" \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DCMAKE_BUILD_TYPE=Release \
  -DSUPERTUX_LTO=ON -DENABLE_OPENGL=OFF -DENABLE_NETWORKING=OFF \
  -DUSE_STATIC_SIMPLESQUIRREL=ON -DSQ_DISABLE_INSTALLER=ON -DSUPERTUX_PCH=OFF -DBUILD_TESTING=OFF || exit 1

echo "== Compilation"
cmake --build "$ROOT/build-3ds/supertux" -j"$(nproc)" -- -k || exit 1

echo "== Création du .3dsx"
python3 "$ROOT/port/3ds/prepare_data.py" "$ROOT/data" "$ROOT/build-3ds/romfs/data" &&
python3 "$ROOT/port/3ds/make_art.py" "$ROOT/data" "$ROOT/build-3ds/icon.png" "$ROOT/build-3ds/banner.png" &&
"$DEVKITPRO/tools/bin/smdhtool" --create "SuperTux" "SuperTux 3DS" "Gmo657" \
  "$ROOT/build-3ds/icon.png" "$ROOT/build-3ds/supertux2.smdh" &&
"$DEVKITPRO/tools/bin/3dsxtool" "$ROOT/build-3ds/supertux/supertux2.elf" "$ROOT/build-3ds/supertux2.3dsx" \
  --smdh="$ROOT/build-3ds/supertux2.smdh" --romfs="$ROOT/build-3ds/romfs" &&
  ls -l "$ROOT/build-3ds/supertux2.3dsx" || exit 1

echo "== Création de la .cia (mémoire étendue)"
"$ROOT/port/3ds/make_cia.sh" || exit 1

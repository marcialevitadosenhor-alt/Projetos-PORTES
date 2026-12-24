#!/bin/sh
# uso: ./build.sh <pasta Game extraida> <pasta xsdk> [toolchain]  -> out/GabsHorror360
set -e
cd "$(dirname "$0")"
TC=${3:-$HOME/xsdk-gcc}
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/libxsdk.a
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/host/libxsc.so
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build
mkdir -p out/GabsHorror360
# teste minimo do SDK: se ele tambem voltar ao painel, o problema e o console/lancador e nao o jogo
cmake -S "$2/samples/hello" -B build-hello -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build-hello
cp build-hello/hello.xex out/GabsHorror360/teste.xex
cp build/gabs.xex out/GabsHorror360/
python3 tools/convert_ui.py "$1" out/GabsHorror360/data
python3 tools/convert_songs.py "$1" out/GabsHorror360/data
# Regressao automatica: toca cada chart em simulacao e detecta notas perdidas/ordem invalida.
cc -O2 -Wall -Wextra -Werror src/host_test.c -o build/host_test
for chart in out/GabsHorror360/data/*.chr; do
    build/host_test "$chart"
done
python3 tools/convert_scenes.py "$1" out/GabsHorror360/data
python3 tools/convert_3d.py "$1" out/GabsHorror360/data

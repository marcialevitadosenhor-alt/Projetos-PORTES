#!/bin/sh
# uso: ./build.sh <pasta Game extraida> <pasta xsdk> [toolchain]
set -e
cd "$(dirname "$0")"
TC=${3:-$HOME/xsdk-gcc}
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/libxsdk.a
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build
mkdir -p dist/GabsHorror360
cp build/gabs.xex dist/GabsHorror360/
python3 tools/convert_ui.py "$1" dist/GabsHorror360/data

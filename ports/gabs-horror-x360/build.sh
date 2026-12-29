#!/bin/sh
# uso: ./build.sh <pasta Game extraida> <pasta xsdk> [toolchain]  -> out/GabsHorror360
set -e
cd "$(dirname "$0")"
# Evita que arquivos de fases antigas sobrevivam a uma recompilacao local.
rm -rf out/GabsHorror360
# Regressao do catalogo: ocultar/restaurar sem remover arquivos.
mkdir -p build
cc -std=c11 -O2 -Wall -Wextra -Werror src/library_test.c -o build/library_test
build/library_test
cc -std=c11 -O2 -Wall -Wextra -Werror src/progress_test.c -o build/progress_test
build/progress_test
cc -std=c11 -O2 -Wall -Wextra -Werror src/manifest_test.c -o build/manifest_test
build/manifest_test
TC=${3:-$HOME/xsdk-gcc}
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/libxsdk.a
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/host/libxsc.so
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build
mkdir -p out/GabsHorror360
# Estrutura de mods soltos; _inbox (arquivos originais) nunca vai para o pacote.
mkdir -p out/GabsHorror360/mods
cp mods/README.md mods/LEIA-ME.txt out/GabsHorror360/mods/
# Auditoria de fonte: registra os eventos reais de esquiva/dreno para integrar sem adivinhar controles.
python3 tools/audit_qt.py "$1" out/QT_SOURCE_AUDIT.md
# teste minimo do SDK: se ele tambem voltar ao painel, o problema e o console/lancador e nao o jogo
cmake -S "$2/samples/hello" -B build-hello -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build-hello
cp build-hello/hello.xex out/GabsHorror360/teste.xex
cp build/gabs.xex out/GabsHorror360/
python3 tools/convert_ui.py "$1" out/GabsHorror360/data
# video de abertura (gerado por tools/make_intro.py)
cp assets/intro.mjv assets/intro.wav out/GabsHorror360/data/
python3 tools/convert_songs.py "$1" out/GabsHorror360/data
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function src/qt_test.c -o build/qt_test
python3 tools/convert_qt.py "$1" out/GabsHorror360/data
build/qt_test out/GabsHorror360/data/*.atk
# Regressao automatica: toca cada chart em simulacao e detecta notas perdidas/ordem invalida.
cc -O2 -Wall -Wextra -Werror src/host_test.c -o build/host_test
for chart in out/GabsHorror360/data/*.chr; do
    build/host_test "$chart"
done
python3 tools/convert_scenes.py "$1" out/GabsHorror360/data
python3 tools/extra_scenes.py out/GabsHorror360/data
# Somente o personagem Itishe (sem galeria, cenas ou faixas adultas do pacote original).
python3 tools/import_itishe.py out/GabsHorror360/data out/GabsHorror360/mods/trans/active/itishe
build/host_test out/GabsHorror360/data/natal_coringa.chr
# Mods Garcello, Spooky Mix e FNF But Eos (partes .7z em mods/_inbox), no topo do menu.
rm -rf build/mods
python3 tools/unpack_mods.py mods/_inbox build/mods
python3 tools/import_vslice.py out/GabsHorror360/data gar=build/mods/gar sp=build/mods/sp eos=build/mods/eos
rm -rf build/mods
# Corrupted Omniverse (Psych Engine), pacote reduzido em partes de ate 90 MB
mkdir -p build/omni && cat mods/_inbox/omniverse/omni.zip.* > build/omni.zip && unzip -q build/omni.zip -d build/omni
python3 tools/import_psych.py out/GabsHorror360/data omni build/omni
rm -rf build/omni build/omni.zip
# Indie Cross - Crossed Out (notas geradas) e cutscenes
python3 tools/import_ic.py out/GabsHorror360/data
cp assets/cut/* out/GabsHorror360/data/
python3 tools/make_thumbs.py out/GabsHorror360/data
for chart in out/GabsHorror360/data/gar-*.chr out/GabsHorror360/data/sp-*.chr out/GabsHorror360/data/eos-*.chr out/GabsHorror360/data/omni-*.chr out/GabsHorror360/data/ic-*.chr; do
    # 1 = notas densas demais para o robo (chart valido); outro codigo = arquivo invalido
    build/host_test "$chart" || [ $? -eq 1 ]
done

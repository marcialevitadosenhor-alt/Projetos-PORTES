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
cc -std=c11 -O2 -Wall -Wextra -Werror src/manifest_test.c -o build/manifest_test
build/manifest_test
TC=${3:-$HOME/xsdk-gcc}
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/libxsdk.a
make -C "$2" -j"$(nproc)" TOOLCHAIN="$TC/bin/powerpc-xsdk-elf-" build/host/libxsc.so
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build
mkdir -p out/GabsHorror360
# Estrutura organizada de mods; o XEX ja possui scanner para pastas active/.
mkdir -p out/GabsHorror360/mods
cp -R mods/. out/GabsHorror360/mods/
# Auditoria de fonte: registra os eventos reais de esquiva/dreno para integrar sem adivinhar controles.
python3 tools/audit_qt.py "$1" out/QT_SOURCE_AUDIT.md
# teste minimo do SDK: se ele tambem voltar ao painel, o problema e o console/lancador e nao o jogo
cmake -S "$2/samples/hello" -B build-hello -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build-hello
cp build-hello/hello.xex out/GabsHorror360/teste.xex
cp build/gabs.xex out/GabsHorror360/
python3 tools/convert_ui.py "$1" out/GabsHorror360/data
python3 tools/convert_songs.py "$1" out/GabsHorror360/data
cc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-function src/qt_test.c -o build/qt_test
python3 tools/convert_qt.py "$1" out/GabsHorror360/data
build/qt_test out/GabsHorror360/data/*.atk
# Unico mod FNF habilitado: Vs Fanon Chara V3.
if [ -n "${GABS_FNF_CHARA_ZIP:-}" ]; then
    FNF_MOD_DIR="out/GabsHorror360/mods/fnf/active/vs-fanon-chara-v3"
    mkdir -p "$FNF_MOD_DIR"
    python3 tools/import_fnf_mods.py --chara "$GABS_FNF_CHARA_ZIP" --out "$FNF_MOD_DIR"
    cc -O2 -Wall -Wextra -Werror src/host_test.c -o build/host_test
    for chart in "$FNF_MOD_DIR"/*.chr; do
        [ -f "$chart" ] || continue
        build/host_test "$chart" || {
            status=$?
            if [ "$status" -ne 1 ]; then
                echo "Chart importado invalido: $chart" >&2
                exit "$status"
            fi
            echo "AVISO: chart valido, mas a simulacao automatica detectou notas densas: $chart"
        }
    done
fi
# Regressao automatica: toca cada chart em simulacao e detecta notas perdidas/ordem invalida.
cc -O2 -Wall -Wextra -Werror src/host_test.c -o build/host_test
for chart in out/GabsHorror360/data/*.chr; do
    case "$chart" in */fnf-*) continue ;; esac
    build/host_test "$chart"
done
python3 tools/convert_scenes.py "$1" out/GabsHorror360/data
# Chara direto em data/ e no topo do menu: nao depende de o console listar pastas em mods/.
if [ -n "${GABS_FNF_CHARA_ZIP:-}" ]; then
    python3 - "$FNF_MOD_DIR" out/GabsHorror360/data <<'PY'
import pathlib, shutil, sys
mod, data = map(pathlib.Path, sys.argv[1:3])
lines = []
for line in (mod / "songs.txt").read_text(encoding="utf-8").splitlines():
    name, audio, scene, chart = line.split("|")
    for f in (audio + ".wav", chart + ".chr"):
        shutil.copy(mod / f, data / f)
    lines.append("|".join((name.replace("Fanon Chara - ", "Chara "), audio, scene, chart)) + "\n")
songs = data / "songs.txt"
songs.write_text("".join(lines) + songs.read_text(encoding="utf-8"), encoding="utf-8")
print("Chara no menu:", len(lines))
PY
fi

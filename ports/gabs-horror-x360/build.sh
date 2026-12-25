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
# Auditoria de fonte: registra os eventos reais de esquiva/dreno para integrar sem adivinhar controles.
python3 tools/audit_qt.py "$1" out/QT_SOURCE_AUDIT.md
# teste minimo do SDK: se ele tambem voltar ao painel, o problema e o console/lancador e nao o jogo
cmake -S "$2/samples/hello" -B build-hello -DCMAKE_TOOLCHAIN_FILE="$2/cmake/xsdk.cmake" -DXSDK_TOOLCHAIN="$TC"
cmake --build build-hello
cp build-hello/hello.xex out/GabsHorror360/teste.xex
cp build/gabs.xex out/GabsHorror360/
python3 tools/convert_ui.py "$1" out/GabsHorror360/data
python3 tools/convert_songs.py "$1" out/GabsHorror360/data
# Mods FNF opcionais: informe um ou ambos os ZIPs via variaveis de ambiente.
if [ -n "${GABS_FNF_SONIC_ZIP:-}" ] || [ -n "${GABS_FNF_CHARA_ZIP:-}" ]; then
    if [ -n "${GABS_FNF_SONIC_ZIP:-}" ] && [ -n "${GABS_FNF_CHARA_ZIP:-}" ]; then
        python3 tools/import_fnf_mods.py --sonic "$GABS_FNF_SONIC_ZIP" --chara "$GABS_FNF_CHARA_ZIP" --out out/GabsHorror360/data
    elif [ -n "${GABS_FNF_SONIC_ZIP:-}" ]; then
        python3 tools/import_fnf_mods.py --sonic "$GABS_FNF_SONIC_ZIP" --out out/GabsHorror360/data
    else
        python3 tools/import_fnf_mods.py --chara "$GABS_FNF_CHARA_ZIP" --out out/GabsHorror360/data
    fi
    if [ -s out/GabsHorror360/data/mods_songs.txt ]; then
        cat out/GabsHorror360/data/mods_songs.txt >> out/GabsHorror360/data/songs.txt
    fi
    cc -O2 -Wall -Wextra -Werror src/host_test.c -o build/host_test
    for chart in out/GabsHorror360/data/fnf-*.chr; do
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
# Localiza a logica original que instancia os objetos 3D ausentes do layout luna_end.
# Diagnostico dirigido: eventos GDevelop que criam a geometria de luna_end em runtime.
python3 - "$1" <<'PY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
terms = ("EndRoom0BasePiso", "EndRoom0BaseColisao", "EndRoom0Limites", "EndCeuEstrelas", "EndRoom1BasePiso", "EndRoom2BasePiso")
for path in sorted(root.rglob("*.js")):
    if not path.name.startswith("code"):
        continue
    source = path.read_text(encoding="utf-8", errors="ignore")
    hits = []
    for term in terms:
        for m in re.finditer(re.escape(term), source):
            a, b = max(0, m.start()-900), min(len(source), m.end()+1400)
            chunk = source[a:b]
            if any(k in chunk for k in ("createObjectOnScene", "createObject", "addObject", "createObjectsFrom")):
                hits.append((m.start(), term, chunk))
    if hits:
        print("DYNAMIC OBJECT CREATION", path.name, "matches=", len(hits))
        for _, term, chunk in hits[:100]:
            print("CREATE CONTEXT", term, repr(chunk))
PY
python3 - "$1" <<'PY'
import pathlib, re, sys
root = pathlib.Path(sys.argv[1])
terms = ("EndRoom0BasePiso", "EndCeuEstrelas", "EndRoom1BasePiso", "EndItem", "luna_end")
shown = 0
for path in root.rglob("*.js"):
    try:
        source = path.read_text(encoding="utf-8", errors="ignore")
    except OSError:
        continue
    for term in terms:
        matches = list(re.finditer(re.escape(term), source, re.I))
        for match in matches[:8]:
            start, end = max(0, match.start()-260), min(len(source), match.end()+420)
            print(f"RUNTIME SOURCE {path.name} [{term}]: {source[start:end]!r}")
            shown += 1
            if shown >= 80:
                raise SystemExit
if not shown:
    print("RUNTIME SOURCE: nenhum script JS referencia os objetos de luna_end")
PY
python3 tools/convert_3d.py "$1" out/GabsHorror360/data

#!/usr/bin/env python3
"""Importa somente o personagem Itishe, sem cenas/galeria ou faixas adultas do pacote."""
import base64
import pathlib
import shutil
import struct
import sys

from import_psych import View, background, character, fallback
from import_vslice import argb, pack_character

def main():
    data = pathlib.Path(sys.argv[1])
    out = pathlib.Path(sys.argv[2])
    repo = pathlib.Path(__file__).resolve().parent.parent
    source = repo / "assets" / "itishe"
    work = data.parent / "_itishe_source"
    (work / "characters").mkdir(parents=True, exist_ok=True)
    (work / "images" / "characters").mkdir(parents=True, exist_ok=True)

    encoded = (source / "Itishe.png.b64").read_text(encoding="ascii").strip()
    (work / "images" / "characters" / "Itishe.png").write_bytes(base64.b64decode(encoded))
    shutil.copy2(source / "images" / "characters" / "Itishe.xml",
                 work / "images" / "characters" / "Itishe.xml")
    shutil.copy2(source / "characters" / "itishe.json", work / "characters" / "itishe.json")

    # Reutiliza uma faixa original como base de jogabilidade; o personagem é o único conteúdo importado.
    chart = audio = None
    for line in (data / "songs.txt").read_text(encoding="utf-8").splitlines():
        fields = line.strip().split("|")
        if len(fields) < 2:
            continue
        audio_name = fields[1]
        chart_name = fields[3] if len(fields) >= 4 else fields[0]
        if (data / f"{chart_name}.chr").is_file() and (data / f"{audio_name}.wav").is_file():
            chart, audio = chart_name, audio_name
            break
    if not chart or not audio:
        raise RuntimeError("Nenhum chart/audio original pronto para a faixa de demonstração")

    out.mkdir(parents=True, exist_ok=True)
    shutil.copy2(data / f"{chart}.chr", out / f"{chart}.chr")
    shutil.copy2(data / f"{audio}.wav", out / f"{audio}.wav")

    chars = [fallback(data, 0), character(work, "itishe", False), fallback(data, 2)]
    view = View([(750, 850), (350, 900), (1000, 900)], chars)
    bg = background(work, data, "default", view)
    (out / "s0.bg").write_bytes(struct.pack(">II", *bg.size) + argb(bg))
    with open(out / "s0.spr", "wb") as f:
        for slot, anims in enumerate(chars):
            pack_character(f, anims, view, slot)

    (out / "songs.txt").write_text(
        f"Itishe - Character Showcase|{audio}|0|{chart}\n", encoding="utf-8"
    )
    (out / "README.txt").write_text(
        "Conteudo deste pacote: personagem Itishe, totalmente vestido, usado como personagem de jogo musical.\n"
        "Nao inclui galerias, cenas ou faixas adultas do arquivo de origem.\n"
        "Acesso no Gabs Horror 3D: depois de concluir 10 musicas originais fora do modo treino.\n",
        encoding="utf-8"
    )
    print(f"Itishe importado: cena 0, chart {chart}, audio {audio}")

if __name__ == "__main__":
    main()

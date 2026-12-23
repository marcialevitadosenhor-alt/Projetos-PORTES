#!/usr/bin/env python3
"""Converte imagens originais da UI para .raw (cabecalho BE w,h + pixels BGRA)."""
import struct, sys, pathlib
from PIL import Image

src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)

def save(name, im):
    (out / name).write_bytes(struct.pack(">II", *im.size) + im.tobytes("raw", "BGRA"))

save("bg.raw", Image.open(src / "menuBG.png").convert("RGBA").resize((1280, 720), Image.LANCZOS))
for i, n in enumerate(("Jogar", "Selecionar", "Painel")):
    for suf, tag in (("", "on"), ("-dark", "off")):
        im = Image.open(src / f"Launcher{n}{suf}.png").convert("RGBA")
        im.thumbnail((360, 200), Image.LANCZOS)
        save(f"b{i}_{tag}.raw", im)

#!/usr/bin/env python3
"""Imagens e fonte originais -> .raw (w,h BE + pixels uint32 BE 0xAARRGGBB). uso: convert_ui.py <Game> <saida>"""
import struct, sys, pathlib
from PIL import Image, ImageDraw, ImageFont, ImageEnhance, ImageFilter

src, out = map(pathlib.Path, sys.argv[1:3]); out.mkdir(parents=True, exist_ok=True)

def save(name, im):
    r, g, b, a = im.convert("RGBA").split()
    (out / name).write_bytes(struct.pack(">II", *im.size) + Image.merge("RGBA", (a, r, g, b)).tobytes())

# fundo escolhido pelo usuario: inteiro a direita, com uma copia desfocada e escura atras do menu
art = Image.open(pathlib.Path(__file__).parent.parent / "assets" / "menu_bg.jpg").convert("RGB")
bg = ImageEnhance.Brightness(art.resize((1280, 1280)).crop((0, 280, 1280, 1000)).filter(ImageFilter.GaussianBlur(18))).enhance(0.45)
side = art.resize((720, 720), Image.LANCZOS)
fade = Image.new("L", side.size, 255)
for x in range(160):
    fade.paste(x * 255 // 160, (x, 0, x + 1, 720))
bg.paste(side, (560, 0), fade)
save("bg.raw", bg)
save("stage.raw", ImageEnhance.Brightness(bg).enhance(0.4))
for i, d in enumerate(("Left", "Down", "Up", "Right")):
    for name, file in (("note", f"Bf{d}Note_0_0_0.png"), ("rec", f"Bf{d}NoteStatic_0_0_0.png")):
        im = Image.open(src / file).convert("RGBA")
        im.thumbnail((110, 110) if name == "note" else (165, 165), Image.LANCZOS)
        save(f"{name}{i}.raw", im)
# fonte: atlas 16x6 (ASCII 32..127), celula 20x32
font = ImageFont.truetype(str(src / "vcr.ttf"), 30)
atlas = Image.new("RGBA", (320, 192))
d = ImageDraw.Draw(atlas)
for c in range(96):
    d.text((c % 16 * 20 + 1, c // 16 * 32 + 1), chr(32 + c), font=font, fill="white")
save("font.raw", atlas)

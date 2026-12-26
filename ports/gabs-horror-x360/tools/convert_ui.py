#!/usr/bin/env python3
"""Imagens e fonte originais -> .raw (w,h BE + pixels uint32 BE 0xAARRGGBB). uso: convert_ui.py <Game> <saida>"""
import struct, sys, pathlib, subprocess
from PIL import Image, ImageDraw, ImageFont, ImageEnhance, ImageFilter, ImageFilter

src, out = map(pathlib.Path, sys.argv[1:3]); out.mkdir(parents=True, exist_ok=True)

def save(name, im):
    r, g, b, a = im.convert("RGBA").split()
    (out / name).write_bytes(struct.pack(">II", *im.size) + Image.merge("RGBA", (a, r, g, b)).tobytes())

# fundo escolhido pelo usuario: inteiro a direita, com uma copia desfocada e escura atras do menu
art = Image.open(pathlib.Path(__file__).parent.parent / "assets" / "menu_bg.jpg").convert("RGB")
bg = ImageEnhance.Brightness(art.resize((1280, 1707)).crop((0, 450, 1280, 1170)).filter(ImageFilter.GaussianBlur(20))).enhance(0.35)
side = art.resize((540, 720), Image.LANCZOS)
fade = Image.new("L", side.size, 255)
for x in range(90):
    fade.paste(255 - x * 255 // 90, (539 - 89 + x, 0, 540 - 89 + x, 720))
bg.paste(side, (0, 0), fade)
save("bg.raw", bg)
assets = pathlib.Path(__file__).parent.parent / "assets"
# menu inicial: palhaco com balao, deslocado para a esquerda para os botoes nao cobrirem
art = Image.open(assets / "title.jpg").convert("RGB").resize((1280, 720), Image.LANCZOS)
edge = Image.new("L", art.size, 255)
for x in range(200):
    edge.paste(255 - x * 255 // 199, (1080 + x, 0, 1081 + x, 720))
title = Image.new("RGB", art.size)
title.paste(art, (-140, 0), edge)
save("title.raw", title)
# tela de carregamento: rosto no escuro, centralizado sobre preto
art = Image.open(assets / "load.jpg").convert("RGB")
art = art.resize((round(art.width * 720 / art.height), 720), Image.LANCZOS)
load = Image.new("RGB", (1280, 720))
load.paste(art, ((1280 - art.width) // 2, 0))
save("load.raw", load)
save("stage.raw", ImageEnhance.Brightness(bg).enhance(0.4))
COLOR = [(194, 75, 153), (0, 192, 255), (18, 250, 5), (249, 57, 63)]
SPECIAL = [(120, 10, 10), (235, 235, 235), (230, 200, 20), (60, 40, 190)]  # hurt, suicide, muddle, majin

def tint(im, rgb):
    """colore a seta cinza mantendo brilho branco nas partes claras."""
    gray, a = ImageEnhance.Contrast(im.convert("L")).enhance(1.3), im.getchannel("A")
    out = Image.merge("RGB", [gray.point(lambda v, c=c: min(255, v * c // 170) if v < 170 else c + (255 - c) * (v - 170) // 85) for c in rgb])
    out.putalpha(a)
    return out

def glow(im, rgb):
    mask = Image.new("L", (im.width + 60, im.height + 60))
    mask.paste(im.getchannel("A"), (30, 30))
    out = Image.new("RGB", mask.size, rgb)
    out.putalpha(mask.filter(ImageFilter.GaussianBlur(13)).point(lambda v: v * 9 // 10))
    return out

for i, d in enumerate(("Left", "Down", "Up", "Right")):
    note = Image.open(src / f"Bf{d}Note_0_0_0.png").convert("RGBA")
    note.thumbnail((118, 118), Image.LANCZOS)
    colored = tint(note, COLOR[i])
    save(f"note{i}.raw", colored)
    save(f"glow{i}.raw", glow(note, COLOR[i]))
    for k, rgb in enumerate(SPECIAL):
        im = tint(note, rgb)
        draw = ImageDraw.Draw(im)
        w, h = im.size
        if k < 2:  # X de perigo
            for line in ((w * .3, h * .3, w * .7, h * .7), (w * .7, h * .3, w * .3, h * .7)):
                draw.line(line, fill=(255, 30, 30, 255), width=11)
        else:
            draw.ellipse((w * .35, h * .35, w * .65, h * .65), outline=(255, 255, 255, 255), width=7)
        save(f"k{k + 1}_{i}.raw", im)
    rec = Image.open(src / f"Bf{d}NoteStatic_0_0_0.png").convert("RGBA")
    rec.thumbnail((165, 165), Image.LANCZOS)
    save(f"rec{i}.raw", rec)
# fonte: atlas 16x6 (ASCII 32..127), celula 20x32
font = ImageFont.truetype(str(src / "vcr.ttf"), 30)
atlas = Image.new("RGBA", (320, 192))
d = ImageDraw.Draw(atlas)
for c in range(96):
    d.text((c % 16 * 20 + 1, c // 16 * 32 + 1), chr(32 + c), font=font, fill="white")
save("font.raw", atlas)

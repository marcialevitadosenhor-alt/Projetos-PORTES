#!/usr/bin/env python3
"""NOTE_assets.png/.xml do FNF -> setas .raw do port. uso: convert_notes.py <NOTE_assets.png> <saida>"""
import pathlib, struct, sys, xml.etree.ElementTree as ET
from PIL import Image, ImageFilter

png, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
atlas = Image.open(png).convert("RGBA")
subs = {s.get("name"): s.attrib for s in ET.parse(png.with_suffix(".xml")).getroot()}

def get(*names):
    s = next(subs[n] for n in names if n in subs)
    x, y, w, h = (int(s[k]) for k in ("x", "y", "width", "height"))
    im = atlas.crop((x, y, x + w, y + h))
    if s.get("rotated") == "true": im = im.rotate(90, expand=True)
    return im.resize((round(im.width * .7), round(im.height * .7)), Image.LANCZOS)  # escala do FNF

def save(name, im):
    r, g, b, a = im.split()
    (out / name).write_bytes(struct.pack(">II", *im.size) + Image.merge("RGBA", (a, r, g, b)).tobytes())

for i, (d, c, rgb) in enumerate((("left", "purple", (194, 75, 153)), ("down", "blue", (0, 192, 255)),
                                 ("up", "green", (18, 250, 5)), ("right", "red", (249, 57, 63)))):
    note = get(c + "0000")
    save(f"note{i}.raw", note)
    save(f"rec{i}.raw", get(f"arrow{d.upper()}0000"))
    save(f"press{i}.raw", get(f"{d} press0002", f"{d} press0000"))
    save(f"hit{i}.raw", get(f"{d} confirm0001", f"{d} confirm0000"))
    save(f"piece{i}.raw", get(f"{c} hold piece0000"))
    save(f"tail{i}.raw", get(f"{c} hold end0000", "pruple end hold0000"))
    mask = Image.new("L", (note.width + 60, note.height + 60)); mask.paste(note.getchannel("A"), (30, 30))
    halo = Image.new("RGBA", mask.size, rgb); halo.putalpha(mask.filter(ImageFilter.GaussianBlur(13)).point(lambda v: v * 9 // 10))
    save(f"glow{i}.raw", halo)
print("setas convertidas em", out)

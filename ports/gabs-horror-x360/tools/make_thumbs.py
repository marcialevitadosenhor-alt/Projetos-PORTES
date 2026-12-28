#!/usr/bin/env python3
"""Miniaturas 426x240 das cenas (sN.thm): o menu le so o que desenha. uso: make_thumbs.py <data>"""
import io, pathlib, struct, sys
from PIL import Image

W, H = 1280, 720

def image(f, w, h):
    return Image.frombytes("RGBA", (w, h), f.read(w * h * 4), "raw", "ARGB")

for bg_path in sorted(pathlib.Path(sys.argv[1]).glob("s*.bg")):
    spr_path = bg_path.with_suffix(".spr")
    if not spr_path.is_file():
        continue
    f = io.BytesIO(bg_path.read_bytes())
    screen = image(f, *struct.unpack(">II", f.read(8)))
    screen.putalpha(255)
    f = io.BytesIO(spr_path.read_bytes())
    for _ in range(3):
        for anim in range(5):
            count, _fps = struct.unpack(">II", f.read(8))
            for n in range(count):
                x, y, w, h = struct.unpack(">iiII", f.read(16))
                if anim or n:
                    f.seek(w * h * 4, 1)
                    continue
                layer = Image.new("RGBA", screen.size)
                layer.paste(image(f, w, h), (x, y))
                screen.alpha_composite(layer)
    r, g, b, a = screen.resize((426, 240), Image.BILINEAR).split()
    bg_path.with_suffix(".thm").write_bytes(struct.pack(">II", 426, 240) + Image.merge("RGBA", (a, r, g, b)).tobytes())

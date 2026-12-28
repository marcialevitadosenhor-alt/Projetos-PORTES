#!/usr/bin/env python3
"""Circo dos Horrores 3 (Coringa x Boyfriend), e rostos no lugar das fotos.
uso: extra_scenes.py <data>"""
import sys, io, struct, pathlib
from PIL import Image

out = pathlib.Path(sys.argv[1])
PNG = pathlib.Path(__file__).parent.parent / "assets" / "png"
def argb(im):
    r, g, b, a = im.convert("RGBA").split()
    return Image.merge("RGBA", (a, r, g, b)).tobytes()
def raw_image(p, im):
    p.write_bytes(struct.pack(">II", *im.size) + argb(im))

def read_spr(p):
    f, chars = io.BytesIO(p.read_bytes()), []
    for _ in range(3):
        anims = []
        for _ in range(5):
            n, fps = struct.unpack(">II", f.read(8))
            frames = []
            for _ in range(n):
                x, y, w, h = struct.unpack(">iiII", f.read(16))
                frames.append((x, y, Image.frombytes("RGBA", (w, h), f.read(w * h * 4), "raw", "ARGB")))
            anims.append((fps, frames))
        chars.append(anims)
    return chars
def write_spr(p, chars):
    with open(p, "wb") as f:
        for anims in chars:
            for fps, frames in (anims or [(1, [])] * 5):
                f.write(struct.pack(">II", len(frames), fps))
                for x, y, im in frames:
                    f.write(struct.pack(">iiII", x, y, *im.size) + argb(im))

def head(name, x0, y0, w, h):
    """PNG parado vira personagem: balanca no ritmo e inclina para o lado da nota."""
    art = Image.open(PNG / f"{name}.png").convert("RGBA")
    k = min(w / art.width, h / art.height)
    art = art.resize((max(1, int(art.width * k)), max(1, int(art.height * k))), Image.LANCZOS)
    def frame(dx, dy, angle):
        im = art.rotate(angle, Image.BICUBIC, expand=False)
        return (int(x0 + (w - im.width) / 2 + dx), int(y0 + h - im.height + dy), im)
    idle = (4, [frame(0, 0, 0), frame(0, 8, 0)])
    moves = [(-28, 0, 9), (0, 26, 0), (0, -30, 0), (28, 0, -9)]  # esquerda, baixo, cima, direita
    return [idle] + [(8, [frame(dx, dy, a), frame(dx * 2 // 3, dy * 2 // 3, a * 2 / 3)]) for dx, dy, a in moves]

# 1) fotos retangulares de oponente trocadas pelos rostos recortados
for scene, name in ((0, "coringa_noel"), (2, "coringa_riso"), (4, "coringa_serio"), (5, "coringa_serio"), (9, "amigo")):
    p = out / f"s{scene}.spr"
    chars = read_spr(p)
    x, y, im = chars[1][0][1][0]
    chars[1] = head(name, x, y, im.width, im.height)
    write_spr(p, chars)

# 2) Circo dos Horrores 3: Coringa x Boyfriend (musica do usuario)
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import natal_stage
bf = read_spr(out / "s0.spr")[2]
extra = [natal_stage.build(out, bf, raw_image, write_spr)]
number = int(extra[0].split("|")[2])

songs = (out / "songs.txt").read_text(encoding="utf-8").splitlines()
(out / "songs.txt").write_text("".join(extra) + "".join(l + "\n" for l in songs), encoding="utf-8")

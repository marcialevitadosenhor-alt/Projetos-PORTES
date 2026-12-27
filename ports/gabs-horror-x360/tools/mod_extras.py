#!/usr/bin/env python3
"""Converte personagens, videos e eventos dos mods para o jogo (roda no PC, nao no CI).
uso: mod_extras.py <pasta com os mods originais> <pasta mods/ pronta>"""
import io, json, pathlib, struct, subprocess, sys, tempfile
import xml.etree.ElementTree as ET
from PIL import Image
Image.MAX_IMAGE_PIXELS = None
src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
SB = next(p for p in src.iterdir() if "Silly" in p.name)
MC = next(p for p in src.iterdir() if "Minecraft" in p.name)

def argb(im):
    b = im.tobytes("raw", "RGBA"); a = bytearray(len(b))
    a[0::4], a[1::4], a[2::4], a[3::4] = b[3::4], b[0::4], b[1::4], b[2::4]
    return bytes(a)

def character(mod, name, player, height):
    j = json.loads((mod / "characters" / f"{name}.json").read_text(encoding="utf-8-sig"))
    sheet = Image.open(mod / "images" / f"{j['image']}.png").convert("RGBA")
    subs = ET.fromstring((mod / "images" / f"{j['image']}.xml").read_bytes()).findall("SubTexture")
    by = {a["anim"]: a for a in j["animations"]}
    flip = bool(j.get("flip_x")) != player
    def frames(a):
        hit = sorted((s for s in subs if s.get("name").startswith(a["name"])), key=lambda s: s.get("name"))
        if a.get("indices"): hit = [hit[i] for i in a["indices"] if i < len(hit)] or hit
        res = []
        for s in hit[::max(1, -(-len(hit) // 4))]:
            x, y, w, h = (int(s.get(k)) for k in ("x", "y", "width", "height"))
            im = sheet.crop((x, y, x + w, y + h))
            if s.get("rotated") == "true": im = im.transpose(Image.ROTATE_90)
            full = Image.new("RGBA", (int(s.get("frameWidth", im.width)), int(s.get("frameHeight", im.height))))
            full.paste(im, (-int(s.get("frameX", 0)), -int(s.get("frameY", 0))))
            res.append(full.transpose(Image.FLIP_LEFT_RIGHT) if flip else full)
        assert res, (name, a["anim"])
        return res
    order = [by["idle"]] + [by[k] for k in ("singLEFT", "singDOWN", "singUP", "singRIGHT")]
    box = frames(order[0])[0].getbbox()
    k = min(height / (box[3] - box[1]), 560 / (box[2] - box[0]))
    bx, by0, cx = (box[0] + box[2]) / 2, box[3], 960 if player else 320
    base, scale = order[0].get("offsets", [0, 0]), j.get("scale", 1) or 1
    anims = []
    for a in order:
        off, packed = a.get("offsets", [0, 0]), []
        for im in frames(a):
            x = cx - (bx + (off[0] - base[0]) / scale) * k
            y = 660 - (by0 + (off[1] - base[1]) / scale) * k
            im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
            b = im.getbbox() or (0, 0, 1, 1)                      # corta a borda transparente
            im, x, y = im.crop(b), x + b[0], y + b[1]
            im = im.crop((0, 0, min(im.width, 1280), min(im.height, 720)))
            packed.append((round(x), round(y), im))
        anims.append((12, packed))
    return anims

def write_spr(p, chars):
    with open(p, "wb") as f:
        for anims in chars:
            for fps, frames in (anims or [(1, [])] * 5):
                f.write(struct.pack(">II", len(frames), fps))
                for x, y, im in frames:
                    f.write(struct.pack(">iiII", x, y, *im.size) + argb(im))

def write_bg(folder):
    fundo = next(p for p in (folder / "fundo.png", folder / "fundo.jpg") if p.exists())
    im = Image.open(fundo).convert("RGBA").resize((1280, 720), Image.LANCZOS)
    (folder / "s0.bg").write_bytes(struct.pack(">II", 1280, 720) + argb(im))

def video(path, dest):
    with tempfile.TemporaryDirectory() as t:
        subprocess.run(["ffmpeg", "-loglevel", "error", "-i", path, "-vf", "fps=12,scale=640:360", "-q:v", "7", f"{t}/%05d.jpg"], check=True)
        frames = [p.read_bytes() for p in sorted(pathlib.Path(t).glob("*.jpg"))]
    dest.write_bytes(b"MJV1" + struct.pack(">II", 12, len(frames)) + b"".join(struct.pack(">I", len(f)) + f for f in frames))
    return len(frames) * 1000 // 12

def chart(path):
    j = json.loads(path.read_text(encoding="utf-8-sig")); s = j.get("song", j)
    return s if isinstance(s, dict) else j

# ---- Silly Billy ----
d = out / "SillyBilly/data/silly-billy-v3"
write_bg(d)
player = character(SB, "bfurself", True, 420)
write_spr(d / "s0.spr", [None, character(SB, "evilLookalike", False, 500), player])
write_spr(d / "s1.spr", [None, character(SB, "bf-lookalike", False, 360), None])
(d / "s1.bg").write_bytes(struct.pack(">II", 1, 1) + bytes(4))
ev = []
ms = video(SB / "videos/open.mp4", d / "open.mjv"); ev.append((0, "video", ms, "open.mjv"))
step = 15000 / 173                                                    # BPM do chart
ms = video(SB / "videos/SO_STAY_FINAL.mp4", d / "final.mjv"); ev.append((round(3493 * step), "video", ms, "final.mjv"))
ev += [(round(s * step), "flash", 500, "FFFFFF") for s in (640, 1615, 1830, 1856, 1868)]
ev += [(round(s * step), "flash", 500, "FF0000") for s in (1552, 1680, 1824, 1836, 1862)]
for t, items in chart(d / "silly-billy-v3.json").get("events", []):
    for name, v1, v2 in items:
        if name == "Change Character" and v1 == "dad":
            ev.append((round(t), "forma", 1 if v2 == "bf-lookalike" else 0 if v2.lower() == "evillookalike" else -1, "-"))
(d / "fase.ev").write_text("".join(f"{t} {k} {v} {a}\n" for t, k, v, a in sorted(ev) if v != -1))

# ---- Minecraft ----
d = out / "Minecraft/data/placin-blocks"
write_bg(d)
(MC / "characters/bf_local.json").write_text((SB / "characters/bf.json").read_text(encoding="utf-8-sig"), encoding="utf-8")
write_spr(d / "s0.spr", [None, character(MC, "jackblacksteve", False, 430), character(MC, "bf_local", True, 360)])
(MC / "characters/bf_local.json").unlink()
ev = []
for t, items in chart(d / "placin-blocks.json").get("events", []):
    for name, v1, v2 in items:
        if name == "Flash Camera": ev.append((round(t), "flash", round(float(v1 or .3) * 1000), "FFFFFF"))
        if name == "Cinematics (With HUD)": ev.append((round(t), "barras", int(float(v2 or 0)), "-"))
(d / "fase.ev").write_text("".join(f"{t} {k} {v} {a}\n" for t, k, v, a in sorted(ev)))

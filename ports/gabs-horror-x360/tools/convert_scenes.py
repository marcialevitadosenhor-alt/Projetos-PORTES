#!/usr/bin/env python3
"""Cenario + personagens 2D originais -> sN.bg (ARGB) e sN.spr. uso: convert_scenes.py <Game> <data ja com songs.txt>"""
import sys, json, struct, pathlib
from PIL import Image

src, out = map(pathlib.Path, sys.argv[1:3])
def load(p): return json.JSONDecoder().raw_decode(p.read_text(encoding="utf-8-sig").strip())[0]
s = (src / "data.js").read_text(encoding="utf-8")
res = {
    r["name"].replace("\\", "/").lower(): r["file"]
    for r in json.JSONDecoder().raw_decode(s[s.index("{"):])[0]["resources"]["resources"]}

def argb(im):
    r, g, b, a = im.split()
    return Image.merge("RGBA", (a, r, g, b)).tobytes()

def find(suffix):
    suffix = suffix.lower()
    hit = sorted((k for k in res if k.endswith("/" + suffix)), key=lambda k: ("vsgabs" not in k, len(k)))
    return Image.open(src / res[hit[0]]).convert("RGBA") if hit else None

def character(name, base, role):
    """5 animacoes (idle, esquerda, baixo, cima, direita) em coordenadas do mundo."""
    j = load(src / f"{name}.json")
    by = {a["anim"]: a for a in j["animations"]}
    idle = by.get("idle") or by.get("idle-loop")
    if not idle and "danceLeft" in by:
        idle = dict(by["danceLeft"], frames=by["danceLeft"]["frames"] + by["danceRight"]["frames"])
    if not idle: idle = j["animations"][0]
    scale = j.get("scale", 1) or 1
    flip = bool(j.get("flip_x")) != (role == "boyfriend")
    px, py = j.get("position", [0, 0])
    anims = []
    for a in [idle] + [by.get(k, idle) for k in ("singLEFT", "singDOWN", "singUP", "singRIGHT")]:
        fr = a["frames"]
        step = max(1, -(-len(fr) // 6))
        ox, oy = (a.get("offsets") or [0, 0])[:2]
        frames = []
        for f in fr[::step]:
            im = find(f"{name}/{f['file']}")
            if not im: continue
            if flip: im = im.transpose(Image.FLIP_LEFT_RIGHT)
            x = base[0] + px - ox - f.get("frameX", 0) * scale
            y = base[1] + py - oy - f.get("frameY", 0) * scale
            frames.append((im, x, y, im.width * scale, im.height * scale))
        anims.append((frames, max(1, round((a.get("fps") or 24) / step))))
    if not anims[0][0]: raise ValueError("sem quadros")
    return anims

def scene(n, p1, p2, stage, gf):
    key = f"mods/vsgabs/stages/{stage}.json".lower()
    try:
        st = load(src / res.get(key, f"{stage}.json"))
    except (OSError, ValueError):
        print("  cenario sem definicao:", stage); st = {}
    chars = []
    for name, role, default in ((gf, "girlfriend", [400, 130]), (p2, "opponent", [100, 100]), (p1, "boyfriend", [770, 100])):
        try:
            if name == "blank" or (role == "girlfriend" and st.get("hide_girlfriend")): raise ValueError("oculto")
            chars.append(character(name, st.get(role, default), role))
        except Exception as e:
            print("  sem", role, name, e); chars.append(None)
    boxes = [c[0][0][0] for c in chars[1:] if c]
    if boxes:
        x0, y0 = min(b[1] for b in boxes), min(b[2] for b in boxes)
        x1, y1 = max(b[1] + b[3] for b in boxes), max(b[2] + b[4] for b in boxes)
        zoom = min(st.get("defaultZoom", 0.9), 1200 / (x1 - x0), 500 / (y1 - y0))
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    else:
        zoom, cx, cy = 0.8, 640, 360
    def pos(x, y): return (x - cx) * zoom + 640, (y - cy) * zoom + 370
    raw = (out / "stage.raw").read_bytes()  # fundo escurecido, para o que o cenario nao cobre
    bg = Image.frombytes("RGBA", struct.unpack(">II", raw[:8]), raw[8:], "raw", "ARGB")
    art = Image.new("RGBA", bg.size)  # so o que o cenario desenha
    whole = find(f"backgrounds/{stage}.png") or find(f"stages/{stage}.png")
    if whole:  # fundo de imagem unica do proprio cenario: cobre a tela
        k = max(1280 / whole.width, 720 / whole.height)
        whole = whole.resize((round(whole.width * k), round(whole.height * k)), Image.LANCZOS)
        art.alpha_composite(whole.crop(((whole.width - 1280) // 2, (whole.height - 720) // 2, (whole.width + 1280) // 2, (whole.height + 720) // 2)))
    for sp in sorted(st.get("sprites", []), key=lambda v: v.get("zOrder", 0)):
        im = find(sp.get("image", "?") + ".png")
        if not im: continue
        w = round(im.width * sp.get("scaleX", 1) * zoom); h = round(im.height * sp.get("scaleY", 1) * zoom)
        if not (0 < w < 6000 and 0 < h < 6000): continue
        if sp.get("flipX"): im = im.transpose(Image.FLIP_LEFT_RIGHT)
        x, y = pos(sp.get("x", 0), sp.get("y", 0))
        layer = Image.new("RGBA", bg.size); layer.paste(im.resize((w, h)), (round(x), round(y)))
        art.alpha_composite(layer)
    box = art.getchannel("A").point(lambda v: 255 if v > 128 else 0).getbbox()
    if box and (box[2] - box[0] < 1280 or box[3] - box[1] < 720):  # enquadra: a arte cobre a tela inteira
        part = art.crop(box)
        k = max(1280 / part.width, 720 / part.height)
        part = part.resize((round(part.width * k), round(part.height * k)), Image.LANCZOS)
        x, y = (part.width - 1280) // 2, (part.height - 720) // 2
        art = part.crop((x, y, x + 1280, y + 720))
    bg.alpha_composite(art)
    (out / f"s{n}.bg").write_bytes(struct.pack(">II", 1280, 720) + argb(bg))
    with open(out / f"s{n}.spr", "wb") as f:
        for c in chars:
            for frames, fps in (c or [([], 1)] * 5):
                f.write(struct.pack(">II", len(frames), fps))
                for im, x, y, w, h in frames:
                    w, h = max(1, min(1280, round(w * zoom))), max(1, min(720, round(h * zoom)))
                    x, y = pos(x, y)
                    f.write(struct.pack(">iiII", round(x), round(y), w, h) + argb(im.resize((w, h), Image.LANCZOS)))

songs = [l.split("|")[:2] for l in (out / "songs.txt").read_text().splitlines()]
done, lines = {}, []
for song, audio in songs:
    meta = next((p for p in (src / f"{song}_metadata.json", src / f"{audio}_metadata.json") if p.exists()), None)
    n = -1
    if meta:
        v = [t.strip() for t in str(load(meta)).split(" / ")]
        if len(v) >= 7:
            key = tuple(v[3:7])
            if key not in done:
                done[key] = len(done); print("cena", done[key], key); scene(done[key], *key)
            n = done[key]
    else:
        print("sem metadata:", song)
    lines.append(f"{song}|{audio}|{n}\n")
(out / "songs.txt").write_text("".join(lines))

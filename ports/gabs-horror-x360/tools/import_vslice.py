#!/usr/bin/env python3
"""Converte mods FNF V-Slice (Garcello, Spooky Mix, FNF But Eos) para o formato do port.

uso: import_vslice.py <pasta data ja convertida> <id=pasta_do_mod>...
Gera por musica: .chr .wav .spd .sub .ev .chs e a cena sN.bg/sN.spr, no topo de songs.txt.
Scripts .hxc nao sao executados: as mecanicas suportadas sao recriadas a partir dos eventos."""
import io, json, pathlib, re, struct, subprocess, sys, xml.etree.ElementTree as ET
from functools import lru_cache
from PIL import Image

Image.MAX_IMAGE_PIXELS = None
W, H = 1280, 720
TITLES = {"gar": "Garcello", "sp": "Spooky", "eos": "Eos"}
DIFFS = ("hard", "erect", "nightmare", "normal", "easy")
# audio danificado no arquivo recebido (buraco de zeros dentro do ZIP do FNF But Eos)
SUBSTITUTE_AUDIO = {("eos", "nerves-everyonesings"): ("gar", "nerves", "")}


def load_json(path):
    text = path.read_text(encoding="utf-8-sig", errors="replace")
    try:
        return json.loads(text, strict=False)
    except ValueError:
        return json.loads(re.sub(r",(\s*[\]}])", r"\1", text), strict=False)


class Mod:
    def __init__(self, ident, root):
        self.id, self.root = ident, pathlib.Path(root)
        if not (self.root / "_polymod_meta.json").is_file():  # o _merge/data do mod nao e a raiz
            self.root = next(self.root.rglob("_polymod_meta.json")).parent
        self.files = {p.relative_to(self.root).as_posix().lower(): p for p in self.root.rglob("*") if p.is_file()}
        self.chars = {p.stem: p for p in (self.root / "data" / "characters").rglob("*.json")}

    def image_file(self, asset, ext=".png"):
        rel = asset.split(":")[-1].lower().strip("/") + ext
        for base in ("shared/images/", "images/", "week1/images/", "tutorial/images/", ""):
            if base + rel in self.files:
                return self.files[base + rel]
        hit = sorted(k for k in self.files if k.endswith("/images/" + rel))
        return self.files[hit[0]] if hit else None


@lru_cache(maxsize=6)
def open_image(path):
    return Image.open(path).convert("RGBA")


# ---------------------------------------------------------------- spritesheets
class Sparrow:
    def __init__(self, png, xml):
        self.png = png
        self.subs = [s.attrib for s in ET.fromstring(xml.read_text(encoding="utf-8-sig").strip()).iter("SubTexture")]

    def frames(self, prefix, indices):
        pat = re.compile(re.escape(prefix) + r"\s*(\d*)(\.png)?$")
        hit = sorted((s for s in self.subs if pat.match(s["name"])), key=lambda s: s["name"])
        if not hit:
            hit = sorted((s for s in self.subs if s["name"].startswith(prefix)), key=lambda s: s["name"])
        if indices:
            hit = [hit[i] for i in indices if 0 <= i < len(hit)] or hit
        return [self.make(s) for s in hit]

    def make(self, s):
        def get():
            x, y, w, h = (int(float(s[k])) for k in ("x", "y", "width", "height"))
            im = open_image(self.png).crop((x, y, x + w, y + h))
            if s.get("rotated") == "true":
                im = im.transpose(Image.ROTATE_90)
            fw, fh = int(float(s.get("frameWidth", im.width))), int(float(s.get("frameHeight", im.height)))
            return im, -float(s.get("frameX", 0)), -float(s.get("frameY", 0)), fw, fh
        return get


class Packer:
    def __init__(self, png, txt):
        self.png, self.subs = png, []
        for line in txt.read_text(encoding="utf-8-sig").splitlines():
            if "=" in line:
                name, rect = line.split("=")
                self.subs.append((name.strip(), [int(v) for v in rect.split()]))

    def frames(self, prefix, indices):
        hit = [r for n, r in self.subs if n.startswith(prefix)] or [r for _, r in self.subs]
        if indices:
            hit = [hit[i] for i in indices if i < len(hit)] or hit

        def make(r):
            x, y, w, h = r
            return lambda: (open_image(self.png).crop((x, y, x + w, y + h)), 0.0, 0.0, w, h)
        return [make(r) for r in hit]


def pick(d, *keys):
    for k in keys:
        if k in d:
            return d[k]
    return None


def matrix(e):
    m = pick(e, "M3D", "Matrix3D")
    if m is not None:
        if isinstance(m, dict):
            return tuple(m[k] for k in ("m00", "m01", "m10", "m11", "m30", "m31"))
        return (m[0], m[1], m[4], m[5], m[12], m[13])
    m = pick(e, "MX", "Matrix")
    return tuple(m) if m else (1, 0, 0, 1, 0, 0)


def compose(p, c):
    a, b, cc, d, tx, ty = p
    e, f, g, h, x, y = c
    return (a * e + cc * f, b * e + d * f, a * g + cc * h, b * g + d * h, a * x + cc * y + tx, b * x + d * y + ty)


class Atlas:
    """Adobe Animate (Animation.json + spritemapN)."""
    def __init__(self, folder):
        anim = load_json(next(p for p in folder.iterdir() if p.name.lower() == "animation.json"))
        self.parts = {}
        for js in sorted(folder.glob("spritemap*.json")):
            png = js.with_suffix(".png")
            for s in load_json(js)["ATLAS"]["SPRITES"]:
                s = s["SPRITE"]
                self.parts[str(s["name"])] = (png, s)
        head = pick(anim, "AN", "ANIMATION")
        self.main = pick(head, "TL", "TIMELINE")
        self.symbols = {}
        sd = pick(anim, "SD", "SYMBOL_DICTIONARY") or {}
        for s in pick(sd, "S", "Symbols") or []:
            self.symbols[pick(s, "SN", "SYMBOL_name")] = pick(s, "TL", "TIMELINE")
        lib = folder / "LIBRARY"
        if lib.is_dir():
            for p in lib.rglob("*.json"):
                self.symbols[p.relative_to(lib).with_suffix("").as_posix()] = load_json(p)

    @staticmethod
    def layers(timeline):
        return pick(timeline, "L", "LAYERS") or []

    def length(self, timeline):
        return max([pick(f, "I", "index") + pick(f, "DU", "duration")
                    for l in self.layers(timeline) for f in pick(l, "FR", "Frames") or []] or [1])

    def collect(self, timeline, frame, m, out, depth=0):
        for layer in reversed(self.layers(timeline)):
            if pick(layer, "LT", "Layer_type") in ("Clp", "Clipper"):
                continue
            for f in pick(layer, "FR", "Frames") or []:
                start = pick(f, "I", "index")
                if not start <= frame < start + pick(f, "DU", "duration"):
                    continue
                for e in pick(f, "E", "elements") or []:
                    si, asi = pick(e, "SI", "SYMBOL_Instance"), pick(e, "ASI", "ATLAS_SPRITE_instance")
                    if asi:
                        name = str(pick(asi, "N", "name"))
                        if name in self.parts:
                            out.append((name, compose(m, matrix(asi))))
                    elif si and depth < 12:
                        sub = self.symbols.get(pick(si, "SN", "SYMBOL_name"))
                        if not sub:
                            continue
                        n = self.length(sub)
                        first = pick(si, "FF", "firstFrame") or 0
                        loop = pick(si, "LP", "loop") or "LP"
                        step = frame - start
                        if loop in ("SF", "singleframe"):
                            idx = first
                        elif loop in ("PO", "playonce"):
                            idx = min(n - 1, first + step)
                        else:
                            idx = (first + step) % n
                        self.collect(sub, idx, compose(m, matrix(si)), out, depth + 1)
                break

    def labelled(self, prefix):
        for layer in self.layers(self.main):
            for f in pick(layer, "FR", "Frames") or []:
                if pick(f, "N", "name") == prefix:
                    start = pick(f, "I", "index")
                    return self.main, list(range(start, start + pick(f, "DU", "duration")))
        for name, tl in self.symbols.items():
            if name == prefix or name.rsplit("/", 1)[-1] == prefix:
                return tl, list(range(self.length(tl)))
        return None, []

    def part(self, name):
        png, s = self.parts[name]
        rot = s.get("rotated")
        im = open_image(png).crop((s["x"], s["y"], s["x"] + s["w"], s["y"] + s["h"]))
        return im.transpose(Image.ROTATE_90) if rot else im

    def has(self, prefix):
        return self.labelled(prefix)[0] is not None

    def frames(self, prefix, indices):
        tl, ids = self.labelled(prefix)
        if tl is None:
            return []
        if indices:
            ids = [ids[i] for i in indices if 0 <= i < len(ids)] or ids

        def make(i):
            def get():
                items = []
                self.collect(tl, i, (1, 0, 0, 1, 0, 0), items)
                boxes = []
                for name, (a, b, c, d, tx, ty) in items:
                    s = self.parts[name][1]
                    pw, ph = (s["h"], s["w"]) if s.get("rotated") else (s["w"], s["h"])
                    boxes += [(a * x + c * y + tx, b * x + d * y + ty) for x, y in ((0, 0), (pw, 0), (0, ph), (pw, ph))]
                if not boxes:
                    return None
                x0, y0 = min(p[0] for p in boxes), min(p[1] for p in boxes)
                w = min(4000, int(max(p[0] for p in boxes) - x0) + 1)
                h = min(4000, int(max(p[1] for p in boxes) - y0) + 1)
                canvas = Image.new("RGBA", (w, h))
                for name, (a, b, c, d, tx, ty) in items:
                    det = a * d - b * c
                    if abs(det) < 1e-6:
                        continue
                    im = self.part(name)
                    tx, ty = tx - x0, ty - y0
                    pts = [(a * x + c * y + tx, b * x + d * y + ty)
                           for x, y in ((0, 0), (im.width, 0), (0, im.height), (im.width, im.height))]
                    bx, by = int(min(p[0] for p in pts)), int(min(p[1] for p in pts))
                    bw = min(w, int(max(p[0] for p in pts)) + 2) - bx
                    bh = min(h, int(max(p[1] for p in pts)) + 2) - by
                    if bw <= 0 or bh <= 0:
                        continue
                    ex, ey = tx - bx, ty - by
                    inv = (d / det, -c / det, (c * ey - d * ex) / det, -b / det, a / det, (b * ex - a * ey) / det)
                    layer = im.transform((bw, bh), Image.AFFINE, inv, Image.BILINEAR)
                    canvas.alpha_composite(layer, (max(0, bx), max(0, by)), (max(0, -bx), max(0, -by)))
                return canvas, x0, y0, w, h
            return get
        return [make(i) for i in ids]


@lru_cache(maxsize=64)
def sheet(mod, asset):
    xml, txt, png = mod.image_file(asset, ".xml"), mod.image_file(asset, ".txt"), mod.image_file(asset)
    if png and xml:
        return Sparrow(png, xml)
    if png and txt:
        return Packer(png, txt)
    folder = asset.split(":")[-1].lower().strip("/") + "/animation.json"
    for key in sorted(mod.files):
        if key.endswith("images/" + folder):
            return Atlas(mod.files[key].parent)
    return None


# ---------------------------------------------------------------- personagens
def character(mod, name, player=False):
    """-> [(quadros, fps)] * 5 em coordenadas relativas aos pes (parado, esq, baixo, cima, dir)."""
    j = load_json(mod.chars[name])
    scale = j.get("scale", 1) or 1
    gox, goy = (j.get("offsets") or [0, 0])[:2]
    by = {a["name"]: a for a in j.get("animations", [])}

    def raw(a, limit):
        src = sheet(mod, a.get("assetPath") or j["assetPath"]) or sheet(mod, j["assetPath"])
        if src is None:
            return []
        got = src.frames(a.get("prefix", ""), a.get("frameIndices"))
        if not got and a.get("assetPath"):
            got = sheet(mod, j["assetPath"]).frames(a.get("prefix", ""), a.get("frameIndices"))
        step = max(1, -(-len(got) // limit))
        return [(f, step) for f in got[::step]]

    idle = by.get("idle") or by.get("danceLeft") or j["animations"][0]
    sets = [raw(idle, 10)]
    if "idle" not in by and "danceRight" in by:
        sets = [raw(by["danceLeft"], 5) + raw(by["danceRight"], 5)]
    order = [idle]
    for k in ("singLEFT", "singDOWN", "singUP", "singRIGHT"):
        order.append(by.get(k, idle))
        sets.append(raw(by.get(k, idle), 8))
    first = next((g for f, _ in sets[0] if (g := f())), None)
    if not first:
        raise ValueError("sem quadros: " + name)
    _, fx, fy, fw, fh = first
    # no atlas animado a origem vem do proprio desenho; nas sheets, do quadro logico
    ox, oy = (fx, fy) if isinstance(sheet(mod, j["assetPath"]), Atlas) else (0, 0)
    anims = []
    for a, frames in zip(order, sets):
        aox, aoy = (a.get("offsets") or [0, 0])[:2]
        iox, ioy = (idle.get("offsets") or [0, 0])[:2]
        # como no FNF V-Slice: o personagem do jogador tem o espelhamento invertido
        flip = (bool(j.get("flipX")) != bool(a.get("flipX"))) != player
        out = []
        for f, _ in frames or sets[0]:
            got = f()
            if not got:
                continue
            im, x, y, _, _ = got
            x, y = (x - ox) * scale, (y - oy) * scale
            w, h = max(1, round(im.width * scale)), max(1, round(im.height * scale))
            if flip:
                im, x = im.transpose(Image.FLIP_LEFT_RIGHT), fw * scale - x - w
            out.append((im, -fw * scale / 2 + x + gox - (aox - iox), -fh * scale + y + goy - (aoy - ioy), w, h))
        fps = a.get("frameRate") or 24
        step = frames[0][1] if frames else 1
        anims.append((out, max(1, min(30, round(fps / step)))))
    return anims


def fallback(data, slot):
    """Personagens do jogo base (bf, gf...) nao vem nos mods: usa os do Gabs (cena 0)."""
    f = io.BytesIO((data / "s0.spr").read_bytes())
    chars = []
    for _ in range(3):
        anims = []
        for _ in range(5):
            n, fps = struct.unpack(">II", f.read(8))
            frames = []
            for _ in range(n):
                x, y, w, h = struct.unpack(">iiII", f.read(16))
                frames.append((Image.frombytes("RGBA", (w, h), f.read(w * h * 4), "raw", "ARGB"), x, y, w, h))
            anims.append((frames, fps))
        chars.append(anims)
    src = chars[slot] if chars[slot][0][0] else chars[2]
    _, x0, y0, w0, h0 = src[0][0][0]
    k = (330, 400, 330)[slot] / h0
    cx, base = x0 + w0 / 2, y0 + h0
    return [([(im, (x - cx) * k, (y - base) * k, round(w * k), round(h * k)) for im, x, y, w, h in fr], fps)
            for fr, fps in src]


# ---------------------------------------------------------------- cena
class Stage:
    def __init__(self, mod, ident):
        path = mod.root / "data" / "stages" / f"{ident}.json"
        self.mod = mod
        self.j = load_json(path) if path.exists() else {}
        chars = self.j.get("characters", {})
        self.pos = [tuple(chars.get(k, {}).get("position", d)) for k, d in
                    (("gf", [750, 850]), ("dad", [350, 900]), ("bf", [1000, 900]))]
        offs = [chars.get(k, {}).get("cameraOffsets", [0, 0]) for k in ("dad", "bf")]
        focus = [(self.pos[1][0] + 150 + offs[0][0], self.pos[1][1] - 300 + offs[0][1]),
                 (self.pos[2][0] - 100 + offs[1][0], self.pos[2][1] - 300 + offs[1][1])]
        self.cx = (focus[0][0] + focus[1][0]) / 2
        self.cy = (focus[0][1] + focus[1][1]) / 2
        span = abs(self.pos[2][0] - self.pos[1][0]) + 550
        self.zoom = max(0.3, min(self.j.get("cameraZoom", 0.9), 1280 / span, 1.3))

    def screen(self, x, y, sx=1.0, sy=1.0):
        return ((x - (self.cx - 640) * sx - 640) * self.zoom + 640,
                (y - (self.cy - 360) * sy - 360) * self.zoom + 370)

    def background(self):
        bg = Image.new("RGBA", (W, H), (16, 10, 22, 255))
        for p in sorted(self.j.get("props", []), key=lambda v: v.get("zIndex", 0)):
            try:
                self.prop(bg, p)
            except Exception as e:
                print("   cenario: peca ignorada", p.get("name"), type(e).__name__, e)
        return bg

    def prop(self, bg, p):
        asset = p.get("assetPath", "")
        if p.get("alpha", 1) <= 0.05 or p.get("zIndex", 0) >= 400:
            return
        scale = p.get("scale", [1, 1])
        sx, sy = scale if isinstance(scale, list) else (scale, scale)
        px, py = p.get("position", [0, 0])
        scx, scy = (p.get("scroll") or [1, 1])[:2]
        if asset.startswith("#"):
            im = Image.new("RGBA", (1, 1), "#" + asset[-6:])
        else:
            anims = p.get("animations") or []
            png = self.mod.image_file(asset)
            if anims:
                start = p.get("startingAnimation")
                a = next((a for a in anims if a.get("name") == start), anims[0])
                src = sheet(self.mod, a.get("assetPath") or asset)
                got = src.frames(a.get("prefix", ""), a.get("frameIndices"))[0]()
                im, fx, fy = got[0], got[1], got[2]
                if not isinstance(src, Atlas):
                    px, py = px + fx * sx, py + fy * sy
            elif png:
                im = open_image(png)
            else:
                return
        x, y = self.screen(px, py, scx, scy)
        w, h = round(im.width * sx * self.zoom), round(im.height * sy * self.zoom)
        if w < 1 or h < 1:
            return
        # recorta antes de ampliar: cenarios enormes nao cabem na memoria
        x0, y0, x1, y1 = max(0, x), max(0, y), min(W, x + w), min(H, y + h)
        if x1 - x0 < 1 or y1 - y0 < 1:
            return
        box = ((x0 - x) * im.width / w, (y0 - y) * im.height / h, (x1 - x) * im.width / w, (y1 - y) * im.height / h)
        part = im.resize((max(1, round(x1 - x0)), max(1, round(y1 - y0))), Image.BILINEAR, box=box)
        if p.get("alpha", 1) < 1:
            part.putalpha(part.getchannel("A").point(lambda v: int(v * p["alpha"])))
        if p.get("flipX"):
            part = part.transpose(Image.FLIP_LEFT_RIGHT)
        bg.alpha_composite(part, (round(x0), round(y0)))


def argb(im):
    r, g, b, a = im.split()
    return Image.merge("RGBA", (a, r, g, b)).tobytes()


def pack_character(out, anims, stage, slot, half=False):
    """Grava as 5 animacoes de um personagem ja posicionadas na tela (formato do .spr)."""
    fx, fy = stage.screen(*stage.pos[slot]) if anims else (0, 0)
    for frames, fps in (anims or [([], 1)] * 5):
        ready = []
        if half:  # trocas ficam todas na memoria: no maximo 3 quadros, meia resolucao
            frames = frames[::max(1, -(-len(frames) // 3))]
        for im, x, y, w, h in frames:
            sx, sy = fx + x * stage.zoom, fy + y * stage.zoom
            w, h = max(1, round(w * stage.zoom)), max(1, round(h * stage.zoom))
            if w > W or h > H:
                k = min(W / w, H / h)
                sx, sy, w, h = sx + w * (1 - k) / 2, sy + h * (1 - k), max(1, int(w * k)), max(1, int(h * k))
            small = im.resize((w, h), Image.BILINEAR)
            box = small.getbbox()
            if not box:
                box = (0, 0, 1, 1)
            small = small.crop(box)
            x0, y0 = round(sx) + box[0], round(sy) + box[1]
            if half:
                small = small.resize((max(1, small.width // 2), max(1, small.height // 2)), Image.BILINEAR)
            ready.append((x0, y0, small))
        out.write(struct.pack(">II", len(ready), fps))
        for x, y, im in ready:
            out.write(struct.pack(">iiII", x, y, *im.size) + argb(im))


class Builder:
    def __init__(self, data, mods):
        self.data, self.mods = data, mods
        self.cache, self.scenes = {}, {}
        used = [int(m.group(1)) for p in data.glob("s*.spr") if (m := re.fullmatch(r"s(\d+)\.spr", p.name))]
        self.next_scene = max(used, default=-1) + 1
        self.problems = []

    def char(self, mod, name, slot):
        if not name or name == "none":
            return None
        if name not in mod.chars:
            self.problems.append(f"{mod.id}: '{name}' e do jogo base, usado o personagem do Gabs")
            return fallback(self.data, slot)
        key = (mod.id, name, slot == 2)
        if key not in self.cache:
            try:
                self.cache[key] = character(mod, name, slot == 2)
                if not all(fr for fr, _ in self.cache[key]):
                    raise ValueError("animacao vazia")
            except Exception as e:
                self.problems.append(f"{mod.id}: personagem '{name}' falhou ({type(e).__name__}: {e})")
                self.cache[key] = fallback(self.data, slot)
        return self.cache[key]

    def scene(self, mod, stage_id, names):
        key = (mod.id, stage_id, names)
        if key not in self.scenes:
            stage = Stage(mod, stage_id)
            n = self.next_scene
            self.next_scene += 1
            (self.data / f"s{n}.bg").write_bytes(struct.pack(">II", W, H) + argb(stage.background()))
            with open(self.data / f"s{n}.spr", "wb") as f:
                for slot, name in enumerate(names):
                    pack_character(f, self.char(mod, name, slot), stage, slot)
            self.scenes[key] = (n, stage)
        return self.scenes[key]


# ---------------------------------------------------------------- musica
# Spooky Mix: so as semanas 1 e 7 (mais o tutorial e a Ooga Boogey, que nao sao semanas)
REMOVED = {("sp", s) for s in (
    "spookeez", "south", "monster",  # semana 2
    "pico", "philly-nice", "blammed",  # semana 3
    "satin-panties", "high", "milf",  # semana 4
    "cocoa", "eggnog", "winter-horrorland",  # semana 5
    "senpai", "roses", "thorns",  # semana 6
    "darnell", "lit-up", "2hot", "blazin")}  # fim de semana 1


def by_difficulty(value):
    if not isinstance(value, dict):
        return "hard", value
    for d in DIFFS:
        if value.get(d):
            return d, value[d]
    return "default", value.get("default")


def write_chart(path, notes):
    unique, shakes = {}, []
    for n in notes:
        t, d = int(round(float(n["t"]))), int(n["d"])
        ring = bool(n.get("ring"))  # coluna 4: anel do jogador
        if t < 0 or not (ring or 0 <= d < 8):
            continue
        raw_kind = str(n.get("k") or "")
        kind = 6 if raw_kind.lower() in ("noanim", "no-anim", "noanimation") else 1 if raw_kind == "hurt" else 0
        if raw_kind == "shake":
            shakes.append(t)
        row = (t, max(0, min(65535, int(round(float(n.get("l") or 0))))), 4 if ring else d % 4, kind, int(ring or d < 4))
        key = (row[0], row[2], row[4])
        if key not in unique or row[1] > unique[key][1]:
            unique[key] = row
    rows = sorted(unique.values())
    if not 0 < len(rows) <= 20000:
        raise ValueError(f"{len(rows)} notas")
    path.write_bytes(b"CHR1" + struct.pack(">I", len(rows)) + b"".join(struct.pack(">IHBBB3x", *r) for r in rows))
    return len(rows), shakes


def audio_inputs(mod, song, variation, meta):
    folder = f"songs/{song}/".lower()

    def get(stem):
        return mod.files.get(folder + stem.lower() + ".ogg")
    ch = meta.get("playData", {}).get("characters", {})
    suffix = f"-{variation}" if variation else ""
    inst_id = ch.get("instrumental") or variation
    inst = (get(f"Inst-{inst_id}") if inst_id else None) or get("Inst" + suffix) or get("Inst")
    if not inst:
        raise ValueError("sem Inst.ogg")
    voices = []
    for role, key in (("player", "playerVocals"), ("opponent", "opponentVocals")):
        for who in ch.get(key) or [ch.get(role, "")]:
            names = [who]
            while "-" in names[-1]:
                names.append(names[-1].rsplit("-", 1)[0])
            for name in names:
                hit = get(f"Voices-{name}{suffix}") or (get(f"Voices-{name}") if not variation or name.endswith(variation) else None)
                if hit:
                    voices.append(hit)
                    break
    if not voices:
        single = get("Voices" + suffix) or (get("Voices") if not variation else None)
        voices = [single] if single else []
    return [inst] + list(dict.fromkeys(voices))


def write_audio(inputs, output):
    cmd = ["ffmpeg", "-y", "-v", "error"]
    for p in inputs:
        cmd += ["-i", str(p)]
    if len(inputs) > 1:
        cmd += ["-filter_complex", f"amix=inputs={len(inputs)}:duration=longest:normalize=0,alimiter=limit=0.95"]
    cmd += ["-ac", "2", "-ar", "48000", "-c:a", "adpcm_ima_wav", "-block_size", "256", str(output)]
    subprocess.run(cmd, check=True)


def lyrics(events):
    """Letras chegam palavra por palavra; cada evento vira uma legenda ate o proximo."""
    rows = [(int(e["t"]), str((e.get("v") or {}).get("lyric", "")).strip()) for e in events if e["e"] == "Lyrics"]
    rows.sort()
    return "".join(f"{t}|{min(t + 4000, rows[i + 1][0] if i + 1 < len(rows) else t + 3000)}|{text}\n"
                   for i, (t, text) in enumerate(rows) if text)


def convert(b, mod, meta_path):
    stem = meta_path.name[:-5]
    song = meta_path.parent.name
    variation = stem.split("-metadata", 1)[1].lstrip("-")
    meta = load_json(meta_path)
    chart = load_json(meta_path.with_name(meta_path.name.replace("-metadata", "-chart")))
    ident = re.sub(r"[^a-z0-9]+", "-", f"{mod.id}-{song}-{variation}".lower().replace("spookymod", "")).strip("-")
    ident = ident.replace("everyonesings", "es").replace("winter-horrorland", "winter")[:30]

    diff, notes = by_difficulty(chart["notes"])
    count, shakes = write_chart(b.data / f"{ident}.chr", notes)
    src = SUBSTITUTE_AUDIO.get((mod.id, song))
    if src:
        other = b.mods[src[0]]
        om = load_json(other.root / "data" / "songs" / src[1] / f"{src[1]}-metadata.json")
        write_audio(audio_inputs(other, src[1], src[2], om), b.data / f"{ident}.wav")
        b.problems.append(f"{mod.id}: audio de {song} veio danificado; usado o audio de {TITLES[src[0]]} {src[1]}")
    else:
        write_audio(audio_inputs(mod, song, variation, meta), b.data / f"{ident}.wav")

    speed = chart.get("scrollSpeed", {})
    speed = speed.get(diff, speed.get("default", 1.8)) if isinstance(speed, dict) else speed
    (b.data / f"{ident}.spd").write_text(f"{float(speed):.3f}\n")

    events = sorted(chart.get("events", []), key=lambda e: e["t"])
    text = lyrics(events)
    if text:
        (b.data / f"{ident}.sub").write_text(text, encoding="utf-8")

    pd = meta["playData"]
    ch = pd["characters"]
    names = (ch.get("girlfriend", "none"), ch.get("opponent", "none"), ch.get("player", "bf"))
    scene, stage = b.scene(mod, pd.get("stage", ""), names)

    lines = [f"S {t}\n" for t in sorted(set(shakes))]
    swaps, variants = [], []
    drain_from = None
    for e in events:
        t, v = int(e["t"]), e.get("v")
        if e["e"] == "DrainPlayersHealth":
            drain_from = t
        elif e["e"] == "DisableDrainPlayersHealth" and drain_from is not None:
            lines.append(f"D {drain_from} {t}\n")
            drain_from = None
        elif e["e"] == "ChangeCharacter" and isinstance(v, dict):
            slot = {"gf": 0, "girlfriend": 0, "dad": 1, "opponent": 1, "bf": 2, "boyfriend": 2}.get(v.get("character"))
            name = v.get("newchar")
            if slot is None:
                continue
            if name not in mod.chars:
                b.problems.append(f"{mod.id}: troca para '{name}' sem arquivo no mod, ignorada")
                continue
            if (slot, name) not in variants and len(variants) < 48:
                variants.append((slot, name))
            if (slot, name) in variants:
                swaps.append((t, slot, variants.index((slot, name))))
    if drain_from is not None:
        lines.append(f"D {drain_from} 2147483000\n")
    if variants:
        with open(b.data / f"{ident}.chs", "wb") as f:
            f.write(struct.pack(">I", len(variants)))
            for slot, name in variants:
                pack_character(f, b.char(mod, name, slot), stage, slot, half=True)
        lines += [f"C {t} {slot} {k}\n" for t, slot, k in swaps]
    if lines:
        (b.data / f"{ident}.ev").write_text("".join(lines))

    title = meta.get("songName", song).replace(" (Spooky Mix)", "").replace(" Everyonesings", "")
    if "modalt" in variation:
        title += " Alt"
    title = f"{TITLES[mod.id]} {title}".replace("|", "")[:40]
    print(f"  {title}: {count} notas ({diff}), cena {scene}, {len(variants)} trocas de personagem")
    return f"{title}|{ident}|{scene}|{ident}\n"


def main():
    data = pathlib.Path(sys.argv[1])
    mods = {a.split("=", 1)[0]: Mod(*a.split("=", 1)) for a in sys.argv[2:]}
    b = Builder(data, mods)
    lines, failed = [], []
    for mod in mods.values():
        for meta in sorted((mod.root / "data" / "songs").glob("*/*-metadata*.json")):
            if (mod.id, meta.parent.name) in REMOVED:
                continue
            before = set(data.iterdir())
            try:
                lines.append(convert(b, mod, meta))
            except Exception as e:
                failed.append(f"{mod.id}: {meta.stem} ({type(e).__name__}: {str(e)[:100]})")
                for p in set(data.iterdir()) - before:  # nada pela metade no pacote
                    p.unlink()
            sys.stdout.flush()
    songs = data / "songs.txt"
    songs.write_text("".join(lines) + songs.read_text(encoding="utf-8"), encoding="utf-8")
    report = [f"Musicas importadas: {len(lines)}"] + ["FALHOU " + f for f in failed] + sorted(set(b.problems))
    (data / "mods_relatorio.txt").write_text("\n".join(report) + "\n", encoding="utf-8")
    print("\n".join(report))


if __name__ == "__main__":
    main()

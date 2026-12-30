#!/usr/bin/env python3
"""Converte um mod Psych Engine reduzido (songs.json + pastas do mods/) para o formato do jogo.
uso: import_psych.py <data> <ident> <pasta do mod>"""
import pathlib, re, struct, sys
from PIL import Image
from import_vslice import Sparrow, load_json, write_chart, write_audio, pack_character, argb, fallback, W, H

KINDS = {"no animation": "noanim", "phantomnotes": "hurt"}  # phantom e armadilha (ignoreNote)


def notes_of(song):
    out = []
    for sec in song["notes"]:
        must = bool(sec.get("mustHitSection"))
        for n in sec.get("sectionNotes", []):
            t, lane, hold = float(n[0]), int(n[1]), float(n[2] or 0) if len(n) > 2 else 0
            if t < 0 or lane < 0:
                continue
            player = must != (lane % 8 >= 4)
            kind = KINDS.get(str(n[3]).lower(), "") if len(n) > 3 and n[3] else ""
            out.append({"t": t, "d": lane % 4 + (0 if player else 4), "l": hold, "k": kind})
    return out


def character(root, name, player):
    """-> 5 animacoes em coordenadas do mundo, relativas a posicao do personagem no palco."""
    path = root / "characters" / f"{name}.json"
    if not path.is_file():
        return None
    j = load_json(path)
    png = root / "images" / (j["image"] + ".png")
    if not (png.is_file() and png.with_suffix(".xml").is_file()):
        return None
    sheet = Sparrow(png, png.with_suffix(".xml"))
    by = {a["anim"]: a for a in j["animations"]}
    idle = "idle" if "idle" in by else "danceLeft"
    scale = j.get("scale") or 1
    flip = bool(j.get("flip_x")) != player  # regra do Psych
    px, py = j.get("position") or (0, 0)
    anims, shift = [], None
    for i, name in enumerate((idle, "singLEFT", "singDOWN", "singUP", "singRIGHT")):
        a = by.get(name) or by[idle]
        frames = sheet.frames(a["name"], a.get("indices") or None) or sheet.frames(by[idle]["name"], None)
        step = max(1, -(-len(frames) // (10 if i == 0 else 8)))
        ox, oy = a.get("offsets") or (0, 0)
        out = []
        for get in frames[::step]:
            im, x, y, fw, fh = get()
            if shift is None:  # o flixel escala em torno do centro do primeiro quadro
                shift = (fw / 2 * (1 - scale), fh / 2 * (1 - scale))
            w, h = max(1, round(im.width * scale)), max(1, round(im.height * scale))
            x *= scale
            if flip:
                im, x = im.transpose(Image.FLIP_LEFT_RIGHT), fw * scale - x - w
            out.append((im, px - ox + shift[0] + x, py - oy + shift[1] + y * scale, w, h))
        anims.append((out, max(1, min(30, round((a.get("fps") or 24) / step)))))
    return anims


class View:
    """Camera fixa que enquadra o oponente e o jogador; mesma interface do palco V-Slice."""
    def __init__(self, pos, chars):
        self.pos = pos
        boxes = [(pos[s][0] + x, pos[s][1] + y, pos[s][0] + x + w, pos[s][1] + y + h)
                 for s in (1, 2) if chars[s] for _, x, y, w, h in chars[s][0][0][:1]]
        x0, y0 = min(b[0] for b in boxes), min(b[1] for b in boxes)
        x1, y1 = max(b[2] for b in boxes), max(b[3] for b in boxes)
        self.zoom = max(0.3, min(1.0, W * 0.92 / (x1 - x0), H * 0.8 / (y1 - y0)))
        self.cx, self.bottom = (x0 + x1) / 2, y1

    def screen(self, x, y):
        return (x - self.cx) * self.zoom + W / 2, (y - self.bottom) * self.zoom + H - 40


def background(root, data, stage, view):
    lua = root / "stages" / f"{stage}.lua"
    text = lua.read_text(encoding="utf-8", errors="replace") if lua.is_file() else ""
    layers = []
    for animated, tag, image, x, y in re.findall(r"make(Animated)?LuaSprite\s*\(\s*'([^']*)'\s*,\s*'([^']*)'\s*,\s*([-\d.]+)\s*,\s*([-\d.]+)", text):
        png = root / "images" / (image + ".png")
        hidden = re.search(rf"'{re.escape(tag)}\.(visible'\s*,\s*false|alpha'\s*,\s*0\s*\))", text)
        front = re.search(rf"addLuaSprite\s*\(\s*'{re.escape(tag)}'\s*,\s*true", text)
        if not png.is_file() or hidden or front or tag == "dark":
            continue
        s = re.search(rf"scaleObject\s*\(\s*'{re.escape(tag)}'\s*,\s*([\d.]+)\s*,\s*([\d.]+)", text)
        sx, sy = (float(s[1]), float(s[2])) if s else (1, 1)
        if animated:  # fundo animado: fica parado no primeiro quadro
            prefix = re.search(rf"addAnimationByPrefix\s*\(\s*'{re.escape(tag)}'\s*,\s*'[^']*'\s*,\s*'([^']*)'", text)
            sheet = Sparrow(png, png.with_suffix(".xml"))
            part, fx, fy, fw, fh = sheet.frames(prefix[1] if prefix else "", None)[0]()
            image = Image.new("RGBA", (fw, fh))
            image.paste(part, (round(fx), round(fy)))
        else:
            image = Image.open(png).convert("RGBA")
        layers.append((image, float(x), float(y), sx, sy))
    if not layers:  # palco do jogo base: usa o do Gabs
        raw = (data / "s0.bg").read_bytes()
        return Image.frombytes("RGBA", struct.unpack(">II", raw[:8]), raw[8:], "raw", "ARGB")
    im = layers[0][0]  # fundo cobrindo a tela, para nao sobrar borda preta
    k = max(W / im.width, H / im.height)
    big = im.resize((round(im.width * k), round(im.height * k)), Image.BILINEAR)
    left, top = (big.width - W) // 2, (big.height - H) // 2
    screen = big.crop((left, top, left + W, top + H))
    screen.putalpha(255)
    for im, x, y, sx, sy in layers:
        x, y = view.screen(x, y)
        w, h = max(1, round(im.width * sx * view.zoom)), max(1, round(im.height * sy * view.zoom))
        box = (max(0, round(-x)), max(0, round(-y)), min(w, round(W - x)), min(h, round(H - y)))
        if box[0] >= box[2] or box[1] >= box[3]:
            continue
        part = im.resize((box[2] - box[0], box[3] - box[1]), Image.BILINEAR,
                         box=(box[0] * im.width / w, box[1] * im.height / h, box[2] * im.width / w, box[3] * im.height / h))
        screen.alpha_composite(part, (round(x) + box[0], round(y) + box[1]))
    return screen


def main():
    data, ident, root = pathlib.Path(sys.argv[1]), sys.argv[2], pathlib.Path(sys.argv[3])
    used = [int(m.group(1)) for p in data.glob("s*.spr") if (m := re.fullmatch(r"s(\d+)\.spr", p.name))]
    number, scenes, lines = max(used, default=-1) + 1, {}, []
    for folder, title in load_json(root / "songs.json"):
        key = f"{ident}-{folder.lower()}"[:30]
        song = load_json(root / "data" / folder / "chart.json")["song"]
        count, _ = write_chart(data / f"{key}.chr", notes_of(song))
        audio = [p for n in ("Inst", "Voices") if (p := root / "songs" / folder / f"{n}.ogg").is_file()]
        write_audio(audio, data / f"{key}.wav")
        (data / f"{key}.spd").write_text(f"{float(song.get('speed') or 2):.3f}\n")
        stage = song.get("stage") or "stage"
        opponent = song["player2"]
        events = root / "data" / folder / "events.json"
        if not (root / "characters" / f"{opponent}.json").is_file() and events.is_file():
            # "bf" provisorio no lugar do oponente: usa o primeiro da troca de personagem que existe
            opponent = next((x[2] for e in load_json(events)["song"].get("events", []) for x in e[1]
                             if x[0] == "Change Character" and x[1] == "dad" and character(root, x[2], False)), opponent)
        names = (song.get("gfVersion") or song.get("player3") or "gf", opponent, song["player1"])
        if (stage, names) not in scenes:
            chars = [character(root, n, s == 2) for s, n in enumerate(names)]
            sj = root / "stages" / f"{stage}.json"
            sj = load_json(sj) if sj.is_file() else {}
            pos = [sj.get("girlfriend", [400, 130]), sj.get("opponent", [100, 100]), sj.get("boyfriend", [770, 100])]
            for s in (1, 2):  # personagem do jogo base ou sprite danificado: usa o do Gabs
                if chars[s] is None:
                    print(f"  {names[s]}: sem sprite, usado o personagem do Gabs")
                    chars[s] = [([(im, x + 220, y + 450, w, h) for im, x, y, w, h in fr], fps)
                                for fr, fps in fallback(data, s)]
            view = View(pos, chars)
            (data / f"s{number}.bg").write_bytes(struct.pack(">II", W, H) + argb(background(root, data, stage, view)))
            with open(data / f"s{number}.spr", "wb") as f:
                for slot in range(3):
                    pack_character(f, chars[slot], view, slot)
            scenes[(stage, names)], number = number, number + 1
        lines.append(f"Omni {title}|{key}|{scenes[(stage, names)]}|{key}\n")
        print(f"  Omni {title}: {count} notas, cena {scenes[(stage, names)]}")
    songs = data / "songs.txt"
    songs.write_text("".join(lines) + songs.read_text(encoding="utf-8"), encoding="utf-8")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Presente de Natal (Coringa x Boyfriend), rostos no lugar das fotos e personagens da Chara.
uso: extra_scenes.py <data> [zip do mod Chara]"""
import sys, io, json, math, struct, random, pathlib, zipfile, subprocess, xml.etree.ElementTree as ET
from PIL import Image, ImageDraw, ImageFilter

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

# 2) fase de presente
def stage():
    bg = Image.new("RGBA", (1280, 720))
    d = ImageDraw.Draw(bg)
    for x in range(0, 1280, 8):  # cortina vermelha
        v = int(70 + 45 * math.sin(x / 38))
        d.rectangle((x, 0, x + 7, 560), fill=(v, 6, 14, 255))
    d.rectangle((0, 560, 1280, 720), fill=(40, 22, 16, 255))
    light = Image.new("RGBA", bg.size)
    ld = ImageDraw.Draw(light)
    for cx in (290, 990):
        ld.polygon([(cx - 30, 0), (cx + 30, 0), (cx + 230, 650), (cx - 230, 650)], fill=(255, 240, 200, 45))
    bg.alpha_composite(light.filter(ImageFilter.GaussianBlur(14)))
    d = ImageDraw.Draw(bg)
    rnd = random.Random(25)
    for x in range(20, 1280, 46):
        y = 22 + int(16 * math.sin(x / 90))
        d.ellipse((x - 9, y - 9, x + 9, y + 9), fill=rnd.choice([(255, 60, 60), (80, 255, 90), (255, 220, 60), (80, 170, 255)]))
    for _ in range(260):
        x, y, r = rnd.randrange(1280), rnd.randrange(720), rnd.choice([1, 1, 2, 3])
        d.ellipse((x - r, y - r, x + r, y + r), fill=(235, 240, 255, 255))
    return bg

number = 1 + max(int(p.stem[1:]) for p in out.glob("s*.spr"))
bf = read_spr(out / "s0.spr")[2]
joker = head("coringa_noel", 110, 170, 430, 470)
raw_image(out / f"s{number}.bg", stage())
write_spr(out / f"s{number}.spr", [None, joker, bf])

# musica: Jingle Bells (dominio publico) em tom sombrio, sintetizada aqui
RATE, BEAT = 48000, 60 / 132
E_, G_, C_, D_, F_, B_ = 311.13, 392.00, 261.63, 293.66, 349.23, 246.94  # Mi vira Mi bemol
A_ = [(E_, 1), (E_, 1), (E_, 2), (E_, 1), (E_, 1), (E_, 2), (E_, 1), (G_, 1), (C_, 1.5), (D_, .5), (E_, 4),
      (F_, 1), (F_, 1), (F_, 1.5), (F_, .5), (F_, 1), (E_, 1), (E_, 1), (E_, .5), (E_, .5)]
melody = A_ + [(E_, 1), (D_, 1), (D_, 1), (E_, 1), (D_, 2), (G_, 2)] + A_ + [(G_, 1), (G_, 1), (F_, 1), (D_, 1), (C_, 4)]
melody = melody * 2
total = 4 + sum(b for _, b in melody) + 2
pcm = [0.0] * int(total * BEAT * RATE)
def tone(start, dur, freq, vol, square=False):
    a = int(start * BEAT * RATE)
    n = int(dur * BEAT * RATE)
    for i in range(min(n, len(pcm) - a)):
        env = min(1, i / 300) * (1 - i / n) ** .6
        s = math.sin(2 * math.pi * freq * i / RATE)
        pcm[a + i] += vol * env * ((1 if s > 0 else -1) * .5 + s * .5 if square else s)
for b in range(int(total)):
    tone(b, .4, 62 if b % 2 == 0 else 190, .28 if b % 2 == 0 else .12)  # batida
    tone(b, 1, (65.41, 98.0, 87.31, 98.0)[(b // 4) % 4], .16, True)  # baixo
notes, t = [], 4.0
lanes = {B_: 0, C_: 0, D_: 1, E_: 2, F_: 3, G_: 3}
for i, (freq, beats) in enumerate(melody):
    half = i < len(melody) // 2  # primeira volta: chama e resposta; segunda: os dois juntos
    player = int((t - 4) % 8 >= 4)
    tone(t, beats * .95, freq * (1 if player else .5), .22, True)
    tone(t, beats * .95, freq * 2, .08)
    hold = int((beats - .5) * BEAT * 1000) if beats >= 2 else 0
    lane = (lanes[freq] + (i // 3 if not half else 0)) % 4
    notes.append((round(t * BEAT * 1000), hold, lane, 0, player))
    if not half:
        notes.append((round(t * BEAT * 1000), hold, (lane + 2) % 4, 0, 1 - player))
    t += beats
wav = subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                      "-ac", "2", "-c:a", "adpcm_ima_wav", out / "natal_coringa.wav"],
                     input=struct.pack(f"<{len(pcm)}h", *[int(max(-1, min(1, v)) * 30000) for v in pcm]), check=True)
notes.sort()
(out / "Coringa vs Boyfriend.chr").write_bytes(struct.pack(">4sI", b"CHR1", len(notes)) +
                                               b"".join(struct.pack(">IHBBB3x", *n) for n in notes))
splash = stage()
art = Image.open(PNG / "coringa_noel.png").convert("RGBA")
art.thumbnail((700, 590), Image.LANCZOS)
splash.alpha_composite(art, ((1280 - art.width) // 2, 20))
raw_image(out / "natal_coringa.load", splash)
extra = [f"Coringa vs Boyfriend|natal_coringa|{number}\n"]

# 3) personagens do mod Chara
def sparrow(z, base, name):
    find = lambda suffix: next(n for n in z.namelist() if "FanonCharaV3" in n and n.endswith(suffix))
    j = json.loads(z.read(find(f"/characters/{name}.json")).decode("utf-8-sig"))
    sheet = Image.open(io.BytesIO(z.read(find(f"/images/{j['image']}.png")))).convert("RGBA")
    subs = ET.fromstring(z.read(find(f"/images/{j['image']}.xml"))).findall("SubTexture")
    by = {a["anim"]: a for a in j["animations"]}
    def frames(anim):
        hit = sorted((s for s in subs if s.get("name").startswith(anim["name"])), key=lambda s: s.get("name"))
        if anim.get("indices"):
            hit = [hit[i] for i in anim["indices"] if i < len(hit)] or hit
        result = []
        for s in hit[::max(1, -(-len(hit) // 4))]:
            x, y, w, h = (int(s.get(k)) for k in ("x", "y", "width", "height"))
            im = sheet.crop((x, y, x + w, y + h))
            if s.get("rotated") == "true":
                im = im.transpose(Image.ROTATE_90)
            fw, fh = int(s.get("frameWidth", im.width)), int(s.get("frameHeight", im.height))
            full = Image.new("RGBA", (fw, fh))
            full.paste(im, (-int(s.get("frameX", 0)), -int(s.get("frameY", 0))))
            result.append(full.transpose(Image.FLIP_LEFT_RIGHT) if j.get("flip_x") else full)
        return result
    idle = by.get("idle") or by.get("danceLeft") or j["animations"][0]
    order = [idle] + [by.get(k, idle) for k in ("singLEFT", "singDOWN", "singUP", "singRIGHT")]
    first = frames(idle)
    box = next(b for b in (f.getbbox() for f in first) if b)
    k = min(450 / (box[3] - box[1]), 520 / (box[2] - box[0]))
    bx, by0 = (box[0] + box[2]) / 2, box[3]
    base_off = idle.get("offsets") or [0, 0]
    anims = []
    for a in order:
        off, packed = a.get("offsets") or [0, 0], []
        for im in frames(a) or first:
            x = 320 + (-bx - (off[0] - base_off[0])) * k
            y = 640 + (-by0 - (off[1] - base_off[1])) * k
            im = im.resize((max(1, min(1280, round(im.width * k))), max(1, min(720, round(im.height * k)))), Image.LANCZOS)
            packed.append((round(x), round(y), im))
        anims.append((max(1, round(len(packed) * 2.5)), packed))
    return anims

chara_lines = {}
if len(sys.argv) > 2 and sys.argv[2]:
    z = zipfile.ZipFile(sys.argv[2])
    players = {"best-friends": "floweh", "borracho": "samuel5", "genocide": "chara", "greetings": "chara",
               "hijo-de-la-gran-puta": "mehagocaca", "musophobia": "thefrigginmouse", "reason": "bambino",
               "too-upset": "chara", "unfairness": "creepymouse",
               "vindication": "din"}
    cache = {}
    for line in (out / "songs.txt").read_text(encoding="utf-8").splitlines():
        f = line.split("|")
        if not f[0].startswith("Chara ") or len(f) < 4:
            continue
        song = next((s for s in sorted(players, key=len, reverse=True)
                     if f[0][6:].lower().replace(" ", "-").startswith(s)), None)
        bg = out / f"{f[1]}.bg"
        if not song:
            print("sem personagem para", f[0])
            continue
        try:
            opponent = cache.get(song) or cache.setdefault(song, sparrow(z, out, players[song]))
        except Exception as e:  # personagem com formato nao suportado: fica so o fundo
            print("personagem falhou", f[0], e)
            continue
        number += 1
        raw = (bg if bg.exists() else out / "stage.raw").read_bytes()
        (out / f"s{number}.bg").write_bytes(raw)
        write_spr(out / f"s{number}.spr", [None, opponent, bf])
        bg.unlink(missing_ok=True)
        f[2] = str(number)
        chara_lines[line] = "|".join(f)
    print("Personagens da Chara:", len(chara_lines))

songs = (out / "songs.txt").read_text(encoding="utf-8").splitlines()
(out / "songs.txt").write_text("".join(extra) + "".join(chara_lines.get(l, l) + "\n" for l in songs), encoding="utf-8")
print("Fase de Natal:", len(notes), "notas, cena", extra[0].split("|")[2].strip())

"""Fase "Circo dos Horrores 3": cenario, personagens, notas com fotos, fonte das legendas e audio.
Tudo sai em data/ e e lido pelo nome do audio (natal_coringa.*)."""
import math, random, shutil, struct, subprocess, pathlib
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ART = pathlib.Path(__file__).parent.parent / "assets" / "natal"
ID, TITLE = "natal_coringa", "Circo dos Horrores 3"
LANE = [(194, 75, 153), (0, 192, 255), (18, 250, 5), (249, 57, 63)]
FACES = ["face_noel", "face_casa", "face_violao", "face_fliper"]   # esquerda, baixo, cima, direita
EXTRA = ["face_pose", "face_evento", "face_sono"]                  # aparecem a cada 25 de combo

def horror(size): return ImageFont.truetype(str(ART / "creepster.ttf"), size)

def stage():
    rnd = random.Random(25)
    bg = Image.new("RGBA", (1280, 720), (10, 6, 22, 255))
    d = ImageDraw.Draw(bg)
    for y in range(560):                                   # ceu da noite
        d.line((0, y, 1280, y), fill=(10 + y // 22, 6 + y // 60, 26 + y // 16, 255))
    d.ellipse((1010, 40, 1130, 160), fill=(235, 226, 200, 255))
    d.ellipse((1046, 30, 1160, 140), fill=(17, 8, 36, 255))
    for i in range(16):                                    # lona listrada do circo
        x0, x1 = -160 + i * 100, -60 + i * 100
        d.polygon([(640, 20), (x0, 250), (x1, 250)], fill=(122, 8, 18, 255) if i % 2 else (24, 6, 10, 255))
    for x in range(-160, 1440, 100):
        d.pieslice((x, 215, x + 100, 285), 0, 180, fill=(150, 12, 24, 255) if (x // 100) % 2 else (40, 8, 14, 255))
    for x in range(0, 1280, 8):                            # cortinas laterais
        if 190 < x < 1090: continue
        v = int(62 + 40 * math.sin(x / 17))
        d.rectangle((x, 250, x + 7, 560), fill=(v, 5, 14, 255))
    for base, h in ((640, 250),):                          # pinheiro de Natal ao fundo
        for k in range(4):
            w, top = 190 - k * 38, 510 - k * 58
            d.polygon([(base, top - 80), (base - w, top + 20), (base + w, top + 20)], fill=(10, 52 + k * 8, 30, 255))
        d.rectangle((base - 18, 528, base + 18, 565), fill=(50, 28, 14, 255))
        for _ in range(46):
            y = rnd.randrange(270, 520)
            half = int((y - 250) * .55)
            x = base + rnd.randrange(-half, half + 1)
            d.ellipse((x - 4, y - 4, x + 4, y + 4), fill=rnd.choice([(255, 70, 70), (255, 214, 70), (90, 170, 255)]))
    d.rectangle((0, 560, 1280, 720), fill=(196, 206, 228, 255))     # neve no chao
    for x in range(-40, 1320, 70):
        d.ellipse((x, 535, x + 120, 590), fill=(214, 222, 240, 255))
    d.rectangle((0, 600, 1280, 720), fill=(36, 16, 22, 255))        # palco
    for x in range(0, 1280, 80): d.line((640 + (x - 640) * .45, 600, x * 1.0, 720), fill=(70, 28, 34, 255), width=3)
    light = Image.new("RGBA", bg.size)
    ld = ImageDraw.Draw(light)
    for cx, color in ((270, (120, 255, 140, 42)), (960, (255, 90, 90, 40))):
        ld.polygon([(cx - 24, 0), (cx + 24, 0), (cx + 210, 640), (cx - 210, 640)], fill=color)
    bg.alpha_composite(light.filter(ImageFilter.GaussianBlur(16)))
    d = ImageDraw.Draw(bg)
    d.text((640, 14), "CIRCO DOS HORRORES", font=horror(46), anchor="ma", fill=(255, 224, 150), stroke_width=4, stroke_fill=(60, 0, 8))
    for x in range(20, 1280, 44):                          # fio (as lampadas piscam no jogo)
        d.line((x - 44, 262 + 12 * math.sin((x - 44) / 70), x, 262 + 12 * math.sin(x / 70)), fill=(30, 40, 30), width=3)
    return bg

def joker():
    """A foto fantasiada, recortada, com poses proprias para parado e para cada seta."""
    art = Image.open(ART / "coringa_corpo.png").convert("RGBA")
    box_w, box_h, x0, y0 = 430, 450, 60, 96
    k = min(box_w / art.width, box_h / art.height)
    art = art.resize((round(art.width * k), round(art.height * k)), Image.LANCZOS)
    fade = Image.new("L", art.size, 255)                       # a base da foto some suave
    fd = ImageDraw.Draw(fade)
    for i in range(70):
        fd.line((0, art.height - 1 - i, art.width, art.height - 1 - i), fill=i * 255 // 70)
    art.putalpha(ImageChops.multiply(art.getchannel("A"), fade))
    def frame(dx, dy, angle, sx=1.0, sy=1.0):
        im = art if sx == 1 and sy == 1 else art.resize((round(art.width * sx), round(art.height * sy)), Image.LANCZOS)
        im = im.rotate(angle, Image.BICUBIC, expand=True)
        im = im.crop(im.getbbox())
        return (round(x0 + box_w / 2 - im.width / 2 + dx), round(y0 + box_h - im.height + dy), im)
    # parado: 4 passos de danca de 2 batidas cada (8 quadros por passo)
    t = [i / 8 for i in range(8)]
    sway = [frame(round(26 * math.sin(2 * math.pi * v)), round(10 * abs(math.sin(4 * math.pi * v))), -6 * math.sin(2 * math.pi * v)) for v in t]
    jump = [frame(0, -round(46 * max(0, math.sin(2 * math.pi * v))), 0,
                  1 + .07 * max(0, -math.sin(2 * math.pi * v)), 1 - .08 * max(0, -math.sin(2 * math.pi * v))) for v in t]
    spin = [frame(0, 0, 0, max(.18, abs(math.cos(math.pi * v))), 1) for v in t]         # rodopio
    laugh = [frame(0, round(14 * (i % 2)), -9 + (i % 2) * 3, 1.02, 1 - .04 * (i % 2)) for i in range(8)]  # gargalhada
    anims = [(8, sway + jump + spin + laugh)]
    moves = [(-44, 6, 14, 1.0, 1.0), (0, 40, -4, 1.1, .86), (0, -52, 4, .93, 1.1), (44, 6, -14, 1.0, 1.0)]
    for dx, dy, a, sx, sy in moves:  # prepara, golpe, passa do ponto, treme e assenta
        anims.append((22, [frame(round(dx * f), round(dy * f), a * f, 1 + (sx - 1) * f, 1 + (sy - 1) * f)
                           for f in (-.2, .7, 1.25, 1.05, .9, 1.0, .85, .8)]))
    return anims

def note(face, color, lane):
    size = 118
    big = Image.new("RGBA", (size * 4, size * 4))
    d = ImageDraw.Draw(big)
    d.ellipse((8, 8, 464, 464), fill=(255, 255, 255, 255))
    d.ellipse((20, 20, 452, 452), fill=color + (255,))
    photo = Image.open(ART / f"{face}.png").convert("RGBA").resize((380, 380), Image.LANCZOS)
    mask = Image.new("L", (380, 380)); ImageDraw.Draw(mask).ellipse((0, 0, 379, 379), fill=255)
    big.paste(photo, (46, 46), mask)
    arrow = Image.new("RGBA", (200, 200))
    a = ImageDraw.Draw(arrow)
    a.polygon([(14, 100), (100, 18), (100, 62), (186, 62), (186, 138), (100, 138), (100, 182)],
              fill=color + (255,), outline=(255, 255, 255, 255), width=12)
    arrow = arrow.rotate((0, 90, -90, 180)[lane], Image.BICUBIC).resize((180, 180), Image.LANCZOS)
    big.alpha_composite(arrow, (146, 292))
    return big.resize((size, size), Image.LANCZOS)

def pop(face, color):
    im = Image.new("RGBA", (150, 150))
    ImageDraw.Draw(im).ellipse((0, 0, 149, 149), fill=color + (255,))
    photo = Image.open(ART / f"{face}.png").convert("RGBA").resize((136, 136), Image.LANCZOS)
    mask = Image.new("L", (136, 136)); ImageDraw.Draw(mask).ellipse((0, 0, 135, 135), fill=255)
    im.paste(photo, (7, 7), mask)
    return im

def sub_font(out, raw_image):
    """Fonte de terror com acentos (codigos 32..255): atlas 32x7 de celulas 40x52 + larguras."""
    font = horror(36)
    atlas, widths = Image.new("RGBA", (1280, 364)), bytearray()
    d = ImageDraw.Draw(atlas)
    for code in range(32, 256):
        ch = chr(code) if code < 127 or code >= 160 else " "
        x, y = (code - 32) % 32 * 40, (code - 32) // 32 * 52
        d.text((x + 3, y + 40), ch, font=font, anchor="ls", fill=(255, 246, 232, 255), stroke_width=3, stroke_fill=(70, 0, 6, 255))
        widths.append(min(38, max(10, round(font.getlength(ch)) + 2)))
    raw_image(out / "subfont.raw", atlas)
    (out / "subfont.w").write_bytes(bytes(widths))

def splash():
    im = stage()
    for i, face in enumerate(FACES + EXTRA):
        card = pop(face, LANE[i % 4]).resize((168, 168), Image.LANCZOS).rotate((-8, 6, -4, 9, -7, 5, -3)[i], Image.BICUBIC)
        im.alpha_composite(card, (40 + i * 172, 330 + (i % 2) * 70))
    ImageDraw.Draw(im).text((640, 110), "CORINGA  X  BOYFRIEND", font=horror(84), anchor="ma",
                            fill=(255, 60, 60), stroke_width=6, stroke_fill=(255, 240, 220))
    return im

def move(anims, dx, dy):
    return [(fps, [(x + dx, y + dy, im) for x, y, im in frames]) for fps, frames in anims]

def build(out, bf, raw_image, write_spr):
    bf = move(bf, -330, -40)   # fora da faixa escura das notas e acima da legenda
    number = 1 + max(int(p.stem[1:]) for p in out.glob("s*.spr"))
    raw_image(out / f"s{number}.bg", stage())
    write_spr(out / f"s{number}.spr", [None, joker(), bf])
    for lane, face in enumerate(FACES):
        raw_image(out / f"{ID}.n{lane}", note(face, LANE[lane], lane))
    for i, face in enumerate(EXTRA):
        raw_image(out / f"{ID}.p{i}", pop(face, LANE[(i + 1) % 4]))
    sub_font(out, raw_image)
    raw_image(out / f"{ID}.load", splash())
    shutil.copy(ART / f"{ID}.sub", out / f"{ID}.sub")
    shutil.copy(ART / f"{ID}.chr", out / f"{ID}.chr")
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", ART / f"{ID}.ogg", "-ar", "48000", "-ac", "2",
                    "-c:a", "adpcm_ima_wav", out / f"{ID}.wav"], check=True)
    (out / f"{ID}.fx").write_text("511\n")      # duracao da batida em ms
    print("Fase do Coringa: cena", number)
    return f"{TITLE}|{ID}|{number}|{ID}\n"

"""Cenarios e personagens do Vs Sonic.EXE no formato de cena do jogo (sN.bg + sN.spr)."""
import json, pathlib, re, struct, tempfile
import xml.etree.ElementTree as ET
from PIL import Image
from import_vslice import Atlas, Sparrow, argb

Image.MAX_IMAGE_PIXELS = None
FIRST = 500
# musica: camadas do mod, de tras para a frente (pasta/arquivos)
BG = """
tooslow=STORY MODE/slow:fondo,bg3,bg2,bg1
youcantrun=STORY MODE/yrc:sky,hill2,hill1,trees,floor
tripletrouble=STORY MODE/tt/bgn:../bgx/bg,trees3,trees2,trees1,floor
finalescape=STORY MODE/final/escape:bg1,clouds1,bg2,clouds2,objects1
yourself=STORY MODE/eye:bg,edificio_fondo,edificio_de_adelante
miasma=DSK/Miasma:sky,montanasnegrascomotuano,Tree,floor
hellbent=LORD X/hellbent:BG-N1,plataformna
fate=LORD X/fate:bluescreen,finalGround
gottago=LORD X/gottago:bg
cycles=LORD X/cycles:sky,motains,clouds,grass
hedge=HOG/bg/normal:sky,mountains,floor
manualblast=HOG/bg/evil:sky,mountains,floor
monochromatic=MONO/bg:cielo 7,montanas 4,suelo 3
herworld=NEEDLEMOUSE/herworld:bg
roundabout=NEEDLEMOUSE/roundabout:sky,bg3,bg2,bg1
sunshine=TAILS DOLL/soullessbg:bg
soulless=TAILS DOLL/soullessbg:bg,sombra
malediction=CURSE/Park:bg,city,foreground
faker=EXE/faker/newBG:sky,clouds,mountaints2,mountaints,totems
godspeed=EXE/god:son,mount2,mount1,floor
blacksun=EXE/black sun:3
universalcollapse=OMW/universal-collapse:1,2,3
hollow=DEVOID/hollow:sky,city,floor
mania=CRAZY TAILS/bg:bg
fightorflight=STARVED/starved/new bg:sky,bg,floor
prey=STARVED/starved/new bg:sky,bg,floor
hijackedtransmission=RERUN/bg:bg,piso
forestalldesire=REQUITAL/bg:bg-2,bg-f
deception=REQUITAL/bg/deception:deseption
haze=GRIEVING/grieving/haze/2nd:artisussss,mountains,totems,ground3
uhoh=GRIEVING/grieving/uh-oh/new:sky,trees3,trees2,trees,floor
flash=SOINK/bg:desktop
digitalized=SONICJAM/bg:sky,bg
vanillamilk=SUNKY/bg:bg,floor
chocolatemilk=SUNKY/chocolate/bg:bg1,bg2
foundyou=NORMALCD/bg:bg
endlessus=MAJIN/majin:bg
endlessjp=MAJIN/mazin:bg-2
predesign=MOVIE/bg:2
lifeanddeath=TRILOGY/bg:sky,clouds,terrain
chaos=FLEETWAY/bg:1
fakebaby=NMI/bg/room:2
longstrider=OMW/longstrider/bg:sky,clouds,mountains,water,floor
b4cksl4sh=SL4SH/newbg:bg,floor
sharpyshowdown=EXETIOR/SS:bg,arch,floor
starline=CHAOTIX/bg:horizonsky,horizonbg,piso
fatality=FATAL/fatality/new/domain:fondo2,montanas,edificios,piso2
personel=EXE/faker/newBG:sky,mountaints
toofest=HOG/bg/normal:sky,mountains,floor
burning=DSK/Miasma:sky,montanasnegrascomotuano,floor
expulsion=GRIEVING/grieving/haze/3rd:sun-clouds,water,ground
substantial=TAILS DOLL/soullessbg:bg
"""
# nome do personagem no chart -> folha do mod
CHAR = dict(x.split("=") for x in """bf=BOYFRIEND;bfh=bfhog;DSK=BF-DSK;dsk=BF-DSK;hog=hog;gfh=gfhog;tails=knux;sonic.exe=xeno-p2;
sonic.exe 2=xeno-p2;triple-trouble=xenott;xeno-intro=xenointro;bf-intro=bfrunningfe;mirror look2=lookalike;bfu=bfu;omw=omw;omwls=omwlongstrider;
bfls=longstriderbf;sonicprey=sonicprey;furnace=newfurnace;prey=starved_sheet;starved=starved_sheet;bf-tails=starved_tails;
bf-uhoh=bf-sad;demogri=demogri;bf-red=bf rojo;dad=dad;handdd=hands;nmitv=nmi tv;exe=exe;bf-exe=bf perpectiva;hellbentintro=hellbentintro;
RedGlove=RedGlove;bf-faker=bf faker;faker=fakernew;bf-mania=bf-chaotix;mania=mania;coldsteel=coldsteelnew;coldsteel_bf=bfcoldsteelnew;
lord x v1=lordx po;lordx=cycleslordx;sonic=RERUN;bfchaotix=bf-chaotix;faker_chaotix=faker_chaotix;bf-sunky=vanilla-milk-bf;
sunkympeg=vanilla-milk-sunky;bft=BF-Trilogy;bratwurst=Bratburst;bf jp=BFJP;mazin=MAZIN JP;bf m=BOYFRIEND;majin=vanilla/tv/majin-tv;
Needlemouse=needlemousee;Needlemouse2=nedlemouseherwolrd;bf-needle=needle-bf;bf-needle-scared=needle_bf_scared;bfsanic=Bf-sanic;sanic=Sanic;
bf-sunkeh=bf-sunkeh;sunky=Sunky;mono=mono;bfc=bfc;Curse nerviso=curse;bfsl4sh=sl4sh_bf;sl4sh=sl4sh;bf-fatal=Bf-Fatality;fatal-sonic=Fatal-error;
bffletway=bf-floating;fletway=super sonic;bf-req=bfreq;requital=deception/requital 2;requital-beast=requital p3;genesys=genesys-eggman;
educator=edcuator;boifendevil=digitalized boyfriend;madjamsonic=digitalized boyfriend;movie_sonic=uglysonic;devoid=devoid;exetior=exeteiros;
sonichu=sonichu;bfgf=bfgf;GOD=GOD;metal=metal;normal=normalcd;boifend=digitalized boyfriend;taildol=tails doll;p2doll=tails doll;
jamsonic=digitalized boyfriend;soink=soink""".replace("\n", "").split(";"))


def norm(t):
    return re.sub(r"[^a-z0-9]", "", t.lower())


def definitions(exe):
    """-> (folha -> json do personagem, musica -> (player2, player1))"""
    dec, chars, songs = json.JSONDecoder(strict=False), {}, {}
    for m in re.finditer(rb"[\t\n\r\x20-\xff]{80,}", exe):
        s = m.group()
        if b'"animations"' not in s and b"sectionNotes" not in s:
            continue
        t = s.decode("utf-8", "replace")
        try:
            o = dec.raw_decode(t[t.find("{"):])[0]
        except ValueError:
            continue
        if "animations" in o and "image" in o:
            key = o["image"].split(",")[0].strip().replace("characters/", "", 1)
            chars.setdefault(key, []).append(o)  # varias versoes: a montagem tenta uma a uma
        elif "sectionNotes" in t:
            g = o["song"] if isinstance(o.get("song"), dict) else o
            if "player2" in g:
                songs.setdefault(norm(str(g["song"])), (g.get("player2"), g.get("player1")))
    for v in chars.values():
        v.sort(key=lambda o: -len(o["animations"]))
    return chars, songs


def atlases(exe):
    """Atlas animados embutidos no .exe, sem nome de arquivo: (animacoes, folhas)."""
    dec, anims, maps = json.JSONDecoder(strict=False), [], []
    for m in re.finditer(rb'\{\s*"(?:ATLAS|AN|ANIMATION)"\s*:', exe):
        end = exe.find(b"\0", m.start())
        try:
            text = exe[m.start():end].decode("utf-8", "replace")
            o = dec.raw_decode(text)[0]
        except ValueError:
            continue
        if "ATLAS" in o:
            names = {str(x["SPRITE"]["name"]) for x in o["ATLAS"]["SPRITES"]}
            size = (o.get("meta") or {}).get("size") or {}
            maps.append((m.start(), (size.get("w"), size.get("h")), names, text))
        else:
            labels = set(re.findall(r'"(?:SN|N|SYMBOL_name|name)"\s*:\s*"((?:[^"\\]|\\.)*)"', text))
            used = set(re.findall(r'"(?:ASI"\s*:\s*\{\s*"N|ATLAS_SPRITE_instance"\s*:\s*\{\s*"name)"\s*:\s*"([^"]*)"', text))
            anims.append((m.start(), labels, used, text))
    return anims, maps


class Files:
    def __init__(self, z, tmp):
        self.z, self.tmp = z, pathlib.Path(tmp)
        self.names = {}
        for n in sorted(z.namelist()):  # assets/shared primeiro: o bf certo
            if n.startswith(("contents/", "assets/shared/")) and "/images/" in n:
                self.names.setdefault(n.split("/images/", 1)[1].lower(), n)

    def get(self, rel):
        n = self.names.get(rel.lower())
        return pathlib.Path(self.z.extract(n, self.tmp)) if n else None

    def embedded(self, asset, wanted):
        """Monta a pasta do atlas com o json do .exe que tem as animacoes e o tamanho da imagem."""
        webps = sorted(n for n in self.z.namelist()
                       if n.lower().endswith(".webp") and f"/images/{asset.lower()}/spritemap" in n.lower())
        if not webps:
            return None
        anims, maps = self.atlas
        sizes = [Image.open(self.z.extract(n, self.tmp)).size for n in webps]
        score = lambda a: sum(any(l == w or l.startswith(w) for l in a[1]) for w in wanted)
        for a in sorted((a for a in anims if score(a) == len(wanted)), key=lambda a: len(a[1])):
            chosen, names = [], set()
            for size in sizes:  # a folha do mesmo tamanho que mais cobre os recortes usados
                same = [m for m in maps if m[1] == size]
                if not same:
                    break
                best = max(same, key=lambda m: (len(a[2] & (m[2] - names)), -abs(m[0] - a[0])))
                chosen.append(best)
                names |= best[2]
            if len(chosen) != len(sizes) or len(a[2] - names) > len(a[2]) // 50:
                continue
            folder = pathlib.Path(self.z.extract(webps[0], self.tmp)).parent
            (folder / "Animation.json").write_text(a[3], encoding="utf-8")
            for n, m in zip(webps, chosen):
                p = pathlib.Path(self.z.extract(n, self.tmp))
                Image.open(p).save(p.with_suffix(".png"))
                p.with_suffix(".json").write_text(m[3], encoding="utf-8")
            return Atlas(folder)
        return None

    def sheet(self, asset, wanted=()):
        png, xml = self.get(asset + ".webp"), self.get(asset + ".xml")
        if png and xml:
            return Sparrow(png, xml)
        anim = self.get(asset + "/Animation.json")
        if not anim:
            return self.embedded(asset, wanted)
        prefix = self.names[(asset + "/animation.json").lower()].rsplit("/", 1)[0] + "/"
        for n in self.z.namelist():
            if n.startswith(prefix) and not n.endswith("/"):
                p = pathlib.Path(self.z.extract(n, self.tmp))
                if p.suffix == ".webp":
                    Image.open(p).save(p.with_suffix(".png"))
        return Atlas(anim.parent)


def character(files, j, height, cx, feet):
    """-> [(quadros ja na tela, fps)] * 5: parado, esquerda, baixo, cima, direita."""
    src = files.sheet(j["image"].split(",")[0].strip(), sorted({a["name"] for a in j["animations"] if a["anim"] == "idle" or a["anim"].startswith("sing") and len(a["anim"]) < 10}))
    if not src:
        return None
    by = {a["anim"]: a for a in j["animations"]}
    idle = by.get("idle") or by.get("danceLeft") or j["animations"][0]
    scale = j.get("scale") or 1
    sets = []
    for role in ("idle", "singLEFT", "singDOWN", "singUP", "singRIGHT"):
        a = idle if role == "idle" else by.get(role, idle)
        got = src.frames(a["name"], a.get("indices"))
        limit = 10 if role == "idle" else 8
        step = max(1, -(-len(got) // limit))
        frames = [f for g in got[::step] if (f := g())]
        sets.append((a, frames, step))
    if not sets[0][1]:
        return None
    im0, x0, y0, fw, fh = sets[0][1][0]
    box = im0.getbbox() or (0, 0, im0.width, im0.height)
    k = height / ((box[3] - box[1]) * scale)
    k = min(k, 600 / ((box[2] - box[0]) * scale))
    io = idle.get("offsets") or [0, 0]
    # ancora: meio e base do desenho parado
    ax, ay = (x0 + (box[0] + box[2]) / 2) * scale, (y0 + box[3]) * scale
    out = []
    for a, frames, step in sets:
        off = a.get("offsets") or [0, 0]
        ready = []
        for im, x, y, _, _ in frames or sets[0][1]:
            if j.get("flip_x") and not j.get("_player"):
                im, x = im.transpose(Image.FLIP_LEFT_RIGHT), fw - x - im.width
            px = cx + (x * scale - off[0] + io[0] - ax) * k
            py = feet + (y * scale - off[1] + io[1] - ay) * k
            w, h = max(1, round(im.width * scale * k)), max(1, round(im.height * scale * k))
            small = im.resize((w, h), Image.BILINEAR)
            b = small.getbbox() or (0, 0, 1, 1)
            # recorta no que aparece na tela (o jogo exige quadro dentro de 1280x720)
            l, t = max(b[0], -round(px)), max(b[1], -round(py))
            r, btm = min(b[2], 1280 - round(px)), min(b[3], 720 - round(py))
            if r <= l or btm <= t:
                l, t, r, btm = b[0], b[1], b[0] + 1, b[1] + 1
            ready.append((round(px) + l, round(py) + t, small.crop((l, t, r, btm))))
        fps = a.get("fps") or 24
        out.append((ready, max(1, min(30, round(fps / step)))))
    return out


def background(files, spec):
    folder, names = spec.split(":")
    canvas = Image.new("RGBA", (1280, 720), (0, 0, 0, 255))
    used = 0
    for name in names.split(","):
        base = folder
        if name.startswith("../"):
            base, name = folder.rsplit("/", 1)[0], name[3:]
        sub = base.split("/", 1)[1] + "/" if "/" in base else ""
        path = files.get(f"{sub}{name}.webp")
        if not path:
            print("  camada ausente:", base, name)
            continue
        im = Image.open(path).convert("RGBA")
        k = max(1280 / im.width, 720 / im.height)
        im = im.resize((max(1280, round(im.width * k)), max(720, round(im.height * k))), Image.BILINEAR)
        x, y = (im.width - 1280) // 2, im.height - 720
        canvas.alpha_composite(im.crop((x, y, x + 1280, y + 720)))
        used += 1
    if not used:
        return None
    # escurecido para as notas continuarem visiveis
    return Image.blend(canvas, Image.new("RGBA", canvas.size, (0, 0, 0, 255)), 0.25)


def build(z, data, folders):
    """-> {pasta da musica: numero da cena}"""
    chars, songs = definitions(z.read("Vs Sonic.exe"))
    specs = dict(line.split("=", 1) for line in BG.strip().splitlines())
    scenes = {}
    with tempfile.TemporaryDirectory() as tmp:
        files = Files(z, tmp)
        files.atlas = atlases(z.read("Vs Sonic.exe"))
        for number, folder in enumerate(sorted(folders), FIRST):
            key = norm(folder)
            try:
                bg = background(files, specs[key]) if key in specs else None
                if bg is None:
                    print(f"sem cenario: {folder}")
                    continue
                people = []
                for slot, name in enumerate(songs.get(key, (None, None))):
                    made = None
                    for j in chars.get(CHAR.get(name, ""), []):
                        try:
                            made = character(files, dict(j, _player=slot == 1), *((420, 330, 700) if slot == 0 else (300, 950, 700)))
                        except Exception as e:
                            print(f"  versao ignorada de {name}: {type(e).__name__} {e}")
                        if made:
                            break
                    if not made:
                        print(f"sem personagem: {folder} {name}")
                    people.append(made)
            except Exception as e:  # uma folha estranha nao derruba as outras musicas
                print(f"sem cena: {folder}: {type(e).__name__} {e}")
                continue
            (data / f"s{number}.bg").write_bytes(struct.pack(">II", 1280, 720) + argb(bg))
            with open(data / f"s{number}.spr", "wb") as out:
                for who in [None, people[0], people[1]]:  # gf, oponente, jogador
                    for ready, fps in who or [([], 1)] * 5:
                        out.write(struct.pack(">II", len(ready), fps))
                        for x, y, im in ready:
                            out.write(struct.pack(">iiII", x, y, *im.size) + argb(im))
            scenes[folder] = number
    print(f"Sonic.EXE: {len(scenes)} cenas")
    return scenes

#!/usr/bin/env python3
"""Importa o mod Vs Sonic.EXE (charts embutidos no .exe, audio em contents/*/songs).
uso: import_sonicexe.py <data> <unofficial-windows-hotfix4b.zip>"""
import json, pathlib, re, struct, subprocess, sys, tempfile, zipfile
from concurrent.futures import ThreadPoolExecutor
from import_vslice import write_chart, write_audio
import sonicexe_stages

STORY = ["tooslow", "youcantrun", "tripletrouble", "finalescape", "yourself"]
KINDS = {"phantom note": "hurt", "no animation": "noanim"}
# (musica, sufixo, video em contents/): sem sufixo toca antes da fase; "-fim" toca ao vencer
CUTS = [("too-slow", "", "STORY MODE/videos/tooslow.mp4"),
        ("you-cant-run", "", "STORY MODE/videos/YRC.mp4"),
        ("triple-trouble", "", "STORY MODE/videos/tripletrouble.mp4"),
        ("personel", "", "COLDSTEEL/videos/intro.mp4"),
        ("mania", "", "CRAZY TAILS/videos/Who is he.mp4"),
        ("hijacked-transmission", "", "RERUN/videos/cnintro.mp4"),
        ("digitalized", "", "SONICJAM/videos/introdigitalized.mp4"),
        ("soulless", "", "TAILS DOLL/videos/soulless.mp4"),
        ("fakebaby", "", "NMI/videos/fakebaby.mp4"),
        ("fakebaby", "-fim", "NMI/videos/fakebabyfinal.mp4")]


def norm(text):
    return re.sub(r"[^a-z0-9]", "", text.lower())


def charts(exe):
    out = {}
    for m in re.finditer(rb"[\t\n\r\x20-\xff]{200,}", exe):
        s = m.group()
        if b"sectionNotes" not in s:
            continue
        o = json.JSONDecoder(strict=False).raw_decode(s[s.find(b"{"):].decode("utf-8", "replace"))[0]
        v1 = str(o.get("format", "")).startswith("psych_v1")
        song = o["song"] if isinstance(o.get("song"), dict) else o
        notes = []
        for sec in song["notes"]:
            must = bool(sec.get("mustHitSection"))
            for n in sec.get("sectionNotes", []):
                t, lane = float(n[0]), int(n[1])
                if t < 0 or lane < 0:
                    continue
                player = lane % 8 < 4 if v1 else must != (lane % 8 >= 4)
                kind = str(n[3]).lower() if len(n) > 3 and n[3] else ""
                ring = kind == "ring note"  # sempre do jogador, qualquer que seja o lado no chart
                notes.append({"t": t, "d": lane % 4 + (0 if player else 4), "ring": ring,
                              "l": 0 if ring or len(n) <= 2 else float(n[2] or 0), "k": KINDS.get(kind, "")})
        key = norm(str(song["song"]))
        if key not in out or len(notes) > len(out[key][2]):
            out[key] = (str(song["song"]), float(song.get("speed") or 2), notes)
    return out


def cutscene(video, data, name):
    """Converte para o formato do jogo: <name>.mjv (quadros JPEG) e <name>.wav."""
    ff = ["ffmpeg", "-loglevel", "error", "-y", "-i", str(video)]
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(ff + ["-vf", "fps=20,scale=640:360:force_original_aspect_ratio=decrease,pad=640:360:-1:-1",
                             "-pix_fmt", "yuvj420p", "-q:v", "6", f"{tmp}/%05d.jpg"], check=True)
        frames = sorted(pathlib.Path(tmp).glob("*.jpg"))
        with open(data / f"{name}.mjv", "wb") as f:
            f.write(b"MJV1" + struct.pack(">4I", 640, 360, 20, len(frames)))
            for p in frames:
                b = p.read_bytes()
                f.write(struct.pack(">I", len(b)) + b)
    # video mudo: fica sem .wav e o jogo toca so a imagem
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream=index",
                            "-of", "csv=p=0", str(video)], capture_output=True, text=True, check=True)
    if probe.stdout.strip():
        subprocess.run(ff + ["-vn", "-ar", "48000", "-ac", "2", "-c:a", "adpcm_ima_wav", str(data / f"{name}.wav")], check=True)


def cutscenes(z, data):
    with tempfile.TemporaryDirectory() as tmp:
        for folder, suffix, video in CUTS:
            key = f"fnf-exe-{folder}"[:30]
            cutscene(z.extract(f"contents/{video}", tmp), data, f"cut-{key}{suffix}")
    print(f"Sonic.EXE: {len(CUTS)} cutscenes convertidas")


JUMPS = "STORY MODE/images/tt/jump/"
# imagem, som do mod
SCARES = {"tails": (JUMPS + "Tails.webp", "jumpscareSound"), "knuckles": (JUMPS + "Knuckles.webp", "jumpscareSound"),
          "eggman": (JUMPS + "Eggman.webp", "jumpscareSound"),
          "simple": ("STORY MODE/images/slow/simplejump.webp", "simplejumpsound")}


def scare_events(exe):
    """{musica: [(ms, duracao, nome do susto ou None para chiado)]} a partir dos eventos do mod."""
    out = {}
    for m in re.finditer(rb"[\t\n\r\x20-\xff]{60,}", exe):
        s = m.group()
        if b"Static" not in s and b"static" not in s and b"Jumpscare" not in s:
            continue
        try:
            o = json.JSONDecoder(strict=False).raw_decode(s[s.find(b"{"):].decode("utf-8", "replace"))[0]
            song = o["song"] if isinstance(o.get("song"), dict) else o
            events = [(float(e[0]), x) for e in song.get("events") or [] if isinstance(e, list) and len(e) == 2 for x in e[1]]
        except (ValueError, TypeError, AttributeError):
            continue
        title = norm(str(song.get("song") or ""))
        for t, x in events:
            if x[0] == "TooSlowStatic":
                out.setdefault("tooslow", set()).add((int(t), 250, None))
            elif x[0] == "TripleTStatic":
                out.setdefault("tripletrouble", set()).add((int(t), 300, None))
            elif x[0] == "static" and title:
                out.setdefault(title, set()).add((int(t), 150, None))
            elif x[0] == "Jumpscare" and title:
                out.setdefault(title, set()).add((int(t), 600, str(x[1]).lower() or "tails"))
    # o susto do Too Slow e fixo no codigo do mod, sem evento no chart: horarios escolhidos aqui
    if "tooslow" in out:
        out["tooslow"] |= {(81700, 600, "simple"), (190700, 600, "simple")}
    return {k: sorted(v, key=lambda e: (e[0], e[2] or "")) for k, v in out.items()}


def zoom_events(exe):
    """{musica: [ms]} dos eventos de zoom de camera dos charts."""
    out = {}
    for m in re.finditer(rb"[\t\n\r\x20-\xff]{60,}", exe):
        s = m.group()
        if b"Add Camera Zoom" not in s:
            continue
        try:
            o = json.JSONDecoder(strict=False).raw_decode(s[s.find(b"{"):].decode("utf-8", "replace"))[0]
            song = o["song"] if isinstance(o.get("song"), dict) else o
            times = {int(float(e[0])) for e in song.get("events") or []
                     if isinstance(e, list) and len(e) == 2 and any(x[0] == "Add Camera Zoom" for x in e[1])}
        except (ValueError, TypeError, AttributeError, IndexError):
            continue
        if times and song.get("song"):
            out.setdefault(norm(str(song["song"])), set()).update(times)
    return {k: sorted(t for t in v if t >= 0) for k, v in out.items()}


def add_scares(z, data, key, events, tmp):
    """Grava <key>.jmp e .j0.. e mistura o som do susto no audio (sem custo durante o jogo)."""
    from PIL import Image
    images, rows, sounds = [], [], []
    for t, length, name in events:
        index = -1
        if name in SCARES:
            picture, sound = SCARES[name]
            if name not in images:
                im = Image.open(z.extract(f"contents/{picture}", tmp)).convert("RGBA").resize((1280, 720))
                black = Image.new("RGBA", im.size, (0, 0, 0, 255))
                r, g, b, a = Image.alpha_composite(black, im).split()
                (data / f"{key}.j{len(images)}").write_bytes(
                    struct.pack(">II", 1280, 720) + Image.merge("RGBA", (a, r, g, b)).tobytes())
                images.append(name)
            index = images.index(name)
            sounds.append((t, z.extract(f"contents/STORY MODE/sounds/{sound}.ogg", tmp)))
        rows.append(f"{t}|{length}|{index}\n")
    (data / f"{key}.jmp").write_text("".join(rows))
    if sounds:
        song, mixed = data / f"{key}.wav", data / f"{key}.mix.wav"
        cmd = ["ffmpeg", "-y", "-v", "error", "-i", str(song)]
        for _, p in sounds:
            cmd += ["-i", str(p)]
        chain = "".join(f"[{i}]aresample=48000,adelay={t}:all=1[s{i}];" for i, (t, _) in enumerate(sounds, 1))
        chain += "[0]" + "".join(f"[s{i}]" for i in range(1, len(sounds) + 1))
        chain += f"amix=inputs={len(sounds) + 1}:duration=first:normalize=0,alimiter=limit=0.95"
        subprocess.run(cmd + ["-filter_complex", chain, "-ac", "2", "-ar", "48000", "-c:a", "adpcm_ima_wav",
                              "-block_size", "256", str(mixed)], check=True)
        mixed.replace(song)


def main():
    data = pathlib.Path(sys.argv[1])
    data.mkdir(parents=True, exist_ok=True)
    z = zipfile.ZipFile(sys.argv[2])
    exe = z.read("Vs Sonic.exe")
    found = charts(exe)
    scares = scare_events(exe)
    zooms = zoom_events(exe)
    songs = {}
    for i in z.infolist():
        p = i.filename.split("/")
        if len(p) == 5 and p[0] == "contents" and p[2] == "songs" and p[4].endswith(".ogg") and "vhs" not in p[4].lower():
            songs.setdefault(p[3], []).append(i)

    def one(folder):
        title, speed, notes = found[norm(folder)]
        key = f"fnf-exe-{folder}"[:30]
        count, _ = write_chart(data / f"{key}.chr", notes)
        (data / f"{key}.spd").write_text(f"{speed:.3f}\n")
        with tempfile.TemporaryDirectory() as tmp, zipfile.ZipFile(sys.argv[2]) as zz:
            files = sorted(songs[folder], key=lambda i: (not i.filename.endswith("Inst.ogg"), i.filename))
            write_audio([zz.extract(i, tmp) for i in files], data / f"{key}.wav")
            if norm(folder) in scares:
                add_scares(zz, data, key, scares[norm(folder)], tmp)
        if zooms.get(norm(folder)):
            (data / f"{key}.zm").write_text("".join(f"{t}\n" for t in zooms[norm(folder)]))
        return f"{title}|{key}|{scenes.get(folder, -1)}|{key}\n"

    order = sorted(songs, key=lambda f: (STORY.index(norm(f)) if norm(f) in STORY else len(STORY), f))
    scenes = sonicexe_stages.build(z, data, songs)
    with ThreadPoolExecutor(4) as pool:
        lines = list(pool.map(one, order))
    cutscenes(z, data)
    menu = data / "songs.txt"
    old = menu.read_text(encoding="utf-8") if menu.is_file() else ""
    menu.write_text("".join(lines) + old, encoding="utf-8")
    print(f"Sonic.EXE: {len(lines)} musicas importadas")


if __name__ == "__main__":
    main()

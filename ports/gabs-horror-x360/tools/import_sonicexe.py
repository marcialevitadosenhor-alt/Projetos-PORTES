#!/usr/bin/env python3
"""Importa o mod Vs Sonic.EXE (charts embutidos no .exe, audio em contents/*/songs).
uso: import_sonicexe.py <data> <unofficial-windows-hotfix4b.zip>"""
import json, pathlib, re, struct, subprocess, sys, tempfile, zipfile
from concurrent.futures import ThreadPoolExecutor
from import_vslice import write_chart, write_audio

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


def main():
    data = pathlib.Path(sys.argv[1])
    data.mkdir(parents=True, exist_ok=True)
    z = zipfile.ZipFile(sys.argv[2])
    found = charts(z.read("Vs Sonic.exe"))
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
        return f"{title}|{key}|-1|{key}\n"

    order = sorted(songs, key=lambda f: (STORY.index(norm(f)) if norm(f) in STORY else len(STORY), f))
    with ThreadPoolExecutor(4) as pool:
        lines = list(pool.map(one, order))
    cutscenes(z, data)
    menu = data / "songs.txt"
    old = menu.read_text(encoding="utf-8") if menu.is_file() else ""
    menu.write_text("".join(lines) + old, encoding="utf-8")
    print(f"Sonic.EXE: {len(lines)} musicas importadas")


if __name__ == "__main__":
    main()

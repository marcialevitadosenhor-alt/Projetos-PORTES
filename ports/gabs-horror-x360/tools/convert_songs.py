#!/usr/bin/env python3
"""uso: convert_songs.py <pasta Game> <saida>. Charts -> .chr (BE), musicas -> IMA ADPCM WAV 48 kHz."""
import sys, re, struct, subprocess, pathlib
src, out = map(pathlib.Path, sys.argv[1:3]); out.mkdir(parents=True, exist_ok=True)
KIND = {"0": 0, "Hurt Note": 1, "Suicide Note": 2, "Muddle Note": 3, "MajinNote": 4}
def notes(p, player):
    t = p.read_text(encoding="utf-8-sig").strip().strip('"').strip().split("  ")
    assert len(t) % 5 == 0, p.name
    return [(round(float(a) * 1000), round(float(s)), int(l) - 1, KIND.get(k, 0), player)
            for a, l, s, k, _ in zip(*[iter(t)] * 5)]
for bf in sorted(src.glob("* ChartBF.json")):
    song = bf.name[:-len(" ChartBF.json")]
    try:
        n = sorted(notes(bf, 1) + notes(src / f"{song} ChartDad.json", 0))
    except Exception as e:
        print("PULADO", song, e); continue
    (out / f"{song}.chr").write_bytes(struct.pack(">4sI", b"CHR1", len(n)) +
        b"".join(struct.pack(">IHBBB3x", a, min(s, 65535), l, k, p) for a, s, l, k, p in n))
    print(song, len(n))
for a in sorted(src.glob("*.aac")):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", a, "-ar", "48000", "-ac", "2",
                    "-c:a", "adpcm_ima_wav", out / f"{a.stem}.wav"], check=True)

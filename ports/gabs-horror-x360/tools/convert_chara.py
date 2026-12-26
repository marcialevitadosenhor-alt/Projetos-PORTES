#!/usr/bin/env python3
"""Mod VS Fanon Chara (Psych Engine) -> .chr/.wav no topo do menu. uso: convert_chara.py <pasta do mod> <data>"""
import sys, re, json, struct, pathlib, subprocess
src, out = map(pathlib.Path, sys.argv[1:3])
FIRST = ["musophobia", "unfairness", "hijo-de-la-gran-puta"]
rest = sorted(p.name for p in (src / "songs").iterdir() if p.is_dir() and p.name not in FIRST and not p.name.endswith("-old"))
lines = []
for song in FIRST + rest:
    charts = sorted(p for p in (src / "data" / song).glob("*.json")
                    if p.stem not in ("meta", "dialogue", "events") and not p.stem.endswith("-old"))
    text = re.sub(r",(\s*[\]}])", r"\1", charts[0].read_text(encoding="utf-8-sig").strip("\0 \r\n\t"))
    d = json.JSONDecoder(strict=False).raw_decode(text)[0]
    if isinstance(d.get("song"), dict):
        d = d["song"]
    v1 = str(d.get("format", "")).startswith("psych_v1")
    notes = []
    for sec in d["notes"]:
        for n in sec["sectionNotes"]:
            t, k = float(n[0]), int(n[1])
            if k < 0:
                continue
            first = k % 8 < 4
            player = first if v1 else first == bool(sec.get("mustHitSection"))
            hurt = len(n) > 3 and "hurt" in str(n[3]).lower()
            notes.append((max(0, round(t)), min(65535, max(0, round(float(n[2] or 0)))), k % 4, int(hurt), int(player)))
    notes.sort()
    seen, clean = {}, []  # charts "impossible" empilham notas iguais: ficaria impossivel no controle
    for n in notes:
        key = (n[2], n[4])
        if key not in seen or n[0] - seen[key] > 30:
            clean.append(n); seen[key] = n[0]
    notes = clean
    assert 0 < len(notes) <= 20000, (song, len(notes))
    name, audio = "Chara " + song, "c_" + song[:20]
    (out / f"{name}.chr").write_bytes(struct.pack(">4sI", b"CHR1", len(notes)) +
                                      b"".join(struct.pack(">IHBBB3x", *n) for n in notes))
    tracks = [p for p in (src / "songs" / song / f for f in ("Inst.ogg", "Voices.ogg")) if p.exists()]
    mix = ["-filter_complex", "amix=inputs=2:duration=longest:normalize=0,alimiter"] if len(tracks) > 1 else []
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", *[a for p in tracks for a in ("-i", p)], *mix,
                    "-ar", "48000", "-ac", "2", "-c:a", "adpcm_ima_wav", out / f"{audio}.wav"], check=True)
    lines.append(f"{name}|{audio}|-1\n")
    print(name, len(notes))
p = out / "songs.txt"
p.write_text("".join(lines) + p.read_text())

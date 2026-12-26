#!/usr/bin/env python3
"""Ataques de serra do Termination (QTEvents.json) -> <musica>.atk, sprites e sons.
uso: convert_qt.py <Game> <data>"""
import json, struct, subprocess, sys, pathlib
from PIL import Image

ALERT, PREPARE, FIRE = 1, 2, 3
COUNT = {"": 1, "1": 1, "2": 2, "3": 3, "4": 4, "single": 1, "double": 2, "triple": 3, "quadruple": 4, "quad": 4}
NAMES = ["single", "double", "triple", "quad"]

def classify(name, value):
    """(tipo, quantidade) do evento original, ou None se nao for um ataque."""
    value = str(value).strip().lower()
    if name == "KB_Alert": return ALERT, COUNT.get(value, 1)
    if name == "KB_AlertDouble": return ALERT, 2
    if name == "KB_AttackPrepare": return PREPARE, 1
    if name == "KB_AttackFire": return FIRE, COUNT.get(value, 1)
    if name == "KB_AttackFireDOUBLE": return (PREPARE, 1) if value == "1" else (FIRE, 2)
    return None

def attacks(events):
    out = []
    for e in events:
        kind = classify(e[1], e[2] if len(e) > 2 else "")
        if kind: out.append((round(float(e[0]) * 1000),) + kind)
    return sorted(out)

def main(src, out):
    charts = 0
    for path in sorted(src.glob("* QTEvents.json")):
        song = path.name[:-len(" QTEvents.json")]
        data = json.loads(path.read_text(encoding="utf-8-sig"))
        if not data.get("dodge_enabled"): continue
        ev = attacks(data["events"])
        (out / f"{song}.atk").write_bytes(struct.pack(">4sI", b"ATK1", len(ev)) +
            b"".join(struct.pack(">IBB2x", *e) for e in ev))
        charts += 1
        print(song, sum(e[1] == FIRE for e in ev), "ataques")
    if not charts: raise SystemExit("Nenhum QTEvents.json com esquiva encontrado")

    # posicoes quadro a quadro (1920x1080 no original) -> 1280x720
    raw = (src / "data.js").read_text(encoding="utf-8")
    game = json.JSONDecoder().raw_decode(raw[raw.index("{"):])[0]
    def child(v, name): return next(c for c in v["children"] if c["name"] == name)
    pose = next(v for l in game["layouts"] for v in l.get("variables", []) if v["name"] == "QTFramePose")
    lay = bytearray()
    groups = [(f"qw{i}", "Warning" + n.capitalize(), f"alert-{n}") for i, n in enumerate(NAMES)]
    groups += [("qp", "BladePrepare", "prepare"), ("qf", "BladeFire", "fire")]
    for prefix, key, anim in groups:
        for i, frame in enumerate(child(pose, key)["children"]):
            x, y, w, h = (float(child(frame, a)["value"]) * 2 / 3 for a in "XYWH")
            w, h = min(1280, max(1, round(w))), min(720, max(1, round(h)))
            im = Image.open(src / f"kb_attack_animation_{anim}{i:04d}.png").convert("RGBA").resize((w, h), Image.LANCZOS)
            r, g, b, a = im.split()
            (out / f"{prefix}_{i}.raw").write_bytes(struct.pack(">II", w, h) + Image.merge("RGBA", (a, r, g, b)).tobytes())
            lay += struct.pack(">ii", round(x), round(y))
    (out / "qt.lay").write_bytes(lay)

    sounds = [f"qt_alert_{n}" for n in ("single", "double", "triple", "quadruple")]
    sounds += [f"qt_attack_{n}" for n in ("single", "double", "triple", "quadruple")] + ["qt_dodge01"]
    for i, name in enumerate(sounds):
        found = sorted(src.rglob(name + ".ogg"))
        if not found: raise SystemExit(f"Som ausente: {name}.ogg")
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", found[0], "-ar", "48000", "-ac", "2",
                        "-f", "s16be", out / f"qt{i}.pcm"], check=True)

if __name__ == "__main__":
    src, out = map(pathlib.Path, sys.argv[1:3])
    main(src, out)

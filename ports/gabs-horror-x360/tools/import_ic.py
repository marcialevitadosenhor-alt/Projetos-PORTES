#!/usr/bin/env python3
"""Indie Cross - Crossed Out: audio, cenario e sprites originais. uso: import_ic.py <data>
O executavel do mod veio danificado (charts perdidos): as notas sao GERADAS a partir das vozes."""
import pathlib, struct, subprocess, sys
import numpy as np
from PIL import Image
from import_vslice import Sparrow, write_chart, write_audio, pack_character, argb, W, H

src = pathlib.Path(__file__).resolve().parent.parent / "assets" / "indiecross"


def auto_notes(path):
    """Ataques do audio (fluxo espectral); turnos de 8 s entre oponente e jogador."""
    rate, hop, size = 22050, 256, 1024
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", str(path), "-ac", "1", "-ar", str(rate), "-f", "f32le", "-"],
                         check=True, capture_output=True).stdout
    x = np.frombuffer(raw, "<f4")
    spec = np.array([np.log1p(10 * np.abs(np.fft.rfft(x[i:i + size] * np.hanning(size))))
                     for i in range(0, len(x) - size, hop)])
    flux = np.r_[0, np.maximum(np.diff(spec, axis=0), 0).sum(1)]
    bins = np.arange(spec.shape[1])
    peaks, last = [], -1000
    for i in range(20, len(flux) - 20):
        t = (i * hop + size / 2) * 1000 / rate
        if t - last >= 140 and flux[i] == flux[i - 3:i + 4].max() and flux[i] > 1.25 * flux[i - 20:i + 20].mean() + 3:
            after = spec[i:i + 4].sum(0)
            peaks.append((t, float((after * bins).sum() / max(after.sum(), 1e-9))))
            last = t
    cuts = np.quantile([c for _, c in peaks], [0.25, 0.5, 0.75])
    notes, previous = [], -1
    for t, c in peaks:
        lane = int(np.searchsorted(cuts, c))
        if lane == previous and len(notes) % 3 == 0:
            lane = (lane + 1) % 4
        previous = lane
        player = int(t // 8000) % 2 == 1
        notes.append({"t": t, "d": lane + (0 if player else 4), "l": 0, "k": ""})
    return notes


def character(name, prefixes, flip, left, scale):
    sheet = Sparrow(src / f"{name}.png", src / f"{name}.xml")
    anims = []
    for i, prefix in enumerate(prefixes):
        frames = sheet.frames(prefix, None)
        if not frames:
            raise RuntimeError(f"{name}: sem animacao {prefix}")
        step = max(1, -(-len(frames) // (10 if i == 0 else 8)))
        out = []
        for get in frames[::step]:
            im, x, y, fw, fh = get()
            if flip:
                im, x = im.transpose(Image.FLIP_LEFT_RIGHT), fw - x - im.width
            out.append((im, (x - fw / 2) * scale + left, (y - fh) * scale,
                        round(im.width * scale), round(im.height * scale)))
        anims.append((out, max(1, round(24 / step))))
    return anims


class Screen:
    zoom, pos = 1.0, [(0, 0), (300, 690), (980, 690)]

    def screen(self, x, y):
        return x, y


def names(xml, *wanted):
    """Acha o nome completo de cada animacao no atlas por palavras-chave."""
    import re
    all_names = [re.sub(r"\d{4}$", "", n) for n in re.findall(r'name="([^"]+)"', xml.read_text(errors="replace"))]
    result = []
    for words in wanted:
        match = [n for n in all_names if all(w in n.lower() for w in words) and "miss" not in n.lower()]
        if not match:
            raise RuntimeError(f"{xml.name}: animacao {words} nao encontrada em {sorted(set(all_names))}")
        result.append(min(match, key=len))
    return result


def main():
    data = pathlib.Path(sys.argv[1])
    used = [int(p.stem[1:]) for p in data.glob("s*.spr") if p.stem[1:].isdigit()]
    scene = max(used, default=-1) + 1
    bg = Image.open(src / "bg.jpg").convert("RGBA")
    (data / f"s{scene}.bg").write_bytes(struct.pack(">II", W, H) + argb(bg))
    cup = character("cup", names(src / "cup.xml", ["standing"], ["left"], ["down"], ["up"], ["right"]), False, 0, 1.15)
    bf = character("bf", names(src / "bf.xml", ["idle"], ["left"], ["down"], ["up"], ["right"]), False, 0, 0.8)
    with open(data / f"s{scene}.spr", "wb") as f:
        for slot, anims in enumerate((None, cup, bf)):
            pack_character(f, anims, Screen(), slot)
    lines = []
    for song, title in (("crossedout", "Crossed Out"), ("choma", "Choma")):
        key = f"ic-{song}"
        count, _ = write_chart(data / f"{key}.chr", auto_notes(src / f"{song}-Voices.ogg"))
        write_audio([src / f"{song}-Inst.ogg", src / f"{song}-Voices.ogg"], data / f"{key}.wav")
        (data / f"{key}.spd").write_text("2.800\n")
        lines.append(f"Indie Cross {title} (auto)|{key}|{scene}|{key}\n")
        print(f"  Indie Cross {title}: {count} notas geradas, cena {scene}")
    songs = data / "songs.txt"
    songs.write_text("".join(lines) + songs.read_text(encoding="utf-8"), encoding="utf-8")


if __name__ == "__main__":
    main()

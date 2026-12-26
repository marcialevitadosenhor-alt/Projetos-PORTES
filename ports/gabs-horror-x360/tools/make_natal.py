#!/usr/bin/env python3
"""Monta a batalha Coringa x Boyfriend a partir da musica original (roda no PC, nao no CI).
uso: make_natal.py <musica.wav> <voz.wav> <instrumental.wav> <saida assets/natal>
voz/instrumental: separacao MDX-Net (UVR-MDX-NET-Voc_FT); instrumental = musica - voz.
Turnos: o Coringa canta um trecho (mix original) e o Boyfriend responde em bips na mesma
melodia, sobre o mesmo instrumental, cortado na batida."""
import sys, struct, pathlib, subprocess
import numpy as np, soundfile as sf, librosa
from scipy.signal import lfilter, resample_poly

mix, sr = sf.read(sys.argv[1], always_2d=True)
voc, _ = sf.read(sys.argv[2], always_2d=True)
inst, _ = sf.read(sys.argv[3], always_2d=True)
out = pathlib.Path(sys.argv[4]); out.mkdir(parents=True, exist_ok=True)
assert sr == 44100
END = 78.3  # depois disso o arquivo e silencio
mono_v = librosa.resample(voc.mean(1).astype(np.float32), orig_sr=sr, target_sr=22050)
mono_i = librosa.resample(inst.mean(1).astype(np.float32), orig_sr=sr, target_sr=22050)
SR, H = 22050, 256
t_of = lambda f: f * H / SR

# ---- batidas e cortes dos turnos ----
_, beats = librosa.beat.beat_track(y=mono_i, sr=SR, units="time", hop_length=H)
step = float(np.median(np.diff(beats)))
grid = list(beats)
while grid[-1] < END: grid.append(grid[-1] + step)
rms = librosa.feature.rms(y=mono_v, frame_length=1024, hop_length=H)[0]
smooth = np.convolve(rms, np.ones(7) / 7, "same")
def quiet_near(t, width):
    a, b = max(0, int((t - width) * SR / H)), min(len(smooth), int((t + width) * SR / H))
    return t_of(a + int(np.argmin(smooth[a:b])))
cuts, vcuts, last = [0.0], [0.0], 0.0
while END - last > 12.5:
    target = last + 16 * step  # 4 compassos
    near = [g for g in grid if abs(g - target) <= 4.5 * step]
    best = min(near, key=lambda g: smooth[int(quiet_near(g, .25) * SR / H)] / (smooth.mean() + 1e-9) + .06 * abs(g - target) / step)
    cuts.append(float(best)); vcuts.append(quiet_near(best, .25)); last = best
cuts.append(END); vcuts.append(END)

# ---- silabas da voz do Coringa: ataque, duracao, altura e forca ----
env = librosa.onset.onset_strength(y=mono_v, sr=SR, hop_length=H)
onsets = librosa.onset.onset_detect(onset_envelope=env, sr=SR, hop_length=H, backtrack=False, delta=.05, wait=8)
f0, _, _ = librosa.pyin(mono_v, fmin=80, fmax=800, sr=SR, hop_length=H, frame_length=2048)
# tom da musica (perfis de Krumhansl) para afinar as respostas
chroma = librosa.feature.chroma_cqt(y=librosa.effects.harmonic(mono_i + mono_v), sr=SR).mean(1)
MAJ = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88]
MIN = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]
key, mode = max(((k, m) for k in range(12) for m in (0, 1)), key=lambda km: np.corrcoef(np.roll((MAJ, MIN)[km[1]], km[0]), chroma)[0, 1])
SCALE = [(key + i) % 12 for i in ((0, 2, 4, 5, 7, 9, 11), (0, 2, 3, 5, 7, 8, 10))[mode]]
def snap(midi):
    return min((n for n in range(int(midi) - 3, int(midi) + 4) if n % 12 in SCALE), key=lambda n: abs(n - midi))
peak = np.percentile(rms, 95)
syl = []
for i, o in enumerate(onsets):
    t = t_of(o)
    end = t_of(onsets[i + 1]) if i + 1 < len(onsets) else END
    a, b = o, min(len(rms), int(min(end, t + 1.4) * SR / H) + 1)
    if b - a < 2 or rms[a:a + 8].max() < peak * .12: continue
    quiet = np.nonzero(rms[a + 3:b] < peak * .10)[0]
    if len(quiet): b = a + 3 + int(quiet[0])
    pitch = f0[a:b][np.isfinite(f0[a:b])]
    midi = float(np.median(librosa.hz_to_midi(pitch))) if len(pitch) else (syl[-1][2] if syl else 60)
    syl.append([t, t_of(b) - t, midi, float(env[max(0, o - 1):o + 3].max())])

MIN_GAP = .148  # no maximo ~6,7 notas/s: dificil, mas tocavel
def thin(items):
    kept = []
    for s in items:
        if kept and s[0] - kept[-1][0] < MIN_GAP:
            if s[3] > kept[-1][3] * 1.6 and (len(kept) < 2 or s[0] - kept[-2][0] >= MIN_GAP): kept[-1] = s
            continue
        kept.append(s)
    return kept

def lanes(items):
    """grave -> esquerda ... agudo -> direita, sem repetir a mesma seta em sequencia rapida."""
    q = np.quantile([s[2] for s in items], [.25, .5, .75])
    result = []
    for i, s in enumerate(items):
        l = int(np.searchsorted(q, s[2]))
        fast = i and s[0] - items[i - 1][0] < .24
        triple = i >= 2 and result[-1] == result[-2] == l
        if i and l == result[-1] and (fast or triple):
            up = s[2] >= items[i - 1][2]
            l = l + 1 if (up and l < 3) or l == 0 else l - 1
        result.append(l)
    return result

# ---- voz do Boyfriend: silaba sintetizada com formantes ("bi", "bo", "ba", "be") ----
VOWEL = {"i": (320, 2250, 3000), "o": (480, 900, 2500), "a": (780, 1300, 2650), "e": (520, 1850, 2600)}
def resonator(x, f, bw):
    r = np.exp(-np.pi * bw / sr)
    return lfilter([1 - r], [1, -2 * r * np.cos(2 * np.pi * f / sr), r * r], x)
def beep(midi, dur, vowel):
    n = int(dur * sr); t = np.arange(n) / sr
    hz = librosa.midi_to_hz(midi)
    bend = 1 - .09 * np.exp(-t / .018)                       # o "b" sobe para a nota
    vib = 1 + .011 * np.sin(2 * np.pi * 6.2 * t) * np.clip((t - .14) / .1, 0, 1)
    phase = 2 * np.pi * np.cumsum(hz * bend * vib) / sr
    src = sum(np.sin(k * phase) / k ** .85 for k in range(1, max(2, int(6500 / hz))))
    f1, f2, f3 = VOWEL[vowel]
    def formants(a, b, c):
        return resonator(src, a, 90) * 1.0 + resonator(src, b, 130) * .75 + resonator(src, c, 200) * .35
    glide = np.clip(t / .035, 0, 1)
    y = formants(230, 800, 2200) * (1 - glide) + formants(f1, f2, f3) * glide
    y += .10 * src
    y = np.tanh(2.2 * y / (np.abs(y).max() + 1e-9))
    env_ = np.minimum(1, t / .006) * np.minimum(1, (dur - t) / .028).clip(0) * (1 - .25 * np.clip(t / dur, 0, 1))
    return y * env_

def vowel_for(i, items, s):
    if s[1] > .42: return "i"                                  # nota longa: "biiip"
    prev = items[i - 1][2] if i else s[2]
    if s[2] - prev > 1.5: return "i"
    if prev - s[2] > 1.5: return "o"
    return "a" if s[3] > np.median([x[3] for x in items]) else "e" if i % 2 else "o"

voiced = rms > peak * .2
bf_level = float(np.sqrt(np.mean(mono_v[: int(END * SR)][np.repeat(voiced, H)[: int(END * SR)]] ** 2)))
FADE = int(.012 * sr)
def ramp(x):
    x = x.copy(); r = np.linspace(0, 1, FADE)[:, None]
    x[:FADE] *= r; x[-FADE:] *= r[::-1]
    return x

song = np.zeros((int((2 * END + 6) * sr), 2))
notes, phrases, turns = [], [], []
pos = 0.0
S = lambda t: int(round(t * sr))
def add(buf, at):
    a = S(at); n = min(len(buf), len(song) - a)
    song[a:a + n] += buf[:n]
for k in range(len(cuts) - 1):
    a, b, va, vb = cuts[k], cuts[k + 1], vcuts[k], vcuts[k + 1]
    length = b - a
    items = thin([s for s in syl if va <= s[0] < vb - .03])
    # vez do Coringa: instrumental cortado na batida + voz original cortada na respiracao
    jpos = pos
    add(ramp(inst[S(a):S(b)]), jpos)
    add(ramp(voc[S(va):S(vb)]), jpos + (va - a))
    for s, l in zip(items, lanes(items)):
        hold = int((s[1] - .1) * 1000) if s[1] > .45 else 0
        notes.append((round((jpos + s[0] - a) * 1000), hold, l, 0, 0))
    # legendas: frases entre respiracoes, com 1,6 a 3,6 s
    act = [(t_of(i), bool(v)) for i, v in enumerate(voiced) if va <= t_of(i) < vb]
    start = None; quiet = 0
    for t, v in act:
        if v:
            if start is None: start = t
            quiet = 0; end = t
        elif start is not None:
            quiet += H / SR
        if start is not None and ((quiet > .09 and t - start > 1.6) or t - start > 3.6):
            phrases.append((jpos + start - a, jpos + end - a + .06)); start = None; quiet = 0
    if start is not None:
        if end - start < .7 and phrases and jpos + start - a - phrases[-1][1] < .5: phrases[-1] = (phrases[-1][0], jpos + end - a)
        else: phrases.append((jpos + start - a, jpos + end - a + .06))
    turns.append((jpos, jpos + length, 0))
    pos += length
    # vez do Boyfriend: mesmo instrumental, mesma melodia e ritmo
    bpos = pos
    add(ramp(inst[S(a):S(b)]), bpos)
    items = [s for s in items if s[0] - a < length - .1 and s[0] >= a]
    ls = lanes(items)
    last_chord = -9
    strong = np.quantile([s[3] for s in items], .85) if items else 0
    for i, (s, l) in enumerate(zip(items, ls)):
        nxt = items[i + 1][0] if i + 1 < len(items) else b
        room = nxt - s[0]
        hold = s[1] > .42
        dur = min(max(.10, s[1]), room - .012, 1.2)
        midi = snap(s[2])
        while midi < 58: midi += 12     # registro do Boyfriend
        while midi > 72: midi -= 12
        at = bpos + s[0] - a
        v = vowel_for(i, items, s)
        y = beep(midi, max(.09, dur), v)
        t = round(at * 1000)
        ln = int((dur - .08) * 1000) if hold else 0
        notes.append((t, ln, l, 0, 1))
        prev_gap = s[0] - items[i - 1][0] if i else 9
        if s[3] >= strong and at - last_chord > 3.5 and prev_gap > .24 and room > .24:  # acento: nota dupla
            third = snap(midi + 4)
            y = (y + .7 * beep(third, max(.09, dur), v)) / 1.4
            notes.append((t, ln, (l + 2) % 4, 0, 1)); last_chord = at
        y = y * (bf_level * 1.25 / (np.sqrt(np.mean(y ** 2)) + 1e-9))
        add(np.stack([y, y], 1), at)
    turns.append((bpos, bpos + length, 1))
    pos += length
song = song[: S(pos + .6)]
song *= min(1.0, .97 / np.abs(song).max())
notes.sort()

subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "f32le", "-ar", str(sr), "-ac", "2", "-i", "-",
                "-c:a", "libvorbis", "-q:a", "5", out / "natal_coringa.ogg"], input=song.astype(np.float32).tobytes(), check=True)
(out / "natal_coringa.chr").write_bytes(struct.pack(">4sI", b"CHR1", len(notes)) +
                                        b"".join(struct.pack(">IHBBB3x", *n) for n in notes))
phrases = [(s, min(e, phrases[i + 1][0]) if i + 1 < len(phrases) else e) for i, (s, e) in enumerate(phrases)]
sub = out / "natal_coringa.sub"
if not sub.exists() or "|?" in sub.read_text(encoding="utf-8"):
    mmss = lambda t: f"{int(t // 60)}:{t % 60:05.2f}"
    text = ["# LEGENDAS do Coringa. Formato: inicio_ms|fim_ms|texto",
            "# Troque o ? pelo que e cantado no trecho (o tempo do mp3 original esta no comentario).",
            "# Acentos funcionam (salve em UTF-8). Enquanto for ?, o jogo mostra [REVISAR TRECHO n]."]
    for i, (s, e) in enumerate(phrases, 1):
        k = max(j for j in range(len(turns)) if turns[j][0] <= s + .01)
        off = cuts[k // 2] - turns[k][0]
        text += [f"# trecho {i}: mp3 {mmss(s + off)} a {mmss(e + off)}", f"{round(s * 1000)}|{round(e * 1000)}|?"]
    sub.write_text("\n".join(text) + "\n", encoding="utf-8")
bfn = [n for n in notes if n[4]]
print(f"bpm {60 / step:.1f} tom {['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][key]} {['maior','menor'][mode]}")
print("cortes", [round(c, 2) for c in cuts])
print(f"duracao {pos:.1f}s notas coringa {len(notes) - len(bfn)} boyfriend {len(bfn)} legendas {len(phrases)} batida_ms {step * 1000:.0f}")

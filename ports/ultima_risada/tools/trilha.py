# Trilha original gerada por código: PCM 48 kHz, estéreo, 16 bits big-endian (~19 min, ~220 MB).
import sys, numpy as np
R, SEC = 48000, 48  # 24 trechos de 48 s
rng = np.random.default_rng(7)
t = np.arange(R * SEC) / R
notes = [220, 261.63, 329.63, 311.13, 246.94, 207.65, 174.61, 164.81]
with open(sys.argv[1], 'wb') as out:
    for part in range(24):
        root = [55, 49, 58.27, 51.91][part % 4]
        st = np.zeros((len(t), 2))
        for ch in range(2):
            for k, mul in enumerate([1, 1.5, 2.003 + ch * .004, 3.01]):
                st[:, ch] += np.sin(2*np.pi*root*mul*t + ch) * (.5 + .5*np.sin(2*np.pi*t*(k+1)/SEC + k)) * .07 / (k + 1)
            air = np.convolve(rng.standard_normal(len(t)), np.ones(60) / 60, 'same')
            st[:, ch] += air * (.12 + .1*np.sin(2*np.pi*t/16 + ch*2))
        for i in range(2, SEC - 4, 2 + part % 3):  # caixinha de música
            f = notes[rng.integers(len(notes))] * 2
            x = t[:R*4]
            tone = (np.sin(2*np.pi*f*x) + .4*np.sin(2*np.pi*f*2.76*x)) * np.exp(-x*2.2) * .07
            pan = rng.random()
            for echo, g in ((0, 1), (int(R*.37), .4)):
                a = i*R + echo
                st[a:a+len(x), 0] += tone * g * (1 - pan); st[a:a+len(x), 1] += tone * g * pan
        fade = np.minimum(1, np.minimum(t, SEC - t) / 2)[:, None]
        (np.clip(st * fade, -1, 1) * 30000).astype('>i2').tofile(out)

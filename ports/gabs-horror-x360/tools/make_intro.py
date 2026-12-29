#!/usr/bin/env python3
"""Video de abertura: python3 make_intro.py video.mp4 -> assets/intro.mjv e assets/intro.wav"""
import pathlib, struct, subprocess, sys, tempfile

W, H, FPS = 640, 360, 20
out = pathlib.Path(__file__).resolve().parent.parent / "assets"
src = sys.argv[1]
ff = ["ffmpeg", "-loglevel", "error", "-y", "-i", src]
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run(ff + ["-vf", f"fps={FPS},scale={W}:{H}:force_original_aspect_ratio=decrease,pad={W}:{H}:-1:-1",
                         "-pix_fmt", "yuvj420p", "-q:v", "6", f"{tmp}/%05d.jpg"], check=True)
    frames = sorted(pathlib.Path(tmp).glob("*.jpg"))
    with open(out / "intro.mjv", "wb") as f:
        f.write(b"MJV1" + struct.pack(">4I", W, H, FPS, len(frames)))
        for p in frames:
            b = p.read_bytes()
            f.write(struct.pack(">I", len(b)) + b)
subprocess.run(ff + ["-vn", "-ar", "48000", "-ac", "2", "-c:a", "adpcm_ima_wav", str(out / "intro.wav")], check=True)

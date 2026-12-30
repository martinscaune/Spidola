# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the lab's window without a screen, to see a theme or to prove that a change left the look alone.

Run: .venv/bin/python tools/lab_shot.py OUT.png [--theme FOLDER] [--lab PROGRAM] [--compare OLD.png] [--size WxH]   (about 1 s)
--theme uses that theme folder; --compare exits with 1 if any pixel outside the CPU figures differs from OLD.png.
"""
import argparse
import math
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

from PIL import Image, ImageChops

ROOT = pathlib.Path(__file__).resolve().parent.parent
CHAIN = "screamer drive=70 analog_delay delay=300 bypass=1 plate".split()  # a lit, a dark and a selected pedal
CPU_BOX = (405, 142, 600, 164)  # px: the CPU figures, different at every run

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument("out")
ap.add_argument("--theme")
ap.add_argument("--lab", default=ROOT / "build" / "check" / "sim" / "lab" / "spidola-lab")
ap.add_argument("--compare")
ap.add_argument("--size", default="1500x860", help="the window's size in px")
a = ap.parse_args()

with tempfile.TemporaryDirectory() as tmp:
    tmp = pathlib.Path(tmp)
    if a.theme:  # chosen as the user would: a folder in themes/ and its name in theme.txt
        src = pathlib.Path(a.theme).resolve()
        shutil.copytree(src, tmp / "spidola" / "themes" / src.name)
        (tmp / "spidola" / "theme.txt").write_text(src.name + "\n")
    with wave.open(str(tmp / "tone.wav"), "wb") as w:  # 2 s of A2 with its third harmonic, for the spectrum and the tuner
        w.setparams((1, 2, 48000, 0, "NONE", ""))
        w.writeframes(b"".join(struct.pack("<h", int(9000 * (math.sin(math.tau * 110 * i / 48000) + 0.4 * math.sin(math.tau * 330 * i / 48000))))
                               for i in range(96000)))
    env = dict(os.environ, XDG_CONFIG_HOME=str(tmp), SDL_VIDEODRIVER="offscreen", SDL_RENDER_DRIVER="software")
    subprocess.run([str(a.lab), "--screenshot", str(tmp / "s.bmp"), "--file", str(tmp / "tone.wav"), "--size", a.size, *CHAIN], env=env, check=True, timeout=60)
    shot = Image.open(tmp / "s.bmp").convert("RGB")
shot.save(a.out)
if a.compare:
    diff = ImageChops.difference(shot, Image.open(a.compare).convert("RGB"))
    diff.paste((0, 0, 0), CPU_BOX)
    print("same" if diff.getbbox() is None else f"different in {diff.getbbox()}")
    sys.exit(diff.getbbox() is not None)

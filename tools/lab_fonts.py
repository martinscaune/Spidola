# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the test bench's fonts in firmware/sim/lab/fonts/ from a pinned Google Fonts commit.

Climate Crisis at YEAR 2015 (the lettering of the concept art) and Roboto Regular, both cut to Latin so
they stay small. ImGui cannot set a variable font's axes, so this script fixes them. Both fonts are
SIL OFL 1.1; their licence texts are copied beside them.
Run: .venv/bin/python tools/lab_fonts.py  (downloads about 4 MB)
"""
import io
import pathlib
import urllib.request

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SOURCE = "https://raw.githubusercontent.com/google/fonts/659809eda7ec80537c26fcc286990c183a71dab0/ofl/"  # pinned commit
OUT = pathlib.Path(__file__).resolve().parent.parent / "firmware" / "sim" / "lab" / "fonts"
UNICODES = [*range(0x20, 0x7F), *range(0xA0, 0x250), *range(0x2010, 0x2027), 0x2030, 0x2122,
            *range(0x2190, 0x2194), 0x2212]  # Latin with Ī, punctuation, arrows, minus
FONTS = [  # output file, upstream folder, variable font, axis values
    ("ClimateCrisis-2015.ttf", "climatecrisis", "ClimateCrisis%5BYEAR%5D.ttf", {"YEAR": 2015}),
    ("Roboto-Regular.ttf", "roboto", "Roboto%5Bwdth,wght%5D.ttf", {"wght": 400, "wdth": 100}),
]


def fetch(url):
    """The bytes at a URL."""
    with urllib.request.urlopen(url) as r:
        return r.read()


def latin_font(out, folder, file, axes):
    """Downloads a font, fixes its axes, cuts it to Latin and saves it as `out`, with its licence beside it."""
    font = TTFont(io.BytesIO(fetch(SOURCE + folder + "/" + file)), recalcTimestamp=False)  # the same bytes every run
    if axes:
        font = instancer.instantiateVariableFont(font, axes)
    cut = subset.Subsetter(subset.Options())
    cut.populate(unicodes=UNICODES)
    cut.subset(font)
    font.save(out)
    (out.parent / (out.stem.split("-")[0] + "-OFL.txt")).write_bytes(fetch(SOURCE + folder + "/OFL.txt"))
    print(f"{out.name}: {out.stat().st_size // 1024} KB")


def main():
    """Makes every font of the built-in look."""
    OUT.mkdir(parents=True, exist_ok=True)
    for name, folder, file, axes in FONTS:
        latin_font(OUT / name, folder, file, axes)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Renders the Old Man Weather wordmark as an LVGL image for the boot screen.

Why this is artwork and not a text label. The boot screen used to draw
"OLD MAN WEATHER" with assets::atk_b50, but that font is subset to digits, a hyphen, a
period and a space -- it is the pressure readout's font, and the pressure readout has no
letters in it. So every letter of the wordmark came out as a missing-glyph box on the
real panel (found on hardware 2026-12-05; the host renderer never caught it because
test/host/build.sh renders the main and setup screens and not the boot screen).

Widening atk_b50 to carry A-Z would put 26 glyphs of a 50 px face on the card to draw
one fixed string once per boot. A wordmark is a logo, so it is rendered here instead,
the same way the mark itself is (gen_logo.py). That also stops the boot screen depending
on the glyph coverage of a numeric font, which is what broke in the first place.

Geometry matches what the label was asking for: 50 px bold, 9 px tracking, light on the
bar's own colour, so it drops onto the 800x103 bar invisibly. No alpha channel is needed
or wanted -- see lvimg.py.

Usage:  python3 gen_wordmark.py [path/to/AtkinsonHyperlegible-Bold.ttf]
Needs:  pip install pillow, and the TTF from
        https://github.com/google/fonts/tree/main/ofl/atkinsonhyperlegible (SIL OFL 1.1)
        Only the rendered image is committed, never the font.
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from lvimg import write_img

HERE = Path(__file__).resolve().parent
TTF = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE / "fonts/AtkinsonHyperlegible-Bold.ttf"
OUT = HERE / "../firmware/assets/ic_wordmark_612.img"

BAR = (0x1C, 0x1B, 0x19)   # col::TEXT -- the bar the wordmark sits on
INK = (0xF6, 0xF3, 0xEC)   # col::BG
TEXT = "OLD MAN WEATHER"
SIZE = 50                  # what the label used
TRACK = 9                  # lv_obj_set_style_text_letter_space
W, H = 612, 56             # a little wider than the 603 px the string advances
SS = 4                     # supersample, as gen_logo.py does


def draw(size, track, canvas):
    """Draws TEXT glyph by glyph so tracking is applied, onto a fresh canvas."""
    font = ImageFont.truetype(str(TTF), size)
    img = Image.new("RGB", canvas, BAR)
    d = ImageDraw.Draw(img)
    x = 0.0
    for ch in TEXT:
        d.text((x, 0), ch, font=font, fill=INK)
        x += font.getlength(ch) + track
    return img


def main():
    if not TTF.exists():
        sys.exit(f"no font at {TTF}\nSee the module docstring for where to get it.")
    # Render oversized, then crop to the ink and centre it, so the result does not
    # depend on the font's ascent/descent padding.
    big = draw(SIZE * SS, TRACK * SS, (W * SS + SIZE * SS, H * SS + SIZE * SS))
    bbox = big.convert("L").point(lambda v: 255 if v > 40 else 0).getbbox()
    if bbox is None:
        sys.exit("nothing was rendered -- is the TTF valid?")
    ink = big.crop(bbox)
    sheet = Image.new("RGB", (W * SS, H * SS), BAR)
    sheet.paste(ink, ((W * SS - ink.width) // 2, (H * SS - ink.height) // 2))
    out = sheet.resize((W, H), Image.LANCZOS)
    n = write_img(OUT, out)
    print(f"  ic_wordmark_612  {W}x{H}  {n} bytes  (ink {ink.width // SS}x{ink.height // SS} px)")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Draws the letters of the setup window: SetupFont.py Michroma-Regular.ttf writes SetupFont.png (16 levels of
grey, 16 cells of 64x42 in a row, from the space on) and ../Src/SetupFontWidths.inc. Needs Pillow."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

CELL_X, CELL_Y, COLUMNS, SIZE = 64, 42, 16, 28
here = Path(__file__).resolve().parent
font = ImageFont.truetype(sys.argv[1], SIZE)
letters = [chr(code) for code in range(32, 127)]
picture = Image.new("L", (CELL_X * COLUMNS, CELL_Y * -(-len(letters) // COLUMNS)), 0)
draw = ImageDraw.Draw(picture)
for index, letter in enumerate(letters):
    draw.text((index % COLUMNS * CELL_X + 4, index // COLUMNS * CELL_Y), letter, font=font, fill=255)
shades = Image.new("P", picture.size)
shades.putdata([round(value / 17) for value in picture.getdata()])
shades.putpalette([level * 17 for level in range(16) for _ in range(3)])
shades.save(here / "SetupFont.png", optimize=True, bits=4)
(here / "../Src/SetupFontWidths.inc").write_text(", ".join(str(round(font.getlength(letter))) for letter in letters) + "\n")

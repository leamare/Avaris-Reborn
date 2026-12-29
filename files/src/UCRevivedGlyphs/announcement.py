#!/usr/bin/env python3
"""Draws the pictures behind reward announcements such as KILLING SPREE in Textures/HUD:
AnnounceGlow.png, a light that comes from the right, and AnnounceWisps.png, the smoke that moves in it.

Both are gray, RevivedAnnouncement gives them the color of the event. Needs NumPy and Pillow; only for
changing the look, prepare.py takes the finished files."""
from pathlib import Path

import numpy as np
from PIL import Image

random = np.random.default_rng(2)


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def clouds(height, width, cells):
    """Noise from 0 to 1 that repeats without a seam. cells: columns and rows of the coarsest layer."""
    total = np.zeros((height, width))
    for octave in range(4):
        columns, rows = cells[0] << octave, cells[1] << octave
        grid = random.random((rows, columns))
        x, y = np.arange(width) * columns / width, np.arange(height) * rows / height
        left, top = x.astype(int), y.astype(int)
        fx, fy = smooth(x - left), smooth(y - top)[:, None]
        pick = lambda row, column: grid[np.ix_((top + row) % rows, (left + column) % columns)]
        upper = pick(0, 0) * (1 - fx) + pick(0, 1) * fx
        lower = pick(1, 0) * (1 - fx) + pick(1, 1) * fx
        total += (upper * (1 - fy) + lower * fy) / 2**octave
    return (total - total.min()) / (total.max() - total.min())


def save(name, strength):
    # Noise in place of steps: the picture is shown much larger than its 256 shades.
    gray = np.clip(np.floor(strength * 255 + random.random(strength.shape)), 0, 255).astype(np.uint8)
    # Nothing at the edges, or they would show as lines.
    if name == "AnnounceGlow":
        gray[0], gray[:, 0] = 0, 0
    Image.fromarray(np.dstack([gray, gray, gray, np.full_like(gray, 255)]), "RGBA").save(
        Path(__file__).resolve().parent / f"Textures/HUD/{name}.png", optimize=True
    )


width, height = 256, 64
u = (np.arange(width) + 0.5) / width
v = ((np.arange(height) + 0.5) / height)[:, None]
# Strongest at the right end and a little below the middle, where the text stands.
glow = smooth(u / 0.9) ** 1.3 * np.exp(-(((v - 0.62) / 0.27) ** 2)) * smooth(v / 0.25) * smooth((1.02 - v) / 0.2)
save("AnnounceGlow", glow)
save("AnnounceWisps", clouds(64, 256, (4, 2)) ** 1.6)

#!/usr/bin/env python3
"""Draws the mask of reward announcements such as KILLING SPREE: Textures/HUD/AnnounceMask.png.

RevivedAnnouncement shows the glow and the moving wisps of the original with it. The colors dim the wisps
with the curve of HUD_Overlay_ZapMask, but without the steps of its compression; alpha dims the glow, so that
the banner ends softly at the left. Needs NumPy and Pillow; only for changing the look, prepare.py takes the
finished file."""
from pathlib import Path

import numpy as np
from PIL import Image

# As wide as HUD_Overlay_Ann_Wispy: the HUD places the banner by the widest picture.
width, height = 256, 16
u = (np.arange(width) + 0.5) / width
random = np.random.default_rng(2)


def shades(strength):
    # Noise in place of steps, the picture is shown wider than its 256 shades.
    gray = np.clip(np.floor(strength * 255 + random.random((height, width))), 0, 255).astype(np.uint8)
    gray[:, 0] = 0
    return gray


# Read from the original without the drop in its last columns, and rounded at the corners.
position = np.linspace(-0.1, 1.1, 1024)
curve = np.interp(
    position,
    (0.05, 0.10, 0.19, 0.26, 0.375, 0.5, 0.72, 0.88, 0.97),
    (0, 0.045, 0.165, 0.275, 0.475, 0.665, 0.905, 0.97, 1),
)
bell = np.exp(-np.linspace(-2.5, 2.5, 121) ** 2 / 2)
mask = shades(np.interp(u, position, np.convolve(np.pad(curve, 60, "edge"), bell / bell.sum(), "valid")))

rise = np.clip(u / 0.07, 0, 1)
fade = shades(rise * rise * (3 - 2 * rise))
Image.fromarray(np.dstack([mask, mask, mask, fade]), "RGBA").save(
    Path(__file__).resolve().parent / "Textures/HUD/AnnounceMask.png", optimize=True
)

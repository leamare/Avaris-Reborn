#!/usr/bin/env python3
"""Draws the two dimming pictures of reward announcements such as KILLING SPREE: Textures/HUD/Announce*.png.

RevivedAnnouncement shows the glow and the moving wisps of the original with them. Mask has the curve of
HUD_Overlay_ZapMask without the steps of its compression, Fade ends the banner softly at the left. Needs
NumPy and Pillow; only for changing the look, prepare.py takes the finished files."""
from pathlib import Path

import numpy as np
from PIL import Image

output = Path(__file__).resolve().parent / "Textures/HUD"
# HUD_Overlay_Ann_Wispy is as wide; the HUD places the banner by the widest picture.
width, height = 256, 16
u = (np.arange(width) + 0.5) / width


def save(name, strength):
    # Noise in place of steps where the picture is wider than its 256 shades.
    noise = np.random.default_rng(2).random((height, width))
    gray = np.clip(np.floor(strength * 255 + noise), 0, 255).astype(np.uint8)
    gray[:, 0] = 0
    rgba = np.dstack([gray, gray, gray, np.full_like(gray, 255)])
    Image.fromarray(rgba, "RGBA").save(output / name, optimize=True)


# The curve of the original, rounded at its corners.
curve = np.interp(np.linspace(-0.1, 1.1, 1024), (0.05, 0.27, 0.52, 0.76, 0.97), (0, 0.28, 0.61, 0.89, 1))
bell = np.exp(-np.linspace(-2.5, 2.5, 121) ** 2 / 2)
curve = np.convolve(np.pad(curve, 60, "edge"), bell / bell.sum(), "valid")
save("AnnounceMask.png", np.interp(u, np.linspace(-0.1, 1.1, 1024), curve))

rise = np.clip(u / 0.07, 0, 1)
save("AnnounceFade.png", rise * rise * (3 - 2 * rise))

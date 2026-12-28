#!/usr/bin/env python3
"""Draws the pictures behind reward announcements such as KILLING SPREE: Textures/HUD/Announce*.png.

RevivedAnnouncement adds rays that move, dimmed by the mask, to a still glow. The pictures of the original
do the same, but their sum is above white almost everywhere, which hides the movement, and their compression
shows as squares. Needs NumPy and Pillow; only for changing the look, prepare.py takes the finished files."""
from pathlib import Path

import numpy as np
from PIL import Image

random = np.random.default_rng(2)
output = Path(__file__).resolve().parent / "Textures/HUD"


def smooth(low, high, value):
    value = np.clip((value - low) / (high - low), 0, 1)
    return value * value * (3 - 2 * value)


def noise(width, height, columns, rows):
    """Smooth noise from 0 to 1 that repeats horizontally."""
    points = random.random((rows + 2, columns))
    x, y = np.arange(width) * columns / width, np.arange(height) * rows / height
    left, top = x.astype(int), y.astype(int)
    fx, fy = smooth(0, 1, x - left), smooth(0, 1, y - top)[:, None]
    right = (left + 1) % columns
    upper = points[top][:, left] * (1 - fx) + points[top][:, right] * fx
    lower = points[top + 1][:, left] * (1 - fx) + points[top + 1][:, right] * fx
    return upper * (1 - fy) + lower * fy


def save(name, color):
    height, width = color.shape[:2]
    dither = random.random((height, width, 1)) + random.random((height, width, 1)) - 0.5
    rgba = np.full((height, width, 4), 255, np.uint8)
    rgba[..., :3] = np.where(color > 0.5, np.clip(color + dither, 0, 255), 0).astype(np.uint8)
    Image.fromarray(rgba, "RGBA").save(output / name, optimize=True)


def grid(width, height):
    return np.meshgrid((np.arange(width) + 0.5) / width, (np.arange(height) + 0.5) / height)


output.mkdir(parents=True, exist_ok=True)

# The bar begins at 0.55 of the height, the text is just below.
u, v = grid(512, 256)
wisps = noise(512, 256, 6, 5) * 0.5 + noise(512, 256, 14, 12) * 0.3 + noise(512, 256, 30, 24) * 0.2
strength = smooth(0.36, 0.74, v + (wisps - 0.5) * 0.30 + 0.05 * u) * smooth(0.0, 0.13, u + (wisps - 0.5) * 0.08) * smooth(0.0, 0.07, u)
levels = (0.0, 0.25, 0.55, 1.0)
save("AnnounceGlow.png", np.stack([np.interp(strength, levels, channel) for channel in
    ((0, 0, 2, 34), (0, 30, 100, 156), (0, 62, 150, 176))], -1))

# Nothing at the left end and at the top.
u, v = grid(256, 64)
mask = smooth(0.04, 0.55, u) * smooth(0.40, 0.72, v)
save("AnnounceMask.png", np.repeat(mask[..., None] * 255, 3, -1))

# Leaning streaks, a whole number of times in the width.
u, v = grid(512, 128)
rows, columns = np.indices((128, 512))
long = noise(512, 128, 9, 1)
fine = noise(512, 128, 22, 1)
lean = (columns + rows * 1.5).astype(int) % 512
streaks = smooth(0.1, 1.0, long[rows, lean] * 0.65 + fine[rows, lean] * 0.35)
save("AnnounceRays.png", streaks[..., None] * np.array([84, 99, 79]))

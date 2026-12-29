#!/usr/bin/env python3
"""Makes Avaris.ico from src/Help/Avaris.png, the icon of the window. The large sizes are PNG, Windows wants
bitmaps for the small ones. Needs Pillow."""
import io
import struct
from pathlib import Path
from PIL import Image

here = Path(__file__).resolve().parent
picture = Image.open(here.parent / "Help/Avaris.png").convert("RGBA")
ball = picture.crop((28, 28, 228, 228))  # Without the wings at the sides, they leave little for the letter.
entries, parts = [], []
for size in (256, 128, 64, 48, 32, 24, 16):
    image = (ball if size <= 24 else picture).resize((size, size), Image.Resampling.LANCZOS)
    if size >= 128:
        file = io.BytesIO()
        image.save(file, "PNG", optimize=True)
        data = file.getvalue()
    else:
        mask = bytes((size + 31) // 32 * 4 * size)  # Unused, the alpha channel counts.
        data = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, size * size * 4 + len(mask), 0, 0, 0, 0) \
            + image.transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA") + mask
    entries.append((size, len(data)))
    parts.append(data)
offset = 6 + 16 * len(entries)
header = struct.pack("<HHH", 0, 1, len(entries))
for size, length in entries:
    header += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, length, offset)
    offset += length
(here / "Avaris.ico").write_bytes(header + b"".join(parts))

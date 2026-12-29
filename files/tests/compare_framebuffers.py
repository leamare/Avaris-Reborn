#!/usr/bin/env python3
import argparse
from pathlib import Path
import struct
import sys
import unittest


def read_bmp(filename):
    data = Path(filename).read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        raise ValueError(f"{filename}: not a BMP file")
    offset = struct.unpack_from("<I", data, 10)[0]
    dib_size = struct.unpack_from("<I", data, 14)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    planes, bits = struct.unpack_from("<HH", data, 26)
    compression = struct.unpack_from("<I", data, 30)[0]
    if dib_size < 40 or width <= 0 or height == 0 or planes != 1 or bits not in (24, 32) or compression not in (0, 3):
        raise ValueError(f"{filename}: expected an uncompressed or BGRA-bitfield 24-bit/32-bit BMP")
    if compression == 3:
        if bits != 32 or offset < 66:
            raise ValueError(f"{filename}: unsupported bitfield layout")
        masks = struct.unpack_from("<IIII", data, 54)
        if masks[:3] != (0x00ff0000, 0x0000ff00, 0x000000ff) or masks[3] not in (0, 0xff000000):
            raise ValueError(f"{filename}: non-BGRA bitfield masks are unsupported")
    channels = bits // 8
    stride = (width * channels + 3) & ~3
    required = offset + stride * abs(height)
    if offset < 14 + dib_size or required > len(data):
        raise ValueError(f"{filename}: truncated pixel data")
    rows = []
    for y in range(abs(height)):
        source_y = abs(height) - 1 - y if height > 0 else y
        start = offset + source_y * stride
        rows.append(data[start:start + width * channels])
    return width, abs(height), channels, b"".join(rows)


def compare_images(reference, candidate, tolerance=0):
    rw, rh, rc, rp = reference
    cw, ch, cc, cp = candidate
    differences = []
    if (rw, rh) != (cw, ch):
        return ["dimensions differ: %ix%i != %ix%i" % (rw, rh, cw, ch)], None
    count = rw * rh
    sums = [0, 0, 0, 0]
    maxima = [0, 0, 0, 0]
    changed = 0
    for index in range(count):
        left = rp[index * rc:(index + 1) * rc]
        right = cp[index * cc:(index + 1) * cc]
        pixel_changed = False
        for channel in range(3):
            error = abs(left[channel] - right[channel])
            sums[channel] += error
            maxima[channel] = max(maxima[channel], error)
            pixel_changed |= error > tolerance
        if rc == cc == 4:
            error = abs(left[3] - right[3])
            sums[3] += error
            maxima[3] = max(maxima[3], error)
            pixel_changed |= error > tolerance
        changed += pixel_changed
    if changed:
        differences.append(f"{changed}/{count} pixels exceed per-channel tolerance {tolerance}")
    statistics = {
        "mean": [value / count for value in sums],
        "maximum": maxima,
        "changed": changed,
        "pixels": count,
    }
    return differences, statistics


def compare_files(reference, candidate, tolerance=0):
    return compare_images(read_bmp(reference), read_bmp(candidate), tolerance)


def make_bmp(width, height, channels, pixels, top_down=False):
    stride = (width * channels + 3) & ~3
    rows = []
    for y in range(height):
        source_y = y if top_down else height - 1 - y
        row = pixels[source_y * width * channels:(source_y + 1) * width * channels]
        rows.append(row + bytes(stride - len(row)))
    body = b"".join(rows)
    signed_height = -height if top_down else height
    header = bytearray(54)
    header[:2] = b"BM"
    struct.pack_into("<I", header, 2, 54 + len(body))
    struct.pack_into("<I", header, 10, 54)
    struct.pack_into("<I", header, 14, 40)
    struct.pack_into("<ii", header, 18, width, signed_height)
    struct.pack_into("<HH", header, 26, 1, channels * 8)
    struct.pack_into("<I", header, 34, len(body))
    return bytes(header) + body


class FramebufferCompareTests(unittest.TestCase):
    def test_identical_and_channel_error(self):
        image = (2, 1, 3, bytes([1, 2, 3, 4, 5, 6]))
        self.assertEqual(compare_images(image, image), ([], {"mean": [0, 0, 0, 0], "maximum": [0, 0, 0, 0], "changed": 0, "pixels": 2}))
        changed = (2, 1, 3, bytes([1, 2, 3, 4, 5, 8]))
        differences, statistics = compare_images(image, changed)
        self.assertEqual(len(differences), 1)
        self.assertEqual(statistics["changed"], 1)
        self.assertEqual(statistics["mean"], [0, 0, 1, 0])

    def test_alpha_and_tolerance(self):
        left = (1, 1, 4, bytes([1, 2, 3, 4]))
        right = (1, 1, 4, bytes([1, 2, 3, 5]))
        self.assertEqual(compare_images(left, right, tolerance=1)[0], [])
        self.assertEqual(len(compare_images(left, right)[0]), 1)

    def test_rgb_ignores_alpha_storage(self):
        left = (1, 1, 3, bytes([1, 2, 3]))
        right = (1, 1, 4, bytes([1, 2, 3, 255]))
        self.assertEqual(compare_images(left, right)[0], [])

    def test_bmp_orientation_and_padding(self):
        pixels = bytes([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12])
        import tempfile
        with tempfile.TemporaryDirectory() as directory:
            for top_down in (False, True):
                filename = Path(directory) / f"{top_down}.bmp"
                filename.write_bytes(make_bmp(2, 2, 3, pixels, top_down))
                self.assertEqual(read_bmp(filename), (2, 2, 3, pixels))

    def test_sdl_bitfields_bmp(self):
        import tempfile
        pixels = bytes([1, 2, 3, 255])
        base = make_bmp(1, 1, 4, pixels)
        encoded = bytearray(142)
        encoded[:54] = base[:54]
        struct.pack_into("<I", encoded, 2, len(encoded))
        struct.pack_into("<I", encoded, 10, 138)
        struct.pack_into("<I", encoded, 14, 124)
        struct.pack_into("<I", encoded, 30, 3)
        struct.pack_into("<IIII", encoded, 54, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000)
        encoded[138:] = pixels
        with tempfile.TemporaryDirectory() as directory:
            filename = Path(directory) / "bitfields.bmp"
            filename.write_bytes(encoded)
            self.assertEqual(read_bmp(filename), (1, 1, 4, pixels))

    def test_truncated_input_fails(self):
        import tempfile
        with tempfile.TemporaryDirectory() as directory:
            filename = Path(directory) / "bad.bmp"
            filename.write_bytes(make_bmp(2, 2, 3, bytes(12))[:-1])
            with self.assertRaises(ValueError):
                read_bmp(filename)


def main():
    parser = argparse.ArgumentParser(description="Compare the uncompressed BMP readbacks of two renderers")
    parser.add_argument("reference", nargs="?")
    parser.add_argument("candidate", nargs="?")
    parser.add_argument("--tolerance", type=int, default=0)
    parser.add_argument("--self-test", action="store_true")
    arguments = parser.parse_args()
    if arguments.self_test:
        result = unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(FramebufferCompareTests))
        return 0 if result.wasSuccessful() else 1
    if not arguments.reference or not arguments.candidate:
        parser.error("reference and candidate BMP files are required")
    try:
        differences, statistics = compare_files(arguments.reference, arguments.candidate, arguments.tolerance)
    except (OSError, ValueError) as error:
        print(f"framebuffer comparison error: {error}", file=sys.stderr)
        return 2
    if statistics:
        print("mean absolute channel error BGR(A): " + ", ".join(f"{value:.6f}" for value in statistics["mean"]))
        print("maximum channel error BGR(A): " + ", ".join(str(value) for value in statistics["maximum"]))
    for difference in differences:
        print(difference)
    if differences:
        print("FAIL: framebuffer difference detected")
        return 1
    print("PASS: framebuffer pixels match within the requested tolerance")
    return 0


if __name__ == "__main__":
    sys.exit(main())

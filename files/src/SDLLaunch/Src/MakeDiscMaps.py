#!/usr/bin/env python3
"""Makes DiscMaps.inc and DiscList.inc: MakeDiscMaps.py CONTENT

A map on the disc is a linear file: the parts of the package in the order in which the Xbox reads them, without
the objects only the editor needs. The order can't be told from the file. CONTENT has the linear files next to
the packages they were made from (XboxMaps/*.LIN and *.unr, System/Script.lin and XboxMaps/Entry.unr). The
result only says which part of the linear file belongs where.
"""
import struct
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

NOT_FOR_CLIENT = 0x100000  # RF_NotForClient, such objects are not in the linear file.


def exports(package):
    header = struct.unpack_from("<IHHIIIIIII", package, 0)
    count, offset = header[6], header[7]
    # Class, super, package, name, flags, size, offset.
    return [struct.unpack_from("<hiiiIii", package, offset + 26 * index) for index in range(count)]


def match(a, i, b, j):
    count = 0
    while i + count < len(a) and j + count < len(b) and a[i + count:i + count + 4096] == b[j + count:j + count + 4096]:
        count += min(4096, len(a) - i - count, len(b) - j - count)
    while i + count < len(a) and j + count < len(b) and a[i + count] == b[j + count]:
        count += 1
    return count


def number(value):
    output = bytearray()
    while value > 127:
        output.append(value & 127 | 128)
        value >>= 7
    output.append(value)
    return bytes(output)


def make(job):
    name, package_path, linear_path = job
    package, linear = package_path.read_bytes(), linear_path.read_bytes()
    skipped = sorted((e[6], e[6] + e[5]) for e in exports(package) if e[5] and e[4] & NOT_FOR_CLIENT)
    target = bytearray(package)
    parts, position = [], 0
    for start, end in skipped:
        target[start:end] = bytes(end - start)
        if start > position:
            parts.append((position, start, True))
        parts.append((start, end, False))
        position = end
    parts.append((position, len(package), True))

    steps, last = [], 0  # [kind, position or bytes, size]
    for start, end, wanted in parts:
        if not wanted:
            if steps and steps[-1][0] == 0:
                steps[-1][2] += end - start
            else:
                steps.append([0, None, end - start])
            continue
        position = start
        while position < end:
            # Goes on behind the last copy, or a few bytes later. Searches if that gives little.
            best = source = 0
            guesses = [last] if steps and steps[-1][0] != 1 else [last, last + (len(steps[-1][1]) if steps else 0)]
            for guess in guesses:
                size = min(match(package, position, linear, guess), end - position)
                if size > best:
                    best, source = size, guess
            key = package[position:min(position + 12, end)]
            if best < 64 and best < end - position and len(key) >= 6:
                at, tries = linear.find(key, last), 0
                if at < 0:
                    at = linear.find(key)
                while at >= 0 and tries < 200:
                    size = min(match(package, position, linear, at), end - position)
                    if size > best:
                        best, source = size, at
                    at = linear.find(key, at + 1)
                    tries += 1
            if best >= 6:
                if steps and steps[-1][0] == 2 and steps[-1][1] + steps[-1][2] == source:
                    steps[-1][2] += best
                else:
                    steps.append([2, source, best])
                position += best
                last = source + best
            else:
                if not steps or steps[-1][0] != 1:
                    steps.append([1, bytearray(), 0])
                steps[-1][1].append(package[position])
                position += 1

    recipe, check, last = bytearray(), bytearray(), 0
    for kind, value, size in steps:
        if kind == 0:
            recipe += number(size << 2)
            check += bytes(size)
        elif kind == 1:
            recipe += number(len(value) << 2 | 1) + value
            check += value
        else:
            distance = value - last
            recipe += number(size << 2 | 2) + number(distance * 2 if distance >= 0 else -distance * 2 - 1)
            check += linear[value:value + size]
            last = value + size
    assert check == target, name
    return name, len(linear), zlib.crc32(linear), len(target), zlib.crc32(target), bytes(recipe)


def main():
    content, here = Path(sys.argv[1]), Path(__file__).parent
    jobs = [(path.stem, path.with_suffix(".unr"), path) for path in sorted((content / "XboxMaps").glob("*.LIN"))]
    jobs.append(("Entry", content / "XboxMaps/Entry.unr", content / "System/Script.lin"))
    with ProcessPoolExecutor() as pool:
        maps = list(pool.map(make, jobs))
    recipes = b"".join(entry[5] for entry in maps)
    with open(here / "DiscMaps.inc", "w") as output:
        output.write("// Made by MakeDiscMaps.py.\nstatic const FDiscMap DiscMaps[] =\n{\n")
        position = 0
        for name, *numbers, recipe in maps:
            output.write(f'\t{{ "{name}", {numbers[0]}, {numbers[1]:#010x}, {numbers[2]}, {numbers[3]:#010x}, {position}, {len(recipe)} }},\n')
            position += len(recipe)
        output.write("};\n\nstatic const Uint8 MapRecipes[] =\n{\n")
        for start in range(0, len(recipes), 40):
            output.write(",".join(map(str, recipes[start:start + 40])) + ",\n")
        output.write("};\n")
    with open(here / "DiscList.inc", "w") as output:
        output.write("// Made by MakeDiscMaps.py. What the packages of the disc need besides AssetList.inc.\n")
        for path in sorted((content / "XboxTextures").glob("*.xpr"), key=lambda path: path.name.lower()):
            output.write(f'"XboxTextures/{path.name}",\n')
    print(len(maps), "maps", len(recipes), "bytes")


if __name__ == "__main__":
    main()

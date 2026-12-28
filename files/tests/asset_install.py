#!/usr/bin/env python3
"""Installs small stand-ins for the content of the game from folders, archives and disc images:
asset_install.py PROBE DIRECTORY. The real image is installed too if AVARIS_DISC_IMAGE names it (2.2 GB)."""
import os
import re
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path

probe, work = sys.argv[1], Path(sys.argv[2])
shutil.rmtree(work, ignore_errors=True)
work.mkdir(parents=True)
names = subprocess.run([probe], capture_output=True, text=True, check=True).stdout.split("\n")[:-1]
assert len(names) > 900 and "System/Engine.u" in names and "Maps/Entry.unr" in names


def content(name):
    # Some compress well, some do not, one is larger than every buffer, one is empty.
    if name == "Maps/Menu.unr":
        return b"".join(bytes([index * index % 251, index % 256]) for index in range(700_000))
    return b"" if name == "System/Pickups.ini" else (name * (len(name) % 7 + 1)).encode()


def run(root, source, *extra):
    line = subprocess.run([probe, root, source, *extra], capture_output=True, text=True, check=True, timeout=60).stdout
    result = re.fullmatch(r"result=(\d) installed=(\d) complete=(\d) interrupted=(\d) done=(\d+) total=(\d+) error=(.*)\n", line)
    assert result, line
    good, installed, whole, *rest = [int(value) for value in result.groups()[:6]]
    assert whole <= installed and whole == (good and not result[7]), line
    return [good, installed, *rest, result[7]]


def complete(root, expected=names, changed=()):
    files = {str(path.relative_to(root)) for path in root.rglob("*") if path.is_file()}
    assert files == set(expected), files ^ set(expected)
    for name in set(expected) - set(changed):
        assert (root / name).read_bytes() == content(name), name


def refused(root, source, message):
    result = run(root, source)
    assert result[0] == 0 and result[1] == 0 and message in result[5], result
    assert not list(root.rglob("*")), "files after an error"


def new(name):
    path = work / name
    path.mkdir()
    return path


def archive(name, files=names, prefix="", method=zipfile.ZIP_DEFLATED, **options):
    path = work / name
    with zipfile.ZipFile(path, "w", method, **options) as output:
        for file in files:
            output.writestr(prefix + file, content(file))
    return path


source = new("source")
for name in names:
    (source / name).parent.mkdir(parents=True, exist_ok=True)
    (source / name).write_bytes(content(name))
(source / "Maps/Unknown.unr").write_text("not on the disc")

# A folder: itself, the one around it, its System.
for index, place in enumerate((source, source / "System", new("around"))):
    if index == 2:
        shutil.copytree(source, place / "Game")
    root = new(f"folder{index}")
    result = run(root, place)
    assert result[:3] == [1, 1, 0], result
    complete(root)

# Archives.
for index, options in enumerate(({}, {"prefix": "Some game/deeper/"}, {"method": zipfile.ZIP_STORED})):
    root = new(f"zip{index}")
    result = run(root, archive(f"{index}.zip", **options))
    assert result[:3] == [1, 1, 0] and result[3] == result[4] > 0, result
    complete(root)
# Other case, backslashes, the large format and a comment.
path = work / "odd.zip"
with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as output:
    for name in names:
        with output.open(zipfile.ZipInfo(name.upper().replace("/", "\\")), "w", force_zip64=True) as file:
            file.write(content(name))
    output.comment = b"PK\5\6 comment" * 20
root = new("odd")
assert run(root, path)[:3] == [1, 1, 0]
complete(root)

# Paths that lead out of the directory are never used.
path = archive("evil.zip")
with zipfile.ZipFile(path, "a") as output:
    output.writestr("../evil.u", "x")
    output.writestr("/evil.u", "x")
    output.writestr("Maps/../../evil.u", "x")
root = new("evil")
assert run(root, path)[:3] == [1, 1, 0]
complete(root)
assert not list(work.glob("*.u"))

# Not everything is there. Languages other than English may be missing.
gone = ["Maps/DM-Fury.unr", "System/UCMenu.u"]
refused(new("missing"), archive("missing.zip", [name for name in names if name not in gone]), "1 file is missing: System/UCMenu.u")
refused(new("nofont"), archive("nofont.zip", [name for name in names if name != "Textures/T_Fonts2.utx"]), "1 file is missing: Textures/T_Fonts2.utx")
# Without a map the rest is still worth having.
root = new("part")
result = run(root, archive("part.zip", [name for name in names if name not in gone[:1]]))
assert result[:3] == [1, 1, 0] and result[5] == "1 file is missing: Maps/DM-Fury.unr", result
complete(root, [name for name in names if name != gone[0]])
# Another source adds it.
result = run(root, archive("whole.zip"))
assert result[:3] == [1, 1, 0] and not result[5], result
complete(root)
english = [name for name in names if "Localization/" not in name or "/int/" in name]
assert len(english) < len(names) and run(new("english"), archive("english.zip", english))[:3] == [1, 1, 0]
refused(new("empty"), new("nothing"), "no System/Engine.u in this folder")
refused(new("other"), archive("other.zip", ["Maps/Menu.unr"]), "no System/Engine.u in this archive")
refused(new("text"), source / "Maps/Unknown.unr", "not a zip archive")
refused(new("absent"), work / "absent.zip", "Cannot open")

# Damage: cut off, a changed byte, a password.
good = (work / "0.zip").read_bytes()
(work / "cut.zip").write_bytes(good[:len(good) // 2])
refused(new("cut"), work / "cut.zip", "damaged")
with zipfile.ZipFile(work / "0.zip") as input:
    first = input.getinfo(names[0])
changed = bytearray(good)
changed[first.header_offset + 30 + len(names[0]) + first.compress_size // 2] ^= 0x55
(work / "changed.zip").write_bytes(changed)
root = new("changed")
result = run(root, work / "changed.zip")
assert result[:3] == [0, 0, 1] and result[5] == f"The archive is damaged at {names[0]}", result
assert not (root / names[0]).exists() and not list(root.rglob("*.part"))
locked = bytearray(good)
central = locked.index(b"PK\1\2")
locked[central + 8] |= 1
(work / "locked.zip").write_bytes(locked)
refused(new("locked"), work / "locked.zip", "password")
refused(new("packed"), archive("packed.zip", method=zipfile.ZIP_BZIP2), "other than Deflate")

# Stops in the middle, then goes on. The configuration of the player stays.
root = new("again")
result = run(root, source, "1000000")
assert result[:3] == [0, 0, 1] and result[3] < result[4] and result[5] == "", result
kept = {path: path.stat().st_mtime_ns for path in root.rglob("*") if path.is_file() and path.suffix != ".tmp"}
assert kept and not list(root.rglob("*.part"))
(root / "System").mkdir(exist_ok=True)
(root / "System/HUD.ini").write_text("mine")
second = run(root, source)
assert second[:3] == [1, 1, 0] and second[4] < result[4], second
assert all(path.stat().st_mtime_ns == time for path, time in kept.items()), "copied again"
assert (root / "System/HUD.ini").read_text() == "mine"
(root / "System/HUD.ini").write_bytes(content("System/HUD.ini"))
complete(root)

# Nowhere to write.
root = new("readonly")
root.chmod(0o500)
result = run(root, source)
root.chmod(0o700)
assert result[0] == 0 and "Cannot write" in result[5], result


# Images of the disc. The linear maps cannot be made up, so these images have the maps of the PC.
def disc_image(name, files, start=0, change=None):
    tree = {}
    for path, data in files.items():
        *directories, last = path.split("/")
        place = tree
        for directory in directories:
            place = place.setdefault(directory, {})
        place[last] = data
    body, sectors = bytearray(), [33]

    def put(data):
        sector = sectors[0]
        sectors[0] += max(1, (len(data) + 2047) // 2048)
        body.extend(data.ljust((sectors[0] - sector) * 2048, b"\xff"))
        return sector

    def directory(entries):
        # A balanced binary tree by name, its root is first: a child at 0 means none. Entries do not cross sectors.
        # An empty one is a sector without entries.
        if not entries:
            return put(b"\xff" * 2048), 2048
        items = [(key, 0x10, *directory(value)) if isinstance(value, dict) else (key, 0x80, put(value), len(value))
                 for key, value in sorted(entries.items(), key=lambda item: item[0].upper())]
        table = bytearray()

        def link(first, last):
            if first >= last:
                return 0
            middle = (first + last) // 2
            key, flags, sector, size = items[middle]
            length = (14 + len(key) + 3) // 4 * 4
            if len(table) // 2048 != (len(table) + length - 1) // 2048:
                table.extend(b"\xff" * (-len(table) % 2048))
            at = len(table)
            table.extend((bytes(14) + key.encode()).ljust(length, b"\xff"))
            struct.pack_into("<HHIIBB", table, at, link(first, middle), link(middle + 1, last), sector, size, flags, len(key))
            return at // 4
        link(0, len(items))
        table = table.ljust((len(table) + 2047) // 2048 * 2048, b"\xff")
        return put(table), len(table)

    sector, size = directory(tree)
    data = bytearray(33 * 2048) + body
    data[0x10000:0x1001C] = b"MICROSOFT*XBOX*MEDIA" + struct.pack("<II", sector, size)
    if change:
        change(data, sector * 2048)
    path = work / name
    with open(path, "wb") as output:
        output.seek(start)
        output.write(data)
    return path


def pictures():
    # Rows from the top, alpha first and blue last.
    header, records = 2048, bytearray()
    pixels = [bytes((0, index % 256, index // 640 % 256, color)) for color in (1, 2) for index in range(640 * 480)]
    entries, texts = bytearray(), bytearray()
    for index, name in enumerate((b"UC2Legal", b"UC2Rating")):
        entries += struct.pack("<II", 100 + 16 * index, 200 + 20 * index)
        texts += name.ljust(16, b"\0")
        records += struct.pack("<IIIII", 0x40001, index * 640 * 480 * 4, 0, 0x4000 | 0x29, 639 | 479 << 12)
    data = bytearray(header)
    data[:16] = b"XPR1" + struct.pack("<III", header + 640 * 480 * 8, header, 2)
    data[16:16 + len(entries)] = entries
    data[112:112 + len(texts)] = texts
    data[212:212 + len(records)] = records
    return bytes(data) + b"".join(pixels)


textures = re.findall(r'^"(.*)",$', (Path(__file__).parent.parent / "src/SDLLaunch/Src/DiscList.inc").read_text(), re.M)
bitmaps = ["Startup/UC2Legal.bmp", "Startup/UC2ESRB.bmp"]
assert len(textures) == 599 and set(bitmaps) < set(names)
disc = {}
for name in names + textures:
    if name not in bitmaps:
        kind = name.split("/")[0]
        disc["Xbox" + name if kind in ("Animations", "StaticMeshes") or name.endswith(".utx") else name] = content(name)
disc["Startup/uc2startup.xpr"] = pictures()
disc["default.xbe"] = b"not needed"
assert "XboxAnimations/" in str(disc.keys())
disc["empty"] = {}
for index, start in enumerate((0, 0x18300000)):
    root = new(f"disc{index}")
    path = disc_image(f"{index}.xiso", disc, start)
    result = run(root, path)
    path.unlink()
    assert result[:3] == [1, 1, 0] and result[3] == result[4] > 0, result
    complete(root, names + textures, bitmaps)
    for color, name in enumerate(bitmaps, 1):
        data = (root / name).read_bytes()
        assert len(data) == 921656 and data[:2] == b"BM" and struct.unpack_from("<IIIII", data, 2) == (921656, 0, 54, 40, 640)
        # The last row is first.
        assert data[54:60] == bytes((color, 223, 128, color, 223, 129)) and data[54 + 479 * 1920:][:3] == bytes((color, 0, 0))

# Another edition, a damaged map, something missing, another game. What cannot be converted is copied as it is.
size, name = 2295891, "XboxMaps/DM-Apex.LIN"
without = {key: value for key, value in disc.items() if key != "Maps/DM-Apex.unr"}
for index, files in enumerate((without | {name: bytes(size - 1)}, without | {name: bytes(size)}, without)):
    root = new(f"edition{index}")
    result = run(root, disc_image("edition.iso", files))
    assert result[:3] == [1, 1, 0] and result[3] == result[4] > 0 and result[5] == "1 file is missing: Maps/DM-Apex.unr", result
    complete(root, [file for file in names + textures if file != "Maps/DM-Apex.unr"] + ([name] if index < 2 else []), bitmaps + [name])
    assert index == 2 or (root / name).read_bytes() == files[name]
# What is not in the lists comes along, but not the programs and the configuration of the Xbox.
more = {name: content(name) for name in ("XboxMaps/DM-New.LIN", "XboxTextures/New.xpr", "Textures/New.xpr", "System/New.int")}
root = new("more")
result = run(root, disc_image("more.iso", disc | more | {"XboxTextures/New.utx": b"new", "System/Default.ini": b"x", "media/a.bin": b"x"}))
assert result[:3] == [1, 1, 0] and not result[5], result
complete(root, names + textures + list(more) + ["Textures/New.utx"], bitmaps + ["Textures/New.utx"])
# Nothing leads out of the directory, and the names of the directories get the case of the game.
evil = {"System/../../evil.int": b"x", "Textures/../../evil.utx": b"x", "XboxTextures/../../evil.utx": b"x", "System/a:b.int": b"x"}
root = new("evildisc")
result = run(root, disc_image("evil.iso", disc | evil | {"sounds/New.uax": b"new"}))
assert result[:3] == [1, 1, 0] and not result[5], result
complete(root, names + textures + ["Sounds/New.uax"], bitmaps + ["Sounds/New.uax"])
assert not list(work.rglob("evil.int")) and not list(work.rglob("evil.utx"))
# Not so without the map of the menu.
menu = int(re.search(r'\{ "Menu", (\d+),', (Path(__file__).parent.parent / "src/SDLLaunch/Src/DiscMaps.inc").read_text())[1])
without = {key: value for key, value in disc.items() if key != "Maps/Menu.unr"}
result = run(new("badmenu"), disc_image("badmenu.iso", without | {"XboxMaps/Menu.LIN": bytes(menu)}))
assert result[:2] == [0, 0] and result[5] == "This is another edition of the disc, or it is damaged at XboxMaps/Menu.LIN", result
assert not list((work / "badmenu").rglob("Menu*")) and not list((work / "badmenu").rglob("*.part"))
refused(new("nomenu"), disc_image("nomenu.iso", without), "1 file is missing: Maps/Menu.unr")
refused(new("game"), disc_image("game.iso", {"default.xbe": b"x", "media/a.bin": b"y"}), "no System/Engine.u on this disc")
# Pictures of the first screens that are none, or larger than any.
for index, data in enumerate((b"XPR1" + bytes(100), b"x" * 17 * 1024 * 1024)):
    root = new(f"pictures{index}")
    result = run(root, disc_image("pictures.iso", disc | {"Startup/uc2startup.xpr": data}))
    assert result[:3] == [1, 1, 0] and result[5] == "2 files are missing: " + ", ".join(sorted(bitmaps, key=names.index)), result
    complete(root, [file for file in names + textures if file not in bitmaps] + ["Startup/uc2startup.xpr"], ["Startup/uc2startup.xpr"])
    assert (root / "Startup/uc2startup.xpr").read_bytes() == data

# A folder first, then an image with other content of the same size: nothing of the first stays.
root = new("switch")
assert run(root, source, "1000000")[:3] == [0, 0, 1]
name = next(name for name in names if (root / name).exists() and content(name) and name in disc)
other = bytes(len(content(name)))
assert run(root, disc_image("switch.iso", disc | {name: other}))[:3] == [1, 1, 0]
assert (root / name).read_bytes() == other

# The same as a folder: the linear maps make it a disc.
root = new("unpacked")
for name in ("System/Engine.u", "XboxMaps/Menu.lin"):
    (root / name).parent.mkdir()
    (root / name).write_text("x")
refused(new("folder"), root, "files are missing: Animations/K_Pickups.ukx, ")


# A directory that contains itself, an entry that is its own child, one behind the end of its directory, a cut image.
def loop(data, table):
    entry = data.index(b"\x05media", table) - 13
    struct.pack_into("<II", data, entry + 4, table // 2048, 2048)


small = {"default.xbe": b"x", "media/a.bin": b"y"}
for index, change in enumerate((
        loop,
        lambda data, table: struct.pack_into("<H", data, data.index(b"\x05media", table) - 13, (data.index(b"\x05media", table) - 13 - table) // 4 or 1),
        lambda data, table: struct.pack_into("<H", data, data.index(b"\x05media", table) - 13, 0x7000),
        lambda data, table: data.__delitem__(slice(table, None)))):
    refused(new(f"broken{index}"), disc_image(f"broken{index}.iso", small, change=change), "The disc image is damaged")

if os.environ.get("AVARIS_DISC_IMAGE"):
    root = new("real")
    result = run(root, os.environ["AVARIS_DISC_IMAGE"])
    assert result[:3] == [1, 1, 0], result
    files = {str(path.relative_to(root)) for path in root.rglob("*") if path.is_file()}
    assert files >= set(names + textures), set(names + textures) - files
    maps = re.findall(r'\{ "([^"]+)", \d+, \w+, (\d+), (\w+),', (Path(__file__).parent.parent / "src/SDLLaunch/Src/DiscMaps.inc").read_text())
    for name, size, check in maps:
        data = (root / f"Maps/{name}.unr").read_bytes()
        assert len(maps) == 58 and len(data) == int(size) and zlib.crc32(data) == int(check, 16), name
shutil.rmtree(work)
print("PASS")

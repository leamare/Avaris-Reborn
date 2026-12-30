#!/usr/bin/env python3
"""Fetches PocketSphinx (BSD License) with its model of English phonemes and prints their directory.

The game finds the shapes of a mouth with it. The files of model/ belong into System/Speech."""

import hashlib
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

COMMIT = "f20ff1b7a5db64c5e892a798479e20df86e79a35"
SHA256 = "8c3e216bf621d8eb156d9f68e1eeb857eefe64e7fcd37531dec29362c0dcf970"
URL = f"https://github.com/cmusphinx/pocketsphinx/archive/{COMMIT}.tar.gz"
MODEL = ("model", "en-us", "en-us")
PHONES = ("model", "en-us", "en-us-phone.lm.bin")
# The detector of voices has a licence of its own and is not needed.
WITHOUT = ("ps_vad.c", "ps_endpointer.c")


def target_of(path):
    if path == ("LICENSE",):
        return Path("model/LICENSE")
    if path[:1] == ("include",) and path[-1].endswith(".h"):
        return Path(*path)
    if path[:1] == ("src",) and path[-1].endswith((".c", ".h")) and path[1] not in ("common_audio", "rtc_base", *WITHOUT):
        return Path(*path)
    if path[:3] == MODEL and len(path) == 4:
        return Path("model", path[3])
    return Path("model", "phones.lm.bin") if path == PHONES else None


def ensure_pocketsphinx(dependencies):
    directory = Path(dependencies) / f"pocketsphinx-{COMMIT[:7]}"
    if directory.is_dir():
        return directory
    directory.parent.mkdir(parents=True, exist_ok=True)
    archive = directory.with_suffix(".tar.gz")
    if not archive.is_file():
        print("PocketSphinx: 34 MB are fetched, 10 MB of them are kept", file=sys.stderr)
        partial = archive.with_suffix(".part")
        subprocess.run(["curl", "-fsSL", "-o", str(partial), URL], check=True)
        partial.rename(archive)
    if hashlib.sha256(archive.read_bytes()).hexdigest() != SHA256:
        raise RuntimeError(f"{archive} is not the expected file")
    unpacked = directory.with_suffix(".new")
    shutil.rmtree(unpacked, ignore_errors=True)
    with tarfile.open(archive) as tar:
        for member in tar:
            path = Path(member.name).parts[1:]
            relative = target_of(path) if member.isfile() and ".." not in path else None
            if relative:
                (unpacked / relative).parent.mkdir(parents=True, exist_ok=True)
                (unpacked / relative).write_bytes(tar.extractfile(member).read())
    unpacked.rename(directory)
    archive.unlink()
    return directory


def pocketsphinx_sources(directory):
    return sorted((Path(directory) / "src").rglob("*.c"))


if __name__ == "__main__":
    print(ensure_pocketsphinx(sys.argv[1]))

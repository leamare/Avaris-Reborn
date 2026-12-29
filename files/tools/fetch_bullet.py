#!/usr/bin/env python3
"""Fetches the sources of Bullet (zlib License) for builds with rigid bodies and prints their directory."""

import hashlib
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

VERSION = "3.25"
SHA256 = "c45afb6399e3f68036ddb641c6bf6f552bf332d5ab6be62f7e6c54eda05ceb77"
URL = f"https://github.com/bulletphysics/bullet3/archive/refs/tags/{VERSION}.tar.gz"
PARTS = ("LinearMath", "BulletCollision", "BulletDynamics")


def ensure_bullet(dependencies):
    directory = Path(dependencies) / f"bullet-{VERSION}"
    if directory.is_dir():
        return directory
    directory.parent.mkdir(parents=True, exist_ok=True)
    archive = directory.parent / f"bullet-{VERSION}.tar.gz"
    if not archive.is_file():
        print(f"Bullet {VERSION}: 140 MB are fetched, 5 MB of them are kept", file=sys.stderr)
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
            wanted = path == ("LICENSE.txt",) or path[:1] == ("src",) and (len(path) == 2 or len(path) > 2 and path[1] in PARTS)
            if not member.isfile() or not wanted or ".." in path:
                continue
            target = unpacked / Path(*(path[1:] if path[0] == "src" else path))
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(tar.extractfile(member).read())
    unpacked.rename(directory)
    archive.unlink()
    return directory


if __name__ == "__main__":
    print(ensure_bullet(sys.argv[1]))

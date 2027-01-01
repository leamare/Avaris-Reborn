#!/usr/bin/env python3
"""Fetches the libraries for direct connections between players and prints their directory.

libdatachannel and libjuice (Mozilla Public License 2.0), usrsctp (BSD License), plog (MIT License), Mbed TLS (Apache License 2.0)."""

import hashlib
import shutil
import subprocess
import sys
import tarfile
from pathlib import Path

GITHUB = "https://github.com/"
# Name, address, SHA-256, and what is kept of it.
LIBRARIES = (
    ("libdatachannel", GITHUB + "paullouisageneau/libdatachannel/archive/refs/tags/v0.25.1.tar.gz",
     "52098c08ed791ccc7b9420dc6af7e3c1f179b4200337a4f690434ff398780d3d", ("include/rtc", "src")),
    ("libjuice", GITHUB + "paullouisageneau/libjuice/archive/637a61398cd6461f9870dfefd0c21a6c545292e9.tar.gz",
     "d3891fd38186c6bcc4e2a33ae160b0fa98106f3c6ebb01ce6971e778fe45681b", ("include/juice", "src")),
    ("usrsctp", GITHUB + "sctplab/usrsctp/archive/b80710d09ae9e5921d32fa23d1f9db22fa851c83.tar.gz",
     "aca2934d38e0b60150e7c76364ab974ffb7e7e69121ea9c3cb625c6c6aee4246", ("usrsctplib",)),
    ("plog", GITHUB + "SergiusTheBest/plog/archive/94899e0b926ac1b0f4750bfbd495167b4a6ae9ef.tar.gz",
     "92a08bce559b5f28aa88d3fd9071567414b9f43a83fe2a05a6dd14f1da536072", ("include/plog",)),
    ("mbedtls", GITHUB + "Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2",
     "bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b", ("include", "library")),
)
VERSION = "webrtc-0.25.1"
PATCH = Path(__file__).resolve().parent.parent / "src/ThirdParty/libjuice/relay-peers.patch"
# Sound and pictures, and the interface for C.
WITHOUT = ("capi.cpp", "av1", "h264", "h265", "vp8", "nalunit", "rtppacket", "rtpdepacket", "rtcpnack", "rtcpreceiving", "rtcpsr", "plihandler",
           "pacinghandler", "video_layers", "vp9", "dtlssrtptransport.cpp", "rtppacketizationconfig")


def is_wanted(path, parts):
    if len(path) == 1:
        return path[0].startswith("LICENSE")
    if path[-1].endswith(".hpp") or path[-1].endswith(".h"):
        return "/".join(path).startswith(parts)
    return path[-1].endswith((".c", ".cpp")) and "/".join(path).startswith(parts) and not path[-1].startswith(WITHOUT)


def unpack(archive, directory, parts):
    with tarfile.open(archive) as tar:
        for member in tar:
            path = Path(member.name).parts[1:]
            if not member.isfile() or not path or ".." in path or not is_wanted(path, parts):
                continue
            target = directory / Path(*path)
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(tar.extractfile(member).read())


def ensure_webrtc(dependencies):
    # A change of the patch makes the directory anew.
    directory = Path(dependencies) / f"{VERSION}-{hashlib.sha256(PATCH.read_bytes()).hexdigest()[:8]}"
    if directory.is_dir():
        return directory
    directory.parent.mkdir(parents=True, exist_ok=True)
    unpacked = directory.with_name(directory.name + ".new")
    shutil.rmtree(unpacked, ignore_errors=True)
    archives = []
    for name, address, digest, parts in LIBRARIES:
        archive = directory.parent / f"{name}-{digest[:8]}.tar"
        archives.append(archive)
        if not archive.is_file():
            print(f"{name}: is fetched from {address}", file=sys.stderr)
            partial = archive.with_suffix(".part")
            subprocess.run(["curl", "-fsSL", "-o", str(partial), address], check=True)
            partial.rename(archive)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise RuntimeError(f"{archive} is not the expected file")
        unpack(archive, unpacked / name, parts)
    subprocess.run(["patch", "-s", "-p1", "-d", str(unpacked / "libjuice"), "-i", str(PATCH)], check=True)
    unpacked.rename(directory)
    for archive in archives:
        archive.unlink()
    return directory


def webrtc_parts(directory):
    """Name, sources, directories of headers and definitions of each part. Some have files of the same name."""
    root = Path(directory)
    mbedtls = [root / "mbedtls/include"]
    channel = [root / "libdatachannel/include", root / "libdatachannel/include/rtc", root / "libdatachannel/src", root / "plog/include",
               root / "libjuice/include", root / "usrsctp/usrsctplib", *mbedtls]
    channel_definitions = ["RTC_STATIC", "RTC_EXPORTS", "NOMINMAX", "RTC_ENABLE_WEBSOCKET=0", "RTC_ENABLE_MEDIA=0", "USE_MBEDTLS=1", "USE_GNUTLS=0", "USE_NICE=0",
                           "RTC_SYSTEM_JUICE=0", "JUICE_STATIC", "MBEDTLS_SSL_DTLS_SRTP"]
    sctp = root / "usrsctp/usrsctplib"
    return [
        ("mbedtls", sorted((root / "mbedtls/library").glob("*.c")), [*mbedtls, root / "mbedtls/library"], ["MBEDTLS_SSL_DTLS_SRTP"]),
        ("juice", sorted((root / "libjuice/src").glob("*.c")), [root / "libjuice/include", root / "libjuice/include/juice", root / "libjuice/src"],
         ["USE_NETTLE=0", "JUICE_EXPORTS", "JUICE_STATIC", "RELEASE=1"]),
        ("sctp", sorted(sctp.rglob("*.c")), [sctp], ["__Userspace__", "SCTP_SIMPLE_ALLOCATOR", "SCTP_PROCESS_LEVEL_LOCKS"]),
        ("datachannel", sorted((root / "libdatachannel/src").glob("*.cpp")), channel, channel_definitions),
        ("datachannel_impl", sorted((root / "libdatachannel/src/impl").glob("*.cpp")), channel, channel_definitions),
    ]


if __name__ == "__main__":
    print(ensure_webrtc(sys.argv[1]))

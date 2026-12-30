#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
from compile_windows_core import SOURCES, core_includes, core_source


def run_logged(command, log, cwd):
    result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log.write_text(result.stdout, encoding="utf-8")
    return result


def main():
    parser = argparse.ArgumentParser(description="Link and run the Windows Core DLL with its CRT")
    parser.add_argument("output", type=Path, help="ignored DLL/probe build and Wine-prefix directory")
    arguments = parser.parse_args()
    output = arguments.output.resolve()
    if os.name != "posix":
        print("SKIP: the isolated Wine DLL probe requires a POSIX host")
        return 77
    root = Path(__file__).resolve().parent.parent
    tools = {name: shutil.which(name) for name in ("clang-cl", "lld-link", "wine", "timeout")}
    if not all(tools.values()):
        print("SKIP: clang-cl, lld-link, Wine or timeout is unavailable")
        return 77
    crt = root / "build/dependencies/msvc/crt/lib/x86"
    ucrt = root / "build/dependencies/msvc/sdk/lib/ucrt/x86"
    um = root / "build/dependencies/msvc/sdk/lib/um/x86"
    if not all(path.is_dir() for path in (crt, ucrt, um)):
        print("SKIP: the x86 Microsoft CRT/SDK is not present in build/dependencies/msvc")
        return 77
    wine_includes = [Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
    wine_libraries = Path("/usr/lib/wine/i386-windows")
    if not all(path.is_dir() for path in wine_includes) or not wine_libraries.is_dir():
        print("SKIP: Wine headers/import libraries are unavailable")
        return 77
    output.mkdir(parents=True, exist_ok=True)
    include_paths = [*core_includes(root), *wine_includes]
    objects = []
    for name in SOURCES:
        source = core_source(root, name)
        object_file = output / f"{source.stem}.obj"
        command = [
            tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/std:c++17", "/MD", "/EHsc", "/GR-",
            "/DCORE_API=DLL_EXPORT", "/DGPackage=GPackageCore", "/DThisPackage=Core",
            "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200",
            *(f"/I{path}" for path in include_paths), f"/Fo{object_file}", str(source),
        ]
        result = run_logged(command, output / f"{source.stem}.log", root)
        if result.returncode:
            print(result.stdout, end="")
            return result.returncode
        objects.append(object_file)
    # Compressed files of the file manager.
    for name in ("adler32", "compress", "crc32", "deflate", "inffast", "inflate", "inftrees", "trees", "uncompr", "zutil"):
        object_file = output / f"zlib_{name}.obj"
        command = [
            tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/MD", "/D_CRT_SECURE_NO_WARNINGS",
            *(f"/I{path}" for path in wine_includes), f"/Fo{object_file}", str(root / f"src/ThirdParty/zlib/{name}.c"),
        ]
        result = run_logged(command, output / f"zlib_{name}.log", root)
        if result.returncode:
            print(result.stdout, end="")
            return result.returncode
        objects.append(object_file)
    link_command = [
        tools["lld-link"], "/dll", "/machine:x86", "/safeseh:no",
        f"/libpath:{crt}", f"/libpath:{ucrt}", f"/libpath:{um}",
        f"/out:{output / 'Core.dll'}", *(str(path) for path in objects),
        "msvcrt.lib", "libcpmt.lib", "oldnames.lib", "clang_rt.builtins-i386.lib", "ucrt.lib",
        "kernel32.lib", "user32.lib", "advapi32.lib", "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib",
    ]
    result = run_logged(link_command, output / "dll-link.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    probe_source = root / "tests/WindowsCoreLoadProbe.cpp"
    probe_object = output / "WindowsCoreLoadProbe.obj"
    probe_executable = output / "WindowsCoreLoadProbe.exe"
    probe_compile = [
        tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/std:c++17", "/MD", "/O1", "/GS-", "/EHsc",
        "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200",
        *(f"/I{path}" for path in include_paths), f"/Fo{probe_object}", str(probe_source),
    ]
    result = run_logged(probe_compile, output / "probe-compile.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    probe_link = [
        tools["lld-link"], "/machine:x86", "/subsystem:console", "/safeseh:no",
        f"/libpath:{crt}", f"/libpath:{ucrt}", f"/libpath:{um}",
        f"/out:{probe_executable}", str(probe_object), str(output / "Core.lib"),
        "msvcrt.lib", "libcpmt.lib", "libcmt.lib", "vcruntime.lib", "oldnames.lib", "clang_rt.builtins-i386.lib", "ucrt.lib",
        "kernel32.lib", "user32.lib", "advapi32.lib", "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib",
    ]
    result = run_logged(probe_link, output / "probe-link.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    dynamic_source = root / "tests/WindowsCoreDynamicLoadProbe.cpp"
    dynamic_object = output / "WindowsCoreDynamicLoadProbe.obj"
    dynamic_executable = output / "WindowsCoreDynamicLoadProbe.exe"
    dynamic_compile = [
        tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/std:c++17", "/MD", "/O1", "/GS-", "/EHsc",
        "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200",
        *(f"/I{path}" for path in wine_includes), f"/Fo{dynamic_object}", str(dynamic_source),
    ]
    result = run_logged(dynamic_compile, output / "dynamic-probe-compile.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    dynamic_link = [
        tools["lld-link"], "/machine:x86", "/subsystem:console", "/safeseh:no",
        f"/libpath:{crt}", f"/libpath:{ucrt}", f"/libpath:{um}",
        f"/out:{dynamic_executable}", str(dynamic_object),
        "msvcrt.lib", "libcpmt.lib", "libcmt.lib", "vcruntime.lib", "oldnames.lib", "clang_rt.builtins-i386.lib", "ucrt.lib",
        "kernel32.lib", "user32.lib", "advapi32.lib", "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib",
    ]
    result = run_logged(dynamic_link, output / "dynamic-probe-link.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    prefix = output / "wine-prefix"
    if prefix.exists():
        shutil.rmtree(prefix)
    environment = [
        "env", f"WINEPREFIX={prefix}", "WINEARCH=win64", "WINEDEBUG=-all",
        "DISPLAY=", "WAYLAND_DISPLAY=", "LIBGL_ALWAYS_SOFTWARE=1", "GALLIUM_DRIVER=llvmpipe",
    ]
    bounded = [tools["timeout"], "--signal=TERM", "--kill-after=5s", "90s"]
    result = run_logged([*bounded, *environment, tools["wine"], "cmd.exe", "/c", "exit"], output / "init.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    if not (prefix / "drive_c/windows/syswow64/kernel32.dll").is_file():
        print("FAIL: Wine prefix has no 32-bit syswow64/kernel32.dll after initialization", file=sys.stderr)
        return 1
    for label, executable in (("critical", probe_executable), ("dynamic", dynamic_executable)):
        result = run_logged([*bounded, *environment, tools["wine"], str(executable)], output / f"{label}-probe-run.log", output)
        print(result.stdout, end="")
        if result.returncode:
            print(f"FAIL: {label} Core probe exited {result.returncode}; see {output / f'{label}-probe-run.log'}", file=sys.stderr)
            return result.returncode
    print("PASS: Core DLL links, files are written, moved, packed and found, recursive critical section destructs, and native export dynamically loads/unloads under Wine")
    return 0


if __name__ == "__main__":
    sys.exit(main())

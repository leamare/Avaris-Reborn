#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys


def run_logged(command, log, cwd):
    result = subprocess.run(command, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log.write_text(result.stdout, encoding="utf-8")
    return result


def main():
    parser = argparse.ArgumentParser(description="Run real D3D8 clear/readback and fixed-function vertex-color probes under Wine")
    parser.add_argument("output", type=Path, help="ignored probe build and Wine-prefix directory")
    arguments = parser.parse_args()
    arguments.output = arguments.output.resolve()
    if os.name != "posix":
        print("SKIP: the isolated Wine probe currently requires a POSIX host")
        return 77
    root = Path(__file__).resolve().parent.parent
    required_tools = {name: shutil.which(name) for name in ("clang-cl", "lld-link", "wine", "xvfb-run", "timeout")}
    missing = [name for name, path in required_tools.items() if not path]
    wine_root = Path("/usr/lib/wine/i386-windows")
    required_files = [wine_root / name for name in ("libd3d8.a", "libkernel32.a", "libuser32.a", "libmsvcrt.a")]
    required_dirs = [Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
    directx8 = root / "build/dependencies/directx8"
    if missing or not all(path.is_file() for path in (*required_files, directx8 / "d3dx8math.inl")) or not all(path.is_dir() for path in required_dirs):
        print(f"SKIP: missing Wine probe dependencies: {', '.join(missing)}")
        return 77
    arguments.output.mkdir(parents=True, exist_ok=True)
    source = root / "tests/D3D8WineProbe.cpp"
    object_file = arguments.output / "D3D8WineProbe.obj"
    helper_object = arguments.output / "D3DReadback.obj"
    executable = arguments.output / "D3D8WineProbe.exe"
    compile_command = [
        required_tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/O1", "/Oi-", "/EHsc", "/GS-",
        f"/I{root / 'src/DirectX8/Inc'}", f"/I{directx8}", f"/I{root / 'src/D3DDrv/Src'}", "/I/usr/include/wine/windows", "/I/usr/include/wine/msvcrt",
        f"/Fo{object_file}", str(source),
    ]
    result = run_logged(compile_command, arguments.output / "compile.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    helper_compile_command = compile_command.copy()
    helper_compile_command[-2] = f"/Fo{helper_object}"
    helper_compile_command[-1] = str(root / "src/D3DDrv/Src/D3DReadback.cpp")
    result = run_logged(helper_compile_command, arguments.output / "helper-compile.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    link_command = [
        required_tools["lld-link"], "/machine:x86", "/subsystem:windows", "/safeseh:no",
        "/entry:mainCRTStartup", "/nodefaultlib", f"/out:{executable}", str(object_file), str(helper_object),
        *(str(path) for path in required_files),
    ]
    result = run_logged(link_command, arguments.output / "link.log", root)
    if result.returncode:
        print(result.stdout, end="")
        return result.returncode
    prefix = arguments.output / "wine-prefix"
    environment = [
        "env", f"WINEPREFIX={prefix}", "WINEARCH=win64", "WINEDEBUG=-all",
        "LIBGL_ALWAYS_SOFTWARE=1", "GALLIUM_DRIVER=llvmpipe", "__GLX_VENDOR_LIBRARY_NAME=mesa",
    ]
    bounded = [required_tools["timeout"], "--signal=TERM", "--kill-after=5s", "90s"]
    display = [required_tools["xvfb-run"], "-a", "-s", "-screen 0 1280x720x24 -nolisten tcp"]
    init_command = [*bounded, "env", "DISPLAY=", "WAYLAND_DISPLAY=", *environment,
        required_tools["wine"], "cmd.exe", "/c", "exit"]
    result = run_logged(init_command, arguments.output / "init.log", root)
    print(result.stdout, end="")
    if result.returncode:
        print(f"FAIL: Wine prefix initialization exited {result.returncode}; see {arguments.output / 'init.log'}", file=sys.stderr)
        return result.returncode
    if not (prefix / "drive_c/windows/syswow64/kernel32.dll").is_file():
        print("FAIL: Wine prefix has no 32-bit syswow64/kernel32.dll after initialization", file=sys.stderr)
        return 1
    run_command = [*bounded, *display, *environment, required_tools["wine"], str(executable)]
    result = run_logged(run_command, arguments.output / "run.log", root)
    print(result.stdout, end="")
    if result.returncode:
        print(f"FAIL: D3D8 Wine probe exited {result.returncode}; see {arguments.output / 'run.log'}", file=sys.stderr)
        return result.returncode
    print("PASS: D3D8 clear/CopyRects and unlit diffuse-stage vertex-color readback succeeded under Wine")
    return 0


if __name__ == "__main__":
    sys.exit(main())

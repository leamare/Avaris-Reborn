#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description="Compile the original D3D8 renderer with clang-cl")
    parser.add_argument("output", type=Path, help="ignored object/log output directory")
    arguments = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    compiler = shutil.which("clang-cl")
    if not compiler:
        print("SKIP: clang-cl is unavailable")
        return 77
    includes = [
        root / "src/D3DDrv/Src",
        root / "src/Engine/Inc",
        root / "src/Core/Inc",
        root / "src/DirectX8/Inc",
        root / "src/Movie/Inc",
        root / "build/dependencies/directx8",
    ]
    if not (includes[-1] / "d3dx8math.inl").is_file():
        print("SKIP: d3dx8math.inl of the DirectX 8 SDK is missing in build/dependencies/directx8")
        return 77
    if os.name != "nt":
        wine_includes = [Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
        if not all(path.is_dir() for path in wine_includes):
            print("SKIP: Wine Windows/MSVCRT headers are unavailable")
            return 77
        includes.extend(wine_includes)
    arguments.output.mkdir(parents=True, exist_ok=True)
    failed = False
    for source in sorted((root / "src/D3DDrv/Src").glob("*.cpp")):
        object_file = arguments.output / f"{source.stem}.obj"
        log_file = arguments.output / f"{source.stem}.log"
        command = [
            compiler,
            "--target=i686-pc-windows-msvc",
            "/nologo",
            "/c",
            "/EHsc",
            "/GR-",
            "/DD3DDRV_API=DLL_EXPORT",
            "/DGPackage=GPackageD3DDrv",
            "/DThisPackage=D3DDrv",
            "/D_CRT_SECURE_NO_WARNINGS",
        ]
        command.extend(f"/I{path}" for path in includes)
        command.extend([f"/Fo{object_file}", str(source)])
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        log_file.write_text(result.stdout, encoding="utf-8")
        if result.returncode:
            failed = True
            print(f"FAIL: {source.name}", file=sys.stderr)
            for line in result.stdout.splitlines():
                if "error:" in line or "fatal error:" in line:
                    print(line, file=sys.stderr)
        else:
            print(f"PASS: {source.name}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

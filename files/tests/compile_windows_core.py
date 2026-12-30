#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

SOURCES = (
    "Globals.cpp", "Archive.cpp", "CoreObjects.cpp", "ImportExport.cpp", "BitStream.cpp", "DynamicArray.cpp", "TextString.cpp",
    "MemoryCache.cpp", "PointerNumbers.cpp", "ScriptClasses.cpp", "ScriptCode.cpp", "TaggedProperties.cpp", "PackageMap.cpp",
    "ScriptMachine.cpp", "ScriptExpressions.cpp", "ScriptConversions.cpp", "ScriptOperators.cpp", "ScriptGeometry.cpp", "ScriptObjects.cpp",
    "Mathematics.cpp", "MemoryStack.cpp", "SystemFiles.cpp", "ConfigFiles.cpp", "Messages.cpp", "LibraryFunctions.cpp", "TextParsing.cpp", "Localization.cpp", "FileUtilities.cpp",
    "Startup.cpp", "UnMods.cpp",
    "Names.cpp", "Objects.cpp", "ObjectTable.cpp", "GarbageCollection.cpp", "ObjectSettings.cpp", "ObjectRegistry.cpp", "ObjectCommands.cpp", "Properties.cpp", "PropertyGroups.cpp", "PackageFiles.cpp", "PackageReader.cpp", "PackageLoading.cpp", "PackageWriter.cpp", "Platform.cpp", "SystemCommands.cpp", "Guid.cpp",
)


def core_source(root, name):
    """The file of the Core module: replaced ones are in src/Commons and src/Engine/Core, the others still in Original/Core."""
    return next(path for path in (root / base / "Src" / name for base in ("src/Commons", "src/Engine/Core", "Original/Core")) if path.is_file())


def core_includes(root):
    return [root / path for path in ("src/Commons/Inc", "src/Engine/Core/Inc", "src/ThirdParty/zlib", "Original/Core/Inc")]


def main():
    parser = argparse.ArgumentParser(description="Compile the Windows Core sources with clang-cl")
    parser.add_argument("output", type=Path, help="ignored object/log output directory")
    arguments = parser.parse_args()
    root = Path(__file__).resolve().parent.parent
    compiler = shutil.which("clang-cl")
    if not compiler:
        print("SKIP: clang-cl is unavailable")
        return 77
    includes = core_includes(root)
    if os.name != "nt":
        wine_includes = [Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
        if not all(path.is_dir() for path in wine_includes):
            print("SKIP: Wine Windows/MSVCRT headers are unavailable")
            return 77
        includes.extend(wine_includes)
    arguments.output.mkdir(parents=True, exist_ok=True)
    failed = False
    for name in SOURCES:
        source = core_source(root, name)
        object_file = arguments.output / f"{source.stem}.obj"
        log_file = arguments.output / f"{source.stem}.log"
        command = [
            compiler, "--target=i686-pc-windows-msvc", "/nologo", "/c", "/std:c++17", "/EHsc", "/GR-",
            "/DCORE_API=DLL_EXPORT", "/DGPackage=GPackageCore", "/DThisPackage=Core",
            "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200",
        ]
        command.extend(f"/I{path}" for path in includes)
        command.extend([f"/Fo{object_file}", str(source)])
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        log_file.write_text(result.stdout, encoding="utf-8")
        if result.returncode:
            failed = True
            print(f"FAIL: {name}", file=sys.stderr)
            for line in result.stdout.splitlines():
                if "error:" in line or "fatal error:" in line:
                    print(line, file=sys.stderr)
        else:
            print(f"PASS: {name}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from compile_windows_core import SOURCES as CORE_SOURCES


def run_logged(command, log, cwd, environment=None):
    result = subprocess.run(command, cwd=cwd, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log.write_text(result.stdout, encoding="utf-8")
    return result


def cmake_sources(root, name, kind="SHARED"):
    text = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"add_library\(" + re.escape(name) + r" " + kind + r"\s*(.*?)\)\s*target_include_directories", text, re.S)
    if not match:
        raise RuntimeError(f"Cannot find the {name} source list")
    return [root / source for source in re.findall(r"src/\S+\.(?:cpp|c)", match.group(1))]


FFMPEG_VERSION = "9.1"
FFMPEG_SHA256 = "1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433"
FFMPEG_DLLS = ("avcodec-63.dll", "avformat-63.dll", "avutil-61.dll", "swresample-7.dll", "swscale-10.dll")
MOVIE_SOURCES = ("src/Movie/Src/MoviePlayback.cpp", "src/Movie/Src/FFmpegMoviePlayer.cpp", "src/Movie/Src/FFmpegLoader.cpp")


def ensure_ffmpeg(root, msvc, jobs):
    """Build the minimal 32-bit FFmpeg (XMV demuxer, WMV2 video) the D3D8 movie path loads at runtime."""
    dependencies = root / "build/dependencies"
    install = dependencies / "ffmpeg-x86"
    if all((install / "bin" / name).is_file() for name in FFMPEG_DLLS) and (install / "include/libavformat/avformat.h").is_file():
        return install
    for tool in ("curl", "make", "clang", "llvm-lib", "llvm-nm", "sha256sum"):
        if not shutil.which(tool):
            raise RuntimeError(f"{tool} is required to build FFmpeg for Windows")
    source_root = dependencies / "ffmpeg-src"
    source_root.mkdir(parents=True, exist_ok=True)
    tarball = source_root / f"ffmpeg-{FFMPEG_VERSION}.tar.xz"
    if not tarball.is_file():
        subprocess.run(["curl", "-fsSL", "-o", str(tarball), f"https://ffmpeg.org/releases/{tarball.name}"], check=True)
    digest = subprocess.run(["sha256sum", str(tarball)], check=True, capture_output=True, text=True).stdout.split()[0]
    if digest != FFMPEG_SHA256:
        raise RuntimeError(f"unexpected FFmpeg source checksum {digest}")
    source = source_root / f"ffmpeg-{FFMPEG_VERSION}"
    if not source.is_dir():
        subprocess.run(["tar", "xf", str(tarball), "-C", str(source_root)], check=True)
    wrappers = source_root / "wrap"
    wrappers.mkdir(exist_ok=True)
    for name, command in (("cl-x86", "clang-cl --target=i686-pc-windows-msvc"), ("link-x86", "lld-link /machine:x86"), ("lib.exe", "llvm-lib")):
        wrapper = wrappers / name
        wrapper.write_text(f'#!/bin/sh\nexec {command} "$@"\n', encoding="utf-8")
        wrapper.chmod(0o755)
    environment = dict(os.environ, PATH=f"{wrappers}:{os.environ['PATH']}", NM="llvm-nm",
                       INCLUDE=";".join(str(msvc / path) for path in ("crt/include", "sdk/include/ucrt", "sdk/include/um", "sdk/include/shared")),
                       LIB=";".join(str(msvc / path) for path in ("crt/lib/x86", "sdk/lib/ucrt/x86", "sdk/lib/um/x86")))
    environment.pop("AR", None)
    build = dependencies / "ffmpeg-build-x86"
    build.mkdir(exist_ok=True)
    configure = [str(source / "configure"), f"--prefix={install}", "--target-os=win32", "--arch=x86", "--enable-cross-compile",
                 "--toolchain=msvc", "--cc=cl-x86", "--cxx=cl-x86", "--ld=link-x86", "--ar=llvm-lib", "--nm=llvm-nm", "--host-cc=clang",
                 "--enable-shared", "--disable-static", "--disable-programs", "--disable-doc", "--disable-avdevice",
                 "--disable-avfilter", "--disable-network", "--disable-x86asm", "--disable-debug", "--disable-everything",
                 "--enable-demuxer=xmv", "--enable-decoder=wmv2,wmav2,adpcm_ima_wav,pcm_s16le", "--enable-protocol=file", "--enable-swscale"]
    for command, log in ((configure, "configure.log"), (["make", f"-j{max(1, jobs)}"], "make.log"), (["make", "install"], "install.log")):
        result = run_logged(command, build / log, build, environment)
        if result.returncode:
            raise RuntimeError(f"FFmpeg {command[0]} failed; see {build / log}")
    print(f"PASS: FFmpeg {FFMPEG_VERSION} x86 DLLs")
    return install


def read_ini_sections(text):
    sections = []
    current = None
    for line in text.splitlines():
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            current = [stripped, []]
            sections.append(current)
        elif current is not None and stripped:
            current[1].append(line)
    return sections


def write_user_ini(system):
    # The engine only copies DefUser.ini (with the input bindings) when User.ini is absent,
    # so build User.ini from it and keep any values an earlier stub or run already wrote.
    sections = read_ini_sections((system / "DefUser.ini").read_text(encoding="utf-8", errors="replace"))
    existing = system / "User.ini"
    overrides = read_ini_sections(existing.read_text(encoding="utf-8", errors="replace")) if existing.exists() else []
    overrides.append(["[Engine.PlayerController]", ["bDebugMenu=False"]])
    for name, lines in overrides:
        target = next((section for section in sections if section[0].lower() == name.lower()), None)
        if target is None:
            sections.append([name, list(lines)])
            continue
        for line in lines:
            key = line.split("=", 1)[0].strip().lower()
            if "=" in line and not key.endswith("]") and sum(1 for old in target[1] if old.split("=", 1)[0].strip().lower() == key) == 1:
                target[1] = [line if old.split("=", 1)[0].strip().lower() == key else old for old in target[1]]
            elif line not in target[1]:
                target[1].append(line)
    existing.write_text("\n\n".join(name + "\n" + "\n".join(lines) for name, lines in sections) + "\n", encoding="utf-8")


def windows_path(directory, value):
    # The resource scripts were written for a file system that ignores case.
    path = directory
    for part in value.replace("\\\\", "/").replace("\\", "/").split("/"):
        if part == "..":
            path = path.parent
            continue
        path = next((entry for entry in path.iterdir() if entry.name.lower() == part.lower()), None)
        if path is None:
            raise RuntimeError(f"resource file {value} not found from {directory}")
    return path


def resource_script(source, target):
    text = source.read_text(encoding="cp1252")
    text = re.sub(r'"([^"\n]*\.(?:bmp|ico|cur|avi))"', lambda match: f'"{windows_path(source.parent, match[1])}"', text, flags=re.I)
    # llvm-rc takes only unsigned 16-bit commands.
    header = (source.parent / "resource.h").read_text(encoding="cp1252") if (source.parent / "resource.h").is_file() else ""
    for name, value in re.findall(r"#define\s+(\w+)\s+-(\d+)", header):
        text = re.sub(rf"\b{name}\b", str(65536 - int(value)), text)
    target.write_text(text, encoding="cp1252")


def copy_files(source, target):
    # Replaces links by copies and keeps files that are already real, e.g. maps saved by the editor.
    if target.is_symlink():
        target.unlink()
    target.mkdir(exist_ok=True)
    for entry in sorted(source.iterdir()):
        copy = target / entry.name
        if entry.is_dir():
            copy_files(entry, copy)
        elif copy.is_symlink() or not copy.exists():
            partial = target / (entry.name + ".partial")
            shutil.copy2(entry, partial)
            os.replace(partial, copy)


def stage_runtime(root, output, original, prefix, editor=False):
    if output == original or original in output.parents or output in original.parents:
        print("FAIL: the Windows runtime must be separate from the supplied assets", file=sys.stderr)
        return 1
    if prefix == original or original in prefix.parents or prefix in original.parents:
        print("FAIL: the Wine prefix must be separate from the supplied assets", file=sys.stderr)
        return 1
    output.mkdir(parents=True, exist_ok=True)
    system = output / "System"
    system.mkdir(exist_ok=True)
    default_existed = (system / "Default.ini").exists()
    user_existed = (system / "User.ini").exists()
    for directory in ("Animations", "Maps", "Music", "Sounds", "StaticMeshes", "TestMaps", "Textures"):
        target = output / directory
        if editor:
            # The editor saves here, and Wine deletes the file behind a link instead of the link.
            copy_files(original / directory, target)
        elif not target.exists():
            target.symlink_to(original / directory, target_is_directory=True)
    for directory in ("Fonts", "GUIRes", "Help", "KarmaData", "Movies", "ShaderData", "SoundData"):
        target = output / directory
        if not target.exists():
            target.symlink_to(original / directory, target_is_directory=True)
    for source in (original / "System").iterdir():
        if source.is_file() and source.suffix.lower() in (".u", ".ini"):
            target = system / source.name
            if editor and target.is_symlink():
                target.unlink()
            if not target.exists():
                if editor or source.suffix.lower() == ".ini":
                    shutil.copy2(source, target)
                else:
                    target.symlink_to(source)
    for directory in ("Localization", "LIPSincData"):
        target = system / directory
        if not target.exists():
            target.symlink_to(original / "System" / directory, target_is_directory=True)
    if not default_existed:
        config = (root / "src/System/Default.ini").read_text(encoding="utf-8")
        config = config.replace("RenderDevice=VulkanDrv.VulkanRenderDevice", "RenderDevice=D3DDrv.D3DRenderDevice")
        config = config.replace("AudioDevice=ALAudio.ALAudioSubsystem", "AudioDevice=Engine.NullAudioDevice")
        config = config.replace("FirstRun=0", "FirstRun=2226", 1).replace("StartupFullscreen=True", "StartupFullscreen=False")
        (system / "Default.ini").write_text(config, encoding="utf-8")
    if not user_existed:
        shutil.copy2(root / "src/System/DefUser.ini", system / "DefUser.ini")
    if not user_existed or "[Engine.Input]" not in (system / "User.ini").read_text(encoding="utf-8", errors="replace"):
        write_user_ini(system)
    if editor:
        # The editor puts viewports into its own windows, which only the original client can do.
        if not (system / "Editor.ini").exists():
            config = (system / "Default.ini").read_text(encoding="utf-8")
            config = config.replace("ViewportManager=SDLDrv.SDLClient", "ViewportManager=WinDrv.WindowsClient")
            (system / "Editor.ini").write_text(config, encoding="utf-8")
        if not (system / "UnrealEd.ini").exists():
            shutil.copy2(original / "System/DefUnrealEd.ini", system / "UnrealEd.ini")
        if (system / "EdSplash.bmp").is_symlink() or not (system / "EdSplash.bmp").exists():
            (system / "EdSplash.bmp").unlink(missing_ok=True)
            shutil.copy2(original / "System/EdSplash.bmp", system / "EdSplash.bmp")
        copy_files(windows_path(original / "System", "EditorRes"), system / "EditorRes")
    for tool in ("wine", "xvfb-run", "timeout"):
        if not shutil.which(tool):
            print(f"SKIP: {tool} is required for the Wine comparison", file=sys.stderr)
            return 77
    bounded = ["timeout", "--signal=TERM", "--kill-after=5s", "90s"]
    base_environment = dict(os.environ, WINEPREFIX=str(prefix), WINEARCH="win64", WINEDEBUG="-all",
                            WINEDEBUGGER="winedbg --auto", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
                            __GLX_VENDOR_LIBRARY_NAME="mesa")
    if not (prefix / "drive_c/windows/syswow64/kernel32.dll").is_file():
        environment = dict(base_environment, DISPLAY="", WAYLAND_DISPLAY="")
        result = run_logged([*bounded, "wine", "cmd.exe", "/c", "exit"], output / "wine-init.log", system, environment)
        if result.returncode:
            print(result.stdout[-20000:], end="")
            return result.returncode
    return 0


def main():
    parser = argparse.ArgumentParser(description="Build and optionally run the Windows original-D3D8 comparison engine")
    parser.add_argument("output", type=Path, help="ignored object, DLL, runtime and log directory")
    parser.add_argument("--dx8-lib", type=Path, help="original DirectX 8 SDK Lib directory")
    parser.add_argument("--assets", type=Path, help="read-only supplied UC2 source/assets tree")
    parser.add_argument("--run", action="store_true", help="run a real graphical Wine capture after building")
    parser.add_argument("--link-only", action="store_true", help="reuse previously compiled objects from this output directory")
    parser.add_argument("--stage-only", action="store_true", help="stage existing build outputs and Wine without compiling or launching")
    parser.add_argument("--editor", action="store_true", help="also build UnrealEd.exe, its DLLs and UCC.exe")
    parser.add_argument("--rebuild-module", action="append", default=[], help="recompile this module even with --link-only")
    parser.add_argument("--frames", type=int, default=70)
    parser.add_argument("--capture-frame", type=int, default=60)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--wine-prefix", type=Path)
    parser.add_argument("--game-arg", action="append", default=[])
    arguments = parser.parse_args()
    if arguments.run and arguments.stage_only:
        parser.error("--run and --stage-only are mutually exclusive")
    if arguments.stage_only and (arguments.link_only or arguments.rebuild_module):
        parser.error("--stage-only cannot be combined with --link-only or --rebuild-module")
    if arguments.run and (arguments.capture_frame < 0 or arguments.frames <= arguments.capture_frame):
        parser.error("--run requires --frames greater than a nonnegative --capture-frame")
    if os.name != "posix":
        print("SKIP: this diagnostic cross-build and Wine runner requires a POSIX host")
        return 77
    root = Path(__file__).resolve().parent.parent
    output = arguments.output.resolve()
    if arguments.stage_only:
        original = arguments.assets.resolve() if arguments.assets else root.parent / "Avaris-UC2004"
        if not (original / "System/Core.u").is_file():
            print("FAIL: --stage-only requires the supplied UC2 assets", file=sys.stderr)
            return 1
        prefix = (arguments.wine_prefix or output / "wine-prefix").resolve()
        result = stage_runtime(root, output, original, prefix, arguments.editor)
        if result:
            return result
        print(f"PASS: staged Windows original-D3D8 runtime at {output / 'System'}")
        return 0
    tools = {name: shutil.which(name) for name in ("clang-cl", "lld-link")}
    if not all(tools.values()):
        print("SKIP: clang-cl and lld-link are required")
        return 77
    msvc = root / "build/dependencies/msvc"
    crt = msvc / "crt/lib/x86"
    ucrt = msvc / "sdk/lib/ucrt/x86"
    um = msvc / "sdk/lib/um/x86"
    sdl = root / "build/dependencies/sdl3-vc/SDL3-3.4.22"
    if not all(path.is_dir() for path in (crt, ucrt, um, sdl / "include", sdl / "lib/x86")):
        print("SKIP: the x86 Microsoft CRT/SDK or SDL3 VC development files are missing")
        return 77
    original = arguments.assets.resolve() if arguments.assets else root.parent / "Avaris-UC2004"
    if output == original or original in output.parents or output in original.parents:
        print("FAIL: the Windows runtime must be separate from the supplied assets", file=sys.stderr)
        return 1
    prefix = (arguments.wine_prefix or output / "wine-prefix").resolve()
    if prefix == original or original in prefix.parents or prefix in original.parents:
        print("FAIL: the Wine prefix must be separate from the supplied assets", file=sys.stderr)
        return 1
    dx8_lib = arguments.dx8_lib.resolve() if arguments.dx8_lib else original / "DirectX8/Lib"
    if not (dx8_lib / "d3d8.lib").is_file():
        print("SKIP: pass --dx8-lib pointing to the original DirectX 8 SDK Lib directory")
        return 77
    if arguments.run and (not arguments.assets or not (original / "System/Core.u").is_file()):
        print("FAIL: --run requires --assets pointing to the supplied UC2 tree", file=sys.stderr)
        return 1
    output.mkdir(parents=True, exist_ok=True)
    system = output / "System"
    system.mkdir(exist_ok=True)
    includes = [path for kind in ("Inc", "Src") for path in sorted((root / "src").glob(f"*/{kind}")) if path.is_dir()]
    msvc_includes = [msvc / "crt/include", msvc / "sdk/include/ucrt", msvc / "sdk/include/um", msvc / "sdk/include/shared"]
    common = [tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/MD", "/EHsc", "/GR-",
              "/D__ptr64=", "/D__ptr32=", "/DPOINTER_64=", "/DPOINTER_32=",
              "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200", "/DAVARIS_NO_NVDXT=1"]
    libpaths = [f"/libpath:{crt}", f"/libpath:{ucrt}", f"/libpath:{um}"]
    runtime = ["msvcrt.lib", "msvcprt.lib", "vcruntime.lib", "legacy_stdio_definitions.lib", "oldnames.lib",
               "clang_rt.builtins-i386.lib", "ucrt.lib", "kernel32.lib", "user32.lib", "gdi32.lib", "advapi32.lib",
               "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib"]

    def compile_sources(module, sources, extra_includes, core=False, c_sources=False, package=None, extra_flags=()):
        directory = output / "objects" / module
        directory.mkdir(parents=True, exist_ok=True)
        package = package or module
        definitions = [f"/D{package.upper()}_API=DLL_EXPORT", f"/DGPackage=GPackage{package}", f"/DThisPackage={package}", *extra_flags]
        commands = []
        for source in sources:
            object_file = directory / f"{source.stem}.obj"
            command = [*common, *definitions]
            if core:
                command = [item for item in command if item not in ("/D__ptr64=", "/D__ptr32=", "/DPOINTER_64=", "/DPOINTER_32=", "/DAVARIS_NO_NVDXT=1")]
            if c_sources:
                command.append("/TC")
            command.extend(f"/I{path}" for path in extra_includes)
            command.extend([f"/Fo{object_file}", str(source)])
            commands.append((command, directory / f"{source.stem}.log", object_file))

        if arguments.link_only and module not in arguments.rebuild_module:
            for _, log, object_file in commands:
                if not object_file.is_file():
                    raise RuntimeError(f"--link-only requires existing object {object_file}")
            print(f"REUSE: {module}: {len(commands)} objects")
            return [item[2] for item in commands]

        def compile_one(item):
            command, log, object_file = item
            result = run_logged(command, log, root)
            return result, source_name(command[-1]), log

        with ThreadPoolExecutor(max_workers=max(1, arguments.jobs)) as executor:
            for result, source_name_value, log in executor.map(compile_one, commands):
                if result.returncode:
                    print(f"FAIL: {source_name_value}; see {log}", file=sys.stderr)
                    print("\n".join(line for line in result.stdout.splitlines() if "error:" in line)[:20000], file=sys.stderr)
                    raise RuntimeError(f"{module} compilation failed")
        print(f"PASS: {module}: {len(sources)} sources")
        return [item[2] for item in commands]

    def source_name(value):
        return Path(value).name

    def link_dll(module, objects, dependencies, extra=None, libraries=None):
        command = ["lld-link", "/dll", "/machine:x86", "/safeseh:no", *libpaths,
                   f"/out:{system / (module + '.dll')}", f"/map:{system / (module + '.map')}",
                   *(str(path) for path in objects), *dependencies, *(extra or []), *(libraries or runtime)]
        result = run_logged(command, system / f"{module}-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError(f"{module} link failed")
        print(f"PASS: {module}.dll")

    def link_exe(name, objects, libraries, subsystem):
        command = ["lld-link", "/machine:x86", f"/subsystem:{subsystem}", "/safeseh:no", "/nodefaultlib:libcpmt",
                   *libpaths, f"/out:{system / (name + '.exe')}", f"/map:{system / (name + '.map')}",
                   *(str(path) for path in objects), *libraries, *runtime]
        result = run_logged(command, system / f"{name}-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError(f"{name} link failed")
        print(f"PASS: {name}.exe")

    def compile_resources(module, relative):
        # Icons, cursors and bitmaps come from the supplied tree.
        directory = output / "objects" / module
        directory.mkdir(parents=True, exist_ok=True)
        source = original / relative
        script = directory / source.name
        resource_script(source, script)
        result = run_logged(["llvm-rc", "/nologo", "/C", "1252", f"/I{source.parent}", *(f"/I{path}" for path in msvc_includes),
                             f"/FO{script.with_suffix('.res')}", str(script)], directory / "resources.log", root)
        if result.returncode:
            print(result.stdout[-20000:], end="")
            raise RuntimeError(f"{module} resources failed")
        return script.with_suffix(".res")

    def build_editor():
        library = lambda name: str(system / f"{name}.lib")
        base = [library("Engine"), library("Core")]
        def sources(module):
            return sorted((root / "src" / module / "Src").glob("*.cpp"))
        window = compile_sources("Window", sources("Window"), includes + msvc_includes)
        window.append(compile_resources("Window", "Window/Src/Res/WindowRes.rc"))
        link_dll("Window", window, [*base, "comctl32.lib", "comdlg32.lib"], ["/nodefaultlib:libcpmt"])
        windrv = compile_sources("WinDrv", sources("WinDrv"), includes + msvc_includes)
        windrv.append(compile_resources("WinDrv", "WinDrv/Src/Res/WinDrvRes.rc"))
        link_dll("WinDrv", windrv, [library("Window"), *base, "imm32.lib"],
                 [f"/libpath:{dx8_lib}", "/nodefaultlib:libc", "/nodefaultlib:libcpmt", "dinput8.lib", "dxguid.lib", "dxerr8.lib"])
        link_dll("UWeb", compile_sources("UWeb", cmake_sources(root, "UWeb"), includes + msvc_includes),
                 [library("IpDrv"), *base], ["/nodefaultlib:libcpmt"])
        link_dll("Editor", compile_sources("Editor", cmake_sources(root, "Editor"), includes + msvc_includes), base, ["/nodefaultlib:libcpmt"])
        editor = compile_sources("UnrealEd", sources("UnrealEd"), includes + msvc_includes)
        editor.append(compile_resources("UnrealEd", "UnrealEd/Src/res/UnrealEd.rc"))
        link_exe("UnrealEd", editor + zlib_objects, [library("Editor"), library("Window"), *base, "comctl32.lib", "comdlg32.lib"], "windows")
        ucc = compile_sources("UCC", [root / "src/UCC/Src/UCC.cpp"], includes + msvc_includes)
        link_exe("UCC", ucc + zlib_objects, base, "console")

    try:
        core_includes = [root / "src/Core/Inc", root / "src/Core/Src", root / "src/Vorbis/Inc",
                         Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
        core_objects = compile_sources("Core", [root / "src/Core/Src" / source for source in CORE_SOURCES], core_includes, core=True)
        core_link = ["lld-link", "/dll", "/machine:x86", "/safeseh:no", *libpaths,
                     f"/out:{system / 'Core.dll'}", f"/map:{system / 'Core.map'}",
                     *(str(path) for path in core_objects), "msvcrt.lib", "libcpmt.lib", "oldnames.lib",
                     "clang_rt.builtins-i386.lib", "ucrt.lib", "kernel32.lib", "user32.lib", "advapi32.lib",
                     "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib"]
        result = run_logged(core_link, system / "Core-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("Core link failed")
        print("PASS: Core.dll")
        engine = str(system / "Engine.lib")
        core = str(system / "Core.lib")
        engine_objects = compile_sources("Engine", cmake_sources(root, "Engine"), includes + msvc_includes)
        engine_runtime = ["msvcrt.lib", "libcmt.lib", "libvcruntime.lib", "libcpmt.lib", "oldnames.lib",
                          "clang_rt.builtins-i386.lib", "ucrt.lib", "kernel32.lib", "user32.lib", "advapi32.lib",
                          "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib"]
        link_dll("Engine", engine_objects, [core], libraries=engine_runtime)
        ffmpeg = ensure_ffmpeg(root, msvc, arguments.jobs)
        d3d_objects = compile_sources("D3DDrv", sorted((root / "src/D3DDrv/Src").glob("*.cpp")), includes + msvc_includes)
        d3d_objects += compile_sources("D3DMovie", [root / source for source in MOVIE_SOURCES],
                                       includes + [ffmpeg / "include"] + msvc_includes, package="D3DDrv", extra_flags=("/std:c++17",))
        link_dll("D3DDrv", d3d_objects, [engine, core], [f"/libpath:{dx8_lib}", "/nodefaultlib:libc", "/nodefaultlib:libcp",
                 "/nodefaultlib:libci", "/nodefaultlib:libcpmt", "d3d8.lib", "d3dx8.lib", "dxguid.lib"])
        modules = [("IpDrv", [engine, core]), ("UnrealGame", [engine, core]),
                   ("UCGameplay", [str(system / "UnrealGame.lib"), engine, core]),
                   ("UCElements", [engine, core]),
                   ("GUI", [str(system / "UCGameplay.lib"), str(system / "UnrealGame.lib"), str(system / "IpDrv.lib"), engine, core]),
                   ("SDLDrv", [engine, core, str(sdl / "lib/x86/SDL3.lib")])]
        for module, dependencies in modules:
            sources = cmake_sources(root, module)
            if module == "IpDrv":
                sources.append(root / "src/IpDrv/Src/TcpNetDriverXbox.cpp")
            objects = compile_sources(module, sources, includes + [sdl / "include"] + msvc_includes)
            link_dll(module, objects, dependencies, ["/nodefaultlib:libcpmt"])
        zlib_sources = cmake_sources(root, "avaris_zlib", "STATIC")
        zlib_objects = compile_sources("zlib", zlib_sources, [root / "src/zlib"] + msvc_includes, c_sources=True)
        launch = compile_sources("SDLLaunch", [root / "src/SDLLaunch/Src/SDLLaunch.cpp"], includes + msvc_includes)
        command = ["lld-link", "/machine:x86", "/subsystem:console", "/safeseh:no", "/nodefaultlib:libcpmt",
                   *libpaths, f"/out:{system / 'Avaris.exe'}", *(str(path) for path in launch + zlib_objects),
                   engine, core, *runtime]
        result = run_logged(command, system / "Avaris-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("Avaris link failed")
        shutil.copy2(sdl / "lib/x86/SDL3.dll", system / "SDL3.dll")
        for name in FFMPEG_DLLS:
            shutil.copy2(ffmpeg / "bin" / name, system / name)
        print("PASS: Avaris.exe")
        if arguments.editor:
            build_editor()
        fixed_test_objects = compile_sources("D3DFixedFunctionTests", [root / "tests/D3DFixedFunctionTests.cpp"], includes + msvc_includes)
        command = ["lld-link", "/machine:x86", "/subsystem:console", "/safeseh:no", "/nodefaultlib:libcpmt",
                   *libpaths, f"/out:{system / 'D3DFixedFunctionTests.exe'}", *(str(path) for path in fixed_test_objects),
                   str(system / "D3DDrv.lib"), engine, core, *runtime]
        result = run_logged(command, system / "D3DFixedFunctionTests-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("D3DFixedFunctionTests link failed")
        print("PASS: D3DFixedFunctionTests.exe")
    except RuntimeError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    if not arguments.run:
        print("PASS: complete Windows original-D3D8 diagnostic build; runtime comparison not requested")
        return 0
    prefix = (arguments.wine_prefix or output / "wine-prefix").resolve()
    result = stage_runtime(root, output, original, prefix, arguments.editor)
    if result:
        return result
    base_environment = dict(os.environ, WINEPREFIX=str(prefix), WINEARCH="win64", WINEDEBUG="-all",
                            WINEDEBUGGER="winedbg --auto", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
                            __GLX_VENDOR_LIBRARY_NAME="mesa")
    bounded = ["timeout", "--signal=TERM", "--kill-after=5s", "90s"]
    fixed_environment = dict(base_environment, DISPLAY="", WAYLAND_DISPLAY="")
    fixed_result = run_logged([*bounded, "wine", "./D3DFixedFunctionTests.exe"], output / "fixed-function-tests.log", system, fixed_environment)
    print(fixed_result.stdout, end="")
    if fixed_result.returncode:
        print("FAIL: production FVF declaration tests did not pass", file=sys.stderr)
        return fixed_result.returncode
    command = ["timeout", "--signal=TERM", "--kill-after=5s", "150s", "xvfb-run", "-a", "-s",
               "-screen 0 1280x720x24 -nolisten tcp", "env", "SDL_VIDEODRIVER=x11", "wine", "./Avaris.exe",
               "-INI=Default.ini", "-USERINI=User.ini", "-windowed", "-nosplash", "-LOG", "-nohomedir",
               f"-EXITFRAMES={arguments.frames}", f"-CAPTUREFRAME={arguments.capture_frame}", "-CAPTURE=../wine-frame.bmp", *arguments.game_arg]
    capture = output / "wine-frame.bmp"
    if capture.exists() or capture.is_symlink():
        capture.unlink()
    result = run_logged(command, output / "wine-run.log", system, base_environment)
    print(result.stdout[-40000:], end="")
    log = system / "Avaris.log"
    if log.exists():
        print(log.read_text(errors="replace")[-40000:], end="")
    if result.returncode:
        return result.returncode
    if not capture.is_file() or capture.stat().st_size <= 54:
        print(f"FAIL: the game exited without producing a fresh {capture}", file=sys.stderr)
        return 1
    print(f"PASS: fresh D3D8 screenshot captured at {capture}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

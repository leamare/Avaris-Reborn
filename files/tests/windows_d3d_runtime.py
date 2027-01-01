#!/usr/bin/env python3
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

from compile_windows_core import SOURCES as CORE_SOURCES, core_includes, core_source

sys.path.append(str(Path(__file__).resolve().parents[1] / "tools"))
from fetch_bullet import ensure_bullet
from fetch_pocketsphinx import ensure_pocketsphinx, pocketsphinx_sources
from fetch_webrtc import ensure_webrtc, webrtc_parts


def run_logged(command, log, cwd, environment=None):
    result = subprocess.run(command, cwd=cwd, env=environment, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    log.write_text(result.stdout, encoding="utf-8")
    return result


def launch_sources(root):
    return [root / "src/Launcher/Src/SDLLaunch.cpp", *sorted((root / "src/Debugger/Src").glob("*.cpp"))]


def editor_sources(root):
    return [*sorted((root / "src/Editor/App/Src").glob("*.cpp")), root / "src/Debugger/Src/DebugLink.cpp", root / "src/Commons/Src/OutlineFont.cpp"]


def cmake_sources(root, name, kind="SHARED"):
    text = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"add_library\(" + re.escape(name) + r" " + kind + r"\s*(.*?)\)\s*target_include_directories", text, re.S)
    if not match:
        raise RuntimeError(f"Cannot find the {name} source list")
    return [root / source for source in re.findall(r"(?:src|Original)/\S+\.(?:cpp|c)", match.group(1))]


FFMPEG_VERSION = "9.1"
FFMPEG_SHA256 = "1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433"
FFMPEG_DLLS = ("avcodec-63.dll", "avformat-63.dll", "avutil-61.dll", "swresample-7.dll", "swscale-10.dll")
FFMPEG_LIBRARIES = ("libavcodec.so.63", "libavformat.so.63", "libavutil.so.61", "libswresample.so.7", "libswscale.so.10")
OPENAL_VERSION = "1.25.2"
OPENAL_SHA256 = "67a0c4b800bd860c93c04f38caf8cbe4875f9c84700ac430efc451f70e265434"
MOVIE_SOURCES = ("src/Drivers/Video/Movie/Src/MoviePlayback.cpp", "src/Drivers/Video/Movie/Src/FFmpegMoviePlayer.cpp", "src/Drivers/Video/Movie/Src/FFmpegLoader.cpp")
SDL_MOVIE_SOURCES = (*MOVIE_SOURCES[1:], "src/Drivers/Audio/Xact/Src/XactFFmpeg.cpp")
AUDIO_SOURCES = ("src/Drivers/Audio/OpenAL/Src/ALAudio.cpp", "src/Drivers/Audio/OpenAL/Src/ALCueDistance.cpp",
                 "src/Drivers/Audio/OpenAL/Src/ALRoom.cpp", "src/Drivers/Audio/Xact/Src/XactAudio.cpp",
                 "src/Drivers/Audio/Xact/Src/XactSoundBank.cpp", "src/Drivers/Audio/Xact/Src/XactFFmpeg.cpp", "src/Drivers/Video/Movie/Src/FFmpegLoader.cpp", "src/Drivers/Audio/Voice/Src/VoiceShapes.cpp")


def build_shaders(root, output):
    directory = output / "shaders"
    directory.mkdir(parents=True, exist_ok=True)
    for command, log in ((["cmake", "-G", "Ninja", "-S", str(root / "cmake/shaders"), "-B", str(directory)], "configure.log"),
                         (["cmake", "--build", str(directory)], "build.log")):
        result = run_logged(command, directory / log, root)
        if result.returncode:
            print(result.stdout[-20000:], end="")
            raise RuntimeError("the shaders failed to compile")
    print("PASS: shaders")
    return directory


def api_headers(output):
    # The headers of Vulkan and OpenGL ES do not depend on the system, those beside them in /usr/include do.
    directory = output / "headers"
    directory.mkdir(parents=True, exist_ok=True)
    for name in ("GLES2", "GLES3", "KHR", "vulkan", "vk_video"):
        if not Path("/usr/include", name).is_dir():
            raise RuntimeError(f"/usr/include/{name} is missing")
        if not (directory / name).is_symlink():
            (directory / name).symlink_to(Path("/usr/include", name))
    return directory


def vulkan_library(output, objects):
    # The Vulkan SDK is not needed for its import library: it only names the functions that the objects call.
    result = subprocess.run(["llvm-nm", "--undefined-only", "--format=just-symbols", *map(str, objects)], capture_output=True, text=True, check=True)
    names = sorted(set(re.findall(r"^_(vk\w+@\d+)$", result.stdout, re.M)))
    definition = output / "objects/VulkanDrv/vulkan-1.def"
    definition.write_text("LIBRARY vulkan-1.dll\nEXPORTS\n" + "".join(f"    {name}\n" for name in names), encoding="utf-8")
    library = definition.with_suffix(".lib")
    subprocess.run(["llvm-dlltool", "-m", "i386", "-k", "-d", str(definition), "-l", str(library)], check=True)
    return library


def ffmpeg_source(root, tools):
    for tool in ("curl", "make", "sha256sum", *tools):
        if not shutil.which(tool):
            raise RuntimeError(f"{tool} is required to build FFmpeg")
    source_root = root / "build/dependencies/ffmpeg-src"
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
    return source


def install_ffmpeg(source, build, install, options, jobs, environment=None):
    build.mkdir(exist_ok=True)
    # The libraries keep the options of configure, so the place on this computer is not among them.
    configure = [os.path.relpath(source / "configure", build), "--prefix=/", *options, "--enable-shared", "--disable-static", "--disable-programs", "--disable-doc",
                 "--disable-avdevice", "--disable-avfilter", "--disable-network", "--disable-x86asm", "--disable-debug", "--disable-everything",
                 "--enable-demuxer=xmv", "--enable-decoder=wmv2,wmav2,adpcm_ima_wav,pcm_s16le", "--enable-protocol=file", "--enable-swscale"]
    for command, log in ((configure, "configure.log"), (["make", f"-j{max(1, jobs)}"], "make.log"), (["make", f"DESTDIR={install}", "install"], "install.log")):
        result = run_logged(command, build / log, build, environment)
        if result.returncode:
            raise RuntimeError(f"FFmpeg {command[0]} failed; see {build / log}")


def ensure_linux_ffmpeg(root, jobs, name="linux"):
    """Build the same minimal FFmpeg for the Linux package; returns the directory with its libraries."""
    dependencies = root / "build/dependencies"
    install = dependencies / f"ffmpeg-{name}"
    if not all((install / "lib" / name).exists() for name in FFMPEG_LIBRARIES):
        source = ffmpeg_source(root, ())
        install_ffmpeg(source, dependencies / f"ffmpeg-build-{name}", install, [f"--cc={os.environ.get('CC', 'gcc')}", "--disable-autodetect",
                       r"--extra-ldsoflags=-Wl,-rpath,\\\$\$\$\$ORIGIN"], jobs)
    return install / "lib"


def ensure_ffmpeg(root, msvc, jobs):
    """Build the minimal 32-bit FFmpeg (XMV demuxer, WMV2 video) the movies load at runtime."""
    dependencies = root / "build/dependencies"
    install = dependencies / "ffmpeg-x86"
    if all((install / "bin" / name).is_file() for name in FFMPEG_DLLS) and (install / "include/libavformat/avformat.h").is_file():
        return install
    source = ffmpeg_source(root, ("clang", "llvm-lib", "llvm-nm"))
    wrappers = source.parent / "wrap"
    wrappers.mkdir(exist_ok=True)
    for name, command in (("cl-x86", "clang-cl --target=i686-pc-windows-msvc"), ("link-x86", "lld-link /machine:x86"), ("lib.exe", "llvm-lib")):
        wrapper = wrappers / name
        wrapper.write_text(f'#!/bin/sh\nexec {command} "$@"\n', encoding="utf-8")
        wrapper.chmod(0o755)
    environment = dict(os.environ, PATH=f"{wrappers}:{os.environ['PATH']}", NM="llvm-nm",
                       INCLUDE=";".join(str(msvc / path) for path in ("crt/include", "sdk/include/ucrt", "sdk/include/um", "sdk/include/shared")),
                       LIB=";".join(str(msvc / path) for path in ("crt/lib/x86", "sdk/lib/ucrt/x86", "sdk/lib/um/x86")))
    environment.pop("AR", None)
    install_ffmpeg(source, dependencies / "ffmpeg-build-x86", install,
                   ["--target-os=win32", "--arch=x86", "--enable-cross-compile", "--toolchain=msvc", "--cc=cl-x86",
                    "--cxx=cl-x86", "--ld=link-x86", "--ar=llvm-lib", "--nm=llvm-nm", "--host-cc=clang"], jobs, environment)
    print(f"PASS: FFmpeg {FFMPEG_VERSION} x86 DLLs")
    return install


def ensure_openal(root):
    """Fetch the 32-bit OpenAL Soft of its authors; returns the directory with the DLL, import library, headers and license."""
    install = root / "build/dependencies/openal-soft-x86"
    if (install / "OpenAL32.dll").is_file():
        return install
    partial = install.with_name("openal-soft-x86.partial")
    shutil.rmtree(partial, ignore_errors=True)
    (partial / "include/AL").mkdir(parents=True)
    name = f"openal-soft-{OPENAL_VERSION}-bin"
    archive = partial / f"{name}.zip"
    subprocess.run(["curl", "-fsSL", "-o", str(archive),
                    f"https://github.com/kcat/openal-soft/releases/download/{OPENAL_VERSION}/{archive.name}"], check=True)
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != OPENAL_SHA256:
        raise RuntimeError(f"unexpected OpenAL Soft checksum {digest}")
    with zipfile.ZipFile(archive) as files:
        wanted = {"bin/Win32/soft_oal.dll": "OpenAL32.dll", "libs/Win32/OpenAL32.lib": "OpenAL32.lib", "COPYING": "COPYING.OpenAL-Soft"}
        wanted.update((f"include/AL/{header}", f"include/AL/{header}") for header in ("al.h", "alc.h", "alext.h", "efx.h"))
        for source, target in wanted.items():
            (partial / target).write_bytes(files.read(f"{name}/{source}"))
    archive.unlink()
    partial.rename(install)
    print(f"PASS: OpenAL Soft {OPENAL_VERSION} x86")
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


def editor_resources(root, path):
    """The icons, bitmaps and resource scripts of the editor. They belong to Epic Games and are not in the repository, the
    original source has them at the same places."""
    places = [path.resolve()] if path else [root.parent / "UnrealEd-Resources", root.parent / "Avaris-UC2004"]
    return next((place for place in places if (place / "UnrealEd/Src/res/UnrealEd.rc").is_file()), None)


def resource_script(source, headers, target):
    text = source.read_text(encoding="cp1252")
    text = re.sub(r'"([^"\n]*\.(?:bmp|ico|cur|avi))"', lambda match: f'"{windows_path(source.parent, match[1])}"', text, flags=re.I)
    # llvm-rc takes only unsigned 16-bit commands.
    header = (headers / "resource.h").read_text(encoding="cp1252") if (headers / "resource.h").is_file() else ""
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
        if entry.is_symlink() and entry.resolve() == source.resolve():
            # A link to the directory it is in has no end.
            continue
        if entry.is_dir():
            copy_files(entry, copy)
        elif copy.is_symlink() or not copy.exists():
            partial = target / (entry.name + ".partial")
            shutil.copy2(entry, partial)
            os.replace(partial, copy)


def windows_config(root):
    config = (root / "src/Game/Config/Default.ini").read_text(encoding="utf-8")
    return config.replace("RenderDevice=OpenGLDrv.OpenGLRenderDevice", "RenderDevice=D3D11Drv.D3D11RenderDevice", 1)


def link_content(source, target, is_directory=False):
    """Links target to source. A link may be left from other content, which can be gone by now."""
    if target.is_symlink() and os.readlink(target) != str(source):
        target.unlink()
    if not target.exists():
        target.symlink_to(source, target_is_directory=is_directory)


def stage_runtime(root, output, original, prefix, resources=None):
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
        if not (original / directory).is_dir():
            # The disc has no Music and TestMaps.
            continue
        if resources:
            # The editor saves here, and Wine deletes the file behind a link instead of the link.
            copy_files(original / directory, target)
        else:
            link_content(original / directory, target, True)
    # Content that was installed from the disc.
    if (original / "XboxTextures").is_dir():
        link_content(original / "XboxTextures", output / "XboxTextures", True)
    for directory in ("Fonts", "GUIRes", "Help", "Movies", "SoundData", "Startup"):
        target = output / directory
        if (original / directory).is_dir():
            link_content(original / directory, target, True)
    for source in (original / "System").iterdir():
        # The packages of the menus are compiled, installed content has older ones.
        if source.is_file() and source.suffix.lower() in (".u", ".ini") and not source.name.startswith("UCRevived"):
            target = system / source.name
            if resources and target.is_symlink():
                target.unlink()
            if not resources and source.suffix.lower() == ".u":
                link_content(source, target)
            elif not target.exists():
                shutil.copy2(source, target)
    for directory in ("Localization", "LIPSincData"):
        target = system / directory
        if (original / "System" / directory).is_dir():
            link_content(original / "System" / directory, target, True)
    if not default_existed:
        config = windows_config(root).replace("FirstRun=0", "FirstRun=2226", 1).replace("StartupFullscreen=True", "StartupFullscreen=False")
        (system / "Default.ini").write_text(config, encoding="utf-8")
    else:
        # From before the Windows build had sound.
        config = (system / "Default.ini").read_text(encoding="utf-8")
        if "AudioDevice=Engine.NullAudioDevice" in config:
            config = config.replace("AudioDevice=Engine.NullAudioDevice", "AudioDevice=ALAudio.ALAudioSubsystem")
            (system / "Default.ini").write_text(config, encoding="utf-8")
    if not user_existed:
        shutil.copy2(root / "src/Game/Config/DefUser.ini", system / "DefUser.ini")
    if not user_existed or "[Engine.Input]" not in (system / "User.ini").read_text(encoding="utf-8", errors="replace"):
        write_user_ini(system)
    if resources:
        # The editor puts viewports into its own windows, which only the original client can do.
        config = None
        if not (system / "Editor.ini").exists():
            config = (system / "Default.ini").read_text(encoding="utf-8")
            config = config.replace("ViewportManager=SDLDrv.SDLClient", "ViewportManager=WinDrv.WindowsClient")
            config = config.replace("AudioDevice=ALAudio.ALAudioSubsystem", "AudioDevice=Engine.NullAudioDevice")
        elif "D3DDrv.D3DRenderDevice" in (system / "Editor.ini").read_text(encoding="utf-8"):
            # From before the editor used this renderer.
            config = (system / "Editor.ini").read_text(encoding="utf-8")
        if config:
            config = re.sub(r"(?m)^RenderDevice=.*$", "RenderDevice=D3D11Drv.D3D11RenderDevice", config)
            # Its views show things as they are.
            config = re.sub(r"(?ms)^\[(?:D3DDrv\.D3DRenderDevice|D3D11Drv\.D3D11RenderDevice)\]\n.*?(?=^\[|\Z)", "", config)
            config = config.rstrip("\n") + ("\n\n[D3D11Drv.D3D11RenderDevice]\nAntiAliasing=0\nAmbientOcclusion=0\nRenderScale=100\nUpscaling=0\n"
                                           "SurfaceDetail=0\nGlow=0\nSceneContrast=0\n")
            (system / "Editor.ini").write_text(config, encoding="utf-8")
        if not (system / "UnrealEd.ini").exists():
            shutil.copy2(root / "src/Editor/Config/DefUnrealEd.ini", system / "UnrealEd.ini")
        else:
            layout = (system / "UnrealEd.ini").read_text(encoding="latin-1")
            if "D3DDrv.D3DRenderDevice" in layout:
                (system / "UnrealEd.ini").write_text(layout.replace("D3DDrv.D3DRenderDevice", "D3D11Drv.D3D11RenderDevice"), encoding="latin-1")
        if (system / "EdSplash.bmp").is_symlink() or not (system / "EdSplash.bmp").exists():
            (system / "EdSplash.bmp").unlink(missing_ok=True)
            shutil.copy2(resources / "System/EdSplash.bmp", system / "EdSplash.bmp")
        copy_files(resources / "System/EditorRes", system / "EditorRes")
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
    parser = argparse.ArgumentParser(description="Build and optionally run the Windows version")
    parser.add_argument("output", type=Path, help="ignored object, DLL, runtime and log directory")
    parser.add_argument("--assets", type=Path, help="read-only supplied UC2 source/assets tree")
    parser.add_argument("--run", action="store_true", help="run a real graphical Wine capture after building")
    parser.add_argument("--link-only", action="store_true", help="reuse previously compiled objects from this output directory")
    parser.add_argument("--stage-only", action="store_true", help="stage existing build outputs and Wine without compiling or launching")
    parser.add_argument("--editor", action="store_true", help="also build UnrealEd.exe, its DLLs and UCC.exe")
    parser.add_argument("--no-bullet", dest="bullet", action="store_false", help="without rigid bodies for actors with PHYS_Karma, which are made with Bullet")
    parser.add_argument("--editor-resources", type=Path, help="directory with the resources of UnrealEd")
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
    resources = editor_resources(root, arguments.editor_resources) if arguments.editor else None
    if arguments.editor and not resources:
        print("FAIL: the resources of UnrealEd are missing, put them into ../UnrealEd-Resources or pass --editor-resources", file=sys.stderr)
        return 1
    if arguments.stage_only:
        original = arguments.assets.resolve() if arguments.assets else root.parent / "Avaris-UC2004"
        if not (original / "System/Core.u").is_file():
            print("FAIL: --stage-only requires the supplied UC2 assets", file=sys.stderr)
            return 1
        prefix = (arguments.wine_prefix or output / "wine-prefix").resolve()
        result = stage_runtime(root, output, original, prefix, resources)
        if result:
            return result
        print(f"PASS: staged Windows runtime at {output / 'System'}")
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
    if arguments.run and (not arguments.assets or not (original / "System/Core.u").is_file()):
        print("FAIL: --run requires --assets pointing to the supplied UC2 tree", file=sys.stderr)
        return 1
    output.mkdir(parents=True, exist_ok=True)
    system = output / "System"
    system.mkdir(exist_ok=True)
    includes = [path for kind in ("Inc", "Src") for base, pattern in (("src", "**/"), ("Original", "*/"))
                for path in sorted((root / base).glob(pattern + kind)) if path.is_dir()]
    includes += [root / "src/ThirdParty" / name for name in ("zlib", "bcdec", "stb")]
    msvc_includes = [msvc / "crt/include", msvc / "sdk/include/ucrt", msvc / "sdk/include/um", msvc / "sdk/include/shared"]
    common = [tools["clang-cl"], "--target=i686-pc-windows-msvc", "/nologo", "/c", "/std:c++17", "/MD", "/EHsc", "/GR-",
              "/D__ptr64=", "/D__ptr32=", "/DPOINTER_64=", "/DPOINTER_32=",
              "/D_CRT_SECURE_NO_WARNINGS", "/D_WIN32_IE=0x0200",
              f"/clang:-fmacro-prefix-map={root}/=",
              # The original code takes the address of items that may not be there and compares it with NULL.
              "/clang:-fno-delete-null-pointer-checks"]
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
                command = [item for item in command if item not in ("/D__ptr64=", "/D__ptr32=", "/DPOINTER_64=", "/DPOINTER_32=")]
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
        directory = output / "objects" / module
        directory.mkdir(parents=True, exist_ok=True)
        source, headers = resources / relative, (root / "Original" / relative).parent
        script = directory / source.name
        resource_script(source, headers, script)
        result = run_logged(["llvm-rc", "/nologo", "/C", "1252", f"/I{headers}", *(f"/I{path}" for path in msvc_includes),
                             f"/FO{script.with_suffix('.res')}", str(script)], directory / "resources.log", root)
        if result.returncode:
            print(result.stdout[-20000:], end="")
            raise RuntimeError(f"{module} resources failed")
        return script.with_suffix(".res")

    def build_editor():
        library = lambda name: str(system / f"{name}.lib")
        base = [library("Engine"), library("Core")]
        def sources(module):
            return sorted((root / "Original" / module / "Src").glob("*.cpp"))
        window = compile_sources("Window", sources("Window"), includes + msvc_includes)
        window.append(compile_resources("Window", "Window/Src/Res/WindowRes.rc"))
        link_dll("Window", window, [*base, "comctl32.lib", "comdlg32.lib"], ["/nodefaultlib:libcpmt"])
        windrv = compile_sources("WinDrv", sources("WinDrv"), includes + msvc_includes)
        windrv.append(compile_resources("WinDrv", "WinDrv/Src/Res/WinDrvRes.rc"))
        link_dll("WinDrv", windrv, [library("Window"), *base, "imm32.lib"],
                 ["/nodefaultlib:libcpmt", "dinput8.lib", "dxguid.lib"])
        link_dll("UWeb", compile_sources("UWeb", cmake_sources(root, "UWeb"), includes + msvc_includes),
                 [library("IpDrv"), *base], ["/nodefaultlib:libcpmt"])
        compiler = compile_sources("ScriptCompiler", cmake_sources(root, "ScriptCompiler", "STATIC"), includes + msvc_includes)
        link_dll("Editor", compile_sources("Editor", cmake_sources(root, "Editor"), includes + msvc_includes) + compiler, base, ["/nodefaultlib:libcpmt"])
        editor = compile_sources("UnrealEd", sources("UnrealEd"), includes + msvc_includes)
        editor.append(compile_resources("UnrealEd", "UnrealEd/Src/res/UnrealEd.rc"))
        link_exe("UnrealEd", editor, [library("Editor"), library("Window"), *base, "comctl32.lib", "comdlg32.lib"], "windows")
        # The editor that replaces it. Linked later because both make an UnrealEd.lib.
        tools_objects = compile_sources("EditorTools", cmake_sources(root, "UnrealEd"), includes + [root / "src/Debugger/Inc"] + msvc_includes, package="UnrealEd")
        link_dll("UnrealEd", tools_objects, [library("Editor"), *base], ["/nodefaultlib:libcpmt"])
        imgui = root / "src/ThirdParty/imgui"
        no_sse = ("/DIMGUI_DISABLE_SSE",)  # The headers of MSVC declare these functions, but clang does not have them built in there.
        app = compile_sources("AvarisEditor", editor_sources(root),
                              [pictures, *includes, root / "src/Debugger/Inc", root / "src/Commons/Inc", imgui, sdl / "include"] + msvc_includes, extra_flags=no_sse)
        app += compile_sources("imgui", cmake_sources(root, "avaris_imgui", "STATIC"), [imgui, sdl / "include"] + msvc_includes, package="AvarisEditor", extra_flags=no_sse)
        app.append(launch[-1])
        link_exe("AvarisEditor", app, [library("UnrealEd"), library("Editor"), library("SDLDrv"), *base, str(sdl / "lib/x86/SDL3.lib"),
                                       "/entry:mainCRTStartup"], "windows")
        ucc = compile_sources("UCC", [root / "src/Editor/UCC/Src/UCC.cpp"], includes + msvc_includes)
        link_exe("UCC", ucc + compiler, base, "console")

    try:
        core_paths = [*core_includes(root), Path("/usr/include/wine/windows"), Path("/usr/include/wine/msvcrt")]
        core_objects = compile_sources("Core", [core_source(root, source) for source in CORE_SOURCES], core_paths, core=True)
        zlib_sources = cmake_sources(root, "avaris_zlib", "STATIC")
        zlib_objects = compile_sources("zlib", zlib_sources, [root / "src/ThirdParty/zlib"] + msvc_includes, c_sources=True)
        core_link = ["lld-link", "/dll", "/machine:x86", "/safeseh:no", *libpaths,
                     f"/out:{system / 'Core.dll'}", f"/map:{system / 'Core.map'}",
                     *(str(path) for path in core_objects + zlib_objects), "msvcrt.lib", "libcpmt.lib", "oldnames.lib",
                     "clang_rt.builtins-i386.lib", "ucrt.lib", "kernel32.lib", "user32.lib", "advapi32.lib",
                     "winmm.lib", "ws2_32.lib", "shell32.lib", "ole32.lib"]
        result = run_logged(core_link, system / "Core-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("Core link failed")
        print("PASS: Core.dll")
        engine = str(system / "Engine.lib")
        core = str(system / "Core.lib")
        breaking, meshes = root / "src/ThirdParty/libunibreak", root / "src/ThirdParty/meshoptimizer"
        engine_sources, engine_flags = cmake_sources(root, "Engine"), ()
        # Tells run-windows.sh that Engine.dll contains Bullet. A build that fails must not leave such a file without the mark.
        with_bullet = output / "objects/with-bullet"
        if arguments.bullet or with_bullet.is_file():
            (system / "Engine.dll").unlink(missing_ok=True)
        with_bullet.unlink(missing_ok=True)
        if arguments.bullet:
            bullet = ensure_bullet(root / "build/dependencies")
            engine_sources.append(root / "src/Drivers/Physics/Src/RigidPhysics.cpp")
            engine_flags = ("/DWITH_BULLET=1", f"/I{root / 'src/Drivers/Physics/Inc'}")
        engine_objects = compile_sources("Engine", engine_sources, includes + [breaking, meshes] + msvc_includes, extra_flags=engine_flags)
        if arguments.bullet:
            engine_objects += compile_sources("Bullet", [root / "src/Drivers/Physics/Src/BulletWorld.cpp", bullet / "btLinearMathAll.cpp",
                                                         bullet / "btBulletCollisionAll.cpp", bullet / "btBulletDynamicsAll.cpp"],
                                              [root / "src/Drivers/Physics/Inc", bullet] + msvc_includes, package="Engine")
        engine_objects += compile_sources("libunibreak", cmake_sources(root, "avaris_unibreak", "STATIC"), msvc_includes, package="Engine", c_sources=True)
        engine_objects += compile_sources("meshoptimizer", cmake_sources(root, "avaris_meshoptimizer", "STATIC"), msvc_includes, package="Engine")
        link_dll("Engine", engine_objects, [core], ["/nodefaultlib:libcpmt"])
        if arguments.bullet:
            with_bullet.touch()
        ffmpeg = ensure_ffmpeg(root, msvc, arguments.jobs)
        modules = [("IpDrv", [engine, core]), ("UnrealGame", [engine, core]),
                   ("UCGameplay", [str(system / "UnrealGame.lib"), engine, core]),
                   ("UCElements", [engine, core]),
                   ("GUI", [str(system / "UCGameplay.lib"), str(system / "UnrealGame.lib"), str(system / "IpDrv.lib"), engine, core]),
                   ("SDLDrv", [engine, core, str(sdl / "lib/x86/SDL3.lib")])]
        webrtc = ensure_webrtc(root / "build/dependencies")
        # clang does not know the instructions for AES that the headers of MSVC declare.
        (output / "objects/mbedtls").mkdir(parents=True, exist_ok=True)
        (output / "objects/mbedtls/without_aesni.h").write_text("#undef MBEDTLS_AESNI_C\n", encoding="utf-8")
        peers = {}
        for name, sources, part_includes, definitions in webrtc_parts(webrtc):
            in_c = sources[0].suffix == ".c"
            # The headers of Windows need what the original code must not have.
            if name == "mbedtls":
                part_includes = [output / "objects/mbedtls", *part_includes]
                definitions = [*definitions, "MBEDTLS_USER_CONFIG_FILE=<without_aesni.h>"]
            peers[name] = compile_sources(name, sources, part_includes + msvc_includes, core=True, package="IpDrv", c_sources=in_c,
                                          extra_flags=("/U_WIN32_IE", "/w", *(() if in_c else ("/GR",)), *(f"/D{item}" for item in definitions)))
        peer_libraries = ["ws2_32.lib", "iphlpapi.lib", "bcrypt.lib"]
        for module, dependencies in modules:
            sources = cmake_sources(root, module)
            objects = compile_sources(module, sources, includes + [sdl / "include"] + ([webrtc / "libdatachannel/include", webrtc / "mbedtls/include"] if module == "IpDrv" else []) + msvc_includes,
                                      extra_flags=("/DRTC_STATIC", "/DMBEDTLS_SSL_DTLS_SRTP", "/DRTC_ENABLE_WEBSOCKET=0", "/DRTC_ENABLE_MEDIA=0") if module == "IpDrv" else ())
            if module == "IpDrv":
                objects += [item for part in peers.values() for item in part]
                dependencies = [*dependencies, *peer_libraries]
            if module == "SDLDrv":
                objects += compile_sources("SDLMovie", [root / source for source in SDL_MOVIE_SOURCES],
                                           includes + [ffmpeg / "include"] + msvc_includes, package="SDLDrv", extra_flags=("/std:c++17",))
            link_dll(module, objects, dependencies, ["/nodefaultlib:libcpmt"])
        openal = ensure_openal(root)
        speech = ensure_pocketsphinx(root / "build/dependencies")
        speech_includes = [root / "src/ThirdParty/pocketsphinx", speech / "include"]
        audio = compile_sources("ALAudio", [root / source for source in AUDIO_SOURCES],
                                includes + [openal / "include", ffmpeg / "include"] + speech_includes + msvc_includes,
                                extra_flags=("/std:c++17", "/DWITH_POCKETSPHINX"))
        audio += compile_sources("PocketSphinx", pocketsphinx_sources(speech), [*speech_includes, speech / "src"] + msvc_includes,
                                 package="ALAudio", c_sources=True, extra_flags=("/DHAVE_CONFIG_H",))
        link_dll("ALAudio", audio, [engine, core, str(openal / "OpenAL32.lib")], ["/nodefaultlib:libcpmt"])
        shutil.copy2(openal / "OpenAL32.dll", system / "OpenAL32.dll")
        shutil.copytree(speech / "model", system / "Speech", dirs_exist_ok=True)
        shutil.copy2(root / "src/Engine/World/Config/Mouths.ini", system / "Speech/Mouths.ini")
        shaders = build_shaders(root, output)
        headers = api_headers(output)
        renderer_includes = [root / "src/Drivers/Video/Vulkan/Inc", root / "src/Drivers/Video/OpenGL/Inc", root / "src/Drivers/Video/D3D11/Inc", *includes, shaders, headers,
                             root / "src/ThirdParty/FidelityFX/include", sdl / "include", ffmpeg / "include"] + msvc_includes
        movie = [root / source for source in MOVIE_SOURCES]
        cpp17 = ("/std:c++17",)
        fsr = root / "src/ThirdParty/FidelityFX/src"
        upscaler = compile_sources("FidelityFX", cmake_sources(root, "avaris_fsr", "STATIC"),
                                   [root / "src/ThirdParty/FidelityFX/include", fsr / "shared", fsr / "components/fsr3upscaler"] + msvc_includes,
                                   extra_flags=(*cpp17, f"/FI{root / 'src/ThirdParty/FidelityFX/Portability.h'}"))
        for module, sources in (("VulkanDrv", [*sorted((root / "src/Drivers/Video/Vulkan/Src").glob("*.cpp")), root / "src/Drivers/Video/Common/Src/TextureUpscale.cpp"]),
                                ("OpenGLDrv", [*sorted((root / "src/Drivers/Video/OpenGL/Src").glob("*.cpp")), root / "src/Drivers/Video/Common/Src/TextureUpscale.cpp"]),
                                ("D3D11Drv", [*sorted((root / "src/Drivers/Video/D3D11/Src").glob("*.cpp")), root / "src/Drivers/Video/Common/Src/TextureUpscale.cpp"])):
            objects = compile_sources(module, sources + movie, renderer_includes, extra_flags=cpp17)
            dependencies = [engine, core, str(sdl / "lib/x86/SDL3.lib")]
            if module != "OpenGLDrv":
                objects += upscaler
            if module == "VulkanDrv":
                dependencies.append(str(vulkan_library(output, objects)))
            if module == "D3D11Drv":
                dependencies += ["d3d11.lib", "dxgi.lib"]
            link_dll(module, objects, dependencies, ["/nodefaultlib:libcpmt"])
        pictures = output / "objects/Setup"
        pictures.mkdir(parents=True, exist_ok=True)
        for array, name in (("MichromaTtf", "Michroma-Regular.ttf"), ("TekturTtf", "Tektur-SemiBold.ttf"), ("TablerIconsTtf", "TablerIcons.ttf"), ("JetBrainsMonoTtf", "JetBrainsMono.ttf"), ("LogoPng", "Logo.png")):
            subprocess.run(["xxd", "-i", "-n", array, str(root / "src/Assets" / name), str(pictures / f"{array[:-3]}.h")], check=True)
        setup = compile_sources("Setup", cmake_sources(root, "avaris_setup", "STATIC"),
                                [pictures, root / "src/Commons/Inc", root / "src/ThirdParty/zlib", sdl / "include"] + msvc_includes, extra_flags=cpp17)
        launch = compile_sources("SDLLaunch", launch_sources(root), includes + [root / "src/Debugger/Inc", sdl / "include"] + msvc_includes,
                                 extra_flags=cpp17)
        launch += compile_sources("Rendezvous", [root / "src/Rendezvous/Src/Rendezvous.cpp"], [root / "src/Rendezvous/Inc", webrtc / "libjuice/include"] + msvc_includes,
                                  core=True, package="Avaris", extra_flags=("/U_WIN32_IE", "/DNOMINMAX", "/DJUICE_STATIC"))
        launch.append(output / "objects/SDLLaunch/Avaris.res")
        result = run_logged(["llvm-rc", "/nologo", f"/FO{launch[-1]}", "Avaris.rc"], launch[-1].with_suffix(".log"), root / "src/Assets")
        if result.returncode:
            print(result.stdout[-20000:], end="")
            raise RuntimeError("SDLLaunch resources failed")
        command = ["lld-link", "/machine:x86", "/subsystem:console", "/safeseh:no", "/nodefaultlib:libcpmt",
                   *libpaths, f"/out:{system / 'Avaris.exe'}", *(str(path) for path in launch + setup + zlib_objects + peers["juice"]), *peer_libraries,
                   str(sdl / "lib/x86/SDL3.lib"), engine, core, *runtime]
        result = run_logged(command, system / "Avaris-link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("Avaris link failed")
        shutil.copy2(sdl / "lib/x86/SDL3.dll", system / "SDL3.dll")
        for name in FFMPEG_DLLS:
            shutil.copy2(ffmpeg / "bin" / name, system / name)
        print("PASS: Avaris.exe")
        # It tells about a missing Visual C++ runtime, so it must not need that itself.
        starter = compile_sources("Starter", [root / "src/Launcher/Src/Starter.cpp"], msvc_includes, extra_flags=("/MT",))
        command = ["lld-link", "/machine:x86", "/subsystem:windows", "/safeseh:no", *libpaths, f"/out:{output / 'Avaris.exe'}",
                   str(starter[0]), str(launch[-1]), "libcmt.lib", "libvcruntime.lib", "libucrt.lib", "libcpmt.lib", "kernel32.lib", "user32.lib"]
        result = run_logged(command, output / "objects/Starter/link.log", root)
        if result.returncode:
            print(result.stdout[-40000:], end="")
            raise RuntimeError("the starter failed to link")
        print("PASS: the starter")
        if arguments.editor:
            build_editor()
    except RuntimeError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    if not arguments.run:
        print("PASS: complete Windows build")
        return 0
    prefix = (arguments.wine_prefix or output / "wine-prefix").resolve()
    result = stage_runtime(root, output, original, prefix, resources)
    if result:
        return result
    base_environment = dict(os.environ, WINEPREFIX=str(prefix), WINEARCH="win64", WINEDEBUG="-all",
                            WINEDEBUGGER="winedbg --auto", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe",
                            __GLX_VENDOR_LIBRARY_NAME="mesa")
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
    print(f"PASS: fresh screenshot captured at {capture}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

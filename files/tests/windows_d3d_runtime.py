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


def stage_runtime(root, output, original, prefix):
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
    for directory in ("Animations", "Fonts", "GUIRes", "Help", "KarmaData", "Maps", "Movies", "Music", "ShaderData",
                      "SoundData", "Sounds", "StaticMeshes", "TestMaps", "Textures"):
        target = output / directory
        if not target.exists():
            target.symlink_to(original / directory, target_is_directory=True)
    for source in (original / "System").iterdir():
        if source.is_file() and source.suffix.lower() in (".u", ".ini"):
            target = system / source.name
            if not target.exists():
                if source.suffix.lower() == ".ini":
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
        (system / "User.ini").write_text("[Engine.PlayerController]\nbDebugMenu=False\n", encoding="utf-8")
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
        result = stage_runtime(root, output, original, prefix)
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

    def compile_sources(module, sources, extra_includes, core=False, c_sources=False):
        directory = output / "objects" / module
        directory.mkdir(parents=True, exist_ok=True)
        definitions = [f"/D{module.upper()}_API=DLL_EXPORT", f"/DGPackage=GPackage{module}", f"/DThisPackage={module}"]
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
        d3d_objects = compile_sources("D3DDrv", sorted((root / "src/D3DDrv/Src").glob("*.cpp")), includes + msvc_includes)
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
        print("PASS: Avaris.exe")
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
    result = stage_runtime(root, output, original, prefix)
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

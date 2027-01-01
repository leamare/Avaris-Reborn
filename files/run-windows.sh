#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
runtime_dir="${AVARIS_WINDOWS_BUILD_DIR:-$root/build/windows}"
# What unpack-disc.sh has made, else the original data next to the repository.
content="$root/assets/content"
[[ -f "$content/System/Core.u" ]] || content="$root/../Avaris-UC2004"
assets_dir="${AVARIS_ASSETS_DIR:-$content}"
jobs="${AVARIS_WINDOWS_JOBS:-2}"
build=0
build_only=0
editor=0
bullet=1

usage() {
	cat <<'EOF'
Usage: ./run-windows.sh [--build] [--build-only] [--editor] [--no-bullet] [--assets PATH] [--runtime PATH] [-- GAME_ARGS...]

  --build         Rebuild the 32-bit Windows game before launching.
  --build-only    Build what is out of date and do not launch.
  --editor        Build and open UnrealEd instead of the game; it works on a copy
                  of the content (2 to 3.5 GB) in the runtime directory. Needs
                  the resources of UnrealEd in ../UnrealEd-Resources.
  --no-bullet     Build without rigid bodies (Bullet) for actors with PHYS_Karma.
  --assets PATH   Directory with the content of the game (default: assets/content
                  if unpack-disc.sh has made it, else ../Avaris-UC2004).
  --runtime PATH  Windows build/runtime directory (default: build/windows).
  --help          Show this help.

Environment overrides: AVARIS_WINDOWS_BUILD_DIR, AVARIS_ASSETS_DIR,
AVARIS_WINDOWS_JOBS, AVARIS_EDITOR_RESOURCES, WINEPREFIX, SDL_VIDEODRIVER.
EOF
}

while (($#)); do
	case "$1" in
		--build)
			build=1
			shift
			;;
		--build-only)
			build_only=1
			shift
			;;
		--editor)
			editor=1
			shift
			;;
		--no-bullet)
			bullet=0
			shift
			;;
		--assets)
			(($# >= 2)) || { printf '%s\n' '--assets requires a path' >&2; exit 2; }
			assets_dir="$2"
			shift 2
			;;
		--runtime)
			(($# >= 2)) || { printf '%s\n' '--runtime requires a path' >&2; exit 2; }
			runtime_dir="$2"
			shift 2
			;;
		--help|-h)
			usage
			exit 0
			;;
		--)
			shift
			break
			;;
		*)
			break
			;;
	esac
done

runtime_dir="$(realpath -m -- "$runtime_dir")"
if [[ -f "$assets_dir/Core.u" && ! -d "$assets_dir/System" ]]; then
	assets_dir="$(dirname -- "$assets_dir")"
fi
assets_dir="$(realpath -m -- "$assets_dir")"
if [[ ! -f "$assets_dir/System/Core.u" ]]; then
	printf 'No assets found at %s/System/Core.u\n' "$assets_dir" >&2
	exit 1
fi

wine_prefix="$(realpath -m -- "${WINEPREFIX:-$runtime_dir/wine-prefix}")"
runner=(python3 "$root/tests/windows_d3d_runtime.py" "$runtime_dir"
	--assets "$assets_dir"
	--wine-prefix "$wine_prefix" --jobs "$jobs")
((!editor)) || runner+=(--editor)
((bullet)) || runner+=(--no-bullet)
[[ -z "${AVARIS_EDITOR_RESOURCES:-}" ]] || runner+=(--editor-resources "$AVARIS_EDITOR_RESOURCES")
outputs_missing() {
	python3 - "$root" "$runtime_dir" "$editor" <<'PY'
import sys
from pathlib import Path

root = Path(sys.argv[1])
runtime = Path(sys.argv[2])
editor = sys.argv[3] == "1"
sys.path.insert(0, str(root / "tests"))
from windows_d3d_runtime import cmake_sources, AUDIO_SOURCES, FFMPEG_DLLS, MOVIE_SOURCES, SDL_MOVIE_SOURCES
from compile_windows_core import SOURCES as CORE_SOURCES, core_source

modules = [
    ("Core", [core_source(root, name) for name in CORE_SOURCES]),
    ("Engine", cmake_sources(root, "Engine")),
    ("IpDrv", cmake_sources(root, "IpDrv")),
    ("UnrealGame", cmake_sources(root, "UnrealGame")),
    ("UCGameplay", cmake_sources(root, "UCGameplay")),
    ("UCElements", cmake_sources(root, "UCElements")),
    ("GUI", cmake_sources(root, "GUI")),
    ("SDLDrv", cmake_sources(root, "SDLDrv")),
    ("ALAudio", [root / source for source in AUDIO_SOURCES]),
    ("SDLMovie", [root / source for source in SDL_MOVIE_SOURCES]),
    ("VulkanDrv", [*sorted((root / "src/Drivers/Video/Vulkan/Src").glob("*.cpp")), *(root / source for source in MOVIE_SOURCES)]),
    ("FidelityFX", cmake_sources(root, "avaris_fsr", "STATIC")),
    ("OpenGLDrv", [*sorted((root / "src/Drivers/Video/OpenGL/Src").glob("*.cpp")), root / "src/Drivers/Video/Common/Src/TextureUpscale.cpp",
                   *(root / source for source in MOVIE_SOURCES)]),
    ("D3D11Drv", [*sorted((root / "src/Drivers/Video/D3D11/Src").glob("*.cpp")), root / "src/Drivers/Video/Common/Src/TextureUpscale.cpp",
                  *(root / source for source in MOVIE_SOURCES)]),
    ("zlib", cmake_sources(root, "avaris_zlib", "STATIC")),
    ("Setup", cmake_sources(root, "avaris_setup", "STATIC")),
    ("SDLLaunch", [root / "src/Launcher/Src/SDLLaunch.cpp"]),
    ("Starter", [root / "src/Launcher/Src/Starter.cpp"]),
]
names = ["Avaris.exe", "Core.dll", "Engine.dll", "IpDrv.dll", "UnrealGame.dll",
         "UCGameplay.dll", "UCElements.dll", "GUI.dll", "SDLDrv.dll", "VulkanDrv.dll", "OpenGLDrv.dll", "D3D11Drv.dll", "ALAudio.dll", "OpenAL32.dll", "SDL3.dll", *FFMPEG_DLLS]
if editor:
    modules += [(name, sorted((root / "Original" / name / "Src").glob("*.cpp"))) for name in ("Window", "WinDrv", "UnrealEd")]
    modules += [("UWeb", cmake_sources(root, "UWeb")), ("Editor", cmake_sources(root, "Editor")),
                ("EditorTools", cmake_sources(root, "UnrealEd")), ("imgui", cmake_sources(root, "avaris_imgui", "STATIC")),
                ("AvarisEditor", sorted((root / "src/Editor/App/Src").glob("*.cpp"))),
                ("ScriptCompiler", cmake_sources(root, "ScriptCompiler", "STATIC")),
                ("UCC", [root / "src/Editor/UCC/Src/UCC.cpp"])]
    names += ["Window.dll", "WinDrv.dll", "UWeb.dll", "Editor.dll", "UnrealEd.exe", "UnrealEd.dll", "AvarisEditor.exe", "UCC.exe"]
missing = []
objects = []
for module, sources in modules:
    for source in sources:
        path = runtime / "objects" / module / f"{source.stem}.obj"
        if not path.is_file() or path.stat().st_mtime < source.stat().st_mtime:
            missing.append(path)
        else:
            objects.append(path)
headers = [path for pattern in ("src/**/Inc/*.h", "src/**/Src/*.h", "src/**/Src/*.inc", "src/ThirdParty/*/*.h", "Original/*/Inc/*.h", "Original/*/Src/*.h", "src/**/Shaders/*", "cmake/*.cmake") for path in root.glob(pattern)]
newest_header = max((path.stat().st_mtime for path in headers), default=0)
if objects and min(path.stat().st_mtime for path in objects) < newest_header:
    missing.append(runtime / "objects")
for name in ["../Avaris.exe", "Speech/Mouths.ini", "Speech/phones.lm.bin", *names]:
    path = runtime / "System" / name
    if not path.is_file():
        missing.append(path)
for path in missing:
    print(f"Missing or stale Windows build output: {path}", file=sys.stderr)
sys.exit(1 if missing else 0)
PY
}

# An engine with the other choice of --no-bullet is rebuilt.
built_bullet=0
[[ ! -f "$runtime_dir/objects/with-bullet" ]] || built_bullet=1
if ((build || bullet != built_bullet)) || ! outputs_missing; then
	"${runner[@]}"
fi
((!build_only)) || exit 0
"${runner[@]}" --stage-only
"$root/build-scripts.sh" "$assets_dir" "$runtime_dir/System"

export WINEPREFIX="$wine_prefix"
export WINEARCH="${WINEARCH:-win64}"
export WINEDEBUG="${WINEDEBUG:--all}"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-x11}"
export LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
export GALLIUM_DRIVER="${GALLIUM_DRIVER:-llvmpipe}"
export __GLX_VENDOR_LIBRARY_NAME="${__GLX_VENDOR_LIBRARY_NAME:-mesa}"
cd "$runtime_dir/System"
if ((editor)); then
	exec wine ./UnrealEd.exe -INI=Editor.ini -USERINI=User.ini -nohomedir "$@"
fi
leading=()
if (($#)) && [[ "$1" == "-SERVER" ]]; then
	leading+=("$1")
	shift
fi
if (($#)) && [[ "$1" != -* ]]; then
	leading+=("$1")
	shift
fi
exec wine ./Avaris.exe "${leading[@]}" "$@"

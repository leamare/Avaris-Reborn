#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
runtime_dir="${AVARIS_WINDOWS_BUILD_DIR:-$root/build/windows}"
assets_dir="${AVARIS_ASSETS_DIR:-$root/../Avaris-UC2004}"
jobs="${AVARIS_WINDOWS_JOBS:-2}"
build=0
editor=0

usage() {
	cat <<'EOF'
Usage: ./run-windows.sh [--build] [--editor] [--assets PATH] [--runtime PATH] [-- GAME_ARGS...]

  --build         Rebuild the 32-bit Windows original-D3D8 game before launching.
  --editor        Build and open UnrealEd instead of the game; it works on a copy
                  of the content (3.5 GB) in the runtime directory.
  --assets PATH   Asset root containing System and DirectX8/Lib.
  --runtime PATH  Windows build/runtime directory (default: build/windows).
  --help          Show this help.

Environment overrides: AVARIS_WINDOWS_BUILD_DIR, AVARIS_ASSETS_DIR,
AVARIS_WINDOWS_JOBS, WINEPREFIX, SDL_VIDEODRIVER.
EOF
}

while (($#)); do
	case "$1" in
		--build)
			build=1
			shift
			;;
		--editor)
			editor=1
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
if [[ ! -f "$assets_dir/DirectX8/Lib/d3d8.lib" ]]; then
	printf 'No DirectX 8 SDK import library found at %s/DirectX8/Lib/d3d8.lib\n' "$assets_dir" >&2
	exit 1
fi

wine_prefix="$(realpath -m -- "${WINEPREFIX:-$runtime_dir/wine-prefix}")"
runner=(python3 "$root/tests/windows_d3d_runtime.py" "$runtime_dir"
	--assets "$assets_dir" --dx8-lib "$assets_dir/DirectX8/Lib"
	--wine-prefix "$wine_prefix" --jobs "$jobs")
((!editor)) || runner+=(--editor)
outputs_missing() {
	python3 - "$root" "$runtime_dir" "$editor" <<'PY'
import sys
from pathlib import Path

root = Path(sys.argv[1])
runtime = Path(sys.argv[2])
editor = sys.argv[3] == "1"
sys.path.insert(0, str(root / "tests"))
from windows_d3d_runtime import cmake_sources, FFMPEG_DLLS, MOVIE_SOURCES
from compile_windows_core import SOURCES as CORE_SOURCES

modules = [
    ("Core", [root / "src/Core/Src" / name for name in CORE_SOURCES]),
    ("Engine", cmake_sources(root, "Engine")),
    ("D3DDrv", sorted((root / "src/D3DDrv/Src").glob("*.cpp"))),
    ("D3DMovie", [root / source for source in MOVIE_SOURCES]),
    ("IpDrv", cmake_sources(root, "IpDrv") + [root / "src/IpDrv/Src/TcpNetDriverXbox.cpp"]),
    ("UnrealGame", cmake_sources(root, "UnrealGame")),
    ("UCGameplay", cmake_sources(root, "UCGameplay")),
    ("UCElements", cmake_sources(root, "UCElements")),
    ("GUI", cmake_sources(root, "GUI")),
    ("SDLDrv", cmake_sources(root, "SDLDrv")),
    ("zlib", cmake_sources(root, "avaris_zlib", "STATIC")),
    ("SDLLaunch", [root / "src/SDLLaunch/Src/SDLLaunch.cpp"]),
    ("D3DFixedFunctionTests", [root / "tests/D3DFixedFunctionTests.cpp"]),
]
names = ["Avaris.exe", "Core.dll", "Engine.dll", "D3DDrv.dll", "IpDrv.dll", "UnrealGame.dll",
         "UCGameplay.dll", "UCElements.dll", "GUI.dll", "SDLDrv.dll", "SDL3.dll", "D3DFixedFunctionTests.exe", *FFMPEG_DLLS]
if editor:
    modules += [(name, sorted((root / "src" / name / "Src").glob("*.cpp"))) for name in ("Window", "WinDrv", "UnrealEd")]
    modules += [("UWeb", cmake_sources(root, "UWeb")), ("Editor", cmake_sources(root, "Editor")),
                ("UCC", [root / "src/UCC/Src/UCC.cpp"])]
    names += ["Window.dll", "WinDrv.dll", "UWeb.dll", "Editor.dll", "UnrealEd.exe", "UCC.exe"]
missing = []
objects = []
for module, sources in modules:
    for source in sources:
        path = runtime / "objects" / module / f"{source.stem}.obj"
        if not path.is_file() or path.stat().st_mtime < source.stat().st_mtime:
            missing.append(path)
        else:
            objects.append(path)
headers = [path for pattern in ("src/*/Inc/*.h", "src/*/Src/*.h", "src/*/Src/*.inc") for path in root.glob(pattern)]
newest_header = max((path.stat().st_mtime for path in headers), default=0)
if objects and min(path.stat().st_mtime for path in objects) < newest_header:
    missing.append(runtime / "objects")
for name in names:
    path = runtime / "System" / name
    if not path.is_file():
        missing.append(path)
for path in missing:
    print(f"Missing or stale Windows build output: {path}", file=sys.stderr)
sys.exit(1 if missing else 0)
PY
}

if ((build)) || ! outputs_missing; then
	"${runner[@]}"
fi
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
exec wine ./Avaris.exe "${leading[@]}" -INI=Default.ini -USERINI=User.ini -windowed -nosplash -nohomedir "$@"

#!/usr/bin/env bash
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"
runtime_dir="${AVARIS_RUNTIME_DIR:-$root/build/runtime64}"
# What unpack-disc.sh has made, else the original data next to the repository.
content="$root/assets/content"
[[ -f "$content/System/Core.u" ]] || content="$root/../Avaris-UC2004"
assets_dir="${AVARIS_ASSETS_DIR:-$content}"
build=0

usage() {
	cat <<'EOF'
Usage: ./run.sh [--build] [--assets PATH] [--runtime PATH] [-- GAME_ARGS...]

  --build         Build the native 64-bit game before launching.
  --assets PATH   Directory with the content of the game (default: assets/content
                  if unpack-disc.sh has made it, else ../Avaris-UC2004).
  --runtime PATH  Runtime directory to populate (default: build/runtime64).
  --help          Show this help.

Environment overrides: AVARIS_BUILD_DIR, AVARIS_RUNTIME_DIR, AVARIS_ASSETS_DIR,
SDL_VIDEODRIVER, CC, CXX, AVARIS_JOBS.
EOF
}

while (($#)); do
	case "$1" in
		--build)
			build=1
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
if [[ -f "$assets_dir/Engine.u" && ! -d "$assets_dir/System" ]]; then
	assets_dir="$(dirname -- "$assets_dir")"
fi
assets_dir="$(realpath -m -- "$assets_dir")"
if [[ ! -f "$assets_dir/System/Engine.u" ]]; then
	printf 'No assets found at %s/System/Engine.u\n' "$assets_dir" >&2
	exit 1
fi
if ((build)) || [[ ! -x "$build_dir/System/Avaris" ]]; then
	CC="${CC:-clang}" CXX="${CXX:-clang++}" "$root/build.sh"
fi

mkdir -p "$runtime_dir/System" "$runtime_dir/Help"
cp -f "$root/src/Help/Avaris.png" "$runtime_dir/Help/"
for name in Avaris Core.so Engine.so IpDrv.so UnrealGame.so UCGameplay.so GUI.so UCElements.so SDLDrv.so VulkanDrv.so OpenGLDrv.so ALAudio.so UCC Editor.so UWeb.so; do
	if [[ ! -f "$build_dir/System/$name" ]]; then
		printf 'Missing native output: %s\n' "$build_dir/System/$name" >&2
		exit 1
	fi
	cp -f "$build_dir/System/$name" "$runtime_dir/System/$name"
done
if [[ ! -f "$runtime_dir/System/Default.ini" ]]; then
	cp "$root"/src/System/{Default,DefUser}.ini "$runtime_dir/System/"
elif ! grep -q '^FrameRateLimit=' "$runtime_dir/System/Default.ini"; then
	# This launcher used to force a window whatever the configuration said.
	sed -i '/^\[SDLDrv\.SDLClient\]/,/^\[Engine\./s/^StartupFullscreen=True/StartupFullscreen=False\nFrameRateLimit=0/' "$runtime_dir/System/Default.ini"
fi

python3 - "$assets_dir" "$runtime_dir" "$root/assets" <<'PY'
import os
import shutil
import sys
from pathlib import Path

source = Path(sys.argv[1])
destination = Path(sys.argv[2])
asset_directories = ("System", "Animations", "Maps", "Movies", "Music", "Sounds", "StaticMeshes", "Startup", "Textures", "XboxTextures")
ignored_directories = {".git", "EditorRes", "OriginalScript"}
ignored_suffixes = {".a", ".bat", ".bmp", ".dll", ".exe", ".exp", ".ilk", ".lib", ".log", ".obj", ".pdb", ".pl", ".so", ".xbe"}
ignored_files = {"Avaris", "LayoutDump", "LayoutTests", "ThreadingTests", "VulkanTests", "VulkanVertexTests", "WordWrapTests"}

# Links to content that is gone.
for directory in asset_directories:
	for current, _, files in os.walk(destination / directory):
		for path in (Path(current) / name for name in files):
			if path.is_symlink() and not path.exists():
				path.unlink()

# Test maps have a list of their own, they are not a part of the game.
test_assets = Path(sys.argv[3])
for name in (test_assets / "TestAssets.txt").read_text().splitlines():
	target = destination / name
	if name.startswith("#") or target.exists() or not (test_assets / name).is_file():
		continue
	target.parent.mkdir(parents=True, exist_ok=True)
	target.symlink_to(test_assets / name)

for directory in asset_directories:
	base = source / directory
	if not base.is_dir():
		continue
	for current, directories, files in os.walk(base):
		directories[:] = [name for name in directories if name not in ignored_directories]
		for filename in files:
			source_file = Path(current) / filename
			if (source_file.suffix.lower() in ignored_suffixes and directory != "Startup") or filename in ignored_files:
				continue
			relative = source_file.relative_to(source)
			target = destination / relative
			# The packages of the menus are compiled, the content can have older ones.
			if source_file.name in ("UCRevivedPatch.u", "UCRevivedGlyphs.u"):
				continue
			# The runtime directory may have been made with other content.
			if target.is_symlink() and os.readlink(target) not in (str(source_file), str(test_assets / relative)):
				target.unlink()
			if target.exists():
				continue
			target.parent.mkdir(parents=True, exist_ok=True)
			if source_file.suffix.lower() == ".ini":
				shutil.copy2(source_file, target)
			else:
				target.symlink_to(source_file)
PY

AVARIS_BUILD_DIR="$build_dir" "$root/build-scripts.sh" "$assets_dir" "$runtime_dir/System"

export AVARIS_ASSETS_DIR="$assets_dir"
if [[ -n "${WAYLAND_DISPLAY:-}" ]]; then
	export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-wayland,x11}"
fi
export LD_LIBRARY_PATH="$runtime_dir/System${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
leading=()
if (($#)) && [[ "$1" == "-SERVER" ]]; then
	leading+=("$1")
	shift
fi
if (($#)) && [[ "$1" != -* ]]; then
	leading+=("$1")
	shift
fi
cd "$runtime_dir/System"
exec ./Avaris "${leading[@]}" -INI=Default.ini -USERINI=User.ini -nohomedir "$@"

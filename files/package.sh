#!/usr/bin/env bash
# Makes a folder and an archive that a player can start anywhere: the engine, the libraries it needs and the
# UCRevivedPatch scripts, without anything from the original game. The first start asks for that.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
# What unpack-disc.sh has made, else the original data next to the repository.
content="$root/assets/content"
[[ -f "$content/System/Core.u" ]] || content="$root/../Avaris-UC2004"
assets_dir="${AVARIS_ASSETS_DIR:-$content}"
output="$root/dist"
here=
image=avaris-package-linux

usage() {
	cat <<'EOF'
Usage: ./package.sh [--assets PATH] [--output PATH] [--here] [linux] [windows]

Builds what is out of date and packs it, for Linux when nothing is named.

  --assets PATH   Asset root; the scripts are compiled against its packages,
                  nothing of it gets into the package.
  --here          Builds the Linux package on this system. It then needs a
                  system that is at least as new. Without this option it is
                  built in the container of packaging/linux.Dockerfile, with
                  docker or podman, and runs from glibc 2.35 on.
  --output PATH   Where the packages go (default: dist).
EOF
}

systems=()
while (($#)); do
	case "$1" in
		--assets|--output)
			(($# >= 2)) || { printf '%s requires a path\n' "$1" >&2; exit 2; }
			if [[ "$1" == --assets ]]; then assets_dir="$2"; else output="$2"; fi
			shift 2
			;;
		--here)
			here=1
			shift
			;;
		--help|-h)
			usage
			exit 0
			;;
		linux|windows)
			systems+=("$1")
			shift
			;;
		*)
			usage >&2
			exit 2
			;;
	esac
done
((${#systems[@]})) || systems=(linux)
assets_dir="$(realpath -- "$assets_dir")"
mkdir -p "$output"
output="$(realpath -- "$output")"

# The library that the game would use on this computer.
find_library() {
	local path
	path="$(ldd "$build/System/SDLDrv.so" "$build/System/ALAudio.so" | awk -v name="$1" '$1 == name { print $3; exit }')"
	[[ -f "$path" ]] || { printf 'Cannot find %s\n' "$1" >&2; exit 1; }
	printf '%s\n' "$path"
}

add_common() {
	cp "$root"/build/scripts/System/{UCRevivedPatch,UCRevivedGlyphs}.u "$root"/src/Game/Config/{Default,DefUser,ButtonGlyphs,Fonts,Shapes}.ini "$root/src/Assets/"{Michroma-Regular,Tektur-SemiBold}.ttf "$target/System/"
	cp -r "$root/src/Game/Localization" "$target/System/"
	cp "$root/src/Help/Avaris.png" "$target/Help/"
	cp "$root"/{LICENSE,NOTICE.md} "$target/"
	cp "$root"/build/dependencies/ffmpeg-src/ffmpeg-*/COPYING.LGPLv2.1 "$root/src/Assets/"{Michroma,Tektur}-OFL.txt "$target/Help/"
	local library webrtc
	webrtc="$(python3 "$root/tools/fetch_webrtc.py" "$root/build/dependencies")"
	for library in libdatachannel libjuice usrsctp plog mbedtls; do
		cp "$webrtc/$library"/LICENSE* "$target/Help/$library-LICENSE.txt"
	done
}

# Runs this script again in the container, with the same paths.
package_linux_in_container() {
	local engine=docker user=(--user "$(id -u):$(id -g)")
	if ! command -v docker >/dev/null; then
		engine=podman
		user=(--userns keep-id)
	fi
	if ! command -v "$engine" >/dev/null; then
		printf 'The Linux package is built in a container, which needs docker or podman. See --here.\n' >&2
		exit 1
	fi
	# A link leads out of the tree.
	local original=()
	[[ ! -d "$root/Original" ]] || original=(-v "$(realpath -- "$root/Original"):$(realpath -- "$root/Original"):ro")
	"$engine" build --network host -t "$image" -f "$root/packaging/linux.Dockerfile" "$root/packaging"
	"$engine" run --rm --network host "${user[@]}" -e HOME=/tmp -e AVARIS_PACKAGE_BUILD=linux-package -e AVARIS_JOBS \
		-v "$root:$root" "${original[@]}" -v "$assets_dir:$assets_dir:ro" -v "$output:$output" \
		"$image" "$root/package.sh" --here --assets "$assets_dir" --output "$output" linux
}

package_linux() {
	if [[ -z "$here" ]]; then
		package_linux_in_container
		return
	fi
	# Libraries of different systems don't mix, so the container has directories of its own.
	local system="${AVARIS_PACKAGE_BUILD:-linux}" ffmpeg name
	local build="$root/build/$system"
	ffmpeg="$(python3 - "$root" "$system" <<'PY'
import os
import sys
from pathlib import Path
root = Path(sys.argv[1])
sys.path.insert(0, str(root / "tests"))
from windows_d3d_runtime import ensure_linux_ffmpeg
print(ensure_linux_ffmpeg(root, os.cpu_count(), sys.argv[2]))
PY
)"
	# The container has no FFmpeg of its own to take the headers from.
	[[ "$system" == linux ]] || export PKG_CONFIG_LIBDIR="$ffmpeg/pkgconfig" PKG_CONFIG_SYSROOT_DIR="${ffmpeg%/lib}"
	AVARIS_BUILD_DIR="$build" "$root/build.sh"
	AVARIS_BUILD_DIR="$build" "$root/build-scripts.sh" "$assets_dir"
	cp "$build/System/AvarisStarter" "$target/Avaris"
	for name in Avaris {Core,Engine,IpDrv,UnrealGame,UCGameplay,GUI,UCElements,SDLDrv,VulkanDrv,OpenGLDrv,ALAudio}.so; do
		cp "$build/System/$name" "$target/System/"
	done
	cp -r "$build/System/Speech" "$target/System/"
	for name in libSDL3.so.0 libopenal.so.1; do
		cp -L "$(find_library "$name")" "$target/System/$name"
	done
	for name in "$ffmpeg"/lib*.so.*; do
		[[ ! -L "$name" ]] || cp -L "$name" "$target/System/"
	done
	strip --strip-unneeded "$target/Avaris" "$target/System/Avaris" "$target"/System/*.so*
	add_common
	tar -C "$output" --owner=0 --group=0 --numeric-owner -czf "$target.tar.gz" "${target##*/}"
	printf '%s\n' "$target.tar.gz"
}

package_windows() {
	"$root/run-windows.sh" --build-only --assets "$assets_dir"
	AVARIS_BUILD_DIR="$root/build/linux" "$root/build-scripts.sh" "$assets_dir"
	local system="$root/build/windows/System" name
	cp "$root/build/windows/Avaris.exe" "$target/"
	cp "$system/Avaris.exe" "$target/System/"
	for name in Core Engine IpDrv UnrealGame UCGameplay GUI UCElements SDLDrv VulkanDrv OpenGLDrv D3D11Drv ALAudio OpenAL32 SDL3; do
		cp "$system/$name.dll" "$target/System/"
	done
	cp "$root/build/dependencies/openal-soft-x86/COPYING.OpenAL-Soft" "$target/Help/"
	cp -r "$system/Speech" "$target/System/"
	cp "$system"/{avcodec,avformat,avutil,swresample,swscale}-*.dll "$target/System/"
	add_common
	python3 - "$root" "$target/System/Default.ini" <<'PY'
import sys
from pathlib import Path
root = Path(sys.argv[1])
sys.path.insert(0, str(root / "tests"))
from windows_d3d_runtime import windows_config
Path(sys.argv[2]).write_text(windows_config(root), encoding="utf-8")
PY
	rm -f -- "$target.zip"
	(cd "$output" && cmake -E tar cf "$target.zip" --format=zip "${target##*/}")
	printf '%s\n' "$target.zip"
}

for system in "${systems[@]}"; do
	case "$system" in
		linux) target="$output/AvarisReborn-linux-$(uname -m)" ;;
		windows) target="$output/AvarisReborn-windows-x86" ;;
	esac
	# An installed game in there is worth more than a fresh package.
	if [[ -e "$target/System/Core.u" ]]; then
		printf '%s has the content of a game installed. Move it away first.\n' "$target" >&2
		exit 1
	fi
	rm -rf -- "$target"
	mkdir -p "$target/System" "$target/Help"
	"package_$system"
done

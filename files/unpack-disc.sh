#!/usr/bin/env bash
# Fills a directory with the content of the original game, which the other scripts then use.
set -euo pipefail

root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
build_dir="${AVARIS_BUILD_DIR:-$root/build/linux}"

if (($# < 1 || $# > 2)) || [[ "$1" == -* ]]; then
	cat <<'EOF'
Usage: ./unpack-disc.sh SOURCE [DIRECTORY]

  SOURCE      Image of the Xbox disc (.xiso, .iso), or a folder or .zip with the files of the game.
  DIRECTORY   Where the content goes, 2.2 GB (default: assets/content). The other scripts look there
              first; another place needs --assets or AVARIS_ASSETS_DIR.

What the source does not have is named and left out. Files that are already there and complete stay.
EOF
	exit 2
fi
source="$(realpath -- "$1")"
directory="$(realpath -m -- "${2:-$root/assets/content}")"

CC="${CC:-clang}" CXX="${CXX:-clang++}" cmake -S "$root" -B "$build_dir" -G Ninja \
	-DCMAKE_BUILD_TYPE="${AVARIS_BUILD_TYPE:-RelWithDebInfo}" > /dev/null
cmake --build "$build_dir" --parallel "${AVARIS_JOBS:-$(nproc)}" --target AvarisUnpack
mkdir -p "$directory"
"$build_dir/System/AvarisUnpack" "$directory" "$source"
printf 'The content is in %s\n' "$directory"
